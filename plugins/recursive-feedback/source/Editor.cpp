#include "Editor.h"
#include <BinaryData.h>

using namespace juce;

const Colour Style::ink{0xff191a1c}, Style::paper{0xfff3f2ee}, Style::ochre{0xff9c6a12}, Style::red{0xffc4242b},
    Style::green{0xff0b6e4f}, Style::grey{0xff55585d};

Colour Style::side(int s) {
  static const Colour c[] = {red, green, Colour(0xff1f4f93), Colour(0xffd2601a), Colour(0xff6b3c86), Colour(0xff0f7f92), Colour(0xffb23a6d), Colour(0xff5d5a1e)};
  return c[s & 7];
}

// ------------------------------------------------------------------ style
Style::Style() {
  title_ = Typeface::createSystemTypefaceFor(BinaryData::UrbanistExtraLight_ttf, BinaryData::UrbanistExtraLight_ttfSize);
  text_ = Typeface::createSystemTypefaceFor(BinaryData::InterTight500_ttf, BinaryData::InterTight500_ttfSize);
  bold_ = Typeface::createSystemTypefaceFor(BinaryData::InterTight700_ttf, BinaryData::InterTight700_ttfSize);
  setColour(Slider::textBoxTextColourId, ink);
  setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
  setColour(Slider::textBoxHighlightColourId, ochre.withAlpha(0.35f));
  setColour(Label::textColourId, ink);
  setColour(Label::textWhenEditingColourId, ink);
  setColour(TextEditor::textColourId, ink);
  setColour(TextEditor::highlightedTextColourId, ink);
  setColour(TextEditor::backgroundColourId, paper);
  setColour(CaretComponent::caretColourId, ink);
}
Font Style::title(float h) const { return Font(FontOptions(title_).withHeight(h)); }
Font Style::text(float h) const { return Font(FontOptions(text_).withHeight(h)); }
Font Style::bold(float h) const { return Font(FontOptions(bold_).withHeight(h)); }

void Style::drawLinearSlider(Graphics &g, int x, int y, int w, int h, float pos, float, float, Slider::SliderStyle, Slider &s) {
  if (s.isBar()) { g.setColour(ink); g.fillRect(x, y + h - 1, w, 1); return; }
  const bool vertical = s.isVertical(), hot = s.isMouseOverOrDragging();
  auto r = Rectangle<int>(x, y, w, h).toFloat();
  g.setColour(ink);
  const auto c = r.getCentre();
  Rectangle<float> thumb;
  if (vertical) {
    g.fillRect(c.x - 0.5f, (float)y, 1.f, (float)h);
    g.fillRect(c.x - 1.5f, pos, 3.f, (float)(y + h) - pos);
    thumb = Rectangle<float>(16.f, 16.f).withCentre({c.x, pos});
  } else {
    g.fillRect((float)x, c.y - 0.5f, (float)w, 1.f);
    g.fillRect((float)x, c.y - 1.5f, pos - (float)x, 3.f);
    thumb = Rectangle<float>(16.f, 16.f).withCentre({pos, c.y});
  }
  // squares inside squares
  g.setColour(paper); g.fillRect(thumb);
  g.setColour(ink); g.drawRect(thumb, 1.f); g.drawRect(thumb.reduced(3.f), 1.f);
  g.setColour(hot ? s.findColour(Slider::thumbColourId) : ink); g.fillRect(thumb.reduced(5.5f));
}
Label *Style::createSliderTextBox(Slider &s) {
  auto *l = LookAndFeel_V4::createSliderTextBox(s);
  l->setJustificationType(s.isVertical() ? Justification::centred : Justification::centredRight);
  l->setBorderSize({0, 0, 0, 0});
  l->setMinimumHorizontalScale(0.8f);
  return l;
}
void Style::drawButtonBackground(Graphics &g, Button &b, const Colour &, bool over, bool down) {
  auto r = b.getLocalBounds().toFloat().reduced(0.5f);
  const bool on = b.getToggleState() || down;
  // the matrix's kinds have colours of their own; everything else is black when on
  const Colour lit = b.getRadioGroupId() == 77 ? b.findColour(TextButton::buttonOnColourId) : ink;
  g.setColour(on ? lit : paper.withAlpha(over ? 1.f : 0.55f)); g.fillRect(r);
  g.setColour(ink); g.drawRect(r, 1.f);
}
void Style::drawButtonText(Graphics &g, TextButton &b, bool, bool down) {
  g.setColour(b.getToggleState() || down ? paper : ink);
  g.setFont(bold(12.f));
  g.drawText(b.getButtonText(), b.getLocalBounds().reduced(b.getWidth() > 60 ? 8 : 0, 0), b.getWidth() > 60 ? Justification::centredLeft : Justification::centred);
}
static TextLayout tip(const Style &st, const String &t) {
  AttributedString a; a.append(t, st.text(13.f), Style::paper); a.setLineSpacing(2.f);
  TextLayout l; l.createLayout(a, 300.f); return l;
}
Rectangle<int> Style::getTooltipBounds(const String &t, Point<int> at, Rectangle<int> area) {
  const auto l = tip(*this, t);
  const int w = (int)std::ceil(l.getWidth()) + 20, h = (int)std::ceil(l.getHeight()) + 16;
  return Rectangle<int>(at.x + 12, at.y + 16, w, h).constrainedWithin(area);
}
void Style::drawTooltip(Graphics &g, const String &t, int w, int h) {
  g.fillAll(ink);
  tip(*this, t).draw(g, Rectangle<int>(0, 0, w, h).reduced(10, 8).toFloat());
}

// ------------------------------------------------------------------ cells
Cells::Cells(RangedAudioParameter &p, Style &st, StringArray labels, Colour on)
    : param_(p), style_(st), labels_(std::move(labels)), on_(on),
      attach_(p, [this](float v) { value_ = roundToInt(v); refresh(); }) {
  setTitle(p.getName(100));
  attach_.sendInitialUpdate();
}
void Cells::refresh() {
  const int now = shown ? shown() : value_;
  if (now != lit_) lit_ = now;
  repaint();
}
Rectangle<float> Cells::cell(int i) const {
  const float n = (float)labels_.size() - 1.f + firstWidth, u = ((float)getWidth() - 1.f) / n;
  const float x = i == 0 ? 0.f : (firstWidth + (float)(i - 1)) * u;
  return {x + 0.5f, 0.5f, i == 0 ? firstWidth * u : u, (float)getHeight() - 1.f};
}
void Cells::paint(Graphics &g) {
  g.setFont(style_.bold(11.f));
  for (int i = 0; i < labels_.size(); i++) {
    const auto r = cell(i);
    const bool black = piano && labels_[i].containsChar('#'), lit = i == lit_;
    g.setColour(lit ? on_ : black ? Style::ink : Style::paper.withAlpha(0.55f)); g.fillRect(r);
    g.setColour(Style::ink); g.drawRect(r.withWidth(r.getWidth() + 1.f).getIntersection(getLocalBounds().toFloat()), 1.f);
    g.setColour(lit || black ? Style::paper : Style::ink);
    g.drawText(labels_[i], r, Justification::centred, false);
  }
}
void Cells::pick(Point<float> at) {
  for (int i = 0; i < labels_.size(); i++) if (cell(i).withY(0.f).withHeight((float)getHeight()).contains(at.withY(1.f))) {
    if (picked) picked();
    if (i != value_) attach_.setValueAsPartOfGesture((float)i);
    refresh();
    return;
  }
}
void Cells::mouseDown(const MouseEvent &e) { attach_.beginGesture(); pick(e.position); }
void Cells::mouseDrag(const MouseEvent &e) { pick(e.position); }
void Cells::mouseUp(const MouseEvent &) { attach_.endGesture(); }

Momentary::Momentary(RangedAudioParameter &p, const String &t) : TextButton(t), attach_(p, [](float) {}) {}
void Momentary::buttonStateChanged() {
  TextButton::buttonStateChanged();
  if (isDown() == was_) return;
  was_ = isDown();
  if (was_) { attach_.beginGesture(); attach_.setValueAsPartOfGesture(1.f); }
  else { attach_.setValueAsPartOfGesture(0.f); attach_.endGesture(); }
}

// ------------------------------------------------------------------ the record
Disc::Disc(Processor &p, Style &st, int side) : p_(p), style_(st), side_(side) { setBufferedToImage(false); }
void Disc::step() {
  const auto &m = p_.meters(side_);
  const auto &t = m.trace;
  const float now = t.level[(size_t)((t.pass.load() % rfp::Trace::kRings) * rfp::Trace::kBins) + (size_t)t.bin.load()].load();
  if (now > 0.0005f) awake_ = 600;                      // silent for 20 s: stand still, no more drawing
  else if (awake_ > 0) awake_--;
  if (awake_ == 0 && p_.shownNote(side_) == note_) return;
  note_ = p_.shownNote(side_);
  light_ += 0.004f + 0.05f * jmin(1.f, now);            // the louder the loop, the faster the foil turns
  if (light_ > 1000.f * MathConstants<float>::twoPi) light_ -= 1000.f * MathConstants<float>::twoPi;
  flash_ *= 0.8f;
  if (const int r = m.retunes.load(); r != retunes_) { retunes_ = r; flash_ = 1.f; }
  repaint();
}
void Disc::paint(Graphics &g) {
  constexpr int shades = 12;
  const auto &m = p_.meters(side_);
  const auto &t = m.trace;
  const auto box = getLocalBounds().toFloat();
  const auto c = box.getCentre();
  const float size = box.getWidth(), k0 = size / 290.f, half = jmax(19.f, 29.f * k0);   // half the label
  const int rings = size > 240.f ? 13 : size > 170.f ? 10 : 8, merge = size > 170.f ? 1 : 2, bins = rfp::Trace::kBins / merge;
  const float edge = size > 170.f ? 6.f : 4.f, inner = half * 1.42f + 5.f, outer = size * 0.5f - 2.f * edge - 1.f, dr = (outer - inner) / (float)rings;
  const float bar = jmax(0.62f, k0);

  // the sleeve: squares inside squares, drawn as a line receding into the corner
  if (chosen) { g.setColour(Style::side(side_)); for (int i = 0; i < 2; i++) g.drawRect(box.reduced(1.f + edge * (float)i), edge - 1.f); }
  g.setColour(Style::ink);
  Rectangle<float> last;
  for (int i = 0; i < 3; i++) {
    const float in = 0.5f + edge * (float)i;
    const auto q = box.reduced(in);
    g.drawRect(q, 1.f);
    if (i) for (auto pr : {std::pair{last.getTopLeft(), q.getTopLeft()}, std::pair{last.getTopRight(), q.getTopRight()},
                           std::pair{last.getBottomLeft(), q.getBottomLeft()}, std::pair{last.getBottomRight(), q.getBottomRight()}})
      g.drawLine({pr.first, pr.second}, 1.f);
    last = q;
  }

  // the foil: short lines, each ring leaning its own way, catching the light in turn
  Path quiet[shades], loud[shades];
  const uint32_t pass = t.pass.load(); const int at = t.bin.load() / merge;
  for (int i = 0; i < rings; i++) {
    const uint32_t ringIndex = (pass - (uint32_t)i) % rfp::Trace::kRings;
    const float r0 = inner + (float)i * dr, lean = ((pass - (uint32_t)i) & 1u) ? 0.62f : -0.62f;
    const int fold = 2 + (int)((pass - (uint32_t)i) % 3u);
    for (int b = 0; b < bins; b++) {
      const bool future = i == 0 && b > at;
      float lv = 0.f;
      if (!future) for (int q = 0; q < merge; q++) lv = jmax(lv, t.level[ringIndex * (uint32_t)rfp::Trace::kBins + (uint32_t)(b * merge + q)].load(std::memory_order_relaxed));
      const float a = MathConstants<float>::twoPi * ((float)b + 0.5f) / (float)bins - MathConstants<float>::halfPi;
      const float amp = std::sqrt(jlimit(0.f, 1.f, lv * 0.8f));
      const float shine = 0.5f + 0.5f * std::cos((float)fold * a + lean * 4.f + light_ * (lean > 0 ? 1.f : -1.f));
      const float len = dr * (0.7f + 0.3f * amp);
      const float a1 = a + lean * len / (r0 + len);
      const Point<float> p0{c.x + r0 * std::cos(a), c.y + r0 * std::sin(a)},
                         p1{c.x + (r0 + len) * std::cos(a1), c.y + (r0 + len) * std::sin(a1)};
      // drawn as thin filled bars: much cheaper than stroking a thousand lines
      const bool strong = amp > 0.12f;
      auto w = p1 - p0; w = Point<float>(-w.y, w.x) * (bar * (strong ? 1.15f : 0.6f) / jmax(0.01f, w.getDistanceFromOrigin()));
      (strong ? loud : quiet)[jlimit(0, shades - 1, (int)(shine * shades))].addQuadrilateral(
          p0.x - w.x, p0.y - w.y, p1.x - w.x, p1.y - w.y, p1.x + w.x, p1.y + w.y, p0.x + w.x, p0.y + w.y);
    }
  }
  for (int k = 0; k < shades; k++) {
    const float s = (float)k / (shades - 1);
    if (!quiet[k].isEmpty()) { g.setColour(Colour::greyLevel(0.52f + 0.42f * s)); g.fillPath(quiet[k]); }
    if (!loud[k].isEmpty()) { g.setColour(Colour::greyLevel(0.08f + 0.9f * s * s)); g.fillPath(loud[k]); }
  }

  // the label
  const float rim = jmax(3.f, 4.f * k0);
  auto label = Rectangle<float>(half * 2.f, half * 2.f).withCentre(c);
  g.setColour(Style::side(side_).interpolatedWith(Style::paper, flash_ * 0.7f)); g.fillRect(label.expanded(rim));
  g.setColour(Style::ink); g.drawRect(label.expanded(rim), 1.f);
  g.setColour(Style::paper); g.fillRect(label.reduced(1.f));
  g.setColour(Style::ink); g.drawRect(label.reduced(1.f), 1.f);
  static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  const String note = String(names[p_.shownNote(side_)]) + String(4 + p_.shownOctave(side_));
  g.setFont(style_.title(half * 0.93f));
  g.drawText(note, label.withTrimmedBottom(half * 0.76f).translated(0.f, half * 0.1f), Justification::centred, false);
  g.setFont(style_.bold(jmax(8.f, half * 0.33f)));
  g.drawText(String(roundToInt(m.hz.load())) + " Hz", label.withTrimmedTop(half * 1.24f).expanded(4.f, 0.f), Justification::centred, false);
  g.setFont(style_.bold(12.f));
  g.setColour(Style::ink);
  g.drawText(String(side_ + 1), box.reduced(2.f * edge + 5.f).removeFromTop(14.f), Justification::centredLeft, false);
}

// ------------------------------------------------------------------ matrix
static const char *kindName(int k) { static const char *n[] = {"", "auto", "tone", "pitch", "level", "time", "feed"}; return n[k % rfp::LINKS]; }
static Colour kindColour(int k) {   // chosen to stay readable with paper-coloured text
  static const Colour c[] = {Colours::transparentBlack, Style::ink, Style::red, Style::ochre, Style::green, Colour(0xff1f4f93), Colour(0xff6b3c86)};
  return c[k % rfp::LINKS];
}
MatrixView::MatrixView(Processor &p, Style &st) : p_(p), style_(st) { step(); }
void MatrixView::step() {
  const auto m = p_.matrix(); const int n = p_.loops();
  if (m != shown_ || n != loops_) { shown_ = m; loops_ = n; repaint(); }
}
Rectangle<float> MatrixView::cell(int f, int t) const {
  const float x0 = 20.f, y0 = 16.f, w = ((float)getWidth() - x0 - 1.f) / (float)jmax(1, loops_), h = ((float)getHeight() - y0 - 1.f) / (float)jmax(1, loops_);
  return {x0 + w * (float)t + 0.5f, y0 + h * (float)f + 0.5f, w, h};
}
bool MatrixView::at(Point<float> q, int &f, int &t) const {
  for (f = 0; f < loops_; f++) for (t = 0; t < loops_; t++) if (cell(f, t).contains(q)) return f != t;
  return false;
}
void MatrixView::paint(Graphics &g) {
  for (int i = 0; i < loops_; i++) {
    g.setFont(style_.bold(11.f)); g.setColour(Style::side(i));
    g.drawText(String(i + 1), cell(0, i).withY(0.f).withHeight(15.f), Justification::centred, false);
    g.drawText(String(i + 1), cell(i, 0).withX(0.f).withWidth(16.f), Justification::centred, false);
  }
  for (int f = 0; f < loops_; f++) for (int t = 0; t < loops_; t++) {
    const auto r = cell(f, t); const int k = shown_[(size_t)f][(size_t)t];
    if (f == t) {                       // itself: hatched
      g.saveState(); g.reduceClipRegion(r.toNearestInt()); g.setColour(Style::ink.withAlpha(0.35f));
      for (float x = r.getX() - r.getHeight(); x < r.getRight(); x += 5.f) g.drawLine(x, r.getBottom(), x + r.getHeight(), r.getY(), 0.8f);
      g.restoreState();
    } else { g.setColour(Style::paper.withAlpha(k ? 1.f : 0.55f)); g.fillRect(r); if (k) { g.setColour(kindColour(k)); g.fillRect(r.reduced(2.f).translated(0.5f, 0.5f)); } }
    g.setColour(Style::ink); g.drawRect(r.withWidth(r.getWidth() + 1.f).withHeight(r.getHeight() + 1.f), 1.f);
    if (k && f != t) { g.setColour(Style::paper); g.setFont(style_.bold(11.f)); g.drawText(kindName(k), r, Justification::centred, false); }
  }
}
// Painting on a ready-made patch copies it to "own" first, so nothing you see is lost.
void MatrixView::put(int f, int t) {
  p_.putLink(f, t, painting_);
  step();
}
void MatrixView::mouseDown(const MouseEvent &e) {
  int f, t; painting_ = -1;
  if (!at(e.position, f, t)) return;
  painting_ = shown_[(size_t)f][(size_t)t] == brush ? (int)rfp::OFF : brush;     // the same kind again: off
  put(f, t);
}
void MatrixView::mouseDrag(const MouseEvent &e) { int f, t; if (painting_ >= 0 && at(e.position, f, t)) put(f, t); }
void MatrixView::mouseUp(const MouseEvent &) { painting_ = -1; }
String MatrixView::getTooltip() {
  int f, t;
  if (!at(getMouseXYRelative().toFloat(), f, t)) return {};
  const String a = "Loop " + String(f + 1), b = "loop " + String(t + 1);
  switch (shown_[(size_t)f][(size_t)t]) {
    case rfp::AUTO: return a + " acts on " + b + " in the way Character says.";
    case rfp::TONE: return a + "'s sound is the ring modulator's carrier in " + b + ".";
    case rfp::PITCH: return a + " moves " + b + "'s carrier pitch: slow drift, or FM when Character is high.";
    case rfp::LEVEL: return "When " + a.toLowerCase() + " swells it pushes " + b + " down, then lets go.";
    case rfp::TIME: return a + " bends " + b + "'s delay time, like tape.";
    case rfp::FEED: return a + "'s sound goes into " + b + "'s delay.";
    default: return a + " to " + b + ": not connected. Click to connect.";
  }
}

// ------------------------------------------------------------------ knob
Knob::Knob(Style &st) : style_(st) {
  setSliderStyle(RotaryHorizontalVerticalDrag);
  setTextBoxStyle(NoTextBox, false, 0, 0);
  setRotaryParameters(MathConstants<float>::pi * 1.25f, MathConstants<float>::pi * 2.75f, true);
}
void Knob::paint(Graphics &g) {
  const auto b = getLocalBounds().toFloat().reduced(1.f); const auto c = b.getCentre();
  const float r = b.getWidth() * 0.5f, v = (float)valueToProportionOfLength(getValue());
  const float a0 = MathConstants<float>::pi * 1.25f, a = a0 + v * MathConstants<float>::pi * 1.5f;
  // a ring of short leaning lines, like the discs: lit up to the value
  Path off, on;
  for (int i = 0; i <= 40; i++) {
    const float q = a0 + (float)i / 40.f * MathConstants<float>::pi * 1.5f;
    const auto p0 = c.getPointOnCircumference(r - 8.f, q), p1 = c.getPointOnCircumference(r, q + 0.09f);
    ((float)i / 40.f <= v + 1e-4f && v > 0.f ? on : off).addLineSegment({p0, p1}, 1.8f);
  }
  g.setColour(Style::ink.withAlpha(0.28f)); g.fillPath(off);
  g.setColour(Style::ink); g.fillPath(on);
  const float d = r - 13.f;
  g.setColour(isMouseOverOrDragging() ? Style::paper : Style::paper.withAlpha(0.7f)); g.fillEllipse(Rectangle<float>(2 * d, 2 * d).withCentre(c));
  g.setColour(Style::ink); g.drawEllipse(Rectangle<float>(2 * d, 2 * d).withCentre(c), 1.f);
  g.drawEllipse(Rectangle<float>(2 * d - 8.f, 2 * d - 8.f).withCentre(c), 1.f);
  g.setColour(Style::ochre); g.drawLine({c.getPointOnCircumference(d * 0.25f, a), c.getPointOnCircumference(d - 2.f, a)}, 3.f);
}

// ------------------------------------------------------------------ one side
static RangedAudioParameter &par(Processor &p, const String &n) { auto *q = p.params.getParameter(n); jassert(q != nullptr); return *q; }
// black value text without a box around it
static void plain(Slider &s) {
  s.setColour(Slider::textBoxTextColourId, Style::ink);
  s.setColour(Slider::textBoxOutlineColourId, Colours::transparentBlack);
  s.setColour(Slider::textBoxBackgroundColourId, Colours::transparentBlack);
  s.setColour(Slider::textBoxHighlightColourId, Style::ochre.withAlpha(0.35f));
}
static StringArray digits() { StringArray a{"open"}; for (int i = 1; i <= 12; i++) a.add(String(i)); return a; }

Side::Side(Processor &p, Style &st, int side)
    : s(side), disc(p, st, side),
      note(par(p, id::of(s, id::note)), st, {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, Style::side(s)),
      octave(par(p, id::of(s, id::octave)), st, {"-12", "0", "+12"}, Style::side(s)),
      overtone(par(p, id::of(s, id::overtone)), st, digits(), Style::side(s)),
      glide(par(p, id::of(s, id::glide)), st, {"2 s", "20 s", "60 s"}, Style::ink),
      comp(par(p, id::of(s, id::comp)), st, {"light", "medium", "hard", "max"}, Style::ink),
      on("loop"), input("input"),
      onA(p.params, id::of(s, id::on), on), inputA(p.params, id::of(s, id::input), input),
      retune(par(p, id::of(s, id::retune)), "retune"), clear(par(p, id::of(s, id::clear)), "clear"),
      delayA(p.params, id::of(s, id::delay), delay), ringA(p.params, id::of(s, id::ring), ring), reverbA(p.params, id::of(s, id::reverb), reverb) {
  note.piano = true; overtone.firstWidth = 1.7f;
  note.shown = [&p, side] { return p.shownNote(side); };
  octave.shown = [&p, side] { return p.shownOctave(side) + 1; };
  // clicking takes over from MIDI, keeping the other half (key or octave) as it sounds
  auto keep = [&p, side] {
    if (p.shownNote(side) == (int)par(p, id::of(side, id::note)).convertFrom0to1(par(p, id::of(side, id::note)).getValue())
        && p.shownOctave(side) + 1 == (int)par(p, id::of(side, id::octave)).convertFrom0to1(par(p, id::of(side, id::octave)).getValue())) { p.forgetMidi(side); return; }
    const int n = p.shownNote(side), o = p.shownOctave(side) + 1;
    auto &np = par(p, id::of(side, id::note)); auto &op = par(p, id::of(side, id::octave));
    np.setValueNotifyingHost(np.convertTo0to1((float)n)); op.setValueNotifyingHost(op.convertTo0to1((float)o));
    p.forgetMidi(side);
  };
  note.picked = keep; octave.picked = keep;
  on.setClickingTogglesState(true); input.setClickingTogglesState(true);
  for (auto *sl : {&delay, &ring, &reverb}) {
    sl->setSliderStyle(Slider::LinearHorizontal);
    sl->setTextBoxStyle(Slider::TextBoxRight, false, 74, 20);
    plain(*sl); sl->setColour(Slider::thumbColourId, Style::side(s));
    sl->setScrollWheelEnabled(true);
  }
  delay.setTitle("Delay"); ring.setTitle("Ring mod"); reverb.setTitle("Reverb");
  delay.setDoubleClickReturnValue(true, 8.0); ring.setDoubleClickReturnValue(true, 0.5); reverb.setDoubleClickReturnValue(true, 0.6);

  disc.setTooltip("Each ring is one trip through the delay, newest in the middle. Dark, long lines are loud. Click to see this loop's controls below.");
  note.setTooltip("Pitch of the ring modulator's carrier. MIDI notes set it too.");
  octave.setTooltip("Carrier an octave down or up.");
  overtone.setTooltip("A resonant filter inside the loop, on this overtone of the carrier. Only sound near it keeps going round. Open = off.");
  glide.setTooltip("How slowly the filter moves to a new overtone.");
  comp.setTooltip("How hard the loop is turned down as it gets louder.");
  on.setTooltip("Off: the loop dies away and goes silent.");
  input.setTooltip("Off closes the input: the loop plays on its own.");
  retune.setTooltip("Move the carrier to a new random pitch, up to an octave away. Swells in the loop do this by themselves.");
  clear.setTooltip("Silence the loop. It can start again from new input or from its own noise.");
  delay.setTooltip("Time round the loop, in steps of 1/8 beat.");
  ring.setTooltip("0 % is a plain echo, 100 % is full ring modulation on every trip.");
  reverb.setTooltip("Reverb inside the loop.");
}

// ------------------------------------------------------------------ the whole panel
static StringArray counts() { return {"2", "3", "4", "5", "6", "7", "8"}; }
Panel::Panel(Processor &p, Style &st)
    : p_(p), style_(st),
      mixA_(p.params, id::mix, mix_), gainA_(p.params, id::gain, gain_), feedA_(p.params, id::feed, feed_), bpmA_(p.params, id::bpm, bpm_),
      mono_(par(p, id::mono), st, {"stereo", "mono"}, Style::ink), sync_(par(p, id::sync), st, {"own", "Live"}, Style::ink),
      midi_(par(p, id::midi), st, {"all", "by ch"}, Style::ink), loops_(par(p, id::loops), st, counts(), Style::ochre),
      outputs_(par(p, id::outputs), st, {"stereo mix", "pairs", "separate"}, Style::ink),
      patch_(par(p, id::patch), st, {"ring", "pairs", "all", "own"}, Style::ink),
      cross_(st), character_(st), crossA_(p.params, id::cross, cross_), characterA_(p.params, id::character, character_), matrix_(p, st), map_(p, st, matrix_) {
  setOpaque(true);
  for (int s = 0; s < rfp::kMaxLoops; s++) {
    auto *d = sides_.add(new Side(p, st, s));
    d->disc.picked = [this, s] { showPair(s / 2); };
    for (Component *c : std::initializer_list<Component *>{&d->disc, &d->note, &d->octave, &d->overtone, &d->glide, &d->comp, &d->on, &d->input,
                                                          &d->retune, &d->clear, &d->delay, &d->ring, &d->reverb}) addChildComponent(c);
  }
  for (auto *f : {&mix_, &gain_, &feed_}) {
    f->setSliderStyle(Slider::LinearVertical);
    f->setTextBoxStyle(Slider::TextBoxBelow, false, 40, 16);
    plain(*f); f->setColour(Slider::thumbColourId, Style::ochre);
    addAndMakeVisible(f);
  }
  mix_.setTitle("Mix"); gain_.setTitle("Loop gain"); feed_.setTitle("Input feed"); bpm_.setTitle("Own tempo");
  cross_.setTitle("Cross"); character_.setTitle("Character");
  mix_.setDoubleClickReturnValue(true, 0.5); gain_.setDoubleClickReturnValue(true, 0.6); feed_.setDoubleClickReturnValue(true, 0.82);
  bpm_.setDoubleClickReturnValue(true, 150.0); cross_.setDoubleClickReturnValue(true, 0.0); character_.setDoubleClickReturnValue(true, 0.3);
  mix_.setTooltip("Dry input against the loops. Both are full in the middle.");
  gain_.setTooltip("How much comes back round the loops. Low dies away, high keeps going.");
  feed_.setTooltip("How much of the input goes into the loops. The dry sound stays the same.");
  bpm_.setSliderStyle(Slider::LinearBar); bpm_.setTextBoxStyle(Slider::TextBoxLeft, false, 100, 18);
  plain(bpm_);
  bpm_.setTooltip("The tempo used when sync is on \"own\", or when the host gives none. Drag, or double-click to type.");
  for (auto *c : {&mono_, &sync_, &midi_, &loops_, &outputs_, &patch_}) addAndMakeVisible(c);
  for (auto *c : {&cross_, &character_}) addAndMakeVisible(c);
  addAndMakeVisible(bpm_); addAndMakeVisible(matrix_);
  mono_.setTooltip("Mono: every loop gets left and right mixed together. Stereo: odd loops get left, even loops right.");
  sync_.setTooltip("Live: delay times follow the host's tempo. Own: they use the tempo below.");
  midi_.setTooltip("All: every MIDI note sets every carrier. By channel: MIDI channel 1 plays loop 1, channel 2 loop 2, and so on.");
  loops_.setTooltip("How many loops are running.");
  outputs_.setTooltip("Stereo mix: all loops, spread from left to right. Pairs: loops 1 + 2 on the main output, 3 + 4 on Out 2, 5 + 6 on Out 3, 7 + 8 on Out 4. "
                      "Separate: every loop on an output of its own.");
  patch_.setTooltip("Ring: each loop acts on the next, the last on the first. Pairs: 1 and 2, 3 and 4, ... All: everyone on everyone. Own: what you painted.");
  cross_.setTooltip("How strongly the loops act on each other. At zero they are separate.");
  character_.setTooltip("Slow: swells push neighbours down and drift their pitch, so the loops take turns. Fast: they modulate each other at audio speed, up to one loop's sound being the next one's carrier.");
  static const char *tips[] = {"", "Auto: follows the Character knob.", "Tone: the sender's sound replaces the sine carrier. Works through ring mod, so keep that up.",
    "Pitch: the sender moves the carrier. Slow drift, or FM when Character is high.", "Level: the sender's swell pushes the receiver down, then lets go.",
    "Time: the sender bends the delay time, like tape.", "Feed: the sender's sound goes into the receiver's delay."};
  for (int k = 1; k < rfp::LINKS; k++) {
    auto *b = brushes_.add(new TextButton(kindName(k)));
    b->setRadioGroupId(77); b->setClickingTogglesState(true); b->setToggleState(k == rfp::AUTO, dontSendNotification);
    b->setTooltip(String(tips[k]) + " Pick it, then click cells above.");
    b->setColour(TextButton::buttonOnColourId, kindColour(k));
    b->onClick = [this, k] { matrix_.brush = k; };
    addAndMakeVisible(b);
  }
  clearPins_.setTooltip("Take every connection out. Press again to put them back.");
  clearPins_.onClick = [this] { p_.clearPins(); matrix_.step(); };
  clearLoops_.setTooltip("Empty every loop at once. The settings stay.");
  clearLoops_.onClick = [this] { p_.clearLoops(); };
  mapButton_.setTooltip("Map the knobs and pads of a MIDI controller to the controls. The mapping is saved with the Live set, and can be saved to a file.");
  mapButton_.onClick = [this] { mapMidi(!map_.isVisible()); };
  for (auto *b : {&clearPins_, &clearLoops_, &mapButton_}) addAndMakeVisible(b);
  auto mid = [](Component &c, const String &pid) { c.getProperties().set("mid", pid); };
  mid(mix_, id::mix); mid(gain_, id::gain); mid(feed_, id::feed); mid(bpm_, id::bpm); mid(mono_, id::mono); mid(sync_, id::sync); mid(midi_, id::midi);
  mid(loops_, id::loops); mid(outputs_, id::outputs); mid(patch_, id::patch); mid(cross_, id::cross); mid(character_, id::character);
  mid(clearPins_, "clearpins"); mid(clearLoops_, "clearloops");
  for (auto *d : sides_) {
    const std::pair<Component *, const String &> all[] = {{&d->note, id::note}, {&d->octave, id::octave}, {&d->overtone, id::overtone}, {&d->glide, id::glide},
      {&d->comp, id::comp}, {&d->on, id::on}, {&d->input, id::input}, {&d->retune, id::retune}, {&d->clear, id::clear}, {&d->delay, id::delay}, {&d->ring, id::ring}, {&d->reverb, id::reverb}};
    for (auto &[c, n] : all) mid(*c, id::of(d->s, n));
  }
  addChildComponent(map_);
  setSize(W, H);
  step();
}
void Panel::showPair(int pair) {
  pair = jlimit(0, (p_.loops() - 1) / 2, pair);
  pair_ = pair;
  for (auto *d : sides_) {
    const bool show = d->s / 2 == pair && d->s < p_.loops();
    for (Component *c : std::initializer_list<Component *>{&d->note, &d->octave, &d->overtone, &d->glide, &d->comp, &d->on, &d->input,
                                                          &d->retune, &d->clear, &d->delay, &d->ring, &d->reverb}) c->setVisible(show);
    d->disc.setVisible(d->s < p_.loops());
    d->disc.chosen = show && p_.loops() > 2;
  }
  repaint();
}
void Panel::resized() {
  // the discs share the area on the left: one row up to four, two rows from five on
  const int n = p_.loops(), rows = n > 4 ? 2 : 1, columns = n > 4 ? 4 : n, gap = 16, areaW = 600, areaH = 308;
  const int size = jmin(290, (areaW - gap * (columns - 1)) / columns, (areaH - gap * (rows - 1)) / rows);
  const int y0 = 104 + (areaH - rows * size - (rows - 1) * gap) / 2;
  const int step = columns > 1 ? (areaW - size) / (columns - 1) : 0;
  for (auto *d : sides_) {
    d->disc.setBounds(40 + (d->s % columns) * step, y0 + jmin(d->s / columns, 1) * (size + gap), size, size);
    const int x = left(d->s);
    d->note.setBounds(x, 452, 301, 34); d->octave.setBounds(x + 310, 452, 90, 34);
    d->overtone.setBounds(x, 510, 301, 24); d->glide.setBounds(x + 310, 510, 90, 24);
    d->delay.setBounds(x + 76, 542, 324, 26); d->ring.setBounds(x + 76, 568, 324, 26); d->reverb.setBounds(x + 76, 594, 324, 26);
    d->comp.setBounds(x + 84, 626, 316, 24);
    TextButton *b[] = {&d->on, &d->input, &d->retune, &d->clear};
    for (int i = 0; i < 4; i++) b[i]->setBounds(x + i * 102, 662, 94, 28);
  }
  map_.setBounds(getLocalBounds());
  clearPins_.setBounds(946, 184, 54, 18); clearLoops_.setBounds(946, 30, 54, 22); mapButton_.setBounds(460, 726, 120, 18);
  loops_.setBounds(740, 30, 198, 22); outputs_.setBounds(740, 60, 260, 22);
  cross_.setBounds(666, 104, 76, 76); character_.setBounds(840, 104, 76, 76);
  patch_.setBounds(664, 204, 336, 22);
  matrix_.setBounds(660, 230, 341, 156);
  for (int i = 0; i < brushes_.size(); i++) brushes_[i]->setBounds(664 + i * 56, 390, 57, 22);
  mix_.setBounds(460, 462, 40, 140); gain_.setBounds(500, 462, 40, 140); feed_.setBounds(540, 462, 40, 140);
  mono_.setBounds(502, 610, 78, 20); midi_.setBounds(502, 636, 78, 20); sync_.setBounds(502, 662, 78, 20);
  bpm_.setBounds(502, 686, 78, 18);
}
void Panel::step() {
  if (count_ != p_.loops()) { count_ = p_.loops(); resized(); showPair(pair_ < 0 ? 0 : pair_); }
  matrix_.step(); map_.step();
  for (auto *d : sides_) if (d->s < count_) { d->disc.step(); d->note.refresh(); d->octave.refresh(); }
  bpm_.setAlpha(p_.synced.load() ? 0.35f : 1.f);
  repaint(40, 698, 960, 34);
  repaint(744, 122, 90, 40); repaint(918, 122, 90, 40);
}
void Panel::paint(Graphics &g) {
  // silver card
  ColourGradient foil(Colour(0xffe3e4e5), 0.f, 0.f, Colour(0xffc3c5c9), (float)W, (float)H, false);
  foil.addColour(0.35, Colour(0xffcfd1d4)); foil.addColour(0.55, Colour(0xffe2e3e4)); foil.addColour(0.8, Colour(0xffc9cbcf));
  g.setGradientFill(foil); g.fillAll();

  g.setColour(Style::ochre); g.setFont(style_.title(66.f));
  g.drawText("RECURSIVE FEEDBACK", 36, 20, 600, 70, Justification::centredLeft, false);
  g.setColour(Style::ink); g.setFont(style_.bold(12.f));
  g.drawText("loops", 664, 30, 76, 22, Justification::centredLeft, false);
  g.drawText("output", 664, 60, 76, 22, Justification::centredLeft, false);

  auto knob = [&](int x, const String &name, const String &value) {
    g.setFont(style_.bold(12.f)); g.setColour(Style::ink); g.drawText(name, x, 124, 86, 16, Justification::centredLeft, false);
    g.setFont(style_.text(12.f)); g.setColour(Style::grey); g.drawText(value, x, 141, 86, 16, Justification::centredLeft, false);
  };
  knob(750, "cross", String(roundToInt(cross_.getValue() * 100.0)) + " %");
  const double ch = character_.getValue();
  knob(924, "character", ch < 0.34 ? "slow" : ch < 0.67 ? "between" : "fast");

  g.setColour(Style::ink); g.setFont(style_.bold(11.f));
  g.drawText("who modulates whom: rows send, columns receive", 664, 186, 336, 16, Justification::centredLeft, false);
  g.drawFittedText("mix", 460, 432, 40, 28, Justification::centredBottom, 2);
  g.drawFittedText("loop\ngain", 500, 432, 40, 28, Justification::centredBottom, 2);
  g.drawFittedText("input\nfeed", 540, 432, 40, 28, Justification::centredBottom, 2);
  g.drawText("input", 460, 610, 42, 20, Justification::centredLeft);
  g.drawText("midi", 460, 636, 42, 20, Justification::centredLeft);
  g.drawText("tempo", 460, 662, 42, 20, Justification::centredLeft);
  g.drawText(String(p_.bpmNow.load(), 1) + " bpm", 460, 708, 120, 16, Justification::centredRight, false);

  for (auto *d : sides_) {
    const int s = d->s, x = left(s);
    if (s / 2 != pair_) continue;
    if (s >= count_) {
      g.setFont(style_.text(12.f)); g.setColour(Style::grey);
      g.drawText("Add a loop to use this side.", x, 452, 400, 34, Justification::centredLeft, false);
      continue;
    }
    g.setFont(style_.bold(11.f));
    g.setColour(Style::side(s)); g.fillRect(x, 432, 16, 16);
    g.setColour(Style::paper); g.drawText(String(s + 1), x, 432, 16, 16, Justification::centred, false);
    g.setColour(Style::ink);
    g.drawText("carrier", x + 22, 432, 200, 16, Justification::centredLeft);
    g.drawText("octave", x + 310, 432, 90, 16, Justification::centredLeft);
    g.drawText("filter overtone", x, 492, 200, 16, Justification::centredLeft);
    g.drawText("glide", x + 310, 492, 90, 16, Justification::centredLeft);
    g.drawText("delay", x, 542, 76, 26, Justification::centredLeft);
    g.drawText("ring mod", x, 568, 76, 26, Justification::centredLeft);
    g.drawText("reverb", x, 594, 76, 26, Justification::centredLeft);
    g.drawText("compressor", x, 626, 84, 24, Justification::centredLeft);

    const auto &m = p_.meters(s);
    const float fhz = m.filterHz.load();
    const String info[] = {String(m.delaySeconds.load(), 2) + " s" + (m.clamped.load() ? " (longest)" : ""),
                           "comp " + String(jmin(0.f, Decibels::gainToDecibels(m.comp.load())), 1) + " dB",
                           fhz > 0.f ? "filter " + String(roundToInt(fhz)) + " Hz" : String("filter open")};
    g.setFont(style_.text(12.f)); g.setColour(Style::grey);
    for (int i = 0; i < 3; i++) g.drawText(info[i], x + i * 102, 700, 110, 16, Justification::centredLeft, false);
  }
}

// ------------------------------------------------------------------ MIDI mapping
MapView::MapView(Processor &p, Style &st, MatrixView &m) : p_(p), style_(st), matrix_(m) {
  for (auto *b : {&remove, &removeAll, &save, &load}) addAndMakeVisible(b);
  remove.onClick = [this] {
    if (picked.isEmpty()) { said = "Click a mapped control first."; repaint(); return; }
    p_.unlinkMidi(picked); said = "Removed."; repaint();
  };
  removeAll.onClick = [this] {
    if (sure_ == 0) { sure_ = 90; removeAll.setButtonText("sure?"); return; }
    sure_ = 0; removeAll.setButtonText("remove all"); p_.setMidiLinks({}); said = "All mappings removed."; repaint();
  };
  const auto start = File::getSpecialLocation(File::userDocumentsDirectory).getChildFile("recursive-feedback-midi.json");
  save.onClick = [this, start] {
    chooser_ = std::make_unique<FileChooser>("Save the MIDI mapping", start, "*.json");
    chooser_->launchAsync(FileBrowserComponent::saveMode | FileBrowserComponent::canSelectFiles | FileBrowserComponent::warnAboutOverwriting, [this](const FileChooser &c) {
      const auto f = c.getResult(); if (f == File()) return;
      said = f.replaceWithText(p_.midiMapText()) ? "Saved as " + f.getFileName() + "." : String("That file could not be written."); repaint();
    });
  };
  load.onClick = [this, start] {
    chooser_ = std::make_unique<FileChooser>("Load a MIDI mapping", start, "*.json");
    chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser &c) {
      const auto f = c.getResult(); if (f == File()) return;
      said = p_.setMidiMapText(f.loadFileAsString()) ? "Loaded " + String((int)p_.midiLinks().size()) + " mappings." : String("That is not a mapping file."); repaint();
    });
  };
}
MapView::~MapView() { p_.learning = false; }
void MapView::show(bool on) {
  picked = {}; p_.learning = false; seen_ = p_.lastMidi();
  said = "Click a control, then move a knob or hit a pad.";
  setVisible(on); if (on) toFront(false);
}
void MapView::resized() {
  int x = 40; for (auto *b : {&remove, &removeAll, &save, &load}) { b->setBounds(x, 62, 84, 24); x += 92; }
}
// Only what can be seen can be mapped, so per-loop controls are those of the pair that is open.
std::vector<std::pair<String, Rectangle<int>>> MapView::spots() const {
  std::vector<std::pair<String, Rectangle<int>>> all;
  if (auto *parent = getParentComponent())
    for (auto *c : parent->getChildren()) if (c->isVisible() && c->getProperties().contains("mid")) all.push_back({c->getProperties()["mid"].toString(), c->getBounds()});
  return all;
}
String MapView::under(Point<int> at) const {
  for (auto &[pid, r] : spots()) if (r.contains(at)) return pid;
  int f, t;
  if (matrix_.getBounds().contains(at) && matrix_.at((at - matrix_.getPosition()).toFloat(), f, t)) return "pin" + String(f + 1) + String(t + 1);
  return {};
}
bool MapView::hitTest(int x, int y) {
  if (Rectangle<int>(36, 20, 600, 70).contains(x, y) || matrix_.getBounds().contains(x, y)) return true;
  return under({x, y}).isNotEmpty();
}
void MapView::pick(const String &pid) {
  picked = pid; p_.learning = pid.isNotEmpty(); seen_ = p_.lastMidi();
  said = pid.isEmpty() ? "Click a control, then move a knob or hit a pad." : "Now move a knob or hit a pad.";
  for (auto &m : p_.midiLinks()) if (m.id == pid) said = label(m) + ", channel " + String(m.channel) + ". Move another knob to change it.";
  repaint();
}
void MapView::mouseDown(const MouseEvent &e) { const auto pid = under(e.getPosition()); if (pid.isNotEmpty()) pick(pid == picked ? String() : pid); }
String MapView::label(const MidiLink &m) {
  return m.note ? MidiMessage::getMidiNoteName(m.number, true, true, 3) : "cc " + String(m.number);   // C3 = 60, as in Live
}
void MapView::step() {
  if (!isVisible()) return;
  if (sure_ > 0 && --sure_ == 0) removeAll.setButtonText("remove all");
  const auto e = p_.lastMidi();
  if (e == seen_) return;
  seen_ = e;
  const MidiLink m{picked, Processor::eventIsNote(e), Processor::eventChannel(e), Processor::eventNumber(e)};
  said = label(m) + ", channel " + String(m.channel);
  if (picked.isNotEmpty()) { p_.linkMidi(picked, e); said << " is mapped."; } else said << ". Click a control to map it.";
  repaint();
}
void MapView::paint(Graphics &g) {
  g.setColour(Colour(0xffdcddde)); g.fillRect(36, 20, 600, 72);
  g.setColour(Style::ink); g.setFont(style_.bold(14.f)); g.drawText(said, 40, 30, 590, 22, Justification::centredLeft);
  const auto links = p_.midiLinks();
  auto mark = [&](const String &pid, Rectangle<float> r, bool always) {
    const MidiLink *m = nullptr; for (auto &x : links) if (x.id == pid) m = &x;
    const bool on = pid == picked;
    if (!always && !m && !on) return;
    g.setColour(Style::ochre.withAlpha(on ? 0.45f : 0.12f)); g.fillRect(r);
    g.setColour(Style::ochre); g.drawRect(r, on ? 3.f : 1.f);
    if (!m) return;
    const auto t = label(*m);
    g.setFont(style_.bold(10.f));
    auto box = Rectangle<float>(6.f + 6.f * (float)t.length(), 13.f).withRightX(r.getRight() + 3.f).withY(r.getY() - 4.f);
    g.setColour(Style::ink); g.fillRect(box); g.setColour(Style::paper); g.drawText(t, box, Justification::centred, false);
  };
  for (auto &[pid, r] : spots()) mark(pid, r.toFloat().expanded(1.f), true);
  for (int f = 0; f < p_.loops(); f++) for (int t = 0; t < p_.loops(); t++) if (f != t)
    mark("pin" + String(f + 1) + String(t + 1), matrix_.cell(f, t) + matrix_.getPosition().toFloat(), false);
}

// ------------------------------------------------------------------ window
Editor::Editor(Processor &p) : AudioProcessorEditor(p), p_(p), panel_(p, style_) {
  setLookAndFeel(&style_);
  addAndMakeVisible(panel_);
  setResizable(true, true);
  getConstrainer()->setFixedAspectRatio((double)Panel::W / Panel::H);
  setResizeLimits(Panel::W * 6 / 10, Panel::H * 6 / 10, Panel::W * 2, Panel::H * 2);
  const int w = jlimit(Panel::W * 6 / 10, Panel::W * 2, p.editorWidth > 0 ? p.editorWidth : Panel::W);
  setSize(w, roundToInt((double)w * Panel::H / Panel::W));
  startTimerHz(30);
}
Editor::~Editor() { stopTimer(); setLookAndFeel(nullptr); }
void Editor::resized() {
  panel_.setBounds(0, 0, Panel::W, Panel::H);
  panel_.setTransform(AffineTransform::scale((float)getWidth() / Panel::W, (float)getHeight() / Panel::H));
  p_.editorWidth = getWidth();
}
