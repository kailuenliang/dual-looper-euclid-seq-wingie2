// Settings for the looper.  Change these, rebuild the emulator / firmware.
#pragma once

// How loop audio is stored.  The Wingie2 has no PSRAM, so all loop audio lives
// in ~200 KB of internal RAM shared by both channels.  Pick your trade-off:
//   MULAW 1, DECIMATION 2  ->  ~4.5 s per channel, lo-fi (8-bit, 11 kHz bandwidth)   [default]
//   MULAW 1, DECIMATION 1  ->  ~2.2 s per channel, 8-bit, full bandwidth
//   MULAW 0, DECIMATION 2  ->  ~2.2 s per channel, 16-bit, 11 kHz bandwidth
//   MULAW 0, DECIMATION 1  ->  ~1.1 s per channel, CD quality
#ifndef LOOPER_STORE_MULAW
#define LOOPER_STORE_MULAW 1
#endif
#ifndef LOOPER_DECIMATION
#define LOOPER_DECIMATION 2
#endif

// Hold a Mode button this long to clear that channel's loop.
#define LOOPER_CLEAR_HOLD_MS 1000
// Fade applied at the loop seam and when starting/stopping playback.
#define LOOPER_SEAM_FADE_MS 3.0f
#define LOOPER_PLAY_FADE_MS 8.0f
