#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstring>
#include <vector>

namespace gunrun_nx {

// Stereo samples from one rate to another, a block at a time. The blocks join without a seam: what the filter needs of
// the last block is kept, and nothing is made up at an edge. A windowed sinc of kTaps samples: flat to 19 kHz, and
// nothing that would fold back below 21 kHz (from the YM2610's 55.6 kHz to 48 kHz).
class SoundResampler {
 public:
  static constexpr int kTaps = 48;
  static constexpr int kPhases = 256;

  SoundResampler() {
    constexpr double kPi = 3.14159265358979323846;
    constexpr double kCut = 22000.0 / (8000000.0 / 144.0); // (of the source's rate)
    constexpr double kBeta = 8.0;
    for (int p = 0; p <= kPhases; ++p) {
      double sum = 0.0;
      std::array<double, kTaps> row{};
      for (int i = 0; i < kTaps; ++i) {
        // (output falls between taps kTaps / 2 - 1 and kTaps / 2)
        const double n = i - (kTaps / 2 - 1) - static_cast<double>(p) / kPhases;
        const double w = n / (kTaps / 2.0);
        const double window = std::abs(w) >= 1.0 ? 0.0 : bessel(kBeta * std::sqrt(1.0 - w * w)) / bessel(kBeta);
        const double x = 2.0 * kPi * kCut * n;
        row[static_cast<std::size_t>(i)] = (n == 0.0 ? 1.0 : std::sin(x) / x) * window;
        sum += row[static_cast<std::size_t>(i)];
      }
      for (int i = 0; i < kTaps; ++i) { // (level kept exactly at every phase)
        table_[static_cast<std::size_t>(p)][static_cast<std::size_t>(i)] =
            static_cast<float>(row[static_cast<std::size_t>(i)] / sum);
      }
    }
    reset();
  }

  void reset() {
    left_.assign(kTaps - 1, 0.0F);
    right_.assign(kTaps - 1, 0.0F);
    at_ = 0.0;
  }

  // `step`: source samples per output sample. put(left, right) takes each output sample
  template <class Put>
  void run(const std::int16_t* stereo, std::size_t frames, double step, Put&& put) {
    for (std::size_t i = 0; i < frames; ++i) {
      left_.push_back(stereo[i * 2]);
      right_.push_back(stereo[i * 2 + 1]);
    }
    const double end = static_cast<double>(left_.size()) - (kTaps - 1);
    while (at_ < end) {
      const auto from = static_cast<std::size_t>(at_);
      const double phase = (at_ - static_cast<double>(from)) * kPhases;
      const auto row = static_cast<std::size_t>(phase);
      const float part = static_cast<float>(phase - static_cast<double>(row));
      const float* a = table_[row].data();
      const float* b = table_[row + 1].data();
      const float* l = left_.data() + from;
      const float* r = right_.data() + from;
      float suml[4] = {};
      float sumr[4] = {}; // (four sums side by side: vector instructions)
      for (int i = 0; i < kTaps; i += 4) {
        for (int k = 0; k < 4; ++k) {
          const float t = a[i + k] + (b[i + k] - a[i + k]) * part;
          suml[k] += t * l[i + k];
          sumr[k] += t * r[i + k];
        }
      }
      put(whole(suml[0] + suml[1] + suml[2] + suml[3]), whole(sumr[0] + sumr[1] + sumr[2] + sumr[3]));
      at_ += step;
    }
    const std::size_t used = std::min(static_cast<std::size_t>(at_), left_.size() - (kTaps - 1));
    left_.erase(left_.begin(), left_.begin() + static_cast<std::ptrdiff_t>(used));
    right_.erase(right_.begin(), right_.begin() + static_cast<std::ptrdiff_t>(used));
    at_ -= static_cast<double>(used);
  }

 private:
  static auto whole(float v) -> std::int16_t {
    return static_cast<std::int16_t>(std::lrintf(std::clamp(v, -32768.0F, 32767.0F)));
  }
  static auto bessel(double x) -> double {
    double sum = 1.0;
    double term = 1.0;
    for (int k = 1; k < 40; ++k) {
      term *= (x / (2.0 * k)) * (x / (2.0 * k));
      sum += term;
    }
    return sum;
  }

  std::array<std::array<float, kTaps>, kPhases + 1> table_{};
  std::vector<float> left_;
  std::vector<float> right_;
  double at_{0.0};
};

} // namespace gunrun_nx
