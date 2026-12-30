// The Wingie2's Recursive Feedback mode as a plugin engine (no JUCE in here, so it can be tested alone).
//
// The loop itself is apps/dld/recursive.h, the very file the Wingie2 firmware is built from.  What this
// adds is what dld.h does around it on the device (input feed, mono, close input, dry / wet mix), a
// sample-rate converter, because the loop only runs at 44.1 / 22.05 kHz, and up to eight loops that
// can modulate each other.  With two loops and Cross at zero it is exactly the Wingie2.
#pragma once
#include <array>
#include <atomic>
#include <cmath>
#include <cstdint>
#include <memory>
#include <vector>
#include "../../../apps/dld/recursive.h"
#include "Resampler.h"
#include "Blippoo.h"

namespace rfp {

static constexpr int kMaxLoops = 8;

// How one loop acts on another.
enum Link : uint8_t {
  OFF = 0,
  AUTO,     // follows Character: level and pitch drift when slow, FM and tone when fast
  TONE,     // the source's sound replaces the sine in the ring modulator
  PITCH,    // the source moves the carrier: slow drift .. FM (Character)
  LEVEL,    // the source's swell pushes this loop down, then lets go
  TIME,     // the source bends the delay time, like tape
  FEED,     // the source's sound goes into the delay
  LINKS
};
enum Outputs { STEREO_MIX = 0, IN_PAIRS, SEPARATE };   // what the main output carries: all loops, loops 1 + 2, loop 1
enum Patch { RING = 0, PAIRS, ALL, OWN, PATCHES };
using Matrix = std::array<std::array<uint8_t, kMaxLoops>, kMaxLoops>;   // [from][to]
using Amounts = std::array<std::array<float, kMaxLoops>, kMaxLoops>;    // [from][to], 0..1: how strong each connection is

inline void fillPatch(Matrix &m, int patch, int loops) {
  if (patch == OWN) return;
  for (int a = 0; a < kMaxLoops; a++) for (int b = 0; b < kMaxLoops; b++) {
    bool on = a != b && a < loops && b < loops;
    if (patch == RING) on = on && b == (a + 1) % loops;
    if (patch == PAIRS) on = on && (a ^ 1) == b;
    m[(size_t)a][(size_t)b] = on ? AUTO : OFF;
  }
}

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
// How strong each kind of cross modulation is.  The plugin uses these numbers as they are; the browser
// prototype (prototype/) has sliders for them.
struct Tune {
  float push = 0.92f;        // level: how far a swell pushes the others down, 0..1
  float drift = 7.f;         // pitch, slow: semitones
  float fm = 2.f;            // pitch, fast: FM depth
  float bend = 0.08f;        // time: share of the delay time
  float feed = 0.6f;         // feed: level
  float tire = 6.f;          // seconds until a loop that stays loud loosens its grip
};
struct Settings {
  float mix = 0.5f, gain = 0.6f, feed = 0.82f;   // the three faders, 0..1
  bool mono = true;
  float bpm = 150.f;
  int loops = 2;
  float cross = 0.f, character = 0.3f;
  bool fade = false;         // a new delay time: false = glides like tape and repitches, true = crossfades
  float restless = 0.f;      // 0 = the loops do as they are told; up: they move on when they settle, and steer each other
  Matrix matrix{};
  Amounts amount{};
  int outputs = STEREO_MIX;
  std::array<bool, kMaxLoops> inMix{};   // stereo mix: this loop is part of it (if not, it is only on its own output)
  bool dryApart = false;     // the outputs of single loops carry the loop alone; the input is only in the main output
  Tune tune;
  // The Blippoo beside the loops.  Its pins use the same kinds; the cross knob is only for loops among themselves.
  BlippooSettings blip;
  std::array<uint8_t, kMaxLoops> fromBlip{}, toBlip{};            // kinds: it acts on loop n, loop n acts on it
  std::array<float, kMaxLoops> fromBlipAmount{}, toBlipAmount{};
  SideSettings side[kMaxLoops];
  Settings() { inMix.fill(true); for (auto &row : amount) row.fill(1.f); fromBlipAmount.fill(1.f); toBlipAmount.fill(1.f); }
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
  static constexpr int kMaxOuts = 2 + kMaxLoops + 2, kBlipOut = 2 + kMaxLoops;   // main, the loops, the Blippoo
  static constexpr int kCore = w2::kSampleRate, kBlock = w2::kBlock;
  static constexpr int kChunks = rf::Delay16::kMax;                       // 11.9 s a side (the Wingie2 has ~1.5 s)

  Engine() : mem_((size_t)(kMaxLoops * kChunks * w2::kChunkBytes / 2), (int16_t)0) {
    static const int apLen[kMaxLoops][4] = {{113, 167, 241, 359}, {127, 179, 263, 331},   // these two as in dld.h
      {109, 173, 251, 347}, {131, 181, 239, 373}, {103, 163, 257, 367}, {137, 191, 229, 337}, {107, 199, 269, 353}, {139, 157, 233, 379}};
    for (int s = 0; s < kMaxLoops; s++) {
      uint8_t *c[kChunks];
      for (int i = 0; i < kChunks; i++) c[i] = (uint8_t *)mem_.data() + (size_t)(s * kChunks + i) * w2::kChunkBytes;
      loop_[s].setup(&sine_, apMem_[s], apLen[s], 0x1234567u + 7919u * (uint32_t)s);
      loop_[s].dl.setChunks(c, kChunks);
      loop_[s].clear();
    }
    prepare(kCore);
  }

  // Changing the sample rate keeps whatever is going round in the loops.
  // direct: also give every loop by itself, after the two main outputs.
  void prepare(int hostRate, bool direct = false) {
    rate_ = hostRate; outs_ = direct ? kMaxOuts : 2;
    fill_ = 0;
    for (auto &b : in_) b.fill(0.f);
    for (auto &b : out_) b.fill(0.f);
    if (rate_ == kCore) { latency_ = kBlock; return; }
    down_.prepare(rate_, kCore, 2);
    up_.prepare(kCore, rate_, outs_);
    // enough delay that an output sample is always ready: both filters plus one core block
    latency_ = (int)std::ceil((double)(up_.halfLength() + 1 + kBlock) * rate_ / kCore) + down_.halfLength() + 2;
    fifoSize_ = 1; while (fifoSize_ < latency_ * 2 + 1024) fifoSize_ <<= 1;
    fifo_.assign((size_t)(outs_ * fifoSize_), 0.f);
    head_ = (uint32_t)latency_; tail_ = 0;
  }
  int latency() const { return latency_; }

  // Real-time safe.  out[0], out[1] = main output, out[2] .. out[9] = loops 1 to 8, out[10], out[11] = the Blippoo
  // (if prepare() was told so; the Blippoo is in no other output).
  // The outputs may be the same memory as the inputs.
  void process(const float *inL, const float *inR, float *const *out, int n) {
    if (rate_ == kCore) {
      for (int i = 0; i < n; i++) {
        const float x[2] = {clean(inL[i]), clean(inR[i])};
        for (int c = 0; c < outs_; c++) out[c][i] = out_[(size_t)c][(size_t)fill_];
        feedCore(x);
      }
      return;
    }
    for (int i = 0; i < n; i++) {
      float x[2] = {clean(inL[i]), clean(inR[i])}, y[2];
      down_.push(x);
      while (down_.pull(y)) if (feedCore(y)) {
        for (int k = 0; k < kBlock; k++) {
          float c[kMaxOuts], h[kMaxOuts];
          for (int o = 0; o < outs_; o++) c[o] = out_[(size_t)o][(size_t)k];
          up_.push(c);
          while (up_.pull(h)) {
            const int w = (int)(head_++ & (uint32_t)(fifoSize_ - 1));
            for (int o = 0; o < outs_; o++) fifo_[(size_t)(outs_ * w + o)] = h[o];
          }
        }
      }
      if (head_ == tail_) { underruns_++; for (int o = 0; o < outs_; o++) out[o][i] = 0.f; continue; }   // never happens, see tests
      const int r = (int)(tail_++ & (uint32_t)(fifoSize_ - 1));
      for (int o = 0; o < outs_; o++) out[o][i] = fifo_[(size_t)(outs_ * r + o)];
    }
  }
  void process(const float *inL, const float *inR, float *outL, float *outR, int n) {
    float *o[2] = {outL, outR}; process(inL, inR, o, n);
  }

  void clear(int side) { loop_[side].clear(); }
  void retune(int side) { loop_[side].retune(); }
  int moves() const { return moves_; }                           // how often a restless loop has moved on
  int underruns() const { return underruns_; }
  const Blippoo &blippoo() const { return blip_; }
  const Matrix &pinsNow() const { return liveKind_; }            // after the Blippoo has moved them
  const Amounts &amountsNow() const { return liveAmount_; }

  Settings set;             // written by the audio thread before process()
  Meters meters[kMaxLoops]; // read by the screen

  // One 64-sample block at 44.1 kHz, the same steps as DualLoopingDelay::processRf on the device.
  void tick(const float *inL, const float *inR, float *outL, float *outR) {
    float *o[2] = {outL, outR}; tick(inL, inR, o, 2);
  }
  void tick(const float *inL, const float *inR, float *const *out, int outs) {
    const float mixT = set.mix, feed = set.feed * set.feed * 1.5f, gain = set.gain * rf::kMaxGain;
    const float grid = 60000.f / set.bpm * 0.001f * rf::kRate / 8.f;     // 1/8 beat in loop samples
    const int loops = set.loops < 2 ? 2 : set.loops > kMaxLoops ? kMaxLoops : set.loops;
    roam(loops);
    for (int s = 0; s < kMaxLoops; s++) {
      if (s < loops) { if (!tail_n_[s]) { loop_[s].clear(); fat_[s] = avg_[s] = 0.f; mood_[s] = Mood(); mood_[s].turn = 0.31f * (float)s - (float)(int)(0.31f * (float)s); } tail_n_[s] = kTail; }   // a loop that joins starts empty
      else if (tail_n_[s] > 0) tail_n_[s]--;                                                                    // one that leaves fades out
      if (!tail_n_[s]) { if (s < shown_) publish(s, 0.f); continue; }
      rf::Loop &L = loop_[s];
      const SideSettings &v = set.side[s];
      const Mood &m = mood_[s];
      const float want = (float)v.delaySteps * grid * m.stretch, most = (float)L.dl.cap - 64.f;
      L.gain = gain * m.lift; L.fade = set.fade;
      L.delay = want < most ? want : most;
      L.semis = (float)v.note + 12.f * (float)v.octave;
      L.stopped = !v.on || s >= loops;
      L.ring = v.ring + m.ring; L.reverb = v.reverb + m.reverb; L.compStep = v.comp;
      L.filterHarm = v.overtone; L.glideStep = v.glide;
      L.block(kBlock / 2);
      meters[s].clamped = want > most;
      meters[s].delaySeconds = L.delay / rf::kRate;
    }
    int live = 0; for (int s = 0; s < kMaxLoops; s++) if (tail_n_[s]) live = s + 1;
    shown_ = live;
    placeLoops(loops);
    const bool blip = set.blip.on || blipTail_ > 0;
    blipTail_ = set.blip.on ? kTail : blipTail_ > 0 ? blipTail_ - 1 : 0;
    if (!blip && blipRan_) blip_.reset();
    blipRan_ = blip;
    const bool cross = steer(loops);

    float peak[kMaxLoops] = {};
    for (int i = 0; i + 1 < kBlock; i += 2) {
      mixS_ += (mixT - mixS_) * 0.004f;
      const float dry = w2::clampf(2.f * (1.f - mixS_), 0, 1), wet = w2::clampf(2.f * mixS_, 0, 1);
      float heard[kNodes] = {};                                // every loop hears the others as they were one sample ago
      if (cross || blip) for (int s = 0; s < live; s++) heard[s] = loop_[s].out();
      float bl[2] = {0.f, 0.f}, br[2] = {0.f, 0.f};
      if (blip) {
        const BlippooEar ear = earOf(loops, heard);
        for (int k = 0; k < 2; k++) blip_.run(set.blip, ear, bl[k], br[k]);
        heard[kMaxLoops] = 0.25f * (bl[0] + bl[1] + br[0] + br[1]);
      }
      if (outs > kBlipOut + 1) for (int k = 0; k < 2; k++) { out[kBlipOut][i + k] = bl[k]; out[kBlipOut + 1][i + k] = br[k]; }
      float mix[2][2] = {{0.f, 0.f}, {0.f, 0.f}}, in[2][2];
      for (int c = 0; c < 2; c++) for (int k = 0; k < 2; k++) {
        in[c][k] = (c ? inR : inL)[i + k];
        if (set.mono) in[c][k] = 0.5f * (inL[i + k] + inR[i + k]);
      }
      for (int s = 0; s < live; s++) {
        if (!tail_n_[s]) continue;
        const float *a = in[s & 1];
        const float x = 0.5f * (a[0] + a[1]);
        gate_[s] += ((set.side[s].inputOpen ? 1.f : 0.f) - gate_[s]) * 0.004f;
        const float fed = x * feed * gate_[s];
        const float y = cross ? loop_[s].step(fed, listen(s, heard)) : loop_[s].step(fed);
        const float y0 = 0.5f * (prev_[s] + y); prev_[s] = y;
        const float m = std::fabs(y); if (m > peak[s]) peak[s] = m;
        for (int c = 0; c < 2; c++) {
          panS_[s][c] += (pan_[s][c] - panS_[s][c]) * 0.002f;
          mix[c][0] += y0 * panS_[s][c]; mix[c][1] += y * panS_[s][c];
        }
        if (s + 2 < outs) {                                    // this loop by itself
          out[s + 2][i] = w2::softClip(set.dryApart ? y0 * wet : a[0] * dry + y0 * wet);
          out[s + 2][i + 1] = w2::softClip(set.dryApart ? y * wet : a[1] * dry + y * wet);
        }
      }
      const int right = set.outputs == SEPARATE ? 0 : 1;
      const float d[2][2] = {{in[0][0], in[0][1]}, {in[right][0], in[right][1]}};
      for (int c = 0; c < 2; c++) for (int k = 0; k < 2; k++) out[c][i + k] = w2::softClip(d[c][k] * dry + mix[c][k] * wet);
    }
    for (int s = 0; s < kMaxLoops && s + 2 < outs; s++) if (s >= live || !tail_n_[s]) for (int i = 0; i < kBlock; i++) out[s + 2][i] = 0.f;
    for (int s = 0; s < live; s++) publish(s, peak[s]);
  }

 private:
  // A NaN or infinity from another plugin would otherwise go round the loop for ever.
  // Where each loop sits in the main stereo output: spread from left to right in order, so what
  // travels round the ring crosses the room.  Two loops = hard left and right, as on the Wingie2.
  void placeLoops(int loops) {
    int members = 0, at = 0;
    for (int s = 0; s < loops; s++) members += set.inMix[(size_t)s];
    const float level = std::sqrt(2.f / (float)(members ? members : 1));
    for (int s = 0; s < kMaxLoops; s++) {
      float l, r;
      if (set.outputs == SEPARATE) l = r = s == 0 ? 1.f : 0.f;
      else if (set.outputs == IN_PAIRS || (loops == 2 && members == 2)) { l = s == 0 ? 1.f : 0.f; r = s == 1 ? 1.f : 0.f; }
      else if (s >= loops) { l = pan_[s][0]; r = pan_[s][1]; }
      else if (!set.inMix[(size_t)s]) l = r = 0.f;
      else {
        const float a = members > 1 ? (float)at++ / (float)(members - 1) * 1.57079633f : 0.785398163f;
        l = level * std::cos(a); r = level * std::sin(a);
      }
      pan_[s][0] = l; pan_[s][1] = r;
      if (!placed_) { panS_[s][0] = l; panS_[s][1] = r; }
    }
    placed_ = true;
  }

  // Once per block: turn every loop's level into slow control signals and add up what each one receives.
  bool steer(int loops) {
    const float dt = (float)(kBlock / 2) / rf::kRate;
    crossS_ += (set.cross - crossS_) * 0.05f;
    if (set.cross <= 0.f && crossS_ < 1e-4f) crossS_ = 0.f;
    for (int s = 0; s < kNodes; s++) {
      if (s >= loops && s != kMaxLoops) continue;
      const float e = s < loops ? loop_[s].env() : blip_.env();
      fat_[s] += (e - fat_[s]) * (dt / set.tune.tire);  // a loop that stays loud tires out
      avg_[s] += (e - avg_[s]) * (dt / 2.5f);
      const float p = e - 0.8f * fat_[s];
      push_[s] = p > 0.f ? p / (e + 0.05f) : 0.f;       // 0..1, strongest while swelling
      swell_[s] = w2::clampf((e - avg_[s]) / (avg_[s] + 0.03f), -1.f, 1.f);
      norm_[s] = 1.f / (e + 0.1f);
      there_[s] = w2::clampf(e / 0.03f, 0.f, 1.f);
    }
    movePins(loops);
    bool pinned = false;
    if (blipRan_) for (int d = 0; d < loops; d++) pinned = pinned || set.fromBlip[(size_t)d] != OFF;
    if (pinned) pinTail_ = kTail; else if (pinTail_ > 0) pinTail_--;
    if (crossS_ == 0.f && pinTail_ == 0) { for (auto &g : gains_) g = Gains(); return false; }
    const float c = w2::clampf(set.character, 0.f, 1.f);
    for (int d = 0; d < kMaxLoops; d++) {
      Gains &g = gains_[d];
      float gain = 1.f, semis = 0.f, time = 0.f;
      int into = 0;                                     // many sources share, so all-to-all doesn't smother
      for (int f = 0; f < loops; f++) into += d < loops && f != d && set.matrix[(size_t)f][(size_t)d] != OFF;   // as pushed in by hand, so a moving pin doesn't turn the others up and down
      const float share = crossS_ / std::sqrt((float)(into ? into : 1));
      for (int f = 0; f < kNodes; f++) {
        const bool box = f == kMaxLoops;
        const float x = box ? set.fromBlipAmount[(size_t)d] : share * liveAmount_[(size_t)f][(size_t)d];
        float tone = 0.f, fm = 0.f, feed = 0.f, level = 0.f, pitch = 0.f, bend = 0.f;
        int link = d >= loops ? (int)OFF : box ? (blipRan_ ? (int)set.fromBlip[(size_t)d] : (int)OFF) : f == d || f >= loops ? (int)OFF : (int)liveKind_[(size_t)f][(size_t)d];
        if (box && link == AUTO) link = FEED;           // an instrument first of all sounds
        switch (link) {
          case AUTO:
            level = w2::clampf(1.2f - 1.6f * c, 0.f, 1.f); pitch = 1.f - c;
            fm = w2::clampf(2.f * c - 0.5f, 0.f, 1.f) * (1.f - 0.5f * c); tone = w2::clampf(1.7f * c - 0.7f, 0.f, 1.f);
            break;
          case TONE: tone = 1.f; break;
          case PITCH: pitch = 1.f - c; fm = c; break;
          case LEVEL: level = 1.f; break;
          case TIME: bend = 1.f; break;
          case FEED: feed = 1.f; break;
          default: break;
        }
        if (link != OFF) {
          gain *= 1.f - set.tune.push * x * level * push_[f];
          semis += set.tune.drift * x * pitch * swell_[f];
          time += set.tune.bend * x * bend * swell_[f];
        }
        const float k = 0.05f;                          // connections fade in and out, no clicks
        g.tone[f] += (x * tone * there_[f] - g.tone[f]) * k;
        g.fm[f] += (set.tune.fm * x * fm - g.fm[f]) * k;
        g.feed[f] += ((box ? 1.f : set.tune.feed) * x * feed - g.feed[f]) * k;
      }
      g.gainT = gain < 0.05f ? 0.05f : gain;
      g.pitch += (w2::clampf(semis, -12.f, 12.f) - g.pitch) * (dt / 0.15f);
      g.time += (w2::clampf(time, -0.2f, 0.2f) - g.time) * (dt / 0.4f);
      g.ratio = rf::pow2f(g.pitch / 12.f);
    }
    return true;
  }
  // Once per loop sample: what loop d receives from the others.
  rf::Cross listen(int d, const float *heard) {
    Gains &g = gains_[d];
    float tone = 0.f, blend = 0.f, fm = 0.f, feed = 0.f;
    for (int f = 0; f < kNodes; f++) {
      if ((f >= shown_ && f != kMaxLoops) || (g.tone[f] < 1e-5f && g.fm[f] < 1e-5f && g.feed[f] < 1e-5f)) continue;
      const float v = w2::clampf(heard[f] * norm_[f], -1.5f, 1.5f);
      tone += g.tone[f] * v; blend += g.tone[f]; fm += g.fm[f] * v; feed += g.feed[f] * heard[f];
    }
    g.gain += (g.gainT - g.gain) * 0.0009f;             // ~50 ms
    rf::Cross c;
    c.tone = blend > 1e-6f ? w2::clampf(tone / blend, -1.f, 1.f) : 0.f;
    c.blend = blend > 1.f ? 1.f : blend;
    c.pitch = g.ratio * w2::clampf(1.f + fm, 0.f, 4.f);
    c.gain = g.gain; c.time = 1.f + g.time; c.feed = feed;
    return c;
  }

  // Restless.  After Ashby's homeostat, which Roland Kayn's cybernetic music leans on: a loop that has sat
  // in one state for a while gives it up, takes a new carrier pitch and a new length, and settles somewhere
  // else.  And slow hands: neighbours ride each other's ring modulator and reverb over a minute or so,
  // faster while the one they listen to swells.  All of it is laid over the settings, never written to them.
  void roam(int loops) {
    const float dt = (float)kBlock / (float)kCore, r = w2::clampf(set.restless, 0.f, 1.f);
    restS_ += (r - restS_) * (dt / 0.3f);
    if (r <= 0.f && restS_ < 1e-3f) {
      if (restS_ > 0.f) { restS_ = 0.f; for (auto &m : mood_) { const float x = m.turn; m = Mood(); m.turn = x; } }
      return;
    }
    static const float kLength[] = {0.5f, 0.625f, 0.75f, 0.875f, 1.125f, 1.25f, 1.375f, 1.5f};
    for (int s = 0; s < loops; s++) {
      Mood &m = mood_[s];
      const float e = loop_[s].env();
      m.now += (e - m.now) * (dt / 1.f); m.usual += (e - m.usual) * (dt / 12.f);
      const bool sounding = m.usual > 0.002f, calm = std::fabs(m.now - m.usual) < (0.25f + 0.25f * restS_) * m.usual + 0.002f;
      m.calm = !sounding ? 0.f : calm ? m.calm + dt : m.calm > 1.5f * dt ? m.calm - 1.5f * dt : 0.f;
      if (r > 0.f && m.calm > m.patience * (3.2f - 2.4f * r)) {        // 25 s or so when a little restless, 6 to 13 s at the top
        m.calm = 0.f; m.patience = 8.f + 8.f * chance(); moves_++;
        loop_[s].retune();
        // back home every third time or so; far lengths only when very restless
        const int k = (int)(chance() * 7.999f);
        m.aim = chance() < 0.3f ? 1.f : 1.f + (kLength[k] - 1.f) * (r < 0.5f ? 0.5f : 1.f);
      }
      const float aim = r > 0.f ? m.aim : 1.f;
      if (set.fade) m.glide = m.stretch = aim;                  // one crossfade instead of a slide
      m.glide += (aim - m.glide) * (dt / 1.5f); m.stretch += (m.glide - m.stretch) * (dt / 1.5f);   // like a hand on the tape speed
      // a loop that is sinking gets a little more, one that shouts a little less
      const float want = sounding ? w2::clampf(1.f + 1.5f * (0.06f - m.usual), 0.9f, 1.09f) : 1.f;
      m.lift += (1.f + (want - 1.f) * restS_ - m.lift) * (dt / 4.f);
    }
    for (int s = 0; s < loops; s++) {
      Mood &m = mood_[s];
      const Mood &n = mood_[(s + 1) % loops], &o = mood_[(s + loops - 1) % loops];
      const float lean = w2::clampf((n.now - n.usual) / (n.usual + 0.02f), -1.f, 1.f);
      m.turn += dt * (0.011f + 0.0037f * (float)s) * (1.f + lean) * (0.5f + restS_);   // 25 s to 3 min a round
      if (m.turn >= 1.f) m.turn -= 1.f;
      m.ring = 0.38f * restS_ * sine_.at(m.turn); m.reverb = 0.3f * restS_ * sine_.at(o.turn);
    }
  }
  float chance() { dice_ ^= dice_ << 13; dice_ ^= dice_ >> 17; dice_ ^= dice_ << 5; return (float)(dice_ >> 8) * (1.f / 16777216.f); }

  // The Blippoo's hand on the pin board.  Half way up its bits pull pins out and push them back in; from
  // there on its steps also carry them over to other loops.
  void movePins(int loops) {
    liveKind_ = set.matrix; liveAmount_ = set.amount;
    const float hand = blipRan_ && set.blip.on ? w2::clampf(set.blip.pins, 0.f, 1.f) : 0.f;
    if (hand <= 0.f) return;
    const uint32_t bits = blip_.bits1() | blip_.bits2() << 8;
    const float gate = w2::clampf(2.f * hand, 0.f, 1.f), carry = w2::clampf(2.f * hand - 1.f, 0.f, 1.f);
    for (auto &row : liveKind_) row.fill(OFF);
    int n = 0;
    for (int a = 0; a < loops; a++) for (int b = 0; b < loops; b++) {
      const int kind = set.matrix[(size_t)a][(size_t)b];
      if (kind == OFF || a == b) continue;
      const int step = (int)((float)((bits >> (n * 3 % 14)) & 7u) * carry * (float)(loops - 1) / 7.f + 0.5f);
      const int from0 = b > a ? b - 1 : b, to0 = (from0 + step) % (loops - 1), to = to0 >= a ? to0 + 1 : to0;   // round the row, never onto itself
      const float x = set.amount[(size_t)a][(size_t)b] * ((bits >> (n * 5 % 16) & 1u) ? 1.f : 1.f - gate);
      auto &k = liveKind_[(size_t)a][(size_t)to]; auto &v = liveAmount_[(size_t)a][(size_t)to];
      if (k == OFF || x > v) { k = (uint8_t)kind; v = x; }
      n++;
    }
  }
  // What the Blippoo hears of the loops.
  BlippooEar earOf(int loops, const float *heard) const {
    BlippooEar e;
    for (int f = 0; f < loops; f++) {
      const float x = set.toBlipAmount[(size_t)f];
      switch (set.toBlip[(size_t)f]) {
        case AUTO: case TONE: e.bits += 2.5f * x * there_[f] * w2::clampf(heard[f] * norm_[f], -1.5f, 1.5f); break;   // its sound writes the bits
        case PITCH: e.pitch += 3.f * x * swell_[f]; break;
        case TIME: e.rate += 3.f * x * swell_[f]; break;
        case LEVEL: e.hush *= 1.f - x * w2::clampf(6.f * loop_[f].env() - 0.1f, 0.f, 1.f); break;                     // it falls quiet when the loop gets loud
        case FEED: e.sound += x * heard[f]; break;
        default: break;
      }
    }
    return e;
  }

  static float clean(float x) { return std::isfinite(x) ? w2::clampf(x, -8.f, 8.f) : 0.f; }
  bool feedCore(const float *x) {
    in_[0][(size_t)fill_] = x[0]; in_[1][(size_t)fill_] = x[1];
    if (++fill_ < kBlock) return false;
    fill_ = 0;
    float *o[kMaxOuts]; for (int c = 0; c < kMaxOuts; c++) o[c] = out_[(size_t)c].data();
    tick(in_[0].data(), in_[1].data(), o, outs_);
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
  float apMem_[kMaxLoops][1000];
  rf::Loop loop_[kMaxLoops];
  float mixS_ = 0.5f, gate_[kMaxLoops] = {1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f, 1.f}, prev_[kMaxLoops] = {};
  static constexpr int kTail = (int)(0.4f * kCore / kBlock);   // blocks a leaving loop keeps running
  int tail_n_[kMaxLoops] = {kTail, kTail}, shown_ = 2, outs_ = 2;
  // cross modulation
  static constexpr int kNodes = kMaxLoops + 1;                 // the loops and the Blippoo
  Blippoo blip_; int blipTail_ = 0, pinTail_ = 0; bool blipRan_ = false;
  Matrix liveKind_{}; Amounts liveAmount_{};
  struct Gains { float tone[kNodes] = {}, fm[kNodes] = {}, feed[kNodes] = {}, gain = 1.f, gainT = 1.f, pitch = 0.f, ratio = 1.f, time = 0.f; };
  Gains gains_[kMaxLoops];
  struct Mood { float now = 0.f, usual = 0.f, calm = 0.f, patience = 10.f, aim = 1.f, glide = 1.f, stretch = 1.f, lift = 1.f, ring = 0.f, reverb = 0.f, turn = 0.f; };
  Mood mood_[kMaxLoops]; float restS_ = 0.f; uint32_t dice_ = 0x9e3779b9; int moves_ = 0;
  float crossS_ = 0.f, fat_[kNodes] = {}, avg_[kNodes] = {}, push_[kNodes] = {}, swell_[kNodes] = {}, norm_[kNodes] = {}, there_[kNodes] = {};
  float pan_[kMaxLoops][2] = {}, panS_[kMaxLoops][2] = {}; bool placed_ = false;
  int rate_ = kCore, latency_ = kBlock, fill_ = 0, underruns_ = 0;
  std::array<std::array<float, kBlock>, 2> in_{};
  std::array<std::array<float, kBlock>, kMaxOuts> out_{};
  Resampler down_, up_;
  std::vector<float> fifo_;
  int fifoSize_ = 1; uint32_t head_ = 0, tail_ = 0;
};

}  // namespace rfp
