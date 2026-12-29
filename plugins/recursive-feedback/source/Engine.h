// The Wingie2's Recursive Feedback mode as a plugin engine (no JUCE in here, so it can be tested alone).
//
// The loop itself is apps/dld/recursive.h, the very file the Wingie2 firmware is built from.  What this
// adds is what dld.h does around it on the device (input feed, mono, close input, dry / wet mix) and a
// sample-rate converter, because the loop only runs at 44.1 / 22.05 kHz.
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include "../../../apps/dld/recursive.h"
#include "Resampler.h"

namespace rfp {

struct SideSettings {
  bool on = true;            // PLAY
  bool inputOpen = true;     // tap Mode = CLOSE INPUT
  int note = 0;              // key C..B, 0..11
  int octave = 0;            // -1, 0, +1
  int delaySteps = 8;        // 1/8 beats
  float ring = 0.5f, reverb = 0.6f;
  int comp = 1;              // light, medium, hard, max
  int overtone = 0;          // 0 = open, 1..12
  int glide = 1;             // 2 s, 20 s, 60 s
};
struct Settings {
  float mix = 0.5f, gain = 0.6f, feed = 0.82f;   // the three faders, 0..1
  bool mono = true;
  float bpm = 150.f;
  SideSettings side[2];
};

// What the screen draws: every ring is one pass through the delay, the angle is the time inside it.
struct Trace {
  static constexpr int kRings = 16, kBins = 96;   // kRings: a power of two
  std::array<std::atomic<float>, kRings * kBins> level{};
  std::atomic<uint32_t> pass{0};
  std::atomic<int> bin{0};
};
struct Meters {
  std::atomic<float> hz{0}, filterHz{0}, comp{1}, delaySeconds{0};
  std::atomic<int> retunes{0};
  std::atomic<bool> clamped{false};
  Trace trace;
};

class Engine {
 public:
  static constexpr int kCore = w2::kSampleRate, kBlock = w2::kBlock;
  static constexpr int kChunks = rf::Delay16::kMax;                       // 11.9 s a side (the Wingie2 has ~1.5 s)

  Engine() : mem_((size_t)(2 * kChunks * w2::kChunkBytes / 2), (int16_t)0) {
    static const int apLen[2][4] = {{113, 167, 241, 359}, {127, 179, 263, 331}};   // as in dld.h
    for (int s = 0; s < 2; s++) {
      uint8_t *c[kChunks];
      for (int i = 0; i < kChunks; i++) c[i] = (uint8_t *)mem_.data() + (size_t)(s * kChunks + i) * w2::kChunkBytes;
      loop_[s].setup(&sine_, apMem_[s], apLen[s], 0x1234567u + 7919u * (uint32_t)s);
      loop_[s].dl.setChunks(c, kChunks);
      loop_[s].clear();
    }
    prepare(kCore);
  }

  // Changing the sample rate keeps whatever is going round in the loops.
  void prepare(int hostRate) {
    rate_ = hostRate;
    fill_ = 0;
    for (auto &b : in_) b.fill(0.f);
    for (auto &b : out_) b.fill(0.f);
    if (rate_ == kCore) { latency_ = kBlock; return; }
    down_.prepare(rate_, kCore, 2);
    up_.prepare(kCore, rate_, 2);
    // enough delay that an output sample is always ready: both filters plus one core block
    latency_ = (int)std::ceil((double)(up_.halfLength() + 1 + kBlock) * rate_ / kCore) + down_.halfLength() + 2;
    fifoSize_ = 1; while (fifoSize_ < latency_ * 2 + 1024) fifoSize_ <<= 1;
    fifo_.assign((size_t)(2 * fifoSize_), 0.f);
    head_ = (uint32_t)latency_; tail_ = 0;
  }
  int latency() const { return latency_; }

  // Real-time safe.  out may be the same memory as in.
  void process(const float *inL, const float *inR, float *outL, float *outR, int n) {
    if (rate_ == kCore) {
      for (int i = 0; i < n; i++) {
        const float x[2] = {clean(inL[i]), clean(inR[i])};
        outL[i] = out_[0][(size_t)fill_]; outR[i] = out_[1][(size_t)fill_];
        feedCore(x);
      }
      return;
    }
    for (int i = 0; i < n; i++) {
      float x[2] = {clean(inL[i]), clean(inR[i])}, y[2];
      down_.push(x);
      while (down_.pull(y)) if (feedCore(y)) {
        for (int k = 0; k < kBlock; k++) {
          const float c[2] = {out_[0][(size_t)k], out_[1][(size_t)k]};
          up_.push(c);
          float h[2];
          while (up_.pull(h)) {
            const uint32_t w = head_++ & (uint32_t)(fifoSize_ - 1);
            fifo_[2 * w] = h[0]; fifo_[2 * w + 1] = h[1];
          }
        }
      }
      if (head_ == tail_) { underruns_++; outL[i] = outR[i] = 0.f; continue; }   // never happens, see tests
      const uint32_t r = tail_++ & (uint32_t)(fifoSize_ - 1);
      outL[i] = fifo_[2 * r]; outR[i] = fifo_[2 * r + 1];
    }
  }

  void clear(int side) { loop_[side].clear(); }
  void retune(int side) { loop_[side].retune(); }
  int underruns() const { return underruns_; }

  Settings set;             // written by the audio thread before process()
  Meters meters[2];         // read by the screen

  // One 64-sample block at 44.1 kHz, the same steps as DualLoopingDelay::processRf on the device.
  void tick(const float *inL, const float *inR, float *outL, float *outR) {
    const float mixT = set.mix, feed = set.feed * set.feed * 1.5f, gain = set.gain * rf::kMaxGain;
    const float grid = 60000.f / set.bpm * 0.001f * rf::kRate / 8.f;     // 1/8 beat in loop samples
    for (int s = 0; s < 2; s++) {
      rf::Loop &L = loop_[s];
      const SideSettings &v = set.side[s];
      const float want = (float)v.delaySteps * grid, most = (float)L.dl.cap - 64.f;
      L.gain = gain;
      L.delay = want < most ? want : most;
      L.semis = (float)v.note + 12.f * (float)v.octave;
      L.stopped = !v.on;
      L.ring = v.ring; L.reverb = v.reverb; L.compStep = v.comp;
      L.filterHarm = v.overtone; L.glideStep = v.glide;
      L.block(kBlock / 2);
      meters[s].clamped = want > most;
      meters[s].delaySeconds = L.delay / rf::kRate;
    }
    float peak[2] = {0.f, 0.f};
    for (int i = 0; i + 1 < kBlock; i += 2) {
      mixS_ += (mixT - mixS_) * 0.004f;
      const float dry = w2::clampf(2.f * (1.f - mixS_), 0, 1), wet = w2::clampf(2.f * mixS_, 0, 1);
      float o[2][2];
      for (int s = 0; s < 2; s++) {
        const float *in = s ? inR : inL;
        const float d0 = in[i], d1 = in[i + 1];
        float a = d0, b = d1;
        if (set.mono) { a = 0.5f * (inL[i] + inR[i]); b = 0.5f * (inL[i + 1] + inR[i + 1]); }
        const float x = 0.5f * (a + b);
        gate_[s] += ((set.side[s].inputOpen ? 1.f : 0.f) - gate_[s]) * 0.004f;
        const float y = loop_[s].step(x * feed * gate_[s]);
        const float y0 = 0.5f * (prev_[s] + y); prev_[s] = y;
        o[s][0] = w2::softClip(a * dry + y0 * wet);
        o[s][1] = w2::softClip(b * dry + y * wet);
        const float m = std::fabs(y); if (m > peak[s]) peak[s] = m;
      }
      outL[i] = o[0][0]; outL[i + 1] = o[0][1];
      outR[i] = o[1][0]; outR[i + 1] = o[1][1];
    }
    for (int s = 0; s < 2; s++) publish(s, peak[s]);
  }

 private:
  // A NaN or infinity from another plugin would otherwise go round the loop for ever.
  static float clean(float x) { return std::isfinite(x) ? w2::clampf(x, -8.f, 8.f) : 0.f; }
  bool feedCore(const float *x) {
    in_[0][(size_t)fill_] = x[0]; in_[1][(size_t)fill_] = x[1];
    if (++fill_ < kBlock) return false;
    fill_ = 0;
    tick(in_[0].data(), in_[1].data(), out_[0].data(), out_[1].data());
    return true;
  }
  void publish(int s, float peak) {
    rf::Loop &L = loop_[s]; Meters &m = meters[s];
    m.hz = L.pubHz.get(); m.filterHz = L.pubFilterHz.get(); m.comp = L.pubComp.get(); m.retunes = L.pubRetunes.get();
    const auto rlx = std::memory_order_relaxed;
    Trace &t = m.trace;
    uint32_t pass = t.pass.load(rlx);
    int bin = t.bin.load(rlx), to = (int)(L.pubPos.get() * (float)Trace::kBins);
    if (to > Trace::kBins - 1) to = Trace::kBins - 1;
    if (to == bin) {
      auto &cell = t.level[(size_t)((pass % Trace::kRings) * Trace::kBins) + (size_t)bin];
      if (peak > cell.load(rlx)) cell.store(peak, rlx);
      return;
    }
    if (to < bin) {                                                         // a new pass: a new ring
      for (int b = bin + 1; b < Trace::kBins; b++) t.level[(size_t)((pass % Trace::kRings) * Trace::kBins + (uint32_t)b)].store(peak, rlx);
      pass++; bin = -1;
      for (int b = 0; b < Trace::kBins; b++) t.level[(size_t)((pass % Trace::kRings) * Trace::kBins + (uint32_t)b)].store(0.f, rlx);
      t.pass.store(pass, rlx);
    }
    for (int b = bin + 1; b <= to; b++) t.level[(size_t)((pass % Trace::kRings) * Trace::kBins + (uint32_t)b)].store(peak, rlx);
    t.bin.store(to, rlx);
  }

  std::vector<int16_t> mem_;
  rf::Sine sine_;
  float apMem_[2][900];
  rf::Loop loop_[2];
  float mixS_ = 0.5f, gate_[2] = {1.f, 1.f}, prev_[2] = {0.f, 0.f};
  int rate_ = kCore, latency_ = kBlock, fill_ = 0, underruns_ = 0;
  std::array<std::array<float, kBlock>, 2> in_{}, out_{};
  Resampler down_, up_;
  std::vector<float> fifo_;
  int fifoSize_ = 1; uint32_t head_ = 0, tail_ = 0;
};

}  // namespace rfp
