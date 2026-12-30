#include "App.h"
using namespace juce;

// A few plucked notes and one noise burst, with room for the loops to answer.
static void testSound(AudioBuffer<float> &b, double rate) {
  b.setSize(2, (int)(rate * 12)); b.clear();
  static const double at[] = {0, 1.5, 3, 3.75, 6, 8.25}, hz[] = {220, 329.6, 440, 277.2, 164.8, 0};
  Random dice(7);
  for (int c = 0; c < 2; c++) for (int k = 0; k < 6; k++) {
    const double f = hz[k] * (c ? 1.003 : 1.0), w = MathConstants<double>::twoPi * f; const int o = (int)(at[k] * rate);
    for (int i = 0; i < (int)(rate * 1.4) && o + i < b.getNumSamples(); i++) {
      const double q = i / rate, e = jmin(1.0, q * 400);
      b.addSample(c, o + i, (float)(f > 0 ? e * .35 * std::exp(-4 * q) * (std::sin(w * q) + .5 * std::exp(-6 * q) * std::sin(2 * w * q + c)) : e * .3 * std::exp(-14 * q) * (dice.nextDouble() * 2 - 1)));
    }
  }
}

Player::Player(Processor &p, PropertiesFile *props) : p_(p), props_(props) {
  formats_.registerBasicFormats();
  thread_.startThread();
  p_.stand = this;
  if (!props_) return;
  source_ = jlimit(0, 3, props_->getIntValue("source", TEST));
  if (source_ == SOUNDFILE) { const File f(props_->getValue("file")); if (f.existsAsFile()) openFile(f); else source_ = TEST; }
  devices_.addAudioCallback(this);
  devices_.addMidiInputDeviceCallback({}, &midi_);
  devices_.initialise(2, kChannels, props_->getXmlValue("audio").get(), true);
  if (!devices_.getCurrentAudioDevice()) say_ = "No audio card is open. Choose one under sound out.";
  startTimer(1000);
  timerCallback();
}
Player::~Player() {
  stopTimer();
  if (dialog_) delete dialog_.getComponent();
  if (props_) {
    props_->setValue("audio", devices_.createStateXml().get()); props_->setValue("source", source_.load());
    devices_.removeMidiInputDeviceCallback({}, &midi_); devices_.removeAudioCallback(this);
  }
  stopRecording();
  file_.setSource(nullptr);
  thread_.stopThread(2000);
  p_.stand = nullptr;
}

// A MIDI controller that is plugged in is listened to at once.
void Player::timerCallback() {
  const auto now = MidiInput::getAvailableDevices();
  if (now == seen_) return;
  for (auto &d : now) if (!seen_.contains(d)) devices_.setMidiInputDeviceEnabled(d.identifier, true);
  seen_ = now;
}

void Player::play(bool on) { play_ = on; say_ = on ? "Running." : "Stopped."; }

// ---- sound in
String Player::source() const {
  switch (source_.load()) { case TEST: return "test sound"; case SOUNDFILE: return fileName_; case INPUT: return "audio input"; default: return "nothing"; }
}
PopupMenu Player::sourceMenu() {
  PopupMenu m; const int s = source_;
  m.addItem("test sound", true, s == TEST, [this] { choose(TEST); });
  m.addItem("audio file ...", true, s == SOUNDFILE, [this] { chooseFile(); });
  m.addItem("audio input", true, s == INPUT, [this] { choose(INPUT); });
  m.addItem("nothing", true, s == NOTHING, [this] { choose(NOTHING); });
  return m;
}
void Player::choose(int s) {
  source_ = s;
  if (s == INPUT) say_ = "Use headphones with a microphone, or it will hear the speakers. The input is chosen under sound out.";
}
void Player::chooseFile() {
  chooser_ = std::make_unique<FileChooser>("Choose a sound", props_ ? File(props_->getValue("file")) : File(), formats_.getWildcardForAllFormats());
  chooser_->launchAsync(FileBrowserComponent::openMode | FileBrowserComponent::canSelectFiles, [this](const FileChooser &c) { if (c.getResult().existsAsFile()) openFile(c.getResult()); });
}
void Player::openFile(const File &f) {
  std::unique_ptr<AudioFormatReader> r(formats_.createReaderFor(f));
  if (!r || r->lengthInSamples <= 0) { say_ = "Can't read " + f.getFileName() + " as sound."; return; }
  const double rate = r->sampleRate; const int ch = jlimit(1, 2, (int)r->numChannels);
  auto next = std::make_unique<AudioFormatReaderSource>(r.release(), true);
  next->setLooping(true);
  file_.setSource(next.get(), 32768, &thread_, rate, ch);       // lets go of the old one first
  reader_ = std::move(next);
  file_.setLooping(true); file_.start();
  fileName_ = f.getFileName(); source_ = SOUNDFILE; say_ = "Looping " + fileName_ + ".";
  if (props_) props_->setValue("file", f.getFullPathName());
}

// ---- sound out
String Player::device() const {
  if (auto *d = devices_.getCurrentAudioDevice()) return d->getName() + ", " + String(d->getActiveOutputChannels().countNumberOfSetBits()) + " outputs";
  return "none";
}
void Player::settings() {
  if (dialog_) { dialog_->toFront(true); return; }
  auto *s = new AudioDeviceSelectorComponent(devices_, 0, 2, 1, kChannels, true, false, true, false);
  s->setSize(520, 560);
  DialogWindow::LaunchOptions o;
  o.content.setOwned(s); o.dialogTitle = "Sound and MIDI"; o.dialogBackgroundColour = s->getLookAndFeel().findColour(ResizableWindow::backgroundColourId);
  o.escapeKeyTriggersCloseButton = true; o.useNativeTitleBar = true; o.resizable = true;
  dialog_ = o.launchAsync();
}

// ---- recording: a 24-bit WAV with a channel for each output in use
void Player::record() {
  if (recording()) { stopRecording(); say_ = "Saved " + lastTake.getFullPathName(); return; }
  if (!play_) { say_ = "Start the sound first."; return; }
  if (!folder.createDirectory()) { say_ = "Can't write to " + folder.getFullPathName(); return; }
  lastTake = folder.getNonexistentChildFile(Time::getCurrentTime().formatted("%Y-%m-%d %H.%M.%S"), ".wav");
  std::unique_ptr<OutputStream> os = lastTake.createOutputStream();
  takeChannels_ = p_.channelsInUse();
  auto w = os ? WavAudioFormat().createWriterFor(os, AudioFormatWriterOptions().withSampleRate(rate_).withNumChannels(takeChannels_).withBitsPerSample(24)) : nullptr;
  if (!w) { say_ = "Can't write to " + folder.getFullPathName(); return; }
  writer_ = std::make_unique<AudioFormatWriter::ThreadedWriter>(w.release(), thread_, 1 << 17);
  take_ = writer_.get();
  say_ = "Recording " + String(takeChannels_) + " outputs.";
}
void Player::stopRecording() {
  { const ScopedLock l(takeLock_); take_ = nullptr; }
  writer_ = nullptr;                                            // writes what is left
}

// ---- the audio thread
void Player::audioDeviceAboutToStart(AudioIODevice *d) { prepare(d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples(), d->getActiveOutputChannels().countNumberOfSetBits()); }
void Player::prepare(double rate, int block, int outs) {
  if (recording() && rate != rate_) MessageManager::callAsync([this] { if (recording()) record(); });   // the file has one rate
  rate_ = rate; block_ = jmax(64, block);
  midi_.reset(rate);
  testSound(test_, rate); testAt_ = 0;
  file_.prepareToPlay(block_, rate);
  p_.deviceChannels = jmax(2, outs);
  p_.setRateAndBufferSizeDetails(rate, block_);
  p_.prepareToPlay(rate, block_);
  buf_.setSize(p_.getTotalNumOutputChannels(), block_);
}
void Player::fillSource(const float *const *in, int ins, int n) {
  buf_.clear();
  switch (source_.load()) {
    case TEST: for (int i = 0; i < n; i++, testAt_ = (testAt_ + 1) % test_.getNumSamples()) for (int c = 0; c < 2; c++) buf_.setSample(c, i, test_.getSample(c, testAt_)); break;
    case SOUNDFILE: file_.getNextAudioBlock({&buf_, 0, n}); for (int c = 2; c < buf_.getNumChannels(); c++) buf_.clear(c, 0, n); break;
    case INPUT: for (int c = 0; c < 2; c++) if (const float *x = ins > 0 ? in[jmin(c, ins - 1)] : nullptr) buf_.copyFrom(c, 0, x, n); break;
    default: break;
  }
}
void Player::audioDeviceIOCallbackWithContext(const float *const *in, int ins, float *const *out, int outs, int total, const AudioIODeviceCallbackContext &) {
  ScopedNoDenormals noDenormals;
  for (int from = 0; from < total;) {                           // never more than was promised
    const int n = jmin(total - from, buf_.getNumSamples());
    if (n == 0) return;
    MidiBuffer midi; midi_.removeNextBlockOfMessages(midi, n);
    const bool on = play_;
    if (!on && gain_ == 0.f) {
      p_.onlyMidi(midi);
      for (int c = 0; c < outs; c++) if (out[c]) FloatVectorOperations::clear(out[c] + from, n);
      for (auto &l : levels_) l = 0.f;
      levelIn_ = 0.f; from += n; continue;
    }
    const float *x[2] = {ins > 0 && in[0] ? in[0] + from : nullptr, ins > 1 && in[1] ? in[1] + from : nullptr};
    fillSource(x, ins > 1 && x[1] ? 2 : x[0] ? 1 : 0, n);
    levelIn_ = jmax(levelIn_.load() * 0.9f, buf_.getMagnitude(0, n));
    AudioBuffer<float> b(buf_.getArrayOfWritePointers(), buf_.getNumChannels(), n);
    p_.processBlock(b, midi);
    const float to = on ? jmin(1.f, gain_ + (float)n / (0.02f * (float)rate_)) : jmax(0.f, gain_ - (float)n / (0.02f * (float)rate_));
    b.applyGainRamp(0, n, gain_, to); gain_ = to;
    if (outs == 1) b.addFrom(0, 0, b, 1, 0, n), b.applyGain(0, 0, n, 0.5f);
    for (int c = 0; c < outs; c++) if (out[c]) {
      if (c < b.getNumChannels()) FloatVectorOperations::copy(out[c] + from, b.getReadPointer(c), n); else FloatVectorOperations::clear(out[c] + from, n);
    }
    for (int c = 0; c < jmin(kChannels, b.getNumChannels()); c++) levels_[(size_t)c] = c < outs ? jmax(levels_[(size_t)c].load() * 0.9f, b.getMagnitude(c, 0, n)) : 0.f;
    if (const ScopedTryLock l(takeLock_); l.isLocked()) if (auto *w = take_.load()) w->write(b.getArrayOfReadPointers(), n);
    from += n;
  }
}

// ------------------------------------------------------------------ the window
#if JucePlugin_Build_Standalone
class Window : public DocumentWindow {
 public:
  Window(Processor &p) : DocumentWindow("Recursive Feedback", Colour(0xff7a7369), closeButton | minimiseButton) {
    setUsingNativeTitleBar(true);
    editor_.reset(p.createEditorAndMakeActive());
    setContentNonOwned(editor_.get(), true);
    setResizable(true, false);
    setResizeLimits(520, 400, 3000, 2400);
    centreWithSize(getWidth(), getHeight());
    setVisible(true);
  }
  ~Window() override { clearContentComponent(); editor_->processor.editorBeingDeleted(editor_.get()); }
  void closeButtonPressed() override { JUCEApplicationBase::quit(); }
 private:
  std::unique_ptr<AudioProcessorEditor> editor_;
};

class App : public JUCEApplication, private MenuBarModel {
 public:
  const String getApplicationName() override { return JucePlugin_Name; }
  const String getApplicationVersion() override { return JucePlugin_VersionString; }
  bool moreThanOneInstanceAllowed() override { return false; }
  void initialise(const String &) override {
    PropertiesFile::Options o; o.applicationName = JucePlugin_Name; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
   #if JUCE_LINUX
    o.folderName = "~/.config";
   #endif
    props_ = std::make_unique<PropertiesFile>(o);
    processor_ = std::make_unique<Processor>();
    MemoryBlock state;
    if (state.fromBase64Encoding(props_->getValue("state")) && state.getSize() > 0) processor_->setStateInformation(state.getData(), (int)state.getSize());
    player_ = std::make_unique<Player>(*processor_, props_.get());
    window_ = std::make_unique<Window>(*processor_);
   #if JUCE_MAC
    setMacMainMenu(this);
   #endif
  }
  void shutdown() override {
   #if JUCE_MAC
    setMacMainMenu(nullptr);
   #endif
    window_ = nullptr;
    player_ = nullptr;
    if (processor_) { MemoryBlock m; processor_->getStateInformation(m); props_->setValue("state", m.toBase64Encoding()); }
    processor_ = nullptr;
    if (props_) props_->saveIfNeeded();
  }
  void systemRequestedQuit() override { quit(); }

 private:
  StringArray getMenuBarNames() override { return {"Sound"}; }
  PopupMenu getMenuForIndex(int, const String &) override {
    PopupMenu m; if (!player_) return m;
    m.addItem(player_->playing() ? "Stop" : "Play", [this] { player_->play(!player_->playing()); });
    m.addItem(player_->recording() ? "Stop recording" : "Record", [this] { player_->record(); });
    m.addSubMenu("Sound in", player_->sourceMenu());
    m.addItem("Sound out and MIDI ...", [this] { player_->settings(); });
    return m;
  }
  void menuItemSelected(int, int) override {}
  std::unique_ptr<PropertiesFile> props_;
  std::unique_ptr<Processor> processor_;
  std::unique_ptr<Player> player_;
  std::unique_ptr<Window> window_;
};
extern JUCEApplicationBase *juce_CreateApplication();
JUCEApplicationBase *juce_CreateApplication() { return new App(); }
#endif
