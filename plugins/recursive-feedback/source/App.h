// The standalone app: opens the audio card with as many outputs as it has (up to 16), feeds the engine from a
// test sound, a file or the audio input, and records what comes out.
#pragma once
#include "Processor.h"

class Player : public Stand, public juce::AudioIODeviceCallback, private juce::Timer {
 public:
  Player(Processor &, juce::PropertiesFile *);     // no settings: nothing is opened, for the tests
  ~Player() override;

  bool playing() const override { return play_.load(); }
  void play(bool) override;
  bool recording() const override { return take_.load() != nullptr; }
  void record() override;
  juce::String source() const override;
  juce::PopupMenu sourceMenu() override;
  void openFile(const juce::File &) override;
  juce::String device() const override;
  void settings() override;
  juce::String say() const override { return say_; }
  float level(int c) const override { return c < 0 ? levelIn_.load() : c < kChannels ? levels_[(size_t)c].load() : 0.f; }

  enum Source { TEST, SOUNDFILE, INPUT, NOTHING };
  void choose(int);
  void chooseFile();
  juce::File folder = juce::File::getSpecialLocation(juce::File::userMusicDirectory).getChildFile("Recursive Feedback");
  juce::File lastTake;

  void audioDeviceIOCallbackWithContext(const float *const *in, int ins, float *const *out, int outs, int n, const juce::AudioIODeviceCallbackContext &) override;
  void audioDeviceAboutToStart(juce::AudioIODevice *d) override;
  void audioDeviceStopped() override {}
  void prepare(double rate, int block, int outs);

 private:
  void timerCallback() override;
  void fillSource(const float *const *in, int ins, int n);
  void stopRecording();
  Processor &p_;
  juce::PropertiesFile *props_;
  juce::AudioDeviceManager devices_;
  juce::MidiMessageCollector midi_;
  juce::Array<juce::MidiDeviceInfo> seen_;
  juce::AudioFormatManager formats_;
  juce::TimeSliceThread thread_{"sound files"};
  std::unique_ptr<juce::AudioFormatReaderSource> reader_;
  juce::AudioTransportSource file_;
  juce::AudioBuffer<float> test_, buf_;
  int testAt_ = 0;
  std::atomic<int> source_{TEST};
  std::atomic<bool> play_{false};
  float gain_ = 0.f; double rate_ = 48000; int block_ = 512;
  std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> writer_;
  std::atomic<juce::AudioFormatWriter::ThreadedWriter *> take_{nullptr};
  juce::CriticalSection takeLock_;
  int takeChannels_ = 0;
  juce::String fileName_, say_{"Press play. A test sound goes into the loops; choose your own under sound in."};
  std::unique_ptr<juce::FileChooser> chooser_;
  juce::Component::SafePointer<juce::DialogWindow> dialog_;
  std::atomic<float> levelIn_{0}; std::array<std::atomic<float>, kChannels> levels_{};
  JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(Player)
};
