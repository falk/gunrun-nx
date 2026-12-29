#include "audio_audren.h"

#include <switch.h>

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <malloc.h>

namespace gunrun_nx {
namespace {

constexpr int kNumWaveBufs = 6;
constexpr int kQueuedWaveBufs = 4; // 20 ms ahead of the speakers
constexpr size_t kBufBytes = SoundQueue::kBlock * 2u * sizeof(int16_t);
constexpr size_t kBufStride = (kBufBytes + 0x3Fu) & ~size_t{0x3F}; // (a cache line belongs to one buffer only)

} // namespace

struct AudioAudren::Output {
    AudioDriver drv{};
    bool audren_inited = false;
    bool drv_inited = false;
    bool threaded = false;
    void* mempool = nullptr;
    AudioDriverWaveBuf wavebufs[kNumWaveBufs]{};
    Thread thread{};
};

AudioAudren::AudioAudren() = default;
AudioAudren::~AudioAudren() { Shutdown(); }

bool AudioAudren::Init() {
    if (m_ready) return true;
    m_out = std::make_unique<Output>();
    Output& o = *m_out;

    static const AudioRendererConfig cfg = {
        .output_rate = AudioRendererOutputRate_48kHz,
        .num_voices = 4,
        .num_effects = 0,
        .num_sinks = 1,
        .num_mix_objs = 1,
        .num_mix_buffers = 2,
    };
    const auto fail = [this](const char* what, Result rc) {
        std::fprintf(stderr, "[audren] %s failed: 0x%x\n", what, rc);
        Shutdown();
        return false;
    };

    Result rc = audrenInitialize(&cfg);
    if (R_FAILED(rc)) return fail("audrenInitialize", rc);
    o.audren_inited = true;
    rc = audrvCreate(&o.drv, &cfg, 2);
    if (R_FAILED(rc)) return fail("audrvCreate", rc);
    o.drv_inited = true;

    const size_t pool = (kNumWaveBufs * kBufStride + 0xFFFu) & ~size_t{0xFFF};
    o.mempool = memalign(0x1000, pool);
    if (!o.mempool) return fail("memory", 0);
    std::memset(o.mempool, 0, pool);
    armDCacheFlush(o.mempool, pool);
    const int mpid = audrvMemPoolAdd(&o.drv, o.mempool, pool);
    audrvMemPoolAttach(&o.drv, mpid);

    static const u8 sink_channels[] = {0, 1};
    audrvDeviceSinkAdd(&o.drv, AUDREN_DEFAULT_DEVICE_NAME, 2, sink_channels);
    rc = audrvUpdate(&o.drv);
    if (R_FAILED(rc)) return fail("audrvUpdate", rc);
    rc = audrenStartAudioRenderer();
    if (R_FAILED(rc)) return fail("audrenStartAudioRenderer", rc);

    audrvVoiceInit(&o.drv, 0, 2, PcmFormat_Int16, 48000);
    audrvVoiceSetDestinationMix(&o.drv, 0, AUDREN_FINAL_MIX_ID);
    audrvVoiceSetMixFactor(&o.drv, 0, 1.0f, 0, 0);
    audrvVoiceSetMixFactor(&o.drv, 0, 0.0f, 0, 1);
    audrvVoiceSetMixFactor(&o.drv, 0, 0.0f, 1, 0);
    audrvVoiceSetMixFactor(&o.drv, 0, 1.0f, 1, 1);
    audrvVoiceSetVolume(&o.drv, 0, 1.0f); // (the queue does the volume, smoothly)
    audrvVoiceStart(&o.drv, 0);
    for (int i = 0; i < kNumWaveBufs; ++i) {
        AudioDriverWaveBuf& wb = o.wavebufs[i];
        wb.data_raw = static_cast<uint8_t*>(o.mempool) + static_cast<size_t>(i) * kBufStride;
        wb.size = kBufBytes;
        wb.start_sample_offset = 0;
        wb.end_sample_offset = SoundQueue::kBlock;
    }

    m_stop.store(false);
    // (core 2, above everything else this program runs there)
    rc = threadCreate(&o.thread, &AudioAudren::ThreadMain, this, nullptr, 64 * 1024, 0x20, 2);
    if (R_FAILED(rc)) return fail("threadCreate", rc);
    rc = threadStart(&o.thread);
    if (R_FAILED(rc)) {
        threadClose(&o.thread);
        return fail("threadStart", rc);
    }
    o.threaded = true;
    m_ready = true;
    return true;
}

void AudioAudren::ThreadMain(void* self) { static_cast<AudioAudren*>(self)->Run(); }

void AudioAudren::Run() {
    Output& o = *m_out;
    bool started = false;
    while (!m_stop.load(std::memory_order_relaxed)) {
        audrvUpdate(&o.drv); // (what has been played)
        int waiting = 0;
        for (const AudioDriverWaveBuf& wb : o.wavebufs) {
            waiting += wb.state != AudioDriverWaveBufState_Free && wb.state != AudioDriverWaveBufState_Done;
        }
        if (started && waiting == 0) m_starved.fetch_add(1, std::memory_order_relaxed);
        for (AudioDriverWaveBuf& wb : o.wavebufs) {
            if (waiting >= kQueuedWaveBufs) break;
            if (wb.state != AudioDriverWaveBufState_Free && wb.state != AudioDriverWaveBufState_Done) continue;
            auto* out = const_cast<int16_t*>(static_cast<const int16_t*>(wb.data_pcm16));
            m_queue.pull(out);
            armDCacheFlush(out, kBufBytes);
            if (!audrvVoiceAddWaveBuf(&o.drv, 0, &wb)) break;
            ++waiting;
            started = true;
            m_submitted.fetch_add(1, std::memory_order_relaxed);
        }
        if (!audrvVoiceIsPlaying(&o.drv, 0)) audrvVoiceStart(&o.drv, 0);
        audrvUpdate(&o.drv);
        audrenWaitFrame(); // (the renderer's next 5 ms)
    }
}

void AudioAudren::SetVolume(int percent) {
    m_volume = std::clamp(percent, 0, 100);
    m_queue.set_volume(static_cast<float>(m_volume) / 100.0f);
}

void AudioAudren::PushSamples(const int16_t* stereo_pcm, size_t num_frames) {
    if (m_ready) m_queue.push(stereo_pcm, num_frames);
}

void AudioAudren::Clear() { m_queue.flush(); }

uint64_t AudioAudren::QueuedBuffers() const { return m_submitted.load(std::memory_order_relaxed); }

uint64_t AudioAudren::Underruns() const { return m_queue.gaps() + m_starved.load(std::memory_order_relaxed); }

void AudioAudren::Shutdown() {
    if (!m_out) return;
    Output& o = *m_out;
    if (o.threaded) {
        m_stop.store(true);
        threadWaitForExit(&o.thread);
        threadClose(&o.thread);
    }
    if (o.drv_inited) {
        audrvVoiceStop(&o.drv, 0);
        audrvUpdate(&o.drv);
        audrvClose(&o.drv);
    }
    if (o.audren_inited) audrenExit();
    std::free(o.mempool);
    m_out.reset();
    m_ready = false;
}

} // namespace gunrun_nx
