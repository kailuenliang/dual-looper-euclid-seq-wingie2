// The whole plugin without a host: sound, MIDI, tempo, saving, and screenshots.
//   plugin_test [folder for screenshots]
#include "../source/Processor.h"
#include "../source/Editor.h"
#include "../source/App.h"
#include <iostream>

static int ok = 0, bad = 0;
#define CHECK(c, msg) do { if (c) ok++; else { bad++; std::cout << "FAIL line " << __LINE__ << ": " #c "  " << msg << std::endl; } } while (0)

struct Head : juce::AudioPlayHead {
  double bpm = 120;
  juce::Optional<PositionInfo> getPosition() const override { PositionInfo i; i.setBpm(bpm); return i; }
};
static void set(Processor &p, const juce::String &n, float v) { auto *q = p.params.getParameter(n); q->setValueNotifyingHost(q->convertTo0to1(v)); }

int main(int argc, char **argv) {
  juce::ScopedJuceInitialiser_GUI gui;
  Head head;
  auto make = [&] { auto p = std::make_unique<Processor>(); p->setPlayHead(&head); p->setRateAndBufferSizeDetails(48000, 512); p->prepareToPlay(48000, 512); return p; };
  auto p = make();
  juce::AudioBuffer<float> b(16, 512); juce::MidiBuffer m; long at = 0;
  auto run = [&](Processor &q, double sec, bool sound) {
    double e = 0;
    for (int k = 0; k < (int)(sec * 48000 / 512); k++) {
      for (int i = 0; i < 512; i++, at++) {
        const double t = at / 48000.0, g = sound ? 0.4 * std::exp(-6 * std::fmod(t, 0.5)) : 0;
        b.setSample(0, i, (float)(g * std::sin(t * 2 * 3.14159 * 220))); b.setSample(1, i, (float)(g * std::sin(t * 2 * 3.14159 * 330)));
        for (int c = 2; c < 16; c++) b.setSample(c, i, 9.f);   // rubbish the host may leave there
      }
      q.processBlock(b, m); m.clear();
      e = 0.99 * e + b.getRMSLevel(0, 0, 512);
    }
    return e;
  };
  CHECK(p->getLatencySamples() > 0, "");
  CHECK(run(*p, 6, true) > 1, "no sound");
  CHECK(std::abs(p->bpmNow - 120.f) < 0.01f && p->synced, "tempo from host");
  CHECK(std::abs(p->meters(0).delaySeconds - 0.5f) < 0.001f, p->meters(0).delaySeconds);
  head.bpm = 90; run(*p, 0.1, true);
  CHECK(std::abs(p->meters(0).delaySeconds - 0.6667f) < 0.001f, p->meters(0).delaySeconds);
  set(*p, "sync", 0); run(*p, 0.1, true); CHECK(std::abs(p->bpmNow - 120.f) < 0.01f && !p->synced, "own tempo");
  set(*p, "sync", 1); head.bpm = 120;

  // MIDI: both sides, folding, split, and the parameter taking over again
  m.addEvent(juce::MidiMessage::noteOn(1, 67, 1.f), 100); run(*p, 0.02, false);
  CHECK(p->shownNote(0) == 7 && p->shownNote(1) == 7 && p->shownOctave(0) == 0, "note 67");
  m.addEvent(juce::MidiMessage::noteOn(1, 24, 1.f), 0); run(*p, 0.02, false);
  CHECK(p->shownNote(0) == 0 && p->shownOctave(0) == -1, "note 24 folds");
  CHECK(p->shownNote(7) == 0, "all loops");
  set(*p, "midi", 1);
  m.addEvent(juce::MidiMessage::noteOn(2, 74, 1.f), 0); run(*p, 0.02, false);
  CHECK(p->shownNote(1) == 2 && p->shownOctave(1) == 1 && p->shownNote(0) == 0, "split");
  set(*p, "Rnote", 9); CHECK(p->shownNote(1) == 9 && p->shownOctave(1) == 0, "parameter takes over");

  // retune / clear are rising edges
  const int r0 = p->meters(0).retunes; set(*p, "Lretune", 1); set(*p, "Lretune", 0); run(*p, 0.05, false);
  CHECK(p->meters(0).retunes > r0, "retune");

  // text entry
  auto *d = p->params.getParameter("Ldelay");
  for (auto [t, v] : {std::pair{"1.5 beats", 12}, {"3/8", 3}, {"1 3/8 beats", 11}, {"8", 64}, {"99", 64}})
    CHECK(juce::roundToInt(d->convertFrom0to1(d->getValueForText(t))) == v, t);
  for (int v = 1; v <= 64; v++) CHECK(juce::roundToInt(d->convertFrom0to1(d->getValueForText(d->getText(d->convertTo0to1((float)v), 50)))) == v, v);

  // saving and loading a Live set
  set(*p, "Ldelay", 13); set(*p, "Rovertone", 5); set(*p, "gain", 0.77f); set(*p, "Rcomp", 3);
  juce::MemoryBlock mem; p->getStateInformation(mem);
  auto q = make(); q->setStateInformation(mem.getData(), (int)mem.getSize());
  for (auto *a : p->getParameters()) {
    auto *x = dynamic_cast<juce::RangedAudioParameter *>(a); auto *y = q->params.getParameter(x->getParameterID());
    CHECK(std::abs(x->getValue() - y->getValue()) < 1e-4f, x->getParameterID());
  }
    std::cout << p->getParameters().size() << " parameters" << std::endl;

  // what comes out where: every loop and the Blippoo to any output, any pair, the mix or nowhere
  { auto quiet = [&](Processor &o, int loops) { set(o, "loops", (float)loops - 2); set(o, "restless", 0); set(o, "cross", 0); set(o, "mix", 1); for (int s = 0; s < 8; s++) set(o, id::of(s, "delay"), 4); };
    auto heard = [&](Processor &o) { std::array<float, 16> m{}; for (int k = 0; k < 40; k++) { run(o, 0.0107, true); for (int c = 0; c < 16; c++) m[(size_t)c] = std::max(m[(size_t)c], b.getMagnitude(c, 0, 512)); } return m; };
    auto only = [&](Processor &o, std::initializer_list<int> want, const char *what) { const auto m = heard(o); for (int c = 0; c < 16; c++) { const bool w = std::find(want.begin(), want.end(), c) != want.end(); CHECK(w ? m[(size_t)c] > 1e-3f && m[(size_t)c] <= 0.95f : m[(size_t)c] < 2e-5f, what << " channel " << c + 1 << " " << m[(size_t)c]); } };
    auto o = make(); quiet(*o, 6); run(*o, 4, true); only(*o, {0, 1}, "mix");
    o->routeAll(1); run(*o, 1, true); only(*o, {0, 1, 2, 3, 4, 5}, "one each");
    o->routeAll(2); run(*o, 1, true); only(*o, {0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11}, "pair each");
    for (int c = 0; c < 12; c += 2) CHECK(std::abs(b.getSample(c, 100) - b.getSample(c + 1, 100)) < 1e-6f, "a pair: the same on both sides");
    CHECK(o->routeOf(kBox) == route::both(6), "the Blippoo after them"); CHECK(o->channelsInUse() == 12, o->channelsInUse());
    for (int s = 0; s < 6; s++) set(*o, id::output(s), route::kOff); run(*o, 1, true); only(*o, {}, "nowhere");
    set(*o, "Lout", (float)route::single(15)); run(*o, .5, true); only(*o, {15}, "loop 1 on output 16"); CHECK(o->channelsInUse() == 16, "");
    set(*o, "Lout", (float)route::both(1)); set(*o, "6out", (float)route::single(6)); run(*o, .5, true); only(*o, {2, 3, 6}, "a pair and a single one");
    set(*o, "blipon", 1); set(*o, "blipout", (float)route::both(5)); run(*o, 1, true); only(*o, {2, 3, 6, 10, 11}, "the Blippoo on 11 + 12");
    set(*o, "blipout", (float)route::single(8)); run(*o, .5, true); only(*o, {2, 3, 6, 8}, "the Blippoo on output 9");
    set(*o, "blipout", 0); run(*o, .5, true); only(*o, {0, 1, 2, 3, 6}, "the Blippoo in the mix");
    set(*o, "blipon", 0); set(*o, "mix", .5f); run(*o, 2, true); { const auto m = heard(*o); CHECK(m[0] > .05f && m[1] > .05f, "the dry input stays on 1 + 2"); }
    for (int r = 0; r < route::kCount; r++) { auto *q = o->params.getParameter("Lout"); CHECK(juce::roundToInt(q->convertFrom0to1(q->getValueForText(q->getText(q->convertTo0to1((float)r), 50)))) == r, "name of " << r); } }
  { // eight loops and the Blippoo on one pair, as loud as they go: full scale is never passed, on no output
    auto o = make(); set(*o, "loops", 6); set(*o, "gain", 1); set(*o, "mix", 1); set(*o, "blipon", 1); set(*o, "bliplevel", 1); set(*o, "blipgate", 1); for (int s = 0; s < kNodes; s++) set(*o, id::output(s), (float)route::both(3));
    float most = 0; for (int k = 0; k < 600; k++) { run(*o, .0107, true); for (int c = 0; c < 16; c++) most = std::max(most, b.getMagnitude(c, 0, 512)); } CHECK(most > .5f && most < .95f, most); }
  { // moving a loop to another output makes no click
    auto o = make(); set(*o, "loops", 0); set(*o, "mix", 1); set(*o, "restless", 0); run(*o, 6, true); float last = 0, jump = 0, usual = 0;
    for (int k = 0; k < 60; k++) { set(*o, "Lout", (float)(k % 10 == 0 ? route::single(4) : k % 10 == 5 ? route::kMix : o->routeOf(0))); run(*o, .0107, true); for (int i = 0; i < 512; i++) { const float x = b.getSample(4, i), d = std::abs(x - last); if (i == 0) jump = std::max(jump, d); usual = std::max(usual, std::abs(x)); last = x; } }
    CHECK(usual > .01f && jump < .35f * usual, jump << " of " << usual); }
  { // Live switches a pair on only when a track listens to it: until then the loop stays in the mix
    auto o = make(); auto lay = o->getBusesLayout(); for (int i = 1; i < 8; i++) lay.outputBuses.getReference(i) = juce::AudioChannelSet::disabled();
    CHECK(o->setBusesLayout(lay), "stereo only"); o->prepareToPlay(48000, 512); CHECK(run(*o, 2, true) > 0.5, "");
    set(*o, "mix", 1); o->routeAll(2); for (auto &x : {"L", "R", "4"}) set(*o, juce::String(x) + "on", 0);
    run(*o, 6, true); CHECK(b.getMagnitude(0, 0, 512) + b.getMagnitude(1, 0, 512) > 0.01f, "loop 3 lost"); CHECK(o->routeOf(2) == route::both(2) && o->routeNow(2) == route::kMix, "");
    o->deviceChannels = 6; run(*o, .1, true); CHECK(o->routeNow(2) == route::both(2), "a card with six outputs"); o->deviceChannels = 5; run(*o, .1, true); CHECK(o->routeNow(2) == route::kMix, "and with five"); }

  // the matrix and both knobs reach the sound
  { auto sound = [&](int patch, float cross, float character) { auto o = make(); set(*o, "loops", 4 - 2); set(*o, "restless", 0); set(*o, "patch", (float)patch); set(*o, "cross", cross); set(*o, "character", character);
      at = 0; run(*o, 4, true); double e = 0; for (int i = 0; i < 512; i++) e += b.getSample(0, i) * (1 + i % 7); return e; };
    const double none = sound(rfp::OWN, 1, 1), again = sound(rfp::OWN, 1, 1), ring = sound(rfp::RING, 1, 1);
    CHECK(none == again, "same settings, same sound");
    CHECK(std::abs(none - ring) > 1e-3, "matrix"); CHECK(std::abs(ring - sound(rfp::RING, 0.2f, 1)) > 1e-3, "cross"); CHECK(std::abs(ring - sound(rfp::RING, 1, 0)) > 1e-3, "character");
    CHECK(std::abs(ring - sound(rfp::ALL, 1, 1)) > 1e-3, "patch"); }

  // a set saved with version 1 opens with two loops and no cross modulation
  { auto o = make(); juce::MemoryBlock old; juce::XmlElement x("RecursiveFeedback");
    auto *c = x.createNewChildElement("PARAM"); c->setAttribute("id", "Rnote"); c->setAttribute("value", 5);
    juce::AudioProcessor::copyXmlToBinary(x, old); set(*o, "loops", 8 - 2); set(*o, "cross", 1); o->setStateInformation(old.getData(), (int)old.getSize());
    CHECK(o->loops() == 2 && o->shownNote(1) == 5 && o->get("cross") == 0 && o->get("restless") == 0, o->loops() << " loops"); }

  // the pin board, with the mouse
  auto mouse = [](juce::Component &c, juce::Point<float> from, juce::Point<float> to) { const auto now = juce::Time::getCurrentTime(); auto src = juce::Desktop::getInstance().getMainMouseSource();
    auto ev = [&](juce::Point<float> q, bool moved) { return juce::MouseEvent(src, q, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &c, &c, now, from, now, 1, moved); };
    c.mouseMove(ev(from, false)); c.mouseDown(ev(from, false)); if (to != from) c.mouseDrag(ev(to, true)); c.mouseUp(ev(to, to != from)); };
  auto child = [](Panel &q, auto *type, int nr = 0) { using T = std::remove_pointer_t<decltype(type)>; for (auto *c : q.getChildren()) if (auto *t = dynamic_cast<T *>(c)) if (nr-- == 0) return t; return (T *)nullptr; };
  auto kind = [](Processor &o, int a, int c) { return o.pin(a, c).kind; };
  { auto o = make(); set(*o, "loops", 4 - 2); Editor e(*o); auto &panel = e.panel(); auto *bd = child(panel, (Board *)nullptr); o->brush = rfp::FEED;
    auto click = [&](int f, int t) { const auto q = bd->cell(f, t).getCentre(); mouse(*bd, q, q); };
    click(0, 2); CHECK(kind(*o, 0, 2) == rfp::FEED && kind(*o, 0, 1) == rfp::AUTO && kind(*o, 3, 0) == rfp::AUTO, "a pin keeps the patch it started from");
    click(0, 2); CHECK(kind(*o, 0, 2) == rfp::OFF && kind(*o, 0, 1) == rfp::AUTO, "a click pulls it out");
    click(0, 2); { const auto q = bd->cell(0, 2).getCentre(); mouse(*bd, q, q.translated(0, 60)); } CHECK(std::abs(o->pin(0, 2).amount - .5f) < .01f, "dragged down: " << o->pin(0, 2).amount);
    run(*o, .05, true); CHECK(o->pinNow(0, 2).kind == rfp::FEED, "");
    click(1, 1); CHECK(kind(*o, 1, 1) == rfp::OFF, "itself");
    set(*o, "blipon", 1); e.step(); CHECK(bd->size() == 5, ""); click(kBox, 0); click(1, kBox); CHECK(kind(*o, kBox, 0) == rfp::FEED && kind(*o, 1, kBox) == rfp::FEED, "pins of the Blippoo");
    set(*o, "blippins", 1); run(*o, 2, true); bool moved = false; for (int k = 0; k < 50; k++) { run(*o, .1, true); for (int x = 0; x < 4; x++) for (int y = 0; y < 4; y++) moved = moved || o->pinNow(x, y).kind != kind(*o, x, y); } CHECK(moved, "the rungler moves pins"); set(*o, "blippins", 0);
    const auto text = o->settingsText(); o->clearPins(); CHECK(kind(*o, 0, 2) == rfp::OFF && kind(*o, kBox, 0) == rfp::OFF, "clear"); o->clearPins(); CHECK(kind(*o, 0, 2) == rfp::FEED && kind(*o, kBox, 0) == rfp::FEED && std::abs(o->pin(0, 2).amount - .5f) < .01f, "and back"); CHECK(o->settingsText() == text, "all of it");
    // the outputs, with the mouse
    panel.showRoutes(true); auto *rt = child(panel, (Routes *)nullptr); CHECK(rt->isVisible() && !bd->isVisible() && rt->rows() == 5 && rt->pairs() == 8, "");
    auto hole = [&](int r, int c) { const auto q = rt->hole(r, c); mouse(*rt, q, q); };
    hole(2, 4); CHECK(o->routeOf(2) == route::single(4), route::name(o->routeOf(2))); hole(2, 5); CHECK(o->routeOf(2) == route::both(2), "both holes"); hole(2, 4); CHECK(o->routeOf(2) == route::single(5), "one out again"); hole(2, 5); CHECK(o->routeOf(2) == route::kOff, "none"); hole(2, 15); CHECK(o->routeOf(2) == route::single(15), ""); hole(2, -1); CHECK(o->routeOf(2) == route::kMix, "mix");
    hole(4, 7); CHECK(o->routeOf(kBox) == route::single(7), "row b is the Blippoo"); panel.openBlip(); auto *strip = child(panel, (Routes *)nullptr, 1); CHECK(strip->isVisible(), ""); { const auto q = strip->hole(0, 6); mouse(*strip, q, q); } CHECK(o->routeOf(kBox) == route::both(3), "its own strip");
    o->deviceChannels = 2; e.step(); CHECK(rt->pairs() == 1, "a stereo card");
    // words, loops, the open loop's controls
    panel.showRoutes(false); panel.openLoop(1); e.step(); panel.showWords(true); CHECK(panel.getHeight() == Panel::HWords && std::abs((float)e.getHeight() / e.getWidth() - 966.f / 1040.f) < .01f, "the window grows"); panel.showWords(false); CHECK(panel.getHeight() == Panel::H, ""); }
  { // settings from the browser version
    const juce::String page = R"({"mix":0.61,"gain":0.7,"feed":0.5,"mono":false,"bpm":97,"loops":5,"cross":0.8,"character":0.9,"restless":0.2,"fade":true,"patch":3,"outputs":1,"links":[[0,0,3],[6]],"amount":[[1,1,0.25],[0.5]],
      "side":[{"on":true,"input":false,"note":4,"octave":-1,"delay":13,"ring":0.1,"reverb":0.9,"comp":3,"overtone":7,"glide":2}],"blip":{"on":true,"rate1":0.3,"lock":0.9,"gate":0.4,"root":0.545454,"scale":9,"own":1,"to":[2],"toAmount":[0.3],"from":[0,4],"fromAmount":[1,0.6]},"tune":{"fm":5}})";
    auto o = make(); CHECK(!o->setSettingsText("hello") && !o->setSettingsText("{}") && !o->setSettingsText(""), "not settings"); CHECK(o->setSettingsText(page), "");
    auto near = [&](const juce::String &n, float v) { CHECK(std::abs(o->get(n) - v) < 2e-3f, n << " " << o->get(n)); };
    near("mix", .61f); near("mono", 0); near("bpm", 97); CHECK(o->loops() == 5, ""); near("fade", 1); near("restless", .2f); near("Lnote", 4); near("Loctave", 0); near("Ldelay", 13); near("Linput", 0); near("Lcomp", 3); near("Lovertone", 7); near("Lglide", 2);
    CHECK(o->pin(0, 2).kind == rfp::PITCH && std::abs(o->pin(0, 2).amount - .25f) < 1e-3f && o->pin(1, 0).kind == rfp::FEED && kind(*o, kBox, 0) == rfp::TONE && kind(*o, 1, kBox) == rfp::LEVEL && std::abs(o->pin(1, kBox).amount - .6f) < 1e-3f, "pins");
    near("bliprate1", .3f); near("blipgate", .4f); near("bliproot", 6); near("blipscale", 9); near("tune.fm", 5); near("blipchaos", .5f); CHECK(o->routeOf(3) == route::single(3) && o->routeOf(kBox) == route::both(3), "outputs");
    set(*o, "5out", (float)route::kOff); const auto t = o->settingsText(); auto q = make(); CHECK(q->setSettingsText(t) && q->settingsText() == t, "there and back"); q->startOver(); CHECK(q->loops() == 4 && q->get("blipon") == 0, "start over"); }
  { // the plugin sounds like the engine with the same settings, only later
    auto o = make(); o->setPlayHead(nullptr); o->setRateAndBufferSizeDetails(44100, 512); o->prepareToPlay(44100, 512); set(*o, "blipon", 1); set(*o, "gain", .5f); set(*o, "blipout", (float)route::both(4)); set(*o, "link91", 6);
    auto e = std::make_unique<rfp::Engine>(); auto &v = e->set; v.loops = 4; v.cross = .4f; v.restless = .4f; v.bpm = 120; v.gain = .5f; rfp::fillPatch(v.matrix, rfp::RING, 4); v.blip.on = true; v.dryApart = true; v.fromBlip[0] = 6;
    static const int st[] = {8, 8, 6, 10}, nt[] = {0, 0, 7, 0}, oc[] = {0, 0, 0, -1}; for (int s = 0; s < 4; s++) { v.side[s].delaySteps = st[s]; v.side[s].note = nt[s]; v.side[s].octave = oc[s]; }
    e->prepare(44100, true); const int late = rfp::Limiter::kAhead; std::vector<float> want[4], got[4]; std::vector<std::vector<float>> ch(12, std::vector<float>(512)); float *pt[12]; for (int c = 0; c < 12; c++) pt[c] = ch[(size_t)c].data();
    for (int k = 0; k < 400; k++) { std::vector<float> l(512), r(512); for (int i = 0; i < 512; i++) { l[(size_t)i] = k < 200 ? .2f * std::sin((float)(k * 512 + i) * .03f) : 0.f; r[(size_t)i] = .5f * l[(size_t)i]; b.setSample(0, i, l[(size_t)i]); b.setSample(1, i, r[(size_t)i]); }
      e->process(l.data(), r.data(), pt, 512); o->processBlock(b, m); int j = 0; for (int c : {0, 1, 10, 11}) { want[j].insert(want[j].end(), ch[(size_t)c].begin(), ch[(size_t)c].end()); j++; } j = 0; for (int c : {0, 1, 8, 9}) { got[j].insert(got[j].end(), b.getReadPointer(c), b.getReadPointer(c) + 512); j++; } }
    double err = 0, size = 0; for (int c = 0; c < 4; c++) for (size_t i = 2048; i + (size_t)late < got[c].size(); i++) if (std::abs(want[c][i]) < .9f) { err = std::max(err, (double)std::abs(got[c][i + (size_t)late] - want[c][i])); size = std::max(size, (double)std::abs(want[c][i])); }
    CHECK(size > .2 && err < 2e-3, "differs by " << err << " of " << size); }

  // ---- MIDI mapping
  const juce::String fromBrowser = R"({"type":"recursive-feedback-midi","version":1,"map":[
    {"id":"cross","kind":"cc","channel":1,"number":20},{"id":"patch","kind":"cc","channel":3,"number":30},{"id":"pin13","kind":"note","channel":1,"number":36},
    {"id":"Rring","kind":"cc","channel":1,"number":22},{"id":"Rinput","kind":"note","channel":10,"number":37},{"id":"clearloops","kind":"note","channel":1,"number":38},
    {"id":"clearpins","kind":"note","channel":1,"number":39},{"id":"loops","kind":"cc","channel":1,"number":23},{"id":"play","kind":"note","channel":1,"number":40},
    {"id":"Lretune","kind":"cc","channel":1,"number":24},{"id":"Lglide","kind":"note","channel":1,"number":41},{"id":"pin21","kind":"cc","channel":1,"number":25},
    {"id":"cross","kind":"cc","channel":1,"number":99},{"id":"mix","kind":"cc","channel":17,"number":1},{"id":"gain","kind":"wheel","channel":1,"number":1}]})";
  { auto o = make(); set(*o, "loops", 4 - 2);
    auto val = [&](Processor &q, const juce::String &n) { auto *x = q.params.getParameter(n); return x->convertFrom0to1(x->getValue()); };
    auto cc = [&](int ch, int nr, int v) { m.addEvent(juce::MidiMessage::controllerEvent(ch, nr, v), 0); run(*o, 0.02, false); o->applyMidi(); };
    auto pad = [&](int ch, int nr) { m.addEvent(juce::MidiMessage::noteOn(ch, nr, 0.7f), 0); m.addEvent(juce::MidiMessage::noteOff(ch, nr), 100); run(*o, 0.02, false); o->applyMidi(); };
    CHECK(!o->setMidiMapText("{}") && !o->setMidiMapText("nonsense") && !o->setMidiMapText(""), "not a mapping");
    CHECK(o->setMidiMapText(fromBrowser), "the browser's file"); CHECK(o->midiLinks().size() == 12, o->midiLinks().size() << " links");
    cc(1, 20, 127); CHECK(val(*o, "cross") == 1.f, "cc to a knob"); cc(1, 20, 0); CHECK(val(*o, "cross") == 0.f, "");
    cc(2, 20, 127); cc(1, 99, 127); CHECK(val(*o, "cross") == 0.f, "other channel, second entry");
    cc(3, 30, 127); CHECK(val(*o, "patch") == 3.f, val(*o, "patch")); cc(3, 30, 0); CHECK(val(*o, "patch") == 0.f, "");
    cc(1, 23, 127); CHECK(o->loops() == 8, ""); cc(1, 23, 42); CHECK(o->loops() == 4, o->loops());
    cc(1, 22, 127); CHECK(val(*o, "Rring") == 1.f && val(*o, "Lring") == 0.5f, "only loop 2");
    pad(10, 37); CHECK(val(*o, "Rinput") == 0.f, "pad switches off"); pad(10, 37); CHECK(val(*o, "Rinput") == 1.f, "and on");
    pad(1, 41); CHECK(val(*o, "Lglide") == 2.f, ""); pad(1, 41); CHECK(val(*o, "Lglide") == 0.f, "steps round");
    CHECK(o->shownNote(0) == 0, "a mapped pad leaves the carrier alone"); pad(1, 67); CHECK(o->shownNote(0) == 7, "other notes still play it"); pad(1, 40); CHECK(o->shownNote(0) == 7, "browser-only control");
    pad(1, 36); CHECK(kind(*o, 0, 2) == rfp::AUTO && kind(*o, 0, 1) == rfp::AUTO, "pin in"); pad(1, 36); CHECK(kind(*o, 0, 2) == rfp::OFF && kind(*o, 0, 1) == rfp::AUTO, "pin out");
    cc(1, 25, 100); CHECK(kind(*o, 1, 0) == rfp::AUTO && std::abs(o->pin(1, 0).amount - 100 / 127.f) < 1e-3f, "pin by cc, with its strength"); cc(1, 25, 0); CHECK(kind(*o, 1, 0) == rfp::OFF, "");
    pad(1, 39); CHECK(kind(*o, 0, 1) == rfp::OFF, "clear pins"); pad(1, 39); CHECK(kind(*o, 0, 1) == rfp::AUTO, "and back");
    set(*o, "restless", 0); set(*o, "Rring", 0); set(*o, "Lring", 0); set(*o, "gain", 0.8f); set(*o, "mix", 1); run(*o, 4, true); run(*o, 1, false); const double before = run(*o, 0.1, false); pad(1, 38); run(*o, 0.4, false); const double after = run(*o, 0.1, false);
    CHECK(before > 0.05 && after < before * 0.1, "clear loops " << before << " " << after);
    const int r1 = o->meters(0).retunes; cc(1, 24, 127); cc(1, 24, 127); run(*o, 0.05, false); CHECK(o->meters(0).retunes == r1 + 1, "retune once, not while held");
    // saved with the set
    juce::MemoryBlock mb; o->getStateInformation(mb); auto q = make(); q->setStateInformation(mb.getData(), (int)mb.getSize()); CHECK(q->midiMapText() == o->midiMapText() && q->midiLinks().size() == 12, "saved with the set");
    // learning: nothing moves, the newest knob is taken
    Editor e(*o); auto &panel = e.panel(); auto &view = panel.map; panel.mapMidi(true); e.step();
    auto click = [&](juce::Point<int> q) { const auto now = juce::Time::getCurrentTime(); juce::MouseEvent ev(juce::Desktop::getInstance().getMainMouseSource(), q.toFloat(), {}, 0, 0, 0, 0, 0, &view, &view, now, q.toFloat(), now, 1, false); CHECK(view.hitTest(q.x, q.y), "hit"); view.mouseDown(ev); };
    CHECK(!view.hitTest(200, 200), "loops stay clickable"); CHECK(!view.hitTest(877, 593) && !view.hitTest(983, 593), "so do the buttons");
    click({728, 502}); CHECK(view.picked == "cross", view.picked);
    const float was = val(*o, "cross"); cc(5, 7, 90); e.step(); CHECK(val(*o, "cross") == was, "learning moves nothing");
    auto has = [&](const juce::String &pid) { for (auto &l : o->midiLinks()) if (l.id == pid) return MapView::label(l) + "/" + juce::String(l.channel); return juce::String(); };
    CHECK(has("cross") == "cc 7/5", has("cross")); click({728, 502}); CHECK(view.picked.isEmpty(), "again: let go"); panel.mapMidi(false);
    cc(5, 7, 127); CHECK(val(*o, "cross") == 1.f, "the new knob"); cc(1, 20, 0); CHECK(val(*o, "cross") == 1.f, "the old knob let go"); panel.mapMidi(true);
    click({700 + 262, 40 + 37}); CHECK(view.picked == "pin14", view.picked); pad(1, 60); e.step(); CHECK(has("pin14") == "C3/1", has("pin14"));
    CHECK(kind(*o, 0, 3) == rfp::OFF, "no pin while learning"); view.remove.onClick(); CHECK(has("pin14").isEmpty(), "remove");
    panel.showRoutes(true); click({850, 40 + 110}); CHECK(view.picked == "Rout", view.picked); cc(1, 70, 1); e.step(); panel.mapMidi(false); cc(1, 70, 127); CHECK(o->routeOf(1) == route::kOff, "an output by MIDI"); cc(1, 70, 0); CHECK(o->routeOf(1) == route::kMix, ""); panel.showRoutes(false);
    panel.openLoop(2); panel.mapMidi(true); click({600, 684}); CHECK(view.picked == "3ring", view.picked); panel.openBlip(); click({68, 668}); CHECK(view.picked == "bliprate1", view.picked);
    view.removeAll.onClick(); CHECK(!o->midiLinks().empty(), "asks first"); view.removeAll.onClick(); CHECK(o->midiLinks().empty(), "remove all");
    panel.mapMidi(false); CHECK(!o->learning, "done"); const float then = val(*o, "cross"); cc(5, 7, 0); CHECK(val(*o, "cross") == then, "unmapped"); }

  { // the standalone app, with a make-believe audio card of eight outputs
    Processor q; Player app(q, nullptr); app.folder = juce::File::createTempFile("takes"); const juce::AudioIODeviceCallbackContext ctx{};
    juce::AudioBuffer<float> in(2, 480), out(8, 480); in.clear(); std::array<float, 8> top{};
    auto go = [&](double sec) { top.fill(0); for (int k = 0; k < (int)(sec * 100); k++) { for (int c = 0; c < 8; c++) for (int i = 0; i < 480; i++) out.setSample(c, i, 5.f); app.audioDeviceIOCallbackWithContext(in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 8, 480, ctx); for (int c = 0; c < 8; c++) top[(size_t)c] = std::max(top[(size_t)c], out.getMagnitude(c, 0, 480)); } };
    app.prepare(48000, 480, 8); go(.2); CHECK(top[0] == 0 && top[7] == 0, "silent until play");
    app.play(true); go(4); CHECK(top[0] > .05f && top[1] > .05f && top[2] == 0, "the test sound"); CHECK(app.level(-1) > 0 && app.level(0) > 0, "meters");
    set(q, "mix", 1); set(q, "loops", 4); set(q, "blipon", 1); q.routeAll(1); CHECK(q.routeOf(5) == route::single(5) && q.routeOf(kBox) == route::both(3), "six loops and the Blippoo on eight outputs"); go(5); for (int c = 0; c < 8; c++) CHECK(top[(size_t)c] > 1e-3f && top[(size_t)c] < .95f, "output " << c + 1 << " " << top[(size_t)c]);
    app.record(); CHECK(app.recording(), app.say()); go(1); app.record(); CHECK(!app.recording(), "");
    { juce::AudioFormatManager f; f.registerBasicFormats(); std::unique_ptr<juce::AudioFormatReader> r(f.createReaderFor(app.lastTake)); CHECK(r && r->numChannels == 8 && r->lengthInSamples == 48000, app.say()); if (r) { juce::AudioBuffer<float> x(8, 4800); r->read(&x, 0, 4800, 20000, true, true); for (int c = 0; c < 8; c++) CHECK(x.getMagnitude(c, 0, 4800) > 1e-4f, "take " << c); } }
    app.openFile(app.lastTake); CHECK(app.source() == app.lastTake.getFileName(), app.source()); juce::Thread::sleep(200); go(.1); app.openFile(juce::File("/nothing.wav")); CHECK(app.say().contains("Can't"), app.say());
    app.choose(Player::INPUT); for (int i = 0; i < 480; i++) in.setSample(0, i, .3f); go(1); CHECK(app.level(-1) > .25f, "audio input");
    app.play(false); go(.1); go(.1); CHECK(top[0] == 0, "stopped"); app.prepare(44100, 256, 2); app.play(true); app.choose(Player::TEST); go(.2); go(2); CHECK(top[0] > .02f && top[2] == 0, "a stereo card: everything in the mix, nothing lost"); CHECK(q.routeNow(5) == route::kMix, "");
    { Editor e(q); e.panel().showWords(true); e.step(); CHECK(e.isInterestedInFileDrag({}), ""); } app.folder.deleteRecursively(); }

  // mono in
  auto mono = make(); auto lay = mono->getBusesLayout(); lay.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
  CHECK(mono->setBusesLayout(lay), "mono in"); mono->prepareToPlay(48000, 512); run(*mono, 1, true);

  // loop that keeps itself going with the input closed
  auto s = make(); set(*s, "loops", 0); set(*s, "restless", 0); set(*s, "gain", 0.8f); run(*s, 8, true); set(*s, "Linput", 0); set(*s, "Rinput", 0);
  CHECK(run(*s, 20, false) > 0.5, "the loop should sustain");
  set(*s, "Lon", 0); set(*s, "Ron", 0); run(*s, 2, false); CHECK(run(*s, 2, false) < 1e-3, "off is silent");

  if (argc > 1) {
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]); dir.createDirectory();
    auto save = [&](Editor &e, const juce::String &name) { e.step(); const auto t0 = juce::Time::getMillisecondCounterHiRes(); auto img = e.createComponentSnapshot(e.getLocalBounds(), true, 2.f); std::cout << name << " drawn in " << juce::Time::getMillisecondCounterHiRes() - t0 << " ms" << std::endl;
      auto f = dir.getChildFile(name + ".png"); f.deleteFile(); juce::FileOutputStream os(f); juce::PNGImageFormat().writeImageToStream(img, os); };
    auto v = make(); Player *none = nullptr; juce::ignoreUnused(none); run(*v, 12, true);
    { Editor e(*v); save(e, "start"); e.panel().openLoop(1); e.panel().showWords(true); save(e, "words"); e.panel().openBlip(); set(*v, "blipscale", 4); set(*v, "link91", 1); set(*v, "link39", 1); set(*v, "blippins", .5f); run(*v, 3, true); save(e, "blippoo");
      v->routeAll(1); set(*v, "3out", (float)route::both(3)); set(*v, "4out", (float)route::kOff); e.panel().showRoutes(true); save(e, "outputs"); e.panel().showWords(false); e.panel().openBlip(); save(e, "outputs-plain"); e.panel().showRoutes(false); set(*v, "loops", 6); set(*v, "patch", 2); set(*v, "blipon", 0); run(*v, 6, true); save(e, "eight");
      v->setMidiMapText(fromBrowser); e.panel().openLoop(0); e.panel().mapMidi(true); save(e, "midi"); }
    { Processor q; Player app(q, nullptr); app.prepare(48000, 512, 8); app.play(true); set(q, "blipon", 1); juce::AudioBuffer<float> in(2, 512), out(8, 512); in.clear(); for (int k = 0; k < 900; k++) app.audioDeviceIOCallbackWithContext(in.getArrayOfReadPointers(), 2, out.getArrayOfWritePointers(), 8, 512, {}); q.routeAll(1);
      Editor e(q); e.panel().showRoutes(true); e.panel().openBlip(); e.panel().showWords(true); save(e, "app"); }
  }
  std::cout << ok << "/" << ok + bad << " checks passed" << std::endl;
  return bad ? 1 : 0;
}
