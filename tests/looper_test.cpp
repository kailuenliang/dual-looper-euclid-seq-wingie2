// Host tests for the looper.  Build and run:  tests/run_tests.sh
#include "sim.h"
typedef SimT<looper::Looper> LSim;
#include <string>

static int fails = 0, checks = 0;
#define CHECK(cond, ...) do { checks++; if (!(cond)) { fails++; printf("FAIL %s:%d  ", __FILE__, __LINE__); printf(__VA_ARGS__); printf("\n"); } } while (0)

using namespace looper;
static double sine(double hz, double t, double a = 0.3) { return a * std::sin(2 * M_PI * hz * t); }
static int state(LSim &s, int side) { return s.status(side).rfind("empty", 0) == 0 ? EMPTY
  : s.status(side).rfind("recording", 0) == 0 ? RECORDING : s.status(side).rfind("playing", 0) == 0 ? PLAYING
  : s.status(side).rfind("overdubbing", 0) == 0 ? OVERDUBBING : STOPPED; }

int main() {
  // mu-law round trip
  {
    MuLaw mu; double worst = 0;
    for (int i = -1000; i <= 1000; i++) { float x = i / 1000.f; float y = mu.decode[MuLaw::encode(x)]; worst = std::max(worst, (double)std::fabs(x - y) / std::max(0.01f, std::fabs(x))); }
    CHECK(worst < 0.07, "mu-law relative error %.3f", worst);
  }
  // memory -> loop length
  {
    LSim s(200 * 1024);
    printf("200 KB of RAM gives: %s\n", s.status(0).c_str());
    CHECK(s.app.maxSeconds() > 4.0 && s.app.maxSeconds() < 5.0, "max %.2f s", s.app.maxSeconds());
  }
  // record, play, LED colours
  {
    LSim s;
    s.run(0.1);
    CHECK(s.leds.color[0] == w2::LED_RED, "empty LED should be red");
    s.input = [](int side, double t) { return side == 0 ? (float)sine(440, t) : 0.f; };
    s.tapMode(0);
    CHECK(state(s, 0) == RECORDING, "should record: %s", s.status(0).c_str());
    CHECK(s.leds.color[0] == w2::LED_PURPLE, "recording LED purple");
    s.run(0.94);
    s.tapMode(0);
    CHECK(state(s, 0) == PLAYING, "should play: %s", s.status(0).c_str());
    CHECK(state(s, 1) == EMPTY, "right untouched");
    s.input = [](int, double) { return 0.f; };
    size_t a = s.outL.size();
    s.run(2.0);
    double amp = LSim::toneAmp(s.outL, a + s.at(0.1), s.at(0.5), 440);
    // input gain at Volume 0.5 is 1.0, mix 0.5 -> loop at full level
    CHECK(amp > 0.25 && amp < 0.33, "loop playback amp %.3f (want ~0.3)", amp);
    CHECK(LSim::rms(s.outR, a, s.outR.size()) < 1e-4, "right output silent");
    // seam: no clicks — sample-to-sample jumps stay small for a 440 Hz sine of 0.3
    double jump = 0; for (size_t i = a + 1; i < s.outL.size(); i++) jump = std::max(jump, (double)std::fabs(s.outL[i] - s.outL[i - 1]));
    CHECK(jump < 0.03, "largest step %.4f (click at the seam?)", jump);
    // overdub a 660 Hz tone
    s.input = [](int side, double t) { return side == 0 ? (float)sine(660, t, 0.2) : 0.f; };
    s.tapMode(0);
    CHECK(state(s, 0) == OVERDUBBING, "overdub: %s", s.status(0).c_str());
    CHECK(s.leds.color[0] == w2::LED_YELLOW || s.leds.color[0] == w2::LED_RED, "overdub LED");
    s.run(1.1);
    s.tapMode(0);
    s.input = [](int, double) { return 0.f; };
    a = s.outL.size(); s.run(1.0);
    double a440 = LSim::toneAmp(s.outL, a, s.at(0.8), 440), a660 = LSim::toneAmp(s.outL, a, s.at(0.8), 660);
    CHECK(a440 > 0.2 && a660 > 0.12, "after overdub 440=%.3f 660=%.3f", a440, a660);
    // double speed: 440 becomes 880
    s.panel.oct[0] = 1; a = s.outL.size(); s.run(0.6);
    CHECK(LSim::toneAmp(s.outL, a + s.at(0.05), s.at(0.4), 880) > 0.15, "x2 speed -> 880 Hz");
    s.panel.oct[0] = -1; a = s.outL.size(); s.run(0.6);
    CHECK(LSim::toneAmp(s.outL, a + s.at(0.05), s.at(0.4), 220) > 0.15, "x0.5 speed -> 220 Hz");
    s.panel.oct[0] = 0;
    // reverse keeps playing
    s.tapKey(0, 2); a = s.outL.size(); s.run(0.5);
    CHECK(s.status(0).find("rev") != std::string::npos, "reverse flag");
    CHECK(LSim::toneAmp(s.outL, a, s.at(0.4), 440) > 0.15, "reverse still sounds");
    s.tapKey(0, 2);
    // stop / play with key C
    s.tapKey(0, 0); s.run(0.05);
    CHECK(state(s, 0) == STOPPED, "stopped: %s", s.status(0).c_str());
    a = s.outL.size(); s.run(0.3);
    CHECK(LSim::rms(s.outL, a, s.outL.size()) < 1e-4, "silent when stopped");
    s.tapKey(0, 0);
    CHECK(state(s, 0) == PLAYING, "play again");
    // decay fader at 0 = replace: overdubbing silence erases the loop
    s.panel.fader[w2::DECAY] = 0; s.tapMode(0); s.run(1.2); s.tapMode(0); s.panel.fader[w2::DECAY] = 1;
    a = s.outL.size(); s.run(0.5);
    CHECK(LSim::rms(s.outL, a, s.outL.size()) < 0.01, "replaced with silence, rms %.4f", LSim::rms(s.outL, a, s.outL.size()));
    // hold Mode 1 s: clear
    s.panel.mode[0] = true; s.run(1.1); s.panel.mode[0] = false; s.run(0.1);
    CHECK(state(s, 0) == EMPTY, "cleared: %s", s.status(0).c_str());
  }
  // recording past the end closes the loop at full length
  {
    LSim s;
    s.input = [](int side, double t) { return (float)sine(side ? 330 : 220, t); };
    s.tapMode(1);
    s.run(s.app.maxSeconds() + 0.5);
    CHECK(state(s, 1) == PLAYING, "auto-closed: %s", s.status(1).c_str());
  }
  // both channels independently, and a demo file
  {
    LSim s;
    std::vector<float> beat;
    s.input = [](int side, double t) {
      double ph = std::fmod(t, 0.5);                       // 120 bpm clicks left, plucks right
      if (side == 0) return (float)(0.6 * std::exp(-ph * 40) * std::sin(2 * M_PI * 90 * ph));
      double q = std::fmod(t, 0.375);
      return (float)(0.3 * std::exp(-q * 12) * std::sin(2 * M_PI * 523 * q));
    };
    s.panel.fader[w2::MIX] = 0.5f;
    s.tapMode(0); s.run(1.94); s.tapMode(0);
    s.tapMode(1); s.run(1.44); s.tapMode(1);
    s.input = [](int, double) { return 0.f; };
    s.run(3);
    s.panel.oct[1] = -1; s.run(2); s.panel.oct[1] = 0;
    s.tapKey(0, 2); s.run(2);
    LSim::writeWav("tests/out/looper_demo.wav", s.outL, s.outR);
    double rt = s.cpuSeconds / s.t;
    printf("audio CPU on this computer: %.3f%% of real time\n", rt * 100);
  }
  printf("%d/%d checks passed\n", checks - fails, checks);
  return fails ? 1 : 0;
}
