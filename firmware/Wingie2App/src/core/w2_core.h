// w2_core.h — the contract between a Wingie2 "app" and the platform it runs on.
//
// The same app code runs in three places:
//   1. on the Wingie2 (firmware/…/*.ino is the hardware layer)
//   2. in the browser emulator (emulator/wasm_main.cpp, compiled to WebAssembly)
//   3. in host tests (tests/*.cpp, plain g++)
//
// Rules for app code so it stays portable:
//   - include only <stdint.h>/<stddef.h> and headers in core/ (no libc: the
//     WebAssembly build is freestanding — use the helpers below for maths/text)
//   - no heap allocation; ask the ChunkPool for big buffers in init()
//   - control() runs on the control core (~every 2 ms), process() on the
//     audio core (64-sample blocks at 44.1 kHz).  They run CONCURRENTLY on the
//     device, so pass data between them with CommandQueue / Shared<T> only.
//
// An app is any class with these members (no virtual base, zero overhead):
//   void init(float sampleRate, w2::ChunkPool &pool);
//   void control(const w2::Panel &panel, w2::Leds &leds);
//   void process(const float *inL, const float *inR, float *outL, float *outR, int n);
//   void status(int side, w2::Text &text, float &progress);   // per-side line, serial + emulator
//   void globalStatus(w2::Text &text);                         // one shared line
//   static const char *name();
//   static const char *keyLabel(int key);     // what a key does (shown in the emulator)
//   static const char *shiftLabel(int key);   // what it does while Mode is held
//   static const char *faderLabel(int fader);
//   static const char *octLabel(int position);   // -1, 0, +1
//   static const char *modeLabel();               // what the Mode buttons do
//   static const char *bothModeLabel();           // what holding both Mode buttons does ("" = nothing)
//   Alternate modes (1..altCount(), 0 = the normal mode), for the emulator's labels:
//   static int altCount();
//   static const char *altName(int alt);                 // banner text
//   static const char *altLabel(int alt, int key);       // key labels in that mode
//   static const char *altShiftLabel(int alt, int key);  // Mode + key labels in that mode
//   static const char *altFaderLabel(int alt, int fader);
//   static const char *altModeLabel(int alt);
//   int altActive() const;                               // which mode is on now (control core)
//   void seqState(int side, int &step, int &slice) const; // sequencer step / sounding slice, -1 = none (OSC)
//   static const char *help();                    // one paragraph, shown in the emulator
#pragma once
#include <stdint.h>
#include <stddef.h>

namespace w2 {

static const int kSampleRate = 44100;
static const int kBlock = 64;           // audio block size used on the device
static const int kKeys = 12;            // keys per side, 0 = C … 11 = B

enum Side { LEFT = 0, RIGHT = 1 };
enum Fader { MIX = 0, DECAY = 1, VOLUME = 2 };

// Everything the panel can tell you.  Filled by the platform before each control() call.
struct Panel {
  bool key[2][kKeys];   // true while pressed
  bool mode[2];         // Mode buttons, true while pressed
  int8_t oct[2];        // octave switch: -1, 0, +1
  float fader[3];       // 0..1, see Fader
  bool lineIn;          // source switch: false = mic, true = line
  uint32_t ms;          // milliseconds since boot
};

// The LEDs can only show these four colours.  Red is what an "off" LED looks like.
enum LedColor : uint8_t { LED_RED = 0, LED_PURPLE = 1, LED_YELLOW = 2, LED_WHITE = 3 };
struct Leds { LedColor color[2]; };

// ------------------------------------------------------------------ edge detection
// Turns "is pressed" into pressed/released events and hold time.
struct Button {
  // Real key contacts bounce for a few ms.  The first edge counts at once (no added
  // latency); further changes within kDebounceMs are ignored, so one press = one action.
  static const uint32_t kDebounceMs = 20;
  bool down = false, pressed = false, released = false;
  uint32_t downAt = 0, lastChange = 0;
  bool seen = false;
  void update(bool now, uint32_t ms) {
    pressed = released = false;
    if (now == down) return;
    if (seen && ms - lastChange < kDebounceMs) return;
    seen = true; lastChange = ms;
    pressed = now; released = !now; down = now;
    if (pressed) downAt = ms;
  }
  uint32_t heldMs(uint32_t ms) const { return down ? ms - downAt : 0; }
};

// ------------------------------------------------------------------ memory
// Big buffers come as fixed-size chunks.  The ESP32 heap is fragmented (no
// single block over ~110 KB), so chunks let an app use nearly all free RAM.
static const int kChunkBytes = 8192;
struct ChunkPool {
  static const int kMaxChunks = 512;
  uint8_t *chunk[kMaxChunks];
  int count = 0, taken = 0;
  void add(uint8_t *p) { if (count < kMaxChunks) chunk[count++] = p; }
  int available() const { return count - taken; }
  uint8_t *take() { return taken < count ? chunk[taken++] : nullptr; }
};

// ------------------------------------------------------------------ cross-core plumbing
template <typename T> inline T atomicLoad(const T &v) { return __atomic_load_n(&v, __ATOMIC_ACQUIRE); }
template <typename T> inline void atomicStore(T &v, T x) { __atomic_store_n(&v, x, __ATOMIC_RELEASE); }

// A value written by one core and read by the other (32-bit types only).
template <typename T> struct Shared {
  T v{};
  void set(T x) { atomicStore(v, x); }
  T get() const { return atomicLoad(v); }
};
template <> struct Shared<float> {   // floats travel as their bits
  uint32_t bits = 0;
  void set(float x) { uint32_t b; __builtin_memcpy(&b, &x, 4); atomicStore(bits, b); }
  float get() const { uint32_t b = atomicLoad(bits); float x; __builtin_memcpy(&x, &b, 4); return x; }
};

// Single-producer single-consumer queue of small commands (control -> audio).
struct CommandQueue {
  static const uint32_t N = 32;
  uint8_t q[N];
  uint32_t head = 0, tail = 0;
  bool push(uint8_t c) {
    uint32_t h = atomicLoad(head);
    if (h - atomicLoad(tail) >= N) return false;
    q[h % N] = c;
    atomicStore(head, h + 1);
    return true;
  }
  bool pop(uint8_t &c) {
    uint32_t t = atomicLoad(tail);
    if (t == atomicLoad(head)) return false;
    c = q[t % N];
    atomicStore(tail, t + 1);
    return true;
  }
};

// ------------------------------------------------------------------ maths (libc-free)
inline float clampf(float x, float lo, float hi) { return x < lo ? lo : (x > hi ? hi : x); }
inline float absf(float x) { return __builtin_fabsf(x); }
inline float lerpf(float a, float b, float t) { return a + (b - a) * t; }
// Soft clipper with unity gain near zero (tanh approximation), output in [-1, 1].
inline float softClip(float x) {
  if (x > 3.f) return 1.f;
  if (x < -3.f) return -1.f;
  return x * (27.f + x * x) / (27.f + 9.f * x * x);
}
// One-pole smoothing coefficient for a time constant in ms.
inline float smoothCoef(float ms, float rate) {
  // 1 - exp(-1/(ms*rate/1000)) without libm: good enough for ms >= 0.5
  float n = ms * rate * 0.001f;
  return n <= 1.f ? 1.f : 1.f / (n + 0.5f);
}

// ------------------------------------------------------------------ text (libc-free)
struct Text {
  char *buf; int cap; int len = 0;
  Text(char *b, int c) : buf(b), cap(c) { if (cap > 0) buf[0] = 0; }
  Text &str(const char *s) { while (*s && len < cap - 1) buf[len++] = *s++; buf[len] = 0; return *this; }
  Text &num(int v) {
    char t[12]; int n = 0; bool neg = v < 0; unsigned u = neg ? -(unsigned)v : (unsigned)v;
    do { t[n++] = char('0' + u % 10); u /= 10; } while (u && n < 11);
    if (neg) t[n++] = '-';
    while (n && len < cap - 1) buf[len++] = t[--n];
    buf[len] = 0; return *this;
  }
  Text &fixed(float v, int decimals) {
    if (v < 0) { str("-"); v = -v; }
    int scale = 1; for (int i = 0; i < decimals; i++) scale *= 10;
    int whole = (int)(v * scale + 0.5f);
    num(whole / scale);
    if (decimals) {
      str(".");
      int frac = whole % scale;
      for (int s = scale / 10; s > 0; s /= 10) { char c[2] = {char('0' + (frac / s) % 10), 0}; str(c); }
    }
    return *this;
  }
};

}  // namespace w2
