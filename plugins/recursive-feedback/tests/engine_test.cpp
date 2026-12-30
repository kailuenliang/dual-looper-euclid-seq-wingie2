// Checks the plugin engine against the Wingie2 app itself, and the sample-rate conversion.
#include <thread>
#include <tuple>
#include "../../../tests/sim.h"
#include "../source/Engine.h"
#include <cstdlib>
#include <limits>

static int ok = 0, bad = 0;
#define CHECK(c, ...) do { if (c) ok++; else { bad++; printf("FAIL line %d: %s  ", __LINE__, #c); } if (!(c)) { printf(__VA_ARGS__); printf("\n"); } } while (0)

static float src(int ch, long i) {   // bursts of a saw + noise, different left and right
  static uint32_t r = 1;
  (void)r;
  const double t = i / 44100.0;
  if (std::fmod(t, 1.7) > 0.4) return 0.f;
  uint32_t h = (uint32_t)i * 2654435761u + (uint32_t)ch * 977u; h ^= h >> 15; h *= 2246822519u; h ^= h >> 13;
  return (float)(0.3 * (2 * std::fmod(t * (ch ? 165.0 : 110.0), 1.0) - 1) + 0.05 * (h / 2147483648.0 - 1));
}

// Run the real firmware app into Recursive with its key combo, then feed both the same input.
static void sameAsWingie() {
  auto app = std::make_unique<W2App>();
  static std::vector<uint8_t> ram(136 * 1024);
  w2::ChunkPool pool;
  for (size_t o = 0; o + w2::kChunkBytes <= ram.size(); o += w2::kChunkBytes) pool.add(ram.data() + o);
  app->init(w2::kSampleRate, pool);
  w2::Panel p{}; w2::Leds l{};
  p.fader[0] = 0.5f; p.fader[1] = 0.6f; p.fader[2] = 0.82f;
  long blk = 700;
  float z[64] = {0}, a[64], b[64];
  auto ctl = [&] { p.ms = (uint32_t)(blk * 64 * 1000.0 / 44100); app->control(p, l); };
  auto quiet = [&](int n) { for (int i = 0; i < n; i++) { ctl(); app->process(z, z, a, b, 64); blk++; } };
  quiet(50); p.mode[0] = p.mode[1] = true; quiet(20); p.key[1][11] = true;
  auto e = std::make_unique<rfp::Engine>();
  e->set.bpm = 150.f; e->set.gain = 0.6f; e->set.feed = 0.82f; e->set.mix = 0.5f;
  for (auto &s : e->set.side) s = rfp::SideSettings();
  double worst = 0, energy = 0;
  long i0 = 0; int hold = 0; bool held = true;
  auto press = [&](int s, int k, bool shift) { p.key[s][k] = true; if (shift) p.mode[s] = true; hold = 30; held = true; };
  for (int n = 0; n < 60 * 44100 / 64; n++) {
    const int sec = 44100 / 64;
    if (held && hold-- <= 0 && n > 40) { for (auto &s : p.key) for (bool &k : s) k = false; p.mode[0] = p.mode[1] = false; held = false; }
    // the same changes on both, on the same block
    if (n == 5 * sec) { press(0, 7, false); e->set.side[0].note = 7; }
    if (n == 8 * sec) { p.oct[1] = 1; e->set.side[1].octave = 1; }
    if (n == 11 * sec) { press(1, 4, true); e->set.side[1].comp = 2; }
    if (n == 14 * sec) { press(0, 9, true); e->retune(0); }
    if (n == 17 * sec) { press(1, 11, true); e->set.mono = false; }
    if (n == 20 * sec) press(0, 5, true);
    if (n == 21 * sec) { press(0, 2, false); e->set.side[0].overtone = 3; }
    if (n == 24 * sec) { press(0, 7, true); e->set.side[0].glide = 2; }
    if (n == 30 * sec) { press(1, 3, true); e->clear(1); }
    if (n == 35 * sec) { press(1, 0, true); e->set.side[1].on = false; }
    if (n == 38 * sec) { press(1, 0, true); e->set.side[1].on = true; }
    if (n == 42 * sec) { p.fader[0] = 0.8f; e->set.mix = 0.8f; p.fader[1] = 0.9f; e->set.gain = 0.9f; }
    float x[2][64], c[64], d[64];
    for (int i = 0; i < 64; i++) { x[0][i] = src(0, i0 + i); x[1][i] = src(1, i0 + i); }
    i0 += 64;
    ctl(); app->process(x[0], x[1], a, b, 64); blk++;
    e->tick(x[0], x[1], c, d);
    for (int i = 0; i < 64; i++) {
      worst = std::max({worst, (double)std::fabs(a[i] - c[i]), (double)std::fabs(b[i] - d[i])});
      energy += c[i] * c[i];
    }
  }
  CHECK(app->altActive() == 2, "app not in Recursive");
  CHECK(energy > 100, "silent");
  CHECK(worst == 0.0, "largest difference %g", worst);
  printf("against the Wingie2 app, 60 s: largest difference %g\n", worst);
}

static void rates() {
  for (int hr : {22050, 32000, 44100, 48000, 88200, 96000, 176400, 192000}) {
    auto e = std::make_unique<rfp::Engine>();
    e->prepare(hr);
    e->set.mix = 0.f; e->set.feed = 0.f; e->set.gain = 0.f; e->set.mono = false;   // dry only
    std::vector<float> in((size_t)hr * 2), l(in.size()), r(in.size());
    for (size_t i = 0; i < in.size(); i++) in[i] = 0.01f * (float)std::sin(2 * 3.14159265358979 * 997.0 * (double)i / hr);
    static const int sizes[] = {1, 17, 64, 100, 512, 33, 1024};
    size_t at = 0; int k = 0;
    while (at < in.size()) { int n = (int)std::min<size_t>((size_t)sizes[k++ % 7], in.size() - at); e->process(&in[at], &in[at], &l[at], &r[at], n); at += (size_t)n; }
    CHECK(e->underruns() == 0, "rate %d underruns %d", hr, e->underruns());
    double err = 0, sig = 0; const size_t L = (size_t)e->latency();
    for (size_t i = in.size() / 2; i < in.size(); i++) { double d = l[i] - in[i - L]; err += d * d; sig += in[i] * in[i]; }
    const double db = 10 * std::log10(err / sig + 1e-20);
    CHECK(db < -60, "rate %d error %.1f dB", hr, db);
    printf("%6d Hz: latency %3d samples (%.1f ms), dry error %.0f dB\n", hr, (int)L, 1000.0 * (double)L / hr, db);
  }
  // no aliasing: 30 kHz at 96 kHz must vanish, 15 kHz must pass
  for (double f : {15000.0, 30000.0}) {
    auto e = std::make_unique<rfp::Engine>(); e->prepare(96000);
    e->set.mix = 0.f; e->set.feed = 0.f; e->set.gain = 0.f; e->set.mono = false;
    std::vector<float> x(96000), l(x.size()), r(x.size());
    for (size_t i = 0; i < x.size(); i++) x[i] = 0.01f * (float)std::sin(2 * 3.14159265358979 * f * (double)i / 96000);
    e->process(x.data(), x.data(), l.data(), r.data(), (int)x.size());
    double a = 0, b = 0; for (size_t i = 48000; i < x.size(); i++) { a += l[i] * l[i]; b += x[i] * x[i]; }
    const double db = 10 * std::log10(a / b + 1e-20);
    printf("%.0f Hz at 96 kHz: %.1f dB\n", f, db);
    CHECK(f < 20000 ? std::fabs(db) < 0.2 : db < -70, "%.1f dB", db);
  }
}

// The echo must land on Live's grid at every sample rate and tempo.
static void tempo() {
  for (int hr : {44100, 48000, 96000}) for (float bpm : {97.3f, 120.f, 174.f}) {
    auto e = std::make_unique<rfp::Engine>(); e->prepare(hr);
    e->set.bpm = bpm; e->set.mix = 1.f; e->set.gain = 0.f; e->set.feed = 0.8f;
    for (auto &s : e->set.side) { s.ring = 0.f; s.reverb = 0.f; s.delaySteps = 8; }
    e->set.gain = 0.3f;
    const size_t N = (size_t)hr * 6; std::vector<float> x(N), l(N), r(N);
    const size_t hit = (size_t)hr * 5 / 2;
    for (int i = 0; i < hr / 100; i++) x[hit + (size_t)i] = 0.8f;
    e->process(x.data(), x.data(), l.data(), r.data(), (int)N);
    size_t first = 0; float pk = 0;
    for (size_t i = hit; i < hit + (size_t)(hr * 60 / bpm * 1.5); i++) pk = std::max(pk, std::fabs(l[i]));
    for (size_t i = hit; i < N; i++) if (std::fabs(l[i]) > 0.25f * pk) { first = i; break; }
    const double got = (double)(first - hit - (size_t)e->latency()) / hr * 1000, want = 60000.0 / bpm;
    CHECK(std::fabs(got - want) < 2.5, "%d Hz %.1f bpm: echo after %.2f ms, beat %.2f ms", hr, bpm, got, want);
  }
}

static void robust() {
  auto e = std::make_unique<rfp::Engine>(); e->prepare(48000);
  std::vector<float> x(48000), l(x.size()), r(x.size());
  x[100] = std::numeric_limits<float>::quiet_NaN(); x[200] = std::numeric_limits<float>::infinity(); x[300] = -1e30f;
  e->set.gain = 1.f; e->set.feed = 1.f;
  bool fin = true; float mx = 0;
  for (int pass = 0; pass < 20; pass++) {
    e->process(x.data(), x.data(), l.data(), r.data(), 48000);
    std::fill(x.begin(), x.end(), 0.f);
    for (float v : l) { fin = fin && std::isfinite(v); if (pass > 0) mx = std::max(mx, std::fabs(v)); }
    if (pass == 8) e->prepare(96000);      // rate change must not wipe the loops
    if (pass == 12) { e->set.bpm = 20.f; e->set.side[0].delaySteps = 64; }   // longer than the memory
  }
  CHECK(fin, "NaN got into the loop"); CHECK(mx <= 1.3f, "peak %g", mx); CHECK(mx > 0.01f, "loop died");
  CHECK(e->meters[0].clamped.load(), "not clamped"); CHECK(!e->meters[1].clamped.load(), "clamped");
}

// ------------------------------------------------------------------ 2 to 8 loops, cross modulation
struct Run { std::vector<float> o[rfp::Engine::kMaxOuts]; };
static Run play(rfp::Engine &e, double sec, bool sound) {
  Run r; const int n = (int)(sec * 44100 / 64) * 64; float *p[rfp::Engine::kMaxOuts];
  std::vector<float> l((size_t)n), q((size_t)n);
  if (sound) for (int i = 0; i < n; i++) { l[(size_t)i] = src(0, i); q[(size_t)i] = src(1, i); }
  for (int c = 0; c < rfp::Engine::kMaxOuts; c++) { r.o[c].resize((size_t)n); p[c] = r.o[c].data(); }
  e.process(l.data(), q.data(), p, n);
  return r;
}
static double rms(const std::vector<float> &v, size_t a = 0, size_t b = (size_t)-1) { return SimT<W2App>::rms(v, a, b); }
static std::unique_ptr<rfp::Engine> many(int loops, float cross, float character, int patch) {
  auto e = std::make_unique<rfp::Engine>(); e->prepare(44100, true);
  e->set.loops = loops; e->set.cross = cross; e->set.character = character; e->set.gain = 0.7f;
  static const int st[] = {8, 8, 6, 10, 7, 12, 5, 14}, nt[] = {0, 0, 7, 0, 4, 7, 0, 2};
  for (int s = 0; s < 8; s++) { e->set.side[s].delaySteps = st[s]; e->set.side[s].note = nt[s]; }
  rfp::fillPatch(e->set.matrix, patch, loops);
  return e;
}
static void loops() {
  const auto base = play(*many(2, 0.f, 0.f, rfp::RING), 10, true);
  {   // cross at zero: the first two loops don't care how many others there are, nor what the matrix says
    auto e = many(8, 0.f, 1.f, rfp::ALL); e->set.outputs = rfp::IN_PAIRS; const auto r = play(*e, 10, true);
    double d = 0; for (size_t i = 0; i < r.o[0].size(); i++) for (int c = 0; c < 4; c++) d = std::max(d, (double)std::fabs(r.o[c][i] - base.o[c][i]));
    CHECK(d == 0.0, "%g", d);
    for (int s = 0; s < 8; s++) CHECK(rms(r.o[2 + s]) > 0.01, "loop %d silent", s + 1);
  }
  for (int out : {rfp::STEREO_MIX, rfp::IN_PAIRS, rfp::SEPARATE}) {
    auto e = many(4, 0.f, 0.f, rfp::RING); e->set.outputs = out; const auto r = play(*e, 6, true);
    CHECK(rms(r.o[0]) > 0.01 && rms(r.o[1]) > 0.01, "main out %d", out);
    if (out == rfp::IN_PAIRS) CHECK(r.o[0] == r.o[2] && r.o[1] == r.o[3], "pairs");
    if (out == rfp::SEPARATE) CHECK(r.o[0] == r.o[2] && r.o[1] == r.o[2], "separate");
    CHECK(rms(r.o[6]) == 0 && rms(r.o[9]) == 0, "unused loops must be silent");
  }
  for (int n = 2; n <= 8; n++) for (int patch : {rfp::RING, rfp::PAIRS, rfp::ALL}) for (float ch : {0.f, 0.5f, 1.f}) {
    auto e = many(n, 1.f, ch, patch); play(*e, 3, true);
    for (auto &s : e->set.side) s.inputOpen = false;
    const auto r = play(*e, 8, false);
    int alive = 0; bool fine = true; for (int s = 0; s < n; s++) { alive += rms(r.o[2 + s], r.o[0].size() / 2) > 0.005; for (float v : r.o[2 + s]) fine = fine && std::isfinite(v) && std::fabs(v) <= 1.f; }
    CHECK(fine, "bad samples"); CHECK(alive >= (n + 1) / 2, "%d loops, patch %d, character %.1f: only %d still sound", n, patch, ch, alive);
  }
  // every kind of connection 1 > 2 changes loop 2 and leaves loop 1 alone
  static const char *nm[] = {"off", "auto", "tone", "pitch", "level", "time", "feed"};
  for (int k = 0; k < rfp::LINKS; k++) {
    auto e = many(2, 1.f, 0.5f, rfp::OWN); e->set.matrix[0][1] = (uint8_t)k; const auto r = play(*e, 10, true);
    double d1 = 0, d2 = 0; for (size_t i = 0; i < r.o[0].size(); i++) { d1 = std::max(d1, (double)std::fabs(r.o[2][i] - base.o[2][i])); d2 += std::pow(r.o[3][i] - base.o[3][i], 2); }
    d2 = std::sqrt(d2 / (double)r.o[0].size());
    printf("1 > 2 %-5s: loop 2 differs by %.4f rms (level %.3f)\n", nm[k], d2, rms(r.o[3]));
    // "off" goes through the cross-modulation path with nothing connected: only rounding may differ
    CHECK(d1 < 0.02, "loop 1 changed by %g", d1); CHECK(k == rfp::OFF ? d2 < 1e-3 : d2 > 0.01, "%s %g", nm[k], d2);
  }
  {   // changing the number of loops while it plays: no clicks louder than the music, no leftovers
    auto e = many(2, 0.6f, 0.4f, rfp::RING);
    for (int n : {8, 3, 5, 2, 8}) { e->set.loops = n; rfp::fillPatch(e->set.matrix, rfp::RING, n); const auto r = play(*e, 2, true); for (int s = n; s < 8; s++) CHECK(rms(r.o[2 + s], r.o[0].size() / 2) == 0, "loop %d still there", s + 1); }
  }
  for (float ch : {0.f, 1.f}) {   // how the ring moves: level of each loop every 2 s
    auto e = many(4, 1.f, ch, rfp::RING); play(*e, 5, true); for (auto &s : e->set.side) s.inputOpen = false; const auto r = play(*e, 40, false);
    printf("ring of 4, character %.0f\n", ch);
    for (int s = 0; s < 4; s++) { for (int t = 0; t < 20; t++) printf(" %.2f", rms(r.o[2 + s], (size_t)t * 88200, (size_t)(t + 1) * 88200)); printf("\n"); }
  }
  { auto e = many(8, 1.f, 0.7f, rfp::ALL); const auto t0 = std::chrono::steady_clock::now(); play(*e, 20, true);
    printf("8 loops, all connected: %.1f %% of one core\n", 5 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); }
}

// ------------------------------------------------------------------ a new delay time without a new pitch
static void fade() {
  // a 440 Hz tone goes round one loop without ring mod or reverb; the delay time is moved, then the pitch is counted
  auto go = [](bool fade, bool cross) {
    auto e = many(2, cross ? 0.8f : 0.f, 0.3f, rfp::RING); e->set.mix = 1; e->set.gain = 0; e->set.feed = 0.8f; e->set.fade = fade;
    for (auto &s : e->set.side) { s.ring = 0; s.reverb = 0; s.delaySteps = 8; } if (cross) { e->set.matrix[0][1] = e->set.matrix[1][0] = rfp::TIME; e->set.tune.bend = 0.2f; }
    e->set.gain = 0.35f; double lo = 1e9, hi = 0, jump = 0; std::vector<float> all; float *p[rfp::Engine::kMaxOuts]; std::vector<std::vector<float>> o(rfp::Engine::kMaxOuts, std::vector<float>(64)); std::vector<float> x(64); double ph = 0;
    for (size_t c = 0; c < o.size(); c++) p[c] = o[c].data();
    for (int b = 0; b < 44100 * 8 / 64; b++) { if (b > 44100 * 3 / 64 && b % 200 == 0) e->set.side[0].delaySteps = 8 + b / 200 % 5; const float g = cross ? 0.5f + 0.5f * (float)std::sin(b * 0.01) : 1.f; for (auto &v : x) { v = 0.4f * g * (float)std::sin(ph); ph += 6.283185307 * 440 / 44100; } e->process(x.data(), x.data(), p, 64); all.insert(all.end(), o[2].begin(), o[2].end()); }
    double last = 0; std::vector<double> hz; for (size_t i = 44100 * 3 + 1; i < all.size(); i++) { jump = std::max(jump, (double)std::fabs(all[i] - all[i - 1])); if (all[i - 1] <= 0 && all[i] > 0) { const double at = (double)i - all[i] / (all[i] - all[i - 1]); if (last > 0) hz.push_back(44100 / (at - last)); last = at; } }
    int off = 0; for (size_t i = 0; i + 8 < hz.size(); i += 8) { double m = 0; for (size_t k = 0; k < 8; k++) m += hz[i + k] / 8; lo = std::min(lo, m); hi = std::max(hi, m); off += std::fabs(m - 440) > 6; } return std::array<double, 4>{lo, hi, 800.0 * off / (double)hz.size(), jump}; };
  const auto tape = go(false, false), faded = go(true, false), pins = go(true, true), pinsTape = go(false, true);
  printf("new delay time, 440 Hz goes in: tape %.0f to %.0f Hz, off pitch %.0f %% of the time; fade off pitch %.0f %%, largest step %.3f; with time pins %.0f %% (tape %.0f %%)\n", tape[0], tape[1], tape[2], faded[2], faded[3], pins[2], pinsTape[2]);
  CHECK(tape[2] > 20, "tape does not bend"); CHECK(faded[2] < 8, "fade bends %g", faded[2]); CHECK(faded[3] < 0.12, "clicks %g", faded[3]); CHECK(pins[2] < 0.5 * pinsTape[2], "time pins bend %g", pins[2]);
}
// ------------------------------------------------------------------ restless
static void restless() {
  auto go = [](float r, double sec, bool pins) {   // a sound for 5 seconds, then nothing: what do the loops make of it?
    auto e = many(3, pins ? 0.5f : 0.f, 0.3f, rfp::RING); e->set.mix = 1; e->set.gain = 0.6f; e->set.restless = r; e->set.side[0].delaySteps = 4;
    Run a = play(*e, 5, true), b = play(*e, sec, false); return std::tuple{std::move(b), e->moves(), std::move(e)}; };
  // how far the pitch content of ten seconds is from the ten before: crude, counts sign changes and level
  auto change = [](const std::vector<float> &v) { double sum = 0, was = 0; int n = 0; for (size_t i = v.size() / 3; i + 220500 <= v.size(); i += 220500) { int z = 0; for (size_t k = i + 1; k < i + 220500; k++) z += (v[k] > 0) != (v[k - 1] > 0); const double p = std::log2(z + 1.0); if (n++) sum += std::fabs(p - was); was = p; } return sum / (n - 1); };
  std::vector<std::thread> t; double moved[3] = {}, level[3] = {}; int moves[3] = {}; bool fine[3] = {};
  for (int i = 0; i < 3; i++) t.emplace_back([&, i] { auto [r, m, e] = go(0.5f * (float)i, 90, false); moved[i] = change(r.o[2]); level[i] = rms(r.o[2], r.o[2].size() / 2); moves[i] = m; fine[i] = true; for (auto &o : r.o) for (float x : o) fine[i] = fine[i] && std::isfinite(x) && std::fabs(x) <= 1.f; });
  for (auto &x : t) x.join();
  for (int i = 0; i < 3; i++) { printf("restless %.1f: %d moves, change %.4f, level %.3f\n", 0.5 * i, moves[i], moved[i], level[i]); CHECK(fine[i], "bad samples"); CHECK(level[i] > 0.003, "died out %g", level[i]); }
  CHECK(moves[0] == 0, "moves at zero"); CHECK(moves[1] > 2 && moves[2] > moves[1], "%d %d", moves[1], moves[2]); CHECK(moved[1] > 2 * moved[0] && moved[2] > 2 * moved[0], "no livelier");
  { // turned back to zero it does as it is told again: the set delay time, the set ring and reverb
    auto e = many(2, 0.f, 0.3f, rfp::RING); e->set.restless = 1; play(*e, 20, true); e->set.restless = 0; play(*e, 12, true);
    const float want = 8 * 60 / e->set.bpm / 8; CHECK(std::fabs(e->meters[0].delaySeconds.load() - want) < 1e-4, "%g %g", e->meters[0].delaySeconds.load(), want); const int m = e->moves(); play(*e, 20, false); CHECK(e->moves() == m, "still moving"); }
}
// ------------------------------------------------------------------ the Blippoo
static void blippoo() {
  const int B = rfp::Engine::kBlipOut;
  { // off, or on with no pins and not moving any: the loops don't notice, and it stays on its own outputs
    const auto base = play(*many(4, 0.7f, 0.5f, rfp::RING), 8, true);
    CHECK(rms(base.o[B]) == 0 && rms(base.o[B + 1]) == 0, "off is silent");
    auto e = many(4, 0.7f, 0.5f, rfp::RING); e->set.blip.on = true; const auto r = play(*e, 8, true);
    for (int c = 0; c < B; c++) CHECK(r.o[c] == base.o[c], "output %d changed", c);
    CHECK(rms(r.o[B]) > 0.002 && rms(r.o[B + 1]) > 0.002, "%g", rms(r.o[B])); }
  { // every corner stays finite and in range, and starts and ends without leaving anything
    for (int i = 0; i < 256; i++) { auto e = std::make_unique<rfp::Blippoo>(); rfp::BlippooSettings q; q.on = true; float *v[] = {&q.rate1, &q.rate2, &q.chaos, &q.lock, &q.body, &q.pitch, &q.pins, &q.level}; q.gate = (float)(i >> 2 & 1); q.scale = i % rfp::kScaleCount; q.root = i % 12;
      for (int b = 0; b < 8; b++) *v[b] = i >> b & 1 ? 1.f : 0.f;
      rfp::BlippooEar ear; ear.bits = 3; ear.pitch = 9; ear.rate = 9; ear.sound = i & 1 ? 1.f : -1.f; float l, r; bool fine = true;
      for (int n = 0; n < 44100; n++) { e->run(q, ear, l, r); fine = fine && std::isfinite(l) && std::isfinite(r) && std::fabs(l) <= 1.f && std::fabs(r) <= 1.f; }
      CHECK(fine, "corner %d", i); } }
  auto alone = [](rfp::BlippooSettings q, double sec) { rfp::Blippoo b; q.on = true; std::vector<float> v; std::vector<uint32_t> bits; float l, r;
    for (int n = 0; n < (int)(sec * 44100); n++) { b.run(q, {}, l, r); v.push_back(l + r); const uint32_t x = b.bits1() << 8 | b.bits2(); if (bits.empty() || bits.back() != x) bits.push_back(x); } return std::pair{v, bits}; };
  { // clicks are short, the Blippoo end is not: share of 5 ms windows that are quiet
    rfp::BlippooSettings q; auto quiet = [&](float body) { q.body = body; auto v = alone(q, 20).first; float top = 0; for (float x : v) top = std::max(top, std::fabs(x)); int n = 0, all = 0;
      for (size_t i = 44100; i + 220 < v.size(); i += 220, all++) { float m = 0; for (size_t k = 0; k < 220; k++) m = std::max(m, std::fabs(v[i + k])); n += m < 0.03f * top; } return (double)n / all; };
    const double a = quiet(0), b = quiet(0.2f), c = quiet(1); printf("quiet between sounds: body 0 %.2f, 0.2 %.2f, 1 %.2f\n", a, b, c); CHECK(a > 0.6 && b > 0.6 && c < 0.6, "%g %g %g", a, b, c); }
  { // the lock: open = many different patterns; shut = the same few for ever
    rfp::BlippooSettings q; for (float rate : {0.36f, 0.45f, 0.55f}) { q.rate1 = rate; q.rate2 = rate + 0.021f; auto kinds = [&](float lock) { q.lock = lock; auto b = alone(q, 30).second; std::sort(b.begin(), b.end()); return (int)(std::unique(b.begin(), b.end()) - b.begin()); };
    const int open = kinds(0), half = kinds(0.7f), shut = kinds(1); printf("patterns: open %d, half %d, locked %d\n", open, half, shut); CHECK(open > 150 && half > 64 && shut <= 64, "%d %d %d", open, half, shut); } }
  { // its pins: each kind changes loop 2 only, with cross at zero
    const auto base = play(*many(2, 0.f, 0.5f, rfp::RING), 8, true);
    for (int k = 1; k < rfp::LINKS; k++) { auto e = many(2, 0.f, 0.5f, rfp::RING); e->set.blip.on = true; e->set.blip.level = 1; e->set.fromBlip[1] = (uint8_t)k; const auto r = play(*e, 8, true);
      double d1 = 0, d2 = 0; for (size_t i = 0; i < r.o[0].size(); i++) { d1 = std::max(d1, (double)std::fabs(r.o[2][i] - base.o[2][i])); d2 += std::pow(r.o[3][i] - base.o[3][i], 2); }
      d2 = std::sqrt(d2 / (double)r.o[0].size()); printf("blippoo > 2, kind %d: %.4f\n", k, d2); CHECK(d1 < 0.02, "loop 1 %g", d1); CHECK(d2 > 0.005, "kind %d %g", k, d2); } }
  { // the loops act on it, every kind
    auto of = [&](int k) { auto e = many(2, 0.f, 0.5f, rfp::RING); e->set.blip.on = true; e->set.blip.rate1 = 0.45f; e->set.blip.rate2 = 0.5f; e->set.toBlip[0] = (uint8_t)k; return play(*e, 10, true); };
    const auto base = of(0); for (int k = 1; k < rfp::LINKS; k++) { const auto r = of(k); double d = 0; for (size_t i = 0; i < r.o[B].size(); i++) d += std::pow(r.o[B][i] - base.o[B][i], 2); d = std::sqrt(d / (double)r.o[B].size());
      printf("1 > blippoo, kind %d: %.4f (level %.4f, was %.4f)\n", k, d, rms(r.o[B]), rms(base.o[B])); CHECK(d > 0.001, "kind %d", k); CHECK(r.o[2] == base.o[2], "loop 1 changed"); if (k == rfp::LEVEL) CHECK(rms(r.o[B]) < 0.8 * rms(base.o[B]), "hush"); } }
  { // it moves the pins: half way = in and out where they are, full = also elsewhere, never onto itself
    for (float hand : {0.f, 0.5f, 1.f}) { auto e = many(4, 0.8f, 0.5f, rfp::RING); e->set.blip.on = true; e->set.blip.rate1 = 0.5f; e->set.blip.rate2 = 0.55f; e->set.blip.level = 0; e->set.blip.pins = hand;
      int in = 0, elsewhere = 0, self = 0, seen = 0; for (int i = 0; i < 400; i++) { play(*e, 0.02, true); for (int a = 0; a < 4; a++) for (int b = 0; b < 4; b++) { const bool on = e->pinsNow()[(size_t)a][(size_t)b] != rfp::OFF && e->amountsNow()[(size_t)a][(size_t)b] > 0.01f; if (!on) continue; seen++; if (a == b) self++; else if (b == (a + 1) % 4) in++; else elsewhere++; } }
      printf("pins %.1f: in place %d, elsewhere %d of 1600\n", hand, in, elsewhere); CHECK(self == 0, "itself"); CHECK(hand > 0 ? in < 1400 && in > 50 : in == 1600, "%d", in); CHECK(hand == 1.f ? elsewhere > 100 : elsewhere == 0, "%d", elsewhere); } }
  { // the limiter: never over, never a corner, and untouched when nothing is loud
    rfp::Limiter quiet, busy, hot; bool same = true; float top = 0; uint32_t d = 7; double e = 0, w = 0; std::vector<float> y;
    for (int i = 0; i < 44100 * 6; i++) { d = d * 1664525u + 1013904223u; const float n = (float)(d >> 8) / 16777216.f * 2 - 1;
      float l = 0.9f * n, r = -l; quiet.run(l, r); static float was[64]; same = same && l == was[i & 63]; was[i & 63] = 0.9f * n;
      l = n * (i / 3000 % 3 == 0 ? 9.f : 0.4f); r = (d & 4095) == 0 ? 20.f : 0.f; busy.run(l, r); top = std::max({top, std::fabs(l), std::fabs(r)});
      l = r = 2.f * (float)std::sin(6.283185307 * 220 * i / 44100.0); hot.run(l, r); if (i > 44100) y.push_back(l); }
    double c = 0, s = 0; for (size_t i = 0; i < y.size(); i++) { const double p = 6.283185307 * 220 * (double)i / 44100; c += y[i] * std::cos(p); s += y[i] * std::sin(p); e += y[i] * y[i]; }
    c *= 2.0 / (double)y.size(); s *= 2.0 / (double)y.size(); for (size_t i = 0; i < y.size(); i++) { const double p = 6.283185307 * 220 * (double)i / 44100, q = y[i] - c * std::cos(p) - s * std::sin(p); w += q * q; }
    printf("limiter: top %.3f, a sine twice too loud comes out with %.2f %% distortion\n", top, 100 * std::sqrt(w / e)); CHECK(same, "touches quiet sound"); CHECK(top < 0.95f, "%g", top); CHECK(std::sqrt(w / e) < 0.01, "bends the wave"); }
  { // scales: always the nearest note, within a cent, in every octave and key
    double off = 0; bool nearest = true;
    for (int s = 1; s < rfp::kScaleCount; s++) for (int root = 0; root < 12; root += 5) for (double hz = 90; hz < 9000; hz *= 1.0137) {
      const double got = 1200 * std::log2(rfp::toScale((float)hz, s, root) / (261.63 * std::pow(2.0, root / 12.0))), want = 1200 * std::log2(hz / (261.63 * std::pow(2.0, root / 12.0)));
      double miss = 1e9, best = 1e9; for (int o = -4; o < 7; o++) for (int i = 0; i < rfp::kScales[s].n; i++) { const double c = 1200.0 * o + rfp::kScales[s].cents[i]; miss = std::min(miss, std::fabs(got - c)); best = std::min(best, std::fabs(want - c)); }
      off = std::max(off, miss); nearest = nearest && std::fabs(got - want) < best + 1; }
    printf("scales: at most %.2f cents off\n", off); CHECK(off < 1, "%g", off); CHECK(nearest, "not the nearest note"); CHECK(rfp::toScale(777.f, 0, 3) == 777.f, "free is not free"); }
  { // the gate: a slow click leaves a note that dies away, longer when turned up, dark at the end, and in tune
    auto note = [&](float gate, int scale) { rfp::BlippooSettings q; q.rate1 = 0.21f; q.rate2 = 0.0f; q.chaos = 0; q.gate = gate; q.pitch = 0.3f; q.level = 1; q.scale = scale; q.root = 2; return alone(q, 12).first; };
    auto loud = [](const std::vector<float> &v, float share) { float top = 0; for (size_t i = 44100; i < v.size(); i++) top = std::max(top, std::fabs(v[i])); int n = 0; for (size_t i = 44100; i + 441 < v.size(); i += 441) { float m = 0; for (size_t k = i; k < i + 441; k++) m = std::max(m, std::fabs(v[k])); n += m > share * top; } return n; };
    const int none = loud(note(0, 0), 0.1f), pluck = loud(note(0.15f, 0), 0.1f), drop = loud(note(0.5f, 0), 0.1f), lng = loud(note(0.95f, 0), 0.1f);
    printf("gate, 10 ms windows that sound: off %d, %d, %d, %d; rms %.3f %.3f %.3f\n", none, pluck, drop, lng, rms(note(0, 0)), rms(note(0.15f, 0)), rms(note(0.5f, 0))); CHECK(pluck > none && drop > pluck && lng > drop, "length");
    { float top = 0; double lo = 9, hi = 0; for (float gate : {0.2f, 0.5f, 0.8f, 1.f}) { rfp::BlippooSettings q; q.gate = gate; q.pitch = 0.35f; const auto x = alone(q, 12).first; const double r2 = rms(x); lo = std::min(lo, r2); hi = std::max(hi, r2);
        q.level = 1; q.rate1 = 0.6f; q.rate2 = 0.65f; for (float z : alone(q, 6).first) top = std::max(top, std::fabs(z)); }
      printf("short to long: rms %.3f to %.3f; flat out %.3f a side\n", lo, hi, top / 2); CHECK(hi < 2.2 * lo, "long notes much louder: %g %g", lo, hi); CHECK(top / 2 < 0.95, "%g", top / 2); }
    const auto v = note(0.7f, 4); size_t at = 44100; float top = 0; for (size_t i = 44100; i < 44100 * 8; i++) if (std::fabs(v[i]) > top) { top = std::fabs(v[i]); at = i; }
    auto buzz = [&](size_t a) { double d = 0, s = 0; for (size_t i = a; i < a + 2048; i++) { d += (v[i + 1] - v[i]) * (v[i + 1] - v[i]); s += v[i] * v[i]; } return std::sqrt(d / s); };
    printf("brightness at the strike %.3f, 200 ms later %.3f\n", buzz(at), buzz(at + 8820)); CHECK(buzz(at + 8820) < 0.9 * buzz(at), "does not get darker");
    const double hz = rfp::toScale(120.f * rf::pow2f(1.8f), 4, 2); double best = -1, lag = 0; const size_t a = at + 4410;   // the tone's period, from the best match
    auto same = [&](double p) { double s = 0; for (int i = 0; i < 6000; i++) { const double x = (double)(a + (size_t)i) + p; const size_t k = (size_t)x; s += v[a + (size_t)i] * (v[k] + (x - (double)k) * (v[k + 1] - v[k])); } return s; };
    for (double p = 44100 / hz * 0.9; p < 44100 / hz * 1.1; p += 0.02) if (same(p) > best) { best = same(p); lag = p; }
    printf("tone %.2f Hz, wanted %.2f\n", 44100 / lag, hz); CHECK(std::fabs(1200 * std::log2(44100 / lag / hz)) < 6, "out of tune"); }
  { auto e = many(8, 1.f, 0.7f, rfp::ALL); e->set.blip.on = true; e->set.blip.gate = 0.6f; e->set.blip.scale = 14; e->set.blip.body = 1; e->set.blip.pins = 1; e->set.fromBlip.fill(rfp::FEED); e->set.toBlip.fill(rfp::AUTO); const auto t0 = std::chrono::steady_clock::now(); const auto r = play(*e, 20, true);
    printf("8 loops and the Blippoo, everything on: %.1f %% of one core\n", 5 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count()); bool fine = true; for (auto &o : r.o) for (float v : o) fine = fine && std::isfinite(v) && std::fabs(v) <= 1.f; CHECK(fine, "bad samples"); }
}

int main() {
  sameAsWingie(); rates(); tempo(); robust(); loops(); fade(); restless(); blippoo();
  printf("%d/%d checks passed\n", ok, ok + bad);
  return bad ? 1 : 0;
}
