// A simple 2-channel looper for the Wingie2.
//
// Left side records the left input, right side the right input.  Each side has:
//   Mode button   EMPTY -> RECORD -> PLAY -> OVERDUB -> PLAY -> ...   (acts on press)
//                 hold 1 s: clear the loop
//   Key C         play / stop (play restarts from the top)
//   Key D         reverse on/off
//   Octave switch playback speed: down = half speed, middle = normal, up = double
// Shared faders:
//   Mix     dry input  <->  loops (both at full in the middle)
//   Decay   how much of the old loop survives each overdub pass (top = all of it)
//   Volume  input gain into the looper and the monitor
// LED: red = empty, purple = recording, white = playing (blinks red at the loop
// start), yellow = overdubbing, white/red slow blink = stopped.
#pragma once
#include "../../core/w2_core.h"
#include "looper_config.h"

namespace looper {

enum State : int32_t { EMPTY = 0, RECORDING, PLAYING, OVERDUBBING, STOPPED };
enum Cmd : uint8_t { CMD_MODE = 0, CMD_PLAY_STOP, CMD_CLEAR, CMD_REVERSE };   // + side * 16

// ------------------------------------------------------------------ sample storage
#if LOOPER_STORE_MULAW
static const int kBytesPerSample = 1;
#else
static const int kBytesPerSample = 2;
#endif
static const uint32_t kSamplesPerChunk = w2::kChunkBytes / kBytesPerSample;

struct MuLaw {
  float decode[256];
  MuLaw() {
    for (int i = 0; i < 256; i++) {
      int u = ~i & 0xff;
      int sign = u & 0x80, exponent = (u >> 4) & 7, mantissa = u & 0x0f;
      int mag = (((mantissa << 3) + 0x84) << exponent) - 0x84;
      decode[i] = (sign ? -mag : mag) / 32768.f;
    }
  }
  static uint8_t encode(float x) {
    int s = (int)(w2::clampf(x, -1.f, 1.f) * 32767.f);
    int sign = 0;
    if (s < 0) { s = -s; sign = 0x80; }
    s += 0x84;
    if (s > 32635 + 0x84) s = 32635 + 0x84;
    int exponent = 7;
    for (int mask = 0x4000; (s & mask) == 0 && exponent > 0; mask >>= 1) exponent--;
    int mantissa = (s >> (exponent + 3)) & 0x0f;
    return (uint8_t)~(sign | (exponent << 4) | mantissa);
  }
};

struct Track {
  // storage
  static const int kMaxChunks = 256;
  uint8_t *chunks[kMaxChunks];
  int nChunks = 0;
  uint32_t capacity = 0;   // storage samples
  const MuLaw *mu = nullptr;

  inline float get(uint32_t i) const {
    uint8_t *c = chunks[i / kSamplesPerChunk];
    uint32_t o = i % kSamplesPerChunk;
#if LOOPER_STORE_MULAW
    return mu->decode[c[o]];
#else
    return ((int16_t *)c)[o] * (1.f / 32768.f);
#endif
  }
  inline void put(uint32_t i, float v) {
    uint8_t *c = chunks[i / kSamplesPerChunk];
    uint32_t o = i % kSamplesPerChunk;
#if LOOPER_STORE_MULAW
    c[o] = MuLaw::encode(v);
#else
    ((int16_t *)c)[o] = (int16_t)(w2::clampf(v, -1.f, 1.f) * 32767.f);
#endif
  }

  // state (audio core only)
  State state = EMPTY;
  uint32_t length = 0;     // storage samples, valid when not EMPTY/RECORDING
  uint32_t idx = 0;        // head cell
  float frac = 0;          // position inside the cell
  float acc = 0, lastAvg = 0; int accN = 0;
  bool reverse = false;
  float playGain = 0, playTarget = 0;
  float dubAmt = 0, dubTarget = 0;
  bool clearWhenSilent = false;

  // published for the control core / status
  w2::Shared<int32_t> pubState;
  w2::Shared<uint32_t> pubLength, pubPos, pubWraps;
  w2::Shared<int32_t> pubReverse;
  uint32_t wraps = 0;

  void startRecording() {
    if (!capacity) return;
    state = RECORDING; idx = 0; frac = 0; acc = 0; accN = 0;
  }
  void finishRecording(float rate) {
    length = idx;
    if (length < (uint32_t)(0.05f * rate)) { state = EMPTY; length = 0; return; }   // too short: forget it
    uint32_t fade = (uint32_t)(LOOPER_SEAM_FADE_MS * 0.001f * rate);
    if (fade > length / 4) fade = length / 4;
    for (uint32_t i = 0; i < fade; i++) {
      float g = (float)i / fade;
      put(i, get(i) * g);
      put(length - 1 - i, get(length - 1 - i) * g);
    }
    idx = reverse ? length - 1 : 0; frac = reverse ? 0.999f : 0;
    acc = 0; accN = 0;
    playGain = playTarget = 1; dubAmt = dubTarget = 0;
    state = PLAYING;
  }
  void restart() {
    idx = reverse ? length - 1 : 0; frac = reverse ? 0.999f : 0;
    playGain = 0; playTarget = 1; dubAmt = dubTarget = 0; acc = 0; accN = 0;
    state = PLAYING;
  }
  void stop() { playTarget = 0; dubTarget = 0; }

  void command(Cmd c, float rate) {
    switch (c) {
      case CMD_MODE:
        if (state == EMPTY) startRecording();
        else if (state == RECORDING) finishRecording(rate);
        else if (state == PLAYING) { if (playTarget > 0) { state = OVERDUBBING; dubTarget = 1; } }
        else if (state == OVERDUBBING) { state = PLAYING; dubTarget = 0; }
        else if (state == STOPPED) restart();
        break;
      case CMD_PLAY_STOP:
        if (state == RECORDING) { finishRecording(rate); if (state == PLAYING) stop(); }
        else if (state == PLAYING || state == OVERDUBBING) { if (playTarget > 0) stop(); else playTarget = 1; }
        else if (state == STOPPED) restart();
        break;
      case CMD_CLEAR:
        if (state == RECORDING || state == STOPPED || state == EMPTY) { state = EMPTY; length = 0; playGain = 0; }
        else { clearWhenSilent = true; stop(); }
        break;
      case CMD_REVERSE:
        reverse = !reverse;
        break;
    }
  }

  inline void commit(float fb) {
    float avg = accN ? acc / accN : lastAvg;
    lastAvg = avg; acc = 0; accN = 0;
    if (dubAmt < 1e-4f) return;
    float keep = 1.f - dubAmt * (1.f - fb);
    put(idx, get(idx) * keep + avg * dubAmt);
  }

  // x: input sample after gain.  Returns the loop's output sample.
  inline float tick(float x, float inc, float fb, float rampCoef) {
    if (state == RECORDING) {
      acc += x; accN++;
      if (accN >= LOOPER_DECIMATION) {
        put(idx, acc / accN); acc = 0; accN = 0;
        if (++idx >= capacity) finishRecording(w2::kSampleRate / (float)LOOPER_DECIMATION);
      }
      return 0;
    }
    if (state != PLAYING && state != OVERDUBBING) return 0;

    playGain += (playTarget - playGain) * rampCoef;
    dubAmt += (dubTarget - dubAmt) * rampCoef;
    uint32_t nxt = idx + 1 >= length ? 0 : idx + 1;
    float y = w2::lerpf(get(idx), get(nxt), frac) * playGain;

    acc += x; accN++;
    if (!reverse) {
      frac += inc;
      while (frac >= 1.f) {
        frac -= 1.f; commit(fb);
        if (++idx >= length) { idx = 0; wraps++; }
      }
    } else {
      frac -= inc;
      while (frac < 0.f) {
        frac += 1.f; commit(fb);
        if (idx == 0) { idx = length - 1; wraps++; } else idx--;
      }
    }
    if (playTarget == 0 && playGain < 1e-3f) {   // fade-out finished
      playGain = 0; dubAmt = 0;
      if (clearWhenSilent) { clearWhenSilent = false; state = EMPTY; length = 0; }
      else { state = STOPPED; idx = 0; frac = 0; }
    }
    return y;
  }

  void publish() {
    pubState.set(state);
    pubLength.set(state == RECORDING ? idx : length);
    pubPos.set(idx);
    pubWraps.set(wraps);
    pubReverse.set(reverse ? 1 : 0);
  }
};

// ------------------------------------------------------------------ the app
class Looper {
 public:
  static const char *name() { return "2-channel looper"; }
  static const char *keyLabel(int) { return ""; }
  static const char *shiftLabel(int k) { return k == 0 ? "PLAY" : (k == 2 ? "REV" : ""); }
  static const char *faderLabel(int i) { static const char *l[3] = {"Mix", "Overdub keep", "Input gain"}; return l[i % 3]; }
  static const char *help() { return "Mode: record, play, overdub. Hold Mode 1 s to clear. Octave switch = speed."; }
  static const char *modeLabel() { return "REC / PLAY / DUB  |  hold 1 s: clear"; }
  static const char *bothModeLabel() { return ""; }
  static int altCount() { return 0; }
  static const char *altName(int) { return ""; }
  static const char *altLabel(int, int k) { return keyLabel(k); }
  static const char *altShiftLabel(int, int k) { return shiftLabel(k); }
  static const char *altFaderLabel(int, int i) { return faderLabel(i); }
  static const char *altModeLabel(int) { return modeLabel(); }
  int altActive() const { return 0; }
  void seqState(int, int &step, int &slice) const { step = slice = -1; }
  static const char *octLabel(int pos) { static const char *l[3] = {"x0.5", "x1", "x2"}; return l[(pos + 1) % 3]; }
  void globalStatus(w2::Text &t) { t.str("max ").fixed(maxSeconds(), 1).str(" s per side"); }

  void init(float sampleRate, w2::ChunkPool &pool) {
    rate_ = sampleRate;
    storeRate_ = sampleRate / LOOPER_DECIMATION;
    // share the chunks out evenly, alternating sides
    for (int s = 0; s < 2; s++) { tr_[s].nChunks = 0; tr_[s].mu = &mu_; }
    for (int i = 0; pool.available() > 0; i++) {
      Track &t = tr_[i & 1];
      if (t.nChunks >= Track::kMaxChunks) break;
      t.chunks[t.nChunks++] = pool.take();
    }
    // keep both sides the same length
    int n = tr_[0].nChunks < tr_[1].nChunks ? tr_[0].nChunks : tr_[1].nChunks;
    for (int s = 0; s < 2; s++) { tr_[s].nChunks = n; tr_[s].capacity = n * kSamplesPerChunk; tr_[s].publish(); }
    mix_.set(0.5f); fb_.set(1.f); gain_.set(1.f);
    speed_[0].set(1.f); speed_[1].set(1.f);
    rampCoef_ = w2::smoothCoef(LOOPER_PLAY_FADE_MS / 4, sampleRate);
    paramCoef_ = w2::smoothCoef(10.f, sampleRate);
  }

  // ---- control core
  void control(const w2::Panel &p, w2::Leds &leds) {
    // faders
    float mix = p.fader[w2::MIX];
    float fb = p.fader[w2::DECAY] > 0.97f ? 1.f : p.fader[w2::DECAY];
    float vol = p.fader[w2::VOLUME];
    mix_.set(mix); fb_.set(fb); gain_.set(vol * vol * 4.f);

    for (int s = 0; s < 2; s++) {
      modeBtn_[s].update(p.mode[s], p.ms);
      playBtn_[s].update(p.key[s][0], p.ms);
      revBtn_[s].update(p.key[s][2], p.ms);
      if (modeBtn_[s].pressed) { send(s, CMD_MODE); clearSent_[s] = false; }
      if (modeBtn_[s].down && !clearSent_[s] && modeBtn_[s].heldMs(p.ms) >= LOOPER_CLEAR_HOLD_MS) {
        send(s, CMD_CLEAR); clearSent_[s] = true;
      }
      if (playBtn_[s].pressed) send(s, CMD_PLAY_STOP);
      if (revBtn_[s].pressed) send(s, CMD_REVERSE);
      speed_[s].set(p.oct[s] < 0 ? 0.5f : (p.oct[s] > 0 ? 2.f : 1.f));

      // LEDs
      State st = (State)tr_[s].pubState.get();
      uint32_t wraps = tr_[s].pubWraps.get();
      if (wraps != lastWraps_[s]) { lastWraps_[s] = wraps; flashUntil_[s] = p.ms + 60; }
      bool blink = (p.ms / 400) & 1;
      w2::LedColor c = w2::LED_RED;
      switch (st) {
        case EMPTY: c = w2::LED_RED; break;
        case RECORDING: {
          bool nearlyFull = tr_[s].pubLength.get() > tr_[s].capacity * 9 / 10;
          c = nearlyFull && ((p.ms / 100) & 1) ? w2::LED_RED : w2::LED_PURPLE;
          break;
        }
        case PLAYING: c = (int32_t)(flashUntil_[s] - p.ms) > 0 ? w2::LED_RED : w2::LED_WHITE; break;
        case OVERDUBBING: c = (int32_t)(flashUntil_[s] - p.ms) > 0 ? w2::LED_RED : w2::LED_YELLOW; break;
        case STOPPED: c = blink ? w2::LED_WHITE : w2::LED_RED; break;
      }
      leds.color[s] = c;
    }
  }

  // ---- audio core
  void process(const float *inL, const float *inR, float *outL, float *outR, int n) {
    uint8_t c;
    while (cmds_.pop(c)) tr_[c >> 4].command((Cmd)(c & 15), storeRate_);
    const float mixT = mix_.get(), fb = fb_.get(), gainT = gain_.get();
    const float inc[2] = {speed_[0].get() / LOOPER_DECIMATION, speed_[1].get() / LOOPER_DECIMATION};
    for (int i = 0; i < n; i++) {
      mix_s_ += (mixT - mix_s_) * paramCoef_;
      gain_s_ += (gainT - gain_s_) * paramCoef_;
      float dryG = w2::clampf(2.f * (1.f - mix_s_), 0.f, 1.f);
      float loopG = w2::clampf(2.f * mix_s_, 0.f, 1.f);
      float xl = inL[i] * gain_s_, xr = inR[i] * gain_s_;
      float yl = tr_[0].tick(xl, inc[0], fb, rampCoef_);
      float yr = tr_[1].tick(xr, inc[1], fb, rampCoef_);
      outL[i] = w2::softClip(xl * dryG + yl * loopG);
      outR[i] = w2::softClip(xr * dryG + yr * loopG);
    }
    tr_[0].publish(); tr_[1].publish();
  }

  // ---- status (any core)
  void status(int side, w2::Text &t, float &progress) {
    static const char *names[] = {"empty", "recording", "playing", "overdubbing", "stopped"};
    Track &tr = tr_[side];
    State st = (State)tr.pubState.get();
    uint32_t len = tr.pubLength.get();
    t.str(names[st]);
    if (st != EMPTY) { t.str("  ").fixed(len / storeRate_, 2).str(" s"); }
    t.str("  / max ").fixed(tr.capacity / storeRate_, 1).str(" s");
    if (tr.pubReverse.get()) t.str("  rev");
    float sp = speed_[side].get();
    if (sp != 1.f) t.str(sp < 1 ? "  x0.5" : "  x2");
    if (st == RECORDING) progress = tr.capacity ? (float)len / tr.capacity : 0;
    else if (st == PLAYING || st == OVERDUBBING) progress = len ? (float)tr.pubPos.get() / len : 0;
    else progress = 0;
  }

  float maxSeconds() const { return tr_[0].capacity / storeRate_; }

 private:
  void send(int side, Cmd c) { cmds_.push((uint8_t)(side * 16 + c)); }

  MuLaw mu_;
  Track tr_[2];
  float rate_ = 44100, storeRate_ = 22050;
  w2::CommandQueue cmds_;
  w2::Shared<float> mix_, fb_, gain_, speed_[2];
  float mix_s_ = 0.5f, gain_s_ = 1.f, rampCoef_ = 0.01f, paramCoef_ = 0.001f;
  // control-core state
  w2::Button modeBtn_[2], playBtn_[2], revBtn_[2];
  bool clearSent_[2] = {false, false};
  uint32_t lastWraps_[2] = {0, 0}, flashUntil_[2] = {0, 0};
};

}  // namespace looper
