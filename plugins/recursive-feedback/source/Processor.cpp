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
  choice(id::loops, "Loops", {"2", "3", "4", "5", "6", "7", "8"}, 2, 2);
  fader(id::cross, "Cross", 0.4f);
  fader(id::character, "Character", 0.3f);
  choice(id::patch, "Patch", {"ring", "pairs", "all", "own"}, 0, 2);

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
  auto who = [](int i) { return i == kBox ? String("Blippoo") : String(i + 1); };
  for (int a = 0; a < kNodes; a++) for (int b = 0; b < kNodes; b++) if (a != b)
    choice(id::link(a, b), "Link " + who(a) + " > " + who(b), {"off", "auto", "tone", "pitch", "level", "time", "feed"}, 0, a == kBox || b == kBox ? 3 : 2);
  since = 1;
  toggle(id::mono, "Mono Input", true, "mono", "stereo");
  toggle(id::sync, "Sync to Live", true, "Live", "own");
  out.add(std::make_unique<AudioParameterFloat>(ParameterID{id::bpm, 1}, "Own Tempo", NormalisableRange<float>(20.f, 300.f, 0.1f), 120.f,
    AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return String(v, 1) + " bpm"; })
      .withValueFromStringFunction([](const String &t) { return t.getFloatValue(); })));
  choice(id::midi, "MIDI Notes", {"all loops", "channel = loop"}, 0);

  since = 3;
  fader(id::restless, "Restless", 0.4f);
  toggle(id::fade, "Delay Change", false, "fade", "tape");
  StringArray places; for (int i = 0; i < route::kCount; i++) places.add(route::name(i));
  for (int s = 0; s < kNodes; s++) choice(id::output(s), who(s) + " Output", places, route::kMix, 3);
  toggle(id::blip + "on", "Blippoo", false, "on", "off");
  for (const auto &k : kBlipKnobs) fader(id::blip + k.id, String("Blippoo ") + k.name, k.def);
  StringArray scales; for (const auto &x : rfp::kScales) scales.add(x.name);
  choice(id::blip + "scale", "Blippoo Scale", scales, 0, 3);
  choice(id::blip + "root", "Blippoo Root", {"C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B"}, 0, 3);
  for (int a = 0; a < kNodes; a++) for (int b = 0; b < kNodes; b++) if (a != b) fader(id::amount(a, b), "Strength " + who(a) + " > " + who(b), 1.f);
  for (const auto &t : kTune)
    out.add(std::make_unique<AudioParameterFloat>(ParameterID{String("tune.") + t.id, 3}, String("Tune ") + t.name, NormalisableRange<float>(t.low, t.high), t.def,
      AudioParameterFloatAttributes().withStringFromValueFunction([](float v, int) { return String(v, 2); })));
  return out;
}

juce::AudioProcessor::BusesProperties Processor::buses() {
  auto b = BusesProperties().withInput("Input", juce::AudioChannelSet::stereo(), true)
                                                  .withOutput("Output", juce::AudioChannelSet::stereo(), true);
  for (int i = 2; i <= kPairs; i++) b = b.withOutput("Out " + juce::String(i), juce::AudioChannelSet::stereo(), true);
  return b;
}

Processor::Processor()
    : AudioProcessor(buses()),
      params(*this, nullptr, "RecursiveFeedback", layout()) {
  auto raw = [this](const juce::String &p) { auto *v = params.getRawParameterValue(p); jassert(v != nullptr); return v; };
  mix_ = raw(id::mix); gain_ = raw(id::gain); feed_ = raw(id::feed); mono_ = raw(id::mono);
  sync_ = raw(id::sync); bpm_ = raw(id::bpm); midi_ = raw(id::midi);
  loops_ = raw(id::loops); cross_ = raw(id::cross); character_ = raw(id::character); patch_ = raw(id::patch);
  restless_ = raw(id::restless); fade_ = raw(id::fade); blipOn_ = raw(id::blip + "on"); blipScale_ = raw(id::blip + "scale"); blipRoot_ = raw(id::blip + "root");
  for (size_t i = 0; i < std::size(kBlipKnobs); i++) blip_[i] = raw(id::blip + kBlipKnobs[i].id);
  for (size_t i = 0; i < std::size(kTune); i++) tune_[i] = raw(juce::String("tune.") + kTune[i].id);
  for (int s = 0; s < kNodes; s++) routes_[(size_t)s] = raw(id::output(s));
  for (int a = 0; a < kNodes; a++) for (int b = 0; b < kNodes; b++) if (a != b) { links_[a][b] = raw(id::link(a, b)); amounts_[a][b] = raw(id::amount(a, b)); }
  for (int s = 0; s < rfp::kMaxLoops; s++) {
    auto r = [&](const juce::String &n) { return raw(id::of(s, n)); };
    raw_[s] = {r(id::on), r(id::input), r(id::note), r(id::octave), r(id::delay), r(id::ring), r(id::reverb), r(id::comp), r(id::overtone), r(id::glide)};
    midiPitch_[s] = -1;
    for (auto &n : {id::note, id::octave, id::retune, id::clear}) params.addParameterListener(id::of(s, n), this);
  }
  setLatencySamples(engine_.latency() + rfp::Limiter::kAhead);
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
  engine_.prepare(juce::jmax(8000, juce::roundToInt(sampleRate)), true);
  direct_.setSize(rfp::Engine::kMaxOuts - 2, juce::jmax(64, maxBlock));
  for (auto &l : limit_) l = rfp::Limiter();
  const int late = engine_.latency() + rfp::Limiter::kAhead;
  setLatencySamples(late);
  bypass_.setSize(2, late, false, true, false);
  bypass_.clear(); bypassAt_ = 0;
  lookAtOutputs();
}

// Which outputs there are.  Live switches a pair on only when a track listens to it, so this can change at any time.
void Processor::lookAtOutputs() {
  uint32_t open = 3;
  if (const int n = deviceChannels.load(); n > 0) open |= n >= 32 ? ~0u : (1u << n) - 1u;
  else for (int b = 1; b < juce::jmin(kPairs, getBusCount(false)); b++) if (getBus(false, b)->isEnabled()) open |= 3u << (2 * b);
  open_ = open;
}
int Processor::routeNow(int source) const {
  const int r = routeOf(source), p = route::pairOf(r);
  if (p < 0) return r;
  return (!route::left(r) || isOpen(2 * p)) && (!route::right(r) || isOpen(2 * p + 1)) ? r : route::kMix;   // never lose a loop
}
int Processor::channelsInUse() const {
  int n = 2;
  for (int s = 0; s < kNodes; s++) if (s == kBox ? blipOn() : s < loops()) { const int r = routeNow(s), p = route::pairOf(r); if (p >= 0) n = juce::jmax(n, 2 * p + (route::right(r) ? 2 : 1)); }
  return n;
}
void Processor::routeAll(int how) {
  const int n = loops();
  for (int s = 0; s < rfp::kMaxLoops; s++) put(id::output(s), (float)(how == 1 ? route::single(s) : how == 2 ? route::both(s) : route::kMix));
  // the Blippoo after them, if there is still a pair
  const int pair = how == 1 ? (n + 1) / 2 : n;
  put(id::output(kBox), (float)(how > 0 && pair < kPairs && isOpen(2 * pair + 1) ? route::both(pair) : route::kMix));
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
  e.loops = loops(); e.cross = cross_->load(); e.character = character_->load(); e.restless = restless_->load(); e.fade = fade_->load() > 0.5f;
  e.outputs = rfp::STEREO_MIX; e.dryApart = true;
  const int patch = (int)patch_->load();
  if (patch != rfp::OWN) { rfp::fillPatch(e.matrix, patch, e.loops); for (auto &row : e.amount) row.fill(1.f); }
  else for (size_t a = 0; a < rfp::kMaxLoops; a++) for (size_t b = 0; b < rfp::kMaxLoops; b++) if (a != b) { e.matrix[a][b] = (uint8_t)links_[a][b]->load(); e.amount[a][b] = amounts_[a][b]->load(); }
  for (size_t s = 0; s < rfp::kMaxLoops; s++) {
    e.inMix[s] = routeNow((int)s) == route::kMix;
    e.toBlip[s] = (uint8_t)links_[s][kBox]->load(); e.toBlipAmount[s] = amounts_[s][kBox]->load();
    e.fromBlip[s] = (uint8_t)links_[kBox][s]->load(); e.fromBlipAmount[s] = amounts_[kBox][s]->load();
  }
  auto &q = e.blip;
  float *const knobs[] = {&q.rate1, &q.rate2, &q.chaos, &q.lock, &q.body, &q.pitch, &q.gate, &q.pins, &q.level};   // in the order of kBlipKnobs
  for (size_t i = 0; i < std::size(kBlipKnobs); i++) *knobs[i] = blip_[i]->load();
  q.on = blipOn(); q.scale = (int)blipScale_->load(); q.root = (int)blipRoot_->load();
  float *const tune[] = {&e.tune.push, &e.tune.drift, &e.tune.fm, &e.tune.bend, &e.tune.feed, &e.tune.tire};
  for (size_t i = 0; i < std::size(kTune); i++) *tune[i] = tune_[i]->load();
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
    float *ch[kChannels] = {buf.getWritePointer(0) + from, buf.getWritePointer(1) + from};
    for (int b = 1; b < juce::jmin(kPairs, getBusCount(false)); b++) if (getBus(false, b)->isEnabled())
      for (int c = 0; c < 2; c++) ch[2 * b + c] = buf.getWritePointer(getChannelIndexInProcessBlockBuffer(false, b, c)) + from;
    float *out[rfp::Engine::kMaxOuts] = {ch[0], ch[1]};
    for (int s = 0; s < direct_.getNumChannels(); s++) out[2 + s] = direct_.getWritePointer(s);
    engine_.process(ch[0], ch[1], out, n);
    for (int c = 2; c < kChannels; c++) if (ch[c]) juce::FloatVectorOperations::clear(ch[c], n);
    // the patch bay.  The engine has already mixed the loops that belong in the stereo mix.
    const float step = juce::jmin(1.f, (float)n / (0.01f * (float)getSampleRate()));      // changes take 10 ms
    for (int s = 0; s < kNodes; s++) {
      const bool box = s == kBox; const int r = routeNow(s), p = box && r == route::kMix ? 0 : route::pairOf(r);
      const bool l = box && r == route::kMix ? true : route::left(r), rt = box && r == route::kMix ? true : route::right(r);
      for (int side = 0; side < (box ? 2 : 1); side++) {
        const float *x = out[2 + s + side];
        for (int c = 0; c < kChannels; c++) {
          const bool on = c / 2 == p && (c & 1 ? rt : l);
          const float want = !on ? 0.f : !box ? 1.f : l && rt ? (side == (c & 1) ? 1.f : 0.f) : 0.7f;       // the Blippoo is stereo; on one output both sides come together
          float &g = patchBay_[s][side][c]; const float was = g;
          g = want > g ? juce::jmin(want, g + step) : juce::jmax(want, g - step);
          if (!ch[c] || (was == 0.f && g == 0.f)) continue;
          if (was == g) juce::FloatVectorOperations::addWithMultiply(ch[c], x, g, n);
          else for (int i = 0; i < n; i++) ch[c][i] += x[i] * (was + (g - was) * (float)(i + 1) / (float)n);
        }
      }
    }
    // several on one pair stay under full scale
    for (int b = 0; b < kPairs; b++) if (ch[2 * b] && ch[2 * b + 1]) for (int i = 0; i < n; i++) limit_[(size_t)b].run(ch[2 * b][i], ch[2 * b + 1][i]);
    from += n;
  }
}

void Processor::processBlock(juce::AudioBuffer<float> &buf, juce::MidiBuffer &midi) {
  juce::ScopedNoDenormals noDenormals;
  const int n = buf.getNumSamples();
  if (isNonRealtime()) applyMidi();        // exporting: no time to wait for the message thread
  lookAtOutputs();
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
  const auto rlx = std::memory_order_relaxed;                   // for the screen
  bitsNow_.store(blipOn() ? engine_.blippoo().bits1() | engine_.blippoo().bits2() << 8 : 0u, rlx);
  for (size_t a = 0; a < rfp::kMaxLoops; a++) for (size_t b = 0; b < rfp::kMaxLoops; b++) { kindNow_[a][b].store(engine_.pinsNow()[a][b], rlx); amountNow_[a][b].store(engine_.amountsNow()[a][b], rlx); }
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
  if (m.id == "play") { if (press && stand) stand->play(!stand->playing()); return; }
  if (m.id == "record") { if (press && stand) stand->record(); return; }
  if (m.id == "brush") { brush = m.note ? brush % 6 + 1 : 1 + juce::roundToInt((float)(5 * v) / 127.f); return; }
  if (m.id == id::patch && !m.note) { choosePatch(juce::roundToInt((float)(3 * v) / 127.f)); return; }
  if (m.id == "outputs") { if (press || !m.note) routeAll((m.note ? routeOf(0) == route::kMix : v >= 64) ? 1 : 0); return; }   // two names the browser version has
  if (m.id == "blipown") { if (press || !m.note) put(id::output(kBox), (float)((m.note ? routeOf(kBox) == route::kMix : v >= 64) ? route::both(juce::jmin(kPairs - 1, (channelsInUse() + 1) / 2)) : route::kMix)); return; }
  if (m.id.startsWith("pin") && m.id.length() == 5) {
    const int a = m.id[3] - '1', b = m.id[4] - '1';
    if (a < 0 || b < 0 || a >= kNodes || b >= kNodes || a == b) return;
    const Pin now = pin(a, b); const int kind = now.kind == rfp::OFF ? brush : now.kind;
    if (m.note) setPin(a, b, {now.kind == rfp::OFF ? brush : (int)rfp::OFF, 1.f});
    else setPin(a, b, v < 3 ? Pin{} : Pin{kind, juce::jmax(0.1f, (float)v / 127.f)});
    return;
  }
  auto *q = params.getParameter(m.id);
  if (q == nullptr) return;                                     // something newer than this plugin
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

// ------------------------------------------------------------------ parameters and pins, from the screen or MIDI
float Processor::get(const juce::String &pid) const { auto *v = params.getRawParameterValue(pid); jassert(v != nullptr); return v ? v->load() : 0.f; }
void Processor::put(const juce::String &pid, float v) {
  auto *q = params.getParameter(pid);
  if (q == nullptr) { jassertfalse; return; }
  const float x = q->convertTo0to1(v);
  if (std::abs(q->getValue() - x) < 1e-6f) return;
  q->beginChangeGesture(); q->setValueNotifyingHost(x); q->endChangeGesture();
}
// Choosing the key or the octave by hand takes over from MIDI, and keeps the other half as it sounds.
void Processor::choosePitch(int s, int note, int octave) {
  put(id::of(s, id::note), (float)note); put(id::of(s, id::octave), (float)(octave + 1));
  forgetMidi(s);
}
Pin Processor::pin(int a, int b) const {
  if (a == b) return {};
  const int patch = (int)patch_->load();
  if (a == kBox || b == kBox || patch == rfp::OWN) return {(int)links_[a][b]->load(), amounts_[a][b]->load()};
  rfp::Matrix m{}; rfp::fillPatch(m, patch, loops());
  return {(int)m[(size_t)a][(size_t)b], 1.f};
}
Pin Processor::pinNow(int a, int b) const {
  if (a == kBox || b == kBox || !blipOn() || get("blippins") <= 0.f) return pin(a, b);
  return {(int)kindNow_[a][b].load(), amountNow_[a][b].load()};
}
void Processor::own() {
  if ((int)patch_->load() == rfp::OWN) return;
  Board m; for (int a = 0; a < kBox; a++) for (int b = 0; b < kBox; b++) m[(size_t)a][(size_t)b] = pin(a, b);
  for (int a = 0; a < kBox; a++) for (int b = 0; b < kBox; b++) if (a != b) { put(id::link(a, b), (float)m[(size_t)a][(size_t)b].kind); put(id::amount(a, b), 1.f); }
  put(id::patch, rfp::OWN);
}
void Processor::setPin(int a, int b, Pin v) {
  if (a == b) return;
  if (a != kBox && b != kBox) own();
  put(id::link(a, b), (float)v.kind);
  put(id::amount(a, b), v.kind == rfp::OFF ? 1.f : v.amount);
}
void Processor::choosePatch(int i) {
  bool any = false;
  for (int a = 0; a < kBox; a++) for (int b = 0; b < kBox; b++) any = any || (a != b && links_[a][b]->load() > 0.5f);
  if (i == rfp::OWN && !any) own(); else put(id::patch, (float)i);
}
void Processor::clearPins() {
  const int n = loops(); const bool blip = blipOn();
  Board now; bool any = false;
  for (int a = 0; a < kNodes; a++) for (int b = 0; b < kNodes; b++) {
    now[(size_t)a][(size_t)b] = pin(a, b);
    const bool here = (a < n || (a == kBox && blip)) && (b < n || (b == kBox && blip));
    any = any || (here && now[(size_t)a][(size_t)b].kind != rfp::OFF);
  }
  if (!any && !havePulled_) return;
  const Board to = any ? Board{} : pulled_;
  if (any) { pulled_ = now; havePulled_ = true; }
  own();
  for (int a = 0; a < kNodes; a++) for (int b = 0; b < kNodes; b++) if (a != b && (blip || (a != kBox && b != kBox))) setPin(a, b, to[(size_t)a][(size_t)b]);
}

// ------------------------------------------------------------------ settings as text
using juce::var;
static var list(const std::vector<var> &v) { juce::Array<var> a; for (auto &x : v) a.add(x); return var(a); }
juce::String Processor::settingsText() const {
  auto obj = [] { return new juce::DynamicObject(); };
  auto *o = obj();
  for (auto &k : {id::mix, id::gain, id::feed, id::cross, id::character, id::restless, id::bpm}) o->setProperty(k, get(k));
  o->setProperty("mono", get(id::mono) > 0.5f); o->setProperty("fade", get(id::fade) > 0.5f);
  o->setProperty("loops", loops()); o->setProperty("patch", (int)get(id::patch));
  bool apart = true; for (int s = 0; s < loops(); s++) apart = apart && routeOf(s) == route::single(s);
  o->setProperty("outputs", apart ? 1 : 0);
  std::vector<var> kinds, amounts, sides, places;
  for (int a = 0; a < kBox; a++) {
    std::vector<var> k, v; for (int b = 0; b < kBox; b++) { k.push_back(a == b ? 0 : (int)links_[a][b]->load()); v.push_back(a == b ? 1.f : amounts_[a][b]->load()); }
    kinds.push_back(list(k)); amounts.push_back(list(v));
    auto *d = obj(); auto g = [&](const juce::String &n) { return get(id::of(a, n)); };
    d->setProperty("on", g(id::on) > 0.5f); d->setProperty("input", g(id::input) > 0.5f); d->setProperty("note", (int)g(id::note)); d->setProperty("octave", (int)g(id::octave) - 1);
    d->setProperty("delay", juce::roundToInt(g(id::delay))); d->setProperty("ring", g(id::ring)); d->setProperty("reverb", g(id::reverb)); d->setProperty("comp", (int)g(id::comp));
    d->setProperty("overtone", (int)g(id::overtone)); d->setProperty("glide", (int)g(id::glide)); sides.push_back(var(d));
  }
  for (int s = 0; s < kNodes; s++) places.push_back(routeOf(s));
  o->setProperty("links", list(kinds)); o->setProperty("amount", list(amounts)); o->setProperty("side", list(sides)); o->setProperty("routes", list(places));
  auto *q = obj(); std::vector<var> to, toA, from, fromA;
  for (int s = 0; s < kBox; s++) { to.push_back((int)links_[kBox][s]->load()); toA.push_back(amounts_[kBox][s]->load()); from.push_back((int)links_[s][kBox]->load()); fromA.push_back(amounts_[s][kBox]->load()); }
  q->setProperty("on", blipOn()); q->setProperty("seen", blipSeen); for (auto &k : kBlipKnobs) q->setProperty(k.id, get(id::blip + k.id));
  q->setProperty("root", get("bliproot") / 11.f); q->setProperty("scale", (int)get("blipscale")); q->setProperty("own", routeOf(kBox) == route::kMix ? 0 : 1);
  q->setProperty("to", list(to)); q->setProperty("toAmount", list(toA)); q->setProperty("from", list(from)); q->setProperty("fromAmount", list(fromA));
  o->setProperty("blip", var(q));
  auto *t = obj(); for (auto &k : kTune) t->setProperty(k.id, get(juce::String("tune.") + k.id));
  o->setProperty("tune", var(t));
  return juce::JSON::toString(var(o), true);
}
// Takes over only what it knows, in range, so pasted text can't break anything.
bool Processor::setSettingsText(const juce::String &text) {
  const var o = juce::JSON::parse(text);
  if (!o.isObject() || !o["side"].isArray() || !o["links"].isArray()) return false;
  auto take = [this](const juce::String &pid, const var &v, float shift = 0.f, float scale = 1.f) {
    if (!(v.isDouble() || v.isInt() || v.isInt64() || v.isBool())) return;
    const double x = (double)v * scale + shift; if (!std::isfinite(x)) return;
    const auto range = params.getParameterRange(pid); put(pid, (float)juce::jlimit((double)range.start, (double)range.end, x));
  };
  auto at = [](const var &v, int i) { return v.isArray() && i < v.size() ? v[i] : var(); };
  for (auto &k : {id::mix, id::gain, id::feed, id::cross, id::character, id::restless, id::bpm, id::mono, id::fade}) take(k, o[juce::Identifier(k)]);
  take(id::loops, o["loops"], -2.f);
  for (int a = 0; a < kBox; a++) {
    for (int b = 0; b < kBox; b++) if (a != b) { take(id::link(a, b), at(at(o["links"], a), b)); take(id::amount(a, b), at(at(o["amount"], a), b)); }
    const var d = at(o["side"], a);
    for (auto &k : {id::on, id::input, id::note, id::delay, id::ring, id::reverb, id::comp, id::overtone, id::glide}) take(id::of(a, k), d[juce::Identifier(k)]);
    take(id::of(a, id::octave), d["octave"], 1.f);
    forgetMidi(a);
  }
  take(id::patch, o["patch"]);
  const var q = o["blip"];
  take("blipon", q["on"]); take("blipscale", q["scale"]); take("bliproot", q["root"], 0.f, 11.f); if ((bool)q["seen"]) blipSeen = true;
  for (auto &k : kBlipKnobs) take(id::blip + k.id, q[k.id]);
  for (int s = 0; s < kBox; s++) { take(id::link(kBox, s), at(q["to"], s)); take(id::amount(kBox, s), at(q["toAmount"], s)); take(id::link(s, kBox), at(q["from"], s)); take(id::amount(s, kBox), at(q["fromAmount"], s)); }
  for (auto &k : kTune) take(juce::String("tune.") + k.id, o["tune"][k.id]);
  if (o["routes"].isArray()) for (int s = 0; s < kNodes; s++) take(id::output(s), at(o["routes"], s));
  else {                                                        // the browser version only knows "mix" and "loop n on output n"
    routeAll((int)o["outputs"] == 1 ? 1 : 0);
    put(id::output(kBox), (float)((int)q["own"] == 1 ? route::both((int)o["outputs"] == 1 ? juce::jmin(kPairs - 1, (loops() + 1) / 2) : 1) : route::kMix));
  }
  return true;
}
void Processor::startOver() {
  for (auto *a : getParameters()) if (a->getValue() != a->getDefaultValue()) { a->beginChangeGesture(); a->setValueNotifyingHost(a->getDefaultValue()); a->endChangeGesture(); }
  for (int s = 0; s < kBox; s++) forgetMidi(s);
  blipSeen = false;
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
  state.setProperty("editorWidth", editorWidth, nullptr); state.setProperty("words", words, nullptr);
  state.setProperty("brush", brush, nullptr); state.setProperty("blipSeen", blipSeen, nullptr);
  state.setProperty("midiMap", midiMapText(), nullptr);
  if (auto xml = state.createXml()) copyXmlToBinary(*xml, out);
}
void Processor::setStateInformation(const void *data, int size) {
  if (auto xml = getXmlFromBinary(data, size))
    if (xml->hasTagName(params.state.getType())) {
      auto state = juce::ValueTree::fromXml(*xml);
      editorWidth = state.getProperty("editorWidth", 0); words = state.getProperty("words", false);
      brush = juce::jlimit(1, 6, (int)state.getProperty("brush", 1)); blipSeen = state.getProperty("blipSeen", false);
      // sets saved before a control existed sound as they did
      for (auto [pid, was] : {std::pair<juce::String, float>{id::loops, 0.f}, {id::cross, 0.f}, {id::restless, 0.f}})
        if (!state.getChildWithProperty("id", pid).isValid()) { juce::ValueTree t("PARAM"); t.setProperty("id", pid, nullptr); t.setProperty("value", was, nullptr); state.appendChild(t, nullptr); }
      if (!setMidiMapText(state.getProperty("midiMap", "").toString())) setMidiLinks({});
      params.replaceState(state);
    }
}

juce::AudioProcessorEditor *Processor::createEditor() { return new Editor(*this); }
juce::AudioProcessor *JUCE_CALLTYPE createPluginFilter() { return new Processor(); }
