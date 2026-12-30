// The screen.  Laid out like an early-1970s electroacoustic record sleeve: silver foil hatching that
// shimmers as it turns, nested line-drawn squares, thin ochre capitals, small bold lower-case text.
#pragma once
#include "Processor.h"

struct Style : juce::LookAndFeel_V4 {
  Style();
  juce::Font title(float h) const, text(float h) const, bold(float h) const;

  void drawLinearSlider(juce::Graphics &, int, int, int, int, float, float, float, juce::Slider::SliderStyle, juce::Slider &) override;
  int getSliderThumbRadius(juce::Slider &) override { return 8; }
  juce::Label *createSliderTextBox(juce::Slider &) override;
  juce::Font getLabelFont(juce::Label &) override { return bold(11.f); }
  void drawButtonBackground(juce::Graphics &, juce::Button &, const juce::Colour &, bool, bool) override;
  void drawButtonText(juce::Graphics &, juce::TextButton &, bool, bool) override;
  juce::Font getTextButtonFont(juce::TextButton &, int) override { return bold(12.f); }
  void drawTooltip(juce::Graphics &, const juce::String &, int, int) override;
  juce::Rectangle<int> getTooltipBounds(const juce::String &, juce::Point<int>, juce::Rectangle<int>) override;

  static const juce::Colour ink, paper, ochre, red, green, grey;
  static juce::Colour side(int s);

 private:
  juce::Typeface::Ptr title_, text_, bold_;
};

// One row of cells, one of them chosen: carrier keys, octave, overtone, ...
class Cells : public juce::Component, public juce::SettableTooltipClient {
 public:
  Cells(juce::RangedAudioParameter &, Style &, juce::StringArray labels, juce::Colour on);
  std::function<int()> shown;            // what to light instead of the parameter (MIDI)
  std::function<void()> picked;
  bool piano = false;
  float firstWidth = 1.f;                // width of cell 0 against the others
  void refresh();
  void paint(juce::Graphics &) override;
  void mouseDown(const juce::MouseEvent &) override;
  void mouseDrag(const juce::MouseEvent &) override;
  void mouseUp(const juce::MouseEvent &) override;

 private:
  juce::Rectangle<float> cell(int i) const;
  void pick(juce::Point<float>);
  juce::RangedAudioParameter &param_;
  Style &style_;
  juce::StringArray labels_;
  juce::Colour on_;
  int value_ = 0, lit_ = 0;
  juce::ParameterAttachment attach_;
};

// A button that is only "on" while pressed (retune, clear).
class Momentary : public juce::TextButton {
 public:
  Momentary(juce::RangedAudioParameter &, const juce::String &text);
  void buttonStateChanged() override;
 private:
  bool was_ = false;
  juce::ParameterAttachment attach_;
};

// The record: every ring is one trip through the delay, newest in the middle.
class Disc : public juce::Component, public juce::SettableTooltipClient {
 public:
  Disc(Processor &, Style &, int side);
  void step();
  void paint(juce::Graphics &) override;
  void mouseDown(const juce::MouseEvent &) override { if (picked) picked(); }
  std::function<void()> picked;
  bool chosen = false;                   // its controls are the ones below
 private:
  Processor &p_; Style &style_; int side_;
  float light_ = 0.f, flash_ = 0.f; int retunes_ = 0, awake_ = 600, note_ = -1;
};

// Who modulates whom.  Rows send, columns receive.  Pick a kind below, then paint cells with it.
class MatrixView : public juce::Component, public juce::TooltipClient {
 public:
  MatrixView(Processor &, Style &);
  void step();
  void paint(juce::Graphics &) override;
  void mouseDown(const juce::MouseEvent &) override;
  void mouseDrag(const juce::MouseEvent &) override;
  void mouseUp(const juce::MouseEvent &) override;
  juce::String getTooltip() override;
  int brush = rfp::AUTO;
  juce::Rectangle<float> cell(int from, int to) const;
  bool at(juce::Point<float>, int &from, int &to) const;
 private:
  void put(int from, int to);
  Processor &p_; Style &style_;
  rfp::Matrix shown_{}; int loops_ = 0, painting_ = -1;
};

// Cross and Character.
class Knob : public juce::Slider {
 public:
  Knob(Style &);
  void paint(juce::Graphics &) override;
 private:
  Style &style_;
};

// Lies over the panel while MIDI is being mapped: click a control, move a knob.  Discs and the kinds
// under the matrix still take their own clicks.
class MapView : public juce::Component {
 public:
  MapView(Processor &, Style &, MatrixView &);
  ~MapView() override;
  void step();
  void show(bool);
  void paint(juce::Graphics &) override;
  bool hitTest(int, int) override;
  void mouseDown(const juce::MouseEvent &) override;
  void resized() override;
  static juce::String label(const MidiLink &);
  juce::String picked, said;
  juce::TextButton remove{"remove"}, removeAll{"remove all"}, save{"save file"}, load{"load file"};
 private:
  void pick(const juce::String &);
  juce::String under(juce::Point<int>) const;
  std::vector<std::pair<juce::String, juce::Rectangle<int>>> spots() const;
  Processor &p_; Style &style_; MatrixView &matrix_;
  uint32_t seen_ = 0; int sure_ = 0;
  std::unique_ptr<juce::FileChooser> chooser_;
};

struct Side {
  Side(Processor &, Style &, int side);
  int s;
  Disc disc;
  Cells note, octave, overtone, glide, comp;
  juce::TextButton on, input;
  juce::AudioProcessorValueTreeState::ButtonAttachment onA, inputA;
  Momentary retune, clear;
  juce::Slider delay, ring, reverb;
  juce::AudioProcessorValueTreeState::SliderAttachment delayA, ringA, reverbA;
};

class Panel : public juce::Component {
 public:
  static constexpr int W = 1040, H = 748;
  Panel(Processor &, Style &);
  void paint(juce::Graphics &) override;
  void resized() override;
  void step();
  void mapMidi(bool on) { map_.show(on); mapButton_.setToggleState(on, juce::dontSendNotification); }
  MapView &mapForTest() { return map_; }
 private:
  static int left(int s) { return (s & 1) ? 600 : 40; }
  void showPair(int pair);
  Processor &p_; Style &style_;
  juce::OwnedArray<Side> sides_;
  juce::Slider mix_, gain_, feed_, bpm_;
  juce::AudioProcessorValueTreeState::SliderAttachment mixA_, gainA_, feedA_, bpmA_;
  Cells mono_, sync_, midi_, loops_, outputs_, patch_;
  Knob cross_, character_;
  juce::AudioProcessorValueTreeState::SliderAttachment crossA_, characterA_;
  MatrixView matrix_;
  juce::OwnedArray<juce::TextButton> brushes_;
  juce::TextButton clearPins_{"clear"}, clearLoops_{"clear"}, mapButton_{"map midi"};
  MapView map_;
  int count_ = 0, pair_ = -1;
};

class Editor : public juce::AudioProcessorEditor, private juce::Timer {
 public:
  explicit Editor(Processor &);
  ~Editor() override;
  void resized() override;
  void step() { panel_.step(); }
  Style &styleForTest() { return style_; }
  Panel &panelForTest() { return panel_; }
 private:
  void timerCallback() override { step(); }
  Processor &p_;
  Style style_;
  Panel panel_;
  juce::TooltipWindow tips_{this, 600};
};
