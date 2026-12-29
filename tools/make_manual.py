import html
E = html.escape
WHITES = [0, 2, 4, 5, 7, 9, 11]
NOTES = ['C','C#','D','D#','E','F','F#','G','G#','A','A#','B']
LKEYS = 'Q 2 W 3 E R 5 T 6 Y 7 U'.split()   # left loop = top row
RKEYS = 'Z S X D C V G B H N J M'.split()   # right loop = bottom row
INK = '#262626'; ACC = '#c8553d'; SH = '#a87400'; MUTED = '#6d6f72'; EUC = '#3d6fb6'

def key_xy(k, x0, y0, step=62):
    if k in WHITES: return x0 + WHITES.index(k) * step, y0 + 58
    return x0 + (WHITES.index(k - 1) + 0.5) * step, y0

def keyboard(x0, y0, side, cap, top=None, bottom=None, hl=None, step=62, r=20, title=None, dim=None):
    """cap(k) -> text in the button; top(k)/bottom(k) -> small labels; hl(k) -> fill override."""
    o = []
    if title: o.append(f'<text x="{x0 - 28}" y="{y0 + 40}" class="side" transform="rotate(-90 {x0 - 28} {y0 + 40})">{E(title)}</text>')
    for k in range(12):
        x, y = key_xy(k, x0, y0, step)
        black = k not in WHITES
        fill = hl(k) if hl and hl(k) else ('#1e1e1e' if black else '#fbfbfb')
        txt = '#fff' if (black or (hl and hl(k))) else INK
        op = ' opacity="0.35"' if dim and dim(k) else ''
        o.append(f'<g{op}><circle cx="{x}" cy="{y}" r="{r}" fill="{fill}" stroke="#8d8f92" stroke-width="1"/>')
        c = cap(k)
        fs = 13 if len(c) <= 2 else (10 if len(c) <= 4 else 8.5)
        o.append(f'<text x="{x}" y="{y + fs * 0.36}" class="cap" fill="{txt}" font-size="{fs}">{E(c)}</text>')
        if top and top(k): o.append(f'<text x="{x}" y="{y - r - 5}" class="lab" fill="{SH}">{E(top(k))}</text>')
        if bottom and bottom(k): o.append(f'<text x="{x}" y="{y + r + 12}" class="kbd">{E(bottom(k))}</text>')
        o.append('</g>')
    return '\n'.join(o)

def svg(w, h, body, label):
    return f'<svg viewBox="0 0 {w} {h}" role="img" aria-label="{E(label)}" xmlns="http://www.w3.org/2000/svg">{body}</svg>'

def callout(x, y, tx, ty, text, anchor='start', color=ACC):
    lines = text.split('\n')
    t = ''.join(f'<tspan x="{tx}" dy="{0 if i == 0 else 13}">{E(l)}</tspan>' for i, l in enumerate(lines))
    return (f'<line x1="{x}" y1="{y}" x2="{tx - (6 if anchor == "start" else -6)}" y2="{ty - 4}" stroke="{color}" stroke-width="1"/>'
            f'<circle cx="{x}" cy="{y}" r="3" fill="{color}"/>'
            f'<text x="{tx}" y="{ty}" class="call" fill="{color}" text-anchor="{anchor}">{t}</text>')

# ---------------------------------------------------------------- 1. panel overview
def panel():
    W, H = 1000, 720
    px, py, pw, ph = 230, 20, 540, 680
    b = [f'<rect x="{px}" y="{py}" width="{pw}" height="{ph}" rx="22" fill="url(#alu)" stroke="#a9acaf"/>',
         '<defs><linearGradient id="alu" x1="0" y1="0" x2="1" y2="1"><stop offset="0" stop-color="#e6e8ea"/><stop offset="1" stop-color="#c5c8cb"/></linearGradient>'
         '<pattern id="dots" width="7" height="7" patternUnits="userSpaceOnUse"><circle cx="3.5" cy="3.5" r="1.4" fill="#555"/></pattern></defs>']
    # mics
    for cx, name in ((px + 50, 'L mic'), (px + pw - 50, 'R mic')):
        b.append(f'<circle cx="{cx}" cy="{py + 50}" r="20" fill="url(#dots)" opacity=".6"/><text x="{cx}" y="{py + 84}" class="plab">{name}</text>')
    # source switch
    sx, sy = px + 150, py + 40
    b.append(f'<rect x="{sx - 11}" y="{sy}" width="22" height="40" rx="11" fill="#9a9da1"/><rect x="{sx - 8}" y="{sy + 3}" width="16" height="16" rx="8" fill="#f4f4f4"/>')
    b.append(f'<text x="{sx}" y="{sy - 6}" class="plab">SOURCE</text><text x="{sx + 18}" y="{sy + 14}" class="small">LINE</text><text x="{sx + 18}" y="{sy + 36}" class="small">MIC</text>')
    # octave switches
    for i, (ox, name) in enumerate(((px + 60, 'L.OCTAVE'), (px + 150, 'R.OCTAVE'))):
        oy = py + 130
        b.append(f'<text x="{ox}" y="{oy - 8}" class="plab">{name}</text><rect x="{ox - 11}" y="{oy}" width="22" height="58" rx="11" fill="#9a9da1"/><rect x="{ox - 8}" y="{oy + 21}" width="16" height="16" rx="8" fill="#f4f4f4"/>')
        for j, t in enumerate(('+12', '0', '-12')):
            b.append(f'<text x="{ox + 16}" y="{oy + 12 + j * 19}" class="small" text-anchor="start">{t}</text>')
    # mode buttons
    for mx, name in ((px + 60, 'L.MODE'), (px + 150, 'R.MODE')):
        my = py + 255
        b.append(f'<text x="{mx}" y="{my - 26}" class="plab">{name}</text><circle cx="{mx}" cy="{my}" r="18" fill="#eee" stroke="#9a9da1"/>')
    # faders
    for i, (name, fn) in enumerate((('MIX', 'Mix'), ('DECAY', 'Feedback'), ('VOLUME', 'Delay feed'))):
        fx = px + 255 + i * 75; fy = py + 60
        b.append(f'<text x="{fx}" y="{fy - 10}" class="plab">{name}</text><rect x="{fx - 3}" y="{fy}" width="6" height="190" rx="3" fill="#555"/>'
                 f'<rect x="{fx - 14}" y="{fy + 80 + i * 10}" width="28" height="14" rx="3" fill="#f2f2f2" stroke="#777"/>')
    # LEDs
    for i, n in enumerate('LR'):
        lx = px + pw - 70 + i * 30; ly = py + 280
        b.append(f'<circle cx="{lx}" cy="{ly}" r="7" fill="#a14bd8" stroke="#0003"/><text x="{lx}" y="{ly + 22}" class="plab">{n}</text>')
    # keyboards
    kx = px + 60
    b.append(keyboard(kx, py + 345, 0, lambda k: str(k + 1), title='LEFT', bottom=lambda k: LKEYS[k]))
    b.append(keyboard(kx, py + 500, 1, lambda k: str(k + 1), title='RIGHT', bottom=lambda k: RKEYS[k]))
    # callouts left side
    b.append(callout(px + 150, py + 60, 200, 46, 'SOURCE: line in or the\nbuilt-in mics  [ I ]', 'end'))
    b.append(callout(px + 60, py + 160, 200, 140, 'OCTAVE (each side): transpose\n-12 / 0 / +12  [ A/F ] [ K/L ]', 'end'))
    b.append(callout(px + 60, py + 255, 200, 230, 'MODE: tap = HOLD (L = top row,\nR = bottom row)\nhold = shift layer (yellow labels)\ntap both = hold both together\nhold both 1 s = looper/Euclid\nboth + right B = recursive\n[ 1 ] left   [ 0 ] right', 'end'))
    b.append(callout(kx, py + 403, 200, 420, 'Top row = LEFT loop (L.Mode)\nkey 1-12 = delay time in beats\n(computer keys under each one)', 'end'))
    b.append(callout(kx, py + 558, 200, 580, 'Bottom row = RIGHT loop (R.Mode)\nsame layout', 'end'))
    # callouts right side
    fx0 = px + 255
    b.append(callout(fx0, py + 150, 800, 70, 'MIX: dry ↔ wet\n(both full in the middle)'))
    b.append(callout(fx0 + 75, py + 160, 800, 120, 'DECAY = FEEDBACK: 0-99 %,\nflat 100 % zone near 88 %,\nthen up to 110 % (blooms)'))
    b.append(callout(fx0 + 150, py + 170, 800, 185, 'VOLUME = DELAY FEED:\nhow much input is recorded\n(dry sound untouched)'))
    b.append(callout(px + pw - 55, py + 280, 800, 260, 'LEDs: white = delay\nyellow = reverse\npurple = Hold\nflash = each repeat / Euclid hit\nblink while Mode held = ping'))
    return svg(W, H, '\n'.join(b), 'Wingie2 front panel with every control labelled')

# ---------------------------------------------------------------- key maps
SHIFT = ['PLAY', 'REV', 'PING', 'CLEAR', '<GRID', 'GRID>', 'SYNC', 'SLOWER', 'FASTER', 'RND', 'RND-AUTO', 'MONO']
EUCL = ['1', '2', '3', '4', '5', '6', '7', '8', 'ROT', 'SHUF', 'ORDER', 'TIE']
QUAL = ['22k 8b', '11k 8b', '8.8k 8b', '22k 4b', '11k 4b', '', '', '', '', '', '', '']

def keymap(cap, keys, label, hl, dim=None, h=150):
    body = keyboard(60, 30, 0, cap, bottom=lambda k: keys[k], hl=hl, dim=dim, step=74, r=24)
    return svg(560, h, body, label)

def euclid_timeline():
    # E(3,8) over a loop of 8 slices; slices drawn as coloured blocks
    cols = ['#e07a5f', '#f2cc8f', '#81b29a', '#3d405b', '#9c89b8', '#f0a6ca', '#b8bedd', '#5fa8d3']
    o = []
    W = 640; x0 = 90; sw = 62
    o.append(f'<text x="10" y="42" class="rowlab">loop</text>')
    for i in range(8):
        o.append(f'<rect x="{x0 + i * sw}" y="25" width="{sw - 4}" height="26" rx="4" fill="{cols[i]}"/><text x="{x0 + i * sw + sw / 2 - 2}" y="43" class="cap" fill="#fff" font-size="12">{i + 1}</text>')
    pat = [1 if (i * 3) % 8 < 3 else 0 for i in range(8)]
    o.append(f'<text x="10" y="92" class="rowlab">E(3,8)</text>')
    for i in range(8):
        on = pat[i]
        o.append(f'<rect x="{x0 + i * sw}" y="75" width="{sw - 4}" height="26" rx="4" fill="{cols[i] if on else "#ececec"}" stroke="#ccc"/>'
                 f'<text x="{x0 + i * sw + sw / 2 - 2}" y="93" class="cap" fill="{"#fff" if on else "#999"}" font-size="12">{i + 1 if on else "rest"}</text>')
    shuf = [5, 2, 7, 0, 3, 6, 1, 4]
    o.append(f'<text x="10" y="142" class="rowlab">+ SHUF</text>')
    for i in range(8):
        on = pat[i]; s = shuf[i]
        o.append(f'<rect x="{x0 + i * sw}" y="125" width="{sw - 4}" height="26" rx="4" fill="{cols[s] if on else "#ececec"}" stroke="#ccc"/>'
                 f'<text x="{x0 + i * sw + sw / 2 - 2}" y="143" class="cap" fill="{"#fff" if on else "#999"}" font-size="12">{s + 1 if on else "rest"}</text>')
    o.append(f'<text x="10" y="192" class="rowlab">+ TIE</text>')
    last = None
    for i in range(8):
        on = pat[i]; s = shuf[i]
        if on: last = s
        c = cols[last] if last is not None else '#ececec'
        o.append(f'<rect x="{x0 + i * sw}" y="175" width="{sw - 4}" height="26" rx="4" fill="{c}" opacity="{1 if on else 0.55}"/>'
                 f'<text x="{x0 + i * sw + sw / 2 - 2}" y="193" class="cap" fill="#fff" font-size="12">{s + 1 if on else "…"}</text>')
    o.append(f'<text x="{x0}" y="222" class="small" text-anchor="start">one step = 1/8 of the loop; the rhythm repeats every loop</text>')
    return svg(W, 232, '\n'.join(o), 'Euclid mode: a loop cut into 8 slices, played by a 3-hit rhythm, shuffled, and tied')

def phase_timeline():
    o = []; x0 = 90; L = 120
    o.append('<text x="10" y="40" class="rowlab">left</text><text x="10" y="80" class="rowlab">right</text>')
    for i in range(4):
        o.append(f'<rect x="{x0 + i * L}" y="25" width="{L - 3}" height="22" rx="4" fill="#81b29a"/>')
        d = i * 7
        o.append(f'<rect x="{x0 + i * (L + 7)}" y="65" width="{L + 4}" height="22" rx="4" fill="#e07a5f" opacity=".9"/>')
    o.append(f'<text x="10" y="112" class="small">Right Mode + SLOWER makes its loop 0.5 % longer per press (hold to keep turning): it slips further behind every cycle.</text>')
    o.append(f'<text x="10" y="128" class="small">Mode + F# (SYNC) snaps both back in line, phasing at 0.</text>')
    return svg(640, 138, '\n'.join(o), 'Phasing: the right loop drifts later each cycle')

def hold_timeline():
    o = []; x0 = 90
    o.append('<text x="10" y="42" class="rowlab">input</text>')
    o.append(f'<rect x="{x0}" y="27" width="480" height="22" rx="4" fill="#ddd"/>')
    o.append(f'<rect x="{x0 + 140}" y="27" width="120" height="22" rx="4" fill="#9c89b8"/>')
    o.append(f'<line x1="{x0 + 260}" y1="18" x2="{x0 + 260}" y2="100" stroke="{ACC}" stroke-dasharray="3 3"/>'
             f'<text x="{x0 + 265}" y="18" class="small" fill="{ACC}">you tap Mode</text>')
    o.append('<text x="10" y="86" class="rowlab">output</text>')
    for i in range(2):
        o.append(f'<rect x="{x0 + 260 + i * 120}" y="71" width="117" height="22" rx="4" fill="#9c89b8"/>')
    o.append(f'<text x="{x0 + 505}" y="86" class="small">… forever</text>')
    o.append(f'<text x="10" y="118" class="small">The last &lt;time&gt; before the tap becomes the loop. It repeats forever: nothing new is recorded and it never fades.</text>')
    return svg(640, 128, '\n'.join(o), 'Hold freezes the last delay time into a loop')

css = '''
:root{--ink:#262626;--muted:#6d6f72;--acc:#c8553d;--sh:#a87400;--euc:#3d6fb6;--bg:#f6f5f1}
*{box-sizing:border-box} body{margin:0;background:var(--bg);color:var(--ink);font:15px/1.55 -apple-system,BlinkMacSystemFont,"Segoe UI",sans-serif}
main{max-width:980px;margin:0 auto;padding:28px 24px 80px}
h1{font-size:30px;margin:0 0 4px} h2{font-size:21px;margin:42px 0 10px;padding-top:12px;border-top:1px solid #e2e0da} h3{font-size:16px;margin:22px 0 6px}
.sub{color:var(--muted);margin:0 0 18px} nav{columns:3;font-size:14px;background:#fff;border:1px solid #e2e0da;border-radius:10px;padding:12px 18px}
nav a{color:var(--ink);text-decoration:none;display:block;padding:2px 0} nav a:hover{color:var(--acc)}
table{border-collapse:collapse;width:100%;margin:8px 0 14px;background:#fff;border-radius:8px;overflow:hidden;font-size:14px}
th,td{text-align:left;padding:7px 10px;border-bottom:1px solid #eeece6;vertical-align:top} th{background:#efede7;font-weight:600}
kbd{display:inline-block;background:#fff;border:1px solid #aaa;border-bottom-width:2px;border-radius:4px;padding:0 5px;font:600 12px/17px ui-monospace,Menlo,monospace}
code,pre{font-family:ui-monospace,Menlo,monospace;font-size:13px} pre{background:#1f1f1f;color:#eee;padding:12px 14px;border-radius:8px;overflow-x:auto;white-space:pre-wrap}
.fig{background:#fff;border:1px solid #e2e0da;border-radius:12px;padding:14px;margin:12px 0} .fig svg{width:100%;height:auto;display:block;margin:0 auto} .fig.keys svg{max-width:600px}
.cap{font-weight:700;text-anchor:middle;font-family:-apple-system,sans-serif} .lab{font-size:10px;font-weight:700;text-anchor:middle}
.kbd{font:600 10px ui-monospace,Menlo,monospace;fill:#555;text-anchor:middle} .plab{font-size:9px;letter-spacing:.08em;fill:#55585c;text-anchor:middle}
.small{font-size:11px;fill:#55585c;text-anchor:start} .call{font-size:12px;font-weight:600} .side{font-size:10px;letter-spacing:.14em;fill:#55585c;text-anchor:middle}
.rowlab{font-size:12px;font-weight:700;fill:#55585c}
.grid2{display:grid;grid-template-columns:1fr 1fr;gap:14px} @media(max-width:760px){.grid2{grid-template-columns:1fr} nav{columns:1}}
.note{background:#fff8e6;border-left:4px solid var(--sh);padding:10px 14px;border-radius:6px;margin:12px 0}
.tag{display:inline-block;font-size:11px;font-weight:700;padding:1px 7px;border-radius:9px;color:#fff;background:var(--acc)} .tag.y{background:var(--sh)} .tag.b{background:var(--euc)}
ol li,ul li{margin:3px 0}
@media print{body{background:#fff} .fig,table,nav{break-inside:avoid} h2{break-before:auto}}
'''

shift_map = keymap(lambda k: SHIFT[k] or '–', LKEYS, 'Keys while Mode is held', lambda k: '#a87400' if SHIFT[k] else None)
euc_map = keymap(lambda k: EUCL[k], LKEYS, 'Keys in Euclid mode', lambda k: '#3d6fb6')
qual_map = keymap(lambda k: QUAL[k] or '', LKEYS, 'Both Modes held: quality on the left keys', lambda k: '#c8553d' if QUAL[k] else None, dim=lambda k: not QUAL[k])
time_map = keymap(lambda k: str(k + 1), LKEYS, 'Keys normally: delay time in beats', None)

body = f'''
<main>
<h1>Dual Looper and Euclid Seq · Mengqi Wingie2</h1>
<p class="sub">Instruction manual for Dual Looper and Euclid Seq, custom firmware for the Meng Qi Wingie2, and its emulator. Two delays that share one tempo, freeze into loops, drift against each other, and chop themselves into Euclidean rhythms.</p>
<nav>
<a href="#start">1. Quick start</a><a href="#panel">2. The panel</a><a href="#time">3. Time and the grid</a><a href="#hold">4. Hold (looping)</a>
<a href="#shift">5. Mode + key functions</a><a href="#phase">6. Phasing (Reich)</a><a href="#euclid">7. Euclid mode</a><a href="#recursive">7b. Recursive Feedback</a><a href="#quality">8. Recording quality</a>
<a href="#recipes">9. Recipes</a><a href="#emu">10. The emulator</a><a href="#flash">11. Flashing and restoring</a><a href="#osc">11b. Video software (OSC)</a><a href="#ref">12. Quick reference</a>
</nav>

<h2 id="start">1. Quick start</h2>
<ol>
<li>Plug headphones into the output, set the <b>SOURCE</b> switch (up = line in, down = built-in mics) and raise <b>VOLUME</b> to about ¾. Raise it slowly the first time.</li>
<li>Set <b>MIX</b> to the middle and <b>DECAY</b> to about half. Play something: you hear echoes 4 beats later (1.6 s at the default 150 bpm).</li>
<li>Press a key on either keyboard to change that side's delay time: key 1 = 1 beat … key 12 = 12 beats.</li>
<li><b>Tap MODE</b> on a side to <b>Hold</b>: what you just played becomes a loop that repeats forever. Tap again to go back to delay.</li>
<li><b>Hold BOTH Mode buttons for 1 second</b> for Euclid mode: both loops get cut into 8 slices and played as rhythms. Do it again for Recursive Feedback, and once more to come back to the looper.</li>
</ol>

<h2 id="panel">2. The panel</h2>
<p>Every control, as it is on the Wingie2. The computer key used in the emulator is in brackets. As in Meng Qi's layout, the <b>top row is the left loop</b> (worked with L.Mode) and the <b>bottom row is the right loop</b> (worked with R.Mode).</p>
<div class="fig">{panel()}</div>
<table>
<tr><th>Control</th><th>On the panel</th><th>What it does here</th><th>Emulator key</th></tr>
<tr><td>Source switch</td><td>top left</td><td>Up = line input, down = built-in microphones</td><td><kbd>I</kbd></td></tr>
<tr><td>L / R Octave</td><td>3-position switches</td><td>Transpose that side's loop or echoes: down = -12 (half speed), middle = normal, up = +12 (double speed)</td><td><kbd>A</kbd>/<kbd>F</kbd> &nbsp; <kbd>K</kbd>/<kbd>L</kbd></td></tr>
<tr><td>L / R Mode</td><td>round buttons</td><td>Tap = Hold on/off (on release). Hold down = shift layer for that side's keys.</td><td><kbd>1</kbd> &nbsp; <kbd>0</kbd></td></tr>
<tr><td>MIX fader</td><td>first fader</td><td>Dry ↔ wet. In the middle both are at full level.</td><td>mouse</td></tr>
<tr><td>DECAY fader</td><td>second fader</td><td>Feedback: 0-99 %, a flat 100 % zone near 88 % of the travel (repeats never fade), above that up to 110 % (repeats grow, soft-limited)</td><td>mouse</td></tr>
<tr><td>Mode + DECAY fader</td><td>hold a Mode, move the second fader</td><td>While that side is held: <b>slide the loop through older audio</b>, keeping its length. Top = the loop as you held it; moving down slides the whole loop (start and end together) back in time, down to the oldest audio still in memory, so it never plays silence. Moves in 1/8-beat steps, at once, and stays on the beat (status shows "window -1 3/8 beats"). Example: press C (1 beat), hold, then hold Mode and move the fader down to scan back through the last few seconds. A fader resting between two steps never flickers back and forth. To turn the start point <i>inside</i> the loop instead, use Mode + E / F (GRID). Feedback doesn't move: it picks up again once the fader passes its old position. Releasing Mode after this doesn't toggle Hold.</td><td>hold the Mode key + mouse</td></tr>
<tr><td>VOLUME fader</td><td>third fader</td><td>Delay feed: how loud the input is recorded into the delay. The dry signal is not affected. 82 % of the travel = 100 %.</td><td>mouse</td></tr>
<tr><td>Keys</td><td>two 12-key rows</td><td>Delay time in beats (or Euclid controls in Euclid mode)</td><td>left (top row) <kbd>Q 2 W 3 E R 5 T 6 Y 7 U</kbd><br>right (bottom row) <kbd>Z S X D C V G B H N J M</kbd></td></tr>
<tr><td>LEDs</td><td>right of the faders</td><td>White = delay, yellow = reverse, purple = Hold, off (red) = stopped. Short flash on every repeat, loop or Euclid hit. While Mode is held, they blink the ping tempo.</td><td>–</td></tr>
</table>
<p>MIDI: notes on channel 1 press the left keys and notes on channel 2 press the right keys (C = key 1 … B = key 12, any octave).</p>

<h2 id="time">3. Time and the grid</h2>
<p>Both sides share one tempo, the <b>ping</b> (150 bpm when it starts). Each side's time is a whole number of beats of that ping, so the two sides always line up on the same grid, like the 4ms DLD.</p>
<div class="fig keys">{time_map}</div>
<ul>
<li><b>Keys 1-12</b>: time in beats. The octave switch doesn't change the time: it transposes that side -12 / 0 / +12. In delay mode you can keep playing into the transposed loop (see REV).</li>
<li><b>Set the ping</b>: hold either Mode and tap key 3 (D) twice. The time between the taps becomes the beat for <b>both</b> sides.</li>
<li>The grid for shifting and randomising is <b>1/8 of a beat</b>.</li>
<li>If a time needs more memory than a side has, it is capped (the emulator's status shows “memory full”). See <a href="#quality">quality</a> for the limits.</li>
</ul>

<h2 id="hold">4. Hold (looping)</h2>
<div class="fig">{hold_timeline()}</div>
<ul>
<li><b>Tap Mode</b>: Hold on/off for that side. It acts on <b>release</b>, and is backdated so the loop ends exactly where you tapped.</li>
<li><b>Tap both Modes together</b> (within 0.15 s): both sides hold (or release) on the same sample, so they start perfectly in sync.</li>
<li>While held, nothing new is recorded and the loop never fades. DECAY does nothing while held. The live input still passes through dry, so turn MIX fully up to hear only the loops.</li>
<li>Changing the time while held changes the loop length on the grid.</li>
</ul>

<h2 id="shift">5. Mode + key functions <span class="tag y">Mode held</span></h2>
<p>Hold a side's Mode button and press a key on the <b>same side</b>. Releasing Mode after using a key does not toggle Hold.</p>
<div class="fig keys">{shift_map}</div>
<table>
<tr><th>Key</th><th>Label</th><th>What it does</th></tr>
<tr><td>1 (C)</td><td>PLAY</td><td>Start / stop this side. Stop: it goes silent and its LED goes off (the status says STOPPED). Start: the loop plays again from the top, at once, so you can drop it back in on a beat.</td></tr>
<tr><td>2 (C#)</td><td>REV</td><td>Reverse playback (delay or loop). In delay mode the last &lt;time&gt; plays backwards like a tape loop and <b>keeps recording</b>: what you play is overdubbed onto the reversed loop every pass, in time, and older layers fade with Feedback. The same happens while the octave switch is at -12 or +12 (the old layers are transposed, new playing keeps its pitch). Uses no extra memory. Works in every quality.</td></tr>
<tr><td>3 (D)</td><td>PING L+R</td><td>Tap twice to set the shared tempo (from either side)</td></tr>
<tr><td>4 (D#)</td><td>CLEAR</td><td>Erase this side's memory. Echoes stop at once; a held loop stays held but silent until you release it.</td></tr>
<tr><td>5 / 6 (E / F)</td><td>&lt;GRID / GRID&gt;</td><td>Hold: move the loop's start point one 1/8 beat earlier / later. The loop's audio stays the same: the start point wraps around inside it (past the end it comes back to the beginning), so there is never a gap. Takes effect at once; the LED flashes.</td></tr>
<tr><td>7 (F#)</td><td>SYNC L+R</td><td>Either Mode. Resets both loops so they line up and start together from where they were held: grid offsets (GRID, RND, fader start), phasing and RND-AUTO all go back to 0 on both sides. Loops held at different moments land on the same beat grid.</td></tr>
<tr><td>8 / 9 (G / G#)</td><td>SLOWER / FASTER</td><td>Phasing (like turning the DLD's Time knob off the grid): this side's loop gets 0.5 % longer / shorter per press, up to ±12 %. Hold the key and it keeps going, like turning a knob. The status shows how many ms it slips per loop.</td></tr>
<tr><td>10 (A)</td><td>RND</td><td>Hold: jump at once to a new random start point, on the 1/8-beat grid and on the beat. The loop plays on from there until you press it again.</td></tr>
<tr><td>11 (A#)</td><td>RND-AUTO</td><td>On/off. Hold: a new random 1/8-beat start point every loop cycle. Euclid: every hit plays a random slice.</td></tr>
<tr><td>12 (B)</td><td>MONO L+R</td><td>Both sides record L+R mixed (shared setting), so they capture the same material</td></tr>
</table>

<h2 id="phase">6. Phasing (Steve Reich style)</h2>
<div class="fig">{phase_timeline()}</div>
<ol>
<li>Mode + key 12 (MONO) so both sides record the same thing.</li>
<li>Set both sides to the same time (e.g. key 4 on both).</li>
<li>Play a phrase, then <b>tap both Modes together</b>: two identical loops, in sync.</li>
<li>Hold the right Mode and press key 8 (G, SLOWER) once or twice, or hold it to turn further. The right loop drifts later every cycle: the phrase phases against itself. At 1 % on a 4-beat loop it slips 16 ms per loop, a full beat in about 25 loops.</li>
<li>Right Mode + key 7 (SYNC) snaps it back.</li>
</ol>

<h2 id="euclid">7. Euclid mode <span class="tag b">both Modes 1 s</span></h2>
<p><b>Hold both Mode buttons for 1 second</b> without pressing a key. Both sides hold (if they weren't already), and each loop is cut into <b>8 equal slices</b>. An 8-step Euclidean rhythm plays them, one step per slice, so the rhythm sits on the loop's own grid. Each side has its own rhythm. Hold both for 1 second again to leave; the loops stay held and play straight.</p>
<div class="fig">{euclid_timeline()}</div>
<div class="fig keys">{euc_map}</div>
<table>
<tr><th>Key (no Mode)</th><th>What it does</th></tr>
<tr><td>1-8 (C to G)</td><td>Number of hits spread evenly over the 8 steps. 8 = the loop plays straight through. 3 = the classic x..x..x. rhythm.</td></tr>
<tr><td>9 (G#) ROT</td><td>Rotate the rhythm one step</td></tr>
<tr><td>10 (A) SHUF</td><td>Play the slices in a random order (kept until you change it)</td></tr>
<tr><td>11 (A#) ORDER</td><td>Slices back in order, rotation reset</td></tr>
<tr><td>12 (B) TIE</td><td>Rests let the last slice ring on instead of muting</td></tr>
</table>
<ul>
<li><b>LEDs in Euclid mode:</b> they flicker yellow when Euclid turns on or off, then light yellow on every hit and go off on rests, so you can see the rhythm. A side you released to sample blinks white fast; it records clean (no old echoes mixed in) until you tap Mode to chop it.</li>
<li>Mode + keys still work: REV plays each slice backwards, RND-AUTO picks a random slice on every hit, and the phasing keys drift the two rhythms apart.</li>
<li>Tap a Mode to release that side and record something new; tap it again and the new loop is chopped.</li>
<li>In Euclid mode the keys no longer set the time; the octave switch still transposes (at -12 the loop and its steps run at half speed).</li>
<li>Different hit counts on the two sides (e.g. 3 and 5) make polyrhythms from the same material.</li>
</ul>

<h2 id="recursive">7b. Recursive Feedback <span class="tag b">both Modes + right B</span></h2>
<p><b>Hold both Mode buttons and press B on the bottom (right) row</b> to get here; the same combo, or both Modes held 1 s, goes back to the Dual Looper. The third mode, after Jaap Vink's feedback patch. Each side is one loop: <b>delay → ring mod → reverb → filter → VCA → back into the delay</b>. An envelope follower watches the loop and turns the VCA down as it gets louder, so the loop regulates itself instead of screaming. Each time the loop swells, a comparator and sample and hold retune the ring mod carrier to a new, free pitch (up to an octave either way), so the sound keeps reorganising itself. A tiny noise floor in the reverb lets the loop grow from almost nothing; the mic or line input gets it going faster.</p>
<table>
<tr><th>Control</th><th>Recursive Feedback</th></tr>
<tr><td>Key</td><td>Carrier pitch, C4 … B4 (top row = left loop, bottom row = right loop)</td></tr>
<tr><td>Octave switch</td><td>Carrier -12 · 0 · +12</td></tr>
<tr><td>Tap Mode</td><td>CLOSE INPUT: the loop plays on its own. Tap both = both sides.</td></tr>
<tr><td>MIX</td><td>Dry input against the loop</td></tr>
<tr><td>DECAY (middle)</td><td>Loop gain: low dies away, high keeps going (held in check by the compressor)</td></tr>
<tr><td>VOLUME (third)</td><td>How much of the input comes in</td></tr>
<tr><td>Mode + middle fader</td><td>Delay time on the 1/8-beat grid. The loop gain stays where it was until the fader passes it again.</td></tr>
<tr><td>Mode + MIX fader</td><td>Ring mod amount: bottom = plain echo, top = full ring mod on every pass (starts at 50%). Mix stays where it was until the fader passes it again.</td></tr>
<tr><td>Mode + third fader</td><td>Reverb amount in the loop (starts at 60%). The input feed stays where it was until the fader passes it again.</td></tr>
<tr><td>Mode + E</td><td>COMP: compression light → medium → hard → max (starts at medium). Light lets the loop get loud and saturate; max keeps it quiet and tight.</td></tr>
<tr><td>Mode + F</td><td>FILTER: the keys switch to playing a resonant filter inside the loop (LED purple). Key 1-12 = overtone 1-12 of the carrier note (key 2 = an octave up, 3 = an octave and a fifth, 4 = two octaves...). Press the same key again to open the filter. Mode + F again = keys set the carrier.</td></tr>
<tr><td>Mode + G</td><td>GLIDE: how slowly the filter moves to a new overtone: 2 s → 20 s → 60 s (starts at 20 s).</td></tr>
<tr><td>Mode + C</td><td>PLAY: loop on/off (off = LED off)</td></tr>
<tr><td>Mode + D#</td><td>CLEAR: silence the loop</td></tr>
<tr><td>Mode + A</td><td>RND: retune the carrier now</td></tr>
<tr><td>Mode + B</td><td>MONO L+R. On by default in Recursive: both sides get the same input (L+R mixed). Tap for stereo. Separate from the looper's MONO setting.</td></tr>
</table>
<p><b>Slow filter drones, after Éliane Radigue.</b> Radigue set her ARP 2500's oscillators once for a whole piece and made every change by hand, slowly, with filters picking out partials of the sound. To get there: turn the ring mod down (Mode + MIX fader), pick a carrier note, press Mode + F, then press an overtone key and let the filter glide (Mode + G for 60 s). Only the partials near the filter keep feeding back, so the loop settles into a singing overtone of the drone. Overtones 2, 3, 4 and 6 give octaves and fifths; 5 and 7 give the more unusual thirds and sevenths. Move to a new overtone every minute or two.</p>
<ul>
<li><b>Starts fresh:</b> entering Recursive Feedback erases the looper's loops, and all of the memory becomes the delay (up to about 1.5 s per side). Going back to the Dual Looper starts fresh too: the recursive sound fades out over 1.5 s, then the looper starts recording (the first echo comes one delay time later).</li>
<li><b>LEDs:</b> both flicker purple on entering. Then yellow = running, white = the compressor is working hard, a short white blink = the carrier retuned, off = stopped. While you hold Mode it shows purple (red only if that loop is stopped).</li>
<li>Both Modes + key (quality) does nothing here, because the memory is in use.</li>
</ul>

<h2 id="quality">8. Recording quality</h2>
<p>Hold <b>both</b> Mode buttons and press one of the first five keys of the <b>top row</b> (left loop). This clears both memories.</p>
<div class="fig keys">{qual_map}</div>
<table>
<tr><th>Left key</th><th>Quality</th><th>Max per side on this Wingie2 (136 KB)</th></tr>
<tr><td>1 (C)</td><td>22 kHz 8-bit (default, best for short loops)</td><td>3.0 s</td></tr>
<tr><td>2 (C#)</td><td>11 kHz 8-bit</td><td>5.9 s</td></tr>
<tr><td>3 (D)</td><td>8.8 kHz 8-bit</td><td>7.4 s</td></tr>
<tr><td>4 (D#)</td><td>22 kHz 4-bit ADPCM</td><td>5.3 s</td></tr>
<tr><td>5 (E)</td><td>11 kHz 4-bit ADPCM (longest)</td><td>10.5 s</td></tr>
</table>
<div class="note">The both-Mode gestures don't clash: a <b>quick tap</b> of both = hold both; both held + a <b>left key 1-5</b> = quality; both held + <b>right B</b> = Recursive Feedback; both held <b>1 second</b> with no key = Dual Looper ↔ Euclid.</div>

<h2 id="recipes">9. Recipes</h2>
<h3>Infinite drone bed</h3><p>DECAY in the 100 % zone, MIX at ¾. Play a chord, let it build, then tap Mode to hold it. Play over it with MIX lowered.</p>
<h3>Polyrhythmic delay</h3><p>Left key 4, right key 3 (4 against 3 beats). DECAY around 60 %. Play short notes.</p>
<h3>Shifting loop</h3><p>Hold a loop, then Mode + 11 (A#, RND-AUTO): every cycle starts at a different 1/8-beat step, always on the grid.</p>
<h3>Chopped break</h3><p>Hold a drum loop, hold both Modes 1 s, press 5 (5 hits), then SHUF a few times until it grooves. TIE on for a smoother feel.</p>
<h3>Slow Reich drift on a rhythm</h3><p>In Euclid mode, set the same material and hits on both sides, then hold SLOWER on one side for a moment.</p>

<h2 id="emu">10. The emulator</h2>
<p>Run <code>tools/run_emulator.sh</code> in the project folder; it opens the page in your browser. Click <b>Start audio</b>. The page is laid out like the panel above, with the same labels and the computer keys under each control. Hold a Mode key (<kbd>1</kbd> or <kbd>0</kbd>) and the yellow labels on that keyboard light up. In Euclid mode the keys turn gold, show their Euclid functions, and an EUCLID badge appears.</p>
<p>The LINE/MIC switch picks a built-in test source (pattern, sine tones or an audio file) or your computer's mic (use headphones). The RAM box is set to 136 KB, the amount this Wingie2 reports, so loop limits match the hardware.</p>

<h2 id="flash">11. Flashing and restoring</h2>
<p>In Terminal, from the project folder (<code>~/Desktop/Software/Mengqi_wingie2</code>):</p>
<pre>brew install esptool                       # once
ls /dev/cu.*                               # plug the Wingie2 in; find usbserial-…
PORT=/dev/cu.usbserial-10                  # your port
cd dist
esptool --chip esp32 --port $PORT --baud 115200 read-flash 0 0x400000 wingie2-stock-backup.bin   # backup, ~6 min
esptool --chip esp32 --port $PORT --baud 460800 write-flash --flash-mode dio --flash-freq 80m --flash-size 4MB \\
  0x1000 bootloader.bin 0x8000 partitions.bin 0xe000 boot_app0.bin 0x10000 Wingie2App.bin</pre>
<p>If the OSC bridge is running, stop it first (Ctrl-C, or <code>bash tools/osc_bridge_autostart.sh stop</code>): it holds the USB port. Updates only need the app: <code>esptool --chip esp32 --port $PORT --baud 460800 write-flash 0x10000 Wingie2App.bin</code></p>
<p>Check it is running (type <code>info</code> or <code>status</code>, quit with Ctrl-]):</p>
<pre>$(brew --prefix esptool)/libexec/bin/python -m serial.tools.miniterm --rts 0 --dtr 0 $PORT 115200</pre>
<p><b>Back to the stock firmware</b>: Meng Qi's web flasher at <a href="https://wingie.wingpinger.com">wingie.wingpinger.com</a>, or write your backup: <code>esptool --chip esp32 --port $PORT write-flash 0 wingie2-stock-backup.bin</code>. Nothing is written at 0x9000, where the stock firmware keeps its saved settings.</p>
<p>After changing the code: <code>tests/run_tests.sh</code>, then <code>tools/build_firmware.sh $PORT</code> (arduino-cli, ESP32 core 2.0.4).</p>

<h2 id="osc">11b. Controlling video software (OSC over USB)</h2>
<p>The Wingie2 can stream every key, Mode button, fader, switch, LED, its sound levels and loop positions over the USB cable. A small bridge on the Mac turns that into OSC for TouchDesigner (or any OSC software). Close miniterm first, then:</p>
<pre>$(brew --prefix esptool)/libexec/bin/python tools/wingie_osc_bridge.py</pre>
<p>Add <code>--print</code> to see every message. Ctrl-C quits. In TouchDesigner add an <b>OSC In CHOP</b> with Network Port 7000 and an empty Local Address (or 127.0.0.1); the status text arrives in an <b>OSC In DAT</b>.</p>
<p><b>Always on:</b> <code>bash tools/osc_bridge_autostart.sh install</code> runs the bridge in the background at every login; it finds the Wingie2 when you plug it in. Before flashing or using miniterm: <code>bash tools/osc_bridge_autostart.sh stop</code>, afterwards <code>bash tools/osc_bridge_autostart.sh start</code>. <code>… log</code> shows what it prints, <code>… uninstall</code> removes it.</p>
<p><b>Console log:</b> the bridge saves every key, Mode press, switch and MIDI note the Wingie2 reads, with the time, in <code>~/Library/Logs/wingie2_console.log</code> (the last hour). Watch it live with <code>bash tools/osc_bridge_autostart.sh log</code>. If the loop changes by itself, save the last 10 minutes to the Desktop and send it:</p>
<pre>$(brew --prefix esptool)/libexec/bin/python tools/wingie_osc_bridge.py --last 10 > ~/Desktop/wingie_log.txt</pre>
<table><tr><th>address</th><th>value</th></tr>
<tr><td>/wingie/L/key/C … /wingie/R/key/B (Cs = C#)</td><td>1 pressed, 0 released</td></tr>
<tr><td>/wingie/L/mode, /wingie/R/mode</td><td>1 held, 0 released</td></tr>
<tr><td>/wingie/L/oct, /wingie/R/oct</td><td>-1, 0, 1</td></tr>
<tr><td>/wingie/fader/mix, /decay, /volume</td><td>0..1</td></tr>
<tr><td>/wingie/source</td><td>0 mic, 1 line</td></tr>
<tr><td>/wingie/appmode</td><td>0 Dual Looper, 1 Euclid, 2 Recursive</td></tr>
<tr><td>/wingie/L/led, /wingie/R/led</td><td>0 red, 1 purple, 2 yellow, 3 white</td></tr>
<tr><td>/wingie/L/in, /R/in, /L/out, /R/out</td><td>peak level 0..1, 30 times a second</td></tr>
<tr><td>/wingie/L/pos, /wingie/R/pos</td><td>loop position 0..1, 30 times a second</td></tr>
<tr><td>/wingie/L/status, /wingie/R/status</td><td>status text, twice a second</td></tr>
<tr><td>/wingie/L/step, /wingie/R/step</td><td>Euclid step 0..7 (-1 = not in Euclid)</td></tr>
<tr><td>/wingie/L/chop, /wingie/R/chop</td><td>loop slice playing, 0..1 (slice 0 = 0, slice 7 = 1), holds during rests</td></tr>
<tr><td>/wingie/L/chopnum, /wingie/R/chopnum</td><td>slice number 0..7, -1 = rest</td></tr>
<tr><td>/wingie/L/hit, /wingie/R/hit</td><td>1 while a slice plays, 0 on a rest</td></tr></table>

<h2 id="ref">12. Quick reference</h2>
<table>
<tr><th>Do this</th><th>Get this</th></tr>
<tr><td>Key</td><td>Time 1-12 beats (Euclid: hits / ROT / SHUF / ORDER / TIE)</td></tr>
<tr><td>Octave switch</td><td>Transpose -12 · 0 · +12</td></tr>
<tr><td>Tap Mode</td><td>Hold on/off (that side)</td></tr>
<tr><td>Tap both Modes</td><td>Hold on/off, both sides on the same sample</td></tr>
<tr><td>Mode + key</td><td>PLAY · REV · PING · CLEAR · &lt;GRID · GRID&gt; · SYNC · SLOWER · FASTER · RND · RND-AUTO · MONO</td></tr>
<tr><td>Both Modes + left key 1-5</td><td>Recording quality (clears memory)</td></tr>
<tr><td>Both Modes held 1 s</td><td>Dual Looper ↔ Euclid (from Recursive: back to the Dual Looper)</td></tr>
<tr><td>Both Modes + right B</td><td>Recursive Feedback on / off</td></tr>
<tr><td>MIX · DECAY · VOLUME</td><td>Dry/wet · Feedback · Delay feed</td></tr>
</table>
<p class="sub" style="margin-top:30px">Based on the 4ms Dual Looping Delay idea, running on Meng Qi's Wingie2 hardware. Firmware and emulator: Mengqi_wingie2 project, December 2026.</p>
</main>
'''
out = f'<!DOCTYPE html>\n<html lang="en"><head><meta charset="utf-8"><meta name="viewport" content="width=device-width, initial-scale=1"><title>Dual Looper and Euclid Seq for Mengqi Wingie2 · Manual</title><style>{css}</style></head><body>{body}</body></html>\n'
import os; open(os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', 'docs', 'manual.html'), 'w').write(out)
print(len(out))
