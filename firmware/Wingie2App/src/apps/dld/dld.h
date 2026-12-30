// Dual Looping Delay for the Wingie2 — modelled on the 4ms Dual Looping Delay.
//
// Two delay channels (left, right) share one tempo, "ping".  Each channel's
// time is a whole number of beats (or eighths of a beat), so the two always
// stay locked to the same grid.  Both channels record all the time; Hold
// freezes the last <time> of audio into a loop.  See README for the controls.
#pragma once
#include "../../core/w2_core.h"
#include "../../core/sample_store.h"
#include "recursive.h"

#ifndef DLD_DEFAULT_QUALITY
#define DLD_DEFAULT_QUALITY w2::Q_22K_8BIT
#endif
#define DLD_GRID_DIV 8            // grid = 1/8 beat (shift, random start)
#define DLD_XFADE_MS 8.f           // crossfade when the read head jumps (4ms DLD default)
#define DLD_SEAM_MS 4.f            // crossfade at the loop seam in Hold
#define DLD_TAP_WINDOW_MS 150      // tap both Mode buttons within this window = both at once
#define DLD_MIN_TAP_MS 25           // a Mode tap shorter than this is a glitch, not a press
#define DLD_PHASE_STEP 0.005f      // phasing nudge per press (0.5 % of the time)
#define DLD_PHASE_MAX 0.12f        // phasing range +-12 %
#define DLD_REPEAT_DELAY_MS 350    // hold a phasing key: repeats after this...
#define DLD_REPEAT_MS 90           // ...every this many ms (turns like a knob)
#define DLD_EUCLID_HOLD_MS 1000    // hold both Mode buttons this long = looper <-> Euclid

namespace dld {

enum Cmd : uint8_t {
  CMD_HOLD = 0,      // arg: 0 toggle
  CMD_HOLD_BOTH,     // arg: 1 hold both, 0 release both
  CMD_REVERSE,
  CMD_CLEAR,
  CMD_SYNC,          // line this side's loop up with the other side
  CMD_SHIFT,         // arg: 0 earlier, 1 later (move the loop start one grid step, wrapping inside the loop)
  CMD_RANDOM,        // jump to a random grid step in the loop
  CMD_QUALITY,       // arg: quality
};
static inline uint8_t pack(int side, Cmd c, int arg = 0) { return (uint8_t)((side & 1) << 7 | (c & 7) << 4 | (arg & 15)); }

// A read head: integer position + fraction, in storage samples.
struct Tap {
  uint32_t i = 0; float f = 0;
  void set(float rel, uint32_t base) {      // base + rel (rel may be negative)
    int32_t whole = (int32_t)rel; float fr = rel - whole;
    if (fr < 0) { fr += 1.f; whole--; }
    i = base + (uint32_t)whole; f = fr;
  }
  void move(float d) { f += d; while (f >= 1.f) { f -= 1.f; i++; } while (f < 0.f) { f += 1.f; i--; } }
  float rel(uint32_t base) const { return (float)(int32_t)(i - base) + f; }   // position relative to base
};

struct Rng { uint32_t s = 0x9e3779b9; uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; } };

// Euclid mode settings for one side, set by the app before each audio block.
// Transpose (octave switch): playback speed 0.5 / 1 / 2 = -12 / 0 / +12 semitones.
struct Euclid {
  bool on = false;
  uint8_t pattern = 0xFF;      // bit i = step i plays
  uint32_t map = 0x76543210;   // nibble i = which of the 8 slices step i plays
  bool tie = false;            // rests let the previous slice ring on instead of muting
};

class Channel {
 public:
  w2::SampleStore store;
  Euclid eu;
  float speed = 1.f;            // set by the app each block from the octave switch
  bool stopped = false;         // START/STOP: output muted; start plays from the top
  // published for the control core
  w2::Shared<int32_t> pubHold, pubReverse, pubTicks;
  w2::Shared<uint32_t> pubCapacity;
  w2::Shared<float> pubPos;    // 0..1 inside the loop / delay period
  w2::Shared<int32_t> pubStep; // Euclid step now playing (-1 = not sequencing)
  w2::Shared<int32_t> pubSlice; // Euclid: which of the 8 loop slices is sounding now (-1 = rest)
  w2::Shared<float> pubLen;    // actual loop / delay length (storage samples)
  w2::Shared<int32_t> pubStart; // start point, grid steps (1/8 beat) from where the loop was held
  w2::Shared<int32_t> pubWin;   // loop window slid back into older memory, grid steps (0 = where it was held)

  void reset() {
    store.reset(); hold_ = false; fading_ = false; acc_ = 0; accN_ = 0;
    a_.set(-dCur_, 0); period_ = dCur_; lp_ = 0;
  }
  // Clear: erase the memory but keep Hold, Reverse and the loop's place on the grid.
  // A held loop goes silent until you release Hold; in delay mode the echoes stop and
  // only what comes in from now on is repeated.
  void clear() {
    if (tape_) {   // overdub loop: silence the loop, keep recording into it
      store.silence(loopEnd_ - (uint32_t)len_, loopEnd_);
    } else store.erase();
    acc_ = 0; accN_ = 0; lp_ = 0;
  }
  void setup(float initialD) { dCur_ = initialD; dTarget_ = -1; reset(); publish(); }

  float now() const { return (float)accN_ / store.decimation(); }   // relative to store.written()
  float storeRate() const { return store.rate(); }

  void setTime(float d, float xfadeOut) {
    if (d == dTarget_) return;
    dTarget_ = d;
    float diff = d - dCur_; if (diff < 0) diff = -diff;
    if (diff < 0.5f) { dCur_ = d; return; }
    dCur_ = d;
    if (tape_) {
      setTapeLen();
      float r = a_.rel(loopEnd_);
      if (r >= 0 || r < -len_) jump(rev_ ? -1.f : wrap(r), xfadeOut);
    } else if (!hold_) {
      if (!rev_ && speed == 1.f) jump(now() - dCur_, xfadeOut);
      else if (period_ > segLen()) period_ = segLen();
    } else {
      len_ = holdLength(dCur_);
      float r = a_.rel(loopEnd_);
      if (r >= 0 || r < -len_) jump(rev_ ? -1.f : wrap(r), xfadeOut);
    }
  }

  void setHold(bool on, uint32_t backdate, float xfadeOut) {
    if (on == hold_) return;
    if (on) {
      hold_ = true; rot_ = 0; win_ = 0;
      baseHold_ = base_;
      if (tape_) { backdate = 0; tape_ = false; store.flushWrites(); }   // freeze the overdub loop as it is
      if (backdate > store.written()) backdate = store.written();
      loopEnd_ = store.written() - backdate; holdEnd_ = loopEnd_;
      len_ = holdLength(dCur_);
      acc_ = 0; accN_ = 0;
      float r = a_.rel(loopEnd_);
      if (r >= 0 || r < -len_) jump(rev_ ? -1.f : wrap(r), xfadeOut);
    } else {
      hold_ = false;
      jump(segStart(), xfadeOut);
      period_ = segLen();
    }
  }
  void toggleReverse(float xfadeOut) {
    rev_ = !rev_;
    if (!hold_ && !store.canOverwrite()) { period_ = segLen(); jump(segStart(), xfadeOut); }
  }
  // <GRID / GRID>: move the loop's start point by `steps` grid steps (1/8 beat), at once
  // (crossfaded).  The loop's audio stays the same: the start point just moves around
  // inside it and wraps from the end back to the beginning, so it never plays anything
  // outside the loop (no silence, no dropouts).
  void shiftWindow(float steps, float grid, float xfadeOut) {
    rotateSteps(steps > 0 ? 1 : -1, grid, xfadeOut);
  }
  // Rotate the playback point by `steps` grid steps, staying on the beat grid.
  void rotateSteps(int steps, float grid, float xfadeOut) {
    if (!hold_) return;
    { int n = gridSteps(grid); rot_ = ((rot_ + steps) % n + n) % n; }
    float r = a_.rel(loopEnd_) + steps * grid;
    while (r >= 0) r -= len_;
    while (r < -len_) r += len_;
    jump(r, xfadeOut);
  }
  // (old fader function, kept for reference) start point = fader position (0..1), on the 1/8-beat grid.
  // The loop is turned so that step k is where its cycle starts, at once and on the beat.
  void setStart(float pos, float grid, float xfadeOut) {
    if (!hold_) return;
    int n = gridSteps(grid);
    if (rot_ >= n) rot_ %= n;
    // hysteresis: a fader resting on the edge between two steps (ADC noise, a shaky hand)
    // must not flip back and forth; it has to move clearly past the edge
    // (steps are centred on the fader: bottom = step 0, top = the last step)
    const float x = pos * (float)(n - 1);
    float margin = 0.006f * (float)(n - 1); if (margin < 0.3f) margin = 0.3f;
    float dist = x - (float)rot_; if (dist < 0) dist = -dist;
    if (dist < 0.5f + margin) return;
    int k = (int)(x + 0.5f); if (k > n - 1) k = n - 1; if (k < 0) k = 0;
    if (k == rot_) return;
    int d = k - rot_;
    rotateSteps(d, grid, xfadeOut);
    flash();
  }
  int startStep() const { return rot_; }
  // Mode + middle fader: slide the whole loop (same length) back through older memory, like
  // moving a window over the recording.  Top = the loop as held, bottom = the oldest audio
  // still in memory; never further (no silence).  In 1/8-beat steps; the play position keeps
  // its place in the loop, so it stays on the beat.
  void setWindow(float pos, float grid, float xfadeOut) {
    if (!hold_ || grid <= 0) return;
    float older = (float)store.readable() - (float)(store.written() - holdEnd_) - len_;   // memory behind the loop
    int maxK = older > 0 ? (int)(older / grid) : 0;
    if (maxK <= 0 && win_ == 0) return;
    if (win_ > maxK) win_ = maxK;
    const float x = (1.f - pos) * (float)maxK;
    float margin = 0.008f * (float)maxK; if (margin < 0.3f) margin = 0.3f;
    float dist = x - (float)win_; if (dist < 0) dist = -dist;
    if (dist < 0.5f + margin && !(pos > 0.98f && win_ > 0) && !(pos < 0.02f && win_ < maxK)) return;
    int k = (int)(x + 0.5f); if (k > maxK) k = maxK; if (k < 0) k = 0;
    if (pos > 0.98f) k = 0;          // the ends always reach the held loop / the oldest audio
    if (pos < 0.02f) k = maxK;
    if (k == win_) return;
    win_ = k;
    float r = a_.rel(loopEnd_);
    loopEnd_ = holdEnd_ - (uint32_t)((float)k * grid + 0.5f);
    jump(r, xfadeOut);   // same place in the loop, older audio
    flash();
  }
  bool overdubbing() const { return tape_; }
  // overdub loop length: the delay time, inside memory; reaches back over cleared memory too
  void setTapeLen() {
    float cap = (float)store.capacity() - 1024.f, w = (float)store.written();
    float d = dCur_;
    if (d > cap) d = cap;
    if (d > w) d = w;
    if (d < 64.f) d = 64.f;
    len_ = d;
    store.lowerFloor(loopEnd_ - (uint32_t)len_);
  }
  // RESET: play from the start of the loop (where it was held) right now; in delay mode
  // restart the repeat.  Clears GRID / RND / fader start offsets.
  void restart(float xfadeOut) {
    rot_ = 0; euActive_ = false; lastAuto_ = false;
    if (hold_ || tape_) jump(rev_ ? -1.f : -len_, xfadeOut);
    else { period_ = segLen(); jump(segStart(), xfadeOut); }
  }
  // A held loop can only use audio that is still in memory: never longer than what was
  // recorded before the loop end (and not overwritten).  Shortened to whole grid steps,
  // so it stays on the beat grid, instead of playing silence.
  float holdLength(float d) const {
    float avail = (float)store.readable() - (float)(store.written() - loopEnd_);
    if (d <= avail) return d;
    if (grid_ > 0 && avail >= grid_) return (float)(int)(avail / grid_) * grid_;
    return avail > 64.f ? avail : 64.f;
  }
  // Reverse delay reads each segment backwards from "now", so a segment of length D reaches
  // audio up to 2*D old.  Keep it inside what memory still holds (no silent tail).
  float segLen() const {
    if (!rev_ && speed <= 1.f) return dCur_;
    // how far back a segment reaches, per sample of segment: reverse 1+speed, faster 1 (see segStart)
    float k = rev_ ? 1.f + speed : 1.f;
    float lim = ((float)store.readable() - 512.f) / k;
    if (lim < 256.f) lim = 256.f;
    return dCur_ < lim ? dCur_ : lim;
  }
  // where a delay segment starts reading (relative to "now")
  float segStart() const {
    if (rev_) return now() - 2.f;
    if (speed > 1.f) return now() - dCur_ * (speed - 1.f) - 2.f;   // ends just behind the write head
    if (speed < 1.f) return now() - dCur_ * speed;                   // falls back to -D as it plays
    return now() - dCur_;
  }
  // reverse play: fold into (-len, 0]
  float wrapRev(float r) const { float w = wrap(r); return w <= -len_ + 0.5f ? w + len_ - 1.f : w; }
  // r folded into the loop window [-len, 0)
  float wrap(float r) const {
    int k = (int)(r / len_);
    float w = r - k * len_;
    if (w >= 0) w -= len_;
    if (w < -len_) w += len_;
    return w;
  }
  int gridSteps(float grid) const { int n = (int)(len_ / grid + 0.5f); return n < 1 ? 1 : n; }
  // When was the audio under the read head recorded?  (output-sample clock, shared by both
  // sides).  Lets SYNC line the two sides up by what was played together, even if they were
  // held at different moments.
  uint32_t contentTime() const {
    const Tap &t = fading_ ? b_ : a_;
    const uint32_t dec = (uint32_t)store.decimation();
    return t.i * dec + (uint32_t)(t.f * dec) + (uint32_t)(hold_ ? baseHold_ : base_);
  }
  // SYNC: move this held loop's play position so it plays what was recorded at the same
  // moment as what the other side is playing now (folded into this loop).  Loops that
  // were held together simply line up again; loops held at different times snap back
  // onto the same beat grid.
  void syncTo(uint32_t otherContent, float xfadeOut) {
    if (!hold_) return;
    int32_t diff = (int32_t)(contentTime() - otherContent);         // output samples
    const Tap &t = fading_ ? b_ : a_;
    float rel = t.rel(loopEnd_) - (float)diff / store.decimation();
    float to = rev_ ? wrapRev(rel) : wrap(rel);
    jump(to, xfadeOut);
    euActive_ = false;                     // Euclid recounts its steps from the new position
    rot_ = 0;
    cycle_ = rev_ ? to + len_ : -to;       // rnd-auto counts to the next loop start from here
  }
  bool holding() const { return hold_; }
  void flash() { ticks_++; }
  float length() const { return hold_ ? len_ : dCur_; }

  // One output sample.  x = input already scaled by Delay Feed.
  inline float tick(float x, float fb, float xfadeSeam, bool autoRandom, Rng &rng, float grid) {
    grid_ = grid;
    clock_++;
    const float inc = 1.f / store.decimation();
    const float sp = inc * speed;               // read-head step per output sample
    if (stopped != wasStopped_) {               // START/STOP
      wasStopped_ = stopped;
      if (!stopped) restart(xfadeSeam / sp + 1);   // start: from the top of the loop, at once
    }
    if (speed != lastSpeed_) {                  // transpose changed: restart the delay segment
      lastSpeed_ = speed;
      if (!hold_ && !store.canOverwrite()) { period_ = segLen(); jump(segStart(), xfadeSeam / sp + 1); }
    }
    // Reverse or transposed delay (every quality): the last <time> becomes a tape loop that
    // plays backwards / faster / slower and keeps recording in place, like the DLD: what you
    // play now is overdubbed onto the loop every pass while the old layers fade with feedback.
    {
      bool want = !hold_ && (rev_ || speed != 1.f) && store.canOverwrite() && (float)store.written() >= dCur_;
      if (want != tape_) {
        acc_ = 0; accN_ = 0;
        if (want) {
          tape_ = true; loopEnd_ = store.written(); setTapeLen();
          float r = a_.rel(loopEnd_);
          if (r >= 0 || r < -len_) jumpRaw(rev_ ? -1.f : wrap(r), xfadeSeam / sp + 1);
          tapeIdx_ = (fading_ ? b_ : a_).i;
        } else {
          tape_ = false; store.flushWrites();
          if (!hold_) { period_ = segLen(); jump(segStart(), xfadeSeam / sp + 1); }
        }
      }
    }
    float y = read(a_, cacheA_);
    if (fading_) {
      float yb = read(b_, cacheB_);
      y = y + (yb - y) * g_;
      g_ += gInc_;
      if (g_ >= 1.f) { a_ = b_; cacheA_ = cacheB_; fading_ = false; }
    }
    const float step = rev_ ? -sp : sp;
    a_.move(step);
    if (fading_) b_.move(step);

    if (tape_) {
      // overdub in place: each memory sample the head leaves = new input + feedback x old
      acc_ += x; accN_++;
      const Tap &h = fading_ ? b_ : a_;
      if (h.i != tapeIdx_) {
        uint32_t lo = loopEnd_ - (uint32_t)len_;
        if ((uint32_t)(tapeIdx_ - lo) < (uint32_t)len_) {
          float old = store.read(tapeIdx_, cacheW_);
          store.overwrite(tapeIdx_, w2::softClip(acc_ / accN_ + fb * old));
        }
        acc_ = 0; accN_ = 0; tapeIdx_ = h.i;
      }
    }
    if (!hold_ && !tape_) {
      acc_ += x + fb * y;
      if (++accN_ >= store.decimation()) {
        store.write(w2::softClip(acc_ / accN_));
        base_ = (int32_t)(clock_ - store.written() * (uint32_t)store.decimation());
        acc_ = 0; accN_ = 0;
      }
      period_ -= inc;
      if (period_ <= 0) {
        period_ += segLen(); ticks_++;
        // reverse or transposed delay: play the next segment (like a tape head that resets)
        if (rev_ || speed != 1.f) jump(segStart(), xfadeSeam / sp);
      }
    } else if (hold_ && eu.on) {
      euclidTick(sp, xfadeSeam, autoRandom, rng);
    } else {
      // Hold.  RND-AUTO: jump to a random grid step and loop a full <length> from there, then
      // pick a new random start, every cycle.  The loop keeps its length (and tempo), and
      // the first jump comes on the next 1/8 beat, not at the end of the loop.
      if (!hold_) autoRandom = false;   // RND-AUTO is for Hold
      if (autoRandom != lastAuto_) {
        lastAuto_ = autoRandom;
        float r = a_.rel(loopEnd_), el = rev_ ? -r : r + len_;   // time into the loop
        if (el < 0) el = 0;
        float g = grid > 0 ? grid : len_;
        cycle_ = g - (el - (float)(int)(el / g) * g);            // to the next grid step
        if (cycle_ < xfadeSeam * 2.f) cycle_ += g;
      }
      if (autoRandom) {
        if (cycle_ > len_) cycle_ = len_;   // the loop got shorter
        cycle_ -= sp;
        if (cycle_ <= xfadeSeam && !fading_) {
          ticks_++;
          int steps = gridSteps(grid), k = (int)(rng.next() % steps);
          float to = rev_ ? -len_ + (k + 1) * grid + cycle_ : -len_ + k * grid - cycle_;
          if (to >= xfadeSeam || to < -len_ - xfadeSeam) to = wrap(to);   // a late decision: stay in the loop
          jumpRaw(to, (cycle_ > 0 ? cycle_ : 0) / sp + 1);
          cycle_ += len_;
        }
      }
      if (!fading_) {
        float r = a_.rel(loopEnd_);           // -len .. 0 inside the loop
        if (!rev_ && r >= -xfadeSeam) {
          if (!autoRandom) ticks_++;
          jumpRaw(r - len_, (-r) / sp + 1);
        } else if (rev_ && r <= -len_ + xfadeSeam) {
          if (!autoRandom) ticks_++;
          jumpRaw(r + len_, (r + len_) / sp + 1);
        }
      }
    }
    // safety net: a held read head must never wander outside the loop (it would play silence)
    if ((hold_ || tape_) && !fading_) {
      float r = a_.rel(loopEnd_);
      if (r > 2.f * xfadeSeam || r < -len_ - 2.f * xfadeSeam) jumpRaw(wrap(r), xfadeSeam / sp + 1);
    }
    if (!(hold_ && eu.on)) { euActive_ = false; envTarget_ = 1.f; }
    if (env_ != envTarget_) {   // Euclid gate: short linear ramps, no clicks
      float st = inc / (xfadeSeam > inc ? xfadeSeam : inc);
      env_ = env_ < envTarget_ ? (env_ + st > envTarget_ ? envTarget_ : env_ + st)
                               : (env_ - st < envTarget_ ? envTarget_ : env_ - st);
    }
    y *= env_;
    // gentle low-pass on the wet signal, so low storage rates don't sound harsh
    lp_ += (y - lp_) * lpCoef();
    { float tgt = stopped ? 0.f : 1.f;          // START/STOP: short fade, no click
      if (gate_ != tgt) { float st = inc / (xfadeSeam > inc ? xfadeSeam : inc); gate_ = gate_ < tgt ? (gate_ + st > tgt ? tgt : gate_ + st) : (gate_ - st < tgt ? tgt : gate_ - st); } }
    return (store.decimation() >= 4 ? lp_ : y) * gate_;
  }

  void publish() {
    pubStep.set(euActive_ ? step_ : -1);
    pubSlice.set(euActive_ ? slice_ : -1);
    pubStart.set(rot_); pubWin.set(hold_ ? win_ : 0);
    pubHold.set(hold_ ? 1 : 0);
    pubLen.set(hold_ || tape_ ? len_ : dCur_); pubReverse.set(rev_ ? 1 : 0); pubTicks.set(ticks_);
    pubCapacity.set(store.capacity());
    float ph;
    if (hold_ || tape_) ph = (a_.rel(loopEnd_) + len_) / len_;
    else ph = 1.f - period_ / (dCur_ > 0 ? dCur_ : 1);
    pubPos.set(w2::clampf(ph, 0, 1));
  }

 private:
  inline float read(const Tap &t, w2::ReadCache &c) {
    float s0 = store.read(t.i, c), s1 = store.read(t.i + 1, c);
    return s0 + (s1 - s0) * t.f;
  }
  // Euclid: the held loop is cut into 8 equal slices, one per step.  Each step either
  // plays a slice (which one comes from eu.map) or rests.  Decisions are made one
  // seam-crossfade early so the new slice starts exactly on the step.
  void euclidTick(float inc, float xfadeSeam, bool autoRandom, Rng &rng) {
    const float sl = len_ / 8.f;
    if (!euActive_) {
      euActive_ = true;
      float r = a_.rel(loopEnd_);
      float el = rev_ ? -r : r + len_;              // time into the loop
      if (el < 0) el = 0;
      step_ = (int)(el / sl); if (step_ > 7) step_ = 7;
      stepLeft_ = (step_ + 1) * sl - el; decided_ = false;
      slice_ = rev_ ? 7 - step_ : step_; nextSlice_ = slice_;
    }
    if (stepLeft_ > sl) stepLeft_ = sl;              // the loop got shorter
    stepLeft_ -= inc;                                // time left until the next step
    if (!decided_ && stepLeft_ <= xfadeSeam) {
      decided_ = true;
      int nx = (step_ + 1) & 7;
      if ((eu.pattern >> nx) & 1) {
        int slice = autoRandom ? (int)(rng.next() & 7) : (int)((eu.map >> (nx * 4)) & 7);
        if (rev_) slice = 7 - slice;
        float left = stepLeft_ > 0 ? stepLeft_ : 0;
        float to = rev_ ? -len_ + (slice + 1) * sl + left : -len_ + slice * sl - left;
        jumpRaw(to, left / inc + 1);
        envTarget_ = 1.f; ticks_++;
        nextSlice_ = slice;
      } else if (!eu.tie) {
        envTarget_ = 0.f;
        nextSlice_ = -1;
      } else {                                       // tied rest: the playhead runs on into the next slice
        nextSlice_ = slice_ < 0 ? -1 : (rev_ ? (slice_ + 7) & 7 : (slice_ + 1) & 7);
      }
    }
    if (stepLeft_ <= 0) { step_ = (step_ + 1) & 7; stepLeft_ += sl; decided_ = false; slice_ = nextSlice_; }
    // tied rests keep playing past the loop's edge: wrap like a normal Hold loop
    if (eu.tie && !fading_) {
      float r = a_.rel(loopEnd_);
      if (!rev_ && r >= -xfadeSeam) jumpRaw(r - len_, (-r) / inc + 1);
      else if (rev_ && r <= -len_ + xfadeSeam) jumpRaw(r + len_, (r + len_) / inc + 1);
    }
  }
  float lpCoef() const { return store.decimation() >= 4 ? 0.55f : 1.f; }
  // Jump the read head to `rel` (relative to written() in delay mode, to loopEnd in Hold)
  // with a crossfade of `samples` output samples.
  void jump(float rel, float samples) { jumpRaw(rel, samples); }
  void jumpRaw(float rel, float samples) {
    if (fading_) { a_ = b_; cacheA_ = cacheB_; }
    b_.set(rel, hold_ ? loopEnd_ : store.written());
    g_ = 0; gInc_ = 1.f / (samples < 1 ? 1 : samples); fading_ = true;
  }

  Tap a_, b_;
  w2::ReadCache cacheA_, cacheB_;
  bool fading_ = false, hold_ = false, rev_ = false;
  float g_ = 0, gInc_ = 1;
  float dCur_ = 1000, dTarget_ = -1, len_ = 1000, period_ = 1000;
  uint32_t loopEnd_ = 0;
  float acc_ = 0; int accN_ = 0;
  int32_t ticks_ = 0;
  float lp_ = 0, cycle_ = 0;
  bool lastAuto_ = false;
  float grid_ = 0, lastSpeed_ = 1.f;
  uint32_t clock_ = 0;            // output samples since boot (same on both sides)
  int32_t base_ = 0, baseHold_ = 0;
  bool tape_ = false; uint32_t tapeIdx_ = 0; w2::ReadCache cacheW_;
  bool wasStopped_ = false; float gate_ = 1.f;
  int rot_ = 0;                   // start point, in grid steps from where the loop was held
  int win_ = 0;                   // window slid back, in grid steps (Mode + middle fader)
  uint32_t holdEnd_ = 0;          // loop end where it was held
  bool euActive_ = false, decided_ = false; int step_ = 0, slice_ = -1, nextSlice_ = -1; float stepLeft_ = 0, env_ = 1.f, envTarget_ = 1.f;
};

class DualLoopingDelay {
 public:
  static const char *name() { return "Dual Looping Delay"; }
  static const char *keyLabel(int k) {
    static const char *l[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12"};
    return l[k % 12];
  }
  static const char *shiftLabel(int k) {
    static const char *l[12] = {"PLAY", "REV", "PING L+R", "CLEAR", "<GRID", "GRID>", "SYNC L+R", "SLOWER", "FASTER", "RND", "RND-AUTO", "MONO L+R"};
    return l[k % 12];
  }
  static const char *faderLabel(int i) { static const char *l[3] = {"Mix", "Feedback", "Delay feed"}; return l[i % 3]; }
  static const char *help() {
    return "Keys set each side's time in beats of the shared ping tempo. The octave switch transposes that side's loop or echoes: down = -12 (half speed), middle = normal, up = +12 (double speed). "
           "Tap Mode to Hold (freeze the last <time> into a loop); tap both Modes together to hold or release both sides on the same sample. "
           "Hold Mode + keys for the yellow functions. There is only one ping tempo: PING (Mode + D, tap twice) "
           "works from either side and sets the tempo for both, so both sides stay on the same grid; MONO is shared too. "
           "CLEAR (Mode + D#) erases that side's memory: echoes stop at once, and a held loop stays held but silent until you release Hold. Hold both Modes + top-row C, C#, D, D# or E for recording quality "
           "(22 kHz 8-bit, 11 kHz 8-bit, 8.8 kHz 8-bit, 22 kHz 4-bit, 11 kHz 4-bit); this clears both memories. "
           "Feedback: 100% sits on a plateau around 88% of the fader, above it the repeats grow. "
           "While a side is held, hold its Mode and move the middle fader to slide the loop back through older recorded audio, keeping its length (top = the loop as held, bottom = the oldest audio in memory, in 1/8-beat steps); feedback stays put until the fader passes its old position. "
           "EUCLID: hold both Mode buttons for 1 second. Both sides hold (if they weren't already) and each loop is cut into 8 slices "
           "played by an 8-step Euclidean rhythm, one step per slice. Keys 1-8 = number of hits, ROT = rotate the rhythm one step, "
           "SHUF = play the slices in a random order, ORDER = back to the original order, TIE = rests let the last slice ring on instead of muting. "
           "Mode + keys still work (rev plays slices backwards, RND-AUTO picks a random slice on every hit, phasing drifts the two rhythms apart). "
           "Tap a Mode to release that side and record something new; tap again and the new loop is chopped. "
           "RECURSIVE (hold both Modes and press the right B key; starts fresh: the loops are erased): each side becomes a Jaap Vink style feedback loop: delay > ring mod > reverb > VCA > back into the delay. "
           "An envelope follower turns the loop down as it gets louder, and each swell retunes the ring mod carrier to a new pitch. "
           "Keys = carrier pitch (octave switch +-12). Mix fader = dry/loop, middle fader = loop gain (low dies away, high keeps going), "
           "third fader = how much comes in. Tap Mode = CLOSE INPUT (the loop plays on its own). Mode + C PLAY (loop on/off), "
           "Mode + D# CLEAR, Mode + E COMP (light, medium, hard, max), Mode + A RND (retune now), Mode + B MONO (on by default here: both sides get the same input). Mode + F FILTER: the keys pick overtones 1-12 of the carrier for a resonant filter inside the loop (press the same key again to open it); Mode + F again = keys set the carrier. Mode + G GLIDE: the filter glides 2 s / 20 s / 60 s. Mode + middle fader = delay time on the 1/8-beat grid, "
           "Mode + Mix fader = ring mod amount (0 = plain echo, top = full ring mod), Mode + third fader = reverb amount. "
           "LEDs: yellow = running, white = compressor working hard, white blink = retune, off = stopped. Hold both 1 s (or both + right B again) to go back to the Dual Looper (the recursive sound fades out over 1.5 s).";
  }
  static const char *modeLabel() { return "tap: HOLD  |  hold: shift"; }
  static const char *bothModeLabel() { return "hold BOTH 1 s: looper / Euclid  |  BOTH + right B: recursive"; }
  // the alternate modes: 1 = Euclid, 2 = Recursive Feedback
  static int altCount() { return 2; }
  static const char *altName(int alt) { return alt == 2 ? "RECURSIVE" : "EUCLID"; }
  static const char *altLabel(int alt, int k) {
    static const char *eu[12] = {"1", "2", "3", "4", "5", "6", "7", "8", "ROT", "SHUF", "ORDER", "TIE"};
    static const char *rf[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
    return (alt == 2 ? rf : eu)[k % 12];
  }
  // Mode + key in the alternate modes ("" = does nothing)
  static const char *altShiftLabel(int alt, int k) {
    static const char *rf[12] = {"PLAY", "", "", "CLEAR", "COMP", "FILTER", "", "GLIDE", "", "RND", "", "MONO L+R"};
    return alt == 2 ? rf[k % 12] : shiftLabel(k);
  }
  static const char *altFaderLabel(int alt, int i) {
    static const char *rf[3] = {"Mix", "Loop gain", "Input feed"};
    return alt == 2 ? rf[i % 3] : faderLabel(i);
  }
  static const char *altModeLabel(int alt) { return alt == 2 ? "tap: CLOSE INPUT  |  hold: shift" : modeLabel(); }
  int altActive() const { return rfOn_.get() ? 2 : (euOn_.get() ? 1 : 0); }
  // Euclid sequencer state for one side (for OSC): step 0..7 and the loop slice 0..7 that is
  // sounding (-1 = rest); both -1 when that side is not sequencing.
  void seqState(int side, int &step, int &slice) const {
    step = c_[side].pubStep.get(); slice = step < 0 ? -1 : c_[side].pubSlice.get();
  }
  float debugFeedback() const { return fb_.get(); }   // for tests
  bool debugOverdub(int s) const { return c_[s].overdubbing(); }
  void debugEuclid(bool on) { euOn_.set(on); }                       // tests: leave Euclid without the gesture
  int32_t debugRetunes(int s) const { return rl_[s].pubRetunes.get(); }
  static const char *octLabel(int pos) { static const char *l[3] = {"-12", "0", "+12"}; return l[(pos + 1) % 3]; }

  void init(float sampleRate, w2::ChunkPool &pool) {
    uint8_t *ch[2][w2::SampleStore::kMaxChunks]; int n[2] = {0, 0};
    for (int i = 0; pool.available() > 0; i++) {
      int s = i & 1;
      if (n[s] >= w2::SampleStore::kMaxChunks) break;
      ch[s][n[s]++] = pool.take();
    }
    int m = n[0] < n[1] ? n[0] : n[1];
    for (int s = 0; s < 2; s++) { c_[s].store.setChunks(ch[s], m); }
    quality_ = DLD_DEFAULT_QUALITY;
    applyQuality(quality_);
    pingMs_ = 400;   // 150 BPM, like the DLD at power-up
    beats_[0] = 4; beats_[1] = 4;
    pubQuality_.set(quality_);
    for (int s = 0; s < 2; s++) { euMap_[s].set(0x76543210u); euPattern_[s].set(euclidPattern(euHits_[s], 0)); euTie_[s].set(false); }
    euOn_.set(false);
    mix_.set(0.5f); fb_.set(0.5f); feed_.set(1.f);
    for (int s = 0; s < 2; s++) { timeD_[s].set(c_[s].length()); }
    static const int apLen[2][4] = {{113, 167, 241, 359}, {127, 179, 263, 331}};
    for (int s = 0; s < 2; s++) { rl_[s].setup(&sine_, apMem_[s], apLen[s], 0x1234567u + 7919u * (uint32_t)s); rfNote_[s].set(0); rfFilt_[s].set(0); rfGlide_[s].set(1); rfFiltKeys_[s] = false; }
    rfOn_.set(false); rfGain_.set(0.f); rfMono_.set(true);
    for (int s = 0; s < 2; s++) { rfRing_[s].set(0.5f); rfRev_[s].set(0.6f); rfComp_[s].set(1); }
  }

  // ------------------------------------------------------------ control core
  void control(const w2::Panel &p, w2::Leds &leds) {

    for (int s = 0; s < 2; s++) {
      mode_[s].update(p.mode[s], p.ms);
      for (int k = 0; k < 12; k++) key_[s][k].update(p.key[s][k], p.ms);
      if (mode_[s].released) modeUpAt_[s] = p.ms;
      // a press that comes right after a release (< 60 ms) is the same press with a contact
      // or wiring glitch in it: keep it as one hold, so Mode + key can never turn into a tap
      if (!mode_[s].down) { fbAtPress_[s] = p.fader[w2::DECAY]; mixAtPress_[s] = p.fader[w2::MIX]; feedAtPress_[s] = p.fader[w2::VOLUME]; }   // where the faders were when Mode went down
      if (mode_[s].pressed && p.ms - modeUpAt_[s] >= 60) { shiftUsed_[s] = false; startActive_[s] = false; fbAtPress_[s] = p.fader[w2::DECAY]; mixAtPress_[s] = p.fader[w2::MIX]; feedAtPress_[s] = p.fader[w2::VOLUME]; }
      if (mode_[s].pressed && p.ms - modeUpAt_[s] < 60) { tapPending_[s] = false; mode_[s].downAt = downAtKeep_[s]; }
      if (mode_[s].pressed) downAtKeep_[s] = mode_[s].downAt;
    }
    // both Modes held: debounced, and a dropout of up to 60 ms on either button doesn't count
    // as letting go (so the 1 s Euclid hold isn't restarted by a flaky contact)
    auto held = [&](int s) { return mode_[s].down || (p.ms - modeUpAt_[s] < 60 && modeUpAt_[s] != 0); };
    const bool rf = rfOn_.get();
    bool bothDown = (mode_[0].down || mode_[1].down) && held(0) && held(1);   // both up at once = really let go
    // middle fader: feedback, or (while one Mode is held and the fader moves) that side's start point
    const float fd = p.fader[w2::DECAY];
    if (!fbInit_) { fbInit_ = true; fbFader_ = fd; }
    // Recursive: Mode + Mix fader = ring mod amount, Mode + third fader = reverb amount (that side).
    // The Mix and feed settings stay put until their fader passes its old position again.
    {
      const float fm = p.fader[w2::MIX], fv = p.fader[w2::VOLUME];
      if (!pickInit_) { pickInit_ = true; mixHeld_ = fm; feedHeld_ = fv; }
      bool ringNow = false, revNow = false;
      for (int s = 0; s < 2; s++) {
        if (rf && mode_[s].down && !bothDown) {
          if (!ringActive_[s] && absf(fm - mixAtPress_[s]) > 0.03f) { ringActive_[s] = true; shiftUsed_[s] = true; mixCatch_ = true; }
          if (!revActive_[s] && absf(fv - feedAtPress_[s]) > 0.03f) { revActive_[s] = true; shiftUsed_[s] = true; feedCatch_ = true; }
        } else if (!mode_[s].down) { ringActive_[s] = revActive_[s] = false; }
        if (ringActive_[s]) { ringNow = true; rfRing_[s].set(w2::clampf(fm, 0, 1)); }
        if (revActive_[s]) { revNow = true; rfRev_[s].set(w2::clampf(fv, 0, 1)); }
      }
      if (!ringNow) { if (mixCatch_ && passed(prevFm_, fm, mixHeld_)) mixCatch_ = false; if (!mixCatch_) mixHeld_ = fm; }
      if (!revNow) { if (feedCatch_ && passed(prevFv_, fv, feedHeld_)) feedCatch_ = false; if (!feedCatch_) feedHeld_ = fv; }
      prevFm_ = fm; prevFv_ = fv;
      mix_.set(mixHeld_);
      feed_.set(feedHeld_ * feedHeld_ * 1.5f);
    }
    bool startNow = false;
    for (int s = 0; s < 2; s++) {
      if (mode_[s].down && !bothDown && (rf || (c_[s].pubHold.get() && !euOn_.get()))) {
        float mv = fd - fbAtPress_[s]; if (mv < 0) mv = -mv;
        if (!startActive_[s] && mv > 0.03f) { startActive_[s] = true; shiftUsed_[s] = true; fbCatch_ = true; }
      } else if (!mode_[s].down) startActive_[s] = false;
      if (startActive_[s] && rf) {   // Recursive: Mode + middle fader = delay time on the 1/8-beat grid
        startNow = true; startReq_[s].set(-1);
        int maxSteps = rfMaxSteps(s);
        rfSteps_[s] = 1 + (int)(w2::clampf(fd, 0, 0.999f) * maxSteps);
      } else if (startActive_[s]) { startNow = true; startReq_[s].set((int32_t)(w2::clampf(fd, 0, 0.999f) * 1000.f)); }
      else startReq_[s].set(-1);
    }
    if (!startNow) {
      // after setting a start point, feedback picks up again once the fader passes its old value
      if (fbCatch_ && passed(prevFd_, fd, fbFader_)) fbCatch_ = false;
      if (!fbCatch_) fbFader_ = fd;
    }
    prevFd_ = fd;
    { float f = fbFader_;   // 0..0.85 -> 0..99 %, 0.85..0.92 -> 100 %, above -> up to 110 %
      fb_.set(f < 0.85f ? f / 0.85f * 0.99f : (f < 0.92f ? 1.f : 1.f + (f - 0.92f) / 0.08f * 0.1f));
      rfGain_.set(f * rf::kMaxGain); }   // Recursive: the same fader is the loop gain
    // both Mode buttons held + a left key C..G: recording quality (clears memory)
    if (bothDown) {
      if (!wasBoth_) { bothSince_ = p.ms; bothDone_ = false; }
      if (!rf) for (int k = 0; k < w2::Q_COUNT; k++) if (key_[0][k].pressed) {   // (not in Recursive: its memory is busy)
        quality_ = k; send(0, CMD_QUALITY, k); pubQuality_.set(k); shiftUsed_[0] = shiftUsed_[1] = true;
        bothDone_ = true;
      }
      // both Mode buttons + the RIGHT B key (bottom row, last key): in or out of Recursive Feedback.
      // A deliberate three-finger combo, so it is never reached by accident (Kai asked).
      if (key_[1][kRfKey].pressed) {
        euBlinkUntil_ = p.ms + 600;
        if (rf) { rfOn_.set(false); blinkColor_ = w2::LED_WHITE; fbCatch_ = mixCatch_ = feedCatch_ = false; }
        else {
          euOn_.set(false); rfOn_.set(true); blinkColor_ = w2::LED_PURPLE;
          fbCatch_ = mixCatch_ = feedCatch_ = false;   // the faders mean something new: no pick-up
          // start fresh: the looper's memory is erased and becomes the delay
          for (int s = 0; s < 2; s++) { rfStop_[s].set(false); rfClosed_[s].set(false); rfFilt_[s].set(0); rfGlide_[s].set(1); rfFiltKeys_[s] = false; }
          rfMono_.set(true);   // Recursive starts with the same (mono) input on both sides
        }
      }
      for (int s = 0; s < 2; s++) for (int k = 0; k < 12; k++) if (key_[s][k].pressed) { bothDone_ = true; shiftUsed_[0] = shiftUsed_[1] = true; }
      // both Mode buttons held for 1 s with no key: Dual Looper <-> Euclid (Recursive -> Dual Looper)
      if (!bothDone_ && p.ms - bothSince_ >= DLD_EUCLID_HOLD_MS) {
        bothDone_ = true; shiftUsed_[0] = shiftUsed_[1] = true;
        euBlinkUntil_ = p.ms + 600;   // both LEDs flicker in the new mode's colour
        if (rf) {                      // Recursive -> Dual Looper
          rfOn_.set(false); blinkColor_ = w2::LED_WHITE; fbCatch_ = mixCatch_ = feedCatch_ = false;
        } else if (euOn_.get()) {      // Euclid -> Dual Looper: the loops stay held and play straight
          euOn_.set(false); blinkColor_ = w2::LED_WHITE;
        } else {                       // Dual Looper -> Euclid
          euOn_.set(true); blinkColor_ = w2::LED_YELLOW;
          ageMs_.set(0); send(0, CMD_HOLD_BOTH, 1);   // chop what is in the loop right now
        }
      }
    }
    wasBoth_ = bothDown;
    for (int s = 0; s < 2; s++) {
      if (mode_[s].down && !bothDown) {
        // Mode held = shift
        for (int k = 0; k < 12; k++) if (key_[s][k].pressed) {
          shiftUsed_[s] = true; repeatAt_[s] = p.ms + DLD_REPEAT_DELAY_MS;
          if (rf) rfShiftKey(s, k); else shiftKey(s, k, p.ms);
        }
        // phasing keys repeat while held, so the drift speed can be swept like a knob
        if (!rf) for (int k = 7; k <= 8; k++) if (key_[s][k].down && !key_[s][k].pressed && (int32_t)(p.ms - repeatAt_[s]) >= 0) {
          shiftKey(s, k, p.ms); repeatAt_[s] = p.ms + DLD_REPEAT_MS;
        }
      } else if (!mode_[s].down) {
        for (int k = 0; k < 12; k++) if (key_[s][k].pressed) {
          if (rf && rfFiltKeys_[s]) {   // Recursive, FILTER keys: key = overtone 1..12 (again = open)
            rfFilt_[s].set(rfFilt_[s].get() == k + 1 ? 0 : k + 1);
          } else if (rf) rfNote_[s].set(k);   // Recursive: key = carrier pitch
          else if (euOn_.get()) euclidKey(s, k, p.ms);
          else beats_[s] = k + 1;   // time = 1..12 beats
        }
      }
      // a plain tap of Mode (released, not used as shift) toggles Hold — on release, like the DLD
      if (mode_[s].released && !shiftUsed_[s] && p.ms - mode_[s].downAt < 600 && p.ms - mode_[s].downAt >= DLD_MIN_TAP_MS) { tapAt_[s] = p.ms; tapPending_[s] = true; }
    }
    // pair taps that land close together into one "both at once" action
    if (tapPending_[0] && tapPending_[1]) {
      uint32_t first = tapAt_[0] < tapAt_[1] ? tapAt_[0] : tapAt_[1];
      ageMs_.set((int32_t)(p.ms - first));
      if (rf) {   // Recursive: close (or open) both inputs together
        bool anyOpen = !rfClosed_[0].get() || !rfClosed_[1].get();
        rfClosed_[0].set(anyOpen); rfClosed_[1].set(anyOpen);
      } else {
        bool anyHeld = c_[0].pubHold.get() || c_[1].pubHold.get();
        send(0, CMD_HOLD_BOTH, anyHeld ? 0 : 1);
      }
      tapPending_[0] = tapPending_[1] = false;
    }
    for (int s = 0; s < 2; s++) if (tapPending_[s] && p.ms - tapAt_[s] > DLD_TAP_WINDOW_MS) {
      if (rf) rfClosed_[s].set(!rfClosed_[s].get());   // Recursive: CLOSE INPUT
      else { ageMs_.set((int32_t)(p.ms - tapAt_[s])); send(s, CMD_HOLD); }   // backdate so the loop ends where you tapped
      tapPending_[s] = false;
    }

    // times: beats x ping, octave switch = DLD time switch (down /8, up +12)
    const float rate = (float)w2::kSampleRate / w2::qualityInfo(pubQuality_.get()).decimation;
    for (int s = 0; s < 2; s++) {
      transpose_[s].set(p.oct[s]);   // octave switch: loop pitch -12 / 0 / +12
      float beats = (float)beats_[s];
      float d = beats * pingMs_ * 0.001f * rate * (1.f + phase_[s]);
      uint32_t cap = c_[s].pubCapacity.get();
      float maxD = cap > 2048 ? cap - 1024.f : 512.f;
      clamped_[s] = d > maxD;
      if (clamped_[s]) d = maxD;
      if (d < 192.f) d = 192.f;
      timeD_[s].set(d);
      shownBeats_[s] = beats;
    }

    // Recursive: delay time in loop samples (22.05 kHz), steps of 1/8 beat
    for (int s = 0; s < 2; s++) {
      int mx = rfMaxSteps(s);
      if (rfSteps_[s] > mx) rfSteps_[s] = mx;
      rfTime_[s].set((float)rfSteps_[s] * rfGridSamples());
    }

    // LEDs
    for (int s = 0; s < 2; s++) {
      int32_t t = c_[s].pubTicks.get();
      if (t != lastTicks_[s]) { lastTicks_[s] = t; flashUntil_[s] = p.ms + 50; }
      bool flash = (int32_t)(flashUntil_[s] - p.ms) > 0;
      bool hold = c_[s].pubHold.get(), rev = c_[s].pubReverse.get();
      w2::LedColor c;
      if (mode_[s].down && !rf) c = ((p.ms - pingAnchor_) % pingMs_) < 60 ? w2::LED_WHITE : w2::LED_RED;   // shift: show ping
      else if (mode_[s].down) c = rfStop_[s].get() ? w2::LED_RED : w2::LED_PURPLE;   // Recursive, Mode held: purple (red = stopped)
      else if ((int32_t)(euBlinkUntil_ - p.ms) > 0) c = ((p.ms / 80) & 1) ? blinkColor_ : w2::LED_RED;   // mode changed: flicker
      else if (rf) {
        // Recursive: off = stopped, yellow = running, white = the compressor pulls hard, white blink = retune
        int32_t rt = rl_[s].pubRetunes.get();
        if (rt != lastRetunes_[s]) { lastRetunes_[s] = rt; retuneUntil_[s] = p.ms + 60; }
        if (rfStop_[s].get()) c = w2::LED_RED;
        else if ((int32_t)(retuneUntil_[s] - p.ms) > 0) c = w2::LED_WHITE;
        else if (rfFiltKeys_[s]) c = w2::LED_PURPLE;   // keys are playing the FILTER
        else c = rl_[s].pubComp.get() < 0.6f ? w2::LED_WHITE : w2::LED_YELLOW;
      }
      else if (stop_[s].get()) c = w2::LED_RED;   // stopped: LED off
      else if (euOn_.get() && hold) {             // Euclid: yellow on every hit, off on rests
        int32_t st = c_[s].pubStep.get();
        bool hit = st >= 0 && ((euPattern_[s].get() >> st) & 1);
        c = hit ? w2::LED_YELLOW : w2::LED_RED;
      }
      else if (euOn_.get()) c = ((p.ms / 120) & 1) ? w2::LED_WHITE : w2::LED_RED;   // Euclid, sampling: fast white blink
      else if (hold) c = flash ? (rev ? w2::LED_YELLOW : w2::LED_RED) : w2::LED_PURPLE;
      else c = flash ? w2::LED_RED : (rev ? w2::LED_YELLOW : w2::LED_WHITE);
      leds.color[s] = c;
    }
  }

  // ------------------------------------------------------------ audio core
  void process(const float *inL, const float *inR, float *outL, float *outR, int n) {
    const bool rfNow = rfOn_.get();
    if (rfNow != rfActive_) {
      rfActive_ = rfNow;
      if (rfNow) { if (rfTail_ > 0) { rfTail_ = 0; leaveRf(); } enterRf(); }
      else rfTail_ = kRfTail;   // leaving: let the recursive sound fade out before the looper takes the memory
    }
    if (rfNow) { processRf(inL, inR, outL, outR, n); return; }
    if (rfTail_ > 0) {
      processRf(inL, inR, outL, outR, n);
      rfTail_ -= n;
      if (rfTail_ <= 0) { rfTail_ = 0; leaveRf(); }
      return;
    }
    uint8_t m;
    for (int s = 0; s < 2; s++) c_[s].setTime(timeD_[s].get(), xfade(c_[s]));
    while (cmds_.pop(m)) command(m >> 7, (Cmd)((m >> 4) & 7), m & 15);
    if (resetReq_.get() != lastReset_) {   // RESET L+R: both sides restart from their start, on the same sample
      lastReset_ = resetReq_.get();
      // the side you pressed restarts from its start; the other side follows it by recording
      // time, so loops held together start together and loops held at different moments
      // still land on the same beat grid
      int lead = lastReset_ & 1;
      if (c_[lead].holding() && !c_[1 - lead].holding()) lead = 1 - lead;   // a side still delaying keeps the beat
      int o = 1 - lead;
      for (int s = 0; s < 2; s++) c_[s].setTime(timeD_[s].get(), xfade(c_[s]));
      c_[lead].restart(xfade(c_[lead]));
      c_[o].restart(xfade(c_[o]));
      if (c_[o].holding()) c_[o].syncTo(c_[lead].contentTime(), xfade(c_[o]));
      c_[0].flash(); c_[1].flash();
    }
    for (int s = 0; s < 2; s++) {   // Mode + middle fader: start point
      int32_t v = startReq_[s].get();
      if (v != lastStartReq_[s]) { lastStartReq_[s] = v; if (v >= 0) c_[s].setWindow(v * 0.001f, gridStore(c_[s]), xfade(c_[s])); }
    }
    const float mixT = mix_.get(), fb = fb_.get(), feed = feed_.get();
    const bool mono = mono_.get();
    float seam[2], grid[2], fbS[2];
    for (int s = 0; s < 2; s++) {
      c_[s].stopped = stop_[s].get();
      { int32_t tr = transpose_[s].get(); c_[s].speed = tr > 0 ? 2.f : (tr < 0 ? 0.5f : 1.f); }
      c_[s].eu.on = euOn_.get();
      c_[s].eu.pattern = (uint8_t)euPattern_[s].get();
      c_[s].eu.map = euMap_[s].get();
      c_[s].eu.tie = euTie_[s].get();
      seam[s] = DLD_SEAM_MS * 0.001f * c_[s].storeRate();
      // Euclid mode, side released to sample something new: record it clean (no old echoes
      // mixed in), so the next chop holds only what you just played
      fbS[s] = (euOn_.get() && !c_[s].holding()) ? 0.f : fb;
      grid[s] = gridStore(c_[s]);
    }
    for (int i = 0; i < n; i++) {
      mixS_ += (mixT - mixS_) * 0.002f;
      float dry = w2::clampf(2.f * (1.f - mixS_), 0, 1), wet = w2::clampf(2.f * mixS_, 0, 1);
      float xl = inL[i], xr = inR[i];
      if (mono) xl = xr = 0.5f * (xl + xr);
      float yl = c_[0].tick(xl * feed, fbS[0], seam[0], autoRnd_[0].get(), rng_, grid[0]);
      float yr = c_[1].tick(xr * feed, fbS[1], seam[1], autoRnd_[1].get(), rng_, grid[1]);
      outL[i] = w2::softClip(inL[i] * dry + yl * wet);
      outR[i] = w2::softClip(inR[i] * dry + yr * wet);
    }
    c_[0].publish(); c_[1].publish();
  }

  // ------------------------------------------------------------ Recursive Feedback (audio core)
  // Entering: Recursive starts fresh.  The looper's memory is erased and all of it becomes
  // the 16-bit delay line (Kai chose this over keeping a held loop for LOOP IN).
  void enterRf() {
    for (int s = 0; s < 2; s++) {
      Channel &ch = c_[s];
      w2::SampleStore &st = ch.store;
      if (ch.holding()) ch.setHold(false, 0, DLD_XFADE_MS * 0.001f * w2::kSampleRate);
      st.erase();
      uint8_t *all[rf::Delay16::kMax]; int n = st.chunkCount();
      if (n > rf::Delay16::kMax) n = rf::Delay16::kMax;
      for (int i = 0; i < n; i++) all[i] = st.chunkAt(i);
      rl_[s].dl.setChunks(all, n);
      rl_[s].clear();
      pubRfCap_[s].set(rl_[s].dl.cap);
      inGate_[s] = 1.f; prevY_[s] = 0.f;
    }
  }
  // Leaving: the delay's memory goes back to the looper, which starts fresh too.
  void leaveRf() {
    for (int s = 0; s < 2; s++) {
      c_[s].store.erase();
      rl_[s].dl.release();
    }
  }
  void processRf(const float *inL, const float *inR, float *outL, float *outR, int n) {
    uint8_t m;
    while (cmds_.pop(m)) {}   // looper commands don't apply here
    const float mixT = mix_.get(), feed = feed_.get(), gain = rfGain_.get();
    const bool mono = rfMono_.get();   // Recursive has its own MONO, on by default
    bool closed[2];
    for (int s = 0; s < 2; s++) {
      rf::Loop &L = rl_[s];
      int32_t v = rfClearReq_[s].get();
      if (v != lastClear_[s]) { lastClear_[s] = v; L.clear(); }
      v = rfRndReq_[s].get();
      if (v != lastRnd_[s]) { lastRnd_[s] = v; L.retune(); }
      L.gain = gain;
      L.delay = rfTime_[s].get();
      L.semis = (float)rfNote_[s].get() + 12.f * (float)transpose_[s].get();
      L.stopped = rfStop_[s].get();
      L.ring = rfRing_[s].get(); L.reverb = rfRev_[s].get(); L.compStep = rfComp_[s].get();
      L.filterHarm = rfFilt_[s].get(); L.glideStep = rfGlide_[s].get();
      L.block(n / 2);
      closed[s] = rfClosed_[s].get();
    }
    for (int i = 0; i + 1 < n; i += 2) {
      mixS_ += (mixT - mixS_) * 0.004f;
      float fade = 1.f;   // leaving Recursive: the wet sound fades out (input closed) instead of stopping dead
      if (rfTail_ > 0) { fade = (float)(rfTail_ - i) / kRfTail; fade = fade > 0 ? fade * fade : 0; }
      const float dry = w2::clampf(2.f * (1.f - mixS_), 0, 1), wet = w2::clampf(2.f * mixS_, 0, 1) * fade;
      float o[2][2];
      for (int s = 0; s < 2; s++) {
        const float *in = s ? inR : inL;
        float a = in[i], b = in[i + 1];
        if (mono) { a = 0.5f * (inL[i] + inR[i]); b = 0.5f * (inL[i + 1] + inR[i + 1]); }
        const float x = 0.5f * (a + b);
        inGate_[s] += ((closed[s] || rfTail_ > 0 ? 0.f : 1.f) - inGate_[s]) * 0.004f;   // CLOSE INPUT, no click
        const float y = rl_[s].step(x * feed * inGate_[s]);
        const float y0 = 0.5f * (prevY_[s] + y); prevY_[s] = y;            // back up to 44.1 kHz
        o[s][0] = w2::softClip(a * dry + y0 * wet);
        o[s][1] = w2::softClip(b * dry + y * wet);
      }
      outL[i] = o[0][0]; outL[i + 1] = o[0][1];
      outR[i] = o[1][0]; outR[i + 1] = o[1][1];
    }
    c_[0].publish(); c_[1].publish();
  }

  // ------------------------------------------------------------ status
  void status(int side, w2::Text &t, float &progress) {
    Channel &c = c_[side];
    bool hold = c.pubHold.get();
    if (rfOn_.get()) {
      static const char *nm[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
      rf::Loop &L = rl_[side];
      int tr = transpose_[side].get();
      t.str("RECURSIVE  ").str(nm[rfNote_[side].get() % 12]).num(4 + tr).str(" (").num((int)(L.pubHz.get() + 0.5f)).str(" Hz)  delay ");
      int k = rfSteps_[side], w = k / 8, f = k % 8;
      if (w) t.num(w);
      if (w && f) t.str(" ");
      if (f) t.num(f).str("/8");
      t.str(k <= 8 ? " beat " : " beats ").fixed(rfTime_[side].get() / rf::kRate, 2).str(" s");
      static const char *cn[rf::kCompSteps] = {"light", "medium", "hard", "max"};
      t.str("  ring ").num((int)(rfRing_[side].get() * 100.f + 0.5f)).str("%  reverb ").num((int)(rfRev_[side].get() * 100.f + 0.5f))
       .str("%  comp ").str(cn[rfComp_[side].get() % rf::kCompSteps]).str(" ").fixed(rf::dbf(L.pubComp.get()), 1).str(" dB");
      t.str("  gain ").fixed(rfGain_.get(), 1);
      { static const char *gl[3] = {"2 s", "20 s", "60 s"};
        int h = rfFilt_[side].get(); float fhz = L.pubFilterHz.get();
        if (h > 0) t.str("  filter overtone ").num(h).str(" -> ").num((int)(fhz + 0.5f)).str(" Hz (glide ").str(gl[rfGlide_[side].get() % 3]).str(")");
        else if (fhz > 0) t.str("  filter opening");
        if (rfFiltKeys_[side]) t.str("  [keys = FILTER]"); }
      if (fbCatch_) t.str(" (middle fader: pass ").num((int)(fbFader_ * 100.f + 0.5f)).str("% to change)");
      if (rfClosed_[side].get()) t.str("  input closed");
      if (rfStop_[side].get()) t.str("  STOPPED");
      if (startActive_[side]) t.str("  (fader = delay time)");
      if (ringActive_[side]) t.str("  (fader = ring mod)");
      if (revActive_[side]) t.str("  (fader = reverb)");
      progress = L.pubPos.get();
      return;
    }
    if (euOn_.get()) {
      int32_t step = c.pubStep.get();
      uint8_t pat = (uint8_t)euPattern_[side].get();
      t.str("EUCLID ").num(euHits_[side]).str("/8  ");
      char cells[9];
      for (int i = 0; i < 8; i++) cells[i] = i == step ? ((pat >> i) & 1 ? 'X' : '_') : ((pat >> i) & 1 ? 'x' : '.');
      cells[8] = 0;
      t.str(cells);
      if (euShuffled_[side]) t.str("  shuf");
      if (euTie_[side].get()) t.str("  tie");
      if (c.pubReverse.get()) t.str("  rev");
      if (transpose_[side].get()) t.str(transpose_[side].get() > 0 ? "  +12" : "  -12");
      if (autoRnd_[side].get()) t.str("  rnd-auto");
      if (stop_[side].get()) t.str("  STOPPED");
      if (!hold) t.str("  (recording: tap Mode to chop)");
      progress = c.pubPos.get();
      return;
    }
    if (stop_[side].get()) t.str("STOPPED  ");
    t.str(hold ? "HOLD  " : "delay ");
    float b = shownBeats_[side];
    if (b < 1.f) t.num((int)(b * 8 + 0.5f)).str("/8"); else t.num((int)b);
    t.str(b == 1.f ? " beat " : " beats ");
    float rate = (float)w2::kSampleRate / w2::qualityInfo(pubQuality_.get()).decimation;
    float want = timeD_[side].get(), have = c.pubLen.get();
    if (hold && have > 0 && have < want - 1.f) {
      t.fixed(have / rate, 2).str(" s (only this much recorded)");
    } else {
      t.fixed(want / rate, 2).str(" s");
      if (clamped_[side]) t.str(" (memory full)");
    }
    if (c.pubReverse.get()) t.str("  rev");
    if (transpose_[side].get()) t.str(transpose_[side].get() > 0 ? "  +12" : "  -12");
    if (phase_[side] != 0.f) {
      // how far this side slips against the grid every time it goes round
      float msPerLoop = absf(phase_[side]) * want / rate * 1000.f;
      t.str(phase_[side] > 0 ? "  +" : "  -").fixed(absf(phase_[side]) * 100.f, 2).str("% (")
       .str(phase_[side] > 0 ? "+" : "-").num((int)(msPerLoop + 0.5f)).str(" ms/loop)");
    }
    if (autoRnd_[side].get()) t.str("  rnd-auto");
    if (hold && c.pubStart.get() > 0) {   // start point, in beats (grid = 1/8 beat)
      int k = c.pubStart.get(), w = k / 8, f = k % 8;
      t.str("  start +");
      if (w) t.num(w);
      if (w && f) t.str(" ");
      if (f) t.num(f).str("/8");
      t.str(k <= 8 ? " beat" : " beats");
    }
    if (hold && c.pubWin.get() > 0) {   // window slid back into older memory
      int k = c.pubWin.get(), w = k / 8, f = k % 8;
      t.str("  window -");
      if (w) t.num(w);
      if (w && f) t.str(" ");
      if (f) t.num(f).str("/8");
      t.str(k <= 8 ? " beat" : " beats");
    }
    if (startActive_[side]) t.str("  (fader = slide window)");
    progress = c.pubPos.get();
  }
  void globalStatus(w2::Text &t) {
    if (rfOn_.get()) {
      uint32_t cap = pubRfCap_[0].get() < pubRfCap_[1].get() ? pubRfCap_[0].get() : pubRfCap_[1].get();
      t.str("RECURSIVE  |  ping ").num((int)(60000.f / pingMs_ + 0.5f)).str(" bpm  |  delay up to ")
       .fixed(cap / rf::kRate, 2).str(" s per side  |  input ").str(rfMono_.get() ? "mono" : "stereo");
      return;
    }
    if (euOn_.get()) t.str("EUCLID  |  ");
    t.str("ping ").num((int)(60000.f / pingMs_ + 0.5f)).str(" bpm  |  ").str(w2::qualityInfo(pubQuality_.get()).label)
     .str(", max ").fixed(maxSeconds(), 1).str(" s per side  |  input ").str(mono_.get() ? "mono" : "stereo");
  }
  float maxSeconds() const {
    return c_[0].pubCapacity.get() / ((float)w2::kSampleRate / w2::qualityInfo(pubQuality_.get()).decimation);
  }

 private:
  static float absf(float x) { return x < 0 ? -x : x; }
  void send(int side, Cmd c, int arg = 0) { cmds_.push(pack(side, c, arg)); }
  float xfade(Channel &) const { return DLD_XFADE_MS * 0.001f * w2::kSampleRate; }
  float gridStore(Channel &c) const { return pingMs_ * 0.001f * c.storeRate() / DLD_GRID_DIV; }

  // Recursive: one delay step = 1/8 beat, in loop samples (22.05 kHz)
  float rfGridSamples() const { return pingMs_ * 0.001f * rf::kRate / DLD_GRID_DIV; }
  int rfMaxSteps(int s) const {
    uint32_t cap = pubRfCap_[s].get();
    if (!cap) cap = (uint32_t)c_[s].store.chunkCount() * rf::Delay16::kSpc;
    int m = (int)(((float)cap - 64.f) / rfGridSamples());
    return m < 1 ? 1 : m;
  }
  void rfShiftKey(int s, int k) {
    switch (k) {
      case 0: rfStop_[s].set(!rfStop_[s].get()); break;                      // PLAY: loop on/off
      case 3: rfClearReq_[s].set(rfClearReq_[s].get() + 1); break;          // CLEAR
      case 4: rfComp_[s].set((rfComp_[s].get() + 1) % rf::kCompSteps); break;   // COMP: light > medium > hard > very hard
      case 5: rfFiltKeys_[s] = !rfFiltKeys_[s]; break;                       // FILTER: keys pick overtones / carrier
      case 7: rfGlide_[s].set((rfGlide_[s].get() + 1) % 3); break;          // GLIDE: 2 s > 20 s > 60 s
      case 9: rfRndReq_[s].set(rfRndReq_[s].get() + 1); break;               // RND: retune now
      case 11: rfMono_.set(!rfMono_.get()); break;                           // MONO L+R (Recursive's own)
      default: break;                                                        // the other keys do nothing here
    }
  }
  void shiftKey(int s, int k, uint32_t ms) {
    switch (k) {
      case 0: stop_[s].set(!stop_[s].get()); break;   // PLAY (start/stop): stop mutes this side; start = play from the top
      case 1: send(s, CMD_REVERSE); break;
      case 2:   // Ping: tap twice
        if (lastPing_ && ms - lastPing_ > 40 && ms - lastPing_ < 4000) { pingMs_ = ms - lastPing_; pingAnchor_ = ms; }
        lastPing_ = ms;
        break;
      case 3: send(s, CMD_CLEAR); phase_[s] = 0; break;
      case 4: send(s, CMD_SHIFT, 0); break;
      case 5: send(s, CMD_SHIFT, 1); break;
      case 6:   // SYNC L+R: both loops back to where they were held, together; grid offsets, phasing and RND-AUTO reset
        phase_[0] = phase_[1] = 0; autoRnd_[0].set(false); autoRnd_[1].set(false);
        resetReq_.set(((resetReq_.get() >> 1) + 1) << 1 | s);   // which side's Mode: that side leads
        break;
      case 7: phase_[s] += DLD_PHASE_STEP; if (phase_[s] > DLD_PHASE_MAX) phase_[s] = DLD_PHASE_MAX; break;   // SLOWER
      case 8: phase_[s] -= DLD_PHASE_STEP; if (phase_[s] < -DLD_PHASE_MAX) phase_[s] = -DLD_PHASE_MAX; break;   // FASTER
      case 9: send(s, CMD_RANDOM); break;          // RND: jump to a new random start, at once
      case 10: autoRnd_[s].set(!autoRnd_[s].get()); break;   // RND-AUTO: a new random start every cycle
      case 11: mono_.set(!mono_.get()); break;
      default: break;
    }
    if (phase_[s] > -1e-5f && phase_[s] < 1e-5f) phase_[s] = 0;
  }

  void euclidKey(int s, int k, uint32_t ms) {
    if (k < 8) euHits_[s] = k + 1;
    else if (k == 8) euRot_[s] = (euRot_[s] + 1) & 7;
    else if (k == 9) {               // shuffle the slice order
      ctlRng_.s ^= ms * 2654435761u; if (!ctlRng_.s) ctlRng_.s = 1;
      int o[8]; for (int i = 0; i < 8; i++) o[i] = i;
      for (int i = 7; i > 0; i--) { int j = (int)(ctlRng_.next() % (uint32_t)(i + 1)); int t = o[i]; o[i] = o[j]; o[j] = t; }
      uint32_t m = 0; for (int i = 0; i < 8; i++) m |= (uint32_t)o[i] << (i * 4);
      euMap_[s].set(m); euShuffled_[s] = true;
    } else if (k == 10) { euMap_[s].set(0x76543210u); euShuffled_[s] = false; euRot_[s] = 0; }
    else if (k == 11) euTie_[s].set(!euTie_[s].get());
    euPattern_[s].set(euclidPattern(euHits_[s], euRot_[s]));
  }
 public:
  // Euclidean rhythm: k hits spread as evenly as possible over 8 steps, rotated by rot.
  static uint8_t euclidPattern(int k, int rot) {
    uint8_t p = 0;
    for (int i = 0; i < 8; i++) if (((i + 8 - (rot & 7)) * k) % 8 < k) p |= (uint8_t)(1 << i);
    return p;
  }
 private:
  void applyQuality(int q) {
    for (int s = 0; s < 2; s++) {
      c_[s].store.configure(q, &mu_);
      c_[s].setup(4 * 0.4f * c_[s].storeRate());
    }
  }

  void command(int s, Cmd c, int arg) {
    Channel &ch = c_[s];
    float xf = DLD_XFADE_MS * 0.001f * w2::kSampleRate;
    switch (c) {
      case CMD_HOLD: {
        uint32_t back = (uint32_t)(ageMs_.get() * 0.001f * ch.storeRate());
        ch.setHold(!ch.holding(), back, xf);
        break;
      }
      case CMD_HOLD_BOTH: {
        for (int i = 0; i < 2; i++) {
          uint32_t back = (uint32_t)(ageMs_.get() * 0.001f * c_[i].storeRate());
          c_[i].setHold(arg != 0, back, xf);
        }
        break;
      }
      case CMD_REVERSE: ch.toggleReverse(xf); ch.flash(); break;
      case CMD_CLEAR: ch.clear(); ch.flash(); break;
      case CMD_SYNC: ch.syncTo(c_[1 - s].contentTime(), xf); ch.flash(); break;
      case CMD_SHIFT: ch.shiftWindow(arg ? 1.f : -1.f, gridStore(ch), xf); ch.flash(); break;
      case CMD_RANDOM: {
        float g = gridStore(ch);
        int n = ch.gridSteps(g);
        if (n > 1) ch.rotateSteps(1 + (int)(rng_.next() % (n - 1)), g, xf);
        ch.flash();
        break;
      }
      case CMD_QUALITY: applyQuality(arg); break;
    }
  }

  w2::MuLawTable mu_;
  Channel c_[2];
  // Recursive Feedback
  rf::Sine sine_;
  rf::Loop rl_[2];
  float apMem_[2][900];
  w2::Shared<bool> rfOn_, rfStop_[2], rfClosed_[2];
  w2::Shared<int32_t> rfClearReq_[2], rfRndReq_[2], rfNote_[2];
  w2::Shared<int32_t> rfFilt_[2], rfGlide_[2];   // FILTER overtone (0 = open), glide step
  bool rfFiltKeys_[2] = {false, false};          // control core: keys pick filter overtones
  w2::Shared<float> rfTime_[2], rfGain_, rfRing_[2], rfRev_[2];
  w2::Shared<int32_t> rfComp_[2];
  w2::Shared<uint32_t> pubRfCap_[2];
  static const int kRfKey = 11;   // both Modes + right B = Recursive Feedback in/out
  bool rfActive_ = false;
  int32_t rfTail_ = 0;                                         // audio core: samples of fade-out left after leaving Recursive
  static const int32_t kRfTail = (int32_t)(1.5f * w2::kSampleRate);                                      // audio core only
  int32_t lastClear_[2] = {0, 0}, lastRnd_[2] = {0, 0};
  float inGate_[2] = {1.f, 1.f}, prevY_[2] = {0.f, 0.f};
  int rfSteps_[2] = {8, 8};                                    // control core only
  float mixAtPress_[2] = {0, 0}, feedAtPress_[2] = {0, 0}, mixHeld_ = 0.5f, feedHeld_ = 0.5f;
  bool ringActive_[2] = {false, false}, revActive_[2] = {false, false}, mixCatch_ = false, feedCatch_ = false, pickInit_ = false;
  int32_t lastRetunes_[2] = {0, 0};
  uint32_t retuneUntil_[2] = {0, 0};
  w2::LedColor blinkColor_ = w2::LED_YELLOW;
  Rng rng_;
  w2::CommandQueue cmds_;
  w2::Shared<float> mix_, fb_, feed_, timeD_[2];
  w2::Shared<int32_t> ageMs_, pubQuality_;
  w2::Shared<bool> mono_, autoRnd_[2];
  w2::Shared<bool> rfMono_;   // Recursive only: both sides get L+R mixed (default on)
  w2::Shared<bool> euOn_, euTie_[2];
  w2::Shared<int32_t> transpose_[2];
  w2::Shared<bool> stop_[2];               // START/STOP per side
  w2::Shared<int32_t> resetReq_;           // RESET L+R: bumped by the control core
  int32_t lastReset_ = 0;                  // audio core only
  w2::Shared<int32_t> startReq_[2];        // Mode + middle fader: start point 0..1000, -1 = not in use
  int32_t lastStartReq_[2] = {-1, -1};     // audio core only
  w2::Shared<int32_t> euPattern_[2];
  w2::Shared<uint32_t> euMap_[2];
  float mixS_ = 0.5f;
  // control core only
  w2::Button mode_[2], key_[2][12];
  bool shiftUsed_[2] = {false, false};
  uint32_t euBlinkUntil_ = 0;
  uint32_t modeUpAt_[2] = {0, 0}, downAtKeep_[2] = {0, 0};
  // Mode + middle fader = slide the loop window; feedback stays where it was until the fader comes back to it
  float fbFader_ = 0.f, fbAtPress_[2] = {0, 0};
  bool startActive_[2] = {false, false}, fbCatch_ = false, fbInit_ = false;
  float prevFd_ = 0, prevFm_ = 0, prevFv_ = 0;   // fader positions on the last control pass
  // a fader "picks up" its old value again when it comes near it or moves across it (a fast
  // move can jump over the near zone between two 2 ms passes)
  static bool passed(float prev, float now, float target) {
    float d = now - target; if (d < 0) d = -d;
    return d < 0.03f || (prev - target) * (now - target) <= 0.f;
  }
  uint32_t tapAt_[2] = {0, 0};
  bool tapPending_[2] = {false, false};
  int quality_ = 0;
  int beats_[2] = {4, 4};
  float phase_[2] = {0, 0}, shownBeats_[2] = {4, 4};
  bool clamped_[2] = {false, false};
  uint32_t pingMs_ = 400, lastPing_ = 0, pingAnchor_ = 0;
  int32_t lastTicks_[2] = {0, 0};
  uint32_t repeatAt_[2] = {0, 0};
  bool wasBoth_ = false, bothDone_ = true;
  uint32_t bothSince_ = 0;
  int euHits_[2] = {5, 5}, euRot_[2] = {0, 0};
  bool euShuffled_[2] = {false, false};
  Rng ctlRng_;
  uint32_t flashUntil_[2] = {0, 0};
};

}  // namespace dld
