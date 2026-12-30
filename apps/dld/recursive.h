// Recursive Feedback mode — after Jaap Vink's feedback patch (GRM, Institute of Sonology).
//
// One loop per side, run at 22.05 kHz:
//
//   input --+--> DELAY --> RING MOD --> REVERB --> FILTER --> VCA --+--> output
//           ^              (x carrier)                   |
//           +-------------- back into the delay ---------+
//
// An envelope follower watches the VCA output and turns the VCA down as the loop gets
// louder (an inverted follower = a compressor), so the loop regulates itself instead of
// screaming.  When the follower rises past a threshold, a comparator fires a sample and
// hold that retunes the ring mod carrier to a new free pitch.  A tiny noise floor in the
// reverb seeds the loop, like the hiss of Vink's tape machine and spring tank.
// The FILTER (off until you pick an overtone) is a resonant band-pass inside the loop: only
// the partials near it keep sustaining, and it glides very slowly to the overtone you pick,
// after Eliane Radigue's slow filter drones on the ARP 2500.
#pragma once
#include "../../core/w2_core.h"

namespace rf {

// ------------------------------------------------------------------ libc-free maths
inline float pow2f(float x) {
  if (x < -30.f) return 0.f;
  if (x > 30.f) x = 30.f;
  int i = (int)x; if ((float)i > x) i--;
  float f = x - (float)i;
  float p = 1.f + f * (0.6951786f + f * (0.2262069f + f * 0.0782515f));   // 2^f on [0, 1)
  uint32_t u; __builtin_memcpy(&u, &p, 4);
  u += (uint32_t)i << 23;
  __builtin_memcpy(&p, &u, 4);
  return p;
}
inline float log2f_(float x) {
  if (x <= 1e-30f) return -100.f;
  uint32_t u; __builtin_memcpy(&u, &x, 4);
  int e = (int)((u >> 23) & 255) - 127;
  u = (u & 0x7fffff) | 0x3f800000;
  float m; __builtin_memcpy(&m, &u, 4);
  // the polynomial is ln(m) on [1, 2); x 1/ln 2 = log2(m)
  return (float)e + 1.44269504f * (-1.7417939f + (2.8212026f + (-1.4699568f + (0.44717955f - 0.056570851f * m) * m) * m) * m);
}
inline float dbf(float gain) { return 6.0206f * log2f_(gain); }
// tan(x) for 0 <= x < 1.4 (Pade approximant, error < 1e-5 below 1.3)
inline float tanf_(float x) {
  float x2 = x * x;
  return x * (135135.f - x2 * (17325.f - x2 * (378.f - x2))) / (135135.f - x2 * (62370.f - x2 * (3150.f - 28.f * x2)));
}

struct Sine {
  float t[513];
  Sine() {
    const float pi = 3.14159265358979f;
    for (int i = 0; i <= 512; i++) {
      float x = 2.f * pi * (float)i / 512.f;
      if (x > pi) x -= 2.f * pi;
      float x2 = x * x, term = x, s = x;
      for (int k = 1; k < 10; k++) { term *= -x2 / (float)((2 * k) * (2 * k + 1)); s += term; }
      t[i] = s;
    }
  }
  float at(float ph) const {   // ph in [0, 1)
    float p = ph * 512.f; int i = (int)p; if (i > 511) i = 511; if (i < 0) i = 0;
    float f = p - (float)i;
    return t[i] + (t[i + 1] - t[i]) * f;
  }
};

struct Noise {
  uint32_t s = 0x2545f491;
  uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
  float bipolar() { return (float)(int32_t)next() * (1.f / 2147483648.f); }   // -1..1
};

// ------------------------------------------------------------------ 16-bit delay line over 8 KB chunks
struct Delay16 {
  static const int kSpc = w2::kChunkBytes / 2;   // samples per chunk
  static const int kMax = 64;
  int16_t *c[kMax];
  int n = 0;
  uint32_t cap = 0, w = 0;
  void setChunks(uint8_t *const *p, int k) {
    n = 0;
    for (int i = 0; i < k && n < kMax; i++) if (p[i]) c[n++] = (int16_t *)p[i];
    cap = (uint32_t)n * kSpc;
    clear();
  }
  void clear() { for (int i = 0; i < n; i++) __builtin_memset(c[i], 0, w2::kChunkBytes); w = 0; }
  void release() { n = 0; cap = 0; w = 0; }   // the chunks go back to the looper
  inline void write(float x) {
    if (!cap) return;
    float v = w2::clampf(x, -1.f, 1.f) * 32767.f;
    uint32_t i = w % cap;
    c[i / kSpc][i % kSpc] = (int16_t)(v < 0 ? v - 0.5f : v + 0.5f);
    w++;
  }
  inline float at(uint32_t i) const { i %= cap; return c[i / kSpc][i % kSpc] * (1.f / 32768.f); }
  // the sample written d samples ago (d >= 1, fractional = interpolated)
  inline float read(float d) const {
    if (!cap) return 0.f;
    int32_t di = (int32_t)d; float f = d - (float)di;
    uint32_t i = w - (uint32_t)di;
    float a = at(i), b = at(i - 1);
    return a + (b - a) * f;
  }
};

// Schroeder allpass: smears the sound without changing its overall level.
struct Allpass {
  float *buf = nullptr; int len = 0, i = 0;
  void setup(float *b, int l) { buf = b; len = l; i = 0; clear(); }
  void clear() { for (int k = 0; k < len; k++) buf[k] = 0.f; }
  inline float process(float x, float g) {
    float d = buf[i];
    float v = x + g * d;
    buf[i] = v;
    if (++i >= len) i = 0;
    return d - g * v;
  }
};

// ------------------------------------------------------------------ one side's loop
static const float kRate = 22050.f;          // the loop runs at half the audio rate
static const float kBaseHz = 261.63f;        // key C, octave switch in the middle = C4
static const float kMaxGain = 3.5f;          // middle fader at the top
static const int kCompSteps = 4;             // COMP: light, medium, hard, max
inline float compK(int step) { static const float k[kCompSteps] = {1.f, 3.f, 7.f, 15.f}; return k[step < 0 ? 0 : step % kCompSteps]; }
static const float kSwellOn = 1.2f, kSwellOff = 1.1f;   // comparator: fires when the level swells 40 % over
                                                        // its slow average, re-arms below 10 % over
static const float kFloor = 0.02f;           // ...and only once the loop is clearly sounding
static const float kRetuneRange = 12.f;
static const float kFilterMax = 8800.f;        // FILTER: highest band-pass centre (0.4 x the loop rate)
static const float kFilterK = 1.f / 8.f;     // FILTER: 1/Q, Q = 8 (resonant, it sings)
static const float kDrift = 0.f;             // slow carrier drift in semitones (0 = off: Kai heard it as a constant wobble)      // sample and hold: up to an octave up or down (free pitch)

// What other loops do to this one (the plugin's cross modulation).  The Wingie2 doesn't use it:
// step(in) compiles without any of it.
struct Cross {
  float tone = 0.f, blend = 0.f;   // another loop's sound instead of the sine carrier, and how much
  float pitch = 1.f;               // multiplies the carrier's frequency
  float gain = 1.f;                // multiplies the VCA
  float time = 1.f;                // multiplies the delay time
  float feed = 0.f;                // sound added to what goes into the delay
};

class Loop {
 public:
  Delay16 dl;
  // settings, written by the app once per block (audio core)
  float gain = 0.f;          // VCA base gain (middle fader), 0..3.5
  float delay = 8820.f;      // delay time in loop samples (22.05 kHz)
  float semis = 0.f;         // carrier pitch from key + octave, semitones above C4
  bool fade = false;         // new delay time: false = glides like tape (repitches), true = crossfades (keeps the pitch)
  bool stopped = false;      // PLAY off: the loop dies away and the output is muted
  float ring = 0.5f;         // ring mod amount: 0 = plain echo, 1 = full ring mod every pass
  float reverb = 0.6f;       // reverb amount in the loop, 0..1
  int compStep = 1;          // compressor strength, see compK()
  int filterHarm = 0;        // FILTER: 0 = open (off), 1..12 = band-pass on that overtone of the carrier
  int glideStep = 1;         // FILTER glide: 0 = 2 s, 1 = 20 s, 2 = 60 s
  // published to the control core
  w2::Shared<int32_t> pubRetunes;   // bumps on every carrier retune (LED blink)
  w2::Shared<float> pubComp;        // compressor gain now (1 = no reduction)
  w2::Shared<float> pubHz;          // carrier frequency now
  w2::Shared<float> pubPos;         // 0..1 through the delay time
  w2::Shared<float> pubFilterHz;    // where the filter is now (0 = open)

  void setup(const Sine *s, float *apMem, const int *apLen, uint32_t seed) {
    sine_ = s;
    for (int k = 0; k < 4; k++) { ap_[k].setup(apMem, apLen[k]); apMem += apLen[k]; }
    noise_.s = seed; lfoPh_ = (float)(seed & 255) / 256.f;
    clear();
  }
  // CLEAR: silence the delay, the reverb and the follower; the carrier keeps its pitch
  void clear() {
    dl.clear();
    for (int k = 0; k < 4; k++) ap_[k].clear();
    env_ = 0; slow_ = 0; lp_ = 0; hpX_ = 0; hpY_ = 0; out_ = 0; armed_ = true;
    ic1_ = 0; ic2_ = 0;
  }
  void retune() {
    offTarget_ = noise_.bipolar() * kRetuneRange;
    retunes_++;
  }
  // Once per block: glide the carrier pitch and the retune offset, update the slow drift.
  void block(int n) {
    // LFO: slow triangle, about 0.1 Hz, +-0.5 semitone (the second FUG in Vink's diagram)
    lfoPh_ += 0.1f * n / kRate; if (lfoPh_ >= 1.f) lfoPh_ -= 1.f;
    float tri = lfoPh_ < 0.5f ? 4.f * lfoPh_ - 1.f : 3.f - 4.f * lfoPh_;
    const float glide = n / (0.02f * kRate);        // ~20 ms glide
    off_ += (offTarget_ - off_) * (glide > 1.f ? 1.f : glide);
    curSemis_ += (semis - curSemis_) * (glide > 1.f ? 1.f : glide);
    float hz = kBaseHz * pow2f((curSemis_ + off_ + kDrift * tri) / 12.f);
    inc_ = hz / kRate;
    float sm = n / (0.03f * kRate); if (sm > 1.f) sm = 1.f;   // fader moves glide over ~30 ms
    ringS_ += (w2::clampf(ring, 0, 1) - ringS_) * sm;
    revS_ += (w2::clampf(reverb, 0, 1) - revS_) * sm;
    compK_ = compK(compStep);
    // FILTER: glide (in octaves) towards the picked overtone of the carrier's key pitch (not
    // the retuned carrier, so the drone's overtone stays put while the ring mod wanders)
    {
      const bool on = filterHarm > 0;
      if (on) {
        float hz = kBaseHz * pow2f(curSemis_ / 12.f) * (float)filterHarm;
        if (hz > kFilterMax) hz = kFilterMax;
        float tgt = log2f_(hz);
        if (fAmt_ < 0.001f) fLog_ = tgt;                 // switching on: start right on it
        static const float tc[3] = {2.f / 3.f, 20.f / 3.f, 60.f / 3.f};   // ~95 % of the way in 2 / 20 / 60 s
        float k = n / (tc[glideStep < 0 ? 0 : (glideStep > 2 ? 2 : glideStep)] * kRate);
        fLog_ += (tgt - fLog_) * (k > 1.f ? 1.f : k);
      }
      float a = n / (1.5f * kRate);                       // filter fades in / out over ~1.5 s
      fAmt_ += ((on ? 1.f : 0.f) - fAmt_) * (a > 1.f ? 1.f : a);
      const float fc = pow2f(fLog_);
      fG_ = tanf_(3.14159265f * fc / kRate);
      fA1_ = 1.f / (1.f + fG_ * (fG_ + kFilterK));
      pubFilterHz.set(on || fAmt_ > 0.01f ? fc : 0.f);
    }
    if (delay > (float)dl.cap - 4.f) delay = (float)dl.cap - 4.f;
    if (delay < 32.f) delay = 32.f;
    pubRetunes.set(retunes_); pubComp.set(comp_); pubHz.set(hz);
    pubPos.set(w2::clampf((float)(dl.w % (uint32_t)(dCur_ > 1 ? dCur_ : 1)) / (dCur_ > 1 ? dCur_ : 1), 0, 1));
  }
  // One loop sample.  `in` = what comes in (input or held loop, already scaled by the feed fader).
  inline float step(float in) { return run<false>(in, Cross()); }
  inline float step(float in, const Cross &x) { return run<true>(in, x); }
  template <bool X> inline float run(float in, const Cross &x) {
    if (dCur_ <= 0.f) dCur_ = delay;
    float d;
    if (fade || fadeAt_ > 0.f) {                    // a second read head fades in at the new time
      const float want = X ? w2::clampf(delay * x.time, 32.f, (float)dl.cap - 4.f) : delay;
      if (fadeAt_ <= 0.f && w2::absf(want - dCur_) > 2.f) { dNew_ = want; fadeAt_ = 1.f; }
      d = dl.read(dCur_);
      if (fadeAt_ > 0.f) {
        fadeAt_ -= 1.f / (0.06f * kRate);
        const float t = fadeAt_ > 0.f ? 1.f - fadeAt_ : 1.f;
        d += (dl.read(dNew_) - d) * t * t * (3.f - 2.f * t);
        if (fadeAt_ <= 0.f) { fadeAt_ = 0.f; dCur_ = dNew_; }
      }
    } else {
      dCur_ += (delay - dCur_) * 0.0005f;           // time changes glide like tape
      d = dl.read(X ? w2::clampf(dCur_ * x.time, 32.f, (float)dl.cap - 4.f) : dCur_);
    }
    ph_ += X ? w2::clampf(inc_ * x.pitch, 0.f, 0.95f) : inc_; if (ph_ >= 1.f) ph_ -= 1.f;
    float sn = sine_->at(ph_);
    if (X) sn += (x.tone - sn) * x.blend;
    float r = d * (1.f - ringS_ + ringS_ * sn);   // ring mod (AC-MUP), blended with the plain echo
    float a = r + noise_.bipolar() * 3e-4f;         // reverb seeds the loop with tiny grains of noise
    const float g = 0.3f + 0.4f * revS_;            // more reverb = longer smear too
    for (int k = 0; k < 4; k++) a = ap_[k].process(a, g);
    float v = (1.f - revS_) * r + revS_ * a;        // reverb (REV)
    {   // FILTER: resonant band-pass (TPT state variable, unity gain at the peak)
      float v1 = (ic1_ + fG_ * (v - ic2_)) * fA1_;
      float v2 = ic2_ + fG_ * v1;
      ic1_ = 2.f * v1 - ic1_; ic2_ = 2.f * v2 - ic2_;
      v += fAmt_ * (kFilterK * v1 - v);
    }
    float gt = stopped ? 0.f : gain;
    gS_ += (gt - gS_) * 0.002f;
    comp_ = 1.f / (1.f + compK_ * env_);            // inverted follower drives the VCA
    out_ = w2::softClip(X ? v * gS_ * comp_ * x.gain : v * gS_ * comp_);           // VCA (V-AMM) with soft saturation
    float e = w2::absf(out_);                       // envelope follower (AMD): fast rise, slow fall
    env_ += (e - env_) * (e > env_ ? 0.045f : 0.0003f);
    // comparator (DCT) + sample and hold (T-SAH): a new carrier pitch when the loop swells
    if (since_ < 100000) since_++;
    slow_ += (env_ - slow_) * 0.00003f;             // ~1.5 s average of the level
    if (!armed_ && env_ < slow_ * kSwellOff) armed_ = true;
    if (armed_ && env_ > slow_ * kSwellOn + kFloor && since_ > (int)(0.1f * kRate)) { armed_ = false; since_ = 0; retune(); }
    // back into the delay: plus the input, DC blocked and darkened like a BBD or tape
    float w = out_ + (stopped ? 0.f : (X ? in + x.feed : in));
    float y = w - hpX_ + 0.995f * hpY_; hpX_ = w; hpY_ = y;
    lp_ += (y - lp_) * 0.82f;
    dl.write(lp_);
    gate_ += ((stopped ? 0.f : 1.f) - gate_) * 0.002f;
    return out_ * gate_ * 2.f;                  // make-up gain for the monitor output
  }
  float env() const { return env_; }
  float out() const { return out_; }           // the VCA output, before the make-up gain

 private:
  const Sine *sine_ = nullptr;
  Allpass ap_[4];
  Noise noise_;
  float dCur_ = 0, dNew_ = 0, fadeAt_ = 0, ph_ = 0, inc_ = 0.01f, env_ = 0, comp_ = 1, out_ = 0, gS_ = 0, gate_ = 1;
  float lp_ = 0, hpX_ = 0, hpY_ = 0, slow_ = 0;
  float ringS_ = 0.5f, revS_ = 0.6f, compK_ = 3.f;
  float off_ = 0, offTarget_ = 0, curSemis_ = 0, lfoPh_ = 0;
  bool armed_ = true; int since_ = 100000;
  float fLog_ = 9.f, fAmt_ = 0.f, fG_ = 0.1f, fA1_ = 1.f, ic1_ = 0, ic2_ = 0;   // FILTER state
  int32_t retunes_ = 0;
};

}  // namespace rf
