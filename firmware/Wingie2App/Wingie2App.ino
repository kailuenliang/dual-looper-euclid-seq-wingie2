// Wingie2App — hardware layer for running a w2 app (apps/app_select.h) on the Wingie2.
//
// Everything here is plumbing: codec, I2S audio, key expanders, faders, LEDs,
// MIDI and the serial console.  The musical behaviour lives in the app, which
// is the exact same code the emulator and host tests run.
//
// Pins, codec register values and I2S settings are taken from Meng Qi's stock
// Wingie2 firmware (https://github.com/mengqimusic/Wingie2, GPLv3).  AC101.cpp/.h
// are copied unchanged from that repository.
//
// Build: ESP32 Arduino core 2.0.4, board "ESP32 Dev Module", upload speed 460800.
// Before building, run tools/sync_firmware.sh so src/ holds the current app code.

#include <Arduino.h>
#include <Wire.h>
#include <WiFi.h>
#include <MIDI.h>
#include <Adafruit_AW9523.h>
#include "driver/i2s.h"
#include "driver/i2c.h"
#include "osc_out.h"
#include "soc/io_mux_reg.h"
#include "esp_heap_caps.h"
#include "xtensa/core-macros.h"
#include "AC101.h"

#include "src/apps/app_select.h"

// ------------------------------------------------------------------ pins (from stock firmware)
static const int kLeftOctPin[2] = {6, 5};    // on aw1: down, up
static const int kRightOctPin[2] = {13, 12}; // on aw1
static const int kModePin[2] = {4, 7};       // on aw1
static const int kSourcePin = 14;            // on aw1, low = line
static const int kIntPin[2] = {23, 5};
static const int kRstPin[2] = {22, 19};
static const int kPotPin[3] = {34, 39, 36};  // Mix, Decay, Volume
static const int kLedPin[2][2] = {{14, 13}, {21, 15}};
static const uint16_t kAdcSource[2] = {0x1040, 0x0408};  // mic, line
#define MIC_BOOST 0xAAC4
#define DAC_VOL 0xA2A2

// Bytes of internal RAM left free after the app's buffers are allocated
// (task stacks, I2S DMA, MIDI, Wi-Fi-off overhead).  Lower = longer loops, riskier.
#define RAM_RESERVE_BYTES (48 * 1024)

// ------------------------------------------------------------------ globals
struct MidiSettings : public midi::DefaultSettings {
  static const unsigned SysExMaxSize = 16;
  static const bool UseRunningStatus = false;
  static const bool Use1ByteParsing = true;
  static const long BaudRate = 31250;
};
MIDI_CREATE_CUSTOM_INSTANCE(HardwareSerial, Serial2, MIDI, MidiSettings);

static AC101 ac;
static Adafruit_AW9523 aw0, aw1;
static W2App app;
static w2::ChunkPool pool;
static w2::Panel panel;
static w2::Leds leds;
static volatile bool keyIrq[2] = {true, true};
static volatile float cpuLoad = 0, cpuPeak = 0;
static volatile bool inputMuted = false;   // source switch in progress: the audio task fades the input out
static bool midiKey[2][12];
static portMUX_TYPE midiMux = portMUX_INITIALIZER_UNLOCKED;
static size_t poolBytes = 0;

// ------------------------------------------------------------------ codec
static void acWriteReg(uint8_t reg, uint16_t val) {
  uint8_t buf[2] = {uint8_t(val >> 8), uint8_t(val & 0xff)};
  i2c_cmd_handle_t cmd = i2c_cmd_link_create();
  i2c_master_start(cmd);
  i2c_master_write_byte(cmd, (AC101_ADDR << 1) | WRITE_BIT, ACK_CHECK_EN);
  i2c_master_write_byte(cmd, reg, ACK_CHECK_EN);
  i2c_master_write(cmd, buf, 2, ACK_CHECK_EN);
  i2c_master_stop(cmd);
  i2c_master_cmd_begin((i2c_port_t)I2C_MASTER_NUM, cmd, 1000 / portTICK_RATE_MS);
  i2c_cmd_link_delete(cmd);
}

static bool codecInit(bool lineIn) {
  esp_err_t err = ESP_FAIL;
  for (int attempt = 0; attempt < 5 && err != ESP_OK; attempt++) {
    err = ac.begin();
    if (err != ESP_OK) delay(100);
  }
  if (err != ESP_OK) { Serial.printf("AC101: init failed (%d)\n", err); return false; }
  acWriteReg(ADC_SRCBST_CTRL, MIC_BOOST);
  acWriteReg(OMIXER_BST1_CTRL, 0x56DB);
  ac.SetVolumeHeadphone(0);       // faded in by the control task
  ac.SetVolumeSpeaker(0);
  acWriteReg(OMIXER_SR, 0x0102);  // left DAC -> left out, right DAC -> right out
  acWriteReg(DAC_VOL_CTRL, DAC_VOL);
  acWriteReg(ADC_SRC, kAdcSource[lineIn]);
  return true;
}

// ------------------------------------------------------------------ audio (core 0)
static void i2sInit() {
  i2s_pin_config_t pins = {};
  pins.bck_io_num = 27; pins.ws_io_num = 26; pins.data_out_num = 25; pins.data_in_num = 35;
  i2s_config_t cfg = {};
  cfg.mode = (i2s_mode_t)(I2S_MODE_MASTER | I2S_MODE_TX | I2S_MODE_RX);
  cfg.sample_rate = w2::kSampleRate;
  cfg.bits_per_sample = I2S_BITS_PER_SAMPLE_32BIT;
  cfg.channel_format = I2S_CHANNEL_FMT_RIGHT_LEFT;
  cfg.communication_format = (i2s_comm_format_t)(I2S_COMM_FORMAT_I2S | I2S_COMM_FORMAT_I2S_MSB);
  cfg.intr_alloc_flags = ESP_INTR_FLAG_LEVEL3;
  cfg.dma_buf_count = 3;
  cfg.dma_buf_len = w2::kBlock;
  cfg.use_apll = true;
  i2s_driver_install(I2S_NUM_0, &cfg, 0, nullptr);
  i2s_set_pin(I2S_NUM_0, &pins);
  PIN_FUNC_SELECT(PERIPHS_IO_MUX_GPIO0_U, FUNC_GPIO0_CLK_OUT1);  // MCLK for the codec
  REG_WRITE(PIN_CTRL, 0xFFFFFFF0);
}

static volatile float peakIn[2] = {0, 0}, peakOut[2] = {0, 0};

static void audioTask(void *) {
  const int N = w2::kBlock;
  static int32_t rx[N * 2], tx[N * 2];
  static float inL[N], inR[N], outL[N], outR[N];
  const float toFloat = 1.f / 2147483648.f, toInt = 2147483647.f;
  const float cyclesPerBlock = 240e6f * N / w2::kSampleRate;
  float loadSmooth = 0, inGain = 1.f;
  float pkIn[2], pkOut[2];
  for (;;) {
    size_t bytes = 0;
    i2s_read(I2S_NUM_0, rx, sizeof rx, &bytes, portMAX_DELAY);
    uint32_t c0 = XTHAL_GET_CCOUNT();
    // source switch: only the INPUT is faded out and back in (the loops and echoes keep playing)
    const float inTarget = inputMuted ? 0.f : 1.f;
    for (int i = 0; i < N; i++) {
      inGain += (inTarget - inGain) * 0.01f;   // ~2 ms ramp
      inL[i] = rx[2 * i] * toFloat * inGain; inR[i] = rx[2 * i + 1] * toFloat * inGain;
    }
    app.process(inL, inR, outL, outR, N);
    pkIn[0] = pkIn[1] = pkOut[0] = pkOut[1] = 0;
    for (int i = 0; i < N; i++) {
      pkIn[0] = fmaxf(pkIn[0], fabsf(inL[i])); pkIn[1] = fmaxf(pkIn[1], fabsf(inR[i]));
      pkOut[0] = fmaxf(pkOut[0], fabsf(outL[i])); pkOut[1] = fmaxf(pkOut[1], fabsf(outR[i]));
    }
    for (int s = 0; s < 2; s++) {   // peak hold; the control task reads and resets these
      if (pkIn[s] > peakIn[s]) peakIn[s] = pkIn[s];
      if (pkOut[s] > peakOut[s]) peakOut[s] = pkOut[s];
    }
    for (int i = 0; i < N; i++) {
      tx[2 * i] = (int32_t)(w2::clampf(outL[i], -1.f, 1.f) * toInt);
      tx[2 * i + 1] = (int32_t)(w2::clampf(outR[i], -1.f, 1.f) * toInt);
    }
    float load = (XTHAL_GET_CCOUNT() - c0) / cyclesPerBlock;
    loadSmooth += 0.01f * (load - loadSmooth);
    cpuLoad = loadSmooth;
    if (load > cpuPeak) cpuPeak = load;
    i2s_write(I2S_NUM_0, tx, sizeof tx, &bytes, portMAX_DELAY);
  }
}

// ------------------------------------------------------------------ panel (core 1)
static void IRAM_ATTR onIrq0() { keyIrq[0] = true; }
static void IRAM_ATTR onIrq1() { keyIrq[1] = true; }
static bool hwKey[2][12], hwMode[2];

// Expander reads are checked and filtered, so a noisy I2C read or a bouncing contact can
// never look like a Mode press (which would toggle Hold):
//  - a read where all keys look pressed, or where an octave switch is both up AND down,
//    is impossible and is thrown away;
//  - a Mode button has to read the same 3 times in a row (~6 ms) before it changes.
static uint32_t badReads = 0, modeEvents[2] = {0, 0}, keyEvents = 0;
static bool logModes = true;

// Every expander input has to read the same on several passes in a row (~2 ms each) before
// it counts: keys 2 passes, Mode buttons 3, octave and source switches 5.  Each expander is
// also read twice per pass and the pass is thrown away if the two reads differ (a disturbed
// I2C read).  So a glitch - from flipping a switch, a noisy contact or an I2C hiccup - can't
// press a key, change the octave or toggle Hold by itself.
struct StableBits {
  uint16_t val = 0xFFFF;   // accepted state (inputs are active low: 1 = released)
  uint8_t cnt[16] = {0};
  bool init = false;
  // returns the bits that changed
  uint16_t update(uint16_t raw, const uint8_t *need) {
    if (!init) { init = true; val = raw; return 0; }
    uint16_t changed = 0;
    for (int b = 0; b < 16; b++) {
      bool r = (raw >> b) & 1, v = (val >> b) & 1;
      if (r == v) { cnt[b] = 0; continue; }
      if (++cnt[b] >= need[b]) { cnt[b] = 0; val ^= (uint16_t)(1u << b); changed |= (uint16_t)(1u << b); }
    }
    return changed;
  }
};
static StableBits aw0Stable, aw1Stable;
static uint8_t aw0Need[16], aw1Need[16];
static void initNeeds() {
  for (int b = 0; b < 16; b++) { aw0Need[b] = 2; aw1Need[b] = 2; }   // keys
  aw1Need[kModePin[0]] = aw1Need[kModePin[1]] = 3;
  aw1Need[kLeftOctPin[0]] = aw1Need[kLeftOctPin[1]] = aw1Need[kRightOctPin[0]] = aw1Need[kRightOctPin[1]] = 5;
  aw1Need[kSourcePin] = 5;
}
static const char *kNoteName[12] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
// panel side of a hardware key row (the top row is the LEFT loop, see controlTask)
static void logKey(int hwRow, int k, bool down) {
  keyEvents++;
  if (logModes) Serial.printf("%s key %s %s  (%lu ms)\n", hwRow ? "L" : "R", kNoteName[k], down ? "down" : "up", (unsigned long)millis());
}

static void readAw0() {
  uint16_t bits = aw0.inputGPIO(), again = aw0.inputGPIO();
  if (bits != again || bits == 0x0000) { badReads++; return; }   // disturbed read, or all 16 low: not real
  uint16_t ch = aw0Stable.update(bits, aw0Need);
  bits = aw0Stable.val;
  for (int i = 0; i < 16; i++) {
    bool pressed = !((bits >> i) & 1);
    int row, k;
    if (i < 8) { row = 0; k = 7 - i; }
    else if (i < 12) { row = 0; k = 11 - i + 8; }
    else { row = 1; k = i - 12; }
    hwKey[row][k] = pressed;
    if ((ch >> i) & 1) logKey(row, k, pressed);
  }
}
static uint16_t readAw1() {
  uint16_t bits = aw1.inputGPIO(), again = aw1.inputGPIO();
  bool lOctBad = !((bits >> kLeftOctPin[0]) & 1) && !((bits >> kLeftOctPin[1]) & 1);
  bool rOctBad = !((bits >> kRightOctPin[0]) & 1) && !((bits >> kRightOctPin[1]) & 1);
  if (bits != again || bits == 0x0000 || lOctBad || rOctBad) { badReads++; return aw1Stable.val; }
  uint16_t ch = aw1Stable.update(bits, aw1Need);
  bits = aw1Stable.val;
  for (int i = 0; i < 4; i++) { hwKey[1][3 - i + 4] = !((bits >> i) & 1); if ((ch >> i) & 1) logKey(1, 3 - i + 4, hwKey[1][3 - i + 4]); }
  for (int i = 8; i < 12; i++) { hwKey[1][11 - i + 8] = !((bits >> i) & 1); if ((ch >> i) & 1) logKey(1, 11 - i + 8, hwKey[1][11 - i + 8]); }
  for (int s = 0; s < 2; s++) {
    bool now = !((bits >> kModePin[s]) & 1);
    if (hwMode[s] != now) {
      hwMode[s] = now; modeEvents[s]++;
      if (logModes) Serial.printf("%s.Mode %s  (%lu ms)\n", s ? "R" : "L", hwMode[s] ? "down" : "up", (unsigned long)millis());
    }
  }
  if (logModes && (ch & ((1u << kLeftOctPin[0]) | (1u << kLeftOctPin[1]) | (1u << kRightOctPin[0]) | (1u << kRightOctPin[1]) | (1u << kSourcePin))))
    Serial.printf("switch: L oct %d, R oct %d, %s  (%lu ms)\n",
                  -(int)!((bits >> kLeftOctPin[0]) & 1) + (int)!((bits >> kLeftOctPin[1]) & 1),
                  -(int)!((bits >> kRightOctPin[0]) & 1) + (int)!((bits >> kRightOctPin[1]) & 1),
                  ((bits >> kSourcePin) & 1) ? "mic" : "line", (unsigned long)millis());
  return bits;
}

// ------------------------------------------------------------------ OSC over USB serial
// "osc on" in the console (tools/wingie_osc_bridge.py sends it) streams the panel and sound
// state as SLIP-framed OSC messages; see README "Controlling video software (OSC)".
static volatile bool oscOn = false;
static uint32_t oscDropped = 0;
static void oscSend(const OscOut &m) {
  if (!m.ok) return;
  static uint8_t buf[2 * sizeof(m.pkt) + 2];
  int len = m.slip(buf);
  // Never block the panel: keep our own count of what the 2 KB send buffer still holds
  // (Serial.availableForWrite() only reports the 128-byte hardware FIFO in core 2.0.4).
  static uint32_t lastUs = 0; static float queued = 0;
  uint32_t us = micros();
  queued -= (us - lastUs) * 0.0115f;   // 115200 baud drains ~11.5 bytes per ms
  lastUs = us;
  if (queued < 0) queued = 0;
  if (queued + len > 1500) { oscDropped++; return; }
  queued += len;
  Serial.write(buf, len);   // one write = one frame, never split by console text
}
static void oscPanel(const w2::Panel &p, const w2::Leds &l) {
  static bool init = false;
  static bool key[2][12], mode[2]; static int oct[2], color[2], appMode, lineIn;
  static float fader[3]; static uint32_t lastFader = 0, lastFrame = 0, lastStatus = 0;
  OscOut m;
  const uint32_t now = p.ms;
  if (!init) {   // force every value to be sent once
    init = true;
    for (int s = 0; s < 2; s++) { for (int k = 0; k < 12; k++) key[s][k] = !p.key[s][k]; mode[s] = !p.mode[s]; oct[s] = 99; color[s] = -1; }
    for (int i = 0; i < 3; i++) fader[i] = -1;
    appMode = -1; lineIn = -1;
  }
  for (int s = 0; s < 2; s++) {
    for (int k = 0; k < 12; k++)
      if (p.key[s][k] != key[s][k]) { key[s][k] = p.key[s][k]; oscSend(m.begin("/wingie/key", ",iii").i(s).i(k).i(key[s][k])); }
    if (p.mode[s] != mode[s]) { mode[s] = p.mode[s]; oscSend(m.begin("/wingie/mode", ",ii").i(s).i(mode[s])); }
    if (p.oct[s] != oct[s]) { oct[s] = p.oct[s]; oscSend(m.begin("/wingie/oct", ",ii").i(s).i(oct[s])); }
    if (l.color[s] != color[s]) { color[s] = l.color[s]; oscSend(m.begin("/wingie/led", ",ii").i(s).i(color[s])); }
  }
  for (int s = 0; s < 2; s++) {   // Euclid: step and the loop slice that is sounding, on every change
    static int seqStep[2] = {-2, -2}, seqSlice[2] = {-2, -2};
    int st, sl; app.seqState(s, st, sl);
    if (st != seqStep[s] || sl != seqSlice[s]) { seqStep[s] = st; seqSlice[s] = sl; oscSend(m.begin("/wingie/seq", ",iii").i(s).i(st).i(sl)); }
  }
  if ((int)p.lineIn != lineIn) { lineIn = p.lineIn; oscSend(m.begin("/wingie/source", ",i").i(lineIn)); }
  int am = app.altActive();
  if (am != appMode) { appMode = am; oscSend(m.begin("/wingie/appmode", ",i").i(appMode)); }
  if (now - lastFader >= 20) {   // faders: at most 50 per second each, only when they move
    lastFader = now;
    for (int i = 0; i < 3; i++)
      if (fabsf(p.fader[i] - fader[i]) > 0.004f) { fader[i] = p.fader[i]; oscSend(m.begin("/wingie/fader", ",if").i(i).f(fader[i])); }
  }
  if (now - lastFrame >= 33) {   // ~30 per second: levels and loop position for visuals
    lastFrame = now;
    float prog[2];
    for (int s = 0; s < 2; s++) { char buf[160]; w2::Text t(buf, sizeof buf); prog[s] = 0; app.status(s, t, prog[s]); }
    float pi0 = peakIn[0], pi1 = peakIn[1], po0 = peakOut[0], po1 = peakOut[1];
    peakIn[0] = peakIn[1] = peakOut[0] = peakOut[1] = 0;
    oscSend(m.begin("/wingie/frame", ",ffffff").f(pi0).f(pi1).f(po0).f(po1).f(prog[0]).f(prog[1]));
  }
  if (now - lastStatus >= 500) {   // the status text, twice a second
    lastStatus = now;
    for (int s = 0; s < 2; s++) {
      char buf[160]; w2::Text t(buf, sizeof buf); float pr = 0; app.status(s, t, pr);
      oscSend(m.begin("/wingie/status", ",is").i(s).str(buf));
    }
  }
}

static void controlTask(void *) {
  int headphoneVol = 0;
  uint32_t lastFade = 0, lastRefresh = 0, sourceMutedAt = 0;
  bool sourceMuted = false, sourceSwitched = true;
  for (;;) {
    uint32_t now = millis();
    if (headphoneVol < 63 && now - lastFade > 25) { lastFade = now; ac.SetVolumeHeadphone(++headphoneVol); }

    // keys: read both expanders on every pass (~2 ms), so no press is ever missed
    // even if an interrupt edge is; the app debounces.
    (void)lastRefresh;
    keyIrq[0] = false; readAw0();
    keyIrq[1] = false;
    uint16_t aw1Bits = readAw1();   // aw1 also holds the switches, read it every pass

    panel.oct[0] = -(int)!((aw1Bits >> kLeftOctPin[0]) & 1) + (int)!((aw1Bits >> kLeftOctPin[1]) & 1);
    panel.oct[1] = -(int)!((aw1Bits >> kRightOctPin[0]) & 1) + (int)!((aw1Bits >> kRightOctPin[1]) & 1);
    for (int i = 0; i < 3; i++) {   // average 8 reads: the ESP32 ADC is noisy (~1 %)
      int sum = 0; for (int r = 0; r < 8; r++) sum += analogRead(kPotPin[i]);
      panel.fader[i] = sum / (8 * 4095.f);
    }

    // source switch: fade the input out, switch the ADC input, wait for the click to settle,
    // fade the input back in.  The output is never muted, so loops and echoes play on.
    bool lineIn = !((aw1Bits >> kSourcePin) & 1);
    if (lineIn != panel.lineIn && !sourceMuted) {
      panel.lineIn = lineIn;
      inputMuted = true;
      sourceMuted = true; sourceMutedAt = now; sourceSwitched = false;
    }
    if (sourceMuted && !sourceSwitched && now - sourceMutedAt > 10) { acWriteReg(ADC_SRC, kAdcSource[panel.lineIn]); sourceSwitched = true; }
    if (sourceMuted && now - sourceMutedAt > 80) { sourceMuted = false; inputMuted = false; }

    portENTER_CRITICAL(&midiMux);
    for (int s = 0; s < 2; s++) {
      // Meng Qi's layout: the TOP keyboard rows go with L.Mode (left loop), the bottom rows with
      // R.Mode (right loop).  The stock key[0]/key[1] wiring is the other way round, so swap.
      for (int k = 0; k < 12; k++) panel.key[s][k] = hwKey[1 - s][k] || midiKey[s][k];
      panel.mode[s] = hwMode[s];
    }
    portEXIT_CRITICAL(&midiMux);
    panel.ms = now;

    app.control(panel, leds);
    for (int s = 0; s < 2; s++)
      for (int b = 0; b < 2; b++) digitalWrite(kLedPin[s][b], !((leds.color[s] >> b) & 1));   // LEDs are active low
    if (oscOn) oscPanel(panel, leds);
    vTaskDelay(2 / portTICK_PERIOD_MS);
  }
}

// ------------------------------------------------------------------ MIDI: ch 1 = left keys, ch 2 = right keys
static void midiNote(byte ch, byte note, bool on) {
  if (logModes) Serial.printf("MIDI ch %d note %d %s  (%lu ms)\n", ch, note, on ? "on" : "off", (unsigned long)millis());
  if (ch < 1 || ch > 2) return;
  portENTER_CRITICAL(&midiMux);
  midiKey[ch - 1][note % 12] = on;
  portEXIT_CRITICAL(&midiMux);
}
static void onNoteOn(byte ch, byte note, byte vel) { midiNote(ch, note, vel > 0); }
static void onNoteOff(byte ch, byte note, byte) { midiNote(ch, note, false); }

// ------------------------------------------------------------------ serial console
static void printInfo() {
  Serial.printf("app: %s\n", W2App::name());
  Serial.printf("buffer RAM: %u bytes (%d chunks of %d)  <- type this into the emulator's RAM box (in KB: %u)\n",
                (unsigned)poolBytes, pool.count, w2::kChunkBytes, (unsigned)(poolBytes / 1024));
  Serial.printf("free heap: %u  largest block: %u\n", (unsigned)ESP.getFreeHeap(),
                (unsigned)heap_caps_get_largest_free_block(MALLOC_CAP_8BIT));
  Serial.printf("audio cpu: %d%% (peak %d%%)\n", (int)(cpuLoad * 100), (int)(cpuPeak * 100));
  Serial.printf("bad expander reads thrown away: %lu   Mode presses+releases: L %lu, R %lu   key presses+releases: %lu\n",
                (unsigned long)badReads, (unsigned long)modeEvents[0], (unsigned long)modeEvents[1], (unsigned long)keyEvents);
}
static void printStatus() {
  { char buf[200]; w2::Text t(buf, sizeof buf); app.globalStatus(t); Serial.println(buf); }
  for (int s = 0; s < 2; s++) {
    char buf[160]; w2::Text t(buf, sizeof buf); float progress = 0;
    app.status(s, t, progress);
    Serial.printf("%s: %s\n", s ? "right" : "left ", buf);
  }
}

// ------------------------------------------------------------------ setup / loop
void setup() {
  Serial.setTxBufferSize(2048);   // room for the OSC stream (must come before begin)
  Serial.begin(115200);
  WiFi.mode(WIFI_MODE_NULL);
  btStop();

  Serial2.begin(MidiSettings::BaudRate, SERIAL_8N1, 16, -1);  // RX only: GPIO17 is I2C SDA
  MIDI.begin(MIDI_CHANNEL_OMNI);
  MIDI.setHandleNoteOn(onNoteOn);
  MIDI.setHandleNoteOff(onNoteOff);
  MIDI.turnThruOff();

  // key expanders
  Wire.begin(17, 18);
  for (int i = 0; i < 2; i++) { pinMode(kRstPin[i], OUTPUT); digitalWrite(kRstPin[i], HIGH); pinMode(kIntPin[i], INPUT); }
  delay(5);
  if (!aw0.begin(0x58)) Serial.println("AW9523 0: not found");
  if (!aw1.begin(0x59)) Serial.println("AW9523 1: not found");
  aw0.reset(); aw1.reset();
  for (int i = 0; i < 16; i++) { aw0.pinMode(i, INPUT); aw0.enableInterrupt(i, true); aw1.pinMode(i, INPUT); aw1.enableInterrupt(i, true); }
  initNeeds();
  readAw0();
  uint16_t aw1Bits = readAw1();
  attachInterrupt(digitalPinToInterrupt(kIntPin[0]), onIrq0, FALLING);
  attachInterrupt(digitalPinToInterrupt(kIntPin[1]), onIrq1, FALLING);
  for (int s = 0; s < 2; s++) for (int b = 0; b < 2; b++) pinMode(kLedPin[s][b], OUTPUT);

  panel.lineIn = !((aw1Bits >> kSourcePin) & 1);
  i2sInit();                  // as stock: I2S (and the codec's MCLK) runs before the codec is set up
  codecInit(panel.lineIn);

  // hand nearly all remaining RAM to the app, in 8 KB chunks
  while (heap_caps_get_free_size(MALLOC_CAP_8BIT) > RAM_RESERVE_BYTES + w2::kChunkBytes && pool.count < w2::ChunkPool::kMaxChunks) {
    uint8_t *c = (uint8_t *)heap_caps_malloc(w2::kChunkBytes, MALLOC_CAP_8BIT | MALLOC_CAP_INTERNAL);
    if (!c) break;
    memset(c, 0, w2::kChunkBytes);
    pool.add(c);
    poolBytes += w2::kChunkBytes;
  }
  app.init(w2::kSampleRate, pool);
  printInfo();

  xTaskCreatePinnedToCore(audioTask, "audio", 4096, nullptr, 24, nullptr, 0);
  xTaskCreatePinnedToCore(controlTask, "control", 8192, nullptr, 1, nullptr, 1);
  Serial.println("type 'info' or 'status'");
}

void loop() {
  MIDI.read();
  static char line[32]; static int len = 0;
  while (Serial.available()) {
    char c = Serial.read();
    if (c == '\r') continue;
    if (c == '\n') {
      line[len] = 0; len = 0;
      if (!strcmp(line, "info")) printInfo();
      else if (!strcmp(line, "status")) printStatus();
      else if (!strcmp(line, "log off")) { logModes = false; Serial.println("key/switch logging off"); }
      else if (!strcmp(line, "log on")) { logModes = true; Serial.println("key/switch logging on"); }
      else if (!strcmp(line, "osc on")) { oscOn = true; Serial.println("OSC on"); }
      else if (!strcmp(line, "osc off")) { oscOn = false; Serial.printf("OSC off (%lu messages dropped)\n", (unsigned long)oscDropped); }
      else if (line[0]) Serial.println("commands: info, status, log on, log off, osc on, osc off");
    } else if (len < (int)sizeof line - 1) line[len++] = c;
  }
  delay(1);
}
