// The screen: the browser version's, drawn by JUCE.  Thin yellow lines on grey-brown after a Recollection GRM
// sleeve, and no words until "?" is pressed.
#pragma once
#include "Processor.h"

namespace look {
const juce::Colour line{0xfff6ee74}, ground{0xff7a7369};
juce::Font font(float points = 12.f);
void art(juce::Graphics &, const juce::String &name, juce::Rectangle<float>, juce::Colour);      // little drawings, made on a 16 x 16 grid
void pin(juce::Graphics &, int kind, juce::Point<float> centre, float size, juce::Colour head, juce::Colour cut);
}

struct Style : juce::LookAndFeel_V4 {
  void drawTooltip(juce::Graphics &, const juce::String &, int, int) override;
  juce::Rectangle<int> getTooltipBounds(const juce::String &, juce::Point<int>, juce::Rectangle<int>) override;
  Style();
};

// Everything on the panel can be told to look whether it has changed, and has a name for MIDI and a hint.
struct Item {
  virtual ~Item() = default;
  virtual void step() {}
  std::function<juce::String()> midi;                 // empty: can't be mapped
  std::function<bool()> shown;                        // empty: always
  juce::String hint;
  juce::Component *comp = nullptr;
};

class Word : public juce::Component, public Item {
 public:
  Word(std::function<juce::String()> t, juce::Justification j, float points) : text_(std::move(t)), where_(j), points_(points) { setInterceptsMouseClicks(false, false); }
  void step() override { if (auto t = text_(); t != now_) { now_ = t; repaint(); } }
  void paint(juce::Graphics &) override;
 private:
  std::function<juce::String()> text_; juce::Justification where_; float points_; juce::String now_;
};

class Push : public juce::Button, public Item {      // a picture, or a word that only shows with the others
 public:
  Push(const juce::String &name, const juce::String &art, std::function<void()> f, std::function<bool()> on = {}) : Button(name), picture_(art), on_(std::move(on)) { onClick = std::move(f); }
  void step() override;
  void paintButton(juce::Graphics &, bool over, bool down) override;
  std::function<juce::String()> picture, label;       // if they change
  bool always = false;                                // the word shows even without the others
 private:
  juce::String picture_, was_; std::function<bool()> on_; bool lit_ = false;
};

class Cells : public juce::Component, public juce::SettableTooltipClient, public Item {
 public:
  Cells(const juce::String &name, juce::StringArray names, std::function<int()> get, std::function<void(int)> set, juce::StringArray pictures = {})
      : names_(std::move(names)), pictures_(std::move(pictures)), get_(std::move(get)), set_(std::move(set)) { setTitle(name); }
  void step() override { if (const int v = get_(); v != now_) { now_ = v; repaint(); } }
  void paint(juce::Graphics &) override;
  void mouseDown(const juce::MouseEvent &e) override;
  void mouseMove(const juce::MouseEvent &e) override { over_ = at(e.position); repaint(); }
  void mouseExit(const juce::MouseEvent &) override { over_ = -1; repaint(); }
  float firstWidth = 0.f;                             // 0 = like the others
  bool pins = false, piano = false;                   // pins: the pictures are pin heads
 private:
  juce::Rectangle<float> cell(int) const;
  int at(juce::Point<float>) const;
  juce::StringArray names_, pictures_; std::function<int()> get_; std::function<void(int)> set_; int now_ = -1, over_ = -1;
};

// Knobs and sliders, tied to a parameter by name.
class Turn : public juce::Slider, public Item {
 public:
  Turn(Processor &, const juce::String &title, juce::Slider::SliderStyle);
  void to(const juce::String &pid);
  juce::String pid;
  void paint(juce::Graphics &) override;
 private:
  Processor &p_;
  std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> tie_;
};

class Panel;

// A loop: a sleeve of nested frames; each wavy square inside is one trip through the delay, newest in the middle.
class LoopView : public juce::Button, public Item {
 public:
  LoopView(Panel &, int s);
  void step() override;
  void paintButton(juce::Graphics &, bool, bool) override;
 private:
  Panel &panel_; int s_; double was_ = -1;
};

// The pin board: rows act on columns.  An empty hole takes a pin (keep dragging for more); a click pulls a pin
// out; dragging it up or down makes it stronger or weaker.
class Board : public juce::Component, public juce::TooltipClient, public Item {
 public:
  explicit Board(Panel &);
  void step() override;
  void paint(juce::Graphics &) override;
  void mouseDown(const juce::MouseEvent &) override;
  void mouseDrag(const juce::MouseEvent &) override;
  void mouseUp(const juce::MouseEvent &) override;
  void mouseMove(const juce::MouseEvent &) override;
  void mouseExit(const juce::MouseEvent &) override;
  juce::String getTooltip() override;
  int size() const, node(int i) const;                // rows on the board, and which loop is on row i
  juce::Rectangle<float> cell(int from, int to) const; // by node
  bool at(juce::Point<float>, int &from, int &to) const;
  int heldPercent() const;                            // while a pin's strength is dragged, or -1
 private:
  Panel &panel_; Processor &p_;
  int from_ = -1, to_ = -1, startY_ = 0; float startAt_ = 1; bool painting_ = false, held_ = false, moved_ = false; juce::String was_;
};

// Where everything comes out.  A row for each loop and the Blippoo; first the stereo mix, then a hole for every
// output.  Two holes of a pair can both have a pin.
class Routes : public juce::Component, public juce::TooltipClient, public Item {
 public:
  Routes(Panel &, bool onlyBox);
  void step() override;
  void paint(juce::Graphics &) override;
  void mouseDown(const juce::MouseEvent &) override;
  void mouseMove(const juce::MouseEvent &) override;
  void mouseExit(const juce::MouseEvent &) override;
  juce::String getTooltip() override;
  int rows() const, source(int row) const, pairs() const;
  juce::Rectangle<float> row(int i) const;
  juce::Point<float> hole(int row, int channel) const; // channel -1: the mix
 private:
  bool at(juce::Point<float>, int &row, int &channel) const;
  Panel &panel_; Processor &p_; bool box_; int overRow_ = -1, overHole_ = -2; juce::String was_;
};

class BlipBox : public juce::Button, public Item {    // sixteen dots: its bits
 public:
  explicit BlipBox(Panel &);
  void step() override;
  void paintButton(juce::Graphics &, bool, bool) override;
 private:
  Panel &panel_; uint32_t was_ = ~0u;
};

class ScaleView : public juce::Button, public Item {  // the places of the notes in one octave; a click opens the list
 public:
  explicit ScaleView(Processor &);
  void step() override { if (const int s = (int)p_.get("blipscale"); s != was_) { was_ = s; repaint(); } }
  void paintButton(juce::Graphics &, bool, bool) override;
 private:
  Processor &p_; int was_ = -1;
};

class Levels : public juce::Component, public Item {  // the app's meters
 public:
  explicit Levels(Processor &p) : p_(p) { setInterceptsMouseClicks(false, false); }
  void step() override { repaint(); }
  void paint(juce::Graphics &) override;
 private:
  Processor &p_;
};

// Lies over the panel while MIDI is being mapped: click a control, then move a knob or hit a pad.
class MapView : public juce::Component {
 public:
  explicit MapView(Panel &);
  ~MapView() override;
  void step();
  void show(bool);
  void paint(juce::Graphics &) override;
  bool hitTest(int, int) override;
  void mouseDown(const juce::MouseEvent &) override;
  static juce::String label(const MidiLink &);
  juce::String picked, said;
  Push remove, removeAll, save, load;
 private:
  juce::String under(juce::Point<int>) const;
  Panel &panel_; Processor &p_;
  uint32_t seen_ = 0; int sure_ = 0;
  std::unique_ptr<juce::FileChooser> chooser_;
};

class Panel : public juce::Component {
 public:
  static constexpr int W = 1040, H = 770, HWords = 966;
  explicit Panel(Processor &);
  ~Panel() override;
  void paint(juce::Graphics &) override;
  void step();
  void showWords(bool);
  void openLoop(int s);                               // -1: none; the same again closes it
  void openBlip();
  void showRoutes(bool);
  void mapMidi(bool);
  int height() const { return p.words ? HWords : H; }
  juce::String midiAt(juce::Point<int>) const;        // the control under a point
  std::vector<std::pair<juce::String, juce::Rectangle<float>>> spots() const;
  Processor &p;
  int loop = -1; bool blip = false, routes = false, mapping = false;
  int overFrom = -1, overTo = -1;                     // the pin under the mouse
  std::function<void()> resizeMe;
  MapView map;

 private:
  template <class T> T &add(T *, int x, int y, int w, int h, std::function<bool()> shown = {}, const juce::String &midi = {}, const juce::String &hint = {});
  Word &word(int x, int y, int w, std::function<juce::String()>, std::function<bool()> shown = {}, juce::Justification = juce::Justification::topLeft, float points = 12.f);
  Word &word(int x, int y, const juce::String &t, std::function<bool()> shown = {}, int w = 0);
  Turn &turn(const juce::String &pid, const juce::String &title, juce::Slider::SliderStyle, int x, int y, int w, int h, std::function<bool()> shown, const juce::String &hint);
  void place();
  juce::String sayNow() const;
  std::vector<std::unique_ptr<Item>> items_;
  std::vector<LoopView *> views_;
  std::vector<std::pair<Turn *, juce::String>> loopTurns_;
  Board *board_ = nullptr; Routes *out_ = nullptr;
  juce::String note_, layoutWas_;
};

class Editor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer {
 public:
  explicit Editor(Processor &);
  ~Editor() override;
  void resized() override;
  void paint(juce::Graphics &g) override { g.fillAll(look::ground); }
  void step() { panel_.step(); }
  Panel &panel() { return panel_; }
  bool isInterestedInFileDrag(const juce::StringArray &) override { return p_.stand != nullptr; }
  void filesDropped(const juce::StringArray &f, int, int) override { if (p_.stand && f.size()) p_.stand->openFile(juce::File(f[0])); }
 private:
  void timerCallback() override { step(); }
  void fit();
  Processor &p_;
  Style style_;
  Panel panel_;
  juce::TooltipWindow tips_{this, 600};
};
