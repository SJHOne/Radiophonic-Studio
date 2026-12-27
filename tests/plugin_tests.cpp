#include "Processor.h"
#include <iostream>
using namespace tape;

static int failures = 0;
static void check (bool ok, const juce::String& what, double got = 0, double want = 0)
{
    std::cout << (ok ? "ok    " : "FAIL  ") << what << "  (got " << got << ", want " << want << ")\n" << std::flush;
    if (! ok) ++failures;
}
static void near (double got, double want, double tol, const juce::String& what) { check (std::abs (got - want) <= tol, what, got, want); }
using Audio = std::vector<float>;
static double rms (const Audio& x, size_t a = 0, size_t b = (size_t) -1) { b = std::min (b, x.size()); double s = 0; for (auto i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, b - a)); }
static double difference (const Audio& a, const Audio& b, size_t from = 0) { double d = 0; for (auto i = from; i < std::min (a.size(), b.size()); ++i) d = std::max (d, (double) std::abs (a[i] - b[i])); return d; }
static double pitch (const Audio& x, double sr) { int n = 0; size_t a = 0, b = 0; for (size_t i = 1; i < x.size(); ++i) if (x[i - 1] < 0 && x[i] >= 0) { if (n++ == 0) a = i; b = i; } return n < 2 ? 0 : (n - 1) * sr / (double) (b - a); }

/** A pretend host. */
struct Song : juce::AudioPlayHead
{
    juce::Optional<PositionInfo> getPosition() const override { PositionInfo p; p.setIsPlaying (playing); p.setTimeInSamples (at); p.setBpm (120.0); p.setPpqPosition ((double) at / 24000); return p; }
    bool playing = false; int64_t at = 0;
};
struct Host
{
    StudioProcessor p; Song song; double sr = 48000; juce::Random random { 7 };
    std::function<float (int64_t)> track;
    std::vector<std::pair<int64_t, juce::MidiMessage>> notes;
    explicit Host (bool instrument = false) : p (instrument) { p.setPlayHead (&song); prepare (false); }
    void prepare (bool offline)
    {
        p.setNonRealtime (offline); p.setRateAndBufferSizeDetails (sr, 1024); p.prepareToPlay (sr, 1024);
    }
    void idle (int blocks = 60) { song.playing = false; for (int i = 0; i < blocks; ++i) { block (256); p.studio.tick(); } }
    Audio block (int n)
    {
        juce::AudioBuffer<float> b (juce::jmax (2, p.getTotalNumOutputChannels()), n); b.clear();
        for (int i = 0; track && i < n; ++i) for (int c = 0; c < 2; ++c) b.setSample (c, i, track (song.at + i));
        juce::MidiBuffer m; for (auto& [t, e] : notes) if (song.playing && t >= song.at && t < song.at + n) m.addEvent (e, (int) (t - song.at));
        p.processBlock (b, m);
        if (song.playing) song.at += n;
        last = b;
        return Audio (b.getReadPointer (0), b.getReadPointer (0) + n);
    }
    /** Plays part of the song. size 0: a different block size every time. */
    Audio play (double from, double seconds, int size, bool offline, bool keepGoing = false)
    {
        prepare (offline); song.at = (int64_t) std::llround (from * sr); song.playing = true;
        Audio out; const auto want = (size_t) (seconds * sr);
        while (out.size() < want)
        {
            const int n = (int) std::min<size_t> (want - out.size(), (size_t) (size > 0 ? size : 1 + random.nextInt (900)));
            const auto x = block (n); out.insert (out.end(), x.begin(), x.end());
            if (! offline && ! keepGoing && out.size() % 5 == 0) p.studio.tick();
        }
        song.playing = false; block (64);
        return out;
    }
    juce::AudioBuffer<float> last;
};
static Audio noise (double seconds, uint32_t seed) { Audio x ((size_t) (seconds * 48000)); Noise n (seed); float y = 0; for (auto& v : x) { y += 0.2f * (n.next() - y); v = 0.6f * y; } return x; }
static Audio sine (double hz, double seconds) { Audio x ((size_t) (seconds * 48000)); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.4f * (float) std::sin (2 * pi * hz * (double) i / 48000); return x; }

/** The plan's test: repeated renders are identical, and match what is played. */
static void renders()
{
    Host h; auto& s = h.p.studio; s.direct = 0;
    s.load (0, Strip::join (fromAudio (noise (6, 3), 48000, 15), Strip::blank (100)), "Noise", "Load");
    s.load (1, fromAudio (noise (1.1, 4), 48000, 15).looped(), "Loop", "Load"); s.decks[1].semitones = -5;
    for (int i = 0; i < 2; ++i) s.decks[(size_t) i].follow = true;
    s.decks[1].cueTime = 1.234567; s.decks[0].cuePlace = 2; s.decks[1].level = 0.5f;
    // Machine 3 copies machine 1 live, so machine-to-machine sound is covered too.
    s.decks[2].source = (int) Source::machine1; s.decks[2].follow = true; s.decks[2].record = true; s.decks[2].echo = 0.5f; s.decks[2].level = 0.6f;
    h.idle();
    const auto tapeBefore = s.decks[2].strip.samples();

    const auto a = h.play (0, 5, 512, true), b = h.play (0, 5, 512, true), c = h.play (0, 5, 0, true);
    check (rms (a) > 0.02, "the render has sound in it", rms (a));
    check (a == b, "two renders are identical, sample for sample", difference (a, b));
    check (a == c, "and with different block sizes", difference (a, c));
    h.prepare (false); h.idle();
    check (s.decks[2].strip.samples() == tapeBefore, "rendering did not alter the tape being recorded on");
    const auto live = h.play (0, 5, 480, false); check (a == live, "playing gives the same as rendering", difference (a, live));
    h.idle (); check (s.decks[2].strip.samples() != tapeBefore, "while playing does record");
    const auto again = h.play (0, 5, 512, true); check (a == again, "and a render afterwards is still the same", difference (a, again));

    // Nor does a broken loop stand get into a song, played or rendered: it only works while the song is stopped.
    s.decks[1].standPull = 1; s.breakStand (1); s.decks[1].standPull = 1; const auto fiddled = h.play (0, 5, 512, true); check (a == fiddled, "a broken loop stand is not in a render", difference (a, fiddled));
    h.prepare (false); const auto wobbly = h.play (0, 5, 480, false); check (a == wobbly, "or in the song as it plays", difference (a, wobbly)); s.mendStand (1); h.idle();

    // A render started twice without telling the plugin in between.
    h.prepare (true); std::array<Audio, 2> twice;
    for (auto& x : twice) { h.song.at = 0; h.song.playing = true; while (x.size() < 96000) { const auto y = h.block (512); x.insert (x.end(), y.begin(), y.end()); } h.song.playing = false; h.block (512); }
    check (twice[0] == twice[1], "renders one after another match", difference (twice[0], twice[1])); check (std::equal (twice[0].begin(), twice[0].begin() + 90000, a.begin()), "   and match the first", difference (twice[0], a));
}

/** Starting in the middle must land where the tape would have been. */
static void places()
{
    Host h; auto& s = h.p.studio; s.direct = 0; s.tapeSound = false;
    s.load (0, fromAudio (noise (8, 5), 48000, 15), "Noise", "Load"); s.decks[0].follow = true; s.decks[0].cueTime = 0.5; h.idle();
    const auto whole = h.play (0, 6, 512, true), part = h.play (3.3, 2, 512, true);
    const Audio same (whole.begin() + (size_t) (3.3 * 48000), whole.begin() + (size_t) (5.3 * 48000));
    check (rms (Audio (whole.begin(), whole.begin() + 23900)) < 1e-4, "silent until its moment in the song", rms (whole, 0, 23900)); check (rms (whole, 26000, 60000) > 0.05, "then it plays");
    check (difference (same, part, 4800) < 1e-3, "starting at 3.3 s matches playing from the top", difference (same, part, 4800));

    // The host loops back while playing.
    h.prepare (false); h.song.playing = true; h.song.at = 48000; Audio first, second;
    for (auto* x : { &first, &second }) { h.song.at = 48000; while (x->size() < 24000) { const auto y = h.block (480); x->insert (x->end(), y.begin(), y.end()); } }
    check (first == second && rms (first) > 0.05, "looping in the host repeats exactly", difference (first, second));
    h.song.playing = false; h.block (480); check (s.decks[0].transport == 0, "stops with the host");
    const auto past = h.play (20, 1, 512, true); check (rms (past) < 1e-6, "past the end of the tape: silent", rms (past));

    // Input: the track itself passes through, unless turned down.
    h.track = [] (int64_t i) { return 0.25f * (float) std::sin (2 * pi * 300 * (double) i / 48000); }; s.decks[0].follow = false; s.direct = 1; h.idle (20);
    near (rms (h.play (0, 1, 512, false)), 0.25 / std::sqrt (2.0), 0.001, "the track passes straight through");
}

/** An echo as an insert: fresh tape each time, and a render long enough to need many pages of tape. */
static void tapeEcho()
{
    Host h; auto& s = h.p.studio; s.direct = 0; s.master = 1; s.tapeSound = false; juce::String why;
    s.load (0, fromAudio (noise (300, 6), 48000, 15), "Full reel", "Load"); h.idle();
    s.setLaced (true, why); s.decks[0].follow = true; s.decks[0].level = 1; s.decks[1].level = 0; s.decks[2].level = 0; s.setRecord (0, true, why);
    h.track = [] (int64_t i) { return i >= 48000 && i < 52800 ? 0.4f * (float) std::sin (2 * pi * 700 * (double) i / 48000) : 0.0f; };
    const auto x = h.play (0, 3, 512, true);
    check (rms (x, 0, 52000) < 1e-3, "the old recording is not heard", rms (x, 0, 52000));
    near (rms (x, 53300, 57200), 0.4 / std::sqrt (2.0), 0.02, "the track comes back 0.1 s later");
    h.track = [] (int64_t i) { return 0.3f * (float) std::sin (2 * pi * 500 * (double) i / 48000); };
    const auto t = juce::Time::getMillisecondCounterHiRes(); const auto y = h.play (0, 60, 512, true);
    std::cout << "      one minute rendered in " << (juce::Time::getMillisecondCounterHiRes() - t) / 1000 << " s\n";
    double worst = 1; for (size_t i = 48000; i + 4800 < y.size(); i += 4800) worst = std::min (worst, rms (y, i, i + 4800));
    near (worst, 0.3 / std::sqrt (2.0), 0.01, "a long fast render loses no tape");
}

static void saving()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-plugin", "");
    juce::MemoryBlock state; Audio before; int files = 0;
    {
        Host h; h.p.store.folder = dir; auto& s = h.p.studio; s.direct = 0.25f;
        s.load (0, Strip::join (fromAudio (noise (2, 8), 48000, 15), Strip::blank (4000)), "Reel one", "Load"); s.load (1, fromAudio (sine (330, 1), 48000, 15).looped(), "Loop", "Load");
        s.putOnShelf (s.decks[1].strip, "Same loop", "notes"); s.putOnShelf (fromAudio (noise (1, 9), 48000, 15), "Other", "notes");
        s.decks[0].follow = true; s.decks[0].cueTime = 0.25; s.decks[1].follow = true; s.wow = 0.005f; h.p.midi.keysDeck = 2; h.p.midi.map[128 + 7] = "hiss"; h.idle();
        before = h.play (0, 2, 512, true); h.prepare (false); h.idle();
        const auto t = juce::Time::getMillisecondCounterHiRes(); h.p.getStateInformation (state); std::cout << "      saved in " << juce::Time::getMillisecondCounterHiRes() - t << " ms, " << state.getSize() << " bytes in the song\n";
        files = dir.getNumberOfChildFiles (juce::File::findFiles); check (files == 3, "identical tapes share a file", files, 3);
        juce::MemoryBlock twice; h.p.getStateInformation (twice); check (twice == state && dir.getNumberOfChildFiles (juce::File::findFiles) == files, "saving again writes nothing new");
        check (! s.changedSinceSave, "nothing left unsaved");
    }
    const auto open = [&] (Host& h) { h.p.setStateInformation (state.getData(), (int) state.getSize()); };
    {
        Host h; open (h); auto& s = h.p.studio;
        check (s.decks[0].name == "Reel one" && s.decks[1].strip.isLoop() && s.shelf.size() == 2 && s.shelf[0].name == "Same loop" && s.decks[0].follow && s.direct == 0.25f && h.p.midi.keysDeck == 2 && h.p.midi.map.size() == 1 && h.p.problem.isEmpty(), "everything returns " + h.p.problem);
        const auto after = h.play (0, 2, 512, true); check (after == before, "and renders identically at once", difference (after, before));
        // From another thread, as some hosts do.
        juce::MemoryBlock other; std::atomic<bool> done { false }; std::thread th ([&] { h.p.getStateInformation (other); done = true; });
        while (! done) juce::MessageManager::getInstance()->runDispatchLoopUntil (10); th.join(); check (other == state, "saving from another thread gives the same");
    }
    // The tape folder has moved.
    const auto moved = dir.getSiblingFile (dir.getFileName() + "-moved"); dir.moveFileTo (moved);
    {
        Host h; open (h); auto& s = h.p.studio; h.p.store.folder = dir;
        check (s.lostTapes().size() == 4 && h.p.problem.contains ("Reel one"), "missing tapes are named: " + h.p.problem);
        juce::MemoryBlock kept; h.p.getStateInformation (kept); check (kept == state, "saving while they are missing keeps the references");
        juce::String why; const bool saved = s.save (dir, why); check (! saved, "exporting a project with missing tapes is refused: " + why);
        check (h.p.lookForTapes (moved) == 4 && s.lostTapes().isEmpty(), "and they can be found again"); h.idle();
        const auto after = h.play (0, 2, 512, true); check (after == before, "   sounding the same", difference (after, before));
        h.prepare (false); check (h.p.keepTapesIn (dir) && dir.getNumberOfChildFiles (juce::File::findFiles) == files, "and copied into the song's folder");
        const auto blocked = moved.getChildFile ("a file"); blocked.replaceWithText ("x");
        const bool kept2 = h.p.keepTapesIn (blocked); check (! kept2 && h.p.problem.isNotEmpty() && h.p.store.folder == dir, "a folder that cannot be used is reported: " + h.p.problem.substring (0, 70));
        const char junk[] = "nonsense"; h.p.setStateInformation (junk, 8); check (s.decks[0].name == "Reel one", "nonsense from the host is ignored");
    }
    dir.deleteRecursively(); moved.deleteRecursively();
}

static void playing()
{
    Host h (true); auto& s = h.p.studio; s.tapeSound = false; s.wow = 0; s.flutter = 0;
    s.load (0, fromAudio (sine (440, 6), 48000, 15), "Tone", "Load"); s.decks[0].markA = 1.5; s.decks[0].markB = 20; s.decks[0].level = 1; h.idle();
    h.notes = { { 10007, juce::MidiMessage::noteOn (1, 60, 1.0f) }, { 58007, juce::MidiMessage::noteOff (1, 60) }, { 72003, juce::MidiMessage::noteOn (1, 67, 1.0f) }, { 120003, juce::MidiMessage::noteOff (1, 67) } };
    const auto a = h.play (0, 3, 512, true), b = h.play (0, 3, 0, true);
    size_t first = 0; while (first < a.size() && std::abs (a[first]) < 1e-5f) ++first;
    check (first >= 10007 && first < 10107, "a note starts where it is written, sample", (double) first, 10007);
    near (pitch (Audio (a.begin() + 34000, a.begin() + 56000), 48000), 440, 0.5, "middle C is the recorded pitch"); near (pitch (Audio (a.begin() + 96000, a.begin() + 118000), 48000), 440 * std::pow (2, 7 / 12.0), 1, "G is a fifth higher");
    check (a == b, "whatever the block size", difference (a, b)); check (rms (a, 70000, 72000) < 1e-2, "coasts to a stop between notes", rms (a, 70000, 72000));

    // One output per machine.
    h.prepare (false);
    auto l = h.p.getBusesLayout(); l.outputBuses.getReference (1) = juce::AudioChannelSet::mono(); check (h.p.setBusesLayout (l), "machine 1's own output can be switched on");
    h.prepare (true); h.song.at = 40000; h.notes = { { 40000, juce::MidiMessage::noteOn (1, 60, 1.0f) } }; h.song.playing = true; for (int i = 0; i < 60; ++i) h.block (512);
    check (h.last.getNumChannels() == 3 && h.last.getRMSLevel (2, 0, 512) > 0.1f && h.last.getRMSLevel (0, 0, 512) < 1e-5f, "it takes the machine out of the mix", h.last.getRMSLevel (2, 0, 512));

    // Knobs, automation and MIDI learn.
    Host q; auto& c = q.p.studio; auto& ps = q.p.getParameters(); check (ps.size() >= 19, "knobs offered for automation", ps.size(), 19);
    ps[0]->setValue (1); check (c.decks[0].semitones == 12, "automation moves varispeed"); ps[0]->setValue (ps[0]->getDefaultValue()); near (c.decks[0].semitones, 0, 1e-5, "its default is normal speed");
    struct Ear : juce::AudioProcessorParameter::Listener { void parameterValueChanged (int, float v) override { value = v; } void parameterGestureChanged (int, bool on) override { on ? ++downs : ++ups; } float value = -1; int downs = 0, ups = 0; } ear;
    ps[3]->addListener (&ear); { Look look; Knob k (c, q.p.midi, "machine1.echo", "Echo", 0, percent); k.slider.setValue (0.65, juce::sendNotificationSync); } ps[3]->removeListener (&ear);
    near (ear.value, 0.5, 1e-4, "turning a knob tells the host"); check (ear.downs == 1 && ear.ups == 1, "   as one gesture");
    q.p.midi.learning = "hiss"; q.p.midi.fromHost (juce::MidiMessage::controllerEvent (2, 30, 1)); q.p.midi.poll(); q.p.midi.fromHost (juce::MidiMessage::controllerEvent (2, 30, 127));
    check (q.p.midi.learning.isEmpty() && c.hiss == -30, "a MIDI knob can be tied in the plugin", c.hiss, -30);
    std::unique_ptr<juce::AudioProcessorEditor> e (q.p.createEditor()); check (e != nullptr && e->getWidth() >= 1120, "window opens");
}

/** The sources in a host: exact timing, and renders that repeat and match playing. */
static void instruments()
{
    Host h (true); auto& s = h.p.studio; auto& b = s.bench; h.p.midi.keysDeck = MidiMap::keysPlayKeying; h.idle();
    b.oscillator[8].steady = 1; b.wobOn = 1; b.wobRate = 5; b.wobScan = 3; b.noiseOn = 1; b.oscillator[1].square = 1; for (auto& d : b.decay) d = 5;
    // Machine 1 records the keying unit as it plays, for an echo.
    s.decks[0].source = (int) Source::keying; s.decks[0].follow = true; s.decks[0].record = true; s.decks[0].echo = 0.5f;
    h.notes = { { 0, juce::MidiMessage::noteOn (1, 60, 1.0f) }, { 9001, juce::MidiMessage::noteOff (1, 60) }, { 12345, juce::MidiMessage::noteOn (1, 62, 1.0f) }, { 13333, juce::MidiMessage::noteOn (1, 76, 1.0f) }, { 40000, juce::MidiMessage::noteOff (1, 62) }, { 61000, juce::MidiMessage::noteOff (1, 76) } };
    const auto x = h.play (0, 3, 512, true), y = h.play (0, 3, 0, true); check (rms (x) > 0.05, "there is sound", rms (x)); check (x == y, "two renders are identical, whatever the block size", difference (x, y));
    h.prepare (false); h.idle(); const auto live = h.play (0, 3, 480, false); check (x == live, "and match playing", difference (x, live)); h.idle(); const auto again = h.play (0, 3, 512, true); check (x == again, "and a later render", difference (x, again));

    // Again through treatments, with a loop of cords and the Crystal Palace in step with the song.
    s.patch (Studio::bankThroughPalace); s.plug (intoPalace + 4, Source::ring1); s.plug (intoRing1, Source::keying); s.plug (intoCarrier1, Source::filter1); s.plug (intoFilter1, Source::palace); s.treat.low[0] = 4; s.treat.speed = 0.7f; s.decks[0].source = (int) Source::palace; h.prepare (false); h.idle();
    const auto t1 = h.play (0, 3, 512, true), t2 = h.play (0, 3, 0, true); check (rms (t1) > 0.05 && t1 != x, "treated", rms (t1)); check (t1 == t2, "treatments: two renders are identical", difference (t1, t2)); h.prepare (false); h.idle(); const auto t3 = h.play (0, 3, 480, false); check (t1 == t3, "   and match playing", difference (t1, t3));
    // And through the console: two echoes, a group through a filter, the tone and a cord from the main output back in.
    s.normalPlugging(); for (auto& e : s.desk.echo) e = 4; for (int c = 0; c < 20; c += 2) s.desk.chain[(size_t) c] = 1; s.desk.echoDevice[1] = 2; s.desk.source[19] = (float) Source::shaper; s.desk.fader[19] = 0.5f; s.plug (intoShaper, Source::console); h.prepare (false); h.idle();
    const auto u1 = h.play (0, 3, 512, true), u2 = h.play (0, 3, 0, true); check (rms (u1) > 0.05 && u1 != t1, "through the console", rms (u1)); check (u1 == u2, "console and echo: two renders are identical", difference (u1, u2)); h.prepare (false); h.idle(); const auto u3 = h.play (0, 3, 480, false); check (u1 == u3, "   and match playing", difference (u1, u3)); s.unplugConsole(); s.plug (intoShaper, Source::none);
    s.treat.beats = 2; h.prepare (false); h.idle(); const auto t4 = h.play (0, 3, 512, true), t5 = h.play (0, 3, 0, true); check (difference (t4, t5) < 1e-3, "locked to the beat too", difference (t4, t5));

    Host k (true); auto& c = k.p.studio; k.p.midi.keysDeck = MidiMap::keysPlayKeying; c.bench.drift = 0; c.setUnit (SourceControls::first); k.idle();
    k.notes = { { 0, juce::MidiMessage::noteOn (1, 69, 1.0f) }, { 24000, juce::MidiMessage::noteOff (1, 69) }, { 90007, juce::MidiMessage::noteOn (1, 60, 1.0f) } }; const auto z = k.play (0, 2.5, 512, true);
    check (rms (z, 100, 4000) > 0.05, "a note on the very first sample of the song sounds", rms (z, 100, 4000)); near (pitch (Audio (z.begin() + 4000, z.begin() + 24000), 48000), 440, 0.05, "at its own pitch");
    size_t first = 90007 - 2000; while (first < z.size() && std::abs (z[first]) < 1e-5f) ++first; check (first >= 90007 && first < 90015, "a note starts where it is written, sample", (double) first, 90007);
    k.p.midi.keysDeck = MidiMap::keysFireGun; k.notes = { { 5000, juce::MidiMessage::noteOn (1, 40, 1.0f) }, { 9000, juce::MidiMessage::noteOff (1, 40) } }; const auto g = k.play (0, 1, 512, true); check (rms (g, 0, 5000) == 0 && rms (g, 5000, 8000) > 0.02, "keys can fire the gun", rms (g, 5000, 8000));
    juce::MemoryBlock state; k.prepare (false); k.idle(); k.p.getStateInformation (state); Host n (true); n.p.setStateInformation (state.getData(), (int) state.getSize()); check (n.p.midi.keysDeck == MidiMap::keysFireGun && n.p.studio.bench.unitNow() == SourceControls::first, "saved with the song");
    const auto& ps = k.p.getParameters(); check (ps[18]->getName (99) == "Direct sound" && ps[19]->getName (99) == "Sound sources monitor level", "older automation still finds its knobs");
    c.setUnit (SourceControls::extended); const int before = juce::roundToInt (c.bench.oscillator[0].hz()); ps[30]->setValue (0); near (c.bench.oscillator[0].hz(), 100, 0.01, "automation turns an oscillator's dial (was " + juce::String (before) + ")"); check (ps[30]->getText (0.5f, 20).contains ("316.2"), "   shown to the host as " + ps[30]->getText (0.5f, 20));
}

/** The eight-track in a host: it finds its place in the song, and renders repeat, change nothing and match playing. */
static void eightTrack()
{
    Host h; auto& s = h.p.studio; auto& e = s.eight; s.direct = 0; juce::String why; const auto tapes = [&] { std::vector<Audio> all; for (auto& t : e.track) all.push_back (Studio::soundOn (t.strip)); return all; };
    for (int t = 0; t < 3; ++t) s.shelfToTrack (s.putOnShelf (fromAudio (noise (4 + t, 20 + (uint32_t) t), 48000, 15), "N", ""), t);
    // One track copied through the console with echo, another taking the song's own track, both recording as it plays.
    e.reel.follow = true; e.reel.cueTime = 0.51234; e.reel.cuePlace = 3; s.normalPlugging(); s.desk.echo[1] = 5; e.track[4].source = (int) Source::console; e.track[7].source = (int) Source::inputs; h.track = [] (int64_t i) { return 0.2f * (float) std::sin (2 * pi * 300 * (double) i / 48000); }; h.idle();
    check (s.armTrack (4, true, why) && s.armTrack (7, true, why), "two tracks ready to record"); const auto before = tapes();
    const auto a = h.play (0, 3, 512, true); check (e.track[4].record && e.track[7].record, "still ready after a render"); const auto b = h.play (0, 3, 0, true); check (rms (a) > 0.02, "there is sound", rms (a)); check (a == b, "two renders are identical, whatever the block size", difference (a, b));
    h.prepare (false); for (int i = 0; i < 20; ++i) { h.block (256); s.tick(); } check (tapes() == before, "rendering recorded nothing on the real tape"); check (e.track[7].record, "and left it ready to record");
    const auto live = h.play (0, 3, 480, false); check (a == live, "playing matches", difference (a, live)); h.idle(); check (tapes()[4] != before[4] && tapes()[7].size() > 100000, "and does record"); check (! e.track[4].record && ! e.track[7].record, "stopping the song takes them out of record");
    // What was recorded from the song lies where it was heard: 3 inches in is 0.51234 s.
    { const auto x = tapes()[7]; const auto at = (size_t) ((3 + 15 * 1.0) * density); double c = 0, d = 0; for (size_t i = 0; i < 64000; ++i) { const double w = 2 * pi * 300 * (0.51234 + (double) (at + i) / 96000 - 0.2); c += x[at + i] * std::sin (w); d += x[at + i] * std::cos (w); } near (std::atan2 (d, c) / (2 * pi * 300) * 1000, 0, 0.03, "in time with it, in milliseconds"); }
    const auto part = h.play (1.7, 1, 480, false); (void) part; near (e.reel.place, 3 + (2.7 - 0.51234) * 15, 0.6, "it finds its place from any point in the song"); h.idle();
    juce::MemoryBlock state; const auto folder = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-eight-host", ""); h.p.store.folder = folder; h.p.getStateInformation (state); { Host q; q.p.setStateInformation (state.getData(), (int) state.getSize()); const auto was = tapes(); auto& o = q.p.studio.eight; bool same = true; for (size_t t = 0; t < 8; ++t) same = same && Studio::soundOn (o.track[t].strip) == was[t]; check (same && o.reel.follow && o.reel.cueTime == 0.51234 && o.reel.cuePlace == 3, "saved with the song"); }
    // A song opened without its tapes says which are gone, and takes them back.
    { const auto away = folder.getSiblingFile (folder.getFileName() + "-away"); folder.moveFileTo (away); Host q; q.p.setStateInformation (state.getData(), (int) state.getSize()); const int lost = q.p.studio.lostTapes().size(); check (lost >= 5 && q.p.studio.lostTapes().contains ("8-track 8"), "missing tracks are named", lost); check (q.p.lookForTapes (away) == lost && Studio::soundOn (q.p.studio.eight.track[7].strip) == tapes()[7], "and found again"); away.deleteRecursively(); }
    const auto& ps = h.p.getParameters(); const auto placeOf = [&] (const char* name) { for (int i = 0; i < ps.size(); ++i) if (ps[i]->getName (99) == name) return i; return -1; }; check (placeOf ("Eight-track speed") == 144 && placeOf ("PA stabiliser shift") == 161 && ps.size() == 166, "knobs keep their places, for songs already automated, and new ones come last", placeOf ("Eight-track speed"), placeOf ("PA stabiliser shift"));
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const std::map<std::string, void (*)()> groups { { "renders", renders }, { "places", places }, { "echo", tapeEcho }, { "saving", saving }, { "playing", playing }, { "sources", instruments }, { "eight", eightTrack } };
    for (auto& [name, run] : groups) if (argc < 2 || name == argv[1]) { std::cout << "-- " << name << "\n"; run(); }
    std::cout << failures << " failure(s)\n";
    return failures != 0;
}
