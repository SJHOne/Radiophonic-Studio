#include "Rack.h"
#include <iostream>

/** Usage: rack_tests check|session|project|effect app.exe synth.vst3 effect.vst3
           rack_tests real app.exe plugin.vst3 [its.wav] tries a real instrument, start to finish */
static int failures = 0;
static void check (bool ok, const juce::String& what, double got = 0, double want = 0)
{
    std::cout << (ok ? "ok    " : "FAIL  ") << what << "  (got " << got << ", want " << want << ")\n" << std::flush;
    if (! ok) ++failures;
}
static void near (double got, double want, double tol, const juce::String& what) { check (std::abs (got - want) <= tol, what, got, want); }
static juce::File app, synth, effect;

struct Room
{
    Studio studio; Rack rack { studio };
    double sr = 48000; int block = 256; int64_t clock = 0;
    std::vector<float> heard;
    std::function<float (int64_t)> microphone;
    double busiest = 0, total = 0; int blocks = 0;
    Room() { rack.checker = app; start (48000, 256); studio.master = 1; }
    void start (double rate, int n) { sr = rate; block = n; rack.prepare (sr, block); }
    void run (double seconds)
    {
        std::vector<float> in ((size_t) block), l ((size_t) block), r ((size_t) block);
        for (int i = 0; i < (int) (seconds * sr / block); ++i)
        {
            for (auto& x : in) x = microphone ? microphone (clock++) : 0.0f;
            const float* ip[] = { in.data() }; float* op[] = { l.data(), r.data() };
            const auto t = juce::Time::getMillisecondCounterHiRes();
            rack.process (ip, 1, op, 2, block);
            const auto took = juce::Time::getMillisecondCounterHiRes() - t; busiest = juce::jmax (busiest, took); total += took; ++blocks;
            heard.insert (heard.end(), l.begin(), l.end());
            if (i % 4 == 0) { studio.tick(); rack.tick(); }
        }
        studio.tick();
    }
    std::vector<float> listen (double seconds) { heard.clear(); run (seconds); return heard; }
    void settle() { for (int i = 0; i < 40; ++i) run (0.02); }
    void midi (juce::MidiMessage m) { m.setTimeStamp (juce::Time::getMillisecondCounterHiRes() * 0.001); rack.midiIn (m); run (0.02); }
    bool load (int n, const juce::File& f, juce::String& text)
    {
        int state = 0;
        rack.load (n, f, [&] (bool ok, juce::String t) { state = ok ? 1 : 2; text = t; });
        for (int i = 0; i < 9000 && state == 0; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (10);
        return state == 1;
    }
};
static double rms (const std::vector<float>& x) { double s = 0; for (float v : x) s += (double) v * v; return std::sqrt (s / (double) juce::jmax<size_t> (1, x.size())); }
static double pitch (const std::vector<float>& x, double sr) { int n = 0; size_t a = 0, b = 0; for (size_t i = 1; i < x.size(); ++i) if (x[i - 1] < 0 && x[i] >= 0) { if (n++ == 0) a = i; b = i; } return n < 2 ? 0 : (n - 1) * sr / (double) (b - a); }
static juce::File scratch (const char* n) { return juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile (n, ""); }
static void clean (Studio& s) { s.tapeSound = false; }

/** A plugin that misbehaves must be refused, and the app must carry on. */
static void checking()
{
    Room r; juce::String text;
    juce::Process::setPriority (juce::Process::NormalPriority);
    const auto mood = [] (const char* m) { _putenv_s ("RS_TEST_PLUGIN", m); };
    mood ("crash"); { const bool ok = r.load (0, synth, text); check (! ok && text.contains ("crashed"), "crashing plugin is refused: " + text); }
    r.rack.patience = 3;
    mood ("hang");  { const bool ok = r.load (0, synth, text); check (! ok && text.contains ("too long"), "hanging plugin is refused: " + text); }
    r.rack.patience = 60;
    mood ("");
    const auto junk = scratch ("junk").withFileExtension ("vst3"); junk.replaceWithText ("not a plugin");
    { const bool ok = r.load (0, junk, text); check (! ok, "a file that is no plugin is refused: " + text); } junk.deleteFile();
    check (r.rack.known.empty() && ! r.rack.isLoaded (0) && ! r.rack.isBusy (0), "nothing was loaded or remembered");
    { const bool ok = r.load (0, synth, text); check (ok && r.rack.isInstrument (0) && ! r.rack.takesAudio (0), "a good one loads: " + text); }
    check (r.rack.known.size() == 1, "and is remembered");
    const auto x = r.rack.knownToXml(); Room q; q.rack.knownFromXml (*x); q.rack.checker = juce::File();
    { const bool ok = q.load (1, synth, text); check (ok, "remembered plugins load without a second check: " + text); }
    {   // The headings in the menu.
        const auto top = juce::File::createTempFile ("groups"); const auto vst3 = top.getChildFile ("VST3");
        const auto put = [&] (const char* path, const char* maker) { auto f = vst3.getChildFile (path); f.getChildFile ("Contents/Resources").createDirectory(); if (maker != nullptr) f.getChildFile ("Contents/Resources/moduleinfo.json").replaceWithText (juce::String ("{\n  \"Factory Info\": {\n    \"Vendor\": \"") + maker + "\",\n"); return Rack::groupOf (f); };
        check (put ("Sting Machine.vst3", "Radiophonic Instruments") == "Radiophonic Instruments", "our own family is listed together"); check (put ("Else/Reed.vst3", "Radiophonic Instruments") == "Radiophonic Instruments", "wherever it is");
        check (put ("Loose.vst3", "Someone") == "" && put ("Old.vst3", nullptr) == "", "others with no folder have no heading"); check (put ("Maker/Thing.vst3", "Maker") == "Maker" && put ("Maker/Deep/Thing.vst3", nullptr) == "Maker", "the rest go by their folder"); top.deleteRecursively();
    }
}

static void session()
{
    Room r; auto& s = r.studio; clean (s); juce::String text, why;
    check (r.load (0, synth, text), text);
    r.midi (juce::MidiMessage::noteOn (1, 69, 1.0f)); check (rms (r.listen (0.2)) == 0, "keyboard goes nowhere until it is given a slot");
    r.rack.setKeys (0); r.midi (juce::MidiMessage::noteOn (1, 69, 1.0f)); r.run (0.1);
    near (pitch (r.listen (0.5), r.sr), 440, 0.5, "plays A at 440 Hz");

    s.decks[0].source = (int) Source::plugin1; s.rackLevel[0] = 0; r.run (0.2);
    check (rms (r.listen (0.2)) < 1e-4, "monitor level at zero is silent", rms (r.heard));
    check (s.setRecord (0, true, why), "recording " + why); s.decks[0].transport = 1; r.run (2);
    s.setRecord (0, false, why); s.decks[0].transport = 0; r.midi (juce::MidiMessage::noteOff (1, 69)); r.settle();
    s.decks[0].level = 1; s.decks[0].goTo = 8.0; s.decks[0].transport = 1; r.run (0.7);
    near (pitch (r.listen (0.8), r.sr), 440, 0.5, "the tape plays it back"); near (rms (r.heard), 0.5 / std::sqrt (2.0), 0.02, "   at the same level");
    s.decks[0].goTo = 3.0; s.decks[0].semitones = 12; r.run (0.4); near (pitch (r.listen (0.4), r.sr), 880, 2, "   and up an octave at double speed");
    s.decks[0].transport = 0; s.rackLevel[0] = 1; r.settle();

    r.midi (juce::MidiMessage::noteOn (1, 60, 1.0f)); check (rms (r.listen (0.2)) > 0.1, "note held");
    r.rack.setKeys (-1); r.run (0.1); check (rms (r.listen (0.2)) == 0, "taking the keyboard away stops the note");
    r.rack.setKeys (0); r.start (44100, 1024); r.midi (juce::MidiMessage::noteOn (1, 69, 1.0f)); r.run (0.1);
    near (pitch (r.listen (0.5), r.sr), 440, 0.5, "still in tune after the audio device changes");
    r.rack.showWindow (0); juce::MessageManager::getInstance()->runDispatchLoopUntil (100); check (r.rack.isWindowOpen (0), "window opens");
    r.rack.remove (0); r.run (0.05); check (rms (r.listen (0.2)) == 0 && ! r.rack.isWindowOpen (0), "removed with its window, and silent");
    check (r.rack.bringBack (0) && r.rack.isLoaded (0), "brought back");
}

static void project()
{
    const auto dir = scratch ("radiophonic-rack"); juce::String text, error;
    {
        Room r; check (r.load (1, synth, text), text);
        r.rack.plugin (1)->getParameters()[0]->setValue (0.25f); r.rack.setKeys (1); r.rack.setInput (2, Source::machine2);
        r.studio.rackLevel[1] = 0.6f; r.studio.decks[2].source = (int) Source::plugin2; r.run (0.1);
        check (r.studio.save (dir, error), "saved " + error); check (! r.studio.changedSinceSave, "nothing left unsaved");
    }
    {
        Room r; clean (r.studio); check (r.studio.open (dir, error) && r.rack.problem.isEmpty(), "opened " + error + r.rack.problem);
        check (r.rack.isLoaded (1) && ! r.rack.isLoaded (0) && r.rack.getKeys() == 1 && r.rack.getInput (2) == Source::machine2 && r.studio.rackLevel[1] == 0.6f
               && r.studio.decks[2].source == (int) Source::plugin2 && r.studio.rackNames[1] == "Test Synth", "slot, keyboard, input and level return");
        r.midi (juce::MidiMessage::noteOn (1, 69, 1.0f)); r.run (0.2);
        near (rms (r.listen (0.5)), 0.25 * 0.6 / std::sqrt (2.0), 0.002, "with the same sound");
    }
    // Plugin uninstalled: the project opens, says so, and keeps the settings through another save.
    const auto file = dir.getChildFile ("project.xml"); const auto good = file.loadFileAsString();
    const auto moved = good.replace ("Test Synth.vst3", "Gone Synth.vst3"); check (moved != good, "plugin path altered for the test"); file.replaceWithText (moved);
    {
        Room r; const bool ok = r.studio.open (dir, error); check (ok && r.rack.isMissing (1) && r.rack.problem.isNotEmpty(), "missing plugin reported: " + r.rack.problem.substring (0, 60));
        r.run (0.1); check (r.studio.save (dir, error), "saved again " + error);
    }
    file.replaceWithText (file.loadFileAsString().replace ("Gone Synth.vst3", "Test Synth.vst3"));
    {
        Room r; check (r.studio.open (dir, error) && r.rack.isLoaded (1), "plugin reinstalled: it returns"); near (r.rack.isLoaded (1) ? r.rack.plugin (1)->getParameters()[0]->getValue() : -1, 0.25, 1e-4, "   with its sound");
        r.studio.reset(); check (! r.rack.isLoaded (1) && r.rack.getKeys() == -1, "a new project empties the rack");
    }
    dir.deleteRecursively();
}

static void effects()
{
    Room r; auto& s = r.studio; clean (s); juce::String text;
    check (r.load (1, effect, text) && ! r.rack.isInstrument (1) && r.rack.takesAudio (1), text);
    r.microphone = [] (int64_t i) { return 0.3f * (float) std::sin (2 * tape::pi * 500 * (double) i / 48000); };
    s.rackLevel[1] = 1; r.run (0.2); check (rms (r.listen (0.2)) == 0, "no input chosen: silent");
    r.rack.setInput (1, Source::input1); r.run (0.1); near (rms (r.listen (0.5)), 0.3 / std::sqrt (2.0), 0.001, "microphone through the effect");
    r.microphone = nullptr;

    // Machine 1 through the effect: the difference between them must be exactly one block.
    std::vector<float> x (48000 * 2); tape::Noise n (5); for (auto& v : x) v = 0.2f * n.next();
    s.load (0, tape::fromAudio (x, 48000, 15), "Noise", "Load"); r.settle();
    r.rack.setInput (1, Source::machine1); s.decks[0].level = 1; s.wow = 0; s.flutter = 0;
    const auto play = [&] (float direct, float through) { s.decks[0].transport = 0; s.decks[0].goTo = 0.0; s.decks[0].level = direct; s.rackLevel[1] = through; r.run (1); s.decks[0].goTo = 0.0; s.decks[0].transport = 1; return r.listen (1.5); };
    const auto a = play (1, 0), b = play (0, 1);
    double difference = 0, size = 0; for (size_t i = 24000; i < a.size() - 1000; ++i) { difference += std::pow (b[i + 256] - a[i], 2); size += a[i] * a[i]; }
    check (size > 1 && difference < 1e-4 * size, "machine reaches the effect one block late", difference / size);

    check (r.load (0, synth, text), text); r.rack.setInput (1, Source::plugin1); s.rackLevel[0] = 0; s.decks[0].transport = 0; r.rack.setKeys (0);
    r.midi (juce::MidiMessage::noteOn (1, 69, 1.0f)); r.run (0.2); near (pitch (r.listen (0.5), 48000), 440, 0.5, "instrument through effect");
}

/** The plan's test for phase 3, with a real instrument. */
static void real()
{
    juce::String text, why, error; const auto dir = scratch ("radiophonic-real");
    double played = 0;
    {
        Room r; auto& s = r.studio; const auto t = juce::Time::getMillisecondCounterHiRes();
        const bool ok = r.load (0, synth, text); check (ok, text); if (! ok) return;
        std::cout << "      check and load took " << (juce::Time::getMillisecondCounterHiRes() - t) / 1000 << " s; instrument " << r.rack.isInstrument (0) << ", audio input " << r.rack.takesAudio (0)
                  << ", parameters " << r.rack.plugin (0)->getParameters().size() << "\n";
        r.rack.setKeys (0); r.run (1); std::cout << "      before any note, rms " << rms (r.listen (0.5)) << "\n";
        s.decks[0].source = (int) Source::plugin1; r.busiest = r.total = 0; r.blocks = 0;
        s.setRecord (0, true, why); s.decks[0].transport = 1;
        for (int n : { 48, 55, 60, 64 }) { r.midi (juce::MidiMessage::noteOn (1, n, 0.9f)); const auto x = r.listen (0.6); played = juce::jmax (played, rms (x)); std::cout << "      note " << n << ": rms " << rms (x) << "\n"; r.midi (juce::MidiMessage::noteOff (1, n)); r.run (0.1); }
        std::cout << "      average block " << r.total / r.blocks << " ms, slowest " << r.busiest << " ms, of " << 256 / 48.0 << " available\n";
        check (played > 0.001, "played from the keyboard", played);
        s.setRecord (0, false, why); s.decks[0].transport = 0; r.settle();
        s.rackLevel[0] = 0; s.decks[0].goTo = 0.0; s.decks[0].transport = 1; r.run (0.3); const auto x = r.listen (2.4); check (rms (x) > 0.1 * played, "recorded to tape and played back", rms (x), played);
        r.rack.showWindow (0); juce::MessageManager::getInstance()->runDispatchLoopUntil (3500);
        auto* w = r.rack.window (0); check (w != nullptr && w->getWidth() > 200, "its window opens, width", w != nullptr ? w->getWidth() : 0);
        s.rackLevel[0] = 0.8f;
        check (s.save (dir, error), "saved " + error);
        std::cout << "      project file " << dir.getChildFile ("project.xml").getSize() / 1024 << " KB\n";
        juce::MemoryBlock m; r.rack.plugin (0)->getStateInformation (m);
        std::cout << "      state " << m.getSize() << " bytes\n";
    }
    {
        Room r; check (r.studio.open (dir, error) && r.rack.isLoaded (0), "restored when the project reopens " + error + r.rack.problem);
        r.studio.decks[0].level = 0; r.run (0.5); double again = 0;
        for (int n : { 48, 55, 60, 64 }) { r.midi (juce::MidiMessage::noteOn (1, n, 0.9f)); again = juce::jmax (again, rms (r.listen (0.6))); r.midi (juce::MidiMessage::noteOff (1, n)); r.run (0.1); }
        check (again > 0.3 * played && again < 3 * played, "and sounds about as loud", again, played);
    }
    dir.deleteRecursively();
    if (effect != juce::File())
    {   // A sound file it has made goes on the shelf, on to a machine, and is heard.
        Room r; clean (r.studio); tape::Strip t; const bool read = Studio::readAudio (effect, t, error); check (read && t.lengthInches() > 7.5, "its WAV is read, seconds long " + error, t.lengthInches() / 15); r.studio.putOnShelf (t, effect.getFileNameWithoutExtension(), "Imported"); check (r.studio.shelf.back().name == effect.getFileNameWithoutExtension(), "and is on the shelf");
        r.studio.lace (r.studio.decks[1], r.studio.shelf.back().strip, "It"); r.studio.decks[1].level = 1; r.studio.decks[1].transport = 1; r.run (0.3); check (rms (r.listen (1)) > 0.01, "and plays on machine 2", rms (r.heard));
    }
}

/** How long each stage of loading takes: rack_tests timing app.exe plugin.vst3 */
static void timing()
{
    auto t = juce::Time::getMillisecondCounterHiRes();
    const auto lap = [&] (const char* what) { const auto n = juce::Time::getMillisecondCounterHiRes(); std::cout << "      " << what << ": " << (n - t) / 1000 << " s\n" << std::flush; t = juce::Time::getMillisecondCounterHiRes(); };
    juce::AudioPluginFormatManager f; juce::addDefaultFormatsToManager (f); juce::OwnedArray<juce::PluginDescription> d; juce::String e;
    for (auto* x : f.getFormats()) if (x->getName() == "VST3") x->findAllTypesForFile (d, synth.getFullPathName());
    lap ("describe"); if (d.isEmpty()) return;
    auto a = f.createPluginInstance (*d[0], 48000, 512, e); lap ("create"); if (a == nullptr) { std::cout << e << "\n"; return; }
    a->prepareToPlay (48000, 512); lap ("prepare");
    juce::AudioBuffer<float> b (juce::jmax (a->getTotalNumInputChannels(), a->getTotalNumOutputChannels()), 512); juce::MidiBuffer m; a->processBlock (b, m); lap ("first block");
    juce::MemoryBlock s; a->getStateInformation (s); lap ("get state"); a->setStateInformation (s.getData(), (int) s.getSize()); lap ("set state");
    auto c = f.createPluginInstance (*d[0], 48000, 512, e); lap ("create another"); c.reset(); lap ("delete it"); a.reset(); lap ("delete the first");
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String what (argc > 1 ? argv[1] : "");
    if (argc > 3) { app = juce::File (argv[2]); synth = juce::File (argv[3]); }
    if (argc > 4) effect = juce::File (argv[4]);
    if (what == "check") checking(); else if (what == "session") session(); else if (what == "project") project(); else if (what == "effect") effects(); else if (what == "real") real(); else if (what == "timing") timing();
    else { std::cout << "unknown test\n"; return 2; }
    std::cout << failures << " failure(s)\n";
    return failures != 0;
}
