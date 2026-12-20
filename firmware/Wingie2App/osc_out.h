// osc_out.h — OSC messages over the USB serial port, SLIP framed (OSC 1.1 serial style).
//
// Every packet is one OSC message between two 0xC0 bytes, so the Mac side can tell it apart
// from the console's text lines.  tools/wingie_osc_bridge.py turns them into UDP OSC for
// TouchDesigner (or anything else that speaks OSC).
#pragma once
#include <stdint.h>
#include <string.h>

struct OscOut {
  uint8_t pkt[200];
  int n = 0;
  bool ok = true;
  OscOut &begin(const char *addr, const char *tags) { n = 0; ok = true; str(addr); str(tags); return *this; }
  OscOut &str(const char *s) {
    int l = (int)strlen(s);
    if (n + l + 4 > (int)sizeof pkt) { ok = false; return *this; }
    memcpy(pkt + n, s, l); n += l;
    do pkt[n++] = 0; while (n & 3);
    return *this;
  }
  OscOut &i(int32_t v) {
    if (n + 4 > (int)sizeof pkt) { ok = false; return *this; }
    uint32_t u = (uint32_t)v;
    pkt[n++] = u >> 24; pkt[n++] = u >> 16; pkt[n++] = u >> 8; pkt[n++] = u;
    return *this;
  }
  OscOut &f(float v) { uint32_t u; memcpy(&u, &v, 4); return i((int32_t)u); }
  // SLIP-encode into `out` (at least 2 * n + 2 bytes); returns the length
  int slip(uint8_t *out) const {
    int m = 0;
    out[m++] = 0xC0;
    for (int k = 0; k < n; k++) {
      uint8_t b = pkt[k];
      if (b == 0xC0) { out[m++] = 0xDB; out[m++] = 0xDC; }
      else if (b == 0xDB) { out[m++] = 0xDB; out[m++] = 0xDD; }
      else out[m++] = b;
    }
    out[m++] = 0xC0;
    return m;
  }
};
