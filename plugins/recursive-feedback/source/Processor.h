#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

// Parameter names.  Per-loop ones start with the loop: L, R (loops 1 and 2, as in version 1), then 3 .. 8.
namespace id {
static const juce::String mix = "mix", gain = "gain", feed = "feed", mono = "mono", sync = "sync", bpm = "bpm", midi = "midi",
                          on = "on", input = "input", note = "note", octave = "octave", delay = "delay", ring = "ring",
                          reverb = "reverb", comp = "comp", overtone = "overtone", glide = "glide", retune = "retune", clear = "clear",
                          loops = "loops", cross = "cross", character = "character", patch = "patch", outputs = "outputs";
inline juce::String of(int loop, const juce::String &name) { return juce::String::charToString((juce::juce_wchar)"LR345678"[loop]) + name; }
inline int loopOf(const juce::String &pid) { return juce::jmax(0, juce::String("LR345678").indexOfChar(pid[0])); }
inline juce::String link(int from, int to) { return "link" + juce::String(from + 1) + juce::String(to + 1); }
}

// One knob or pad of a MIDI controller, and the control it moves.  The names are the parameter names, plus a
// few the plugin or the browser prototype have besides (pin12, clearpins, clearloops, play, ...): both read
// the same mapping files.
struct MidiLink { juce::String id; bool note = false; int channel = 1, number = 0; };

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

  // The pitch sounding now: the last MIDI note, or the parameter if that moved later.
  int shownNote(int s) const { const int m = midiPitch_[s].load(); return m >= 0 ? m % 12 : (int)raw_[s].note->load(); }
  int shownOctave(int s) const { const int m = midiPitch_[s].load(); return m >= 0 ? m / 12 - 1 : (int)raw_[s].octave->load() - 1; }
  void forgetMidi(int s) { midiPitch_[s] = -1; }
  int loops() const { return (int)loops_->load() + 2; }
  rfp::Matrix matrix() const;            // the connections in use now, whatever the patch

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

  void putLink(int from, int to, int kind);   // on a ready-made patch: copies it to "own" first
  void clearPins();                           // again on an empty matrix: puts them back
  void clearLoops() { for (auto &c : clears_) c++; }

  juce::AudioProcessorValueTreeState params;
  const rfp::Meters &meters(int s) const { return engine_.meters[s]; }
  std::atomic<float> bpmNow{150.f};
  std::atomic<bool> synced{false};
  std::atomic<int> extraOutputs{0};      // how many of outputs 2 .. 8 the host has switched on
  int editorWidth = 0;

 private:
  static BusesProperties buses();
  static juce::AudioProcessorValueTreeState::ParameterLayout layout();
  void parameterChanged(const juce::String &, float) override;
  void readSettings();
  void timerCallback() override { applyMidi(); }
  bool mapped(const juce::MidiMessage &);
  void move(const MidiLink &, int value);
  void setParam(const juce::String &pid, float plain);
  static int slot(bool note, int channel, int number) { return (note ? 2048 : 0) + (channel - 1) * 128 + number; }
  juce::CriticalSection mapLock_;        // never taken by the audio thread while playing
  std::vector<MidiLink> map_;
  std::array<std::atomic<bool>, 4096> isMapped_{};
  std::array<uint8_t, 2048> ccWas_{};
  std::array<std::atomic<uint32_t>, 512> events_{};
  juce::AbstractFifo eventFifo_{512};
  std::atomic<uint32_t> lastMidi_{0};
  uint32_t midiCount_ = 0;
  rfp::Matrix pulled_{};
  void midiNote(int channel, int note);

  struct Raw { std::atomic<float> *on, *input, *note, *octave, *delay, *ring, *reverb, *comp, *overtone, *glide; } raw_[rfp::kMaxLoops];
  std::atomic<float> *mix_, *gain_, *feed_, *mono_, *sync_, *bpm_, *midi_, *loops_, *cross_, *character_, *patch_, *outputs_, *links_[rfp::kMaxLoops][rfp::kMaxLoops];
  std::atomic<int> retunes_[rfp::kMaxLoops]{}, clears_[rfp::kMaxLoops]{}, midiPitch_[rfp::kMaxLoops];
  int retunesSeen_[rfp::kMaxLoops]{}, clearsSeen_[rfp::kMaxLoops]{};
  void run(juce::AudioBuffer<float> &, int from, int to);
  juce::AudioBuffer<float> direct_;      // the loops by themselves, before they go to the outputs
  rfp::Engine engine_;
  juce::AudioBuffer<float> bypass_;
  int bypassAt_ = 0;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Processor)
};
