#include "Editor.h"

using namespace juce;
using look::line; using look::ground;

static const char *const kNotes[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
static StringArray notes() { return StringArray(kNotes, 12); }
static StringArray kinds() { return {"auto", "tone", "pitch", "level", "time", "feed"}; }
static String pct(double v) { return String(roundToInt(v * 100)) + " %"; }
static String who(int i, bool start = false) { return i == kBox ? (start ? "The Blippoo" : "the Blippoo") : (start ? "Loop " : "loop ") + String(i + 1); }

// ------------------------------------------------------------------ look
Font look::font(float points) {
  static const String name = Font::findAllTypefaceNames().contains("Courier New") ? "Courier New" : Font::getDefaultMonospacedFontName();
  return Font(FontOptions(name, points, Font::bold)).withPointHeight(points);
}
void look::art(Graphics &g, const String &name, Rectangle<float> box, Colour c) {
  struct Art { const char *name, *lines, *full; };
  static const Art arts[] = {
    {"play", "", "M4 2 L14 8 L4 14Z"}, {"stop", "", "M3 3H13V13H3Z"}, {"auto", "", "M3 3H13V13H3Z"},
    {"tone", "M1 8C3 1 6 1 8 8C10 15 13 15 15 8", ""}, {"pitch", "M1 12 L5 4 L9 12 L13 4 L15 8", ""}, {"level", "M2 3V13H14Z", ""}, {"time", "M2 3V13M5 3V13M9 3V13M14 3V13", ""}, {"feed", "M1 8H14M9 3 L14 8 L9 13", ""},
    {"ring", "M3 3H13V13H3ZM11 1 L13 3 L11 5", ""}, {"pairs", "M1 5H5V11H1ZM11 5H15V11H11ZM5 8H11", ""}, {"all", "M2 2H14V14H2ZM2 2 L14 14M14 2 L2 14", ""}, {"own", "M2 14 L4 9 L11 2 L14 5 L7 12Z", ""},
    {"fade", "M1 4C8 4 8 12 15 12M1 12C8 12 8 4 15 4", ""}, {"mix", "M2 4 L8 8 L2 12M2 8H14", ""}, {"each", "M2 3H14M2 8H14M2 13H14", "M12 1 L15 3 L12 5ZM12 6 L15 8 L12 10ZM12 11 L15 13 L12 15Z"},
    {"each2", "M2 3H14M2 6H14M2 10H14M2 13H14", ""}, {"out", "M9 3H3V13H9M6 8H15M11 4 L15 8 L11 12", ""}, {"power", "M5 4A5.5 5.5 0 1 0 11 4M8 1V8", ""},
    {"loop", "M3 5H13V13H3V5L6 2M3 5 L6 8", ""}, {"input", "M1 8H9M5 4 L9 8 L5 12M13 2V14", ""}, {"retune", "M8 1 L15 8 L8 15 L1 8Z", ""}, {"clear", "M3 3 L13 13M13 3 L3 13", ""},
    {"midi", "M1 8A7 7 0 1 1 15 8A7 7 0 1 1 1 8Z", "M3 7H5.4V9.4H3ZM10.6 7H13V9.4H10.6ZM6.8 3H9.2V5.4H6.8Z"}};
  const auto t = AffineTransform::scale(box.getWidth() / 16.f).translated(box.getX(), box.getY());
  g.setColour(c);
  for (auto &a : arts) if (name == a.name) {
    if (*a.lines) g.strokePath(Drawable::parseSVGPath(a.lines), PathStrokeType(1.3f), t);
    if (*a.full) g.fillPath(Drawable::parseSVGPath(a.full), t);
    return;
  }
}
void look::pin(Graphics &g, int kind, Point<float> c, float size, Colour head, Colour cut) {
  g.setColour(head); const float r = size * 7.3f / 16.f; g.fillEllipse(Rectangle<float>(2 * r, 2 * r).withCentre(c));
  if (kind > rfp::AUTO) art(g, kinds()[kind - 1], Rectangle<float>(size * .575f, size * .575f).withCentre(c), cut);
}
static void ring(Graphics &g, Point<float> c, float d, bool dashed = false) {
  Path p; p.addEllipse(Rectangle<float>(d, d).withCentre(c));
  if (dashed) { const float dash[] = {3.f, 2.6f}; PathStrokeType(1.2f).createDashedStroke(p, Path(p), dash, 2); g.fillPath(p); }
  else g.strokePath(p, PathStrokeType(1.2f));
}
static void dashedLine(Graphics &g, float x0, float y0, float x1, float y1) { const float dash[] = {3.f, 3.f}; g.drawDashedLine({x0, y0, x1, y1}, dash, 2, 1.f); }

Style::Style() {
  setColour(PopupMenu::backgroundColourId, ground); setColour(PopupMenu::textColourId, line); setColour(PopupMenu::headerTextColourId, line);
  setColour(PopupMenu::highlightedBackgroundColourId, line); setColour(PopupMenu::highlightedTextColourId, ground);
}
static TextLayout tip(const String &t) { AttributedString a; a.append(t, look::font(11.5f), ground); a.setLineSpacing(2.f); TextLayout l; l.createLayout(a, 320.f); return l; }
Rectangle<int> Style::getTooltipBounds(const String &t, Point<int> at, Rectangle<int> area) {
  const auto l = tip(t);
  return Rectangle<int>(at.x + 12, at.y + 16, (int)std::ceil(l.getWidth()) + 20, (int)std::ceil(l.getHeight()) + 16).constrainedWithin(area);
}
void Style::drawTooltip(Graphics &g, const String &t, int w, int h) { g.fillAll(line); tip(t).draw(g, Rectangle<int>(0, 0, w, h).reduced(10, 8).toFloat()); }

static bool worded(const Component *c) { for (; c; c = c->getParentComponent()) if (auto *p = dynamic_cast<const Panel *>(c)) return p->p.words; return false; }

void Word::paint(Graphics &g) { g.setColour(line); g.setFont(look::font(points_)); g.drawMultiLineText(now_, 0, roundToInt(points_), getWidth(), where_, 3.f); }

// ------------------------------------------------------------------ buttons and cells
void Push::step() {
  const bool on = on_ && on_(); const String now = (picture ? picture() : String()) + "/" + (label ? label() : String());
  if (on != lit_ || now != was_) { lit_ = on; was_ = now; repaint(); }
}
void Push::paintButton(Graphics &g, bool over, bool down) {
  const auto r = getLocalBounds().toFloat().reduced(0.6f); const bool on = lit_ || down;
  if (on) { g.setColour(line); g.fillRect(r); } else if (over) { g.setColour(line.withAlpha(.2f)); g.fillRect(r); }
  g.setColour(line); g.drawRect(r, 1.2f);
  const String pic = picture ? picture() : picture_;
  if (pic.isNotEmpty()) { look::art(g, pic, Rectangle<float>(16, 16).withCentre(r.getCentre()), on ? ground : line); return; }
  if (!always && !worded(this)) return;
  g.setColour(on ? ground : line); g.setFont(look::font(getHeight() < 22 ? 11.f : 12.f)); g.drawText(label ? label() : getName(), getLocalBounds().reduced(4, 0), Justification::centred, true);
}
Rectangle<float> Cells::cell(int i) const {
  const int n = names_.size(); const float w = (float)getWidth(), first = firstWidth > 0 ? firstWidth : w / (float)n, rest = (w - first) / (float)jmax(1, n - 1);
  return {i ? first + rest * (float)(i - 1) : 0.f, 0.f, i ? rest : first, (float)getHeight()};
}
int Cells::at(Point<float> q) const { for (int i = 0; i < names_.size(); i++) if (cell(i).contains(q)) return i; return -1; }
void Cells::paint(Graphics &g) {
  const bool words = worded(this);
  for (int i = 0; i < names_.size(); i++) {
    const auto r = cell(i); const bool on = i == now_, dark = piano && names_[i].containsChar('#');
    if (on || dark || i == over_) { g.setColour(line.withAlpha(on ? 1.f : .22f)); g.fillRect(r); }
    if (i) { g.setColour(line); g.fillRect(r.getX() - .6f, 0.f, 1.2f, r.getHeight()); }
    if (pins) look::pin(g, i + 1, r.getCentre(), 18.f, on ? ground : line, on ? line : ground);
    else if (pictures_.size()) look::art(g, pictures_[i], Rectangle<float>(14, 14).withCentre(r.getCentre()), on ? ground : line);
    else if (words) { g.setColour(on ? ground : line); g.setFont(look::font()); g.drawText(names_[i], r, Justification::centred, false); }
  }
  g.setColour(line); g.drawRect(getLocalBounds().toFloat(), 1.2f);
}
void Cells::mouseDown(const MouseEvent &e) { if (const int i = at(e.position); i >= 0) { set_(i); step(); } }

// ------------------------------------------------------------------ knobs and sliders
Turn::Turn(Processor &p, const String &title, SliderStyle s) : Slider(s, NoTextBox), p_(p) {
  setTitle(title); setMouseDragSensitivity(200); setWantsKeyboardFocus(false);
  setRotaryParameters(MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
}
void Turn::to(const String &name) {
  if (pid == name) return;
  pid = name; tie_.reset(); tie_ = std::make_unique<AudioProcessorValueTreeState::SliderAttachment>(p_.params, name, *this);
  if (auto *q = p_.params.getParameter(name)) setDoubleClickReturnValue(true, q->convertFrom0to1(q->getDefaultValue()));
}
void Turn::paint(Graphics &g) {
  const float v = (float)valueToProportionOfLength(getValue()); const auto b = getLocalBounds().toFloat();
  g.setColour(line);
  if (isRotary()) {
    const float z = b.getWidth() / 72.f, pi = MathConstants<float>::pi, a = pi * (1.25f + 1.5f * v); const auto c = b.getCentre();
    g.drawEllipse(Rectangle<float>(48 * z, 48 * z).withCentre(c), 1.3f);
    g.drawLine({c, c.getPointOnCircumference(24 * z, a)}, 1.3f);
    if (v > 0) { Path p; p.addCentredArc(c.x, c.y, 33 * z, 33 * z, 0, pi * 1.25f, a, true); g.strokePath(p, PathStrokeType(2.6f)); }
    return;
  }
  const float grab = isMouseOverOrDragging() ? 15.f : 13.f;
  if (isVertical()) { const float y = b.getBottom() - 6.5f - v * (b.getHeight() - 13.f), x = b.getCentreX(); g.fillRect(x - .65f, 0.f, 1.3f, b.getHeight()); g.fillRect(Rectangle<float>(grab, grab).withCentre({x, y})); }
  else { const float x = 6.5f + v * (b.getWidth() - 13.f), y = b.getCentreY(); g.fillRect(0.f, y - .65f, b.getWidth(), 1.3f); g.fillRect(Rectangle<float>(grab, grab).withCentre({x, y})); }
}

// ------------------------------------------------------------------ a loop
LoopView::LoopView(Panel &p, int s) : Button("loop " + String(s + 1)), panel_(p), s_(s) { onClick = [this] { panel_.openLoop(s_); }; }
void LoopView::step() {
  const auto &t = panel_.p.meters(s_).trace; double sig = t.pass.load() * 100.0 + t.bin.load();
  const int row = (int)((t.pass.load() % rfp::Trace::kRings) * rfp::Trace::kBins);
  float sum = 0; for (int b = 0; b < rfp::Trace::kBins; b += 3) sum += t.level[(size_t)(row + b)].load(std::memory_order_relaxed);
  sig = sum < 1e-4f && std::abs(was_ - std::floor(was_)) < 1e-9 ? 0 : sig + sum * 1e-3 + 0.5;                 // silent: stand still after one last picture
  sig += 1e9 * ((panel_.loop == s_) + 2 * (panel_.overFrom == s_ || panel_.overTo == s_) + 4 * panel_.p.words + 8 * (panel_.p.get(id::of(s_, id::on)) > .5f));
  if (sig != was_) { was_ = sig; repaint(); }
}
void LoopView::paintButton(Graphics &g, bool over, bool) {
  const float z = (float)getWidth(), mid = z / 2; const int rings = z > 200 ? 9 : z > 160 ? 7 : 5;
  const bool lit = panel_.loop == s_ || panel_.overFrom == s_ || panel_.overTo == s_;
  // two boxes seen from an angle, one inside the other, leaning opposite ways
  auto box = [&](float x, float y, float q, float dx, float dy, float w) {
    g.drawRect(x - w / 2, y - w / 2, q + w, q + w, w); g.drawRect(x + dx - w / 2, y + dy - w / 2, q + w, q + w, w);
    for (auto [i, j] : {std::pair{0.f, 0.f}, {q, 0.f}, {0.f, q}, {q, q}}) g.drawLine(x + i, y + j, x + i + dx, y + j + dy, w);
  };
  g.setColour(line);
  const float o = z * .075f, q = z * .7f, q0 = (z - q - o * .5f) / 2;
  box(1.5f, o + .5f, z - o - 3, o, -o + 1, lit ? 2.6f : over ? 1.7f : 1.1f);
  box(q0, q0, q, o * .5f, o * .5f, 1.1f);
  // the trips: the louder, the further the line swings out
  const auto &t = panel_.p.meters(s_).trace; const uint32_t pass = t.pass.load(); const int at = t.bin.load();
  const float R = z * .3f, r0 = z * .075f, dr = (R - r0) / (float)rings;
  for (int i = 0; i < rings; i++) {
    const uint32_t row = ((pass - (uint32_t)i) % rfp::Trace::kRings) * (uint32_t)rfp::Trace::kBins; const float r = r0 + dr * ((float)i + .6f); const int end = i ? 96 : at + 1;
    float top = 0; Path p;
    for (int b = 0; b <= end; b++) {
      const float amp = std::sqrt(jlimit(0.f, 1.f, t.level[row + (uint32_t)jmin(b, 95)].load(std::memory_order_relaxed) * .8f)); top = jmax(top, amp);
      const int side = (b / 24) % 4; const float f = (float)(b % 24) / 24.f * 2 - 1, w = r + (b & 1 ? 1.f : -.35f) * amp * dr * .95f;
      const Point<float> v = side == 0 ? Point<float>(f * r, -w) : side == 1 ? Point<float>(w, f * r) : side == 2 ? Point<float>(-f * r, w) : Point<float>(-w, -f * r);
      if (b) p.lineTo(v.translated(mid, mid)); else p.startNewSubPath(v.translated(mid, mid));
    }
    if (i) p.closeSubPath();
    g.setColour(line.withAlpha((.22f + .78f * jmin(1.f, top * 2.5f)) * (1.f - .4f * (float)i / (float)rings)));
    g.strokePath(p, PathStrokeType(1.1f));
  }
  g.setColour(line); const float e = z * .035f; const auto dot = Rectangle<float>(2 * e, 2 * e).withCentre({mid, mid});
  if (panel_.p.words) { g.setFont(look::font(13.f)); g.drawText(String(s_ + 1), Rectangle<float>(30, 16).withCentre({mid, mid}), Justification::centred, false); }
  else if (panel_.p.get(id::of(s_, id::on)) > .5f) g.fillRect(dot); else g.drawRect(dot, 1.3f);          // full = on
}

// ------------------------------------------------------------------ the pin board
Board::Board(Panel &p) : panel_(p), p_(p.p) { setTitle("pin board"); }
int Board::size() const { return p_.loops() + (p_.blipOn() ? 1 : 0); }
int Board::node(int i) const { return i >= p_.loops() ? kBox : i; }
Rectangle<float> Board::cell(int a, int b) const {
  const int n = p_.loops(); const float w = (float)getWidth() / (float)size();
  return {w * (float)jmin(b, n), w * (float)jmin(a, n), w, w};
}
bool Board::at(Point<float> q, int &a, int &b) const {
  const int n = size(), i = (int)std::floor(q.y / (float)getHeight() * (float)n), j = (int)std::floor(q.x / (float)getWidth() * (float)n);
  if (i < 0 || j < 0 || i >= n || j >= n || i == j) return false;
  a = node(i); b = node(j); return true;
}
void Board::step() {
  String s; s << size() << panel_.overFrom << panel_.overTo;
  for (int i = 0; i < size(); i++) for (int j = 0; j < size(); j++) { const auto a = p_.pin(node(i), node(j)), b = p_.pinNow(node(i), node(j)); s << a.kind << b.kind << ' ' << roundToInt(a.amount * 100) << ' ' << roundToInt(b.amount * 20); }
  if (s != was_) { was_ = s; repaint(); }
}
void Board::paint(Graphics &g) {
  const int n = size(); const float w = (float)getWidth() / (float)n, big = jmin(34.f, w * .8f), all = (float)getWidth();
  g.setColour(line); g.drawRect(getLocalBounds().toFloat(), 1.2f);
  if (p_.blipOn()) { const float x = w * (float)p_.loops(); dashedLine(g, x, 0, x, all); dashedLine(g, 0, x, all, x); }
  if (panel_.overFrom >= 0) { const auto c = cell(panel_.overFrom, panel_.overTo).getCentre(); g.setColour(line.withAlpha(.55f)); g.fillRect(0.f, c.y - .5f, all, 1.f); g.fillRect(c.x - .5f, 0.f, 1.f, all); }
  for (int i = 0; i < n; i++) for (int j = 0; j < n; j++) {
    const int a = node(i), b = node(j); const auto c = cell(a, b).getCentre();
    if (i == j) { g.setColour(line.withAlpha(.6f)); g.fillEllipse(Rectangle<float>(3, 3).withCentre(c)); continue; }
    const Pin mine = p_.pin(a, b); Pin now = held_ ? mine : p_.pinNow(a, b); if (now.amount < .05f) now.kind = rfp::OFF;
    const bool over = a == panel_.overFrom && b == panel_.overTo;
    if (now.kind != rfp::OFF) { look::pin(g, now.kind, c, big * (.42f + .58f * now.amount), line, ground); continue; }
    const float d = mine.kind != rfp::OFF ? big * .8f : over ? 15.f : 9.f;                   // a dashed ring: your pin, taken out by the Blippoo for now
    g.setColour(ground); g.fillEllipse(Rectangle<float>(d, d).withCentre(c)); g.setColour(line); ring(g, c, d, mine.kind != rfp::OFF);
  }
}
void Board::mouseDown(const MouseEvent &e) {
  int a, b; painting_ = held_ = moved_ = false;
  if (!at(e.position, a, b)) return;
  const Pin v = p_.pin(a, b); from_ = a; to_ = b;
  if (v.kind == rfp::OFF || v.kind != p_.brush) { painting_ = true; p_.setPin(a, b, {p_.brush, 1.f}); }
  else { held_ = true; startY_ = e.y; startAt_ = v.amount; }
  step();
}
void Board::mouseDrag(const MouseEvent &e) {
  int a, b;
  if (held_) {
    const int d = startY_ - e.y; if (std::abs(d) > 3) moved_ = true;
    if (moved_) p_.setPin(from_, to_, {p_.pin(from_, to_).kind, jlimit(.1f, 1.f, startAt_ + (float)d / 120.f)});
  } else if (painting_ && at(e.position, a, b) && p_.pin(a, b).kind == rfp::OFF) p_.setPin(a, b, {p_.brush, 1.f});
  step();
}
void Board::mouseUp(const MouseEvent &) { if (held_ && !moved_) p_.setPin(from_, to_, {}); painting_ = held_ = false; step(); }
void Board::mouseMove(const MouseEvent &e) { int a = -1, b = -1; if (!at(e.position, a, b)) a = b = -1; panel_.overFrom = a; panel_.overTo = b; step(); }
void Board::mouseExit(const MouseEvent &) { panel_.overFrom = panel_.overTo = -1; step(); }
int Board::heldPercent() const { return held_ && moved_ ? roundToInt(p_.pin(from_, to_).amount * 100.f) : -1; }
String Board::getTooltip() {
  int a, b;
  if (!p_.words || !at(getMouseXYRelative().toFloat(), a, b)) return {};
  static const char *says[] = {"is not connected to", "acts, the way character says, on", "replaces the ring mod carrier of", "moves the pitch of", "pushes down, when it swells,", "bends the delay time of", "feeds its sound into"};
  static const char *into[] = {"is not connected to", "writes the bits of", "writes the bits of", "moves the pitch of", "hushes, when it is loud,", "speeds up and slows down", "feeds its sound through"};
  const Pin v = p_.pin(a, b);
  return who(a, true) + " " + (b == kBox ? into[v.kind] : a == kBox && v.kind == rfp::AUTO ? says[rfp::FEED] : says[v.kind]) + " " + who(b) + "." + (v.kind ? " Strength " + pct(v.amount) + "." : "");
}

// ------------------------------------------------------------------ where everything comes out
Routes::Routes(Panel &p, bool onlyBox) : panel_(p), p_(p.p), box_(onlyBox) { setTitle(onlyBox ? "Blippoo output" : "outputs"); }
int Routes::rows() const { return box_ ? 1 : p_.loops() + (p_.blipOn() ? 1 : 0); }
int Routes::source(int i) const { return box_ || i >= p_.loops() ? kBox : i; }
int Routes::pairs() const { const int n = p_.deviceChannels.load(); return n > 0 ? jlimit(1, kPairs, (n + 1) / 2) : kPairs; }
Rectangle<float> Routes::row(int i) const { const float h = (float)getHeight() / (float)rows(); return {0.f, h * (float)i, (float)getWidth(), h}; }
Point<float> Routes::hole(int i, int c) const {
  const float w = (float)getWidth() / (float)(pairs() + 1), y = row(i).getCentreY();
  return {c < 0 ? w / 2 : w * ((float)(1 + c / 2) + (c & 1 ? .72f : .28f)), y};
}
bool Routes::at(Point<float> q, int &r, int &c) const {
  if (!getLocalBounds().toFloat().contains(q)) return false;
  const float w = (float)getWidth() / (float)(pairs() + 1);
  r = jlimit(0, rows() - 1, (int)(q.y / (float)getHeight() * (float)rows())); c = q.x < w ? -1 : jmin(2 * pairs() - 1, (int)((q.x - w) / w * 2.f));
  return true;
}
void Routes::step() {
  String s; s << rows() << '/' << pairs() << '/' << overRow_ << '/' << overHole_; for (int i = 0; i < rows(); i++) s << '/' << p_.routeOf(source(i)) << ' ' << p_.routeNow(source(i));
  if (s != was_) { was_ = s; repaint(); }
}
void Routes::paint(Graphics &g) {
  const float w = (float)getWidth() / (float)(pairs() + 1), h = row(0).getHeight(), big = jmin(box_ ? 11.f : 20.f, w * (box_ ? .5f : .46f), h * .8f), small = jmin(9.f, big * .62f);
  g.setColour(line); g.drawRect(getLocalBounds().toFloat(), 1.2f);
  dashedLine(g, w, 0, w, (float)getHeight());
  if (!box_ && p_.blipOn()) dashedLine(g, 0, row(rows() - 1).getY(), (float)getWidth(), row(rows() - 1).getY());
  for (int i = 0; i < rows(); i++) {
    const int want = p_.routeOf(source(i)), now = p_.routeNow(source(i)), pair = route::pairOf(want);
    if (i == overRow_ && !box_) { g.setColour(line.withAlpha(.4f)); g.fillRect(0.f, hole(i, -1).y - .5f, (float)getWidth(), 1.f); }
    if (now == want && route::left(want) && route::right(want)) { g.setColour(line); g.drawLine({hole(i, 2 * pair), hole(i, 2 * pair + 1)}, box_ ? 2.f : 3.f); }   // a pair
    for (int c = -1; c < 2 * pairs(); c++) {
      const bool mine = c < 0 ? want == route::kMix : c / 2 == pair && (c & 1 ? route::right(want) : route::left(want)), here = c < 0 ? now == route::kMix : mine && now == want;
      const auto at = hole(i, c); g.setColour(line);
      if (here) { g.fillEllipse(Rectangle<float>(big, big).withCentre(at)); continue; }
      const float d = mine ? big : i == overRow_ && c == overHole_ ? small * 1.5f : small;
      g.setColour(ground); g.fillEllipse(Rectangle<float>(d, d).withCentre(at)); g.setColour(line); ring(g, at, d, mine);   // dashed: chosen, but that output is not there (yet)
    }
  }
}
void Routes::mouseDown(const MouseEvent &e) {
  int i, c; if (!at(e.position, i, c)) return;
  const int s = source(i), was = p_.routeOf(s); int to = route::kMix;
  if (c >= 0) {
    const int pair = c / 2; bool l = pair == route::pairOf(was) && route::left(was), r = pair == route::pairOf(was) && route::right(was);
    (c & 1 ? r : l) = !(c & 1 ? r : l);                          // the other hole of the pair keeps its pin
    to = l && r ? route::both(pair) : l ? route::single(2 * pair) : r ? route::single(2 * pair + 1) : (int)route::kOff;
  }
  p_.put(id::output(s), (float)to); step();
}
void Routes::mouseMove(const MouseEvent &e) { if (!at(e.position, overRow_, overHole_)) mouseExit(e); if (!box_) { const int s = source(jmax(0, overRow_)); panel_.overFrom = panel_.overTo = s == kBox ? -1 : s; } step(); }
void Routes::mouseExit(const MouseEvent &) { overRow_ = -1; overHole_ = -2; if (!box_) panel_.overFrom = panel_.overTo = -1; step(); }
String Routes::getTooltip() {
  int i, c; if (!p_.words || !at(getMouseXYRelative().toFloat(), i, c)) return {};
  const int s = source(i), want = p_.routeOf(s);
  String t = who(s, true) + (want == route::kMix ? " is in the stereo mix on 1 + 2." : want == route::kOff ? " comes out nowhere." : " comes out of " + route::name(want) + ".");
  if (p_.routeNow(s) != want) t << (p_.deviceChannels > 0 ? " The audio card does not have it, so it stays in the mix." : " No track listens there yet, so it stays in the mix.");
  return t + " Click a hole to move it. Both holes of a pair: it comes out of both.";
}

// ------------------------------------------------------------------ the Blippoo
BlipBox::BlipBox(Panel &p) : Button("Blippoo"), panel_(p) { onClick = [this] { panel_.openBlip(); }; }
void BlipBox::step() { const uint32_t s = panel_.p.blipBits() | (uint32_t)panel_.p.blipOn() << 16 | (uint32_t)panel_.blip << 17; if (s != was_) { was_ = s; repaint(); } }
void BlipBox::paintButton(Graphics &g, bool over, bool) {
  const bool on = panel_.p.blipOn(); const uint32_t bits = panel_.p.blipBits();
  g.setColour(line); if (over && !panel_.blip) { g.setColour(line.withAlpha(.2f)); g.fillAll(); g.setColour(line); }
  g.drawRect(getLocalBounds().toFloat(), panel_.blip ? 2.6f : 1.2f);
  for (int i = 0; i < 16; i++) { const float r = on && (bits >> i & 1u) ? 2.4f : on ? 1.f : .6f; g.fillEllipse(Rectangle<float>(2 * r, 2 * r).withCentre({8.f + 6.f * (float)(i % 4), 8.f + 6.f * (float)(i / 4)})); }
}
ScaleView::ScaleView(Processor &p) : Button("scale"), p_(p) {
  onClick = [this] {
    PopupMenu m; const int now = (int)p_.get("blipscale");
    for (int i = 0; i < rfp::kScaleCount; i++) {
      if (i == 1) m.addSectionHeader("equal"); if (i == 5) m.addSectionHeader("just intonation"); if (i == 8) m.addSectionHeader("chinese");
      m.addItem(rfp::kScales[i].name, true, i == now, [this, i] { p_.put("blipscale", (float)i); });
    }
    m.setLookAndFeel(&getLookAndFeel()); m.showMenuAsync(PopupMenu::Options().withTargetComponent(this));
  };
}
void ScaleView::paintButton(Graphics &g, bool over, bool) {
  const auto &s = rfp::kScales[jlimit(0, rfp::kScaleCount - 1, was_)];
  if (over) g.fillAll(line.withAlpha(.2f));
  g.setColour(line); g.drawRect(getLocalBounds().toFloat(), 1.2f);
  if (s.n == 0) { g.drawLine(10, 21, 154, 7, 1.2f); return; }
  for (int i = 0; i <= s.n; i++) { const float c = i < s.n ? s.cents[i] : 1200.f, x = 10 + c * .12f; const bool root = i == 0 || i == s.n; g.drawLine(x, root ? 5.f : 10.f, x, 23, root ? 3.f : 1.4f); }
}

void Levels::paint(Graphics &g) {
  if (!p_.stand) return;
  g.setColour(line);
  g.drawRect(0.f, 9.f, 60.f, 6.f, 1.f); g.fillRect(0.f, 9.f, 60.f * jmin(1.f, p_.stand->level(-1)), 6.f);
  const int n = jlimit(1, kChannels, p_.deviceChannels.load()); const float w = jmin(7.f, 60.f / (float)n);
  for (int c = 0; c < n; c++) { const float x = (w + (n > 8 ? 0.f : 1.f)) * (float)c, h = 24.f * jmin(1.f, p_.stand->level(c)); g.drawRect(x, 30.f, w, 24.f, 1.f); g.fillRect(x, 54.f - h, w, h); }
}

// ------------------------------------------------------------------ mapping MIDI
MapView::MapView(Panel &p) : remove("remove", "", [this] {
      if (picked.isEmpty()) said = "Click a mapped control first."; else { p_.unlinkMidi(picked); said = "Removed."; } repaint(); }),
    removeAll("remove all", "", [this] {
      if (sure_ == 0) { sure_ = 90; } else { sure_ = 0; p_.setMidiLinks({}); said = "All mappings removed."; } removeAll.step(); repaint(); }),
    save("save file", "", [this] {
      chooser_ = std::make_unique<FileChooser>("Save the MIDI mapping", File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("recursive-feedback-midi.json"), "*.json");
      chooser_->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this](const FileChooser &c) {
        if (c.getResult() != File()) { said = c.getResult().replaceWithText(p_.midiMapText()) ? "Saved." : "The file could not be written."; repaint(); } }); }),
    load("load file", "", [this] {
      chooser_ = std::make_unique<FileChooser>("Load a MIDI mapping", File::getSpecialLocation(File::userDocumentsDirectory), "*.json");
      chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser &c) {
        if (c.getResult() != File()) { said = p_.setMidiMapText(c.getResult().loadFileAsString()) ? "Loaded " + String(p_.midiLinks().size()) + " mappings." : "That is not a mapping file."; repaint(); } }); }),
    panel_(p), p_(p.p) {
  int x = 400; for (auto *b : {&remove, &removeAll, &save, &load}) { b->always = true; const int w = 18 + 7 * b->getName().length(); b->setBounds(x, 578, w, 20); x += w + 6; b->setWantsKeyboardFocus(false); addAndMakeVisible(b); }
  removeAll.label = [this] { return sure_ ? String("sure?") : String("remove all"); };
  setVisible(false);
}
MapView::~MapView() { p_.learning = false; }
String MapView::label(const MidiLink &m) { return m.note ? String(kNotes[m.number % 12]) + String(m.number / 12 - 2) : "cc " + String(m.number); }   // C3 = 60, as in Live
void MapView::show(bool v) { setVisible(v); picked = {}; seen_ = p_.lastMidi(); p_.learning = v; said = "Click a control, then move a knob or hit a pad."; if (v) toFront(false); repaint(); }
void MapView::step() {
  if (!isVisible()) return;
  if (sure_ > 0 && --sure_ == 0) removeAll.step();
  const uint32_t e = p_.lastMidi();
  if (e == seen_) return;
  seen_ = e;
  const MidiLink m{picked, Processor::eventIsNote(e), Processor::eventChannel(e), Processor::eventNumber(e)};
  if (picked.isNotEmpty()) p_.linkMidi(picked, e);
  said = label(m) + ", channel " + String(m.channel) + (picked.isNotEmpty() ? " is mapped." : ". Click a control to map it."); repaint();
}
String MapView::under(Point<int> at) const { return panel_.midiAt(at); }
bool MapView::hitTest(int x, int y) {
  for (auto *b : {&remove, &removeAll, &save, &load}) if (b->getBounds().contains(x, y)) return true;
  return under({x, y}).isNotEmpty();                             // the loops, "?" and the button itself still work
}
void MapView::mouseDown(const MouseEvent &e) {
  const String at = under(e.getPosition()); picked = at == picked ? String() : at; said = "Click a control, then move a knob or hit a pad.";
  if (picked.isNotEmpty()) { said = "Now move a knob or hit a pad."; for (auto &m : p_.midiLinks()) if (m.id == picked) said = label(m) + ", channel " + String(m.channel) + ". Move another knob to change it."; }
  repaint();
}
void MapView::paint(Graphics &g) {
  g.setColour(line); g.setFont(look::font()); g.drawText(said, 400, 556, 430, 18, Justification::centredLeft, true);
  const auto links = p_.midiLinks();
  for (auto &[pid, r] : panel_.spots()) {
    const MidiLink *m = nullptr; for (auto &x : links) if (x.id == pid) m = &x;
    const bool pin = pid.startsWith("pin"), pick = pid == picked; if (pin && !m && !pick) continue;
    const auto q = pin ? r : r.expanded(3.f);
    if (pick) { g.setColour(line.withAlpha(.25f)); g.fillRect(q); g.setColour(line); g.drawRect(q, 2.4f); }
    else { Path p; p.addRectangle(q); const float dash[] = {3.f, 3.f}; PathStrokeType(1.2f).createDashedStroke(p, Path(p), dash, 2); g.setColour(line); g.fillPath(p); }
    if (!m) continue;
    const String t = label(*m); const auto tag = Rectangle<float>(8.f + 6.1f * (float)t.length(), 14.f).withPosition(q.getRight() + 7.f - (8.f + 6.1f * (float)t.length()), q.getY() - 7.f);
    g.setColour(pick ? line : ground); g.fillRect(tag); g.setColour(line); g.drawRect(tag, 1.2f); g.setColour(pick ? ground : line); g.setFont(look::font(10.f)); g.drawText(t, tag, Justification::centred, false);
  }
}

// ------------------------------------------------------------------ the panel
template <class T> T &Panel::add(T *t, int x, int y, int w, int h, std::function<bool()> shown, const String &midi, const String &hint) {
  items_.emplace_back(t); t->comp = t; t->shown = std::move(shown); t->hint = hint;
  if (midi.isNotEmpty()) t->midi = [midi] { return midi; };
  t->setBounds(x, y, w, h); t->setWantsKeyboardFocus(false); addChildComponent(t);
  return *t;
}
Word &Panel::word(int x, int y, int w, std::function<String()> t, std::function<bool()> shown, Justification j, float points) {
  auto on = [this, shown] { return p.words && (!shown || shown()); };
  return add(new Word(std::move(t), j, points), x, y, w, 36, on);
}
Word &Panel::word(int x, int y, const String &t, std::function<bool()> shown, int w) {
  return word(x, y, w ? w : 10 + 8 * t.length(), [t] { return t; }, std::move(shown), w ? Justification::horizontallyCentred : Justification::left);
}
Turn &Panel::turn(const String &pid, const String &title, Slider::SliderStyle s, int x, int y, int w, int h, std::function<bool()> shown, const String &hint) {
  auto &t = add(new Turn(p, title, s), x, y, w, h, std::move(shown), pid, hint); t.to(pid); return t;
}
static String speed(float v) { const float f = rfp::Blippoo::hz(v); return f < 10 ? String(f, 1) + " Hz" : f < 1000 ? String(roundToInt(f)) + " Hz" : String(f / 1000, 1) + " kHz"; }

Panel::Panel(Processor &q) : p(q), map(*this) {
  setOpaque(true);
  const auto centre = Justification::horizontallyCentred, left = Justification::left;
  using If = std::function<bool()>;
  const If pins = [this] { return !routes; }, outs = [this] { return routes; }, loopOpen = [this] { return loop >= 0; }, blipOpen = [this] { return blip; };
  const If app = [this] { return p.stand != nullptr; }, bench = [this] { return p.words; }, benchApp = [this] { return p.words && p.stand; }, benchHost = [this] { return p.words && !p.stand; };
  const int RX = 700;

  word(40, 14, 300, [] { return String("recursive feedback"); }, {}, left, 15.f);
  // ---- the board
  board_ = &add(new Board(*this), RX, 40, 300, 300, pins);
  out_ = &add(new Routes(*this, false), RX, 40, 300, 300, outs);
  word(RX, 14, "rows act on columns", pins);
  word(RX, 14, "where each loop comes out", outs);
  word(RX + 190, 14, 110, [this] { const int v = board_->heldPercent(); return v < 0 ? String() : String(v) + " %"; }, pins, Justification::right);
  for (int i = 0; i < kNodes; i++) {
    auto name = [i] { return i == kBox ? String("b") : String(i + 1); };
    auto &r = word(RX - 16, 0, 14, name, [this, i] { return i < p.loops() || (i == kBox && p.blipOn()); });
    r.setComponentID("row" + String(i));
    auto &c = word(RX, 342, 14, name, [this, i, pins] { return pins() && (i < p.loops() || (i == kBox && p.blipOn())); });
    c.setComponentID("col" + String(i));
  }
  for (int c = -1; c < kChannels; c++) word(RX, 342, 30, [c] { return c < 0 ? String("mix") : String(c + 1); }, [this, c] { return routes && c < 2 * out_->pairs(); }, centre, 10.f).setComponentID("out" + String(c));
  add(new Push("clear pins", "clear", [this] { p.clearPins(); }), 1009, 40, 22, 22, pins, "clearpins", "Pull out every pin. Press again to put them back.");
  word(1000, 64, 40, [] { return String("clear\npins"); }, pins, centre);
  add(new Push("outputs", "out", [this] { showRoutes(!routes); }, [this] { return routes; }), 1009, 108, 22, 22, {}, {}, "Where each loop and the Blippoo come out. Press again for the pins.");
  word(1000, 132, 40, [] { return String("out"); }, {}, centre);
  { auto &c = add(new Cells("kind of pin", kinds(), [this] { return p.brush - 1; }, [this](int i) { p.brush = i + 1; }), RX, 364, 300, 26, pins, "brush", "Pick a kind of pin, then push it into a hole. Click a pin to pull it out, drag it up or down to change its strength."); c.pins = true; }
  for (int i = 0; i < 6; i++) word(RX + i * 50, 391, kinds()[i], pins, 50);
  const StringArray patches{"ring", "pairs", "all", "own"};
  add(new Cells("patch", patches, [this] { return (int)p.get(id::patch); }, [this](int i) { p.choosePatch(i); }, patches), RX, 414, 300, 26, pins, id::patch, "Ring: each loop acts on the next. Pairs: 1 and 2, 3 and 4. All: everyone on everyone. Own: what you painted.");
  for (int i = 0; i < 4; i++) word(RX + i * 75, 441, patches[i], pins, 75);
  auto way = [this] { bool m = true, a = true, b = true; for (int s = 0; s < p.loops(); s++) { const int r = p.routeOf(s); m = m && r == route::kMix; a = a && r == route::single(s); b = b && r == route::both(s); } return m ? 0 : a ? 1 : b ? 2 : -1; };
  add(new Cells("ready-made outputs", {"mix", "one each", "pair each"}, way, [this](int i) { p.routeAll(i); }, {"mix", "each", "each2"}), RX, 364, 300, 26, outs, {}, "Mix: all loops spread over 1 + 2. One each: loop 1 on output 1, loop 2 on output 2, and so on. Pair each: loop 1 on 1 + 2, loop 2 on 3 + 4, and so on. The Blippoo gets the next free pair.");
  for (int i = 0; i < 3; i++) word(RX + i * 100, 391, StringArray{"mix", "one each", "pair each"}[i], outs, 100);

  // ---- three knobs and three faders
  auto knob = [&](const String &pid, const String &name, int x, int y, std::function<bool()> shown, std::function<String(float)> say, const String &hint) {
    turn(pid, name, Slider::RotaryVerticalDrag, x, y + 8, 56, 56, shown, hint);
    word(x + 28 - 46, y + 75, 92, [this, name, pid, say] { return name + "\n" + say(p.get(pid)); }, shown, centre);
  };
  knob(id::cross, "cross", RX, 466, {}, pct, "How strongly the loops act on each other. Drag up and down; double-click to reset.");
  knob(id::character, "character", RX + 68, 466, {}, [](float v) { return String(v < .34f ? "slow" : v < .67f ? "between" : "fast"); }, "Slow: swells push neighbours down and drift their pitch. Fast: loops modulate each other at audio speed.");
  knob(id::restless, "restless", RX + 136, 466, {}, [](float v) { return v < .01f ? String("off") : pct(v); }, "Loops that have settled move on: a new pitch, a new length. And they slowly ride each other's ring mod and reverb. At zero they stay as you set them.");
  struct F { const String pid; const char *name, *hint; };
  int i = 0;
  for (auto &f : {F{id::mix, "mix", "Dry input against the loops. Both are full in the middle. The input is only heard on outputs 1 + 2."}, F{id::gain, "gain", "How much comes back round the loops. Low dies away, high keeps going."}, F{id::feed, "feed", "How much of the input goes into the loops."}}) {
    const int x = RX + 206 + 36 * i++;
    turn(f.pid, f.name, Slider::LinearVertical, x + 5, 462, 20, 78, {}, f.hint);
    word(x - 5, 541, 40, [this, f] { const float v = p.get(f.pid); return String(f.name) + "\n" + (f.pid == id::gain ? "x" + String(v * rf::kMaxGain, 1) : pct(v)); }, {}, centre);
  }

  // ---- the loops, and the row under them
  for (int s = 0; s < rfp::kMaxLoops; s++) views_.push_back(&add(new LoopView(*this, s), 40, 40, 10, 10, [this, s] { return s < p.loops(); }, {}, "Each square is one trip through the delay, newest in the middle. Click for this loop's controls."));
  auto &go = add(new Push("play", "", [this] { if (p.stand) p.stand->play(!p.stand->playing()); }), 40, 560, 34, 34, app, "play"); go.picture = [this] { return p.stand && p.stand->playing() ? "stop" : "play"; };
  word(40, 596, "play", app);
  struct Count : Component, SettableTooltipClient, Item {        // eight little squares
    Processor &p; int was = 0; explicit Count(Processor &x) : p(x) { setTitle("number of loops"); }
    void step() override { if (p.loops() != was) { was = p.loops(); repaint(); } }
    void paint(Graphics &g) override { g.setColour(line); for (int i = 0; i < 8; i++) { const Rectangle<float> r((float)i * 22.f, 9.f, 16.f, 16.f); g.drawRect(r, 1.2f); if (i < p.loops()) g.fillRect(r); } }
    void mouseDown(const MouseEvent &e) override { p.put(id::loops, (float)jlimit(0, 6, e.x / 22 - 1)); step(); }
  };
  add(new Count(p), 94, 560, 170, 34, {}, id::loops, "How many loops, 2 to 8."); word(94, 596, "loops");
  add(new Push("clear all loops", "clear", [this] { p.clearLoops(); }), 282, 560, 34, 34, {}, "clearloops", "Empties every loop at once. The settings stay."); word(282, 596, "clear");
  add(new BlipBox(*this), 340, 560, 34, 34, {}, {}, "A chaotic little instrument after Rob Hordijk. The dots are its sixteen bits. Click for its knobs."); word(340, 596, "blippoo");
  add(new Push("MIDI mapping", "midi", [this] { mapMidi(!mapping); }, [this] { return mapping; }), 860, 576, 34, 34, {}, {}, "Map knobs and pads of a MIDI controller. Click a control, then move a knob. Mappings are kept, and can be saved to a file."); word(826, 586, "midi");
  { auto &b = add(new Push("?", "", [this] { showWords(!p.words); }, [this] { return p.words; }), 966, 576, 34, 34); b.always = true; } word(916, 586, "words");

  // ---- the open loop's controls
  auto L = [this](const String &k) { return id::of(jmax(0, loop), k); };
  auto cells = [&](const char *name, StringArray names, const String &k, int x, int y, int w, std::function<int()> get, std::function<void(int)> set, const String &hint) -> Cells & {
    auto &c = add(new Cells(name, std::move(names), std::move(get), std::move(set)), x, y, w, 28, loopOpen, {}, hint); c.midi = [L, k] { return L(k); }; return c; };
  auto get = [this, L](const String &k) { return [this, L, k] { return (int)p.get(L(k)); }; };
  auto set = [this, L](const String &k) { return [this, L, k](int v) { p.put(L(k), (float)v); }; };
  cells("carrier", notes(), id::note, 40, 644, 300, [this] { return p.shownNote(jmax(0, loop)); }, [this](int v) { p.choosePitch(loop, v, p.shownOctave(loop)); }, "Pitch of the ring modulator's carrier. MIDI notes set it too.").piano = true; word(40, 626, "carrier", loopOpen);
  cells("octave", {"-12", "0", "+12"}, id::octave, 350, 644, 90, [this] { return p.shownOctave(jmax(0, loop)) + 1; }, [this](int v) { p.choosePitch(loop, p.shownNote(loop), v - 1); }, "The carrier an octave down or up."); word(350, 626, "octave", loopOpen);
  StringArray tones{"open"}; for (int n = 1; n <= 12; n++) tones.add(String(n));
  cells("filter overtone", tones, id::overtone, 40, 700, 300, get(id::overtone), set(id::overtone), "A resonant filter in the loop, tuned to an overtone of the carrier. The first cell is open: no filter.").firstWidth = 42.f; word(40, 682, "filter overtone", loopOpen);
  cells("glide", {"2s", "20s", "60s"}, id::glide, 350, 700, 90, get(id::glide), set(id::glide), "How slowly the filter moves."); word(350, 682, "glide", loopOpen);
  i = 0;
  for (auto &f : {F{id::delay, "delay", "Time round the loop, in beats."}, F{id::ring, "ring mod", "0 % is a plain echo, 100 % is full ring modulation on every trip."}, F{id::reverb, "reverb", "Reverb inside the loop."}}) {
    const int y = 638 + 36 * i;
    auto &t = turn(id::of(0, f.pid), f.name, Slider::LinearHorizontal, 480, y, i ? 260 : 216, 20, loopOpen, f.hint); t.midi = [L, k = f.pid] { return L(k); };
    loopTurns_.push_back({&t, f.pid});
    word(480, y - 13, 250, [this, L, f] { return String(f.name) + "  " + p.params.getParameter(L(f.pid))->getCurrentValueAsText(); }, loopOpen);
    i++;
  }
  add(new Push("keep the pitch when the delay time changes", "fade", [this] { p.put(id::fade, p.get(id::fade) > .5f ? 0.f : 1.f); }, [this] { return p.get(id::fade) > .5f; }), 704, 633, 36, 24, loopOpen, id::fade, "For all loops. Off: a new delay time slides in like tape, and the pitch bends. On: it fades over, and the pitch stays.");
  word(744, 638, 40, [this] { return String(p.get(id::fade) > .5f ? "fade" : "tape"); }, loopOpen);
  cells("compressor", {"light", "med", "hard", "max"}, id::comp, 780, 644, 220, get(id::comp), set(id::comp), "Keeps the loop from running away."); word(780, 626, "compressor", loopOpen);
  struct B { const char *name, *pic; const String pid; bool toggles; const char *hint; };
  i = 0;
  for (auto &b : {B{"loop", "loop", id::on, true, "Off: the loop dies away and goes silent."}, B{"input", "input", id::input, true, "Off: nothing new goes in, the loop plays on by itself."}, B{"retune", "retune", id::retune, false, "Move the carrier to a new random pitch."}, B{"clear", "clear", id::clear, false, "Silence this loop."}}) {
    auto &q2 = add(new Push(b.name, b.pic, [this, L, b] { b.toggles ? p.put(L(b.pid), p.get(L(b.pid)) > .5f ? 0.f : 1.f) : p.press(L(b.pid)); }, [this, L, b] { return b.toggles && p.get(L(b.pid)) > .5f; }), 780 + i * 58, 700, 46, 28, loopOpen, {}, b.hint);
    q2.midi = [L, k = b.pid] { return L(k); }; word(780 + i * 58, 730, b.name, loopOpen, 46); i++;
  }
  word(40, 732, 720, [this] {
    if (loop < 0) return String(); const auto &m = p.meters(loop); const float f = m.filterHz;
    return "loop " + String(loop + 1) + "   " + String(roundToInt(m.hz.load())) + " Hz   " + String(m.delaySeconds.load(), 2) + " s" + (m.clamped ? " (longest)" : "") + "   comp " + String(jmin(0.0, 20 * std::log10((double)jmax(1e-4f, m.comp.load()))), 1) + " dB   "
      + (f > 0 ? "filter " + String(roundToInt(f)) + " Hz" : String("filter open")) + "   out " + route::name(p.routeNow(loop)); }, loopOpen);

  // ---- the Blippoo's controls
  struct K { const char *name, *pid; std::function<String(float)> say; const char *hint; };
  const K blips[] = {{"rate 1", "rate1", speed, "The first oscillator. Slow makes clicks, fast makes tones."}, {"rate 2", "rate2", speed, "The second oscillator. The two disturb each other."},
    {"chaos", "chaos", pct, "How far the rungler bends both oscillators and the pitches."},
    {"lock", "lock", [](float v) { return v < .01f ? String("open") : v > .985f ? String("locked") : pct(v); }, "Open: always new. Turned up: the pattern repeats and changes slowly. Locked: the same eight steps for ever."},
    {"body", "body", [](float v) { return String(v < .3f ? "click" : v < .55f ? "ring" : "blippoo"); }, "From dry clicks, through ringing ones, to the filters of the Blippoo Box."},
    {"pitch", "pitch", [](float v) { const float f = 120.f * std::pow(2.f, 6.f * v); return f < 1000 ? String(roundToInt(f)) + " Hz" : String(f / 1000, 1) + " kHz"; }, "Where the clicks and filters sit."},
    {"gate", "gate", [](float v) { return String(v < .005f ? "off" : v < .35f ? "pluck" : v < .7f ? "drop" : "long"); }, "A low pass gate, West Coast style. Each click strikes a note that gets darker as it dies away. Turn it up for longer notes."},
    {"pins", "pins", [](float v) { return String(v < .01f ? "still" : v <= .5f ? "in, out" : "wander"); }, "The rungler plays the pin board. Half way: pins jump out and back in. Full: they also move to other loops. Needs some cross."},
    {"level", "level", pct, "How loud it is, and how much its pins send."},
    {"root", "root", [this](float v) { return p.get("blipscale") > .5f ? String(kNotes[(int)v]) : String("-"); }, "The home note of the scale."}};
  i = 0; for (auto &k : blips) knob(id::blip + k.pid, k.name, 40 + 74 * i++, 632, blipOpen, k.say, k.hint);
  add(new Routes(*this, true), 780, 644, 220, 28, blipOpen, id::output(kBox));
  word(780, 626, 220, [this] { const int want = p.routeOf(kBox), now = p.routeNow(kBox); return "output  " + route::name(now) + (now != want ? "  (not " + route::name(want) + " yet)" : String()); }, blipOpen);
  word(780, 674, "mix", blipOpen);
  add(new Push("Blippoo on or off", "power", [this] { p.put("blipon", p.blipOn() ? 0.f : 1.f); }, [this] { return p.blipOn(); }), 780, 700, 46, 28, blipOpen, "blipon", "Off: silent, and it lets go of the pins."); word(780, 730, "on", blipOpen, 46);
  add(new ScaleView(p), 836, 700, 164, 28, blipOpen, "blipscale", "The notes the Blippoo may play. Free: any pitch.");
  word(836, 730, 164, [this] { return String(rfp::kScales[jlimit(0, rfp::kScaleCount - 1, (int)p.get("blipscale"))].name); }, blipOpen, centre);

  // ---- the bench under the line: only with the words
  auto two = [this](const String &pid) { return [this, pid] { return (int)p.get(pid); }; };
  auto put = [this](const String &pid) { return [this, pid](int v) { p.put(pid, (float)v); }; };
  auto act = [&](const String &name, int x, int y, int w, std::function<void()> f, std::function<bool()> shown, const String &hint, const String &midi = {}) -> Push & { return add(new Push(name, "", std::move(f)), x, y, w, 24, std::move(shown), midi, hint); };
  auto &src = act("sound in", 120, 786, 220, [this] { auto m = p.stand->sourceMenu(); m.setLookAndFeel(&getLookAndFeel()); m.showMenuAsync(PopupMenu::Options()); }, benchApp, "What goes into the loops: a test sound, an audio file, or the inputs of the audio card. You can also drop a file on the window."); src.label = [this] { return p.stand ? p.stand->source() : String(); };
  auto &dst = act("sound out", 120, 816, 220, [this] { p.stand->settings(); }, benchApp, "Choose the audio card, its outputs, and MIDI."); dst.label = [this] { return p.stand ? p.stand->device() : String(); };
  word(40, 790, "sound in", benchApp); word(40, 820, "sound out", benchApp); add(new Levels(p), 350, 786, 72, 56, benchApp);
  word(40, 790, "tempo", benchHost); add(new Cells("tempo", {"own", "Live"}, two(id::sync), put(id::sync)), 120, 786, 220, 24, benchHost, id::sync, "Live: delay times follow the tempo of the set.");
  word(40, 850, "notes"); add(new Cells("MIDI notes", {"all loops", "channel = loop"}, two(id::midi), put(id::midi)), 120, 846, 290, 24, bench, id::midi, "MIDI notes play the carriers: of every loop, or channel 1 of loop 1, channel 2 of loop 2, and so on.");
  add(new Cells("input", {"stereo in", "mono in"}, two(id::mono), put(id::mono)), 440, 786, 170, 24, bench, id::mono, "Mono: every loop gets left and right mixed together. Stereo: odd loops get left, even loops right.");
  word(440, 820, 84, [this] { return "tempo " + (p.synced ? String(p.bpmNow.load(), 0) : String(p.get(id::bpm), 0)); }); turn(id::bpm, "tempo", Slider::LinearHorizontal, 520, 818, 90, 20, bench, "Delay times are counted in beats of this tempo, unless they follow the host.");
  auto &rec = act("record", 440, 846, 80, [this] { p.stand->record(); }, benchApp, "Records what comes out into a WAV file in your Music folder, one channel for each output in use.", "record"); rec.label = [this] { return p.stand && p.stand->recording() ? "stop" : "record"; };
  act("start over", 524, 846, 86, [this] { p.startOver(); note_ = "Back to the starting settings."; }, bench, "Puts every setting back.");
  act("inputs off", 40, 886, 134, [this] { for (int s = 0; s < rfp::kMaxLoops; s++) p.put(id::of(s, id::input), 0); }, bench, "The loops play on by themselves.");
  act("inputs on", 184, 886, 134, [this] { for (int s = 0; s < rfp::kMaxLoops; s++) p.put(id::of(s, id::input), 1); }, bench, {});
  act("copy settings", 328, 886, 120, [this] { SystemClipboard::copyTextToClipboard(p.settingsText()); note_ = "Copied. Paste it into another copy of this, or keep the text as a preset."; }, bench, "Copies every setting as text. The browser version reads it too.");
  act("paste settings", 452, 886, 158, [this] { note_ = p.setSettingsText(SystemClipboard::getTextFromClipboard()) ? "Settings loaded." : "There is no settings text on the clipboard. Use copy settings here or in the browser version first."; }, bench, "Takes settings copied here or in the browser version.");
  i = 0;
  static const char *help[] = {"How far a swelling loop pushes the others down.", "Semitones the pitch drifts when character is slow.", "How deep the pitch is modulated when character is fast.", "How far a time pin bends the delay.", "How loud a feed pin is.", "Seconds until a loop that stays loud lets go of the others."};
  for (auto &t : kTune) {
    const int x = 650 + (i % 2) * 184, y = 784 + (i / 2) * 42; const String pid = String("tune.") + t.id;
    word(x, y, 170, [this, pid, n = String(t.name)] { return n + "  " + String(p.get(pid), 2); }); turn(pid, t.name, Slider::LinearHorizontal, x, y + 15, 166, 20, bench, help[i]); i++;
  }
  word(40, 936, 960, [this] { return sayNow(); });
  map.setBounds(0, 0, W, HWords); addChildComponent(map);
  step(); showWords(p.words);
}
Panel::~Panel() { p.learning = false; }

String Panel::sayNow() const {
  StringArray lost; String where;
  for (int s = 0; s < kNodes; s++) if ((s < p.loops() || (s == kBox && p.blipOn())) && p.routeNow(s) != p.routeOf(s)) { lost.add(who(s)); where = route::name(p.routeOf(s)); }
  if (lost.size()) {
    const String t = lost.size() > 1 ? String(lost.size()) + " of them wait for outputs" : lost[0] + " waits for output " + where;
    return p.deviceChannels > 0 ? t + " that this audio card does not have. Until then: in the mix." : t + " that no track listens to yet. Until then: in the mix.";
  }
  return note_.isNotEmpty() ? note_ : p.stand ? p.stand->say() : String();
}
void Panel::paint(Graphics &g) {
  g.fillAll(ground); g.setColour(line);
  if (p.words) g.fillRect(0.f, (float)H - .6f, (float)W, 1.2f);
}
// Puts the loops, the numbers beside the board and everything that can hide where it belongs.
void Panel::place() {
  const int n = p.loops(); static const int across[] = {0, 0, 2, 3, 2, 3, 3, 4, 4};
  const int cols = across[n], rows = (n + cols - 1) / cols, gap = 20, size = jmin((600 - gap * (cols - 1)) / cols, (498 - gap * (rows - 1)) / rows), w = cols * size + (cols - 1) * gap, h = rows * size + (rows - 1) * gap;
  for (int s = 0; s < n; s++) views_[(size_t)s]->setBounds(40 + (600 - w) / 2 + (s % cols) * (size + gap), 40 + (498 - h) / 2 + (s / cols) * (size + gap), size, size);
  for (auto &it : items_) {
    const String cid = it->comp->getComponentID(); const int k = cid.substring(3).getIntValue();
    const float step = 300.f / (float)board_->size(), at = step * ((float)(k == kBox ? n : k) + .5f);
    if (cid.startsWith("row")) it->comp->setTopLeftPosition(684, roundToInt(40 + at - 8));
    if (cid.startsWith("col")) it->comp->setTopLeftPosition(roundToInt(700 + at - 4), 342);
    if (cid.startsWith("out")) it->comp->setTopLeftPosition(roundToInt(700 + out_->hole(0, k).x - 15), 342);
  }
}
void Panel::step() {
  if (loop >= p.loops()) loop = -1;
  String now; for (int x : {p.loops(), (int)p.blipOn(), (int)p.words, loop, (int)blip, (int)routes, (int)(p.stand != nullptr), out_->pairs()}) now << x << ' ';
  if (now != layoutWas_) {
    layoutWas_ = now; place();
    for (auto &[t, k] : loopTurns_) t->to(id::of(jmax(0, loop), k));
    for (auto &it : items_) { it->comp->setVisible(!it->shown || it->shown()); if (auto *t = dynamic_cast<SettableTooltipClient *>(it.get())) t->setTooltip(p.words ? it->hint : String()); }
    repaint();
  }
  for (auto &it : items_) if (it->comp->isVisible()) it->step();
  map.step();
}
void Panel::showWords(bool v) { p.words = v; setSize(W, height()); step(); repaint(); if (resizeMe) resizeMe(); }
void Panel::openLoop(int s) { loop = loop == s ? -1 : s; if (loop >= 0) blip = false; map.repaint(); step(); }
void Panel::openBlip() {
  blip = !blip;
  if (blip) { loop = -1; if (!p.blipSeen) p.put("blipon", 1.f); p.blipSeen = true; }                         // the first look switches it on
  map.repaint(); step();
}
void Panel::showRoutes(bool v) { routes = v; overFrom = overTo = -1; map.repaint(); step(); }
void Panel::mapMidi(bool v) { mapping = v; map.show(v); step(); }

std::vector<std::pair<String, Rectangle<float>>> Panel::spots() const {
  std::vector<std::pair<String, Rectangle<float>>> v;
  for (auto &it : items_) if (it->midi && it->comp->isVisible()) v.push_back({it->midi(), it->comp->getBounds().toFloat()});
  if (!routes) { for (int i = 0; i < board_->size(); i++) for (int j = 0; j < board_->size(); j++) if (i != j) { const int a = board_->node(i), b = board_->node(j); v.push_back({id::pair("pin", a, b), board_->cell(a, b).translated(700, 40)}); } }
  else for (int i = 0; i < out_->rows(); i++) v.push_back({id::output(out_->source(i)), out_->row(i).translated(700, 40).reduced(4)});
  return v;
}
String Panel::midiAt(Point<int> q) const { for (auto &[pid, r] : spots()) if (r.contains(q.toFloat())) return pid; return {}; }

// ------------------------------------------------------------------ the window
Editor::Editor(Processor &p) : AudioProcessorEditor(p), p_(p), panel_(p) {
  setLookAndFeel(&style_); tips_.setLookAndFeel(&style_);
  addAndMakeVisible(panel_);
  setResizable(true, p.stand == nullptr);
  panel_.resizeMe = [this] { fit(); };
  fit();
  startTimerHz(30);
}
Editor::~Editor() { stopTimer(); tips_.setLookAndFeel(nullptr); setLookAndFeel(nullptr); }
// The width stays when the words come and go, unless the window would be taller than the screen.
void Editor::fit() {
  int w = getWidth() > 0 ? getWidth() : p_.editorWidth > 0 ? p_.editorWidth : Panel::W;
  const double shape = (double)Panel::W / panel_.height();
  if (auto *d = Desktop::getInstance().getDisplays().getPrimaryDisplay()) w = jmin(w, roundToInt((d->userBounds.getHeight() - 60) * shape));
  w = jlimit(Panel::W * 6 / 10, Panel::W * 2, w);
  setResizeLimits(Panel::W / 2, Panel::H / 2, Panel::W * 2, panel_.height() * 2);
  if (auto *c = getConstrainer()) c->setFixedAspectRatio(shape);
  setSize(w, roundToInt(w / shape)); resized();
}
void Editor::resized() {
  const float k = jmin((float)getWidth() / (float)Panel::W, (float)getHeight() / (float)panel_.height());
  if (k <= 0) return;
  panel_.setTransform(AffineTransform::scale(k).translated(jmax(0.f, ((float)getWidth() - k * (float)Panel::W) / 2), jmax(0.f, ((float)getHeight() - k * (float)panel_.height()) / 2)));
  p_.editorWidth = getWidth();
}
