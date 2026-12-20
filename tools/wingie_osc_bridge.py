#!/usr/bin/env python3
"""Wingie2 -> OSC bridge.

Reads the Wingie2's USB serial port, turns its SLIP-framed OSC messages into UDP OSC packets
for TouchDesigner (or Max, Resolume, Processing...), and prints the console's text lines.

    $(brew --prefix esptool)/libexec/bin/python tools/wingie_osc_bridge.py            # finds the port
    $(brew --prefix esptool)/libexec/bin/python tools/wingie_osc_bridge.py /dev/cu.usbserial-10

It waits for the Wingie2 and reconnects after an unplug or reboot, so it can run all the time:
tools/osc_bridge_autostart.sh install starts it at every login.

Options: --host 127.0.0.1  --port 7000  --print (show every message sent)
         --raw (forward the Wingie2's compact messages unchanged instead of one value per address)

By default every value gets its own address, so a TouchDesigner OSC In CHOP shows one tidy
channel per control (e.g. /wingie/L/key/Cs, /wingie/fader/mix, /wingie/R/out).  See the README.
Type console commands (info, status, ...) and press Return; they go to the Wingie2.
Needs pyserial (esptool from Homebrew already has it).  Quit with Ctrl-C.
Every console line (keys, switches, MIDI notes, Mode presses) is also saved with the time in
~/Library/Logs/wingie2_console.log (last hour kept).  To save the last 10 minutes to the Desktop:
    python3 tools/wingie_osc_bridge.py --last 10 > ~/Desktop/wingie_log.txt
The bridge holds the serial port, so close miniterm first (and stop the bridge to flash).
"""
import argparse, datetime, glob, os, socket, struct, sys, threading, time

LOG = os.path.expanduser("~/Library/Logs/wingie2_console.log")
KEEP_MIN = 60          # the log keeps the last hour
_last_trim = 0.0


def say(msg):
    """Print a console line and add it, with the time, to the log file."""
    global _last_trim
    print(msg, flush=True)
    try:
        os.makedirs(os.path.dirname(LOG), exist_ok=True)
        with open(LOG, "a") as f:
            f.write(datetime.datetime.now().strftime("%Y-%m-%d %H:%M:%S.%f")[:-3] + "  " + msg + "\n")
        if time.time() - _last_trim > 600:
            _last_trim = time.time(); trim()
    except OSError:
        pass


def lines_since(minutes):
    cut = (datetime.datetime.now() - datetime.timedelta(minutes=minutes)).strftime("%Y-%m-%d %H:%M:%S")
    try:
        with open(LOG) as f:
            return [l for l in f if l[:19] >= cut]
    except OSError:
        return []


def trim():
    keep = lines_since(KEEP_MIN)
    with open(LOG + ".tmp", "w") as f:
        f.writelines(keep)
    os.replace(LOG + ".tmp", LOG)

END, ESC, ESC_END, ESC_ESC = 0xC0, 0xDB, 0xDC, 0xDD


def osc_str(b, i):
    j = b.index(0, i)
    return b[i:j].decode(errors="replace"), (j + 4) & ~3


def osc_decode(b):
    """Return (address, [args]) for printing."""
    addr, i = osc_str(b, 0)
    tags, i = osc_str(b, i)
    args = []
    for t in tags[1:]:
        if t == "i": args.append(struct.unpack(">i", b[i:i + 4])[0]); i += 4
        elif t == "f": args.append(round(struct.unpack(">f", b[i:i + 4])[0], 4)); i += 4
        elif t == "s": s, i = osc_str(b, i); args.append(s)
    return addr, args


SIDE = "LR"
NOTE = ["C", "Cs", "D", "Ds", "E", "F", "Fs", "G", "Gs", "A", "As", "B"]   # no '#' in channel names
FADER = ["mix", "decay", "volume"]   # panel names, left to right


def osc_encode(addr, *args):
    def pad(b): return b + b"\0" * (4 - len(b) % 4)
    tags, data = ",", b""
    for v in args:
        if isinstance(v, int): tags += "i"; data += struct.pack(">i", v)
        elif isinstance(v, float): tags += "f"; data += struct.pack(">f", v)
        else: tags += "s"; data += pad(str(v).encode())
    return pad(addr.encode()) + pad(tags.encode()) + data


def split(addr, a):
    """The Wingie2's compact message -> [(address, value), ...], one value each."""
    if addr == "/wingie/key": return [(f"/wingie/{SIDE[a[0]]}/key/{NOTE[a[1]]}", a[2])]
    if addr in ("/wingie/mode", "/wingie/oct", "/wingie/led", "/wingie/status"):
        return [(f"/wingie/{SIDE[a[0]]}/{addr[8:]}", a[1])]
    if addr == "/wingie/seq":       # Euclid: step 0..7, sounding slice 0..7 (-1 = rest / not sequencing)
        side, step, sl = f"/wingie/{SIDE[a[0]]}", a[1], a[2]
        out = [(f"{side}/step", step), (f"{side}/chopnum", sl), (f"{side}/hit", 1 if sl >= 0 else 0)]
        if sl >= 0: out.append((f"{side}/chop", sl / 7.0))   # 0..1, kept during rests
        return out
    if addr == "/wingie/fader": return [(f"/wingie/fader/{FADER[a[0]]}", a[1])]
    if addr == "/wingie/frame":
        names = ["L/in", "R/in", "L/out", "R/out", "L/pos", "R/pos"]
        return [(f"/wingie/{n}", v) for n, v in zip(names, a)]
    return [(addr, a[0] if len(a) == 1 else a)]


def main():
    ap = argparse.ArgumentParser(description=__doc__, formatter_class=argparse.RawDescriptionHelpFormatter)
    ap.add_argument("port", nargs="?", default="auto",
                    help="serial port, e.g. /dev/cu.usbserial-10; default: find it (and wait for it) by itself")
    ap.add_argument("--host", default="127.0.0.1")
    ap.add_argument("--port", dest="udp_port", type=int, default=7000)
    ap.add_argument("--print", dest="show", action="store_true", help="print every OSC message")
    ap.add_argument("--raw", action="store_true", help="forward the compact messages unchanged")
    ap.add_argument("--last", type=float, metavar="MIN",
                    help="don't run: print the last MIN minutes of the console log (keys, switches, MIDI) and quit")
    a = ap.parse_args()
    if a.last is not None:
        sys.stdout.writelines(lines_since(a.last))
        return
    import serial
    globals()["serial"] = serial
    udp = socket.socket(socket.AF_INET, socket.SOCK_DGRAM)
    say(f"Wingie2 -> OSC udp://{a.host}:{a.udp_port}   (Ctrl-C quits)")
    state = {"ser": None}

    def keyboard():
        for line in sys.stdin:
            if state["ser"]:
                try: state["ser"].write(line.strip().encode() + b"\n")
                except Exception: pass
    if sys.stdin and sys.stdin.isatty():
        threading.Thread(target=keyboard, daemon=True).start()

    waiting_said = False
    try:
        while True:   # (re)connect whenever the Wingie2 is plugged in
            port = a.port if a.port != "auto" else next(iter(sorted(glob.glob("/dev/cu.usbserial-*"))), None)
            if not port:
                if not waiting_said: say("waiting for the Wingie2 to be plugged in..."); waiting_said = True
                time.sleep(1); continue
            try:
                ser = serial.Serial()
                ser.port, ser.baudrate, ser.timeout = port, 115200, 0.1
                ser.rts = False; ser.dtr = False          # don't reset the Wingie2 when the port opens
                ser.exclusive = True                      # esptool/miniterm get a clear "busy" instead of garbage
                ser.open()
            except Exception as e:
                if not waiting_said: say(f"can't open {port}: {e}"); waiting_said = True
                time.sleep(2); continue
            waiting_said = False
            say(f"connected to {port}")
            state["ser"] = ser
            try:
                run(ser, udp, a)
            except (serial.SerialException, OSError) as e:
                say(f"lost {port} ({e})")
            finally:
                state["ser"] = None
                try: ser.close()
                except Exception: pass
            time.sleep(1)
    except KeyboardInterrupt:
        ser = state["ser"]
        if ser:
            try: ser.write(b"osc off\n"); ser.flush()
            except Exception: pass


def run(ser, udp, a):
    in_frame, esc, pkt, text, count = False, False, bytearray(), bytearray(), 0
    ser.write(b"osc on\n")
    last_pkt = last_ask = time.time()
    while True:
        now = time.time()
        if now - last_pkt > 2 and now - last_ask > 2:   # nothing arriving (e.g. the Wingie2 rebooted): ask again
            ser.write(b"osc on\n"); last_ask = now
            if count == 0: say("waiting for OSC from the Wingie2 (is the new firmware flashed?)")
        for c in ser.read(512):
            if c == END:
                if in_frame and pkt:
                    last_pkt = time.time()
                    try:
                        addr, args = osc_decode(bytes(pkt))
                        out = [(addr, args)] if a.raw else split(addr, args)
                    except Exception:
                        say(f"bad packet {bytes(pkt)}"); out = []
                    for ad, v in out:
                        vals = v if isinstance(v, list) else [v]
                        udp.sendto(osc_encode(ad, *vals), (a.host, a.udp_port)); count += 1
                        if a.show: print(ad, *vals, flush=True)
                    in_frame = False              # closing END
                else:
                    in_frame = True               # opening END (an empty frame also resyncs)
                pkt.clear(); esc = False
                continue
            if in_frame:
                if esc: pkt.append(END if c == ESC_END else ESC if c == ESC_ESC else c); esc = False
                elif c == ESC: esc = True
                else: pkt.append(c)
            elif c == 10:
                say(text.decode(errors="replace").rstrip("\r")); text.clear()
            else:
                text.append(c)

if __name__ == "__main__":
    main()
