// WebAssembly entry points for the browser emulator.  The emulator's audio
// worklet calls w2_tick() once per 64-sample block, the same rhythm as the
// device: one control() pass, then one process() block.
#include "../apps/app_select.h"

#define EXPORT(name) extern "C" __attribute__((export_name(#name)))

static const int kPoolMax = 4 * 1024 * 1024;   // emulator can pretend to have up to 4 MB
alignas(16) static uint8_t g_pool[kPoolMax];
alignas(16) static uint8_t g_appStorage[sizeof(W2App)];
static W2App *g_app = nullptr;
static w2::ChunkPool g_chunks;
static w2::Panel g_panel;
static w2::Leds g_leds;
static float g_in[2][w2::kBlock], g_out[2][w2::kBlock];
static char g_text[2][160];
static float g_progress[2];

inline void *operator new(size_t, void *p) noexcept { return p; }

// poolBytes: how much RAM the app may use for buffers (the real Wingie2 has ~200 KB).
EXPORT(w2_init) int w2_init(int poolBytes) {
  if (poolBytes > kPoolMax) poolBytes = kPoolMax;
  for (int i = 0; i < (int)sizeof g_appStorage; i++) g_appStorage[i] = 0;
  g_app = new (g_appStorage) W2App();
  g_chunks = w2::ChunkPool();
  for (int off = 0; off + w2::kChunkBytes <= poolBytes; off += w2::kChunkBytes) {
    for (int i = 0; i < w2::kChunkBytes; i++) g_pool[off + i] = 0;
    g_chunks.add(g_pool + off);
  }
  g_panel = w2::Panel();
  g_panel.fader[0] = 0.5f; g_panel.fader[1] = 1.f; g_panel.fader[2] = 0.5f;
  g_app->init((float)w2::kSampleRate, g_chunks);
  return g_chunks.count;
}
EXPORT(w2_set_key) void w2_set_key(int side, int k, int down) { g_panel.key[side & 1][k % 12] = down; }
EXPORT(w2_set_mode) void w2_set_mode(int side, int down) { g_panel.mode[side & 1] = down; }
EXPORT(w2_set_oct) void w2_set_oct(int side, int v) { g_panel.oct[side & 1] = (int8_t)v; }
EXPORT(w2_set_fader) void w2_set_fader(int i, float v) { if (i >= 0 && i < 3) g_panel.fader[i] = v; }
EXPORT(w2_set_line) void w2_set_line(int v) { g_panel.lineIn = v; }
EXPORT(w2_in_ptr) float *w2_in_ptr(int side) { return g_in[side & 1]; }
EXPORT(w2_out_ptr) float *w2_out_ptr(int side) { return g_out[side & 1]; }
EXPORT(w2_block) int w2_block() { return w2::kBlock; }

EXPORT(w2_tick) void w2_tick(int ms) {
  g_panel.ms = (uint32_t)ms;
  g_app->control(g_panel, g_leds);
  g_app->process(g_in[0], g_in[1], g_out[0], g_out[1], w2::kBlock);
}
EXPORT(w2_led) int w2_led(int side) { return g_leds.color[side & 1]; }
EXPORT(w2_status) const char *w2_status(int side) {
  w2::Text t(g_text[side & 1], sizeof g_text[0]);
  g_app->status(side & 1, t, g_progress[side & 1]);
  return g_text[side & 1];
}
EXPORT(w2_progress) float w2_progress(int side) { return g_progress[side & 1]; }
EXPORT(w2_app_name) const char *w2_app_name() { return W2App::name(); }
EXPORT(w2_key_label) const char *w2_key_label(int k) { return W2App::keyLabel(k); }
EXPORT(w2_shift_label) const char *w2_shift_label(int k) { return W2App::shiftLabel(k); }
EXPORT(w2_fader_label) const char *w2_fader_label(int i) { return W2App::faderLabel(i); }
EXPORT(w2_oct_label) const char *w2_oct_label(int pos) { return W2App::octLabel(pos); }
EXPORT(w2_mode_label) const char *w2_mode_label() { return W2App::modeLabel(); }
EXPORT(w2_both_mode_label) const char *w2_both_mode_label() { return W2App::bothModeLabel(); }
EXPORT(w2_alt_count) int w2_alt_count() { return W2App::altCount(); }
EXPORT(w2_alt_name) const char *w2_alt_name(int a) { return W2App::altName(a); }
EXPORT(w2_alt_label) const char *w2_alt_label(int a, int k) { return W2App::altLabel(a, k); }
EXPORT(w2_alt_shift_label) const char *w2_alt_shift_label(int a, int k) { return W2App::altShiftLabel(a, k); }
EXPORT(w2_alt_fader_label) const char *w2_alt_fader_label(int a, int i) { return W2App::altFaderLabel(a, i); }
EXPORT(w2_alt_mode_label) const char *w2_alt_mode_label(int a) { return W2App::altModeLabel(a); }
EXPORT(w2_help) const char *w2_help() { return W2App::help(); }
EXPORT(w2_alt_active) int w2_alt_active() { return g_app ? g_app->altActive() : 0; }
static char g_global[200];
EXPORT(w2_global_status) const char *w2_global_status() {
  w2::Text t(g_global, sizeof g_global);
  g_app->globalStatus(t);
  return g_global;
}

// Freestanding builds (plain clang, no libc) need these.
#ifdef W2_FREESTANDING
extern "C" {
void *memcpy(void *d, const void *s, size_t n) { auto *a = (uint8_t *)d; auto *b = (const uint8_t *)s; while (n--) *a++ = *b++; return d; }
void *memset(void *d, int c, size_t n) { auto *a = (uint8_t *)d; while (n--) *a++ = (uint8_t)c; return d; }
void *memmove(void *d, const void *s, size_t n) {
  auto *a = (uint8_t *)d; auto *b = (const uint8_t *)s;
  if (a < b) while (n--) *a++ = *b++; else { a += n; b += n; while (n--) *--a = *--b; }
  return d;
}
}
#endif
