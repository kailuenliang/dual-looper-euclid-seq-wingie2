// The whole plugin without a host: sound, MIDI, tempo, saving, and screenshots.
//   plugin_test [folder for screenshots]
#include "../source/Processor.h"
#include "../source/Editor.h"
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
  set(*p, "sync", 0); run(*p, 0.1, true); CHECK(std::abs(p->bpmNow - 150.f) < 0.01f && !p->synced, "own tempo");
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

  // what comes out where
  for (int mode = 0; mode < 3; mode++) {
    auto o = make(); set(*o, "loops", 6 - 2); set(*o, "outputs", (float)mode); set(*o, "cross", 0.5f);
    for (auto &x : {"L", "R", "3", "4", "5", "6"}) set(*o, juce::String(x) + "delay", 4);
    run(*o, 4, true);
    const int want = mode == 0 ? 2 : mode == 1 ? 6 : 12;
    for (int c = 0; c < 16; c++) { const float v = b.getMagnitude(c, 0, 512); CHECK(c < want ? v > 1e-4f && v <= 1.3f : v == 0.f, "mode " << mode << " channel " << c << " " << v); }
    if (mode == 2) for (int c = 0; c < 12; c += 2) CHECK(std::abs(b.getSample(c, 100) - b.getSample(c + 1, 100)) < 1e-6f, "separate = the same on both sides");
  }
  { auto o = make(); auto lay = o->getBusesLayout(); for (int i = 1; i < 8; i++) lay.outputBuses.getReference(i) = juce::AudioChannelSet::disabled();
    CHECK(o->setBusesLayout(lay), "stereo only"); o->prepareToPlay(48000, 512); CHECK(o->extraOutputs == 0, ""); CHECK(run(*o, 2, true) > 0.5, "");
    // without extra outputs "separate" still lets every loop be heard: loop 3 alone reaches the main output
    set(*o, "loops", 3 - 2); set(*o, "outputs", 2); set(*o, "mix", 1); for (auto &x : {"L", "R"}) set(*o, juce::String(x) + "on", 0);
    run(*o, 6, true); CHECK(b.getMagnitude(0, 0, 512) + b.getMagnitude(1, 0, 512) > 0.01f, "loop 3 lost"); }

  // the matrix and both knobs reach the sound
  { auto sound = [&](int patch, float cross, float character) { auto o = make(); set(*o, "loops", 4 - 2); set(*o, "patch", (float)patch); set(*o, "cross", cross); set(*o, "character", character);
      at = 0; run(*o, 4, true); double e = 0; for (int i = 0; i < 512; i++) e += b.getSample(0, i) * (1 + i % 7); return e; };
    const double none = sound(rfp::OWN, 1, 1), again = sound(rfp::OWN, 1, 1), ring = sound(rfp::RING, 1, 1);
    CHECK(none == again, "same settings, same sound");
    CHECK(std::abs(none - ring) > 1e-3, "matrix"); CHECK(std::abs(ring - sound(rfp::RING, 0.2f, 1)) > 1e-3, "cross"); CHECK(std::abs(ring - sound(rfp::RING, 1, 0)) > 1e-3, "character");
    CHECK(std::abs(ring - sound(rfp::ALL, 1, 1)) > 1e-3, "patch"); }

  // a set saved with version 1 opens with two loops and no cross modulation
  { auto o = make(); juce::MemoryBlock old; juce::XmlElement x("RecursiveFeedback");
    auto *c = x.createNewChildElement("PARAM"); c->setAttribute("id", "Rnote"); c->setAttribute("value", 5);
    juce::AudioProcessor::copyXmlToBinary(x, old); set(*o, "loops", 8 - 2); set(*o, "cross", 1); o->setStateInformation(old.getData(), (int)old.getSize());
    CHECK(o->loops() == 2 && o->shownNote(1) == 5, o->loops() << " loops"); }

  // painting the matrix keeps the patch it started from
  { auto o = make(); set(*o, "loops", 4 - 2); Editor e(*o); auto *mv = [&] { for (auto *c : e.getChildren()) for (auto *d : c->getChildren()) if (auto *v = dynamic_cast<MatrixView *>(d)) return v; return (MatrixView *)nullptr; }();
    e.step(); mv->brush = rfp::FEED;
    const float cw = (mv->getWidth() - 21.f) / 4, ch = (mv->getHeight() - 17.f) / 4;
    auto click = [&](int f, int t) { const juce::Point<float> q(20 + cw * (t + 0.5f), 16 + ch * (f + 0.5f)); const auto now = juce::Time::getCurrentTime();
      juce::MouseEvent ev(juce::Desktop::getInstance().getMainMouseSource(), q, {}, 0, 0, 0, 0, 0, mv, mv, now, q, now, 1, false); mv->mouseDown(ev); mv->mouseUp(ev); };
    click(0, 2); auto x = o->matrix(); CHECK(x[0][2] == rfp::FEED && x[0][1] == rfp::AUTO && x[3][0] == rfp::AUTO, "paint");
    click(0, 2); x = o->matrix(); CHECK(x[0][2] == rfp::OFF && x[0][1] == rfp::AUTO, "again = off");
    click(1, 1); CHECK(o->matrix() == x, "itself"); }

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
    pad(1, 36); auto x = o->matrix(); CHECK(x[0][2] == rfp::AUTO && x[0][1] == rfp::AUTO, "pin in"); pad(1, 36); x = o->matrix(); CHECK(x[0][2] == rfp::OFF && x[0][1] == rfp::AUTO, "pin out");
    cc(1, 25, 100); CHECK(o->matrix()[1][0] == rfp::AUTO, "pin by cc"); cc(1, 25, 0); CHECK(o->matrix()[1][0] == rfp::OFF, "");
    x = o->matrix(); pad(1, 39); CHECK(o->matrix() == rfp::Matrix{}, "clear pins"); pad(1, 39); CHECK(o->matrix() == x, "and back");
    set(*o, "Rring", 0); set(*o, "Lring", 0); set(*o, "gain", 0.8f); set(*o, "mix", 1); run(*o, 4, true); run(*o, 1, false); const double before = run(*o, 0.1, false); pad(1, 38); run(*o, 0.4, false); const double after = run(*o, 0.1, false);
    CHECK(before > 0.05 && after < before * 0.1, "clear loops " << before << " " << after);
    const int r1 = o->meters(0).retunes; cc(1, 24, 127); cc(1, 24, 127); run(*o, 0.05, false); CHECK(o->meters(0).retunes == r1 + 1, "retune once, not while held");
    // saved with the set
    juce::MemoryBlock mb; o->getStateInformation(mb); auto q = make(); q->setStateInformation(mb.getData(), (int)mb.getSize()); CHECK(q->midiMapText() == o->midiMapText() && q->midiLinks().size() == 12, "saved with the set");
    // learning: nothing moves, the newest knob is taken
    Editor e(*o); auto &view = e.panelForTest().mapForTest(); e.panelForTest().mapMidi(true); e.step();
    auto click = [&](juce::Point<int> at) { const auto now = juce::Time::getCurrentTime(); juce::MouseEvent ev(juce::Desktop::getInstance().getMainMouseSource(), at.toFloat(), {}, 0, 0, 0, 0, 0, &view, &view, now, at.toFloat(), now, 1, false); CHECK(view.hitTest(at.x, at.y), "hit"); view.mouseDown(ev); };
    CHECK(!view.hitTest(100, 200), "discs stay clickable"); CHECK(!view.hitTest(500, 735), "so does the button");
    click({700, 140}); CHECK(view.picked == "cross", view.picked);
    const float was = val(*o, "cross"); cc(5, 7, 90); e.step(); CHECK(val(*o, "cross") == was, "learning moves nothing");
    auto has = [&](const juce::String &pid) { for (auto &l : o->midiLinks()) if (l.id == pid) return MapView::label(l) + "/" + juce::String(l.channel); return juce::String(); };
    CHECK(has("cross") == "cc 7/5", has("cross")); click({700, 140}); CHECK(view.picked.isEmpty(), "again: let go");
    cc(5, 7, 127); CHECK(val(*o, "cross") == 1.f, "works at once"); cc(1, 20, 0); CHECK(val(*o, "cross") == 1.f, "the old knob let go");
    const float cw = 320.f / 4; click({(int)(660 + 20 + cw * 3.5f), 260}); CHECK(view.picked == "pin14", view.picked); pad(1, 60); e.step(); CHECK(has("pin14") == "C3/1", has("pin14"));
    CHECK(o->matrix()[0][3] == rfp::OFF, "no pin while learning"); view.remove.onClick(); CHECK(has("pin14").isEmpty(), "remove");
    view.removeAll.onClick(); CHECK(!o->midiLinks().empty(), "asks first"); view.removeAll.onClick(); CHECK(o->midiLinks().empty(), "remove all");
    e.panelForTest().mapMidi(false); CHECK(!o->learning, "done"); cc(5, 7, 0); CHECK(val(*o, "cross") == 1.f, "unmapped"); }

  // mono in
  auto mono = make(); auto lay = mono->getBusesLayout(); lay.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
  CHECK(mono->setBusesLayout(lay), "mono in"); mono->prepareToPlay(48000, 512); run(*mono, 1, true);

  // loop that keeps itself going with the input closed
  auto s = make(); set(*s, "gain", 0.8f); run(*s, 8, true); set(*s, "Linput", 0); set(*s, "Rinput", 0);
  CHECK(run(*s, 20, false) > 0.5, "the loop should sustain");
  set(*s, "Lon", 0); set(*s, "Ron", 0); run(*s, 2, false); CHECK(run(*s, 2, false) < 1e-3, "off is silent");

  if (argc > 1) {
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]); dir.createDirectory();
    auto pick = [](Editor &e, int loop) { for (auto *c : e.getChildren()) { int n = 0; for (auto *d : c->getChildren()) if (auto *k = dynamic_cast<Disc *>(d)) if (n++ == loop) k->picked(); } };
    auto shot = [&](Processor &w, const juce::String &name, double scale, int pair = 0) {
      std::unique_ptr<juce::AudioProcessorEditor> ed(w.createEditor());
      ed->setSize((int)(Panel::W * scale), (int)(Panel::H * scale));
      auto *e = static_cast<Editor *>(ed.get());
      for (int i = 0; i < 20; i++) { run(w, 0.033, true); e->step(); }
      if (pair) pick(*e, pair * 2);
      const auto t0 = juce::Time::getMillisecondCounterHiRes();
      auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.f);
      const auto t2 = juce::Time::getMillisecondCounterHiRes();
      { Disc d(w, e->styleForTest(), 0); d.setSize(290, 290); const auto t1 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 20; i++) d.createComponentSnapshot(d.getLocalBounds(), true, 2.f);
        std::cout << name << " one disc " << (juce::Time::getMillisecondCounterHiRes() - t1) / 20 << " ms" << std::endl; }
      std::cout << name << " with one-off setup, drawn in " << t2 - t0 << " ms" << std::endl;
      auto f = dir.getChildFile(name + ".png"); f.deleteFile(); juce::FileOutputStream os(f); juce::PNGImageFormat().writeImageToStream(img, os);
    };
    { auto o = make(); set(*o, "loops", 4 - 2); o->setMidiMapText(fromBrowser);
      Editor e(*o); for (int i = 0; i < 20; i++) { run(*o, 0.033, true); e.step(); }
      e.panelForTest().mapMidi(true); e.step();
      auto img = e.createComponentSnapshot(e.getLocalBounds(), true, 2.f);
      auto f = dir.getChildFile("midi.png"); f.deleteFile(); juce::FileOutputStream os(f); juce::PNGImageFormat().writeImageToStream(img, os); }
    auto fresh = make(); shot(*fresh, "start", 1);
    auto v = make(); set(*v, "gain", 0.8f); set(*v, "cross", 0.6f); set(*v, "loops", 4 - 2); run(*v, 15, true); shot(*v, "four", 1);
    set(*v, "loops", 8 - 2); set(*v, "patch", 2); set(*v, "outputs", 2); set(*v, "character", 0.8f); run(*v, 12, true); shot(*v, "eight", 1);
    set(*v, "loops", 3 - 2); set(*v, "patch", 3); set(*v, "link12", 2); set(*v, "link23", 4); set(*v, "link31", 6); set(*v, "link13", 5); set(*v, "link21", 3); run(*v, 6, true); shot(*v, "three", 1, 1); shot(*v, "small", 0.6);
  }
  std::cout << ok << "/" << ok + bad << " checks passed" << std::endl;
  return bad ? 1 : 0;
}
