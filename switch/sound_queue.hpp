#pragma once

#include "sound_resampler.hpp"

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstdint>
#include <vector>

namespace gunrun_nx {

// Between the game (one thread, a frame's sound at a time) and the console's sound (another thread, 5 ms at a time).
// Every start, stop and gap is faded, so none of them clicks.
class SoundQueue {
 public:
  static constexpr std::size_t kBlock = 240;     // 5 ms at 48 kHz, what the console's sound takes at once
  static constexpr std::size_t kCapacity = 16384;
  static constexpr double kTarget = 2240.0;      // waiting just after a frame's sound came: rides out one missed frame
  static constexpr double kDisplayOverBoard = 60.0 * 202752.0 / 12000000.0; // (60 Hz against the board's 59.1856)
  static constexpr double kSourceRate = 8000000.0 / 144.0;
  static constexpr double kMostTrim = 0.005;

  SoundQueue() : ring_(kCapacity * 2) {}

  // ---- the game's side

  void push(const std::int16_t* stereo, std::size_t frames) {
    // The display's clock and the sound's are not the same one. The level is averaged over about two seconds, so that
    // the correction is too slow and too small to hear
    const double step = kSourceRate * kDisplayOverBoard / 48000.0 * (1.0 + trim_);
    std::uint64_t write = write_.load(std::memory_order_relaxed);
    const std::uint64_t read = read_.load(std::memory_order_acquire);
    resampler_.run(stereo, frames, step, [&](std::int16_t l, std::int16_t r) {
      if (write - read >= kCapacity) {
        dropped_.fetch_add(1, std::memory_order_relaxed);
        return;
      }
      ring_[(write % kCapacity) * 2] = l;
      ring_[(write % kCapacity) * 2 + 1] = r;
      ++write;
    });
    write_.store(write, std::memory_order_release);
    if (running_.load(std::memory_order_acquire)) {
      const double level = static_cast<double>(write - read_.load(std::memory_order_acquire));
      average_ += (level - average_) / 128.0;
      trim_ = std::clamp((average_ - kTarget) / kTarget * 0.01, -kMostTrim, kMostTrim);
    } else {
      average_ = kTarget;
    }
  }

  // What waits is faded out and thrown away (pause, another game)
  void flush() {
    flush_to_.store(write_.load(std::memory_order_relaxed), std::memory_order_release);
    resampler_.reset();
    average_ = kTarget;
  }

  void set_volume(float volume) { volume_.store(volume, std::memory_order_relaxed); }

  // ---- the console's side: always fills kBlock stereo samples

  void pull(std::int16_t* out) {
    std::uint64_t read = read_.load(std::memory_order_relaxed);
    const std::uint64_t flush_to = flush_to_.load(std::memory_order_acquire);
    const std::uint64_t write = write_.load(std::memory_order_acquire);
    const bool flushing = flush_to > read;
    bool running = running_.load(std::memory_order_relaxed);
    float to = volume_.load(std::memory_order_relaxed);

    if (!running) {
      if (flushing) {
        read = flush_to;
      }
      if (static_cast<double>(write - read) < kTarget) {
        std::fill_n(out, kBlock * 2, std::int16_t{0});
        gain_ = 0.0F;
        read_.store(read, std::memory_order_release);
        return;
      }
      running = true;
    } else {
      const std::uint64_t waiting = write - read;
      lowest_.store(std::min(lowest_.load(std::memory_order_relaxed), waiting), std::memory_order_relaxed);
      if (flushing || waiting < 2 * kBlock) { // (the last whole block there is: spent on the fade)
        if (!flushing) {
          gaps_.fetch_add(1, std::memory_order_relaxed);
        }
        running = false;
        to = 0.0F;
      }
    }

    const std::size_t have = static_cast<std::size_t>(std::min<std::uint64_t>(kBlock, write - read));
    const float each = (to - gain_) / static_cast<float>(std::max<std::size_t>(have, 1));
    for (std::size_t i = 0; i < kBlock; ++i) {
      if (i >= have) {
        out[i * 2] = out[i * 2 + 1] = 0;
        continue;
      }
      gain_ += each;
      const std::size_t at = ((read + i) % kCapacity) * 2;
      out[i * 2] = scaled(ring_[at]);
      out[i * 2 + 1] = scaled(ring_[at + 1]);
    }
    gain_ = to;
    read += have;
    if (flushing) {
      read = std::max(read, flush_to);
    }
    read_.store(read, std::memory_order_release);
    running_.store(running, std::memory_order_release);
  }

  // ---- either side

  auto gaps() const -> std::uint64_t { return gaps_.load(std::memory_order_relaxed); }
  auto dropped() const -> std::uint64_t { return dropped_.load(std::memory_order_relaxed); }
  auto trim() const -> double { return trim_; } // (the game's side only)
  auto take_lowest() -> std::uint64_t { return lowest_.exchange(kCapacity, std::memory_order_relaxed); }

 private:
  auto scaled(std::int16_t v) const -> std::int16_t {
    return static_cast<std::int16_t>(std::lrintf(static_cast<float>(v) * std::clamp(gain_, 0.0F, 1.0F)));
  }

  std::vector<std::int16_t> ring_;
  std::atomic<std::uint64_t> write_{0};
  std::atomic<std::uint64_t> read_{0};
  std::atomic<std::uint64_t> flush_to_{0};
  std::atomic<std::uint64_t> gaps_{0};
  std::atomic<std::uint64_t> dropped_{0};
  std::atomic<std::uint64_t> lowest_{kCapacity};
  std::atomic<bool> running_{false};
  std::atomic<float> volume_{1.0F};

  SoundResampler resampler_; // the game's side
  double average_{kTarget};
  double trim_{0.0};

  float gain_{0.0F}; // the console's side
};

} // namespace gunrun_nx
