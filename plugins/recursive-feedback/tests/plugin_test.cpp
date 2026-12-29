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
  juce::AudioBuffer<float> b(2, 512); juce::MidiBuffer m; long at = 0;
  auto run = [&](Processor &q, double sec, bool sound) {
    double e = 0;
    for (int k = 0; k < (int)(sec * 48000 / 512); k++) {
      for (int i = 0; i < 512; i++, at++) {
        const double t = at / 48000.0, g = sound ? 0.4 * std::exp(-6 * std::fmod(t, 0.5)) : 0;
        b.setSample(0, i, (float)(g * std::sin(t * 2 * 3.14159 * 220))); b.setSample(1, i, (float)(g * std::sin(t * 2 * 3.14159 * 330)));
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
  CHECK(p->getParameters().size() <= 64, "Live only shows 64 by itself");
  std::cout << p->getParameters().size() << " parameters" << std::endl;

  // mono in
  auto mono = make(); auto lay = mono->getBusesLayout(); lay.inputBuses.getReference(0) = juce::AudioChannelSet::mono();
  CHECK(mono->setBusesLayout(lay), "mono in"); mono->prepareToPlay(48000, 512); run(*mono, 1, true);

  // loop that keeps itself going with the input closed
  auto s = make(); set(*s, "gain", 0.8f); run(*s, 8, true); set(*s, "Linput", 0); set(*s, "Rinput", 0);
  CHECK(run(*s, 20, false) > 0.5, "the loop should sustain");
  set(*s, "Lon", 0); set(*s, "Ron", 0); run(*s, 2, false); CHECK(run(*s, 2, false) < 1e-3, "off is silent");

  if (argc > 1) {
    const juce::File dir = juce::File::getCurrentWorkingDirectory().getChildFile(argv[1]); dir.createDirectory();
    auto shot = [&](Processor &w, const juce::String &name, double scale) {
      std::unique_ptr<juce::AudioProcessorEditor> ed(w.createEditor());
      ed->setSize((int)(Panel::W * scale), (int)(Panel::H * scale));
      auto *e = static_cast<Editor *>(ed.get());
      for (int i = 0; i < 20; i++) { run(w, 0.033, true); e->step(); }
      const auto t0 = juce::Time::getMillisecondCounterHiRes();
      auto img = ed->createComponentSnapshot(ed->getLocalBounds(), true, 2.f);
      const auto t2 = juce::Time::getMillisecondCounterHiRes();
      { Disc d(w, e->styleForTest(), 0); d.setSize(290, 290); const auto t1 = juce::Time::getMillisecondCounterHiRes();
        for (int i = 0; i < 20; i++) d.createComponentSnapshot(d.getLocalBounds(), true, 2.f);
        std::cout << name << " one disc " << (juce::Time::getMillisecondCounterHiRes() - t1) / 20 << " ms" << std::endl; }
      std::cout << name << " with one-off setup, drawn in " << t2 - t0 << " ms" << std::endl;
      auto f = dir.getChildFile(name + ".png"); f.deleteFile(); juce::FileOutputStream os(f); juce::PNGImageFormat().writeImageToStream(img, os);
    };
    auto fresh = make(); shot(*fresh, "start", 1);
    auto v = make(); set(*v, "gain", 0.8f); set(*v, "Rnote", 7); set(*v, "Rovertone", 3); set(*v, "Rdelay", 12); set(*v, "Roctave", 0); run(*v, 15, true); shot(*v, "playing", 1); shot(*v, "small", 0.6);
  }
  std::cout << ok << "/" << ok + bad << " checks passed" << std::endl;
  return bad ? 1 : 0;
}
