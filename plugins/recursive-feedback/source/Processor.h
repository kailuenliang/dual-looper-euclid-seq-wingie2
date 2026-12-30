#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

static constexpr int kNodes = rfp::kMaxLoops + 1, kBox = rfp::kMaxLoops;   // the loops, and the Blippoo after them
static constexpr int kPairs = 8, kChannels = 2 * kPairs;                   // outputs: eight stereo pairs

// Parameter names.  Per-loop ones start with the loop: L, R (loops 1 and 2, as in version 1), then 3 .. 8.
namespace id {
static const juce::String mix = "mix", gain = "gain", feed = "feed", mono = "mono", sync = "sync", bpm = "bpm", midi = "midi",
                          on = "on", input = "input", note = "note", octave = "octave", delay = "delay", ring = "ring",
                          reverb = "reverb", comp = "comp", overtone = "overtone", glide = "glide", retune = "retune", clear = "clear",
                          loops = "loops", cross = "cross", character = "character", patch = "patch", restless = "restless", fade = "fade",
                          out = "out", blip = "blip";
inline juce::String of(int loop, const juce::String &name) { return juce::String::charToString((juce::juce_wchar)"LR345678"[loop]) + name; }
inline int loopOf(const juce::String &pid) { return juce::jmax(0, juce::String("LR345678").indexOfChar(pid[0])); }
inline juce::String pair(const char *w, int a, int b) { return w + juce::String(a + 1) + juce::String(b + 1); }
inline juce::String link(int from, int to) { return pair("link", from, to); }       // kind of pin; 9 = the Blippoo
inline juce::String amount(int from, int to) { return pair("amount", from, to); }   // its strength
inline juce::String output(int source) { return source == kBox ? blip + out : of(source, out); }
}
// The Blippoo's knobs, as in BlippooSettings, and the strengths behind the pins, as in Tune.
struct Named { const char *id, *name; float low, high, def; };
inline constexpr Named kBlipKnobs[] = {{"rate1", "Rate 1", 0, 1, .41f}, {"rate2", "Rate 2", 0, 1, .45f}, {"chaos", "Chaos", 0, 1, .5f}, {"lock", "Lock", 0, 1, 0},
  {"body", "Body", 0, 1, .2f}, {"pitch", "Pitch", 0, 1, .5f}, {"gate", "Gate", 0, 1, 0}, {"pins", "Pins", 0, 1, 0}, {"level", "Level", 0, 1, .6f}};
inline constexpr Named kTune[] = {{"push", "level push", 0, 1, .92f}, {"drift", "slow drift", 0, 24, 7}, {"fm", "fast FM", 0, 8, 2},
  {"bend", "time bend", 0, .2f, .08f}, {"feed", "cross feed", 0, 1.5f, .6f}, {"tire", "grip", .5f, 20, 6}};

// Where a loop, or the Blippoo, comes out.  0 = in the stereo mix on outputs 1 + 2, where the loops are spread
// from left to right; then for every pair of outputs: both, the left one, the right one; the last: nowhere.
namespace route {
static constexpr int kMix = 0, kOff = 1 + 3 * kPairs, kCount = kOff + 1;
inline int both(int pair) { return 1 + 3 * pair; }
inline int single(int channel) { return 2 + 3 * (channel / 2) + channel % 2; }
inline int pairOf(int r) { return r <= kMix || r >= kOff ? -1 : (r - 1) / 3; }
inline bool left(int r) { return pairOf(r) >= 0 && (r - 1) % 3 != 2; }
inline bool right(int r) { return pairOf(r) >= 0 && (r - 1) % 3 != 1; }
inline juce::String name(int r) {
  if (r == kMix) return "mix";
  if (r >= kOff) return "none";
  const int c = 2 * pairOf(r) + 1;
  return left(r) && right(r) ? juce::String(c) + " + " + juce::String(c + 1) : juce::String(left(r) ? c : c + 1);
}
}

// One knob or pad of a MIDI controller, and the control it moves.  The names are the parameter names, plus a
// few that are not parameters (pin12, brush, clearpins, clearloops, play, record).  The browser version reads and
// writes the same files.
struct MidiLink { juce::String id; bool note = false; int channel = 1, number = 0; };

struct Pin { int kind = rfp::OFF; float amount = 1.f; };

// What only the standalone app has: sound in, sound out, play, record.  See App.h.
struct Stand {
  virtual ~Stand() = default;
  virtual bool playing() const = 0;
  virtual void play(bool) = 0;
  virtual bool recording() const = 0;
  virtual void record() = 0;                       // starts, or stops and saves
  virtual juce::String source() const = 0;         // in words
  virtual juce::PopupMenu sourceMenu() = 0;
  virtual void openFile(const juce::File &) = 0;
  virtual juce::String device() const = 0;
  virtual void settings() = 0;                     // the window for the audio card and MIDI
  virtual juce::String say() const = 0;            // the newest message
  virtual float level(int channel) const = 0;      // outputs; -1 = the input
};

class Processor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener, private juce::Timer {
 public:
  Processor();
  ~Processor() override;

  void prepareToPlay(double sampleRate, int maxBlock) override;
  void releaseResources() override {}
  void processBlock(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
  void processBlockBypassed(juce::AudioBuffer<float> &, juce::MidiBuffer &) override;
  using juce::AudioProcessor::processBlock;
  using juce::AudioProcessor::processBlockBypassed;
  bool isBusesLayoutSupported(const BusesLayout &) const override;

  juce::AudioProcessorEditor *createEditor() override;
  bool hasEditor() const override { return true; }
  const juce::String getName() const override { return JucePlugin_Name; }
  bool acceptsMidi() const override { return true; }
  bool producesMidi() const override { return false; }
  double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }   // it may never stop
  int getNumPrograms() override { return 1; }
  int getCurrentProgram() override { return 0; }
  void setCurrentProgram(int) override {}
  const juce::String getProgramName(int) override { return {}; }
  void changeProgramName(int, const juce::String &) override {}
  void getStateInformation(juce::MemoryBlock &) override;
  void setStateInformation(const void *, int) override;

  // ---- parameters by name, in their own units
  float get(const juce::String &pid) const;
  void put(const juce::String &pid, float plain);
  void press(const juce::String &pid) { put(pid, 1.f); put(pid, 0.f); }       // retune, clear

  // The pitch sounding now: the last MIDI note, or the parameter if that moved later.
  int shownNote(int s) const { const int m = midiPitch_[s].load(); return m >= 0 ? m % 12 : (int)raw_[s].note->load(); }
  int shownOctave(int s) const { const int m = midiPitch_[s].load(); return m >= 0 ? m / 12 - 1 : (int)raw_[s].octave->load() - 1; }
  void choosePitch(int s, int note, int octave);
  void forgetMidi(int s) { midiPitch_[s] = -1; }
  int loops() const { return (int)loops_->load() + 2; }
  bool blipOn() const { return blipOn_->load() > 0.5f; }

  // ---- the pin board.  Index kBox is the Blippoo, which has pins of its own whatever the patch.
  Pin pin(int from, int to) const;            // as put in
  Pin pinNow(int from, int to) const;         // after the Blippoo has moved them
  void setPin(int from, int to, Pin);         // on a ready-made patch: copies it to "own" first
  void choosePatch(int);
  void clearPins();                           // again on an empty board: puts them back
  void clearLoops() { for (auto &c : clears_) c++; }
  uint32_t blipBits() const { return bitsNow_.load(); }

  // ---- where everything comes out
  int routeOf(int source) const { return (int)routes_[(size_t)source]->load(); }     // as chosen
  int routeNow(int source) const;             // the mix, if the chosen output is not there
  bool isOpen(int channel) const { return (open_.load() >> channel & 1u) != 0; }
  void routeAll(int how);                     // 0: the mix, 1: loop n on output n, 2: loop n on pair n
  int channelsInUse() const;
  std::atomic<int> deviceChannels{0};         // the app: how many outputs the audio card has; 0 in a host

  // ---- MIDI mapping.  All of it for the message thread.
  std::vector<MidiLink> midiLinks() const { const juce::ScopedLock l(mapLock_); return map_; }
  void setMidiLinks(std::vector<MidiLink>);
  void linkMidi(const juce::String &pid, uint32_t event);      // replaces what pid had before
  void unlinkMidi(const juce::String &pid);
  juce::String midiMapText() const;
  bool setMidiMapText(const juce::String &);                    // false: not a mapping, nothing changed
  uint32_t lastMidi() const { return lastMidi_.load(); }        // the newest knob or pad; changes with every message
  static bool eventIsNote(uint32_t e) { return (e & 0x8000u) != 0; }
  static int eventChannel(uint32_t e) { return (int)(e >> 11 & 15u) + 1; }
  static int eventNumber(uint32_t e) { return (int)(e & 127u); }
  std::atomic<bool> learning{false};     // knobs are being learned: don't move anything
  void applyMidi();                      // carry out what has arrived; runs by itself
  void onlyMidi(const juce::MidiBuffer &b) { for (const auto m : b) mapped(m.getMessage()); }   // the app, while it is stopped

  // ---- every setting as text, the same as the browser version's "copy settings"
  juce::String settingsText() const;
  bool setSettingsText(const juce::String &);
  void startOver();

  juce::AudioProcessorValueTreeState params;
  const rfp::Meters &meters(int s) const { return engine_.meters[s]; }
  std::atomic<float> bpmNow{120.f};
  std::atomic<bool> synced{false};
  int editorWidth = 0, brush = rfp::AUTO;                       // the kind of pin that is put in next
  bool words = false, blipSeen = false;
  Stand *stand = nullptr;

 private:
  static BusesProperties buses();
  static juce::AudioProcessorValueTreeState::ParameterLayout layout();
  void parameterChanged(const juce::String &, float) override;
  void readSettings();
  void timerCallback() override { applyMidi(); }
  bool mapped(const juce::MidiMessage &);
  void move(const MidiLink &, int value);
  void own();
  static int slot(bool note, int channel, int number) { return (note ? 2048 : 0) + (channel - 1) * 128 + number; }
  juce::CriticalSection mapLock_;        // never taken by the audio thread while playing
  std::vector<MidiLink> map_;
  std::array<std::atomic<bool>, 4096> isMapped_{};
  std::array<uint8_t, 2048> ccWas_{};
  std::array<std::atomic<uint32_t>, 512> events_{};
  juce::AbstractFifo eventFifo_{512};
  std::atomic<uint32_t> lastMidi_{0};
  uint32_t midiCount_ = 0;
  using Board = std::array<std::array<Pin, kNodes>, kNodes>;
  Board pulled_{}; bool havePulled_ = false;
  void midiNote(int channel, int note);

  using Raw = std::atomic<float> *;
  struct { Raw on, input, note, octave, delay, ring, reverb, comp, overtone, glide; } raw_[rfp::kMaxLoops];
  Raw mix_, gain_, feed_, mono_, sync_, bpm_, midi_, loops_, cross_, character_, patch_, restless_, fade_, blipOn_, blipScale_, blipRoot_;
  Raw links_[kNodes][kNodes]{}, amounts_[kNodes][kNodes]{}, blip_[std::size(kBlipKnobs)], tune_[std::size(kTune)];
  std::array<Raw, kNodes> routes_{};
  std::atomic<int> retunes_[rfp::kMaxLoops]{}, clears_[rfp::kMaxLoops]{}, midiPitch_[rfp::kMaxLoops];
  int retunesSeen_[rfp::kMaxLoops]{}, clearsSeen_[rfp::kMaxLoops]{};
  void lookAtOutputs();
  void run(juce::AudioBuffer<float> &, int from, int to);
  juce::AudioBuffer<float> direct_;      // the loops by themselves and the Blippoo, before they go to the outputs
  float patchBay_[kNodes][2][kChannels]{};                     // how loud each source is on each output, gliding
  std::array<rfp::Limiter, kPairs> limit_;
  std::atomic<uint32_t> open_{3}, bitsNow_{0};
  std::atomic<uint8_t> kindNow_[rfp::kMaxLoops][rfp::kMaxLoops]{};
  std::atomic<float> amountNow_[rfp::kMaxLoops][rfp::kMaxLoops]{};
  rfp::Engine engine_;
  juce::AudioBuffer<float> bypass_;
  int bypassAt_ = 0;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Processor)
};
