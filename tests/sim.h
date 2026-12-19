// Host-side simulator: runs an app exactly like the device does
// (one control() pass then one 64-sample process() block, ~every 1.45 ms).
#pragma once
#include <vector>
#include <functional>
#include <cmath>
#include <cstdio>
#include <cstring>
#include <chrono>
#include <string>
#include <algorithm>
#include "../apps/app_select.h"
#include "../apps/looper/looper.h"

template <class App> struct SimT {
  App app;
  w2::ChunkPool pool;
  std::vector<uint8_t> ram;
  w2::Panel panel{};
  w2::Leds leds{};
  double t = 0;                    // seconds
  std::vector<float> outL, outR;
  std::function<float(int, double)> input = [](int, double) { return 0.f; };
  double cpuSeconds = 0;

  // ramBytes: buffer RAM to hand the app (the device has roughly 200 KB free).
  explicit SimT(int ramBytes = 200 * 1024) : ram(ramBytes) {
    for (int off = 0; off + w2::kChunkBytes <= ramBytes; off += w2::kChunkBytes) pool.add(ram.data() + off);
    panel.fader[w2::MIX] = 0.5f; panel.fader[w2::DECAY] = 1.f; panel.fader[w2::VOLUME] = 0.5f;
    app.init(w2::kSampleRate, pool);
  }
  void run(double seconds) {
    const int N = w2::kBlock;
    float inL[N], inR[N], oL[N], oR[N];
    long blocks = std::lround(seconds * w2::kSampleRate / N);
    for (long b = 0; b < blocks; b++) {
      panel.ms = (uint32_t)(t * 1000);
      app.control(panel, leds);
      for (int i = 0; i < N; i++) { double ts = t + i / (double)w2::kSampleRate; inL[i] = input(0, ts); inR[i] = input(1, ts); }
      auto c0 = std::chrono::steady_clock::now();
      app.process(inL, inR, oL, oR, N);
      cpuSeconds += std::chrono::duration<double>(std::chrono::steady_clock::now() - c0).count();
      outL.insert(outL.end(), oL, oL + N); outR.insert(outR.end(), oR, oR + N);
      t += N / (double)w2::kSampleRate;
    }
  }
  void tapMode(int s) { panel.mode[s] = true; run(0.03); panel.mode[s] = false; run(0.03); }
  void tapKey(int s, int k) { panel.key[s][k] = true; run(0.03); panel.key[s][k] = false; run(0.03); }
  std::string global() { char b[200]; w2::Text tx(b, sizeof b); app.globalStatus(tx); return b; }
  std::string status(int s) { char b[160]; w2::Text tx(b, sizeof b); float p; app.status(s, tx, p); return b; }
  size_t at(double sec) const { return (size_t)(sec * w2::kSampleRate); }

  static double rms(const std::vector<float> &v, size_t a, size_t b) {
    if (b > v.size()) b = v.size();
    double s = 0; for (size_t i = a; i < b; i++) s += v[i] * v[i];
    return b > a ? std::sqrt(s / (b - a)) : 0;
  }
  // energy at one frequency (Goertzel), normalised to sine amplitude
  static double toneAmp(const std::vector<float> &v, size_t a, size_t n, double hz) {
    double w = 2 * M_PI * hz / w2::kSampleRate, c = 2 * std::cos(w), s1 = 0, s2 = 0;
    for (size_t i = a; i < a + n && i < v.size(); i++) { double s0 = v[i] + c * s1 - s2; s2 = s1; s1 = s0; }
    return 2 * std::sqrt(std::max(0.0, s1 * s1 + s2 * s2 - c * s1 * s2)) / n;
  }
  static void writeWav(const char *path, const std::vector<float> &l, const std::vector<float> &r) {
    FILE *f = fopen(path, "wb"); if (!f) return;
    uint32_t n = (uint32_t)l.size(), data = n * 4, sr = w2::kSampleRate, br = sr * 4, sz = 36 + data;
    uint16_t pcm = 1, ch = 2, ba = 4, bits = 16; uint32_t fmt = 16;
    fwrite("RIFF", 1, 4, f); fwrite(&sz, 4, 1, f); fwrite("WAVEfmt ", 1, 8, f); fwrite(&fmt, 4, 1, f);
    fwrite(&pcm, 2, 1, f); fwrite(&ch, 2, 1, f); fwrite(&sr, 4, 1, f); fwrite(&br, 4, 1, f);
    fwrite(&ba, 2, 1, f); fwrite(&bits, 2, 1, f); fwrite("data", 1, 4, f); fwrite(&data, 4, 1, f);
    for (uint32_t i = 0; i < n; i++) {
      int16_t a = (int16_t)std::lround(std::max(-1.f, std::min(1.f, l[i])) * 32767);
      int16_t b = (int16_t)std::lround(std::max(-1.f, std::min(1.f, r[i])) * 32767);
      fwrite(&a, 2, 1, f); fwrite(&b, 2, 1, f);
    }
    fclose(f);
  }
};
typedef SimT<W2App> Sim;
