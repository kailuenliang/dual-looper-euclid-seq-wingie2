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
  startTimerHz(120);
}
Processor::~Processor() {
  stopTimer();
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
  direct_.setSize(rfp::Engine::kMaxOuts - 2, juce::jmax(64, maxBlock));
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
    for (int s = 0; s < direct_.getNumChannels(); s++) out[2 + s] = direct_.getWritePointer(s);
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
  if (isNonRealtime()) applyMidi();        // exporting: no time to wait for the message thread
  readSettings();
  if (n == 0 || buf.getNumChannels() < 2) return;
  if (getMainBusNumInputChannels() < 2) buf.copyFrom(1, 0, buf, 0, 0, n);
  int at = 0;
  for (const auto m : midi) {
    const auto msg = m.getMessage();
    if (mapped(msg) || !msg.isNoteOn()) continue;
    const int to = juce::jlimit(at, n, m.samplePosition);
    run(buf, at, to);
    at = to;
    midiNote(msg.getChannel(), msg.getNoteNumber());
  }
  run(buf, at, n);
}

// ------------------------------------------------------------------ MIDI mapping
// Audio thread: notes down whatever a knob or pad does.  True if it belongs to a control (a mapped pad
// must not change the carriers as well).
bool Processor::mapped(const juce::MidiMessage &m) {
  const bool note = m.isNoteOn(), cc = m.isController() && m.getControllerNumber() < 120;
  if (!note && !cc) return false;
  const int number = note ? m.getNoteNumber() : m.getControllerNumber(), value = note ? m.getVelocity() : m.getControllerValue();
  const uint32_t e = (note ? 0x8000u : 0u) | (uint32_t)(m.getChannel() - 1) << 11 | (uint32_t)number;
  lastMidi_ = (++midiCount_ & 0xffffu) << 16 | e;
  if (learning.load()) return true;
  if (!isMapped_[(size_t)slot(note, m.getChannel(), number)].load()) return false;
  const auto w = eventFifo_.write(1);
  if (w.blockSize1 > 0) events_[(size_t)w.startIndex1] = e | (uint32_t)value << 16;
  return true;
}
void Processor::applyMidi() {
  if (eventFifo_.getNumReady() == 0) return;
  const juce::ScopedLock l(mapLock_);
  const auto r = eventFifo_.read(eventFifo_.getNumReady());
  auto one = [this](uint32_t e) {
    const bool note = eventIsNote(e); const int ch = eventChannel(e), nr = eventNumber(e), v = (int)(e >> 16);
    for (const auto &m : map_) if (m.note == note && m.channel == ch && m.number == nr) move(m, v);
    if (!note) ccWas_[(size_t)slot(false, ch, nr)] = (uint8_t)v;
  };
  for (int i = 0; i < r.blockSize1; i++) one(events_[(size_t)(r.startIndex1 + i)]);
  for (int i = 0; i < r.blockSize2; i++) one(events_[(size_t)(r.startIndex2 + i)]);
}
// A knob sets the control.  A pad takes the next step, or switches between on and off.
void Processor::move(const MidiLink &m, int v) {
  const bool press = m.note || (v >= 64 && ccWas_[(size_t)slot(false, m.channel, m.number)] < 64);
  if (m.id == "clearpins") { if (press) clearPins(); return; }
  if (m.id == "clearloops") { if (press) clearLoops(); return; }
  if (m.id.startsWith("pin") && m.id.length() == 5) {
    const int a = m.id[3] - '1', b = m.id[4] - '1';
    if (a < 0 || b < 0 || a >= rfp::kMaxLoops || b >= rfp::kMaxLoops || a == b) return;
    const int now = matrix()[(size_t)a][(size_t)b];
    const bool on = m.note ? now == rfp::OFF : v >= 3;          // the browser version also sets the strength
    if (on != (now != rfp::OFF)) putLink(a, b, on ? (int)rfp::AUTO : (int)rfp::OFF);
    return;
  }
  auto *q = params.getParameter(m.id);
  if (q == nullptr) return;                                     // something only the browser version has
  auto to = [q](float x) { q->beginChangeGesture(); q->setValueNotifyingHost(x); q->endChangeGesture(); };
  if (m.id.length() > 1 && (m.id.substring(1) == id::retune || m.id.substring(1) == id::clear)) { if (press) { to(1.f); to(0.f); } return; }
  if (m.note && q->getNumSteps() <= 64) { const int n = q->getNumSteps(); to((float)((juce::roundToInt(q->getValue() * (float)(n - 1)) + 1) % n) / (float)(n - 1)); return; }
  to((float)v / 127.f);
}

void Processor::setMidiLinks(std::vector<MidiLink> m) {
  const juce::ScopedLock l(mapLock_);
  map_ = std::move(m);
  std::array<bool, 4096> on{};
  for (const auto &x : map_) on[(size_t)slot(x.note, x.channel, x.number)] = true;
  for (size_t i = 0; i < on.size(); i++) isMapped_[i] = on[i];
}
void Processor::linkMidi(const juce::String &pid, uint32_t e) {
  auto m = midiLinks();
  m.erase(std::remove_if(m.begin(), m.end(), [&](const MidiLink &x) { return x.id == pid; }), m.end());
  m.push_back({pid, eventIsNote(e), eventChannel(e), eventNumber(e)});
  setMidiLinks(std::move(m));
}
void Processor::unlinkMidi(const juce::String &pid) {
  auto m = midiLinks();
  m.erase(std::remove_if(m.begin(), m.end(), [&](const MidiLink &x) { return x.id == pid; }), m.end());
  setMidiLinks(std::move(m));
}
juce::String Processor::midiMapText() const {
  juce::Array<juce::var> list;
  for (const auto &m : midiLinks()) {
    auto *o = new juce::DynamicObject();
    o->setProperty("id", m.id); o->setProperty("kind", m.note ? "note" : "cc"); o->setProperty("channel", m.channel); o->setProperty("number", m.number);
    list.add(juce::var(o));
  }
  auto *all = new juce::DynamicObject();
  all->setProperty("type", "recursive-feedback-midi"); all->setProperty("version", 1); all->setProperty("map", list);
  return juce::JSON::toString(juce::var(all));
}
bool Processor::setMidiMapText(const juce::String &t) {
  const auto v = juce::JSON::parse(t);
  if (v["type"].toString() != "recursive-feedback-midi" || !v["map"].isArray()) return false;
  std::vector<MidiLink> m;
  for (const auto &x : *v["map"].getArray()) {
    const auto pid = x["id"].toString(), kind = x["kind"].toString();
    const int ch = x["channel"], nr = x["number"];
    if (pid.isEmpty() || pid.length() > 24 || (kind != "cc" && kind != "note") || ch < 1 || ch > 16 || nr < 0 || nr > 127 || m.size() >= 512) continue;
    if (std::any_of(m.begin(), m.end(), [&](const MidiLink &q) { return q.id == pid; })) continue;
    m.push_back({pid, kind == "note", ch, nr});
  }
  setMidiLinks(std::move(m));
  return true;
}

// ------------------------------------------------------------------ matrix, from the screen or MIDI
void Processor::setParam(const juce::String &pid, float v) {
  auto *q = params.getParameter(pid);
  if (juce::roundToInt(q->convertFrom0to1(q->getValue())) == juce::roundToInt(v)) return;
  q->beginChangeGesture(); q->setValueNotifyingHost(q->convertTo0to1(v)); q->endChangeGesture();
}
void Processor::putLink(int f, int t, int kind) {
  if ((int)patch_->load() != rfp::OWN) {
    const auto m = matrix();
    for (int a = 0; a < rfp::kMaxLoops; a++) for (int b = 0; b < rfp::kMaxLoops; b++) if (a != b) setParam(id::link(a, b), m[(size_t)a][(size_t)b]);
    setParam(id::patch, rfp::OWN);
  }
  setParam(id::link(f, t), (float)kind);
}
void Processor::clearPins() {
  const auto now = matrix(); const int n = loops();
  bool any = false;
  for (int a = 0; a < n; a++) for (int b = 0; b < n; b++) any = any || now[(size_t)a][(size_t)b] != rfp::OFF;
  const rfp::Matrix to = any ? rfp::Matrix{} : pulled_;
  if (any) pulled_ = now;
  for (int a = 0; a < rfp::kMaxLoops; a++) for (int b = 0; b < rfp::kMaxLoops; b++) if (a != b) setParam(id::link(a, b), to[(size_t)a][(size_t)b]);
  setParam(id::patch, rfp::OWN);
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
  state.setProperty("midiMap", midiMapText(), nullptr);
  if (auto xml = state.createXml()) copyXmlToBinary(*xml, out);
}
void Processor::setStateInformation(const void *data, int size) {
  if (auto xml = getXmlFromBinary(data, size))
    if (xml->hasTagName(params.state.getType())) {
      auto state = juce::ValueTree::fromXml(*xml);
      editorWidth = state.getProperty("editorWidth", 0);
      if (!setMidiMapText(state.getProperty("midiMap", "").toString())) setMidiLinks({});
      params.replaceState(state);
    }
}

juce::AudioProcessorEditor *Processor::createEditor() { return new Editor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
