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
alignas(16) static unsigned char g_joinStorage[sizeof(rfp::Limiter)];   // no global constructors: here they would run before every call
static rfp::Limiter *g_join = nullptr;
static constexpr int kShared = 16, kSide = 10, kN = rfp::kMaxLoops, kMeters = 7;
static constexpr int kBlip = 12 + 4 * kN;
static float g_params[kShared + kN * kSide + 2 * kN * kN + kBlip], g_meters[kN * kMeters], g_pins[3 + 2 * kN * kN];
static float g_in[2][w2::kBlock], g_out[rfp::Engine::kMaxOuts][w2::kBlock];

EXPORT(rf_init) void rf_init() { g_e = new (g_storage) rfp::Engine(); g_join = new (g_joinStorage) rfp::Limiter(); }
EXPORT(rf_params) float *rf_params() { return g_params; }
EXPORT(rf_in) float *rf_in(int c) { return g_in[c & 1]; }
EXPORT(rf_out) float *rf_out(int c) { return g_out[c]; }                 // 0, 1 = main; 2 .. 9 = loops
// The Blippoo joins two of the others, and the sum stays under full scale.
EXPORT(rf_join) void rf_join(int c) {
  for (int i = 0; i < w2::kBlock; i++) for (int k = 0; k < 2; k++) g_out[c + k][i] += g_out[rfp::Engine::kBlipOut + k][i];
  for (int i = 0; i < w2::kBlock; i++) g_join->run(g_out[c][i], g_out[c + 1][i]);
}
EXPORT(rf_clear) void rf_clear(int s) { g_e->clear(s & 7); }
EXPORT(rf_retune) void rf_retune(int s) { g_e->retune(s & 7); }
EXPORT(rf_apply) void rf_apply() {
  const float *p = g_params; auto &e = g_e->set;
  e.mix = p[0]; e.gain = p[1]; e.feed = p[2]; e.mono = p[3] > 0.5f; e.bpm = p[4]; e.loops = (int)p[5];
  e.cross = p[6]; e.character = p[7]; e.outputs = rfp::STEREO_MIX;       // the loops by themselves are always there too
  e.tune.push = p[8]; e.tune.drift = p[9]; e.tune.fm = p[10]; e.tune.bend = p[11]; e.tune.feed = p[12]; e.tune.tire = p[13]; e.restless = p[14]; e.fade = p[15] > 0.5f;
  p += kShared;
  for (int s = 0; s < kN; s++, p += kSide) {
    auto &d = e.side[s];
    d.on = p[0] > 0.5f; d.inputOpen = p[1] > 0.5f; d.note = (int)p[2]; d.octave = (int)p[3]; d.delaySteps = (int)p[4];
    d.ring = p[5]; d.reverb = p[6]; d.comp = (int)p[7]; d.overtone = (int)p[8]; d.glide = (int)p[9];
  }
  for (int a = 0; a < kN; a++) for (int b = 0; b < kN; b++) e.matrix[(size_t)a][(size_t)b] = (uint8_t)*p++;
  for (int a = 0; a < kN; a++) for (int b = 0; b < kN; b++) e.amount[(size_t)a][(size_t)b] = *p++;
  auto &q = e.blip;
  q.on = p[0] > 0.5f; q.rate1 = p[1]; q.rate2 = p[2]; q.chaos = p[3]; q.lock = p[4]; q.body = p[5]; q.pitch = p[6]; q.pins = p[7]; q.level = p[8];
  q.gate = p[9]; q.root = (int)(p[10] * 11.f + 0.5f); q.scale = (int)p[11];
  p += 12;
  for (int s = 0; s < kN; s++) { e.fromBlip[(size_t)s] = (uint8_t)p[s]; e.fromBlipAmount[(size_t)s] = p[kN + s]; e.toBlip[(size_t)s] = (uint8_t)p[2 * kN + s]; e.toBlipAmount[(size_t)s] = p[3 * kN + s]; }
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
// The Blippoo's sixteen bits, its level, and the pins as it has moved them: 64 kinds, 64 strengths.
EXPORT(rf_pins) float *rf_pins() {
  float *p = g_pins; const auto &b = g_e->blippoo();
  *p++ = (float)b.bits1(); *p++ = (float)b.bits2(); *p++ = b.env();
  for (int a = 0; a < kN; a++) for (int c = 0; c < kN; c++) { p[a * kN + c] = (float)g_e->pinsNow()[(size_t)a][(size_t)c]; p[kN * kN + a * kN + c] = g_e->amountsNow()[(size_t)a][(size_t)c]; }
  return g_pins;
}
