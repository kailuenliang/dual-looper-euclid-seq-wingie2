#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "Engine.h"

// Parameter names.  Per-side ones get "L" or "R" in front.
namespace id {
static const juce::String mix = "mix", gain = "gain", feed = "feed", mono = "mono", sync = "sync", bpm = "bpm", midi = "midi",
                          on = "on", input = "input", note = "note", octave = "octave", delay = "delay", ring = "ring",
                          reverb = "reverb", comp = "comp", overtone = "overtone", glide = "glide", retune = "retune", clear = "clear";
inline juce::String of(int side, const juce::String &name) { return (side ? "R" : "L") + name; }
}

class Processor : public juce::AudioProcessor, private juce::AudioProcessorValueTreeState::Listener {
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

  juce::AudioProcessorValueTreeState params;
  const rfp::Meters &meters(int s) const { return engine_.meters[s]; }
  std::atomic<float> bpmNow{150.f};
  std::atomic<bool> synced{false};
  int editorWidth = 0;

 private:
  static juce::AudioProcessorValueTreeState::ParameterLayout layout();
  void parameterChanged(const juce::String &, float) override;
  void readSettings();
  void midiNote(int channel, int note);

  struct Raw { std::atomic<float> *on, *input, *note, *octave, *delay, *ring, *reverb, *comp, *overtone, *glide; } raw_[2];
  std::atomic<float> *mix_, *gain_, *feed_, *mono_, *sync_, *bpm_, *midi_;
  std::atomic<int> retunes_[2]{}, clears_[2]{}, midiPitch_[2];
  int retunesSeen_[2]{}, clearsSeen_[2]{};
  rfp::Engine engine_;
  juce::AudioBuffer<float> bypass_;
  int bypassAt_ = 0;

  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Processor)
};
