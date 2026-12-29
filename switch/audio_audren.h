#pragma once

#include "sound_queue.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>

namespace gunrun_nx {

// The console's sound output. A thread of its own hands the renderer 5 ms at a time from the SoundQueue, so nothing the
// game's or the UI's thread does for a few milliseconds is heard.
class AudioAudren {
public:
    AudioAudren();
    ~AudioAudren();
    AudioAudren(const AudioAudren&) = delete;
    AudioAudren& operator=(const AudioAudren&) = delete;

    bool Init();
    void Shutdown();

    void SetVolume(int percent); // 0..100
    int Volume() const { return m_volume; }

    // One frame of the board's sound: interleaved stereo at 55,555 Hz
    void PushSamples(const int16_t* stereo_pcm, size_t num_frames);
    void Clear();

    bool Ready() const { return m_ready; }
    uint64_t QueuedBuffers() const;
    // Gaps that could be heard: the game's sound did not come in time, or the thread itself was late
    uint64_t Underruns() const;
    uint64_t Dropped() const { return m_queue.dropped(); }
    uint64_t TakeLowest() { return m_queue.take_lowest(); }
    double Trim() const { return m_queue.trim(); }

private:
    struct Output;
    static void ThreadMain(void* self);
    void Run();

    SoundQueue m_queue;
    std::unique_ptr<Output> m_out;
    bool m_ready = false;
    int m_volume = 100;
    std::atomic<bool> m_stop{false};
    std::atomic<uint64_t> m_submitted{0};
    std::atomic<uint64_t> m_starved{0};
};

} // namespace gunrun_nx
