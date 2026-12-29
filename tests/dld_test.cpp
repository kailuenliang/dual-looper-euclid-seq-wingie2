// Host tests for the Dual Looping Delay app.
#include "sim.h"

static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

static void faders(Sim &s, float mix, float fbFader, float feedFader) {
  s.panel.fader[w2::MIX] = mix; s.panel.fader[w2::DECAY] = fbFader; s.panel.fader[w2::VOLUME] = feedFader;
}
static const float kFeed1 = 0.8165f;          // Volume fader position for 100 % delay feed
static const float kFb100 = 0.88f;            // Decay fader position for exactly 100 % feedback
static void shift(Sim &s, int side, int key) {  // hold Mode, tap a key, release Mode
  s.panel.mode[side] = true; s.run(0.02); s.tapKey(side, key); s.panel.mode[side] = false; s.run(0.1);
}
static void hold(Sim &s, int side) { s.panel.mode[side] = true; s.run(0.05); s.panel.mode[side] = false; s.run(0.2); }
static void holdBoth(Sim &s) { s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.05); s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.2); }
// index of the first sample after `from` whose magnitude exceeds thr
static long firstAbove(const std::vector<float> &v, size_t from, float thr) {
  for (size_t i = from; i < v.size(); i++) if (std::fabs(v[i]) > thr) return (long)i;
  return -1;
}
static std::vector<long> clicks(const std::vector<float> &v, size_t from, float thr, double minGapSec) {
  std::vector<long> r; size_t gap = (size_t)(minGapSec * 44100);
  for (size_t i = from; i < v.size(); i++) if (std::fabs(v[i]) > thr) { r.push_back((long)i); i += gap; }
  return r;
}
static double maxStep(const std::vector<float> &v, size_t a) {
  double m = 0; for (size_t i = a + 1; i < v.size(); i++) m = std::max(m, (double)std::fabs(v[i] - v[i - 1])); return m;
}

static void longBoth(Sim &s) { s.panel.mode[0] = s.panel.mode[1] = true; s.run(1.1); s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.05); }
// both Modes + the right B key: in / out of Recursive Feedback
static void rfCombo(Sim &s) {
  s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.1); s.panel.key[1][11] = true; s.run(0.05);
  s.panel.key[1][11] = false; s.run(0.05); s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.05);
}
// fraction of 10 ms blocks over `sec` seconds that are silent (rms < 1e-3) on the left output
static double silentFraction(Sim &s, double sec) {
  int silent = 0, n = 0;
  for (double t = 0; t < sec; t += 0.01) { size_t a = s.outL.size(); s.run(0.01); n++; if (Sim::rms(s.outL, a, s.outL.size()) < 1e-3) silent++; }
  return (double)silent / n;
}

int main() {
  // ---- every storage quality survives a round trip
  {
    w2::MuLawTable mu;
    static uint8_t ram[16][w2::kChunkBytes];
    uint8_t *ch[16]; for (int i = 0; i < 16; i++) ch[i] = ram[i];
    for (int q = 0; q < w2::Q_COUNT; q++) {
      w2::SampleStore st; st.setChunks(ch, 16); st.configure(q, &mu);
      float rate = st.rate(); int n = (int)(rate * 0.5f);
      for (int i = 0; i < n; i++) st.write(0.5f * std::sin(2 * M_PI * 300 * i / rate));
      w2::ReadCache c; double e = 0, p = 0;
      for (int i = 100; i < n; i++) { float x = 0.5f * std::sin(2 * M_PI * 300 * i / rate); float y = st.read(i, c); e += (x - y) * (x - y); p += x * x; }
      // newest-first reads (reverse) must give the same samples
      double e2 = 0; w2::ReadCache c2;
      for (int i = n - 1; i >= 100; i--) { float x = 0.5f * std::sin(2 * M_PI * 300 * i / rate); float y = st.read(i, c2); e2 += (x - y) * (x - y); }
      double snr = 10 * std::log10(p / e);
      printf("  %-20s SNR %.1f dB, %.1f s in 128 KB\n", w2::qualityInfo(q).label, snr, st.capacity() / rate);
      CHECK(snr > (w2::qualityInfo(q).adpcm ? 18 : 28), "%s SNR %.1f", w2::qualityInfo(q).label, snr);
      CHECK(std::fabs(e2 - e) < 1e-6 * (1 + e), "reverse read differs (%s)", w2::qualityInfo(q).label);
      CHECK(st.read(n + 5, c) == 0.f && st.read((uint32_t)-50, c) == 0.f, "unwritten reads are silent");
    }
  }
  // ---- quality switch: both Mode + left key
  {
    Sim s;
    double secs[w2::Q_COUNT];
    for (int q = w2::Q_COUNT - 1; q >= 0; q--) {
      s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.02); s.tapKey(0, q);
      s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.05);
      secs[q] = s.app.maxSeconds();
      CHECK(s.global().find(w2::qualityInfo(q).label) != std::string::npos, "global shows quality: %s", s.global().c_str());
      CHECK(s.status(0).rfind("delay", 0) == 0, "quality switch must not toggle hold: %s", s.status(0).c_str());
    }
    printf("200 KB: 22k8 %.1fs  11k8 %.1fs  8.8k8 %.1fs  22k4 %.1fs  11k4 %.1fs per side\n", secs[0], secs[1], secs[2], secs[3], secs[4]);
    CHECK(secs[0] > 4 && secs[1] > 8.5 && secs[2] > 11 && secs[3] > 7 && secs[4] > 14, "capacities");
  }
  // ---- delay: one echo at 4 beats x 150 bpm = 1.6 s, feedback 0
  for (int q : {0, 3}) {
    Sim s; faders(s, 0.5f, 0.f, kFeed1);
    if (q) { s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.02); s.tapKey(0, q); s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.05); }
    double t0 = s.t + 0.2;
    s.input = [t0](int side, double t) { return side == 0 && t >= t0 && t < t0 + 0.002 ? 0.8f : 0.f; };
    size_t a = s.outL.size();
    s.run(4.0);
    auto c = clicks(s.outL, a, 0.2f, 0.3);
    CHECK(c.size() == 2, "dry click + one echo, got %zu (q%d)", c.size(), q);
    if (c.size() >= 2) {
      double d = (c[1] - c[0]) / 44100.0;
      CHECK(std::fabs(d - 1.6) < 0.01, "echo after %.4f s, want 1.6 (q%d)", d, q);
    }
    CHECK(s.status(0).find("4 beats 1.60 s") != std::string::npos, "status: %s", s.status(0).c_str());
  }
  // ---- feedback 100 %: repeats keep their level; keys set the time
  {
    Sim s; faders(s, 0.5f, kFb100, kFeed1);
    s.tapKey(0, 1);   // D -> 2 beats = 0.8 s
    CHECK(s.status(0).find("2 beats 0.80 s") != std::string::npos, "key sets beats: %s", s.status(0).c_str());
    double t0 = s.t + 0.1;
    s.input = [t0](int side, double t) { return side == 0 && t >= t0 && t < t0 + 0.005 ? (float)(0.5 * std::sin(2 * M_PI * 1000 * (t - t0))) : 0.f; };
    size_t a = s.outL.size(); s.run(5.0);
    auto c = clicks(s.outL, a, 0.1f, 0.3);
    CHECK(c.size() >= 6, "repeats %zu", c.size());
    if (c.size() >= 6) {
      double p1 = 0, p5 = 0;
      for (long i = c[1]; i < c[1] + 300; i++) p1 = std::max(p1, (double)std::fabs(s.outL[i]));
      for (long i = c[5]; i < c[5] + 300; i++) p5 = std::max(p5, (double)std::fabs(s.outL[i]));
      CHECK(p5 > 0.8 * p1 && p5 < 1.2 * p1, "level after 4 repeats %.3f vs %.3f", p5, p1);
    }
  }
  // ---- ping: Mode + D twice
  {
    Sim s;
    s.panel.mode[0] = true; s.run(0.02); s.tapKey(0, 2); s.run(0.44); s.tapKey(0, 2); s.panel.mode[0] = false; s.run(0.05);
    CHECK(s.global().find("ping 120 bpm") != std::string::npos, "ping: %s", s.global().c_str());
    CHECK(s.status(0).find("2.00 s") != std::string::npos, "4 beats at 120 = 2 s: %s", s.status(0).c_str());
    CHECK(s.status(0).rfind("delay", 0) == 0, "ping must not toggle hold");
  }
  // ---- Hold: freezes a loop that keeps playing, no clicks at the seam
  {
    Sim s; faders(s, 0.5f, 0.f, kFeed1);
    s.tapKey(0, 1);   // 2 beats = 0.8 s
    s.input = [](int side, double t) { return side == 0 ? (float)(0.3 * std::sin(2 * M_PI * 441 * t)) : 0.f; };
    s.run(1.5);
    hold(s, 0);
    CHECK(s.status(0).rfind("HOLD", 0) == 0, "hold: %s", s.status(0).c_str());
    CHECK(s.leds.color[0] == w2::LED_PURPLE || s.leds.color[0] == w2::LED_RED, "hold LED");
    s.input = [](int, double) { return 0.f; };
    s.run(0.1);
    size_t a = s.outL.size(); s.run(4.0);
    double amp1 = Sim::toneAmp(s.outL, a, s.at(0.5), 441), amp2 = Sim::toneAmp(s.outL, a + s.at(3.3), s.at(0.5), 441);
    CHECK(amp1 > 0.2 && std::fabs(amp2 - amp1) < 0.05, "loop level %.3f then %.3f", amp1, amp2);
    double st = maxStep(s.outL, a);
    CHECK(st < 0.06, "biggest step in the loop %.4f (seam click?)", st);
    // reverse in hold keeps sounding
    shift(s, 0, 1);
    a = s.outL.size(); s.run(1.0);
    CHECK(Sim::toneAmp(s.outL, a, s.at(0.8), 441) > 0.15, "reverse hold sounds");
    hold(s, 0);
    CHECK(s.status(0).rfind("delay", 0) == 0, "hold off: %s", s.status(0).c_str());
  }
  // ---- both Mode buttons at once hold both sides on the same sample; phasing drifts them apart
  {
    Sim s; faders(s, 1.0f, 0.f, kFeed1);   // wet only
    s.tapKey(0, 0); s.tapKey(1, 0);         // 1 beat = 0.4 s each
    shift(s, 0, 11);                        // mono input
    CHECK(s.global().find("input mono") != std::string::npos, "mono: %s", s.global().c_str());
    s.input = [](int side, double t) { double ph = std::fmod(t, 0.4); return side == 0 && ph < 0.002 ? 0.8f : 0.f; };
    s.run(1.3);
    s.panel.mode[0] = true; s.run(0.02); s.panel.mode[1] = true; s.run(0.03);
    s.panel.mode[0] = false; s.run(0.04); s.panel.mode[1] = false; s.run(0.3);
    CHECK(s.status(0).rfind("HOLD", 0) == 0 && s.status(1).rfind("HOLD", 0) == 0, "both held: %s / %s", s.status(0).c_str(), s.status(1).c_str());
    s.input = [](int, double) { return 0.f; };
    size_t a = s.outL.size(); s.run(1.0);
    long l0 = firstAbove(s.outL, a, 0.3f), r0 = firstAbove(s.outR, a, 0.3f);
    CHECK(l0 >= 0 && r0 >= 0 && std::labs(l0 - r0) < 5, "in phase after joint hold: L %ld R %ld", l0, r0);
    for (int i = 0; i < 2; i++) shift(s, 1, 7);   // right +1 % (0.5 % per press)
    CHECK(s.status(1).find("+1.00%") != std::string::npos, "phase status: %s", s.status(1).c_str());
    s.run(4.0);   // ~10 cycles
    a = s.outL.size(); s.run(0.8);
    long l1 = firstAbove(s.outL, a, 0.3f);
    long r1 = firstAbove(s.outR, (size_t)l1 > 2000 ? l1 - 2000 : a, 0.3f);
    double drift = (r1 - l1) / 44100.0;
    printf("phasing: right drifted %.1f ms behind after ~12 cycles\n", drift * 1000);
    CHECK(drift > 0.03 && drift < 0.08, "drift %.4f s", drift);
    shift(s, 1, 6);   // sync
    CHECK(s.status(1).find("%") == std::string::npos, "sync clears the phase: %s", s.status(1).c_str());
    // holding the key sweeps it like a knob: ~1 s held = several steps
    s.panel.mode[1] = true; s.run(0.02); s.panel.key[1][7] = true; s.run(1.0); s.panel.key[1][7] = false; s.run(0.02); s.panel.mode[1] = false; s.run(0.05);
    CHECK(s.status(1).find("+4.") != std::string::npos || s.status(1).find("+3.") != std::string::npos || s.status(1).find("+5.") != std::string::npos, "holding FASTER/SLOWER repeats: %s", s.status(1).c_str());
    CHECK(s.status(1).find("ms/loop") != std::string::npos, "status shows the drift per loop: %s", s.status(1).c_str());
    shift(s, 1, 6);
    a = s.outL.size(); s.run(0.9);
    l1 = firstAbove(s.outL, a, 0.3f); r1 = firstAbove(s.outR, a, 0.3f);
    CHECK(std::labs(l1 - r1) < 50, "sync puts them back in phase: %ld vs %ld", l1, r1);
  }
  // ---- grid: shift the window and randomise the start, always by 1/8 beat
  {
    Sim s; faders(s, 1.0f, 0.f, kFeed1);
    s.tapKey(0, 1);   // 2 beats = 0.8 s, grid = 0.05 s
    s.input = [](int side, double t) { double ph = std::fmod(t, 0.8); return side == 0 && ph > 0.3 && ph < 0.302 ? 0.8f : 0.f; };
    s.run(2.0);
    hold(s, 0);
    s.input = [](int, double) { return 0.f; };
    size_t a = s.outL.size(); s.run(2.0);
    auto c0 = clicks(s.outL, a, 0.3f, 0.2);
    shift(s, 0, 4);   // window one grid step earlier -> the click comes 50 ms later
    s.run(0.5);
    a = s.outL.size(); s.run(2.0);
    auto c1 = clicks(s.outL, a, 0.3f, 0.2);
    CHECK(c0.size() >= 2 && c1.size() >= 2, "clicks %zu %zu", c0.size(), c1.size());
    if (c0.size() >= 2 && c1.size() >= 2) {
      double p0 = std::fmod((c0[0]) / 44100.0, 0.8), p1 = std::fmod((c1[0]) / 44100.0, 0.8);
      double d = std::fmod(p1 - p0 + 1.6, 0.8);
      CHECK(std::fabs(d - 0.05) < 0.004, "window shift moved the click by %.4f s, want 0.05", d);
      CHECK(std::fabs((c1[1] - c1[0]) / 44100.0 - 0.8) < 0.002, "loop length unchanged");
    }
    // random start: the click moves by a whole number of grid steps
    bool moved = false, onGrid = true;
    double prev = c1.empty() ? 0 : std::fmod(c1[0] / 44100.0, 0.8);
    for (int i = 0; i < 6; i++) {
      shift(s, 0, 9); s.run(0.3);
      a = s.outL.size(); s.run(1.0);
      auto c = clicks(s.outL, a, 0.3f, 0.2);
      if (c.empty()) { onGrid = false; break; }
      double p = std::fmod(c[0] / 44100.0, 0.8), d = std::fmod(p - prev + 1.6, 0.8), steps = d / 0.05;
      if (std::fabs(steps - std::round(steps)) > 0.1) onGrid = false;
      if (std::fabs(d) > 0.01 && std::fabs(d - 0.8) > 0.01) moved = true;
      prev = p;
    }
    CHECK(onGrid && moved, "random start lands on the grid (moved=%d)", moved);
    // auto-random: every cycle is still exactly one loop long
    shift(s, 0, 10);
    CHECK(s.status(0).find("rnd-auto") != std::string::npos, "auto: %s", s.status(0).c_str());
    s.run(1.0);
    a = s.outL.size(); s.run(4.0);
    CHECK(Sim::rms(s.outL, a, s.outL.size()) > 0.0 && maxStep(s.outL, a) < 1.0, "auto random runs");
    for (float x : s.outL) if (!std::isfinite(x)) { CHECK(false, "non-finite output"); break; }
  }
  // ---- reverse delay and clear
  {
    Sim s; faders(s, 1.0f, 0.5f, kFeed1);
    s.input = [](int side, double t) { return side == 0 ? (float)(0.3 * std::sin(2 * M_PI * 441 * t)) : 0.f; };
    shift(s, 0, 1);
    CHECK(s.status(0).find("rev") != std::string::npos, "rev: %s", s.status(0).c_str());
    size_t a = s.outL.size(); s.run(3.0);
    CHECK(Sim::toneAmp(s.outL, a + s.at(2), s.at(0.8), 441) > 0.1, "reverse delay sounds");
    s.input = [](int, double) { return 0.f; };
    shift(s, 0, 3);
    a = s.outL.size(); s.run(1.0);
    CHECK(Sim::rms(s.outL, a + s.at(0.05), s.outL.size()) < 1e-3, "clear empties memory");
  }
  // ---- clear with live input: echoes stop at once, Hold stays on and goes silent
  {
    Sim s; faders(s, 1.0f, kFb100, kFeed1);     // wet only, repeats forever
    s.input = [](int side, double t) { return side == 0 ? (float)(0.3 * std::sin(2 * M_PI * 441 * t)) : 0.f; };
    s.run(4.0);
    size_t a = s.outL.size(); s.run(0.5);
    CHECK(Sim::rms(s.outL, a, s.outL.size()) > 0.05, "delay is sounding before clear");
    shift(s, 0, 3);
    a = s.outL.size(); s.run(1.4);              // shorter than the 1.6 s delay: nothing new can come back yet
    CHECK(Sim::rms(s.outL, a + s.at(0.05), s.outL.size()) < 1e-3, "clear silences the echoes even with input playing");
    a = s.outL.size(); s.run(0.6);
    CHECK(Sim::rms(s.outL, a + s.at(0.3), s.outL.size()) > 0.05, "new input repeats again after one delay time");
    s.run(1.0);
    s.tapMode(0); s.run(0.5);                   // hold
    CHECK(s.status(0).rfind("HOLD", 0) == 0, "held: %s", s.status(0).c_str());
    a = s.outL.size(); s.run(1.0);
    CHECK(Sim::rms(s.outL, a, s.outL.size()) > 0.05, "held loop plays");
    shift(s, 0, 3);
    CHECK(s.status(0).rfind("HOLD", 0) == 0, "clear keeps Hold: %s", s.status(0).c_str());
    a = s.outL.size(); s.run(2.0);
    CHECK(Sim::rms(s.outL, a + s.at(0.05), s.outL.size()) < 1e-3, "clear empties the held loop");
    s.tapMode(0); s.run(0.3);                   // release Hold: records again
    CHECK(s.status(0).rfind("delay", 0) == 0, "released: %s", s.status(0).c_str());
    a = s.outL.size(); s.run(2.0);
    CHECK(Sim::rms(s.outL, a + s.at(1.8), s.outL.size()) > 0.05, "after release it delays again");
    // the other side was never touched
    CHECK(s.status(1).rfind("delay", 0) == 0, "right side untouched: %s", s.status(1).c_str());
  }
  // ---- clear in 4-bit ADPCM too (pending block)
  {
    Sim s; faders(s, 1.0f, kFb100, kFeed1);
    s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.03); s.tapKey(0, 3); s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.05);
    s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 441 * t)); };
    s.run(3.0); shift(s, 0, 3);
    size_t a = s.outL.size(); s.run(1.4);
    CHECK(Sim::rms(s.outL, a + s.at(0.05), s.outL.size()) < 1e-3, "ADPCM clear silences");
  }
  // ---- octave up = +12 beats, mix 0 = dry only
  {
    Sim s; faders(s, 0.0f, 0.5f, kFeed1);
    s.panel.oct[1] = 1; s.run(0.05);
    CHECK(s.status(1).find("+12") != std::string::npos, "octave up shows +12: %s", s.status(1).c_str());
    s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 441 * t)); };
    s.run(1.0); size_t a = s.outL.size(); s.run(0.5);
    CHECK(std::fabs(Sim::toneAmp(s.outL, a, s.outL.size() - a, 441) - 0.3) < 0.05, "mix 0 passes the dry input");
  }
  // ---- Hold ignores feedback and new input: the loop never fades and nothing is added
  {
    Sim s; faders(s, 1.0f, 0.0f, kFeed1);      // wet only, feedback 0 (a delay would die after one repeat)
    s.input = [](int, double t) { return t < 2.0 ? (float)(0.3 * std::sin(2 * M_PI * 441 * t)) : 0.f; };
    s.run(1.9); s.tapMode(0); s.run(0.4);       // hold while the 441 Hz tone is in the loop
    s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 1000 * t)); };   // new, different input
    size_t a = s.outL.size(); s.run(1.6);
    double first = Sim::toneAmp(s.outL, a, s.at(1.6), 441);
    s.run(16.0);                                // ten more cycles
    a = s.outL.size(); s.run(1.6);
    double later = Sim::toneAmp(s.outL, a, s.at(1.6), 441);
    double added = Sim::toneAmp(s.outL, a, s.at(1.6), 1000);
    CHECK(first > 0.05 && std::fabs(later - first) < 0.01 * first + 1e-4, "held loop keeps its level with feedback 0: %.4f -> %.4f", first, later);
    CHECK(added < 0.003, "new input is not recorded into the held loop (1 kHz %.4f)", added);
    s.panel.fader[w2::DECAY] = 1.0f; s.run(8.0);   // feedback at max: still no build-up
    a = s.outL.size(); s.run(1.6);
    double hi = Sim::toneAmp(s.outL, a, s.at(1.6), 441);
    CHECK(std::fabs(hi - first) < 0.01 * first + 1e-4, "feedback fader has no effect while held: %.4f", hi);
  }
  // ---- Euclid mode: hold both Modes 1 s, each held loop is chopped into 8 slices
  {
    CHECK(dld::DualLoopingDelay::euclidPattern(3, 0) == 0x49, "E(3,8) = x..x..x.");
    CHECK(dld::DualLoopingDelay::euclidPattern(8, 0) == 0xFF && dld::DualLoopingDelay::euclidPattern(1, 2) == 0x04, "E(8,8), E(1,8) rotated");
    int bits = 0; for (int i = 0; i < 8; i++) bits += (dld::DualLoopingDelay::euclidPattern(5, 3) >> i) & 1;
    CHECK(bits == 5, "E(5,8) has 5 hits");
    auto sine = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 441 * t)); };
    // B: Euclid with all 8 hits in order; C: same hold moment, then Euclid off = plain Hold.
    Sim b, c; faders(b, 1.0f, 0.5f, kFeed1); faders(c, 1.0f, 0.5f, kFeed1);
    b.input = c.input = sine;
    b.run(2.0); c.run(2.0);
    longBoth(b); longBoth(c);
    CHECK(b.global().rfind("EUCLID", 0) == 0, "long hold of both Modes turns Euclid on: %s", b.global().c_str());
    CHECK(b.status(0).rfind("EUCLID 5/8", 0) == 0 && b.status(1).rfind("EUCLID 5/8", 0) == 0, "both sides chopped: %s | %s", b.status(0).c_str(), b.status(1).c_str());
    CHECK(b.app.altActive(), "alt labels on");
    b.tapKey(0, 7);                               // 8 hits
    c.run(1.0); c.app.debugEuclid(false); c.run(0.15);        // C leaves Euclid: loops stay held, play straight
    CHECK(c.global().rfind("EUCLID", 0) != 0 && c.status(0).rfind("HOLD", 0) == 0, "Euclid off keeps Hold: %s", c.status(0).c_str());
    b.run(1.15 - 0.06);                           // keep both sims on the same clock
    while (b.outL.size() < c.outL.size()) b.run(64.0 / 44100);
    while (c.outL.size() < b.outL.size()) c.run(64.0 / 44100);
    b.input = c.input = [](int, double) { return 0.f; };
    size_t a = b.outL.size(); b.run(3.2); c.run(3.2);
    double md = 0; for (size_t i = a; i < b.outL.size() && i < c.outL.size(); i++) md = std::max(md, (double)std::fabs(b.outL[i] - c.outL[i]));
    CHECK(b.outL.size() == c.outL.size() && md < 1e-3, "8 hits in order sound exactly like the plain loop (max diff %.5f)", md);
    // 3 hits: 5 of 8 steps are silent
    b.tapKey(0, 2);
    CHECK(b.status(0).rfind("EUCLID 3/8", 0) == 0, "3 hits: %s", b.status(0).c_str());
    b.run(0.3);
    double sf = silentFraction(b, 3.2);
    CHECK(std::fabs(sf - 5.0 / 8) < 0.06, "E(3,8) leaves 5/8 of the time silent: %.3f", sf);
    CHECK(maxStep(b.outL, b.outL.size() - b.at(3.2)) < 0.08, "gated steps are click-free");
    // rotate keeps the hit count
    b.tapKey(0, 8); b.run(0.3);
    sf = silentFraction(b, 3.2);
    CHECK(std::fabs(sf - 5.0 / 8) < 0.06 && b.status(0).find("x") != std::string::npos, "rotated still 3 hits: %.3f %s", sf, b.status(0).c_str());
    // tie: rests ring on
    b.tapKey(0, 11); b.run(0.3);
    CHECK(b.status(0).find("tie") != std::string::npos, "tie on");
    sf = silentFraction(b, 3.2);
    CHECK(sf < 0.02, "tie: no silent steps (%.3f)", sf);
    b.tapKey(0, 11);
    // shuffle: slices in a new order, still click-free
    b.tapKey(0, 7); b.tapKey(0, 9); b.run(0.3);
    CHECK(b.status(0).find("shuf") != std::string::npos, "shuffled: %s", b.status(0).c_str());
    a = b.outL.size(); b.run(3.2);
    CHECK(Sim::rms(b.outL, a, b.outL.size()) > 0.05 && maxStep(b.outL, a) < 0.08, "shuffled loop plays without clicks (step %.3f)", maxStep(b.outL, a));
    b.tapKey(0, 10);
    CHECK(b.status(0).find("shuf") == std::string::npos, "ORDER puts the slices back");
    // reverse + RND in Euclid still run cleanly
    b.tapKey(0, 4); shift(b, 0, 1); shift(b, 0, 10); b.run(0.3);
    a = b.outL.size(); b.run(3.2);
    bool finite = true; for (size_t i = a; i < b.outL.size(); i++) if (!std::isfinite(b.outL[i])) finite = false;
    CHECK(finite && Sim::rms(b.outL, a, b.outL.size()) > 0.02, "rev + RND-AUTO in Euclid");
    shift(b, 0, 1); shift(b, 0, 10);
    // tap Mode: release that side to record, tap again: the new loop is chopped
    b.input = sine;
    b.tapMode(0); b.run(0.3);
    CHECK(b.status(0).find("recording") != std::string::npos, "released side records: %s", b.status(0).c_str());
    b.run(2.0); b.tapMode(0); b.run(0.4);
    CHECK(b.status(0).find("recording") == std::string::npos, "held again");
    b.input = [](int, double) { return 0.f; };
    b.tapKey(0, 2); b.run(0.3);
    sf = silentFraction(b, 3.2);
    CHECK(std::fabs(sf - 5.0 / 8) < 0.06, "new loop chopped too: %.3f", sf);
    // other both-Mode gestures still work and do not toggle Euclid
    Sim q; q.run(0.5);
    q.panel.mode[0] = q.panel.mode[1] = true; q.run(0.05); q.tapKey(0, 1); q.run(1.2); q.panel.mode[0] = q.panel.mode[1] = false; q.run(0.1);
    CHECK(q.global().find("11 kHz 8-bit") != std::string::npos && q.global().rfind("EUCLID", 0) != 0, "quality combo does not toggle Euclid: %s", q.global().c_str());
    holdBoth(q);
    CHECK(q.status(0).rfind("HOLD", 0) == 0 && q.status(1).rfind("HOLD", 0) == 0 && q.global().rfind("EUCLID", 0) != 0, "quick tap of both = hold both, not Euclid");
    longBoth(q);
    CHECK(q.global().rfind("EUCLID", 0) == 0, "Euclid works after the other gestures");
  }
  // ---- SYNC L+R (Mode + F#): both loops back to their start together, offsets and phasing gone
  {
    auto beep = [](int, double t) { double ph = std::fmod(t, 1.6); return ph < 0.05 ? (float)(0.4 * std::sin(2 * M_PI * 660 * t)) : 0.f; };
    Sim s; faders(s, 1.0f, 0.f, kFeed1); s.input = beep;
    s.tapKey(0, 3); s.tapKey(1, 3); s.run(4.0); holdBoth(s); s.input = [](int, double) { return 0.f; };
    for (int i = 0; i < 3; i++) shift(s, 0, 5);      // left: GRID> x3
    for (int i = 0; i < 4; i++) shift(s, 1, 7);      // right: SLOWER x4
    shift(s, 1, 10);                                   // right: RND-AUTO on
    s.run(3.0);
    shift(s, 0, 6); s.run(0.2);
    CHECK(s.status(0).find("start +") == std::string::npos && s.status(1).find("%") == std::string::npos && s.status(1).find("rnd-auto") == std::string::npos,
          "SYNC clears offsets, phasing and RND-AUTO: %s | %s", s.status(0).c_str(), s.status(1).c_str());
    s.run(1.7);
    size_t a = s.outL.size() - s.at(1.6);
    long l = firstAbove(s.outL, a, 0.2f), r = firstAbove(s.outR, a, 0.2f);
    double lag = (l < 0 || r < 0) ? 1e9 : (double)(r - l) * 1000.0 / 44100;
    CHECK(std::fabs(lag) < 2.0, "after SYNC both loops play from the same position (lag %.1f ms)", lag);
  }
  // ---- SYNC in Hold: lines a loop up with the other side, whatever happened before
  {
    // 220 Hz bursts every beat (0.4 s) let us read where each loop is.
    auto beeps = [](int, double t) { double ph = std::fmod(t, 0.4); return ph < 0.05 ? (float)(0.4 * std::sin(2 * M_PI * 660 * t)) : 0.f; };
    auto onsetLag = [](Sim &s, double win) {   // ms between the first left and right burst in the last `win` seconds
      size_t a = s.outL.size() - s.at(win);
      long l = firstAbove(s.outL, a, 0.2f), r = firstAbove(s.outR, a, 0.2f);
      return (l < 0 || r < 0) ? 1e9 : (double)(r - l) * 1000.0 / 44100;
    };
    // (a) held separately at different moments, then RND on the right: SYNC brings it back on the beat
    Sim s; faders(s, 1.0f, 0.f, kFeed1); s.input = beeps;
    s.tapKey(0, 3); s.tapKey(1, 3);
    s.run(3.0); hold(s, 0); s.run(0.537); hold(s, 1);
    s.input = [](int, double) { return 0.f; };
    shift(s, 1, 9); shift(s, 1, 9); s.run(1.0);
    shift(s, 1, 6); s.run(0.6);
    double lag = onsetLag(s, 0.4);
    CHECK(std::fabs(std::fmod(std::fabs(lag) + 1.0, 400.0) - 1.0) < 3.0, "SYNC lines the right loop up with the left on the beat grid (lag %.1f ms)", lag);
    // (b) other side still in delay mode: sync follows its repeat clock, no silence
    Sim d; faders(d, 1.0f, kFb100, kFeed1); d.input = beeps;
    d.tapKey(0, 3); d.tapKey(1, 3); d.run(3.0); hold(d, 1);
    d.input = [](int, double) { return 0.f; };
    shift(d, 1, 9); d.run(0.5); shift(d, 1, 6); d.run(1.2);
    lag = onsetLag(d, 0.4);
    CHECK(std::fabs(std::fmod(std::fabs(lag) + 1.0, 400.0) - 1.0) < 3.0, "SYNC to a side that is still delaying (lag %.1f ms)", lag);
    // (c) different lengths: 3 beats synced to 4 beats lands on the shared beat
    Sim e; faders(e, 1.0f, 0.f, kFeed1); e.input = beeps;
    e.tapKey(0, 3); e.tapKey(1, 2); e.run(3.0); holdBoth(e);
    e.input = [](int, double) { return 0.f; };
    shift(e, 1, 9); e.run(0.3); shift(e, 1, 6); e.run(0.7);
    lag = onsetLag(e, 0.4);
    CHECK(std::fabs(std::fmod(std::fabs(lag) + 1.0, 400.0) - 1.0) < 3.0, "SYNC a 3-beat loop to a 4-beat loop (lag %.1f ms)", lag);
  }
  // ---- no dropouts: a held loop of a steady tone never goes silent, whatever you press
  {
    for (int q = 0; q < 5; q++) {
      Sim s(136 * 1024); faders(s, 1.0f, 0.f, kFeed1);
      s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 220 * t)); };
      s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.05); s.tapKey(0, q); s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.1);
      s.run(12.0); s.tapMode(0); s.run(0.3);
      size_t a = s.outL.size();
      unsigned rng = 1234 + q;
      auto rnd = [&](int n) { rng = rng * 1103515245u + 12345u; return (int)((rng >> 16) % n); };
      for (int i = 0; i < 120; i++) {
        int r = rnd(8);
        if (r < 3) { int keys[] = {1, 10, 4, 5, 6, 7, 8, 9}; shift(s, 0, keys[rnd(8)]); }
        else if (r < 5) s.tapKey(0, rnd(12));
        else if (r < 6) s.panel.oct[0] = rnd(3) - 1;
        else if (r < 7) shift(s, 0, 6);
        else { s.tapMode(0); s.run(0.6); s.tapMode(0); }
        s.run(0.05 + rnd(100) / 100.0);
      }
      int gaps = 0, run = 0; size_t W = 220;
      for (size_t i = a; i + W < s.outL.size(); i += W) {
        double e = 0; for (size_t j = i; j < i + W; j++) e += s.outL[j] * s.outL[j];
        if (std::sqrt(e / W) < 0.02) { if (++run == 3) gaps++; } else run = 0;
      }
      CHECK(gaps == 0, "quality %d: no dropouts over 120 random actions (%d gaps of 15 ms+)", q, gaps);
    }
  }
  // ---- no dropouts when the loop's start point moves, even if the memory around the loop
  //      is silent: GRID / RND / RND-AUTO / SYNC / REV / transpose all stay inside the loop
  {
    for (int pass = 0; pass < 2; pass++) {
      Sim s(136 * 1024); faders(s, 1.0f, 0.f, kFeed1);
      // silence, then a tone for just over the loop length, then Hold, then silence
      s.input = [](int, double t) { return t > 6.0 ? (float)(0.3 * std::sin(2 * M_PI * 220 * t)) : 0.f; };
      s.tapKey(0, 3); s.tapKey(1, 3); s.run(7.9); s.tapMode(0); s.tapMode(1); s.run(0.05);
      s.input = [](int, double) { return 0.f; };
      s.run(0.3);
      size_t a = s.outL.size();
      for (int i = 0; i < 12; i++) shift(s, 0, 4);          // start point far back: wraps, never silent
      s.run(1.7);
      for (int i = 0; i < 24; i++) shift(s, 0, 5);          // and far forward
      s.run(1.7);
      unsigned rng = 77 + pass;
      auto rnd = [&](int n) { rng = rng * 1103515245u + 12345u; return (int)((rng >> 16) % n); };
      for (int i = 0; i < 150; i++) {
        int r = rnd(10), sd = pass == 0 ? 0 : rnd(2);
        if (r < 4) shift(s, sd, rnd(2) ? 4 : 5);              // <GRID / GRID>, many in a row
        else if (r < 5) shift(s, sd, 9);                       // RND (one jump)
        else if (r < 6) shift(s, sd, 10);                       // RND-AUTO on/off
        else if (r < 7) shift(s, sd, 6);                       // SYNC
        else if (r < 8) shift(s, sd, 1);                       // REV
        else s.panel.oct[sd] = rnd(3) - 1;                     // transpose
        s.run(0.05 + rnd(60) / 100.0);
      }
      int gaps = 0, run = 0; size_t W = 220;
      for (size_t i = a; i + W < s.outL.size(); i += W) {
        double e = 0; for (size_t j = i; j < i + W; j++) e += s.outL[j] * s.outL[j];
        if (std::sqrt(e / W) < 0.02) { if (++run == 3) gaps++; } else run = 0;
      }
      CHECK(gaps == 0, "start point moves (pass %d): the held loop never goes silent (%d gaps of 15 ms+)", pass, gaps);
    }
  }
  // ---- RND-AUTO: a new random start every cycle, first jump within 1/8 beat, always a full loop
  {
    Sim s; faders(s, 1.0f, 0.f, kFeed1);
    // 8 different pitches, one per 1/8 beat of a 1-beat (400 ms) loop: tells which step plays
    s.input = [](int, double t) { int k = (int)(std::fmod(t, 0.4) / 0.05); return (float)(0.3 * std::sin(2 * M_PI * (300 + 100 * k) * t)); };
    s.tapKey(0, 0); s.run(3.0); hold(s, 0); s.input = [](int, double) { return 0.f; };
    s.run(0.4);
    auto stepAt = [&](size_t i) {   // which step's pitch is playing at sample i (zero crossings)
      int zc = 0; for (size_t j = i; j < i + 800; j++) if ((s.outL[j] >= 0) != (s.outL[j + 1] >= 0)) zc++;
      double f = zc / 2.0 / (800 / 44100.0); return (int)std::lround((f - 300) / 100);
    };
    size_t a = s.outL.size();
    shift(s, 0, 10);                      // RND-AUTO on
    CHECK(s.status(0).find("rnd-auto") != std::string::npos, "RND-AUTO on: %s", s.status(0).c_str());
    s.run(4.0);
    // the steps should go up by one every 1/8 beat inside a cycle, and starts should vary between cycles
    int starts[16], nStarts = 0, breaks = 0;
    size_t on = a + (size_t)(0.25 * 44100);   // after the press settles
    int prev = stepAt(on);
    for (size_t i = on + 2205; i + 2205 < s.outL.size() && nStarts < 16; i += 2205) {   // every 50 ms
      int st = stepAt(i);
      if (st != ((prev + 1) & 7)) { breaks++; starts[nStarts++] = st; }
      prev = st;
    }
    int distinct = 0; for (int i = 0; i < nStarts; i++) { bool seen = false; for (int j = 0; j < i; j++) if (starts[j] == starts[i]) seen = true; if (!seen) distinct++; }
    CHECK(breaks >= 6 && distinct >= 3, "RND-AUTO picks a new start every cycle (%d jumps, %d different starts in 4 s)", breaks, distinct);
    shift(s, 0, 10);
    CHECK(s.status(0).find("rnd-auto") == std::string::npos, "RND-AUTO off: %s", s.status(0).c_str());
    // RND (Mode + A): one jump to a new start, at once; after that the loop plays straight
    s.run(0.5);
    size_t b0 = s.outL.size();
    shift(s, 0, 9); s.run(2.0);
    int jumps = 0; double firstMs = -1; int pv = stepAt(b0);
    for (size_t i = b0 + 2205; i + 2205 < s.outL.size(); i += 2205) {
      int st = stepAt(i);
      if (st != pv && st != ((pv + 1) & 7)) { jumps++; if (firstMs < 0) firstMs = (i - b0) * 1000.0 / 44100; }
      pv = st;
    }
    CHECK(jumps == 1 && firstMs < 250, "RND jumps once, right away (%d jumps, first at %.0f ms)", jumps, firstMs);
  }
  // ---- Mode + middle fader = slide the held loop (same length) back through older memory;
  //      feedback is left alone
  {
    Sim s; faders(s, 1.0f, 0.f, kFeed1);
    // the pitch climbs every beat (0.4 s): 300, 400, ... Hz, so the pitch tells how old the audio is
    s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * (300 + 100 * (int)(t / 0.4)) * t)); };
    s.tapKey(0, 0); s.run(3.0); hold(s, 0); s.input = [](int, double) { return 0.f; };
    s.run(0.5);
    auto freq = [&](double sec) {   // average pitch over `sec` from now on
      size_t a = s.outL.size(); s.run(sec); int zc = 0;
      for (size_t j = a; j + 1 < s.outL.size(); j++) if ((s.outL[j] >= 0) != (s.outL[j + 1] >= 0)) zc++;
      return zc / 2.0 / sec;
    };
    double f0 = freq(0.8);
    s.panel.mode[0] = true; s.run(0.05);
    for (int i = 1; i <= 10; i++) { s.panel.fader[w2::DECAY] = 0.1f * i; s.run(0.01); }   // engage, up to the top
    s.run(0.05);
    CHECK(s.status(0).find("window -") == std::string::npos, "fader at the top = the loop as held: %s", s.status(0).c_str());
    for (int i = 9; i >= 0; i--) { s.panel.fader[w2::DECAY] = 0.1f * i; s.run(0.01); }    // slide down to the bottom
    s.run(0.05);
    CHECK(s.status(0).find("window -") != std::string::npos && s.status(0).find("HOLD  1 beat") == 0, "fader at the bottom: window slid back, same 1-beat length: %s", s.status(0).c_str());
    s.panel.mode[0] = false; s.run(0.3);
    CHECK(s.status(0).rfind("HOLD", 0) == 0, "using the fader doesn't toggle Hold: %s", s.status(0).c_str());
    int gaps = 0;
    for (int i = 0; i < 100; i++) { size_t a = s.outL.size(); s.run(0.015); if (Sim::rms(s.outL, a, s.outL.size()) < 0.01) gaps++; }
    double f1 = freq(0.8);
    CHECK(gaps == 0 && f1 < f0 - 300, "the loop now plays older audio, never silence (%.0f Hz -> %.0f Hz, %d gaps)", f0, f1, gaps);
    // back to the top: the loop as held again
    s.panel.mode[0] = true; s.run(0.05); s.panel.fader[w2::DECAY] = 0.5f; s.run(0.02); s.panel.fader[w2::DECAY] = 1.0f; s.run(0.05);
    s.panel.mode[0] = false; s.run(0.3);
    double f2 = freq(0.8);
    CHECK(std::fabs(f2 - f0) < 30 && s.status(0).find("window -") == std::string::npos, "fader back to the top: the held loop again (%.0f Hz)", f2);
    // feedback didn't follow the fader: it waits until the fader comes back to where it was
    CHECK(s.app.debugFeedback() == 0.f, "feedback unchanged after setting the start (%.2f)", s.app.debugFeedback());
    s.panel.fader[w2::DECAY] = 0.2f; s.run(0.05);
    CHECK(s.app.debugFeedback() == 0.f, "fader still away from the old feedback: no change");
    s.panel.fader[w2::DECAY] = 0.01f; s.run(0.05); s.panel.fader[w2::DECAY] = 0.3f; s.run(0.05);
    CHECK(s.app.debugFeedback() > 0.3f, "fader passes its old value: feedback follows again (%.2f)", s.app.debugFeedback());
    // a fader resting on the edge between two steps, with ADC noise: no back-and-forth jumping
    {
      s.panel.mode[0] = true; s.run(0.05);
      s.panel.fader[w2::DECAY] = 0.70f; s.run(0.05);
      s.panel.fader[w2::DECAY] = 0.625f; s.run(0.05);   // come down onto a step edge
      std::string first = s.status(0); int changes = 0; std::string last = first;
      uint32_t r = 1;
      for (int i = 0; i < 500; i++) {
        r = r * 1664525u + 1013904223u;
        s.panel.fader[w2::DECAY] = 0.625f + ((r >> 8) % 1000 / 1000.f - 0.5f) * 0.02f;   // +-1 % noise
        s.run(0.002);
        std::string now = s.status(0).substr(0, s.status(0).find("(fader"));
        if (now != last.substr(0, last.find("(fader"))) changes++;
        last = s.status(0);
      }
      CHECK(changes == 0, "noisy fader on a step edge: start point stays put (%d changes)", changes);
      // and a quick move still lands at once
      s.panel.fader[w2::DECAY] = 0.99f; s.run(0.01);
      CHECK(s.status(0).find("window -") == std::string::npos,
            "quick move to the top: back to the held loop within 10 ms (%s)", s.status(0).c_str());
      s.panel.mode[0] = false; s.run(0.3);
    }
    // a plain Mode tap still toggles Hold
    s.tapMode(0); s.run(0.3);
    CHECK(s.status(0).rfind("delay", 0) == 0, "tap Mode without moving the fader still releases Hold: %s", s.status(0).c_str());
  }
  // ---- a glitch on a Mode input (one bad read, a few ms) never toggles Hold
  {
    Sim s; faders(s, 1.0f, 0.f, kFeed1); s.run(2.0); hold(s, 1);
    for (int i = 0; i < 20; i++) { s.panel.mode[1] = true; s.run(0.003); s.panel.mode[1] = false; s.run(0.4); }
    CHECK(s.status(1).rfind("HOLD", 0) == 0, "20 short glitches on R.Mode keep the right loop held: %s", s.status(1).c_str());
    // Mode + GRID with the Mode contact dropping out for a moment mid-press: still one shift
    for (int i = 0; i < 10; i++) {
      s.panel.mode[1] = true; s.run(0.06); s.panel.key[1][5] = true; s.run(0.05);
      s.panel.mode[1] = false; s.run(0.03); s.panel.mode[1] = true; s.run(0.05);   // 30 ms dropout
      s.panel.key[1][5] = false; s.run(0.04); s.panel.mode[1] = false; s.run(0.3);
    }
    CHECK(s.status(1).rfind("HOLD", 0) == 0, "GRID presses with a flaky Mode contact keep the loop held: %s", s.status(1).c_str());
    s.tapMode(1); s.run(0.3);
    CHECK(s.status(1).rfind("delay", 0) == 0, "a real tap still releases Hold: %s", s.status(1).c_str());
  }
  // ---- the 1 s both-Modes Euclid gesture survives a staggered press and a contact dropout
  {
    Sim s; s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 220 * t)); }; s.run(3.0);
    int ok = 0;
    for (int rep = 0; rep < 4; rep++) {
      s.panel.mode[0] = true; s.run(0.2); s.panel.mode[1] = true;
      for (int i = 0; i < 12; i++) { s.run(0.1); if (i == 4) { s.panel.mode[1] = false; s.run(0.01); s.panel.mode[1] = true; } }
      s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.5);
      // the gesture toggles Dual Looper <-> Euclid (Recursive needs its own combo)
      static const char *want[4] = {"EUCLID", "ping", "EUCLID", "ping"};
      if (s.global().rfind(want[rep], 0) == 0) ok++;
    }
    CHECK(ok == 4, "mode changes work 4 times out of 4 with a 10 ms dropout in each hold (%d)", ok);
  }
  // ---- PLAY (Mode + C): stop mutes that side; start plays the loop from the top, at once
  {
    Sim s; faders(s, 1.0f, 0.f, kFeed1);
    s.input = [](int, double t) { double ph = std::fmod(t, 1.6); return ph < 0.05 ? (float)(0.5 * std::sin(2 * M_PI * 660 * t)) : 0.f; };
    s.tapKey(0, 3); s.tapKey(1, 3); s.run(3.25); holdBoth(s); s.input = [](int, double) { return 0.f; };
    s.run(1.0);
    shift(s, 0, 0); s.run(0.1);
    size_t a = s.outL.size(); s.run(2.0);
    CHECK(Sim::rms(s.outL, a, s.outL.size()) < 0.001 && Sim::rms(s.outR, a, s.outR.size()) > 0.01,
          "STOP mutes only that side: %s", s.status(0).c_str());
    CHECK(s.status(0).rfind("STOPPED", 0) == 0 && s.status(1).rfind("STOPPED", 0) != 0, "status shows STOPPED: %s", s.status(0).c_str());
    // start plays from the top: the first burst comes the same time after START, whenever you press it
    auto startAndTime = [&]() {
      s.panel.mode[0] = true; s.run(0.02); s.panel.key[0][0] = true; s.run(0.03); s.panel.key[0][0] = false;
      size_t b0 = s.outL.size();
      s.run(0.03); s.panel.mode[0] = false; s.run(1.7);
      long on = firstAbove(s.outL, b0, 0.2f);
      return on < 0 ? 1e9 : (on - (long)b0) * 1000.0 / 44100;
    };
    double t1 = startAndTime();
    CHECK(s.status(0).rfind("HOLD", 0) == 0, "START plays again: %s", s.status(0).c_str());
    shift(s, 0, 0); s.run(0.77);
    double t2 = startAndTime();
    CHECK(t1 < 1700 && std::fabs(t1 - t2) < 3.0, "START always plays from the top of the loop (%.0f / %.0f ms to the burst)", t1, t2);
  }
  // ---- Euclid is easy to see: LEDs yellow on hits, off on rests; sampling in Euclid records clean
  {
    Sim s; faders(s, 1.0f, kFb100, kFeed1);
    s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 220 * t)); }; s.run(3.0);
    longBoth(s); s.run(0.8);
    int yellow = 0, off = 0, other = 0;
    for (int i = 0; i < 400; i++) { s.run(0.005); int c = s.leds.color[0]; if (c == w2::LED_YELLOW) yellow++; else if (c == w2::LED_RED) off++; else other++; }
    CHECK(yellow > 150 && off > 60 && other == 0, "Euclid LEDs: yellow on hits, off on rests (%d / %d / %d)", yellow, off, other);
    // OSC: step and sounding slice are reported (in order: slice = step on hits, -1 on rests)
    {
      int match = 0, rests = 0, wrong = 0, seen = 0;
      for (int i = 0; i < 400; i++) {
        s.run(0.005); int st, sl; s.app.seqState(0, st, sl);
        if (st < 0) { wrong++; continue; }
        seen |= 1 << st;
        if (sl == st) match++; else if (sl == -1) rests++; else wrong++;
      }
      CHECK(seen == 0xFF && match > 150 && rests > 60 && wrong < 8, "seqState: step + slice in order (%d hits, %d rests, %d off)", match, rests, wrong);
      s.tapKey(0, 7); s.tapKey(0, 9); s.run(0.3);        // 8 hits, shuffled
      int slices = 0, differ = 0, none = 0;
      for (int i = 0; i < 400; i++) {
        s.run(0.005); int st, sl; s.app.seqState(0, st, sl);
        if (sl < 0) { none++; continue; }
        slices |= 1 << sl; if (sl != st) differ++;
      }
      CHECK(slices == 0xFF && differ > 100 && none < 8, "seqState: shuffled slices reported (%d differ, %d none)", differ, none);
      s.tapKey(0, 10); s.tapKey(0, 4); s.run(0.3);       // back in order, 5 hits
      int rst, rsl; s.app.seqState(1, rst, rsl); (void)rsl;
      CHECK(rst >= 0, "right side sequences too");
    }
    // release the left side to sample something new: the old sound must not leak into it
    s.tapMode(0); s.run(0.3);
    s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 330 * t)); }; s.run(2.0);
    s.tapMode(0); s.run(0.3); s.input = [](int, double) { return 0.f; }; s.tapKey(0, 7); s.run(0.3);
    size_t a = s.outL.size(); s.run(1.6);
    double old = Sim::toneAmp(s.outL, a, s.at(1.6), 220), fresh = Sim::toneAmp(s.outL, a, s.at(1.6), 330);
    CHECK(fresh > 0.1 && old < 0.02, "a new sample in Euclid mode has only the new sound (330 Hz %.2f, old 220 Hz %.3f)", fresh, old);
  }
  // ---- GRID works at once, right after Hold, in both directions; bouncy keys act once
  {
    auto beeps = [](int, double t) { double ph = std::fmod(t, 0.4); return ph < 0.05 ? (float)(0.4 * std::sin(2 * M_PI * 660 * t)) : 0.f; };
    auto onsetMs = [](Sim &s) {   // where the first burst lands in the last 0.4 s, in ms mod 400
      size_t a = s.outL.size() - s.at(0.8);
      long l = -1; int quiet = 0;
      for (size_t i = a; i < s.outL.size(); i++) {
        float v = std::fabs(s.outL[i]);
        if (v > 0.2f) { if (quiet > 400) { l = (long)i; break; } quiet = 0; }
        else if (v < 0.05f) quiet++;
      }
      return l < 0 ? -1.0 : std::fmod(l * 1000.0 / 44100, 400.0);
    };
    Sim s; faders(s, 1.0f, 0.f, kFeed1); s.input = beeps;
    s.tapKey(0, 3); s.run(3.0); hold(s, 0); s.input = [](int, double) { return 0.f; };
    s.run(0.9); double o0 = onsetMs(s);
    shift(s, 0, 5); s.run(0.85); double o1 = onsetMs(s);           // GRID> right after Hold (no newer audio in memory)
    double d1 = std::fmod(o0 - o1 + 800.0, 400.0);
    CHECK(std::fabs(d1 - 50.0) < 3.0, "GRID> right after Hold shifts the material 1/8 beat at once (%.1f ms)", d1);
    shift(s, 0, 4); s.run(0.85); double o2 = onsetMs(s);
    double d2 = std::fmod(o2 - o1 + 800.0, 400.0);
    CHECK(std::fabs(d2 - 50.0) < 3.0, "<GRID shifts it back (%.1f ms)", d2);
    for (int i = 0; i < 4; i++) shift(s, 0, 5);   // past the newest audio: keeps moving, 1/8 beat per press
    s.run(0.85); double o3 = onsetMs(s);
    double d3 = std::fmod(o2 - o3 + 800.0, 400.0);
    CHECK(std::fabs(d3 - 200.0) < 4.0, "4 x GRID> = 4/8 beat, even past the newest audio (%.1f ms)", d3);
    // a bouncing contact: 3 quick make/break cycles inside 10 ms = one REV toggle
    s.panel.mode[0] = true; s.run(0.03);
    for (int i = 0; i < 3; i++) { s.panel.key[0][1] = true; s.run(64.0 / 44100 * 2); s.panel.key[0][1] = false; s.run(64.0 / 44100); }
    s.panel.key[0][1] = true; s.run(0.05); s.panel.key[0][1] = false; s.run(0.03); s.panel.mode[0] = false; s.run(0.05);
    CHECK(s.status(0).find("rev") != std::string::npos, "a bouncy key press toggles REV exactly once: %s", s.status(0).c_str());
  }
  // ---- octave switch transposes: held loop and delay echoes, -12 / 0 / +12
  {
    Sim s; faders(s, 1.0f, 0.f, kFeed1);
    s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 441 * t)); };
    s.run(2.5); hold(s, 0); s.input = [](int, double) { return 0.f; };
    s.run(0.5);
    size_t a = s.outL.size(); s.run(0.5);
    CHECK(Sim::toneAmp(s.outL, a, s.at(0.5), 441) > 0.15, "held loop at pitch");
    s.panel.oct[0] = 1; s.run(0.3); a = s.outL.size(); s.run(0.5);
    CHECK(Sim::toneAmp(s.outL, a, s.at(0.5), 882) > 0.15 && Sim::toneAmp(s.outL, a, s.at(0.5), 441) < 0.03, "+12: loop plays an octave up");
    s.panel.oct[0] = -1; s.run(0.3); a = s.outL.size(); s.run(0.5);
    CHECK(Sim::toneAmp(s.outL, a, s.at(0.5), 220.5) > 0.15 && Sim::toneAmp(s.outL, a, s.at(0.5), 441) < 0.03, "-12: loop plays an octave down");
    s.panel.oct[0] = 0; s.run(0.3); a = s.outL.size(); s.run(0.5);
    CHECK(Sim::toneAmp(s.outL, a, s.at(0.5), 441) > 0.15, "middle: back to normal pitch");
    // seamless: no gaps while transposed, across many loop cycles
    s.panel.oct[0] = 1; a = s.outL.size(); s.run(4.0);
    int gaps = 0; for (size_t i = a + 2205; i + 220 < s.outL.size(); i += 220) if (Sim::rms(s.outL, i, i + 220) < 0.02) gaps++;
    CHECK(gaps == 0, "+12 loop has no dropouts (%d)", gaps);
    s.panel.oct[0] = -1; a = s.outL.size(); s.run(6.0);
    gaps = 0; for (size_t i = a + 2205; i + 220 < s.outL.size(); i += 220) if (Sim::rms(s.outL, i, i + 220) < 0.02) gaps++;
    CHECK(gaps == 0, "-12 loop has no dropouts (%d)", gaps);
    // delay mode (8-bit qualities): reverse / transpose turn the last <time> into a tape loop
    // that keeps recording in place.  What was already in the loop plays transposed...
    Sim d; faders(d, 1.0f, kFb100, kFeed1);
    d.input = [](int, double t) { return t < 3.0 ? (float)(0.3 * std::sin(2 * M_PI * 441 * t)) : 0.f; };
    d.run(3.0); d.panel.oct[1] = 1; d.run(0.5); a = d.outR.size(); d.run(0.2);
    CHECK(Sim::toneAmp(d.outR, a, d.at(0.2), 882) > 0.1, "+12 delay: the loop plays an octave up (%.2f)", Sim::toneAmp(d.outR, a, d.at(0.2), 882));
    d.panel.oct[1] = -1; d.run(0.5); a = d.outR.size(); d.run(0.2);
    CHECK(Sim::toneAmp(d.outR, a, d.at(0.2), 220.5) > 0.1, "-12 delay: the loop plays an octave down (%.2f)", Sim::toneAmp(d.outR, a, d.at(0.2), 220.5));
    // ...and what you play while transposed is overdubbed at the pitch you played it
    for (int q : {0, 3}) {
    Sim o; faders(o, 1.0f, kFb100, kFeed1);
    o.panel.mode[0] = o.panel.mode[1] = true; o.run(0.05); o.tapKey(0, q); o.panel.mode[0] = o.panel.mode[1] = false; o.run(0.1);
    o.run(2.0); o.panel.oct[1] = 1; o.run(0.5);
    o.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 330 * t)); };
    o.run(1.0); o.input = [](int, double) { return 0.f; };
    o.run(0.2); a = o.outR.size(); o.run(0.8);
    CHECK(Sim::toneAmp(o.outR, a, o.at(0.8), 330) > 0.1 && Sim::rms(o.outR, a, o.outR.size()) > 0.05,
          "quality %d, +12 delay: new playing is overdubbed onto the loop and repeats (330 Hz %.2f)", q, Sim::toneAmp(o.outR, a, o.at(0.8), 330));
    }
  }
  // ---- reverse delay overdubs regularly: a hit repeats every <time>, at the same place
  for (int q : {0, 1, 3, 4}) {
    Sim s; faders(s, 1.0f, kFb100, kFeed1);
    s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.05); s.tapKey(0, q); s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.1);
    s.tapKey(0, 3); s.run(2.0); shift(s, 0, 1); s.run(0.5);          // 4 beats = 1.6 s, REV
    CHECK(s.app.debugOverdub(0), "quality %d: reverse delay is a tape loop that records in place", q);
    double t0 = s.t;
    s.input = [t0](int, double t) { double u = t - t0; return u < 0.04 ? (float)(0.5 * std::sin(2 * M_PI * 660 * t)) : 0.f; };
    s.run(0.1); s.input = [](int, double) { return 0.f; };
    s.run(6.5);
    // onsets of the repeats
    std::vector<double> on; int quiet = 1000;
    size_t a0 = s.at(6.6) ; size_t st = s.outL.size() - a0 + (size_t)(0.15 * 44100);
    for (size_t i = st; i < s.outL.size(); i++) {
      float v = std::fabs(s.outL[i]);
      if (v > 0.15f) { if (quiet > 4000) on.push_back(i / 44100.0); quiet = 0; } else quiet++;
    }
    bool regular = on.size() >= 3;
    for (size_t i = 1; i < on.size(); i++) if (std::fabs(on[i] - on[i - 1] - 1.6) > 0.01) regular = false;
    CHECK(regular, "quality %d: reverse overdub repeats every 1.6 s (%d repeats)", q, (int)on.size());
    // CLEAR in reverse: the loop goes silent and keeps recording what comes next
    shift(s, 0, 3); s.run(0.3); size_t c0 = s.outL.size(); s.run(1.7);
    CHECK(Sim::rms(s.outL, c0, s.outL.size()) < 0.005, "quality %d: CLEAR silences the reverse loop", q);
    s.input = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 330 * t)); }; s.run(0.5);
    s.input = [](int, double) { return 0.f; }; s.run(1.2); c0 = s.outL.size(); s.run(1.6);
    CHECK(Sim::rms(s.outL, c0, s.outL.size()) > 0.03, "quality %d: after CLEAR the reverse loop records again", q);
  }
  // ---- Recursive Feedback: the third mode (both Modes + right B)
  {
    auto sine = [](int, double t) { return (float)(0.3 * std::sin(2 * M_PI * 330 * t)); };
    auto toRf = [&](Sim &s) { rfCombo(s); };
    Sim s; faders(s, 1.0f, 0.5f, kFeed1); s.input = sine; s.run(2.0);
    longBoth(s);
    CHECK(s.global().rfind("EUCLID", 0) == 0, "first long hold: Euclid (%s)", s.global().c_str());
    {   // a second long hold goes back to the Dual Looper, never on to Recursive (Kai: harder to reach)
      Sim e; faders(e, 1.0f, 0.5f, kFeed1); e.input = sine; e.run(2.0); longBoth(e); longBoth(e);
      CHECK(e.global().rfind("ping", 0) == 0 && e.status(0).rfind("HOLD", 0) == 0, "second long hold: back to the Dual Looper, loops held (%s | %s)", e.global().c_str(), e.status(0).c_str());
      rfCombo(e);
      CHECK(e.global().rfind("RECURSIVE", 0) == 0, "both Modes + right B from the Dual Looper: Recursive (%s)", e.global().c_str());
      rfCombo(e);
      CHECK(e.global().rfind("ping", 0) == 0, "both Modes + right B again: back to the Dual Looper (%s)", e.global().c_str());
      e.panel.mode[0] = e.panel.mode[1] = true; e.run(0.1); e.panel.key[0][11] = true; e.run(0.05); e.panel.key[0][11] = false; e.run(0.05);
      e.panel.mode[0] = e.panel.mode[1] = false; e.run(0.05);
      CHECK(e.global().rfind("RECURSIVE", 0) != 0, "the LEFT B key does not start Recursive (%s)", e.global().c_str());
    }
    rfCombo(s);
    CHECK(s.global().rfind("RECURSIVE", 0) == 0 && s.status(0).rfind("RECURSIVE", 0) == 0, "both Modes + right B from Euclid: Recursive (%s | %s)", s.global().c_str(), s.status(0).c_str());
    {   // FILTER (Mode + F): keys pick an overtone of the carrier; a resonant band-pass in the loop glides there
      Sim f; faders(f, 1.0f, 0.8f, kFeed1); rfCombo(f);
      f.input = [](int, double t) { return std::fmod(t, 3.0) < 0.3 ? (float)(0.2 * std::sin(2 * M_PI * 110 * t) * std::sin(2 * M_PI * 7 * t)) + 0.05f * (float)std::sin(2 * M_PI * 1234.5 * t * t) : 0.f; };
      f.run(0.1); shift(f, 0, 7); shift(f, 0, 7);   // GLIDE 20 s -> 60 s -> 2 s
      CHECK(f.status(0).find("[keys = FILTER]") == std::string::npos, "keys start on the carrier: %s", f.status(0).c_str());
      shift(f, 0, 5);
      CHECK(f.status(0).find("[keys = FILTER]") != std::string::npos, "Mode + F: keys play the filter: %s", f.status(0).c_str());
      CHECK(std::string(dld::DualLoopingDelay::altShiftLabel(2, 5)) == "FILTER" && std::string(dld::DualLoopingDelay::altShiftLabel(2, 7)) == "GLIDE", "FILTER / GLIDE labels");
      f.run(0.2); int led = 0; for (int i = 0; i < 20; i++) { f.run(0.01); if (f.leds.color[0] == w2::LED_PURPLE) led++; }
      CHECK(led >= 15, "LED purple while the keys play the filter (%d/20)", led);
      f.tapKey(0, 2);   // overtone 3 of C4 = 785 Hz
      CHECK(f.status(0).find("C4") != std::string::npos && f.status(0).find("filter overtone 3") != std::string::npos && f.status(0).find("glide 2 s") != std::string::npos,
            "key 3 = overtone 3, the carrier stays C4: %s", f.status(0).c_str());
      f.run(12.0);
      size_t a = f.outL.size(); f.run(2.0);
      double on = Sim::toneAmp(f.outL, a, f.at(2.0), 785), rms = Sim::rms(f.outL, a, f.outL.size());
      bool finite = true; for (size_t i = a; i < f.outL.size(); i++) if (!std::isfinite(f.outL[i]) || std::fabs(f.outL[i]) > 1.01f) finite = false;
      CHECK(finite && rms > 0.02 && on > 0.3 * rms, "the loop sings on overtone 3 (785 Hz %.3f of rms %.3f)", on, rms);
      f.tapKey(0, 2); f.run(0.1);
      CHECK(f.status(0).find("filter overtone") == std::string::npos, "same key again opens the filter: %s", f.status(0).c_str());
      shift(f, 0, 5); f.tapKey(0, 9);
      CHECK(f.status(0).find("A4") != std::string::npos, "Mode + F again: keys set the carrier: %s", f.status(0).c_str());
    }
    {   // Recursive: both sides get the same (mono) input by default; Mode + B toggles it; the looper's MONO is separate
      Sim m; faders(m, 1.0f, 0.5f, kFeed1);
      CHECK(m.global().find("input stereo") != std::string::npos, "looper starts stereo: %s", m.global().c_str());
      rfCombo(m);
      CHECK(m.global().find("input mono") != std::string::npos, "Recursive starts with mono input: %s", m.global().c_str());
      m.input = [](int ch, double t) { return ch ? 0.f : (float)(0.3 * std::sin(2 * M_PI * 330 * t)); };   // left input only
      m.run(1.5); size_t a0 = m.outR.size(); m.run(0.5);
      CHECK(Sim::rms(m.outR, a0, m.outR.size()) > 0.02, "left-only input reaches the right loop (%.3f)", Sim::rms(m.outR, a0, m.outR.size()));
      shift(m, 1, 11);
      CHECK(m.global().find("input stereo") != std::string::npos, "Mode + B: stereo in Recursive: %s", m.global().c_str());
      rfCombo(m); m.run(1.6);
      CHECK(m.global().find("input stereo") != std::string::npos, "back in the looper: its own MONO setting (stereo): %s", m.global().c_str());
      rfCombo(m);
      CHECK(m.global().find("input mono") != std::string::npos, "entering Recursive again: mono again: %s", m.global().c_str());
    }
    CHECK(s.app.altActive() == 2, "emulator labels switch to the recursive set");
    CHECK(std::string(dld::DualLoopingDelay::altShiftLabel(2, 4)) == "COMP" && std::string(dld::DualLoopingDelay::altFaderLabel(2, 1)) == "Loop gain", "recursive labels");
    // starts fresh: the looper's memory is erased and all of it becomes the delay
    CHECK(s.global().find("delay up to 2.") != std::string::npos, "the delay gets all the memory: %s", s.global().c_str());
    {
      Sim f; faders(f, 1.0f, 0.5f, kFeed1); f.input = sine; f.run(2.0); longBoth(f);
      f.input = [](int, double) { return 0.f; };
      rfCombo(f); size_t z = f.outL.size(); f.run(1.0);
      CHECK(Sim::rms(f.outL, z + f.at(0.1), f.outL.size()) < 2e-3, "entering Recursive with silence in: no looper leftovers (rms %.5f)", Sim::rms(f.outL, z + f.at(0.1), f.outL.size()));
    }
    // keys: carrier pitch
    s.tapKey(0, 9);
    CHECK(s.status(0).find("A4") != std::string::npos, "key A = carrier A4: %s", s.status(0).c_str());
    s.panel.oct[0] = 1; s.run(0.1);
    CHECK(s.status(0).find("A5") != std::string::npos, "octave up = A5: %s", s.status(0).c_str());
    s.panel.oct[0] = 0; s.run(0.1);
    s.input = [](int, double) { return 0.f; };
    size_t a0 = 0;
    // quality keys do nothing here (the memory is in use)
    std::string g0 = s.global();
    s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.05); s.tapKey(0, 1); s.panel.mode[0] = s.panel.mode[1] = false; s.run(0.2);
    CHECK(s.global() == g0, "both Modes + key changes nothing in Recursive: %s", s.global().c_str());
    // RND: one retune now
    int32_t r0 = s.app.debugRetunes(1);
    shift(s, 1, 9);
    CHECK(s.app.debugRetunes(1) == r0 + 1, "RND retunes the carrier once (%d -> %d)", r0, s.app.debugRetunes(1));
    // CLOSE INPUT
    s.tapMode(0); s.run(0.2);
    CHECK(s.status(0).find("input closed") != std::string::npos, "tap Mode closes the input: %s", s.status(0).c_str());
    s.tapMode(0); s.run(0.2);
    CHECK(s.status(0).find("input closed") == std::string::npos, "tap again opens it: %s", s.status(0).c_str());
    // Mode + middle fader = delay time; the loop gain stays where it was
    s.panel.mode[1] = true; s.run(0.05); s.panel.fader[w2::DECAY] = 0.05f; s.run(0.1);
    CHECK(s.status(1).find("(fader = delay time)") != std::string::npos && s.status(1).find("/8 beat") != std::string::npos, "Mode + middle fader sets the delay time: %s", s.status(1).c_str());
    s.panel.mode[1] = false; s.run(0.1);
    CHECK(std::fabs(s.app.debugFeedback() - 0.5f / 0.85f * 0.99f) < 0.01f, "loop gain kept after setting the time (%.3f)", s.app.debugFeedback());
    s.panel.fader[w2::DECAY] = 0.5f; s.run(0.1);
    {   // a fast jump across the old loop gain still picks it up (Kai: loop gain seemed stuck low)
      s.panel.mode[1] = true; s.run(0.05); s.panel.fader[w2::DECAY] = 0.2f; s.run(0.05); s.panel.mode[1] = false; s.run(0.1);
      s.panel.fader[w2::DECAY] = 0.1f; s.run(0.01); s.panel.fader[w2::DECAY] = 0.9f; s.run(0.01);   // one big jump over 0.5
      CHECK(s.app.debugFeedback() > 0.99f, "fast fader move across the old gain: the loop gain follows (%.2f)", s.app.debugFeedback());
      CHECK(s.status(1).find("gain 3.") != std::string::npos, "status shows the loop gain: %s", s.status(1).c_str());
      s.panel.fader[w2::DECAY] = 0.5f; s.run(0.1);
    }
    // Mode + Mix fader = ring mod amount, Mode + third fader = reverb amount, Mode + E = compression
    s.panel.mode[1] = true; s.run(0.05); s.panel.fader[w2::MIX] = 0.2f; s.panel.fader[w2::VOLUME] = 0.9f; s.run(0.1);
    CHECK(s.status(1).find("ring 20%") != std::string::npos && s.status(1).find("reverb 90%") != std::string::npos && s.status(1).find("(fader = ring mod)") != std::string::npos,
          "Mode + Mix / third fader set ring mod and reverb: %s", s.status(1).c_str());
    CHECK(s.leds.color[1] == w2::LED_PURPLE, "Mode held in Recursive: LED purple, not the red ping blink (%d)", s.leds.color[1]);
    s.panel.mode[1] = false; s.run(0.1);
    CHECK(s.status(0).find("ring 50%") != std::string::npos, "the other side keeps its own ring mod: %s", s.status(0).c_str());
    s.panel.fader[w2::MIX] = 1.0f; s.panel.fader[w2::VOLUME] = kFeed1; s.run(0.1);   // back where they were: Mix and feed pick up again
    CHECK(s.status(1).find("ring 20%") != std::string::npos, "ring mod stays after Mode is let go: %s", s.status(1).c_str());
    shift(s, 1, 4);
    CHECK(s.status(1).find("comp hard") != std::string::npos, "Mode + E steps the compression: %s", s.status(1).c_str());
    shift(s, 1, 4); shift(s, 1, 4); shift(s, 1, 4);
    CHECK(s.status(1).find("comp medium") != std::string::npos, "COMP wraps round: %s", s.status(1).c_str());
    std::string g1;
    // back to the Dual Looper: it starts fresh too, nothing left over from the recursive delay
    {   // leaving fades the recursive sound out over ~1.5 s instead of cutting it (Kai heard it cut off)
      s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.9);
      size_t a1 = s.outL.size(); s.run(0.1); double before = Sim::rms(s.outL, a1, s.outL.size());
      a1 = s.outL.size(); s.run(0.15); double right = Sim::rms(s.outL, a1, s.outL.size());   // the switch happens in here
      s.panel.mode[0] = s.panel.mode[1] = false;
      a1 = s.outL.size(); s.run(0.2); double later = Sim::rms(s.outL, a1, s.outL.size());
      CHECK(before > 0.005 && right > 0.5 * before && later > 0.1 * before, "leaving Recursive fades out, no hard cut (%.3f, %.3f, %.3f)", before, right, later);
      s.run(1.5);
    }
    CHECK(s.global().rfind("ping", 0) == 0, "third long hold: back to the Dual Looper (%s)", s.global().c_str());
    CHECK(s.status(0).rfind("delay", 0) == 0 && s.status(1).rfind("delay", 0) == 0, "both sides delay again: %s | %s", s.status(0).c_str(), s.status(1).c_str());
    a0 = s.outL.size(); s.run(2.0);
    CHECK(Sim::rms(s.outL, a0, s.outL.size()) < 1e-3 && Sim::rms(s.outR, a0, s.outR.size()) < 1e-3, "no leftovers from the recursive delay (rms %.5f)", Sim::rms(s.outL, a0, s.outL.size()));
    (void)g1;

    // loop gain at the top, silence in: bounded, no NaN, steady level, and it retunes by itself
    Sim h; faders(h, 1.0f, 1.0f, 0.f); h.run(1.0); toRf(h);
    h.input = [](int, double) { return 0.f; };
    size_t b0 = h.outL.size(); h.run(40.0);
    bool finite = true; double peak = 0;
    for (size_t i = b0; i < h.outL.size(); i++) { if (!std::isfinite(h.outL[i]) || !std::isfinite(h.outR[i])) finite = false; peak = std::max(peak, (double)std::fabs(h.outL[i])); }
    double r1 = Sim::rms(h.outL, b0 + h.at(20), b0 + h.at(30)), r2 = Sim::rms(h.outL, b0 + h.at(30), b0 + h.at(40));
    CHECK(finite && peak < 0.999, "full loop gain stays bounded (peak %.3f)", peak);
    CHECK(r1 > 0.05 && r2 > 0.05 && r2 < 2 * r1 && r1 < 2 * r2, "it starts by itself from the noise seed and holds a steady level (%.3f, %.3f)", r1, r2);
    CHECK(h.app.debugRetunes(0) >= 2, "the comparator retunes the carrier on swells (%d in 40 s)", h.app.debugRetunes(0));
    CHECK(h.leds.color[0] == w2::LED_YELLOW || h.leds.color[0] == w2::LED_WHITE, "LED lit while running (%d)", h.leds.color[0]);
    // PLAY off: the loop goes quiet and the LED goes off
    shift(h, 0, 0);
    b0 = h.outL.size(); h.run(1.0);
    CHECK(Sim::rms(h.outL, b0 + h.at(0.5), h.outL.size()) < 1e-3 && h.leds.color[0] == w2::LED_RED && h.status(0).find("STOPPED") != std::string::npos,
          "PLAY stops the loop (rms %.5f, LED %d)", Sim::rms(h.outL, b0 + h.at(0.5), h.outL.size()), h.leds.color[0]);
    // CLEAR: the right loop is silenced at once
    double before = Sim::rms(h.outR, h.outR.size() - h.at(0.5), h.outR.size());
    shift(h, 1, 3);
    b0 = h.outR.size(); h.run(0.3);
    double after = Sim::rms(h.outR, b0 + h.at(0.05), h.outR.size());
    CHECK(before > 0.05 && after < before * 0.2, "CLEAR silences the loop (%.3f -> %.4f)", before, after);

    // low loop gain: a burst dies away
    Sim d; faders(d, 1.0f, 0.3f, kFeed1); d.run(1.0); toRf(d);
    d.input = [](int, double t) { return t < 3.6 ? (float)(0.5 * std::sin(2 * M_PI * 220 * t)) : 0.f; };
    d.run(2.0); size_t e0 = d.outL.size(); d.run(1.0);
    double early = Sim::rms(d.outL, e0 - d.at(1.0), e0);
    d.input = [](int, double) { return 0.f; };
    d.run(8.0);
    double late = Sim::rms(d.outL, d.outL.size() - d.at(1.0), d.outL.size());
    CHECK(early > 0.02 && late < 2e-3, "low loop gain: the sound dies away (%.3f -> %.5f)", early, late);
    Sim::writeWav("tests/out/recursive_demo.wav", h.outL, h.outR);
  }
  // ---- demo render + cpu
  {
    Sim s; faders(s, 0.55f, 0.7f, kFeed1);
    s.tapKey(0, 3); s.tapKey(1, 2);   // 4 and 3 beats: polyrhythm on one grid
    s.input = [](int side, double t) {
      if (t > 2.0) return 0.f;
      double q = std::fmod(t, 0.2); double n[] = {523.25, 659.25, 783.99, 987.77, 880, 659.25, 587.33, 523.25, 440, 392};
      return (float)(0.4 * std::exp(-q * 18) * std::sin(2 * M_PI * n[(int)(t / 0.2) % 10] * q));
    };
    s.run(3.0); holdBoth(s); s.run(4.0);
    for (int i = 0; i < 3; i++) shift(s, 1, 7);
    s.run(8.0);
    shift(s, 0, 10); s.run(6.0);
    s.panel.mode[0] = s.panel.mode[1] = true; s.run(0.02); s.panel.mode[0] = s.panel.mode[1] = false;
    s.run(4.0);
    Sim::writeWav("tests/out/dld_demo.wav", s.outL, s.outR);
    printf("audio CPU on this computer: %.3f%% of real time\n", 100 * s.cpuSeconds / s.t);
  }
  printf("%d/%d checks passed\n", checks - fails, checks);
  return fails ? 1 : 0;
}
