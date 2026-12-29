// The sound queue on a PC: g++ -std=c++23 -O2 -I.. sound_test.cpp && ./a.out
#include "sound_queue.hpp"

#include <cmath>
#include <cstdio>
#include <vector>

using namespace gunrun_nx;

namespace {
int failures = 0;
void check(bool ok, const char* what, double value) {
  std::printf("%-4s %-58s %.4f\n", ok ? "ok" : "FAIL", what, value);
  failures += !ok;
}

struct Tone { // the board's sound: one sine wave, never broken
  double hz, phase = 0, owed = 0;
  std::vector<std::int16_t> frame() {
    owed += SoundQueue::kSourceRate * 202752.0 / 12000000.0;
    std::vector<std::int16_t> out;
    for (; owed >= 1; owed -= 1) {
      const auto v = static_cast<std::int16_t>(std::lrint(20000 * std::sin(phase)));
      out.push_back(v);
      out.push_back(v);
      phase += 2 * M_PI * hz / SoundQueue::kSourceRate;
    }
    return out;
  }
};

// Plays `seconds` with frames at `fps` coming up to `jitter` seconds late; `lose` >= 0: that frame comes one frame late
std::vector<double> play(SoundQueue& q, Tone& tone, double seconds, double fps, double jitter, int lose = -1) {
  std::vector<double> heard;
  double next = 0;
  int n = 0;
  unsigned seed = 1;
  for (int block = 0; block < seconds * 200; ++block) {
    while (next <= block * 0.005) {
      auto f = tone.frame();
      q.push(f.data(), f.size() / 2);
      ++n;
      seed = seed * 1103515245u + 12345u;
      next = n / fps + jitter * ((seed >> 16) % 1000) / 1000.0 + (n == lose ? 1 / fps : 0);
    }
    std::int16_t out[SoundQueue::kBlock * 2];
    q.pull(out);
    for (std::size_t i = 0; i < SoundQueue::kBlock; ++i) heard.push_back(out[i * 2]);
  }
  return heard;
}

// The rest once the best-fitting sine is taken out, in dB below it (short stretches: the pitch may drift a hair)
double noise_db(const std::vector<double>& x, std::size_t from, double hz) {
  double worst = -200;
  const std::size_t n = 960;
  for (std::size_t s = from; s + n < x.size(); s += n) {
    double best = 1e300, power = 0;
    const auto fit = [&](double off) {
      const double w = 2 * M_PI * hz * (1 + off) / 48000;
      double cc = 0, ss = 0, cs = 0, xc = 0, xs = 0, xx = 0;
      for (std::size_t i = 0; i < n; ++i) {
        const double c = std::cos(w * i), d = std::sin(w * i), v = x[s + i];
        cc += c * c; ss += d * d; cs += c * d; xc += v * c; xs += v * d; xx += v * v;
      }
      const double det = cc * ss - cs * cs, a = (xc * ss - xs * cs) / det, b = (xs * cc - xc * cs) / det;
      const double left = xx - a * xc - b * xs;
      if (left < best) { best = left; power = xx - left; }
      return left;
    };
    double middle = 0, least = 1e300;
    for (int k = -30; k <= 30; ++k) { // (up to 0.6% off)
      if (const double left = fit(k * 2e-4); left < least) { least = left; middle = k * 2e-4; }
    }
    double lo = middle - 2e-4, hi = middle + 2e-4;
    for (int k = 0; k < 30; ++k) {
      const double p = lo + (hi - lo) / 3, q = hi - (hi - lo) / 3;
      if (fit(p) < fit(q)) hi = q; else lo = p;
    }
    worst = std::max(worst, 10 * std::log10(std::max(best, 1e-9) / power));
  }
  return worst;
}
double biggest_step(const std::vector<double>& x) {
  double most = 0;
  for (std::size_t i = 1; i < x.size(); ++i) most = std::max(most, std::abs(x[i] - x[i - 1]));
  return most;
}
} // namespace

int main() {
  const double pitch = SoundQueue::kDisplayOverBoard;
  for (const double hz : {440.0, 5000.0, 15000.0, 18500.0}) { // the filter alone, in the board's uneven blocks
    SoundResampler r;
    Tone tone{hz};
    std::vector<double> x;
    for (int i = 0; i < 300; ++i) {
      auto f = tone.frame();
      r.run(f.data(), f.size() / 2, SoundQueue::kSourceRate * pitch / 48000,
            [&](std::int16_t l, std::int16_t) { x.push_back(l); });
    }
    char what[80];
    std::snprintf(what, sizeof what, "%.0f Hz through the filter: noise, dB", hz);
    const double noise = noise_db(x, 4800, hz * pitch);
    check(noise < -75, what, noise);
    double most = 0;
    for (std::size_t i = 4800; i < x.size(); ++i) most = std::max(most, std::abs(x[i]));
    check(most > 20000 * 0.94 && most < 20000 * 1.01, "   loudness kept", most / 20000);
  }
  for (const double hz : {440.0, 5000.0, 15000.0}) {
    SoundQueue q;
    Tone tone{hz};
    const auto x = play(q, tone, 20, 60.0, 0.004);
    char what[80];
    std::snprintf(what, sizeof what, "%.0f Hz, frames up to 4 ms late: noise, dB", hz);
    const double noise = noise_db(x, 48000, hz * pitch);
    // (what is left here is the correction moving the pitch by a thousandth of a percent, not noise)
    check(noise < (hz < 1000 ? -75 : -55), what, noise);
    check(q.gaps() == 0 && q.dropped() == 0, "   gaps and lost samples", static_cast<double>(q.gaps() + q.dropped()));
  }
  { // above what 48 kHz can carry: must be gone, not folded back
    SoundQueue q;
    Tone tone{27000.0};
    const auto x = play(q, tone, 3, 60.0, 0);
    double most = 0;
    for (std::size_t i = 48000; i < x.size(); ++i) most = std::max(most, std::abs(x[i]));
    check(most < 20, "27 kHz at 20000: what is left of it", most);
  }
  for (const double fps : {59.9, 60.1}) { // clocks apart, for ten minutes
    SoundQueue q;
    Tone tone{440.0};
    play(q, tone, 600, fps, 0.002);
    check(q.gaps() == 0 && q.dropped() == 0, "ten minutes at 59.9 / 60.1 Hz: gaps", static_cast<double>(q.gaps()));
    check(std::abs(q.trim()) < SoundQueue::kMostTrim, "   correction, %", q.trim() * 100);
  }
  { // one missed frame must not be heard
    SoundQueue q;
    Tone tone{440.0};
    const auto x = play(q, tone, 10, 60.0, 0.002, 300);
    check(q.gaps() == 0, "one frame a whole frame late: gaps", static_cast<double>(q.gaps()));
    const double noise = noise_db(x, 48000, 440.0 * pitch);
    check(noise < -65, "   noise, dB", noise);
  }
  { // half the sound missing, pauses, volume: gaps there are, but no clicks
    SoundQueue q;
    Tone tone{440.0};
    auto x = play(q, tone, 5, 30.0, 0.0);
    check(q.gaps() > 0, "at 30 frames a second there are gaps", static_cast<double>(q.gaps()));
    q.flush();
    for (int i = 0; i < 20; ++i) {
      std::int16_t out[480];
      q.pull(out);
      for (int k = 0; k < 240; ++k) x.push_back(out[k * 2]);
    }
    check(x.back() == 0, "silent after a pause", x.back());
    q.set_volume(0.3F);
    const auto y = play(q, tone, 2, 60.0, 0.0);
    x.insert(x.end(), y.begin(), y.end());
    const double natural = 20000 * 2 * M_PI * 440 * pitch / 48000;
    check(biggest_step(x) < natural * 1.15, "biggest step, against the wave's own", biggest_step(x) / natural);
  }
  std::printf("%s\n", failures ? "FAILED" : "all passed");
  return failures != 0;
}
