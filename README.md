# Dual Looper and Euclid Seq for Mengqi Wingie2

Custom firmware for the [Meng Qi Wingie2](https://github.com/mengqimusic/Wingie2): two delays
that share one tempo, freeze into loops, drift against each other (Reich-style phasing), overdub
in reverse or transposed, and chop themselves into Euclidean rhythms. It is modelled on the
4ms Dual Looping Delay. A third mode, **Recursive Feedback**, turns each side into a Jaap Vink
style self-regulating feedback loop (delay, ring mod, reverb, VCA).

It comes with a **browser emulator** laid out like the real panel, so you can try every change
before you flash it, and an illustrated **[instruction manual](docs/manual.html)**
(download it and open it in a browser).

![Emulator](docs/emulator-panel.png)

## Contents

| folder | what's in it |
|---|---|
| `apps/dld/` | the Dual Looping Delay (all the musical behaviour); `recursive.h` = the Recursive Feedback loop |
| `apps/looper/` | a simpler record/overdub looper (pick the app in `apps/app_select.h`) |
| `core/` | shared building blocks: panel/app contract, sample memory (8-bit µ-law, 4-bit ADPCM) |
| `emulator/` | the browser emulator (WebAssembly + Web Audio) |
| `firmware/Wingie2App/` | the Arduino sketch that runs the app on the Wingie2 (ESP32 + AC101 codec) |
| `dist/` | ready-to-flash firmware images |
| `tests/` | host tests: run the app off-line, check behaviour, render WAV files |
| `plugins/recursive-feedback/` | the Recursive Feedback mode as a VST3 / Audio Unit plugin for Ableton Live, and as a Mac app: [install and use](plugins/recursive-feedback/INSTALL.md), [manual (PDF)](docs/Recursive-Feedback-manual.pdf) |
| `docs/` | instruction manual, hardware notes, screenshots |
| `tools/` | scripts: emulator, firmware build, manual generator, OSC bridge for video software |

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
| hold **both Modes** 1 s | Dual Looper ↔ Euclid (from Recursive: back to the Dual Looper) |
| hold **both Modes** + right **B** | Recursive Feedback on / off (see below) |
| **Octave** switch | transpose that side: -12 (half speed) / 0 / +12 (double speed) |
| **Mix** fader | dry ↔ wet (both full in the middle) |
| **Decay** fader | feedback: 0–99 %, a flat 100 % zone around 88 % of the travel, above that up to 110 % |
| hold **Mode** + move **Decay** | (held loop) slide the loop back through older recorded audio, same length: top = the loop as you held it, bottom = the oldest audio still in memory (never silence), in 1/8-beat steps, on the beat. Feedback doesn't move; it picks up again once the fader passes its old position |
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
Hold both 1 s again to go back to the Dual Looper (the loops stay held and play straight).

**You can see Euclid mode on the LEDs:** they flicker yellow when it turns on or off, then light **yellow on every hit and go off on rests**, so you see the rhythm. A side you released to sample something new blinks white fast; it records clean (no old echoes mixed in), and tapping Mode again chops it.

### Recursive Feedback mode

Hold both Mode buttons and press the **B key on the bottom (right) row**: a deliberate
combo, so you never land here by accident. Each side becomes its own feedback
loop after Jaap Vink's patch: **delay → ring mod → reverb → VCA → back into the delay**. An
envelope follower turns the VCA down as the loop gets louder (a compressor inside the loop), so
it regulates itself instead of screaming. Each time the loop swells, a comparator and sample and
hold retune the ring mod carrier to a new, free pitch (up to an octave either way). The status line shows the loop gain; after
Mode + fader moves, a fader picks its old value up again as soon as it reaches or crosses it.
Ring mod,
reverb and compression can be set per side (Mode + fader / Mode + E). The loop runs
at 22 kHz in 16-bit, in the same memory as the looper. Hold both 1 s (or the same combo
again) to go back to the Dual Looper.

| control | Recursive Feedback |
|---|---|
| key | carrier pitch (C4 … B4) |
| octave switch | carrier -12 / 0 / +12 |
| tap Mode | CLOSE INPUT: the loop plays on its own (tap both = both sides) |
| MIX | dry input / loop |
| DECAY (middle) | loop gain: low dies away, high keeps going |
| VOLUME (third) | how much of the input comes in |
| Mode + middle fader | delay time on the 1/8-beat grid (loop gain stays put until the fader passes it again) |
| Mode + MIX fader | ring mod amount: bottom = plain echo, top = full ring mod every pass (starts at 50%) |
| Mode + third fader | reverb amount in the loop (starts at 60%) |
| Mode + E | COMP: compression light → medium → hard → max (starts at medium) |
| Mode + F | FILTER: the keys switch to playing a resonant filter inside the loop (LED purple). Key 1-12 = overtone 1-12 of the carrier note; the same key again opens the filter. Mode + F again = keys set the carrier |
| Mode + G | GLIDE: how slowly the filter moves to a new overtone, 2 s → 20 s → 60 s (starts at 20 s) |
| Mode + C | PLAY: loop on/off (off = LED off) |
| Mode + D# | CLEAR: silence the loop |
| Mode + A | RND: retune the carrier now |
| Mode + B | MONO L+R: on by default here (both sides get the same input, L+R mixed); tap for stereo. Separate from the looper's MONO |

**Slow filter drones (after Éliane Radigue):** she set her ARP 2500's oscillators once per
piece and made all the movement by hand with filters picking out partials, very slowly. Here:
turn the ring mod down (Mode + MIX fader), pick a carrier note, Mode + F, then press an overtone
key and let the filter glide. Only the partials near the filter keep feeding back, so the loop
settles into a singing overtone of the drone; overtones 2, 3, 4, 6 give octaves and fifths.

**Starts fresh:** entering Recursive Feedback erases the looper's loops, and all of the memory
becomes the delay (up to about 1.5 s per side). Going back to the Dual Looper starts fresh too: the
recursive sound fades out over 1.5 s, then the looper starts recording.

**LEDs:** they flicker purple on entering, then yellow = running, white = the compressor is
working hard, short white blink = retune, off = stopped, purple while you hold Mode.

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
`log on` / `log off` (print every key, Mode button, switch and MIDI note as it is read, to spot
phantom presses or a flaky contact; on by default),
`osc on` / `osc off` (see below). Plain `screen`
shows garbage because it toggles the reset lines.

**MIDI in:** notes on channel 1 press the left keys, channel 2 the right keys.

## Controlling video software (OSC)

The Wingie2 has no MIDI out (the MIDI jack is input only), but it can stream everything it
does as OSC over the USB cable. A small bridge on the Mac passes it to TouchDesigner (or Max,
Resolume, Processing, anything that receives OSC over UDP).

```
PORT=/dev/cu.usbserial-10   # ls /dev/cu.usbserial-*
$(brew --prefix esptool)/libexec/bin/python tools/wingie_osc_bridge.py                  # -> udp 127.0.0.1:7000
$(brew --prefix esptool)/libexec/bin/python tools/wingie_osc_bridge.py $PORT --print    # also show every message
```

The bridge finds the port by itself (or give it one), waits while the Wingie2 is unplugged and
reconnects after an unplug or reboot. It switches the stream on (`osc on`), prints the console
text, and lets you type console commands. Ctrl-C quits. It holds the serial port, so close
miniterm first, and stop the bridge before flashing. Nothing is sent until a bridge asks for it.

**Always on:** run it in the background at every login instead, so TouchDesigner just works
whenever the Wingie2 is plugged in:

```
bash tools/osc_bridge_autostart.sh install     # once (run again after updating the bridge)
bash tools/osc_bridge_autostart.sh stop        # before flashing or using miniterm
bash tools/osc_bridge_autostart.sh start       # afterwards
bash tools/osc_bridge_autostart.sh log         # watch the console live: keys, switches, MIDI notes
bash tools/osc_bridge_autostart.sh uninstall
```

**Console log:** every console line (each key, Mode press, switch and MIDI note the Wingie2 reads)
is saved with the time in `~/Library/Logs/wingie2_console.log`; the last hour is kept. If
something odd happens, save the last 10 minutes to the Desktop:

```
$(brew --prefix esptool)/libexec/bin/python tools/wingie_osc_bridge.py --last 10 > ~/Desktop/wingie_log.txt
```

**In TouchDesigner:** add an **OSC In CHOP**, set *Network Port* to 7000 and leave *Local Address*
empty (or 127.0.0.1): one channel per control appears. For the status text, add an **OSC In DAT** on the same port (or on another port: run
the bridge with `--port 7001`).

| address | value | when |
|---|---|---|
| `/wingie/L/key/C` … `/wingie/L/key/B` (`Cs` = C#, …), same with `R` | 1 pressed, 0 released | on change |
| `/wingie/L/mode`, `/wingie/R/mode` | 1 held, 0 released | on change |
| `/wingie/L/oct`, `/wingie/R/oct` | -1, 0, 1 | on change |
| `/wingie/fader/mix`, `/wingie/fader/decay`, `/wingie/fader/volume` | 0..1 | when moved, up to 50/s |
| `/wingie/source` | 0 mic, 1 line | on change |
| `/wingie/appmode` | 0 Dual Looper, 1 Euclid, 2 Recursive | on change |
| `/wingie/L/led`, `/wingie/R/led` | 0 red, 1 purple, 2 yellow, 3 white | on change |
| `/wingie/L/in`, `/wingie/R/in`, `/wingie/L/out`, `/wingie/R/out` | peak level 0..1 | 30/s |
| `/wingie/L/pos`, `/wingie/R/pos` | loop position 0..1 (the progress bar) | 30/s |
| `/wingie/L/status`, `/wingie/R/status` | the status text (string) | 2/s |
| `/wingie/L/step`, `/wingie/R/step` | Euclid step 0..7 (-1 = not in Euclid) | on change |
| `/wingie/L/chop`, `/wingie/R/chop` | the loop slice that is playing, 0..1 (slice 0 = 0, slice 7 = 1; holds its value during rests) | on change |
| `/wingie/L/chopnum`, `/wingie/R/chopnum` | the same as a number 0..7, -1 = rest | on change |
| `/wingie/L/hit`, `/wingie/R/hit` | 1 while a slice plays, 0 on a rest | on change |

Keys and Mode are sent as raw presses, so Mode + key shows up as `mode 1` then the key.
`--raw` forwards the Wingie2's compact messages instead (`/wingie/key side key state`,
`/wingie/frame inL inR outL outR posL posR`, `/wingie/seq side step slice`, …). On the cable the messages are SLIP-framed OSC
at 115200 baud; the console commands `osc on` / `osc off` switch them.

## Building from source

```
tests/run_tests.sh                 # host tests (any C++17 compiler)
tools/build_firmware.sh            # compile with arduino-cli (setup steps at the top of the script)
tools/build_firmware.sh $PORT      # compile and flash
python3 tools/make_manual.py       # regenerate docs/manual.html
python3 docs/recursive-feedback-manual/build.py   # regenerate docs/Recursive-Feedback-manual.pdf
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
