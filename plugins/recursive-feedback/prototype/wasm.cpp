// The plugin's engine for the browser prototype.  The page writes every setting into one array of
// floats (rf_params), calls rf_apply(), then rf_tick() for each block of 64 samples.
#include "../source/Engine.h"
#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

alignas(16) static unsigned char g_heap[6 * 1024 * 1024];
static size_t g_used = 0;
extern "C" void *rf_alloc(size_t n) {
  n = (n + 15) & ~(size_t)15;
  if (g_used + n > sizeof g_heap) __builtin_trap();
  void *p = g_heap + g_used; g_used += n; return p;
}
inline void *operator new(size_t, void *p) noexcept { return p; }

alignas(16) static unsigned char g_storage[sizeof(rfp::Engine)];
static rfp::Engine *g_e = nullptr;
static constexpr int kShared = 16, kSide = 10, kN = rfp::kMaxLoops, kMeters = 7;
static float g_params[kShared + kN * kSide + 2 * kN * kN], g_meters[kN * kMeters];
static float g_in[2][w2::kBlock], g_out[rfp::Engine::kMaxOuts][w2::kBlock];

EXPORT(rf_init) void rf_init() { g_e = new (g_storage) rfp::Engine(); }
EXPORT(rf_params) float *rf_params() { return g_params; }
EXPORT(rf_in) float *rf_in(int c) { return g_in[c & 1]; }
EXPORT(rf_out) float *rf_out(int c) { return g_out[c]; }                 // 0, 1 = main; 2 .. 9 = loops
EXPORT(rf_clear) void rf_clear(int s) { g_e->clear(s & 7); }
EXPORT(rf_retune) void rf_retune(int s) { g_e->retune(s & 7); }
EXPORT(rf_apply) void rf_apply() {
  const float *p = g_params; auto &e = g_e->set;
  e.mix = p[0]; e.gain = p[1]; e.feed = p[2]; e.mono = p[3] > 0.5f; e.bpm = p[4]; e.loops = (int)p[5];
  e.cross = p[6]; e.character = p[7]; e.outputs = rfp::STEREO_MIX;       // the loops by themselves are always there too
  e.tune.push = p[8]; e.tune.drift = p[9]; e.tune.fm = p[10]; e.tune.bend = p[11]; e.tune.feed = p[12]; e.tune.tire = p[13];
  p += kShared;
  for (int s = 0; s < kN; s++, p += kSide) {
    auto &d = e.side[s];
    d.on = p[0] > 0.5f; d.inputOpen = p[1] > 0.5f; d.note = (int)p[2]; d.octave = (int)p[3]; d.delaySteps = (int)p[4];
    d.ring = p[5]; d.reverb = p[6]; d.comp = (int)p[7]; d.overtone = (int)p[8]; d.glide = (int)p[9];
  }
  for (int a = 0; a < kN; a++) for (int b = 0; b < kN; b++) e.matrix[(size_t)a][(size_t)b] = (uint8_t)*p++;
  for (int a = 0; a < kN; a++) for (int b = 0; b < kN; b++) e.amount[(size_t)a][(size_t)b] = *p++;
}
EXPORT(rf_tick) void rf_tick() {
  float *o[rfp::Engine::kMaxOuts]; for (int c = 0; c < rfp::Engine::kMaxOuts; c++) o[c] = g_out[c];
  g_e->tick(g_in[0], g_in[1], o, rfp::Engine::kMaxOuts);
}
EXPORT(rf_meters) float *rf_meters() {
  for (int s = 0; s < kN; s++) {
    const auto &m = g_e->meters[s]; float *q = g_meters + s * kMeters;
    q[0] = m.hz; q[1] = m.filterHz; q[2] = m.comp; q[3] = m.delaySeconds; q[4] = m.clamped ? 1.f : 0.f;
    q[5] = (float)m.trace.pass.load(); q[6] = (float)m.trace.bin.load();
  }
  return g_meters;
}
EXPORT(rf_trace) float *rf_trace(int s) { return (float *)g_e->meters[s & 7].trace.level.data(); }

extern "C" {
void *memcpy(void *d, const void *s, size_t n) { auto *a = (uint8_t *)d; auto *b = (const uint8_t *)s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { auto *a = (uint8_t *)d; while (n--) *a++ = (uint8_t)c; return d; }
}
