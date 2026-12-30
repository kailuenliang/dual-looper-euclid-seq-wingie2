// A small chaotic instrument beside the loops, after Rob Hordijk's Blippoo Box: two oscillators that
// clock and feed each other's shift registers (the "runglers"), and are bent by what comes out.
// Written from Hordijk's description (The Blippoo Box, Leonardo Music Journal 2009).  New here: the
// short clicks, the lock, and that the loops can write the bits.
#pragma once
#include "../../../core/w2_core.h"
#include "../../../apps/dld/recursive.h"
#include "Limiter.h"
#include <cmath>

namespace rfp {

// The scales, in cents above the root.  Chinese ones: five modes of the pentatonic made by stacking pure
// fifths (sanfen sunyi), the guqin tuned in just intonation, and all twelve lu from the same fifths.
struct Scale { const char *name; int n; float cents[12]; };
inline constexpr Scale kScales[] = {
  {"free", 0, {}},
  {"major", 7, {0.f, 200.f, 400.f, 500.f, 700.f, 900.f, 1100.f}},
  {"minor", 7, {0.f, 200.f, 300.f, 500.f, 700.f, 800.f, 1000.f}},
  {"major pentatonic", 5, {0.f, 200.f, 400.f, 700.f, 900.f}},
  {"minor pentatonic", 5, {0.f, 300.f, 500.f, 700.f, 1000.f}},
  {"just major", 7, {0.f, 203.91f, 386.31f, 498.04f, 701.96f, 884.36f, 1088.27f}},
  {"just minor", 7, {0.f, 203.91f, 315.64f, 498.04f, 701.96f, 813.69f, 1017.6f}},
  {"harmonic series", 8, {0.f, 203.91f, 386.31f, 551.32f, 701.96f, 840.53f, 968.83f, 1088.27f}},
  {"gong", 5, {0.f, 203.91f, 407.82f, 701.96f, 905.87f}},
  {"shang", 5, {0.f, 203.91f, 498.04f, 701.96f, 996.09f}},
  {"jue", 5, {0.f, 294.13f, 498.04f, 792.18f, 996.09f}},
  {"zhi", 5, {0.f, 203.91f, 498.04f, 701.96f, 905.87f}},
  {"yu", 5, {0.f, 294.13f, 498.04f, 701.96f, 996.09f}},
  {"guqin, just", 5, {0.f, 203.91f, 386.31f, 701.96f, 884.36f}},
  {"twelve lu", 12, {0.f, 113.69f, 203.91f, 317.6f, 407.82f, 521.51f, 611.73f, 701.96f, 815.64f, 905.87f, 1019.55f, 1109.78f}},
};
inline constexpr int kScaleCount = (int)(sizeof kScales / sizeof kScales[0]);
// The nearest note of a scale.  Root: semitones above C, the C of the loops.
inline float toScale(float hz, int scale, int root) {
  if (scale <= 0 || scale >= kScaleCount) return hz;
  const Scale &s = kScales[scale];
  const float base = rf::kBaseHz * rf::pow2f((float)root / 12.f);
  float at = 1200.f * rf::log2f_(hz / base), octave = 0.f;
  while (at < 0.f) { at += 1200.f; octave -= 1.f; }
  while (at >= 1200.f) { at -= 1200.f; octave += 1.f; }
  float best = 1200.f;                  // the root an octave up
  for (int i = 0; i < s.n; i++) if (std::fabs(s.cents[i] - at) < std::fabs(best - at)) best = s.cents[i];
  return base * rf::pow2f(octave + best / 1200.f);
}

struct BlippooSettings {
  bool on = false;
  float rate1 = 0.41f, rate2 = 0.45f;   // 0.1 Hz .. 5 kHz
  float chaos = 0.5f;                   // how far the registers bend the oscillators and filters
  float lock = 0.f;                     // 0 = always new bits, 1 = the last eight go round
  float body = 0.2f;                    // dry clicks .. ringing .. the Blippoo's twin peak filter
  float pitch = 0.5f;
  float pins = 0.f;                     // how much it moves the pins between the loops
  float level = 0.6f;
  float gate = 0.f;                     // 0 = no low pass gate, then from a short pluck to a long one
  int scale = 0, root = 0;              // kScales, semitones above C
};
// What the loops do to it, once per sample.
struct BlippooEar { float bits = 0.f, pitch = 0.f, rate = 0.f, hush = 1.f, sound = 0.f; };   // pitch, rate in octaves

class Blippoo {
 public:
  static constexpr float kSr = (float)w2::kSampleRate;
  static float hz(float v) { return 0.1f * rf::pow2f(15.6f * w2::clampf(v, 0.f, 1.f)); }

  void reset() { *this = Blippoo(); }
  uint32_t bits1() const { return r1_; }
  uint32_t bits2() const { return r2_; }
  float env() const { return env_; }

  void run(const BlippooSettings &s, const BlippooEar &ear, float &left, float &right) {
    // everything a hand can move glides, so knobs don't click
    const float k = 0.002f;
    level_ += ((s.on ? s.level : 0.f) - level_) * k; body_ += (s.body - body_) * k; pitch_ += (s.pitch - pitch_) * k;
    gated_ += (w2::clampf(s.gate * 20.f, 0.f, 1.f) - gated_) * k; if (s.gate <= 0.f && gated_ < 1e-4f) gated_ = 0.f;
    const float d1 = dac(r1_), d2 = dac(r2_), far = 3.f * s.chaos;
    if (--slow_ <= 0) {                 // the exponentials: every 8 samples is plenty
      slow_ = 8;
      base1_ = hz(s.rate1) / kSr; base2_ = hz(s.rate2) / kSr;
      const float up = rf::pow2f(w2::clampf(ear.rate, -5.f, 5.f));
      inc1_ = w2::clampf(base1_ * up * rf::pow2f(far * (0.75f * d2 + 0.4f * held_)), 0.f, 0.27f);
      inc2_ = w2::clampf(base2_ * up * rf::pow2f(far * (0.75f * d1 - 0.4f * held_)), 0.f, 0.27f);
      twin_ = w2::clampf((body_ - 0.45f) * 2.6f, 0.f, 1.f);
      centre_ = 120.f * rf::pow2f(6.f * pitch_ + w2::clampf(ear.pitch, -4.f, 4.f));
      if (twin_ > 0.f) { peak1_.tune(toScale(centre_ * 0.7f * rf::pow2f(far * 0.5f * (d1 - 0.4f * held_)), s.scale, s.root)); peak2_.tune(toScale(centre_ * 2.1f * rf::pow2f(far * 0.5f * (d2 + 0.4f * held_)), s.scale, s.root)); }
      if (gated_ > 0.f) { const float fall = 1.f / (0.03f * rf::pow2f(6.f * s.gate) * kSr); gate1_.set(fall, body_); gate2_.set(fall, body_); }
    }
    const bool rise1 = tick(ph1_, inc1_), rise2 = tick(ph2_, inc2_);
    const float t1 = tri(ph1_), t2 = tri(ph2_);
    // Each oscillator clocks one register and writes into the other.  The loops are mixed in before the
    // decision "high or low".  The lock is the chance that the oldest bit goes
    // round again instead; at the top nothing new gets in and the last eight repeat.
    if (rise1) r2_ = shift(r2_, t2 + ear.bits, s.lock);
    if (rise2) r1_ = shift(r1_, t1 + ear.bits, s.lock);
    const bool above = t1 > t2;
    if (above != above_) { held_ = s.lock >= 0.99f ? held_ : t2; above_ = above; }

    // clicks: every tick of an oscillator strikes one of two ringing bodies
    float tick = 0.f;
    if (rise1 && (r1_ & 2u)) { const float f = toScale(centre_ * rf::pow2f(far * 0.6f * dac(r1_)), s.scale, s.root), how = 0.55f + 0.45f * dac(r2_); strike(ring1_, f, how); gate1_.strike(f, how); tick += 0.5f; }
    if (rise2 && (r2_ & 4u)) { const float f = toScale(centre_ * 2.9f * rf::pow2f(far * 0.4f * dac(r2_)), s.scale, s.root), how = 0.5f + 0.4f * dac(r1_); strike(ring2_, f, how); gate2_.strike(f, how); tick -= 0.4f; }
    const float a = ring1_.run(0.12f * ear.sound), b = ring2_.run(0.12f * ear.sound);
    tick_ = 0.6f * tick_ + tick;        // the tap itself, half a millisecond
    float l = a + 0.35f * b + 0.35f * tick_, r = 0.35f * a + b + 0.35f * tick_;
    float x1 = a + 0.35f * tick_, x2 = b + 0.35f * tick_, keep = 1.f;   // what goes into the two gates
    if (twin_ > 0.f) {                  // the Blippoo: pulses where the triangles cross, into two peaks, one minus the other
      const float x = (above ? 0.55f : -0.55f) + ear.sound, p = peak1_.run(x), q = peak2_.run(x), dry = 1.f - 0.75f * twin_;
      l = l * dry + twin_ * 0.6f * (p - 0.7f * q); r = r * dry + twin_ * 0.6f * (0.7f * p - q);
      keep = dry; x1 = x1 * dry + twin_ * 0.8f * p; x2 = x2 * dry - twin_ * 0.8f * q;
    }
    if (gated_ > 0.f) {                 // each click opens its own gate, on its own note
      const float even = 0.85f / (1.f + 1.8f * s.gate);   // long notes pile up: keep them as loud as short ones
      const float y1 = even * gate1_.run(x1, keep), y2 = even * gate2_.run(x2, keep);
      l += gated_ * (y1 + 0.35f * y2 - l); r += gated_ * (0.35f * y1 + y2 - r);
    }
    hush_ += (ear.hush - hush_) * 0.001f;
    const float g = (2.2f + 1.2f * twin_) * level_ * level_ * hush_;
    left = dcL_.run(l) * g; right = dcR_.run(r) * g;
    limit_.run(left, right);            // loud stays clean
    const float m = 0.5f * (std::fabs(left) + std::fabs(right));
    env_ += (m - env_) * (m > env_ ? 0.02f : 0.0004f);
  }

 private:
  struct Ring {                         // a decaying rotation: can't blow up when its pitch jumps
    float u = 0.f, v = 0.f, c = 1.f, s = 0.f;
    float run(float x) { const float n = c * u - s * v + x; v = s * u + c * v; u = n; if (std::fabs(u) + std::fabs(v) < 1e-9f) u = v = 0.f; return v; }
  };
  struct Peak {                         // three poles, close to ringing by itself
    float a = 0.f, b = 0.f, c = 0.f, g = 0.05f, h = 1.f, k = 0.1f;
    void tune(float f) { const double w = 3.14159265358979 * (double)w2::clampf(f, 20.f, 9000.f) / (double)kSr; g = (float)(std::sin(w) / std::cos(w)); h = 1.f / (1.f + g * (g + kDamp)); k = w2::clampf(2.f * g, 0.f, 1.f); }
    float run(float x) { const float hp = (x - (kDamp + g) * a - b) * h, bp = g * hp + a; a = g * hp + bp; const float lp = g * bp + b; b = g * bp + lp; c += (lp - c) * k; a = w2::clampf(a, -8.f, 8.f); b = w2::clampf(b, -8.f, 8.f); return w2::softClip(0.6f * c); }
    static constexpr float kDamp = 0.07f;
  };
  // A low pass gate in the manner of the Buchla 292: a lamp lights a cell, and the cell turns the sound down
  // and makes it darker at once.  The cell answers fast and lets go slowly, more slowly the darker it is.
  struct Gate {
    float lamp = 0.f, v = 0.f, ph = 0.f, inc = 0.f, fall = 1e-4f, fold = 1.f, g = 0.f, lp1 = 0.f, lp2 = 0.f;
    void strike(float hz, float how) { inc = w2::clampf(hz, 20.f, 12000.f) / kSr; lamp = how; }
    void set(float f, float body) {
      fall = f;
      fold = 1.f + (0.3f + 0.35f * w2::clampf(2.f * body, 0.f, 1.f)) * w2::clampf(1.5f - inc * kSr / 2500.f, 0.f, 1.f);   // folded sine, plain near the top
      const float w = 3.1415927f * 60.f * rf::pow2f(7.5f * w2::clampf(v, 0.f, 1.f)) / kSr, t = w * (1.f + w * w * 0.33f);
      g = t / (1.f + t);
    }
    float run(float x, float keep) {
      lamp *= 0.9975f;                  // 9 ms
      if (lamp > v) v += (lamp - v) * 0.03f; else v -= v * fall * (0.4f + 1.6f * v);
      if (v < 1e-5f) v = 0.f;
      ph += inc; if (ph >= 1.f) ph -= 1.f;
      const float t = tri(ph), s = fold * t * (1.5f - 0.5f * t * t);
      x += 0.7f * keep * s * (1.5f - 0.5f * s * s);
      const float d1 = (x - lp1) * g, a = lp1 + d1; lp1 = a + d1;
      const float d2 = (a - lp2) * g, b = lp2 + d2; lp2 = b + d2;
      if (std::fabs(lp1) + std::fabs(lp2) < 1e-12f) lp1 = lp2 = 0.f;
      return 1.2f * b * v;
    }
  };
  struct Dc { float x1 = 0.f, y = 0.f; float run(float x) { y = x - x1 + 0.9985f * y; x1 = x; return y; } };

  static float dac(uint32_t r) { return (float)((r >> 7 & 1u) + (r >> 6 & 1u) * 2u + (r >> 5 & 1u) * 4u) * (2.f / 7.f) - 1.f; }   // the last three bits: eight steps, -1..1
  static float tri(float p) { return p < 0.5f ? 4.f * p - 1.f : 3.f - 4.f * p; }
  static bool tick(float &p, float inc) { p += inc; if (p < 1.f) return false; p -= 1.f; return true; }
  uint32_t shift(uint32_t r, float v, float lock) {
    dice_ ^= dice_ << 13; dice_ ^= dice_ >> 17; dice_ ^= dice_ << 5;
    const bool fresh = lock < 0.99f && (float)(dice_ >> 8) * (1.f / 16777216.f) >= lock;
    return ((r << 1) | (fresh ? (v > 0.f ? 1u : 0u) : (r >> 7 & 1u))) & 255u;
  }
  void strike(Ring &r, float f, float how) {
    const float seconds = 0.003f * rf::pow2f(8.f * body_ + 1.2f * (how - 0.5f));
    const float w = 6.2831853f * w2::clampf(f, 30.f, 14000.f) / kSr, q = rf::pow2f(-9.97f / (seconds * kSr));
    r.c = q * (float)std::cos((double)w); r.s = q * (float)std::sin((double)w);
    r.u = 0.3f * r.u + how;             // a new strike damps what was still ringing
    r.v *= 0.3f;
  }
  float ph1_ = 0.f, ph2_ = 0.37f, inc1_ = 0.f, inc2_ = 0.f, base1_ = 0.f, base2_ = 0.f, held_ = 0.f, centre_ = 900.f, twin_ = 0.f;
  float level_ = 0.f, body_ = 0.2f, pitch_ = 0.5f, hush_ = 1.f, gated_ = 0.f, env_ = 0.f, tick_ = 0.f;
  uint32_t r1_ = 0x65, r2_ = 0x9a, dice_ = 0x2545f491;
  bool above_ = false; int slow_ = 0;
  Ring ring1_, ring2_; Peak peak1_, peak2_; Gate gate1_, gate2_; Dc dcL_, dcR_; Limiter limit_;
};

}  // namespace rfp
