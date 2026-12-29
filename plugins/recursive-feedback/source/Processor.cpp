#include "Processor.h"
#include "Editor.h"

using APVTS = juce::AudioProcessorValueTreeState;

APVTS::ParameterLayout Processor::layout() {
  using namespace juce;
  APVTS::ParameterLayout out;
  auto pct = [](float v, int) { return String(roundToInt(v * 100.f)) + " %"; };
  auto unpct = [](const String &t) { return t.getFloatValue() / 100.f; };
  int since = 1;   // the plugin version a parameter appeared in
  auto fader = [&](const String &pid, const String &name, float def) {
    out.add(std::make_unique<AudioParameterFloat>(ParameterID{pid, since}, name, NormalisableRange<float>(0.f, 1.f), def,
      AudioParameterFloatAttributes().withStringFromValueFunction(pct).withValueFromStringFunction(unpct)));
  };
  auto toggle = [&](const String &pid, const String &name, bool def, const String &yes, const String &no) {
    out.add(std::make_unique<AudioParameterBool>(ParameterID{pid, since}, name, def,
      AudioParameterBoolAttributes().withStringFromValueFunction([yes, no](bool v, int) { return v ? yes : no; })
        .withValueFromStringFunction([yes](const String &t) { return t.trim().equalsIgnoreCase(yes) || t.getIntValue() == 1; })));
  };
  auto choice = [&](const String &pid, const String &name, const StringArray &c, int def, int since = 1) {
    out.add(std::make_unique<AudioParameterChoice>(ParameterID{pid, since}, name, c, def));
  };

  fader(id::mix, "Mix", 0.5f);
  out.add(std::make_unique<AudioParameterFloat>(ParameterID{id::gain, 1}, "Loop Gain", NormalisableRange<float>(0.f, 1.f), 0.6f,
    AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return "x " + String(v * rf::kMaxGain, 2); })
      .withValueFromStringFunction([](const String &t) { return t.retainCharacters("0123456789.").getFloatValue() / rf::kMaxGain; })));
  fader(id::feed, "Input Feed", 0.82f);

  since = 2;
  choice(id::loops, "Loops", {"2", "3", "4", "5", "6", "7", "8"}, 0, 2);
  fader(id::cross, "Cross", 0.f);
  fader(id::character, "Character", 0.3f);
  choice(id::patch, "Patch", {"ring", "pairs", "all", "own"}, 0, 2);
  choice(id::outputs, "Outputs", {"stereo mix", "pairs", "separate"}, 0, 2);

  // loops 3 to 8 start with clocks and pitches of their own, so they grow apart
  static const int stepsOf[] = {8, 8, 6, 10, 7, 12, 5, 14}, noteOf[] = {0, 0, 7, 0, 4, 7, 0, 2}, octOf[] = {1, 1, 1, 0, 1, 0, 2, 1};
  for (int s = 0; s < rfp::kMaxLoops; s++) {
    since = s < 2 ? 1 : 2;
    const String n = String(s + 1) + " ";
    choice(id::of(s, id::note), n + "Carrier", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, noteOf[s], since);
    choice(id::of(s, id::octave), n + "Octave", {"-12", "0", "+12"}, octOf[s], since);
    out.add(std::make_unique<AudioParameterInt>(ParameterID{id::of(s, id::delay), since}, n + "Delay", 1, 64, stepsOf[s],
      AudioParameterIntAttributes().withStringFromValueFunction([](int v, int) {
        const int whole = v / 8, over = v % 8, d = over % 4 == 0 ? 4 : over % 2 == 0 ? 2 : 1, part = over / d;
        String t; if (whole) t << whole; if (whole && part) t << "  "; if (part) t << part << "/" << 8 / d;
        return t + (v <= 8 ? " beat" : " beats");
      }).withValueFromStringFunction([](const String &t) {
        // "2", "1.5", "3/8", "1 3/8", with or without "beats"
        auto w = StringArray::fromTokens(t.retainCharacters("0123456789./ ").trim(), " ", "");
        double beats = 0;
        for (auto &x : w) beats += x.contains("/") ? x.getDoubleValue() / jmax(1.0, x.fromFirstOccurrenceOf("/", false, false).getDoubleValue()) : x.getDoubleValue();
        return jlimit(1, 64, roundToInt(beats * 8.0));
      })));
    fader(id::of(s, id::ring), n + "Ring Mod", 0.5f);
    fader(id::of(s, id::reverb), n + "Reverb", 0.6f);
    choice(id::of(s, id::comp), n + "Compressor", {"light", "medium", "hard", "max"}, 1, since);
    choice(id::of(s, id::overtone), n + "Filter Overtone", {"open", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", "11", "12"}, 0, since);
    choice(id::of(s, id::glide), n + "Filter Glide", {"2 s", "20 s", "60 s"}, 1, since);
    toggle(id::of(s, id::input), n + "Input", true, "open", "closed");
    toggle(id::of(s, id::on), n + "Loop", true, "on", "off");
    toggle(id::of(s, id::retune), n + "Retune", false, "now", "-");
    toggle(id::of(s, id::clear), n + "Clear", false, "now", "-");
  }
  for (int a = 0; a < rfp::kMaxLoops; a++) for (int b = 0; b < rfp::kMaxLoops; b++) if (a != b)
    choice(id::link(a, b), "Link " + String(a + 1) + " > " + String(b + 1), {"off", "auto", "tone", "pitch", "level", "time", "feed"}, 0, 2);
  since = 1;
  toggle(id::mono, "Mono Input", true, "mono", "stereo");
  toggle(id::sync, "Sync to Live", true, "Live", "own");
  out.add(std::make_unique<AudioParameterFloat>(ParameterID{id::bpm, 1}, "Own Tempo", NormalisableRange<float>(20.f, 300.f, 0.1f), 150.f,
    AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return String(v, 1) + " bpm"; })
      .withValueFromStringFunction([](const String &t) { return t.getFloatValue(); })));
  choice(id::midi, "MIDI Notes", {"all loops", "channel = loop"}, 0);
  return out;
}

juce::AudioProcessor::BusesProperties Processor::buses() {
  auto b = BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                                  .withOutput("Output", juce::AudioChannelSet::stereo(), true);
  for (int i = 2; i <= rfp::kMaxLoops; i++) b = b.withOutput("Out " + juce::String(i), juce::AudioChannelSet::stereo(), true);
  return b;
}

Processor::Processor()
    : AudioProcessor(buses()),
      params(*this, nullptr, "RecursiveFeedback", layout()) {
  auto raw = [this](const juce::String &p) { auto *v = params.getRawParameterValue(p); jassert(v != nullptr); return v; };
  mix_ = raw(id::mix); gain_ = raw(id::gain); feed_ = raw(id::feed); mono_ = raw(id::mono);
  sync_ = raw(id::sync); bpm_ = raw(id::bpm); midi_ = raw(id::midi);
  loops_ = raw(id::loops); cross_ = raw(id::cross); character_ = raw(id::character); patch_ = raw(id::patch); outputs_ = raw(id::outputs);
  for (int a = 0; a < rfp::kMaxLoops; a++) for (int b = 0; b < rfp::kMaxLoops; b++) links_[a][b] = a == b ? nullptr : raw(id::link(a, b));
  for (int s = 0; s < rfp::kMaxLoops; s++) {
    auto r = [&](const juce::String &n) { return raw(id::of(s, n)); };
    raw_[s] = {r(id::on), r(id::input), r(id::note), r(id::octave), r(id::delay), r(id::ring), r(id::reverb), r(id::comp), r(id::overtone), r(id::glide)};
    midiPitch_[s] = -1;
    for (auto &n : {id::note, id::octave, id::retune, id::clear}) params.addParameterListener(id::of(s, n), this);
  }
  setLatencySamples(engine_.latency());
}
Processor::~Processor() {
  for (int s = 0; s < rfp::kMaxLoops; s++) for (auto &n : {id::note, id::octave, id::retune, id::clear}) params.removeParameterListener(id::of(s, n), this);
}

// May be called on any thread.
void Processor::parameterChanged(const juce::String &p, float v) {
  const int s = id::loopOf(p);
  const juce::String n = p.substring(1);
  if (n == id::retune) { if (v > 0.5f) retunes_[s]++; }
  else if (n == id::clear) { if (v > 0.5f) clears_[s]++; }
  else forgetMidi(s);                       // carrier or octave: the newest change wins over MIDI
}

bool Processor::isBusesLayoutSupported(const BusesLayout &l) const {
  const auto in = l.getMainInputChannelSet();
  for (int b = 1; b < l.outputBuses.size(); b++)
    if (!l.outputBuses[b].isDisabled() && l.outputBuses[b] != juce::AudioChannelSet::stereo()) return false;
  return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo()
      && (in == juce::AudioChannelSet::stereo() || in == juce::AudioChannelSet::mono());
}

void Processor::prepareToPlay(double sampleRate, int maxBlock) {
  int extra = 0;
  for (int b = 1; b < getBusCount(false); b++) extra += getBus(false, b)->isEnabled();
  extraOutputs = extra;
  engine_.prepare(juce::jmax(8000, juce::roundToInt(sampleRate)), extra > 0);
  direct_.setSize(rfp::kMaxLoops, juce::jmax(64, maxBlock));
  setLatencySamples(engine_.latency());
  bypass_.setSize(2, engine_.latency(), false, true, false);
  bypass_.clear(); bypassAt_ = 0;
}

void Processor::readSettings() {
  auto &e = engine_.set;
  e.mix = mix_->load(); e.gain = gain_->load(); e.feed = feed_->load(); e.mono = mono_->load() > 0.5f;
  float bpm = bpm_->load(); bool live = false;
  if (sync_->load() > 0.5f)
    if (auto *ph = getPlayHead())
      if (auto pos = ph->getPosition())
        if (auto b = pos->getBpm()) if (*b > 1.0) { bpm = (float)*b; live = true; }
  e.bpm = bpm; bpmNow = bpm; synced = live;
  e.loops = loops(); e.cross = cross_->load(); e.character = character_->load(); e.outputs = extraOutputs > 0 ? (int)outputs_->load() : (int)rfp::STEREO_MIX;   // no extra outputs: never lose a loop
  e.matrix = matrix();
  for (int s = 0; s < rfp::kMaxLoops; s++) {
    auto &d = e.side[s]; const auto &r = raw_[s];
    d.on = r.on->load() > 0.5f; d.inputOpen = r.input->load() > 0.5f;
    d.note = shownNote(s); d.octave = shownOctave(s);
    d.delaySteps = juce::roundToInt(r.delay->load());
    d.ring = r.ring->load(); d.reverb = r.reverb->load();
    d.comp = (int)r.comp->load(); d.overtone = (int)r.overtone->load(); d.glide = (int)r.glide->load();
    if (const int c = clears_[s].load(); c != clearsSeen_[s]) { clearsSeen_[s] = c; engine_.clear(s); }
    if (const int c = retunes_[s].load(); c != retunesSeen_[s]) { retunesSeen_[s] = c; engine_.retune(s); }
  }
}

rfp::Matrix Processor::matrix() const {
  rfp::Matrix m{};
  const int patch = (int)patch_->load();
  if (patch != rfp::OWN) { rfp::fillPatch(m, patch, loops()); return m; }
  for (int a = 0; a < rfp::kMaxLoops; a++) for (int b = 0; b < rfp::kMaxLoops; b++) if (a != b) m[(size_t)a][(size_t)b] = (uint8_t)links_[a][b]->load();
  return m;
}

// A note sets the carrier.  60 = C4 = the key C with the octave switch in the middle; notes outside
// the three octaves are folded into the nearest one.
void Processor::midiNote(int channel, int note) {
  const int oct = juce::jlimit(-1, 1, note / 12 - 5), pitch = (oct + 1) * 12 + note % 12;
  const bool split = midi_->load() > 0.5f;
  for (int s = 0; s < rfp::kMaxLoops; s++) if (!split || channel == s + 1) {
    midiPitch_[s] = pitch;
    engine_.set.side[s].note = pitch % 12; engine_.set.side[s].octave = pitch / 12 - 1;
  }
}

// Samples [from, to) through the engine and out to the buses.
void Processor::run(juce::AudioBuffer<float> &buf, int from, int to) {
  while (from < to) {
    const int n = juce::jmin(to - from, direct_.getNumSamples());
    float *l = buf.getWritePointer(0) + from, *r = buf.getWritePointer(1) + from;
    float *out[rfp::Engine::kMaxOuts] = {l, r};
    for (int s = 0; s < rfp::kMaxLoops; s++) out[2 + s] = direct_.getWritePointer(s);
    engine_.process(l, r, out, n);
    const int mode = engine_.set.outputs;
    for (int b = 1; b < getBusCount(false); b++) {
      auto *bus = getBus(false, b);
      if (!bus->isEnabled()) continue;
      for (int c = 0; c < 2; c++) {
        const int ch = getChannelIndexInProcessBlockBuffer(false, b, c);
        const int loop = mode == rfp::IN_PAIRS ? 2 * b + c : mode == rfp::SEPARATE ? b : rfp::kMaxLoops;
        if (loop < rfp::kMaxLoops) buf.copyFrom(ch, from, direct_, loop, 0, n); else buf.clear(ch, from, n);
      }
    }
    from += n;
  }
}

void Processor::processBlock(juce::AudioBuffer<float> &buf, juce::MidiBuffer &midi) {
  juce::ScopedNoDenormals noDenormals;
  const int n = buf.getNumSamples();
  readSettings();
  if (n == 0 || buf.getNumChannels() < 2) return;
  if (getMainBusNumInputChannels() < 2) buf.copyFrom(1, 0, buf, 0, 0, n);
  int at = 0;
  for (const auto m : midi) {
    const auto msg = m.getMessage();
    if (!msg.isNoteOn()) continue;
    const int to = juce::jlimit(at, n, m.samplePosition);
    run(buf, at, to);
    at = to;
    midiNote(msg.getChannel(), msg.getNoteNumber());
  }
  run(buf, at, n);
}

void Processor::processBlockBypassed(juce::AudioBuffer<float> &buf, juce::MidiBuffer &) {
  const int len = bypass_.getNumSamples(), n = buf.getNumSamples();
  if (len == 0 || buf.getNumChannels() < 2) return;
  if (getMainBusNumInputChannels() < 2) buf.copyFrom(1, 0, buf, 0, 0, n);
  for (int c = 2; c < buf.getNumChannels(); c++) buf.clear(c, 0, n);
  for (int i = 0; i < n; i++) {
    for (int c = 0; c < 2; c++) std::swap(buf.getWritePointer(c)[i], bypass_.getWritePointer(c)[bypassAt_]);
    if (++bypassAt_ >= len) bypassAt_ = 0;
  }
}

void Processor::getStateInformation(juce::MemoryBlock &out) {
  auto state = params.copyState();
  state.setProperty("editorWidth", editorWidth, nullptr);
  if (auto xml = state.createXml()) copyXmlToBinary(*xml, out);
}
void Processor::setStateInformation(const void *data, int size) {
  if (auto xml = getXmlFromBinary(data, size))
    if (xml->hasTagName(params.state.getType())) {
      auto state = juce::ValueTree::fromXml(*xml);
      editorWidth = state.getProperty("editorWidth", 0);
      params.replaceState(state);
    }
}

juce::AudioProcessorEditor *Processor::createEditor() { return new Editor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
