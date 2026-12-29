// Streaming band-limited resampler (Kaiser-windowed sinc) between the host's sample rate and
// the 44.1 kHz the Wingie2 code runs at.  Positions are exact integer ratios, so it never drifts.
#pragma once
#include <cmath>
#include <cstdint>
#include <vector>

namespace rfp {

class Resampler {
 public:
  static constexpr int kPhases = 512;

  // zeroCrossings: half the filter length, counted at the lower of the two rates.
  void prepare(int inRate, int outRate, int channels, int zeroCrossings = 32) {
    in_ = inRate; out_ = outRate; ch_ = channels;
    const double scale = inRate > outRate ? (double)inRate / outRate : 1.0;   // widen when going down
    half_ = (int)std::ceil(zeroCrossings * scale);
    const double cutoff = 0.955 / scale;            // of the input Nyquist
    const int taps = 2 * half_;
    table_.assign((size_t)((kPhases + 1) * taps), 0.f);
    const double beta = 8.0, i0b = bessel(beta);
    for (int p = 0; p <= kPhases; p++) {
      const double frac = (double)p / kPhases;
      double sum = 0;
      float *row = &table_[(size_t)(p * taps)];
      for (int t = 0; t < taps; t++) {
        const double x = (t - (half_ - 1)) - frac;    // distance from the output instant, input samples
        const double w = x / half_;
        const double win = std::fabs(w) < 1.0 ? bessel(beta * std::sqrt(1 - w * w)) / i0b : 0.0;
        const double a = M_PI_ * x * cutoff;
        const double v = (std::fabs(a) < 1e-9 ? 1.0 : std::sin(a) / a) * win;
        row[t] = (float)v; sum += v;
      }
      for (int t = 0; t < taps; t++) row[t] = (float)(row[t] / sum);   // exactly unity gain at DC
    }
    size_ = 1; while (size_ < taps * 2 + 8) size_ <<= 1;
    buf_.assign((size_t)(size_ * ch_), 0.f);
    reset();
  }
  void reset() {
    std::fill(buf_.begin(), buf_.end(), 0.f);
    written_ = 0; ipos_ = 0; phase_ = 0;
  }
  int halfLength() const { return half_; }   // input samples needed ahead of an output instant

  void push(const float *frame) {
    const int i = (int)(written_ & (uint64_t)(size_ - 1));
    for (int c = 0; c < ch_; c++) buf_[(size_t)(c * size_ + i)] = frame[c];
    written_++;
  }
  // Output sample k sits at input time k * in / out.  Returns false until enough input is there.
  bool pull(float *frame) {
    if (written_ < ipos_ + (uint64_t)half_ + 1) return false;
    const int taps = 2 * half_;
    const double fp = (double)phase_ / out_ * kPhases;
    const int p = (int)fp; const float f = (float)(fp - p);
    const float *a = &table_[(size_t)(p * taps)], *b = a + taps;
    const uint64_t first = ipos_ - (uint64_t)(half_ - 1);      // wraps below 0: those slots are still zero
    for (int c = 0; c < ch_; c++) {
      const float *x = &buf_[(size_t)(c * size_)];
      float s = 0;
      for (int t = 0; t < taps; t++) s += x[(first + (uint64_t)t) & (uint64_t)(size_ - 1)] * (a[t] + (b[t] - a[t]) * f);
      frame[c] = s;
    }
    phase_ += in_;
    while (phase_ >= out_) { phase_ -= out_; ipos_++; }
    return true;
  }

 private:
  static constexpr double M_PI_ = 3.14159265358979323846;
  static double bessel(double x) { double s = 1, t = 1; for (int k = 1; k < 40; k++) { t *= (x / (2 * k)) * (x / (2 * k)); s += t; } return s; }
  int in_ = 1, out_ = 1, ch_ = 2, half_ = 32, size_ = 256;
  std::vector<float> table_, buf_;
  uint64_t written_ = 0, ipos_ = 0;
  int phase_ = 0;
};

}  // namespace rfp
