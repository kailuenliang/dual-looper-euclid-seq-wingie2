# Dual Looper and Euclid Seq for Mengqi Wingie2

Custom firmware for the [Meng Qi Wingie2](https://github.com/mengqimusic/Wingie2): two delays
that share one tempo, freeze into loops, drift against each other (Reich-style phasing), overdub
in reverse or transposed, and chop themselves into Euclidean rhythms. It is modelled on the
4ms Dual Looping Delay.

It comes with a **browser emulator** laid out like the real panel, so you can try every change
before you flash it, and an illustrated **[instruction manual](docs/manual.html)**
(download it and open it in a browser).

![Emulator](docs/emulator-panel.png)

## Contents

| folder | what's in it |
|---|---|
| `apps/dld/` | the Dual Looping Delay (all the musical behaviour) |
| `apps/looper/` | a simpler record/overdub looper (pick the app in `apps/app_select.h`) |
| `core/` | shared building blocks: panel/app contract, sample memory (8-bit µ-law, 4-bit ADPCM) |
| `emulator/` | the browser emulator (WebAssembly + Web Audio) |
| `firmware/Wingie2App/` | the Arduino sketch that runs the app on the Wingie2 (ESP32 + AC101 codec) |
| `dist/` | ready-to-flash firmware images |
| `tests/` | host tests: run the app off-line, check behaviour, render WAV files |
| `docs/` | instruction manual, hardware notes, screenshots |
| `tools/` | scripts: emulator, firmware build, manual generator |

The same C++ app runs unchanged in all three places: emulator, tests, and the Wingie2.

## Quick start

1. **Try it:** `tools/run_emulator.sh`, open http://localhost:8642, click **Start audio**.
2. **Flash it:** see [Flashing the Wingie2](#flashing-the-wingie2) below (no Arduino needed).
3. **Learn it:** open `docs/manual.html`.

## Controls

The **top** keyboard rows (white + black keys) are the **left** loop, worked with **L.Mode**.
The **bottom** rows are the **right** loop, worked with **R.Mode**, as in Meng Qi's layout.

| control | what it does |
|---|---|
| keys C … B | delay time = 1 … 12 beats of the shared tempo |
| tap **Mode** | Hold on / off: freeze the last *time* into a loop that repeats forever, nothing new recorded, no fade |
| tap **both Modes** together | hold or release both sides on the same sample |
| hold **both Modes** 1 s | Euclid mode on / off (see below) |
| **Octave** switch | transpose that side: -12 (half speed) / 0 / +12 (double speed) |
| **Mix** fader | dry ↔ wet (both full in the middle) |
| **Decay** fader | feedback: 0–99 %, a flat 100 % zone around 88 % of the travel, above that up to 110 % |
| hold **Mode** + move **Decay** | (held loop) start point of the loop, on the 1/8-beat grid. Feedback doesn't move; it picks up again once the fader passes its old position |
| **Volume** fader | delay feed: how loud the input is recorded (the dry sound is untouched) |

Hold a side's **Mode** and press a key in that side's rows:

| key | name | what it does |
|---|---|---|
| C | PLAY | start / stop this side. Stop: it goes silent (LED off). Start: the loop plays from the top, at once |
| C# | REV | reverse. Not held: the last *time* plays backwards as a tape loop and **keeps recording**, so what you play is overdubbed onto it every pass |
| D | PING | tap twice to set the tempo (shared by both sides) |
| D# | CLEAR | erase this side's memory; a held loop stays held but goes silent |
| E / F | <GRID / GRID> | move the held loop's start point 1/8 beat earlier / later, at once. It wraps inside the loop, so it never plays a gap |
| F# | SYNC L+R | reset both loops: they line up and start together; grid offsets, phasing and RND-AUTO go back to 0 |
| G / G# | SLOWER / FASTER | phasing: this loop 0.5 % longer / shorter per press (hold to keep turning, up to ±12 %) |
| A | RND | jump at once to a new random start point, on the grid |
| A# | RND-AUTO | on/off: a new random start (on the 1/8-beat grid) every loop cycle |
| B | MONO L+R | both sides record the same (L+R) input |

**Overdub while reversed or transposed:** when a side is *not* held and REV is on or the octave
switch is at ±12, the last *time* becomes a tape loop that keeps recording in place. Old layers
play reversed / transposed and fade with feedback; what you play now keeps its pitch and repeats
once per *time*. Uses no extra memory and works in every quality.

**Recording quality:** hold both Modes and press one of the first five top-row keys
(this clears both memories). Seconds per side with the 136 KB this firmware gets on the device:

| key | quality | max per side |
|---|---|---|
| C | 22 kHz 8-bit (default) | 3.0 s |
| C# | 11 kHz 8-bit | 5.9 s |
| D | 8.8 kHz 8-bit | 7.4 s |
| D# | 22 kHz 4-bit ADPCM | 5.3 s |
| E | 11 kHz 4-bit ADPCM | 10.5 s |

**LEDs:** white = delay, yellow = reverse, purple = Hold, off (red) = stopped, short flash on every repeat;
while Mode is held they blink the tempo.

### Euclid mode

Hold **both** Mode buttons for 1 second. Both sides hold, and each loop is cut into **8 slices**
played by an 8-step Euclidean rhythm. The plain keys change meaning:

| key | Euclid mode |
|---|---|
| C … G (1–8) | number of hits (8 = the loop plays straight) |
| G# | ROT: rotate the rhythm one step |
| A | SHUF: slices in a random order |
| A# | ORDER: slices back in order |
| B | TIE: rests let the last slice ring on |

Mode + keys still work (REV plays slices backwards, RND-AUTO picks a random slice per hit,
phasing drifts the two rhythms apart). Tap a Mode to record new material, tap again to chop it.
Hold both 1 s again to leave.

**You can see Euclid mode on the LEDs:** they flicker yellow when it turns on or off, then light **yellow on every hit and go off on rests**, so you see the rhythm. A side you released to sample something new blinks white fast; it records clean (no old echoes mixed in), and tapping Mode again chops it.

### Recipe: Reich phasing

Mode + B (mono), same time on both sides, play a phrase, tap both Modes together, then hold
right Mode + G (SLOWER) for a moment. The right loop slips a little further behind every cycle.
Mode + F# (SYNC) puts them back together.

## Emulator

```
tools/run_emulator.sh          # serves http://localhost:8642 (rebuilds app.wasm if it can)
```

Every control shows its panel name (grey), its function in this app (red) and its computer key.
Computer keys: left loop `Q 2 W 3 E R 5 T 6 Y 7 U`, right loop `Z S X D C V G B H N J M`,
Mode `1` / `0`, octave `A`/`F` and `K`/`L`, LINE/MIC `I`; faders with the mouse. LINE plays a test
source or an audio file; MIC uses your computer's microphone (use headphones). Chrome or Edge
work best.

A prebuilt `emulator/app.wasm` is included. To rebuild it after changing the app you need a
WebAssembly compiler once: `brew install llvm lld`.

The emulator runs the app exactly like the device (one `control()` pass, then one 64-sample
`process()` block at 44.1 kHz, same RAM). It can't show real ESP32 CPU load, codec noise, or how
the keys feel.

## Flashing the Wingie2

This replaces Meng Qi's firmware; you can always go back (see below). On a Mac:

```
brew install esptool
ls /dev/cu.*                                   # plug the Wingie2 in; note the usbserial port
PORT=/dev/cu.usbserial-110                     # use your port name
cd dist

# once, before the first flash: back up the stock firmware (4 MB, a few minutes)
esptool --chip esp32 --port $PORT --baud 115200 read-flash 0 0x400000 wingie2-stock-backup.bin

# first time: all four images
esptool --chip esp32 --port $PORT --baud 460800 write-flash --flash-mode dio --flash-freq 80m --flash-size 4MB \
  0x1000 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 Wingie2App.bin

# updates: only the app
esptool --chip esp32 --port $PORT --baud 460800 write-flash 0x10000 Wingie2App.bin
```

(Older esptool versions spell it `esptool.py ... write_flash`.) If it can't connect, retry with
`--baud 115200`. Nothing is written at 0x9000, where the stock firmware keeps its settings.

**Back to stock:** Meng Qi's web flasher at https://wingie.wingpinger.com, or
`esptool --chip esp32 --port $PORT write-flash 0 wingie2-stock-backup.bin`.

**Serial console** (115200 baud):
```
$(brew --prefix esptool)/libexec/bin/python -m serial.tools.miniterm --rts 0 --dtr 0 $PORT 115200
```
Commands: `info` (RAM, audio CPU, rejected expander reads), `status` (both sides),
`log on` / `log off` (print every Mode button press, to spot a flaky contact). Plain `screen`
shows garbage because it toggles the reset lines.

**MIDI in:** notes on channel 1 press the left keys, channel 2 the right keys.

## Building from source

```
tests/run_tests.sh                 # host tests (any C++17 compiler)
tools/build_firmware.sh            # compile with arduino-cli (setup steps at the top of the script)
tools/build_firmware.sh $PORT      # compile and flash
python3 tools/make_manual.py       # regenerate docs/manual.html
```

Toolchain: ESP32 Arduino core **2.0.4 exactly** (newer cores break the audio setup), board
"ESP32 Dev Module", libraries *MIDI Library* and *Adafruit AW9523*. `tools/sync_firmware.sh`
copies `core/` and `apps/` into the sketch before a build. In the Arduino IDE, run that script
first, then open `firmware/Wingie2App/Wingie2App.ino`.

## Writing your own app

Copy `apps/looper/` to `apps/myapp/`, point `apps/app_select.h` at it, and follow the rules at
the top of `core/w2_core.h`: no libc, no heap, and `control()` (panel, core 1) talks to
`process()` (audio, core 0) only through `CommandQueue` / `Shared<T>`. Give it `keyLabel`,
`shiftLabel`, `faderLabel`, `octLabel` and `help`, and the emulator labels the panel for you.
Hardware facts (pins, codec, memory) are in `docs/wingie2-notes.md`.

## Licence

GPLv3 (see `LICENSE`). The AC101 codec driver (`firmware/Wingie2App/AC101.*`, Ivo Pullens,
GPLv3) and the hardware setup follow Meng Qi's Wingie2 firmware, which is GPLv3. Wingie2 is
a product of Meng Qi; this project is not affiliated with Meng Qi or 4ms.
