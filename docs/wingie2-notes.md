# Wingie2 hardware notes

Collected from Meng Qi's repository (github.com/mengqimusic/Wingie2, manual v4.31) in December 2026.

## Toolchain
- Arduino, board **ESP32 Dev Module**, ESP32 Arduino core **2.0.4 exactly** (2.0.5 and 3.x break the build).
- Libraries: MIDI Library (Francois Best), Adafruit AW9523 (pulls in Adafruit BusIO).
- Upload at **460800** baud; 921600 fails intermittently. With esptool use
  `--flash_mode dio --flash_freq 80m --flash_size 4MB`.
- Stock firmware can always be restored with the web flasher (https://wingie.wingpinger.com).

## Audio
- ESP32 + AC101 codec. I2S0 master, 44.1 kHz, 32-bit stereo, `RIGHT_LEFT`, I2S|MSB format, APLL on,
  3 DMA buffers of 64 frames. Pins: BCK 27, WS 26, DOUT 25, DIN 35. MCLK out on GPIO0.
- Block size 64. Stock firmware found 32 starves the watchdog.
- AC101 on its own I2C bus (port 1, SDA 33, SCL 32, address 0x1A). After `ac.begin()`:
  `ADC_SRCBST_CTRL=0xAAC4` (mic boost), `OMIXER_BST1_CTRL=0x56DB`, `OMIXER_SR=0x0102`,
  `DAC_VOL_CTRL=0xA2A2`, `ADC_SRC=0x1040` (mic) or `0x0408` (line).
- Headphone volume 0..63; stock fades in 1 step per 25 ms at boot and mutes ~55 ms when the source switch moves.
- Mic is stereo; line in is stereo 3.5 mm; output stereo 3.5 mm, drives headphones.

## Panel
- Two AW9523 expanders on Wire (SDA 17, SCL 18): aw0 at 0x58 (INT 23, RST 22), aw1 at 0x59 (INT 5, RST 19).
  All inputs are active low.
- Keys (0 = C … 11 = B): aw0 bits 0–7 → left key 7−i, bits 8–11 → left key 19−i, bits 12–15 → right key i−12;
  aw1 bits 0–3 → right key 7−i, bits 8–11 → right key 19−i.
- aw1: Mode buttons left 4 / right 7, left octave down/up 6/5, right octave down/up 13/12 (3-position switch),
  source switch 14 (low = line).
- Faders on ADC (0–4095): Mix GPIO34, Decay GPIO39, Volume GPIO36.
- LEDs: left pins 14/13, right 21/15, active low, 2-bit colour: white 3, yellow 2, purple 1, red 0.
  Red is what an "off" LED looks like.

## MIDI
- TRS MIDI in on Serial2 RX = GPIO16 at 31250 baud. Never enable TX: GPIO17 is the I2C SDA line.
- Stock mapping: notes on ch 1/2/3 = left/right/alternate; CC 0 mode, CC 11 mix, CC 1 decay, CC 7 volume.

## Memory
- No usable PSRAM. GPIO16/17, which external PSRAM would need, are used for MIDI and I2C (inferred from
  the pinout, not measured).
- Stock firmware's globals are ~51 KB of 320 KB DRAM. Meng Qi's notes record a 160 KB single allocation
  failing, so allocate large buffers in chunks (`w2::ChunkPool`, 8 KB each).

## Stock firmware in brief
Five resonator modes (Poly, String, Bar, Cave, Ratio) written in Faust (`Wingie2.dsp`, compiled with
`faust2esp32 -ac101 -lib`). Other alternative firmwares to learn from: femifleming/wingie-alt,
mengqimusic/bfw (Blippoo).
