#!/usr/bin/env python3
"""Makes docs/Recursive-Feedback-manual.pdf from manual.md.
Needs pandoc, pdftotext (poppler), node with playwright, and the JetBrains Mono font.  Run: python3 build.py"""
import base64, html, pathlib, re, subprocess, tempfile

here = pathlib.Path(__file__).resolve().parent
out = here.parent / "Recursive-Feedback-manual.pdf"
YELLOW, W, H = "#f6ee74", 1040, 770

# the numbers on the picture of the screen: x, y in the plugin's own units
MARKS = {1: (92, 42), 2: (700, 41), 3: (686, 376), 4: (686, 427), 5: (728, 458), 6: (796, 458), 29: (864, 458), 7: (921, 450), 8: (957, 450), 9: (993, 450),
         10: (57, 547), 11: (180, 555), 26: (299, 547), 28: (357, 547), 27: (877, 563), 12: (983, 563), 25: (1019, 73), 31: (1019, 140),
         13: (49, 632), 14: (359, 632), 15: (49, 688), 16: (359, 688), 17: (467, 648), 18: (467, 684), 19: (467, 720), 30: (754, 645), 20: (789, 632),
         21: (803, 688), 22: (861, 688), 23: (919, 688), 24: (977, 688)}

def picture(name): return "data:image/png;base64," + base64.b64encode((here / "images" / name).read_bytes()).decode()

def screen():
    dots = "".join(f'<circle cx="{x}" cy="{y}" r="10" fill="#fff"/><text x="{x}" y="{y + 4}" text-anchor="middle" font-family="JetBrains Mono, Menlo, monospace" font-weight="700" font-size="11" fill="#2b2825">{n}</text>' for n, (x, y) in MARKS.items())
    return f'<figure><svg viewBox="0 0 {W} {H}"><image href="{picture("plain.png")}" width="{W}" height="{H}"/>{dots}</svg><figcaption>The screen without words. The numbers are used in the rest of this manual</figcaption></figure>'

def cover():
    # slanted frames, each inside the last
    lines, x, y, s = [], 2.0, 2.0, 470.0
    while s > 34:
        d = s * .075 * (1 if len(lines) % 2 else -1)
        a, b = (x, y), (x + d, y + abs(d))
        inner = s - abs(d)
        q = lambda p, k: f"M{p[0]:.1f},{p[1]:.1f}h{k:.1f}v{k:.1f}h{-k:.1f}z"
        ox = x if d > 0 else x + abs(d)
        ix = x + abs(d) if d > 0 else x
        lines.append(q((ox, y), inner) + q((ix, y + abs(d)), inner) + "".join(f"M{ox + i * inner:.1f},{y + j * inner:.1f}L{ix + i * inner:.1f},{y + abs(d) + j * inner:.1f}" for i in (0, 1) for j in (0, 1)))
        x += s * .145; y += s * .145; s *= .71
    return f'<section class="cover"><h1>Recursive Feedback</h1><p>Manual, version 3.0<br>Mac app and plugin</p><svg viewBox="0 0 474 474"><path d="{"".join(lines)}" fill="none" stroke="{YELLOW}" stroke-width="1"/></svg></section>'

md = (here / "manual.md").read_text()
def body(pages):
    t = md.replace("{{screen}}", screen())
    t = re.sub(r"\{\{p:(.+?)\}\}", lambda m: str(pages.get(m[1], 0)), t)
    t = subprocess.run(["pandoc", "-f", "markdown-implicit_figures+pipe_tables-smart", "-t", "html5", "--wrap=none"], input=t, text=True, capture_output=True, check=True).stdout
    t = re.sub(r"<colgroup>.*?</colgroup>", "", t, flags=re.S)
    t = re.sub(r'<p><img[^>]*?src="images/(\w+\.png)"[^>]*?alt="(.*?)"[^>]*?/?></p>', lambda m: f'<figure class="{"half" if m[1] == "outputs.png" else "most" if m[1] == "midi.png" else "full"}"><img src="{picture(m[1])}"><figcaption>{m[2]}</figcaption></figure>', t)
    for name in NEW_PAGE: t, n = re.subn(rf'<h2( id="[^"]*")>(?={name})', r'<h2\1 class="new">', t); assert n, name
    def kind(m):
        th = re.findall(r"<th[^>]*>(.*?)</th>", m[0])
        return m[0].replace("<table>", f'<table class="{"key" if th[0] == "Number" else "last" if th[-1] == "Starts at" else "many" if len(th) > 3 else ""}">', 1)
    t = re.sub(r"<table>.*?</thead>", kind, t, flags=re.S)
    return t
NEW_PAGE = ["First sound", "The screen", "The Blippoo", "Where each loop", "The plugin in", "Things to try"]

def page(pages):
    t = body(pages); heads = re.findall(r'<h([23]) id="([^"]*)"[^>]*>(.*?)</h', t)
    toc = '<section class="toc"><h2>Contents</h2>' + "".join(f'<a href="#{i}"{" class=sub" if l == "3" else ""}><span>{n}</span><span>{pages.get(html.unescape(n), "")}</span></a>' for l, i, n in heads if l == "2" or n in SUBS) + "</section>"
    intro, rest = t.split("<h2", 1)
    return [html.unescape(n) for l, _, n in heads if l == "2"] + SUBS, f'<!doctype html><html lang="en"><meta charset="utf-8"><title>Recursive Feedback manual</title><style>{(here / "style.css").read_text()}</style>{cover()}{intro}{toc}<h2{rest}</html>'
SUBS = ["The low pass gate", "Scales", "The rungler moves the pins", "Mono and stereo", "Each loop on its own track"]

def render(text):
    with tempfile.TemporaryDirectory() as d:
        f = pathlib.Path(d) / "manual.html"; f.write_text(text)
        js = "const {chromium}=require('playwright');(async()=>{const b=await chromium.launch();const p=await b.newPage();await p.goto('file://'+process.argv[1]);await p.pdf({path:process.argv[2],preferCSSPageSize:true,printBackground:true,outline:true,tagged:true});await b.close()})()"
        subprocess.run(["node", "-e", js, str(f), str(out)], check=True)
    return subprocess.run(["pdftotext", "-layout", str(out), "-"], capture_output=True, text=True, check=True).stdout.split("\f")

names, text = page({})
sheets = render(text)
where = {n: next(i for i, s in enumerate(sheets, 1) if i > 2 and re.search(rf"^\s*{re.escape(n)}\s*$", s, re.M)) for n in names}
again = render(page(where)[1])
assert len(again) == len(sheets), "the page numbers moved"
print(out, len(again) - 1, "pages", out.stat().st_size // 1024, "KB")
