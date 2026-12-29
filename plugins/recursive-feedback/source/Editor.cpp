#include "Editor.h"
#include <BinaryData.h>

using namespace juce;

const Colour Style::ink{0xff191a1c}, Style::paper{0xfff3f2ee}, Style::ochre{0xff9c6a12}, Style::red{0xffc4242b},
    Style::green{0xff0b6e4f}, Style::grey{0xff55585d};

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
  g.setColour(on ? ink : paper.withAlpha(over ? 1.f : 0.55f)); g.fillRect(r);
  g.setColour(ink); g.drawRect(r, 1.f);
}
void Style::drawButtonText(Graphics &g, TextButton &b, bool, bool down) {
  g.setColour(b.getToggleState() || down ? paper : ink);
  g.setFont(bold(12.f));
  g.drawText(b.getButtonText(), b.getLocalBounds().reduced(8, 0), Justification::centredLeft);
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
  constexpr int rings = 13, bins = rfp::Trace::kBins, shades = 12;
  const auto &m = p_.meters(side_);
  const auto &t = m.trace;
  const auto box = getLocalBounds().toFloat();
  const auto c = box.getCentre();
  const float inner = 46.f, outer = box.getWidth() * 0.5f - 13.f, dr = (outer - inner) / rings;

  // the sleeve: squares inside squares, drawn as a line receding into the corner
  g.setColour(Style::ink);
  Rectangle<float> last;
  for (int i = 0; i < 3; i++) {
    const float in = 0.5f + 6.f * (float)i;
    const auto q = box.reduced(in);
    g.drawRect(q, 1.f);
    if (i) for (auto pr : {std::pair{last.getTopLeft(), q.getTopLeft()}, std::pair{last.getTopRight(), q.getTopRight()},
                           std::pair{last.getBottomLeft(), q.getBottomLeft()}, std::pair{last.getBottomRight(), q.getBottomRight()}})
      g.drawLine({pr.first, pr.second}, 1.f);
    last = q;
  }

  // the foil: short lines, each ring leaning its own way, catching the light in turn
  Path quiet[shades], loud[shades];
  const uint32_t pass = t.pass.load(); const int at = t.bin.load();
  for (int i = 0; i < rings; i++) {
    const uint32_t ringIndex = (pass - (uint32_t)i) % rfp::Trace::kRings;
    const float r0 = inner + (float)i * dr, lean = ((pass - (uint32_t)i) & 1u) ? 0.62f : -0.62f;
    const int fold = 2 + (int)((pass - (uint32_t)i) % 3u);
    for (int b = 0; b < bins; b++) {
      const bool future = i == 0 && b > at;
      const float lv = future ? 0.f : t.level[ringIndex * (uint32_t)bins + (uint32_t)b].load(std::memory_order_relaxed);
      const float a = MathConstants<float>::twoPi * ((float)b + 0.5f) / (float)bins - MathConstants<float>::halfPi;
      const float amp = std::sqrt(jlimit(0.f, 1.f, lv * 0.8f));
      const float shine = 0.5f + 0.5f * std::cos((float)fold * a + lean * 4.f + light_ * (lean > 0 ? 1.f : -1.f));
      const float len = dr * (0.7f + 0.3f * amp);
      const float a1 = a + lean * len / (r0 + len);
      const Point<float> p0{c.x + r0 * std::cos(a), c.y + r0 * std::sin(a)},
                         p1{c.x + (r0 + len) * std::cos(a1), c.y + (r0 + len) * std::sin(a1)};
      // drawn as thin filled bars: much cheaper than stroking a thousand lines
      const bool strong = amp > 0.12f;
      auto w = p1 - p0; w = Point<float>(-w.y, w.x) * ((strong ? 1.15f : 0.6f) / jmax(0.01f, w.getDistanceFromOrigin()));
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
  auto label = Rectangle<float>(58.f, 58.f).withCentre(c);
  g.setColour(Style::side(side_).interpolatedWith(Style::paper, flash_ * 0.7f)); g.fillRect(label.expanded(4.f));
  g.setColour(Style::ink); g.drawRect(label.expanded(4.f), 1.f);
  g.setColour(Style::paper); g.fillRect(label.reduced(1.f));
  g.setColour(Style::ink); g.drawRect(label.reduced(1.f), 1.f);
  static const char *names[] = {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"};
  g.setFont(style_.title(27.f));
  g.drawText(String(names[p_.shownNote(side_)]) + String(4 + p_.shownOctave(side_)), label.withTrimmedBottom(22.f).translated(0.f, 3.f), Justification::centred, false);
  g.setFont(style_.bold(9.5f));
  g.drawText(String(roundToInt(m.hz.load())) + " Hz", label.withTrimmedTop(36.f), Justification::centred, false);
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

  disc.setTooltip("Each ring is one trip through the delay, newest in the middle. Dark, long lines are loud.");
  note.setTooltip("Pitch of the ring modulator's carrier. MIDI notes set it too.");
  octave.setTooltip("Carrier an octave down or up.");
  overtone.setTooltip("A resonant filter inside the loop, on this overtone of the carrier. Only sound near it keeps going round. Open = off.");
  glide.setTooltip("How slowly the filter moves to a new overtone.");
  comp.setTooltip("How hard the loop is turned down as it gets louder.");
  on.setTooltip("Off: the loop dies away and this side goes silent.");
  input.setTooltip("Off closes the input: the loop plays on its own.");
  retune.setTooltip("Move the carrier to a new random pitch, up to an octave away. Swells in the loop do this by themselves.");
  clear.setTooltip("Silence the loop. It can start again from new input or from its own noise.");
  delay.setTooltip("Time round the loop, in steps of 1/8 beat.");
  ring.setTooltip("0 % is a plain echo, 100 % is full ring modulation on every trip.");
  reverb.setTooltip("Reverb inside the loop.");
}

// ------------------------------------------------------------------ the whole panel
Panel::Panel(Processor &p, Style &st)
    : p_(p), style_(st),
      mixA_(p.params, id::mix, mix_), gainA_(p.params, id::gain, gain_), feedA_(p.params, id::feed, feed_), bpmA_(p.params, id::bpm, bpm_),
      mono_(par(p, id::mono), st, {"stereo", "mono"}, Style::ink), sync_(par(p, id::sync), st, {"own", "Live"}, Style::ink),
      midi_(par(p, id::midi), st, {"both", "ch 1, 2"}, Style::ink) {
  setOpaque(true);
  for (int s = 0; s < 2; s++) {
    auto *d = sides_.add(new Side(p, st, s));
    for (Component *c : std::initializer_list<Component *>{&d->disc, &d->note, &d->octave, &d->overtone, &d->glide, &d->comp, &d->on, &d->input,
                                                          &d->retune, &d->clear, &d->delay, &d->ring, &d->reverb}) addAndMakeVisible(c);
  }
  for (auto *f : {&mix_, &gain_, &feed_}) {
    f->setSliderStyle(Slider::LinearVertical);
    f->setTextBoxStyle(Slider::TextBoxBelow, false, 40, 16);
    plain(*f); f->setColour(Slider::thumbColourId, Style::ochre);
    addAndMakeVisible(f);
  }
  mix_.setTitle("Mix"); gain_.setTitle("Loop gain"); feed_.setTitle("Input feed"); bpm_.setTitle("Own tempo");
  mix_.setDoubleClickReturnValue(true, 0.5); gain_.setDoubleClickReturnValue(true, 0.6); feed_.setDoubleClickReturnValue(true, 0.82);
  bpm_.setDoubleClickReturnValue(true, 150.0);
  mix_.setTooltip("Dry input against the loops. Both are full in the middle.");
  gain_.setTooltip("How much comes back round the loop. Low dies away, high keeps going.");
  feed_.setTooltip("How much of the input goes into the loops. The dry sound stays the same.");
  bpm_.setSliderStyle(Slider::LinearHorizontal); bpm_.setTextBoxStyle(Slider::TextBoxBelow, false, 100, 18);
  plain(bpm_); bpm_.setColour(Slider::thumbColourId, Style::ochre);
  bpm_.setTooltip("The tempo used when sync is on \"own\", or when the host gives none.");
  for (auto *c : {&mono_, &sync_, &midi_}) addAndMakeVisible(c);
  addAndMakeVisible(bpm_);
  mono_.setTooltip("Mono: both loops get left and right mixed together.");
  sync_.setTooltip("Live: delay times follow the host's tempo. Own: they use the tempo below.");
  midi_.setTooltip("Both: every MIDI note sets both carriers. Ch 1, 2: channel 1 plays the left side, channel 2 the right.");
  setSize(W, H);
}
void Panel::resized() {
  for (auto *d : sides_) {
    const int x = left(d->s);
    const int disc = d->s ? x + 110 : x, btn = d->s ? x : x + 306;
    d->disc.setBounds(disc, 108, 290, 290);
    d->on.setBounds(btn, 108, 94, 32); d->input.setBounds(btn, 148, 94, 32);
    d->retune.setBounds(btn, 188, 94, 32); d->clear.setBounds(btn, 228, 94, 32);
    d->note.setBounds(x, 428, 301, 38); d->octave.setBounds(x + 310, 428, 90, 38);
    d->overtone.setBounds(x, 492, 301, 26); d->glide.setBounds(x + 310, 492, 90, 26);
    d->delay.setBounds(x + 76, 530, 324, 26); d->ring.setBounds(x + 76, 558, 324, 26); d->reverb.setBounds(x + 76, 586, 324, 26);
    d->comp.setBounds(x + 84, 620, 316, 24);
  }
  mix_.setBounds(460, 142, 40, 256); gain_.setBounds(500, 142, 40, 256); feed_.setBounds(540, 142, 40, 256);
  mono_.setBounds(460, 428, 120, 26); sync_.setBounds(460, 492, 120, 26);
  bpm_.setBounds(456, 526, 128, 44); midi_.setBounds(460, 620, 120, 24);
}
void Panel::step() {
  for (auto *d : sides_) { d->disc.step(); d->note.refresh(); d->octave.refresh(); repaint(readout(d->s)); }
  bpm_.setAlpha(p_.synced.load() ? 0.35f : 1.f);
  repaint(700, 24, 300, 66);
}
void Panel::paint(Graphics &g) {
  // silver card
  ColourGradient foil(Colour(0xffe3e4e5), 0.f, 0.f, Colour(0xffc3c5c9), (float)W, (float)H, false);
  foil.addColour(0.35, Colour(0xffcfd1d4)); foil.addColour(0.55, Colour(0xffe2e3e4)); foil.addColour(0.8, Colour(0xffc9cbcf));
  g.setGradientFill(foil); g.fillAll();

  g.setColour(Style::ochre); g.setFont(style_.title(66.f));
  g.drawText("RECURSIVE FEEDBACK", 36, 22, 720, 70, Justification::centredLeft, false);
  g.setColour(Style::ink); g.setFont(style_.bold(12.f));
  const float bpm = p_.bpmNow.load();
  g.drawText("delay, ring modulation, reverb, filter, vca", 700, 38, 300, 16, Justification::centredRight, false);
  g.drawText(String(bpm, 1) + (p_.synced.load() ? " bpm, from Live" : " bpm, own tempo"), 700, 56, 300, 16, Justification::centredRight, false);

  g.setFont(style_.bold(11.f));
  g.drawFittedText("mix", 460, 108, 40, 28, Justification::centredBottom, 2);
  g.drawFittedText("loop\ngain", 500, 108, 40, 28, Justification::centredBottom, 2);
  g.drawFittedText("input\nfeed", 540, 108, 40, 28, Justification::centredBottom, 2);
  g.drawText("input", 460, 410, 120, 16, Justification::centredLeft);
  g.drawText("tempo", 460, 474, 120, 16, Justification::centredLeft);
  g.drawText("midi notes to", 460, 602, 120, 16, Justification::centredLeft);
  for (int s = 0; s < 2; s++) {
    const int x = left(s);
    g.drawText(s ? "right carrier" : "left carrier", x, 410, 200, 16, Justification::centredLeft);
    g.drawText("octave", x + 310, 410, 90, 16, Justification::centredLeft);
    g.drawText("filter overtone", x, 474, 200, 16, Justification::centredLeft);
    g.drawText("glide", x + 310, 474, 90, 16, Justification::centredLeft);
    g.drawText("delay", x, 530, 76, 26, Justification::centredLeft);
    g.drawText("ring mod", x, 558, 76, 26, Justification::centredLeft);
    g.drawText("reverb", x, 586, 76, 26, Justification::centredLeft);
    g.drawText("compressor", x, 620, 84, 24, Justification::centredLeft);

    const auto &m = p_.meters(s);
    auto r = readout(s);
    auto line = [&](const String &what, const String &value) {
      g.setFont(style_.text(11.f)); g.setColour(Style::grey); g.drawText(what, r.removeFromTop(14), Justification::centredLeft, false);
      g.setFont(style_.bold(12.f)); g.setColour(Style::ink); g.drawText(value, r.removeFromTop(16), Justification::centredLeft, false);
      r.removeFromTop(8);
    };
    line(m.clamped.load() ? "delay (longest)" : "delay", String(m.delaySeconds.load(), 2) + " s");
    line("compressor", String(jmin(0.f, Decibels::gainToDecibels(m.comp.load())), 1) + " dB");
    const float fhz = m.filterHz.load();
    line("filter", fhz > 0.f ? String(roundToInt(fhz)) + " Hz" : String("open"));
  }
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
