#include "Autosave.h"
#include <functional>
#include <iostream>
using namespace tape;

static int failures = 0;
static void check (bool ok, const juce::String& what, double got = 0, double want = 0)
{
    std::cout << (ok ? "ok    " : "FAIL  ") << what << "  (got " << got << ", want " << want << ")\n";
    if (! ok) ++failures;
}
static void near (double got, double want, double tol, const juce::String& what) { check (std::abs (got - want) <= tol, what, got, want); }

using Audio = std::vector<float>;
constexpr double sr = 48000;

/** Drives a Studio as the app does: audio blocks, with housekeeping in between. */
struct Room
{
    Studio studio;
    std::function<float (int64_t)> microphone;
    Audio heard;
    int64_t clock = 0;
    Room() { studio.prepare (sr); studio.master = 1; run (0.1); heard.clear(); }

    void run (double seconds)
    {
        Audio in (512), l (512), r (512);
        for (auto left = (int64_t) (seconds * sr); left > 0;)
        {
            const int n = (int) std::min<int64_t> (512, left);
            for (int i = 0; i < n; ++i) in[(size_t) i] = microphone ? microphone (clock + i) : 0.0f;
            const float* ip[] = { in.data() }; float* op[] = { l.data(), r.data() };
            studio.process (ip, 1, op, 2, n);
            heard.insert (heard.end(), l.begin(), l.begin() + n);
            clock += n; left -= n;
            if ((clock / 512) % 3 == 0) studio.tick();
        }
        studio.tick();
    }
    void press (int deck, Transport t) { studio.decks[(size_t) deck].transport = (int) t; }
    bool record (int deck, bool on) { juce::String why; return studio.setRecord (deck, on, why); }
    Audio listen (double seconds) { heard.clear(); run (seconds); return heard; }
    void settle() { for (int i = 0; i < 40; ++i) run (0.01); }
};

static double rms (const Audio& x, size_t a = 0, size_t b = (size_t) -1)
{
    b = std::min (b, x.size()); double s = 0;
    for (auto i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) std::max<size_t> (1, b - a));
}
static double levelAt (const Audio& x, double hz, size_t a, size_t n)
{
    double c = 0, s = 0; n = std::min (n, x.size() - a);
    for (size_t i = 0; i < n; ++i) { const double w = 2 * pi * hz * (double) i / sr, v = x[a + i] * (0.5 - 0.5 * std::cos (2 * pi * (double) i / (double) n)); c += v * std::cos (w); s += v * std::sin (w); }
    return 4 * std::sqrt (c * c + s * s) / (double) n;
}
static double loudestPitch (const Audio& x, size_t a, size_t n, double lo, double hi)
{
    double best = 0, at = 0;
    for (double f = lo; f < hi; f *= 1.004) if (const double v = levelAt (x, f, a, n); v > best) { best = v; at = f; }
    return at;
}
static float strike (double t) { return t < 0 ? 0.0f : (float) (0.5 * std::min (1.0, t / 0.002) * std::exp (-5 * t) * std::sin (2 * pi * 330 * t)); }

/** The plan's test for phase 2, start to finish: record a struck object, cut it, pitch it by speed
    into a tune, loop it, add three-machine echo and export the result. */
static void session()
{
    Room r; auto& s = r.studio; auto& d = s.decks[0];
    juce::String why;

    // Record a strike one second in.
    r.microphone = [start = r.clock] (int64_t i) { return strike ((double) (i - start) / sr - 1.0); };
    check (r.record (0, true), "record is accepted");
    r.press (0, Transport::play);
    auto y = r.listen (3);
    check (rms (y) < 1e-3, "microphone recording is kept off the loudspeakers", rms (y));
    r.press (0, Transport::stop); r.record (0, false);
    r.settle();
    check (s.canEdit (0), "tape can be edited once recording has finished");
    check (d.strip.usedLength() > inches (30), "about three seconds are on the tape, inches", d.strip.usedLength() / density, 45);

    // Find the strike and cut it out.
    const double before = edits::beforeSound (d.strip, 15, 45);
    const auto e = edits::envelope (d.strip, before, before + 0.6);
    double start = 0; for (size_t i = 0; i < e.size(); ++i) if (e[i] > 0.05f) { start = before + (double) i / 100; break; }
    check (start - before > 0.125 && start - before < 0.25, "the cut falls just ahead of the strike, inches", start - before, 0.17);
    d.markA = before; d.markB = before + 7.5;
    check (s.copyOut (0, 45) && s.shelf.size() == 1, "the strike is on the shelf");
    near (s.shelf[0].strip.lengthInches(), 7.5, 1e-3, "its length in inches");

    // Dub it at five speeds and join the notes.
    const int notes[] = { 0, 3, 7, 12, 5 };
    Strip tune;
    for (int n : notes)
    {
        const auto note = edits::dub (s.shelf[0].strip, 15 * std::pow (2.0, n / 12.0), 15, s.soundSettings());
        const double at = edits::beforeSound (note, 0.3, 45, 1.0);
        s.putOnShelf (edits::copy (note, at, at + 3.0, 45), "note", {});
    }
    s.load (1, Strip::blank (100), "Tune", "New reel");
    r.settle();
    for (int i = 1; i <= 5; ++i) { check (s.insertShelf (1, i, true, 45), "note joined on"); r.settle(); }
    near (s.decks[1].strip.usedLength() / density, 15, 0.01, "five 3 inch notes make 15 inches");
    s.decks[1].markA = 0; s.decks[1].markB = 15;
    check (s.loopOut (1, 45, why), "looped"); r.settle();
    r.press (1, Transport::play); r.run (1);
    y = r.listen (4);
    r.press (1, Transport::stop);
    // Find the first note's place in the loop, then check every pitch.
    size_t offset = 0; double best = 0;
    for (size_t k = 0; k < 48000; k += 480) if (const double v = levelAt (y, 330, k, 7200); v > best) { best = v; offset = k; }
    double worst = 0;
    for (int i = 0; i < 5; ++i)
    {
        const double want = 330 * std::pow (2.0, notes[i] / 12.0);
        worst = std::max (worst, std::abs (1200 * std::log2 (loudestPitch (y, offset + (size_t) (i * 9600), 7200, 280, 760) / want)));
    }
    check (worst < 15, "all five notes are in tune, cents out", worst, 0);
    s.wow = 0; s.flutter = 0; r.press (1, Transport::play); r.run (1); y = r.listen (2.2); r.press (1, Transport::stop);
    s.wow = 0.0008f; s.flutter = 0.0004f;
    double turn = 0; for (size_t i = 0; i < 48000; ++i) turn = std::max (turn, (double) std::abs (y[i] - y[i + 48000]));
    check (turn < 0.08, "the loop repeats every second", turn, 0);

    // Three-machine echo, captured by the master recorder.
    s.load (0, s.shelf[0].strip, "Strike", "Load");
    s.change (0, Strip::join (s.decks[0].strip, Strip::blank (300)), "Leader");
    r.settle();
    check (s.setLaced (true, why), "tape laced through all three machines");
    check (! s.canEdit (1) && s.canEdit (0), "only machine 1 holds a tape now");
    const auto file = juce::File::createTempFile (".wav");
    juce::String error;
    check (s.startMaster (file, error), "master recorder starts");
    s.playFrom (0, 0);
    y = r.listen (3.5);
    s.stopMaster(); r.press (0, Transport::stop);
    auto onset = [&] (double t) { return rms (y, (size_t) (t * sr), (size_t) ((t + 0.03) * sr)); };
    const double first = [&] { for (size_t i = 0; i < y.size(); ++i) if (std::abs (y[i]) > 0.05f) return (double) i / sr; return 0.0; }();
    for (int m = 1; m < 3; ++m) check (onset (first + 0.8 * m + 0.002) > 2.5 * onset (first + 0.8 * m - 0.04), "machine " + juce::String (m + 1) + " repeats it 12 inches later", onset (first + 0.8 * m + 0.002));
    Strip back; check (Studio::readAudio (file, back, error), "the master file can be read back");
    near (back.lengthInches() / 15, 3.5, 0.02, "its length in seconds");
    near (rms (toAudio (back, sr, 15)), rms (y), 0.002, "and it holds what was heard");
    file.deleteFile();
}

static void machines()
{
    Room r; auto& s = r.studio; juce::String why;
    // Dub from machine to machine, live.
    Audio tone ((size_t) (sr * 4)); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.4f * (float) std::sin (2 * pi * 500 * (double) i / sr);
    s.load (0, fromAudio (tone, sr, 15), "Tone", "Load"); r.settle();
    s.decks[1].source = (int) Source::machine1;
    r.record (1, true); r.press (0, Transport::play); r.press (1, Transport::play); r.run (2.5);
    r.record (1, false); r.press (0, Transport::stop); r.press (1, Transport::stop); r.settle();
    s.decks[0].level = 0; s.playFrom (1, 0);
    auto y = r.listen (2);
    near (levelAt (y, 500, 48000, 24000), 0.4 * 0.8, 0.02, "tone dubbed from machine 1 to machine 2");
    check (s.undo (1), "undo a recording"); r.settle(); s.playFrom (1, 0); y = r.listen (1);
    check (rms (y, 24000) < 0.003, "   leaves blank tape", rms (y, 24000));
    check (s.redo (1), "redo it"); r.settle(); s.playFrom (1, 0); y = r.listen (2);
    near (levelAt (y, 500, 48000, 24000), 0.32, 0.02, "   brings the tone back");

    // Varispeed, reverse, end of tape, winding, and holding the tape by hand.
    r.press (1, Transport::stop); s.decks[0].level = 1; s.decks[0].semitones = 12; s.playFrom (0, 0); y = r.listen (1);
    near (loudestPitch (y, 24000, 12000, 900, 1100), 1000, 5, "an octave up on the varispeed");
    r.run (2.5);
    check (s.decks[0].transport == (int) Transport::stop, "the machine stops when the tape runs out");
    r.press (0, Transport::reverse); y = r.listen (1); check (rms (y, 24000) > 0.1, "reverse plays");
    r.press (0, Transport::windBack); r.run (4);
    near (s.decks[0].place, 0, 0.5, "winds back to the start and stops, inches"); check (s.decks[0].transport == 0, "   and stops");
    s.decks[0].goTo = 20.0; r.run (0.1); near (s.decks[0].place, 20, 0.01, "goes to a place");
    s.decks[0].handTarget = 23.0; r.press (0, Transport::hand); y = r.listen (1);
    near (s.decks[0].place, 23, 0.02, "follows the hand"); check (rms (y) > 0.02, "   audibly", rms (y));

    // Lacing rules, and echo with feedback from any machine.
    s.load (0, Strip::blank (10).looped(), "Short", "Load"); r.settle();
    check (! s.setLaced (true, why) && why.isNotEmpty(), "a short loop cannot go round three machines");
    s.load (0, Strip::blank (2).looped(), "Tiny", "Load"); r.settle();
    check (! r.record (0, true), "a loop shorter than the heads cannot be recorded on");
    s.load (0, Strip::blank (400), "Echo", "Load"); r.settle(); s.decks[0].semitones = 0;
    check (s.setLaced (true, why), "a long tape can be laced");
    s.decks[1].level = s.decks[2].level = 0;       // listen to machine 1 alone
    s.decks[1].echo = 0.6f; r.microphone = [start = r.clock] (int64_t i) { return strike ((double) (i - start) / sr - 1); };
    s.decks[0].hearInput = true; r.record (0, true); r.press (0, Transport::play);
    y = r.listen (5);
    int repeats = 0; for (int k = 1; k < 4; ++k) { const auto t = (size_t) ((1.1 + 0.9 * k) * sr); if (rms (y, t + 100, t + 1500) > 1.5 * rms (y, t - 2500, t - 1000)) ++repeats; }
    check (repeats == 3, "echo repeats through machine 2, times", repeats, 3);
    s.decks[1].echo = 1.3f; y = r.listen (12);
    float peak = 0; for (auto v : y) peak = std::max (peak, std::abs (v));
    check (peak <= 0.981f && peak > 0.5f, "runaway echo reaches the loudspeakers limited, peak", peak, 0.98);
    check (! s.setLaced (false, why), "cannot unlace while recording");
}

static void editing()
{
    Room r; auto& s = r.studio; juce::String why; auto& d = s.decks[0];
    Audio x ((size_t) (sr * 2)); Noise n (3); for (auto& v : x) v = 0.3f * n.next();
    s.load (0, fromAudio (x, sr, 15), "Noise", "Load"); r.settle();
    const auto original = d.strip.samples();
    auto same = [&] (const Audio& a) { const auto b = d.strip.samples(); if (a.size() != b.size()) return 9.0; double w = 0; for (size_t i = 0; i < a.size(); ++i) w = std::max (w, (double) std::abs (a[i] - b[i])); return w; };

    d.markA = 14; d.markB = 9;                              // marks may be set in either order
    check (s.cutOut (0, 45), "cut out"); r.settle();
    near (d.strip.lengthInches(), 25, 1e-3, "tape is shorter by the piece, inches"); near (s.shelf.back().strip.lengthInches(), 5, 1e-3, "the piece is on the shelf, inches");
    near (d.place, 9, 0.01, "the join is at the head");
    d.markA = 9; check (s.insertShelf (0, 0, false, 45), "put it back"); r.settle();
    check (same (original) < 1e-4, "the tape is whole again", same (original), 0);
    check (s.turnOver (0), "turn over"); r.settle(); check (s.turnOver (0), "and again"); r.settle(); check (same (original) < 1e-4, "same tape");
    d.markA = 2; s.insertLeader (0, 3, 45); r.settle(); near (d.strip.lengthInches(), 33, 1e-3, "leader inserted, inches");
    size_t hint = 0; check (d.strip.read (inches (3.5), hint) == 0, "leader is silent");
    int undone = 0; while (s.undo (0)) { ++undone; r.settle(); if (undone == 5) check (same (original) == 0, "five undos: exactly the original"); }
    check (undone == 6, "every change could be undone", undone, 6);
    int redone = 0; while (s.redo (0)) { ++redone; r.settle(); }
    check (redone == 6 && std::abs (d.strip.lengthInches() - 33) < 1e-3, "and redone", redone, 6);
    d.markA = 5; d.markB = 5.5; check (! s.loopOut (0, 45, why) && why.isNotEmpty(), "a half-inch loop is refused");
    d.markB = 12.5; check (s.loopOut (0, 45, why) && d.strip.isLoop(), "7.5 inch loop"); r.settle();
    d.markA = 6; d.markB = 7; check (s.cutOut (0, 45) && d.strip.isLoop(), "cutting a loop leaves a loop"); near (d.strip.lengthInches(), 6.5, 1e-3, "   one inch shorter");
    s.takeOffShelf (0); const auto left = s.shelf.size(); check (s.restoreToShelf() && s.shelf.size() == left + 1, "a tape taken off the shelf can be put back");

    // beforeSound on awkward tapes.
    check (edits::beforeSound (Strip::blank (10), 5, 45) == 5, "blank tape: stays put");
    const double q = edits::beforeSound (fromAudio (x, sr, 15), 15, 45); check (q >= 12 && q <= 18, "continuous noise: stays within reach", q, 15);

    // A dub is one generation: right length, right place, slightly noisier.
    Audio c ((size_t) (sr * 0.5), 0.0f); for (size_t i = 0; i < 4800; ++i) c[9600 + i] = 0.4f * (float) std::sin (2 * pi * 1000 * (double) i / sr);
    for (double ips : { 7.5, 15.0, 30.0 })
    {
        const auto t = edits::dub (fromAudio (c, sr, 15), ips, 15, s.soundSettings());
        near (t.lengthInches(), 7.5 * 15 / ips, 0.01, "dub at " + juce::String (ips) + " ips: length");
        const auto e = edits::envelope (t, 0, t.lengthInches()); size_t k = 0; while (k < e.size() && e[k] < 0.1f) ++k;
        near ((double) k / 100, 3.0 * 15 / ips, 0.03, "   sound begins at, inches");
    }
}

/** The other tape machines: speeds, run-up, character, and what a project keeps. */
static void kindsOfMachine()
{
    juce::String why, error;
    Audio tone ((size_t) (sr * 40)); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.4f * (float) std::sin (2 * pi * 500 * (double) i / sr);
    const auto reel = fromAudio (tone, sr, 15);
    {
        Room r; auto& s = r.studio; auto& d = s.decks[0]; s.wow = s.flutter = 0;
        s.load (0, reel, "Tone", "Load"); r.settle();
        const auto pitch = [&] (int kind, double nominal, float semitones, double wait) { r.press (0, Transport::stop); r.run (2); s.setKind (0, kind, nominal, why); d.semitones = semitones; s.playFrom (0, 0); r.run (wait); const auto x = r.listen (0.5); return loudestPitch (x, 0, x.size(), 60, 1100); };

        // The Motosacoche: only 15 inches a second, and fifteen seconds to reach it.
        s.setKind (0, motosacoche, 7.5, why); check (d.nominal == 15, "a Motosacoche has only one speed");
        d.goTo = 0.0; r.press (0, Transport::play); r.run (1); const double early = d.speed; r.run (6.5); const double half = d.speed; r.run (7.5);
        check (early > 2 && early < 6, "Motosacoche after 1 s, ips", early, 4); check (half > 12 && half < 14.5, "   after 7.5 s", half, 13.5); near (d.speed, 15, 0.2, "   after 15 s, up to speed");
        r.press (0, Transport::stop); r.run (1); check (std::abs (d.speed) < 0.1, "   and stops within a second", d.speed);
        d.goTo = 300.0; r.press (0, Transport::windBack); r.run (8); near (d.place, 0, 2, "   winds back to the start, inches"); check (d.transport == 0, "   where it stops");

        // The Reflectograph: any speed from 3 to 8, and no other.
        near (pitch (reflectograph, 15, 0, 3), 250, 2, "Reflectograph with the knob in the middle: 7.5 ips"); near (pitch (reflectograph, 15, -12, 3), 125, 1.5, "   an octave down: 3.75");
        near (pitch (reflectograph, 15, -24, 3), 100, 1.5, "   never slower than 3"); near (pitch (reflectograph, 15, 12, 3), 500 * 8 / 15.0, 2, "   nor faster than 8");
        for (int k : { philips, ferrograph, btr2 }) { near (pitch (k, 7.5, 0, 3), 250, 2, juce::String (KindOfMachine::of (k).name) + " at 7.5"); near (pitch (k, 15, 0, 3), 500, 4, "   and at 15"); }
        r.press (0, Transport::stop); r.settle(); d.semitones = 0;

        r.record (0, true); check (! s.setKind (0, btr2, 15, why), "not changed while recording: " + why); r.record (0, false); r.settle();
    }

    // Each has its own noise and steadiness.
    const auto hiss = [&] (int kind)
    {
        Room r; auto& s = r.studio; s.setKind (0, kind, 15, why); s.decks[0].nominal = (float) KindOfMachine::of (kind).fast; r.record (0, true); r.press (0, Transport::play); r.run (kind == motosacoche ? 24 : 5);
        r.record (0, false); r.press (0, Transport::stop); r.settle(); const double end = s.decks[0].place; s.playFrom (0, end * 0.4); r.run (1); return 20 * std::log10 (rms (r.listen (0.8)));
    };
    const double standard = hiss (philips); near (hiss (ferrograph) - standard, 3, 1, "a Ferrograph hisses more than a Philips, dB"); near (hiss (btr2) - standard, -3, 1, "and a BTR/2 less, dB");
    {
        Room r; auto& s = r.studio; const auto a = s.soundSettings(), b = s.soundSettings (0);
        check (a.sound.hissDb == b.sound.hissDb && a.sound.ceiling == b.sound.ceiling && a.sound.gapUm == b.sound.gapUm && a.wow == b.wow && a.flutter == b.flutter && a.startSeconds == b.startSeconds && a.stopSeconds == b.stopSeconds, "a Philips is exactly the machine it was before");
        s.tapeSound = false; s.setKind (0, ferrograph, 15, why); check (s.soundSettings (0).sound.clean && s.soundSettings (0).wow == 0 && s.soundSettings (0).flutter == 0, "with Tape sound off, every kind is clean");
    }

    // Saving, and projects from before there was a choice.
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-kinds", "");
    Room a; a.studio.setKind (0, reflectograph, 7.5, why); a.studio.setKind (1, btr2, 7.5, why); a.studio.setKind (2, motosacoche, 15, why); check (a.studio.save (dir, error), "saved " + error);
    Room b; auto& o = b.studio; check (o.open (dir, error) && o.decks[0].kind == reflectograph && o.decks[0].nominal == 7.5f && o.decks[1].kind == btr2 && o.decks[1].nominal == 7.5f && o.decks[2].kind == motosacoche, "the machines return with the project " + error);
    const auto file = dir.getChildFile ("project.xml"); auto xml = juce::parseXML (file); for (auto* e : xml->getChildWithTagNameIterator ("machine")) e->removeAttribute ("kind"); xml->writeTo (file);
    check (o.open (dir, error) && o.decks[0].kind == philips && o.decks[0].nominal == 7.5f && o.decks[2].kind == philips, "an older project opens with three Philips machines");
    o.reset(); dir.deleteRecursively();
}

static void files()
{
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-test", "");
    juce::String error;
    {
        Room r; auto& s = r.studio;
        Audio x ((size_t) sr); Noise n (4); for (auto& v : x) v = 0.9f * n.next();
        const auto noise = fromAudio (x, sr, 15);
        s.load (0, Strip::join (noise, Strip::blank (100)), "Noise & blank", "Load"); s.load (1, noise.looped(), "Loop", "Load"); r.settle();
        s.putOnShelf (noise.piece (1000, 9000), juce::String::fromUTF8 ("Pi\xc3\xa8" "ce <1>"), "notes \"quoted\"");
        s.decks[0].markA = 1.5; s.decks[2].semitones = -7; s.decks[1].nominal = 7.5f; s.spacing = 20;
        check (s.save (dir, error), "project saved " + error); check (! s.changedSinceSave, "nothing left unsaved");
        const int count = dir.getNumberOfChildFiles (juce::File::findFiles);
        dir.getChildFile ("my own recording.wav").replaceWithText ("keep me");
        dir.getChildFile ("shelf1-old-idea.wav").replaceWithText ("keep me too");
        juce::Thread::sleep (5); check (s.save (dir, error), "saved again");
        check (dir.getNumberOfChildFiles (juce::File::findFiles) == count + 2, "old tapes tidied away, other files left alone", dir.getNumberOfChildFiles (juce::File::findFiles), count + 2);

        Room q; auto& o = q.studio;
        check (o.open (dir, error), "project opened " + error); q.settle();
        check (o.decks[0].strip.samples() == s.decks[0].strip.samples() && o.decks[1].strip.samples() == s.decks[1].strip.samples()
               && o.shelf[0].strip.samples() == s.shelf[0].strip.samples(), "every tape is identical, sample for sample");
        check (o.decks[1].strip.isLoop() && ! o.decks[0].strip.isLoop() && o.decks[1].nominal == 7.5f && o.spacing == 20 && o.decks[2].semitones == -7
               && o.decks[0].markA == 1.5 && o.shelf[0].name == s.shelf[0].name && o.shelf[0].notes == s.shelf[0].notes, "settings, names and marks return");

        // A project with a missing tape must fail without disturbing the session.
        for (auto& f : dir.findChildFiles (juce::File::findFiles, false, "machine2-*.wav")) f.deleteFile();
        o.decks[0].name = "Still here";
        check (! o.open (dir, error) && error.contains ("machine2") && o.decks[0].name == "Still here", "missing tape is reported and the session kept: " + error.fromLastOccurrenceOf ("\\", false, false));
        check (! Studio::writeTape (dir.getChildFile ("b.wav"), Strip::blank (5), 15, error), "blank tape is not exported: " + error);
        check (Studio::writeTape (dir.getChildFile ("n.wav"), noise, 15, error), "tape exported");
        Strip back; check (Studio::readAudio (dir.getChildFile ("n.wav"), back, error), "and imported"); near (back.lengthInches(), 15, 0.01, "same length, inches");
        check (! Studio::readAudio (dir.getChildFile ("my own recording.wav"), back, error), "not audio: " + error);
    }
    dir.deleteRecursively();

    // The user's own reference recordings, if present: MP3s in both mono and stereo.
    for (auto& f : juce::File ("E:\\Claude\\Radiophonic").findChildFiles (juce::File::findFiles, false, "*.mp3"))
    {
        if (f.getSize() > 1000000) continue;
        Strip t; const auto t0 = juce::Time::getMillisecondCounterHiRes();
        check (Studio::readAudio (f, t, error) && t.lengthInches() > 100, "MP3 imported: " + f.getFileName().substring (0, 30) + ", seconds of sound", t.lengthInches() / 15);
        std::cout << "      took " << (juce::Time::getMillisecondCounterHiRes() - t0) / 1000 << " s\n";
    }
}

/** The tape sound knobs, set through the same named controls as the window and MIDI use. */
static void character()
{
    struct Knobs { float hiss, saturation, wow, flutter; };
    const auto take = [] (Knobs k, float level)          // records a tone, then plays the tape back
    {
        Room r; auto& s = r.studio;
        const auto set = [&] (const char* id, float v) { *s.controls.at (id).value = v; };
        set ("hiss", k.hiss); set ("saturation", k.saturation); set ("wow", k.wow); set ("flutter", k.flutter);
        r.microphone = [level] (int64_t i) { return level * (float) std::sin (2 * pi * 1000 * (double) i / sr); };
        s.decks[0].level = 0.5f;          // clear of the monitor output's own limiter
        r.record (0, true); r.press (0, Transport::play); r.run (3);
        r.record (0, false); r.press (0, Transport::stop); r.settle();
        r.microphone = nullptr; s.decks[0].goTo = 8.0; r.press (0, Transport::play); r.run (0.7);
        return r.listen (1.4);
    };
    const auto tone = [] (const Audio& x) { return levelAt (x, 1000, 0, x.size()); };
    const auto third = [&] (const Audio& x) { return 100 * levelAt (x, 3000, 0, x.size()) / tone (x); };
    // How much the pitch wanders: spread of the time between upward zero crossings, averaged over 10 cycles.
    const auto wander = [] (const Audio& x)
    {
        std::vector<double> at;
        for (size_t i = 1; i < x.size(); ++i) if (x[i - 1] < 0 && x[i] >= 0) at.push_back ((double) i - x[i] / (x[i] - x[i - 1]));
        double lo = 1e9, hi = 0;
        for (size_t i = 10; i < at.size(); ++i) { lo = std::min (lo, at[i] - at[i - 10]); hi = std::max (hi, at[i] - at[i - 10]); }
        return 100 * (hi - lo) / (hi + lo);
    };

    const auto none = take ({ -90, 0, 0, 0 }, 0.6f), usual = take ({ -90, 1, 0, 0 }, 0.6f), heavy = take ({ -90, 6, 0, 0 }, 0.6f);
    check (third (none) < 0.02, "saturation 0%: no third harmonic, percent", third (none));
    check (third (usual) > 0.3 && third (usual) < 3, "saturation 100%: a little", third (usual), 1);
    check (third (heavy) > 10, "saturation 600%: a lot", third (heavy), 10);
    check (tone (heavy) < 0.7 * tone (none), "   and loud sounds are squashed", tone (heavy), tone (none));
    const auto quietNone = take ({ -90, 0, 0, 0 }, 0.02f), quietHeavy = take ({ -90, 6, 0, 0 }, 0.02f);
    near (tone (quietHeavy) / tone (quietNone), 1, 0.02, "   but quiet sounds keep their level");

    const double off = rms (take ({ -90, 1, 0, 0 }, 0)), low = rms (take ({ -62, 1, 0, 0 }, 0)), high = rms (take ({ -42, 1, 0, 0 }, 0));
    check (off < 1e-6, "hiss fully down is silent", off);
    near (20 * std::log10 (high / low), 20, 0.5, "hiss up 20 dB is 20 dB louder");

    check (wander (none) < 0.01, "no wow or flutter: steady, percent", wander (none));
    const double w = wander (take ({ -90, 0, 0.01f, 0 }, 0.3f)), f = wander (take ({ -90, 0, 0, 0.005f }, 0.3f));
    check (w > 0.3, "wow alone moves the pitch, percent", w); check (f > 0.3, "flutter alone moves the pitch, percent", f);

    // Saved with a project; a project from before these knobs opens with the standard tape.
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-character", "");
    juce::String error;
    Room a; a.studio.saturation = 3; a.studio.flutter = 0.002f; a.studio.hiss = -50; a.studio.wow = 0.004f;
    check (a.studio.save (dir, error), "saved " + error);
    Room b; auto& o = b.studio;
    check (o.open (dir, error) && o.saturation == 3 && std::abs (o.flutter - 0.002f) < 1e-7f && o.hiss == -50 && std::abs (o.wow - 0.004f) < 1e-7f, "all four return with the project");
    const auto file = dir.getChildFile ("project.xml"); auto xml = juce::parseXML (file);
    for (const char* id : { "saturation", "flutter" }) xml->removeChildElement (xml->getChildByAttribute ("id", id), true);
    xml->writeTo (file);
    check (o.open (dir, error) && o.saturation == 1 && o.flutter == 0.0004f, "older project opens with the standard tape");
    dir.deleteRecursively();
}

/** The plan's test for phase 5: tune the bank, play it, and make tapes from every source. */
static void soundSources()
{
    Room r; auto& s = r.studio; auto& b = s.bench; juce::String why; s.tapeSound = false; b.drift = 0; b.monitor = 1;
    // Which key plays what.
    using P = std::pair<int, int>;
    check (b.unitNow() == SourceControls::extended && b.circuitFor (61) == P (1, 0), "black keys play from the start"); s.setUnit (SourceControls::second);
    check (b.unitNow() == SourceControls::second && b.circuitFor (60) == P (0, 0) && b.circuitFor (64) == P (2, 0) && b.circuitFor (72) == P (7, 0) && b.circuitFor (61).first < 0, "eight circuits on the white keys");
    check (b.circuitFor (76) == P (2, 1) && b.circuitFor (48) == P (0, -1), "other octaves reach the same oscillators"); b.octaves = 0; check (b.circuitFor (76).first < 0, "   unless switched off"); b.octaves = 1;
    near (b.oscillator[5].hz(), 440, 0.01, "tuned with A at 440");
    s.setUnit (SourceControls::extended); near (b.oscillator[9].hz(), 440, 0.01, "all twelve keys: the scale moves to fit"); check (b.circuitFor (61) == P (1, 0) && b.circuitFor (72) == P (0, 1), "black keys play, and the top C");
    s.tune (Studio::pythagorean); near (b.oscillator[7].hz() / b.oscillator[0].hz(), 1.5, 1e-5, "Pythagorean fifth"); check (s.tuning() == Studio::pythagorean, "   recognised"); s.tune (Studio::just); near (b.oscillator[4].hz() / b.oscillator[0].hz(), 1.25, 1e-5, "just third");
    b.oscillator[3].tune (333.3); check (s.tuning() == Studio::own, "tuned by hand"); s.setUnit (SourceControls::first); near (b.oscillator[3].hz(), 333.3, 0.01, "changing unit leaves hand tuning alone"); s.tune (Studio::equal); s.untune(); near (b.oscillator[3].hz(), 333.3, 0.01, "and it can be brought back");
    s.setUnit (SourceControls::extended); s.tune (Studio::equal);

    // Play a chord, record it, and compare what is on the tape.
    s.decks[0].source = (int) Source::keying; s.decks[0].inputGain = 1; for (auto& d : b.decay) d = 2;
    r.record (0, true); r.press (0, Transport::play); r.run (0.5); for (int n : { 60, 64, 67 }) s.playKey (n, true); const auto live = r.listen (1); check (s.isCircuitSounding (4) && ! s.isCircuitSounding (3), "the keys down are shown");
    for (int n : { 60, 64, 67 }) s.playKey (n, false); r.run (1); check (! s.isCircuitSounding (4), "notes end"); r.record (0, false); r.press (0, Transport::stop); r.settle();
    for (double hz : { 261.63, 329.63, 392.0 }) check (levelAt (live, hz, 10000, 32768) > 0.2, "heard while recording", levelAt (live, hz, 10000, 32768));
    s.playFrom (0, 0); const auto back = r.listen (2.5); r.press (0, Transport::stop); r.settle(); for (double hz : { 261.63, 329.63, 392.0 }) near (levelAt (back, hz, 48000, 32768) / 0.8, levelAt (live, hz, 10000, 32768), 0.01, "and the same on the tape");
    check (levelAt (back, 311.13, 48000, 32768) < 0.001, "nothing else on it");
    // While recording, the replay head is kept off the loudspeakers, or every note would be heard twice.
    r.record (0, true); r.press (0, Transport::play); r.run (0.5); s.playKey (60, true); r.run (0.5); s.decks[0].level = 1; const double one = rms (r.listen (0.5)); near (one, 0.5 * 0.7 / std::sqrt (2.0), 0.01, "one note at one level while recording"); s.releaseKeys (true); r.record (0, false); r.press (0, Transport::stop); r.settle();

    // Every source reaches its own place on the menu, and "all" is their sum.
    b.wobOn = 1; b.noiseOn = 1; b.oscillator[11].steady = 1;
    for (auto src : { Source::keying, Source::oscillators, Source::wobbulator, Source::noise, Source::gunfire, Source::allSources })
    {
        s.decks[1].source = (int) src; s.playKey (60, true); s.fire (true); s.decks[1].inputMeter = 0; r.run (0.2); check (s.decks[1].inputMeter > 0.05f, "source " + juce::String ((int) src) + " arrives", s.decks[1].inputMeter); s.fire (false); s.releaseKeys (true); r.run (1.2);
        if (src == Source::keying || src == Source::gunfire) check (s.decks[1].inputMeter < 0.02f, "   and only that one", s.decks[1].inputMeter);
    }
    b.wobOn = 0; b.noiseOn = 0; b.oscillator[11].steady = 0; r.run (0.1); check (rms (r.listen (0.2)) < 1e-6, "all off is silent", rms (r.heard));
    for (int i = 0; i < 2000; ++i) s.playKey (60 + i % 12, i % 2 == 0);                                                   // far more than the queue holds, with no audio running
    s.releaseKeys (true); r.run (0.1); s.releaseKeys (true); r.run (0.5); check (rms (r.listen (0.2)) < 1e-6, "a flood of keys does no harm", rms (r.heard));

    // Saved with the project; older projects open with everything at rest.
    b.oscillator[2].tune (1234.5); b.oscillator[2].square = 1; b.oscillator[2].label = "Wind"; b.decay[4] = 11; b.attack[4] = 2; b.feed[4] = 7; b.gunRicochet = 1; s.decks[2].source = (int) Source::allSources; check (b.wobKind() == 1, "a new session has the 1022 engine"); b.wobShape = 4;
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-sources", ""); juce::String error; check (s.save (dir, error), "saved " + error);
    Room q; auto& o = q.studio; check (o.open (dir, error), "opened " + error); const auto& c = o.bench; near (c.oscillator[2].hz(), 1234.5, 0.01, "tuning returns");
    check (c.oscillator[2].square == 1 && c.oscillator[2].label == "Wind" && c.decay[4] == 11 && c.attack[4] == 2 && c.feed[4] == 7 && c.gunRicochet == 1 && c.unitNow() == SourceControls::extended && o.decks[2].source == (int) Source::allSources, "and everything else"); check (c.wobKind() == 4, "the shape of the wobble too");
    const auto file = dir.getChildFile ("project.xml"); auto xml = juce::parseXML (file); juce::Array<juce::XmlElement*> gone;
    for (auto* e : xml->getChildIterator()) { const auto id = e->getStringAttribute ("id"); if (e->hasTagName ("oscillator") || id.startsWith ("osc") || id.startsWith ("key") || id.startsWith ("wob") || id.startsWith ("gun") || id.startsWith ("noise") || id.startsWith ("sources")) gone.add (e); } for (auto* e : gone) xml->removeChildElement (e, true); xml->writeTo (file);
    check (gone.size() > 100 && o.open (dir, error) && c.unitNow() == SourceControls::extended && c.oscillator[2].label.isEmpty() && std::abs (c.oscillator[9].hz() - 440) < 0.01, "a project from before the sources opens too"); check (c.wobKind() == 0 && ! c.settings().wobbulator.shape, "and an older project keeps its own wobbulator"); dir.deleteRecursively();
}

/** The plan's test for phase 6: any source reaches any treatment and back to tape, including round a loop. */
static void treating()
{
    Room r; auto& s = r.studio; auto& t = s.treat; auto& b = s.bench; s.tapeSound = false; b.drift = 0; b.monitor = 1; t.monitor = 1; b.wobDial = (float) (std::log (1000.0 / 20) / std::log (1000.0)); b.wobDepth = 0; b.wobLevel = 0.2f;
    // Every jack into every socket. A ring modulator needs a signal as well as a carrier.
    r.microphone = [] (int64_t i) { return 0.4f * (float) std::sin (2 * pi * 500 * (double) i / sr); }; b.wobOn = 1; b.noiseOn = 1; for (auto& o : b.oscillator) { o.steady = 1; } t.speed = 0.9f; for (auto& x : t.high) x = 1;
    r.press (0, Transport::play); s.load (0, edits::copy (fromAudio (Audio (48000 * 2, 0.0f), sr, 15), 0, 30, 90), "x", "x"); int dead = 0; juce::String which;
    Audio tone (96000); for (size_t i = 0; i < tone.size(); ++i) tone[i] = 0.4f * (float) std::sin (2 * pi * 600 * (double) i / sr); for (int m = 0; m < 3; ++m) { s.load (m, fromAudio (tone, sr, 15).looped(), "Tone", "x"); r.press (m, Transport::play); } r.run (1);
    std::vector<float> plugin (512, 0.1f); for (size_t i = 0; i < plugin.size(); i += 2) plugin[i] = -0.1f; for (auto& p : s.rackAudio) p = plugin.data();
    { auto longer = fromAudio (tone, sr, 15); for (int i = 0; i < 6; ++i) longer = Strip::join (longer, longer); s.putOnShelf (longer, "Long tone", ""); for (int i = 0; i < 8; ++i) s.shelfToTrack (0, i); r.settle(); s.moveEight (Transport::play); r.run (0.5); }
    // Something in every group and both echoes, so that the console's outputs carry sound too.
    for (int c : { 0, 8, 9 }) { s.desk.source[(size_t) c] = (float) Source::wobbulator; s.desk.fader[(size_t) c] = 0.75f; s.desk.echo[(size_t) c] = 4; } s.desk.chain[8] = 1; s.desk.route[9] = 1; r.run (0.5);
    for (int from = 1; from < jacks; ++from) for (int to = 0; to < sockets; to += to >= intoPalace ? 7 : 1)
    {
        const auto src = (Source) from; if (isTreatment (src) || src == Source::input2 || src == Source::inputs) continue;            // those are covered below; the room has one microphone
        for (auto& c : t.cord) c = 0; if (to == intoCarrier1) s.plug (intoRing1, Source::wobbulator); if (to == intoCarrier2) s.plug (intoRing2, Source::wobbulator);
        s.plug (to, src); const int unit = TreatmentControls::unitOf (to); s.decks[2].source = (int) Source::filter1 + unit; if (src == Source::gunfire) s.fire (true); if (src == Source::keying) s.playKey (69, true); s.decks[2].inputMeter = 0; r.run (0.12); if (! (s.decks[2].inputMeter > 0.003f)) { ++dead; which << from << ">" << to << " "; } s.fire (false); if (src == Source::keying) s.releaseKeys (true);
    }
    check (s.eight.reel.transport == (int) Transport::play, "the eight-track ran throughout"); s.moveEight (Transport::stop); r.run (1);
    check (dead == 0, "every source reaches every treatment, and a tape machine beyond it " + which, dead); s.rackAudio = {}; s.releaseKeys (true); s.desk.reset(); r.run (2);
    for (auto& c : t.cord) c = 0; b.wobOn = 0; b.noiseOn = 0; for (auto& o : b.oscillator) o.steady = 0; for (auto& d : s.decks) d.transport = 0; for (auto& x : t.high) x = 0; r.settle(); b.wobOn = 1; r.microphone = nullptr;

    // Plugging in takes the source off the loudspeakers, and a chain adds no delay.
    const double alone = levelAt (r.listen (1), 1000, 10000, 32768); near (alone, 0.2, 0.005, "the wobbulator alone"); s.plug (intoResponse, Source::wobbulator); r.run (0.2); near (levelAt (r.listen (1), 1000, 10000, 32768), 0.2, 0.005, "through a flat treatment it is heard once");
    s.plug (intoFilter1, Source::response); s.plug (intoFilter2, Source::filter1); r.run (0.2); near (levelAt (r.listen (1), 1000, 10000, 32768), 0.2, 0.005, "and once at the end of a chain"); t.untreated = 1; r.run (0.2); near (levelAt (r.listen (1), 1000, 10000, 32768), 0.4, 0.005, "Untreated adds the original, exactly in step"); t.untreated = 0; t.low[1] = 9; r.run (0.2); check (levelAt (r.listen (1), 1000, 10000, 32768) < 0.005, "and the filter at the end works", levelAt (r.heard, 1000, 10000, 32768)); t.low[1] = 0;
    // A loop of cords: mixer to response to filter and back into the mixer, with the wobbulator let in for a moment.
    for (auto& c : t.cord) c = 0; b.wobOn = 0; s.plug (intoResponse, Source::mixer); s.plug (intoFilter1, Source::response); s.plug (intoMixer + 1, Source::filter1); s.plug (intoMixer, Source::wobbulator); t.responsePitch = 0.5f; r.run (0.5);
    const auto round = [&] (float back) { t.mix[1] = 0; r.run (0.3); t.mix[1] = back; b.wobOn = 1; r.run (0.1); b.wobOn = 0; const double first = rms (r.listen (0.03)); r.run (1.5); return std::make_pair (first, rms (r.listen (0.3))); };
    t.responseGain = 0; const auto calm = round (0.9f); check (calm.first > 1e-3 && calm.second < 0.05 * calm.first, "below unity gain a loop rings and dies away", calm.first, calm.second);
    t.responseGain = 12; const auto wild = round (0.9f); check (wild.second > 0.1 && wild.second < 1, "above it the loop howls, and stays bounded", wild.second);
    for (float x : r.heard) if (std::abs (x) > 0.981f) { check (false, "the monitor limiter holds", x); break; }
    // Through tape: machine 1's replay, filtered, back to its own record head.
    for (auto& c : t.cord) c = 0; t.responseGain = 0; r.run (0.5); check (rms (r.listen (0.2)) < 1e-6, "silent once unplugged", rms (r.heard)); juce::String why; s.tapeSound = true; t.mix[1] = 1; s.load (0, Strip::blank (Studio::reelInches), "Blank", "x"); s.load (1, fromAudio (tone, sr, 15), "Tone", "x"); r.settle(); s.plug (intoResponse, Source::machine1); s.plug (intoLimiter, Source::none); s.decks[0].source = (int) Source::response; s.decks[0].hearInput = true; t.responsePitch = 0.5f; t.responseGain = 12; s.setRecord (0, true, why); r.press (0, Transport::play); r.run (0.2); const double hiss = rms (r.listen (0.1)); check (hiss < 0.05, "   starting near silence", hiss); r.run (5); const double howl = rms (r.listen (1)); check (howl > 0.05 && howl < 1.5, "a loop through a treatment and tape builds up from hiss alone, bounded", howl); s.tapeSound = false; s.setRecord (0, false, why); r.press (0, Transport::stop); t.responseGain = 0; r.settle();

    // A treated microphone stays off the loudspeakers until asked for, but reaches the tape.
    for (auto& c : t.cord) c = 0; s.decks[0].source = 0; r.microphone = [] (int64_t i) { return 0.4f * (float) std::sin (2 * pi * 500 * (double) i / sr); }; s.patch (Studio::dalek); r.run (0.3); check (rms (r.listen (0.3)) < 1e-4, "a treated microphone is not heard at first", rms (r.heard)); s.decks[2].source = (int) Source::limiter; s.decks[2].inputMeter = 0; r.run (0.3); check (s.decks[2].inputMeter > 0.1f, "but can be recorded", s.decks[2].inputMeter); t.hearInputs = 1; r.run (0.3); r.listen (1); check (levelAt (r.heard, 470, 10000, 32768) > 0.05 && levelAt (r.heard, 500, 10000, 32768) < 0.02, "a Dalek: sidebands, no original", levelAt (r.heard, 470, 10000, 32768), levelAt (r.heard, 500, 10000, 32768));
    s.swapCords(); check (t.plugged (intoRing1) == Source::none, "the cords before can be brought back"); s.swapCords(); check (t.plugged (intoRing1) == Source::input1, "   and exchanged again"); r.microphone = nullptr;
    // Twelve oscillators round the Crystal Palace, with none of them switched to STEADY.
    s.patch (Studio::bankThroughPalace); t.speed = 0.6f; r.run (0.5); r.listen (3); check (rms (r.heard) > 0.05, "the bank goes round the Crystal Palace", rms (r.heard)); check (s.palaceSpeed > 0.5, "   and its motor turns", s.palaceSpeed);

    t.low[0] = 5; t.band[3] = 0.25f; t.beats = 3; const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-treat", ""); juce::String error; check (s.save (dir, error), "saved " + error); Room q; auto& o = q.studio; check (o.open (dir, error), "opened " + error);
    check (o.treat.plugged (intoPalace + 15) == (Source) ((int) Source::oscillator1 + 7) && o.treat.low[0] == 5 && o.treat.band[3] == 0.25f && o.treat.beats == 3 && o.decks[2].source == (int) Source::limiter, "cords and settings return"); dir.deleteRecursively();
}

/** The plan's test for phase 7: a mix of several tapes can be performed and recorded to a master tape. */
static void console()
{
    Room r; auto& s = r.studio; auto& c = s.desk; auto& b = s.bench; juce::String why; s.tapeSound = false; b.drift = 0; b.monitor = 1; s.treat.monitor = 1;
    b.wobDial = (float) (std::log (1000.0 / 20) / std::log (1000.0)); b.wobDepth = 0; b.wobLevel = 0.2f; b.wobOn = 1; const float unity = ConsoleControls::unity;
    const auto at = [&] (double hz) { r.run (0.3); return levelAt (r.listen (0.8), hz, 4800, 32768); }; const auto plug = [&] (int ch, Source x, float fader) { c.source[(size_t) ch - 1] = (float) x; c.fader[(size_t) ch - 1] = fader; };
    near (at (1000), 0.2, 0.003, "nothing plugged into the console: heard as before");
    plug (14, Source::wobbulator, 0); check (at (1000) < 1e-5, "plugged in with its fader down: silent", rms (r.heard)); c.fader[13] = unity; near (at (1000), 0.2, 0.001, "at the line-up mark: the same level"); s.treat.untreated = 1; near (at (1000), 0.4, 0.001, "   exactly in step with the original"); s.treat.untreated = 0;
    c.fader[13] = 1; near (at (1000), 0.2 * std::pow (10, 0.5), 0.01, "10 dB in hand"); c.fader[13] = unity;
    c.group[1] = 0; check (at (1000) < 1e-5, "group 2's fader governs it"); c.route[13] = 1; near (at (1000), 0.2, 0.001, "switched to group 3"); c.route[13] = 2; c.group[2] = 0; near (at (1000), 0.2, 0.001, "switched straight to the main fader"); c.main = 0; check (at (1000) < 1e-5, "which governs everything"); c.main = unity; c.source[13] = 0;
    plug (1, Source::wobbulator, unity); near (at (1000), 0.2, 0.001, "channel 1 goes by group 1"); c.group[0] = 0; check (at (1000) < 1e-5, "   under its fader"); c.group[0] = unity; c.group1To = 1; check (at (1000) < 1e-5, "group 1 can pass through group 2, now closed"); c.group[1] = unity; near (at (1000), 0.2, 0.001, "   and open"); c.group1To = 0; c.group[2] = unity; plug (20, Source::wobbulator, unity); c.fader[0] = 0; near (at (1000), 0.2, 0.001, "channel 20 is independent"); c.source[19] = 0; c.fader[0] = unity;

    // The echo switch.
    c.echo[0] = 9; c.echoDevice[0] = echo::drum; c.echoReturn[0] = 0; check (at (1000) < 1e-5, "position 9: nothing but echo, and that is down"); c.echoReturn[0] = unity; check (at (1000) > 0.01, "echo up", at (1000)); c.group[0] = 0; r.run (4); check (rms (r.listen (0.3)) < 1e-4, "closing the group closes its echo too", rms (r.heard)); c.group[0] = unity; c.chain[0] = 1; c.echoReturn[0] = 0; check (at (1000) > 0.005, "the other chain", at (1000)); c.echoReturn[1] = 0; check (at (1000) < 1e-5, "   has its own fader"); c.echo[0] = 0; c.chain[0] = 0; for (auto& e : c.echoReturn) e = unity; r.run (6); near (at (1000), 0.2, 0.001, "position 0: all direct"); c.source[0] = 0; r.run (3);

    // Ordinary plugging: transparent until something is moved, and it can be taken back.
    b.wobOn = 0; s.normalPlugging(); b.wobOn = 1; near (at (1000), 0.2, 0.001, "normal plugging leaves levels alone, through group 3's filter"); s.treat.low[1] = 9; check (at (1000) < 0.005, "which can then be used"); s.treat.low[1] = 0; s.swapConsole(); check (c.plugged (15) == Source::none && s.treat.plugged (intoGroup1 + 2) == Source::none, "back to the plugging before"); s.swapConsole(); check (c.plugged (15) == Source::wobbulator, "and again"); b.wobOn = 0;

    // Microphones.
    r.microphone = [] (int64_t i) { return 0.2f * (float) std::sin (2 * pi * 500 * (double) i / sr); }; r.run (0.3); check (c.plugged (11) == Source::input1 && c.fader[11] == 0 && ! s.speakerMuted, "the microphone's fader starts closed"); plug (16, Source::wobbulator, unity); b.wobOn = 1; near (at (1000), 0.2, 0.001, "so the rest is heard"); c.fader[11] = unity; check (at (1000) < 1e-4 && s.speakerMuted, "opening it mutes the loudspeaker"); near (s.deskMeter, 0.4, 0.05, "   though the console still passes it"); s.treat.hearInputs = 1; near (at (500), 0.2, 0.002, "with headphones it can be heard"); s.treat.hearInputs = 0; c.fader[11] = 0; b.wobOn = 0; r.microphone = nullptr; r.run (0.5);

    // Line-up tone and dim.
    c.tone = 1; near (at (1000), 0.398, 0.004, "line-up tone, 8 dB below full"); r.run (0.4); near (s.deskVu, 0.398, 0.008, "   which is 0 on the VU meter"); c.tone = 0; r.run (0.1); check (s.deskVu > 0.03f && s.deskVu < 0.16f, "   and its needle takes a moment to fall", s.deskVu); r.run (0.7); check (s.deskVu < 0.001f, "   to rest", s.deskVu); c.tone = 1; r.run (0.3); c.dim = 1; near (at (1000), 0.0398, 0.001, "dimmed"); near (s.deskMeter, 0.398, 0.01, "   on the loudspeaker only"); c.dim = 0; c.tone = 0; r.run (0.3);

    // A cord from the console's output back into it.
    plug (4, Source::response, 1); s.plug (intoResponse, Source::console); c.tone = 1; r.run (0.2); c.tone = 0; r.run (3); const double howl = rms (r.listen (0.3)); check (howl > 0.05 && howl < 1, "a loop through the console howls, bounded", howl); c.source[3] = 0; s.plug (intoResponse, Source::none); r.run (2); check (rms (r.listen (0.2)) < 1e-5, "and stops when unplugged");

    // A performance: three tapes, started together, faded, with echo, on to a master tape.
    const double hz[] = { 440, 660, 880 }; for (int m = 0; m < 3; ++m) { Audio x (48000 * 5); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.2f * (float) std::sin (2 * pi * hz[m] * (double) i / sr); s.load (m, fromAudio (x, sr, 15), "Tone " + juce::String (m + 1), "x"); s.decks[(size_t) m].markA = s.decks[(size_t) m].markB = 1; } r.settle();
    s.cue (7); r.run (0.3); bool cued = true; for (auto& d : s.decks) cued = cued && std::abs (d.place - 1) < 0.01; check (cued, "all three cued to their marks", s.decks[2].place);
    c.fader[10] = 0; c.echo[8] = 3; c.echoDevice[0] = echo::plate; check (s.startMasterTape (why), "master tape running " + why); check (! s.startMasterTape (why), "only one at a time"); r.run (0.5); s.remoteStart (7); r.run (0.02); check (s.decks[0].place == s.decks[1].place && s.decks[1].place == s.decks[2].place && s.decks[0].place > 1, "remote start: all three at the same sample", s.decks[0].place); r.run (1.5);
    for (int i = 0; i <= 50; ++i) { c.fader[9] = unity * (1 - (float) i / 50); c.fader[10] = unity * (float) i / 50; r.run (0.02); } r.run (1); s.remoteStop (7); r.run (1.5); const auto tapes = s.shelf.size(); juce::String told; s.onMasterTape = [&] (juce::String n) { told = n; }; const double length = s.masterSeconds; s.stopMasterTape(); for (int i = 0; i < 20; ++i) r.run (0.03); check (s.shelf.size() == tapes + 1 && told == s.shelf.back().name && ! s.isMasterTapeRunning(), "the master is on the shelf as " + told);
    if (s.shelf.size() > tapes)
    {
        const auto& t = s.shelf.back().strip; near (t.lengthInches() / 15, length, 0.1, "as long as the performance, seconds"); auto x = t.samples(); const auto level = [&] (double f, double from) { double re = 0, im = 0; const size_t n = 48000, a0 = (size_t) (from * 96000); if (a0 + n > x.size()) return -1.0; for (size_t i = 0; i < n; ++i) { const double w = 2 * pi * f * (double) i / 96000, v = x[a0 + i] * (1 - std::cos (2 * pi * (double) i / (double) n)); re += v * std::cos (w); im += v * std::sin (w); } return 2 * std::sqrt (re * re + im * im) / (double) n; };
        check (level (440, 0) < 0.001, "it begins before the tapes", level (440, 0)); near (level (660, 1.2), 0.2, 0.01, "then machine 2 at its level"); check (level (880, 1.2) < 0.002, "with machine 3 faded out"); near (level (880, 3.4), 0.2, 0.01, "the crossfade as performed"); check (level (660, 3.4) < 0.002, "   both ways", level (660, 3.4)); check (level (440, 4.6) > 0.001, "and the plate rings on after the tapes stop", level (440, 4.6));
        s.load (0, t, "Master", "x"); r.settle(); check (s.canEdit (0), "it can be laced up and cut like any other tape");
    }
    check (s.startMasterTape (why) && s.isMasterTapeRunning(), "another"); juce::String error; const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-desk", ""); check (! s.save (dir, error) && error.contains ("master"), "saving waits for it: " + error); r.run (0.3); s.stopMasterTape(); for (int i = 0; i < 20; ++i) r.run (0.03);
    c.route[8] = 1; c.roomTime = 3; check (s.save (dir, error), "saved " + error); Room q; auto& o = q.studio; check (o.open (dir, error), "opened " + error); check (o.desk.plugged (8) == Source::machine1 && o.desk.route[8] == 1 && o.desk.echo[8] == 3 && o.desk.roomTime == 3 && o.treat.plugged (intoGroup1 + 1) == Source::filter1, "the console returns as it was");
    // A project from before there was a console.
    { const auto f = dir.getChildFile ("project.xml"); auto xml = juce::parseXML (f); for (auto* e = xml->getFirstChildElement(); e != nullptr;) { auto* next = e->getNextElement(); const auto id = e->getStringAttribute ("id"); if (e->hasTagName ("control") && (id.startsWith ("channel") || id.startsWith ("group") || id.startsWith ("echo") || id == "main.fader" || id.startsWith ("cord"))) xml->removeChildElement (e, true); e = next; } xml->writeTo (f); check (o.open (dir, error) && o.desk.plugged (8) == Source::none && o.desk.main == unity, "an older project opens with nothing plugged into the console"); }
    dir.deleteRecursively();
    s.startMasterTape (why); r.run (0.2); s.reset(); for (int i = 0; i < 20; ++i) r.run (0.03); check (s.shelf.empty() && ! s.isMasterTapeRunning(), "New throws away a master still running");
}

/** Unsaved work must survive the app vanishing, at any moment, without touching the user's own project. */
static void autosaving()
{
    const auto temp = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-auto", ""), base = temp.getChildFile ("Autosave"), own = temp.getChildFile ("My project");
    const auto same = [] (const Strip& a, const Strip& b) { return a.length() == b.length() && a.isLoop() == b.isLoop() && Studio::soundOn (a) == Studio::soundOn (b); };
    const auto sine = [] (double hz, double seconds) { Audio x ((size_t) (seconds * sr)); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.4f * (float) std::sin (2 * pi * hz * (double) i / sr); return x; };
    const auto tapesIn = [] (const juce::File& f) { return f.findChildFiles (juce::File::findFiles, false, "*.wav"); };
    Room r; auto& s = r.studio; juce::String error, problem; const auto first = fromAudio (sine (440, 1.0), sr, 15), second = fromAudio (sine (660, 0.5), sr, 15).looped();
    {
        Autosave a (s, base); a.seconds = 0; a.project = [&] { return own; };
        s.changedSinceSave = false; a.check(); a.wait(); check (! base.exists(), "nothing to save, nothing written");
        s.load (0, first, "One", "x"); check (s.save (own, error), "saved " + error); const auto before = own.getChildFile ("project.xml").loadFileAsString();
        s.load (1, second, "Two", "x"); s.hiss = -50; s.changedSinceSave = true; a.check(); a.wait(); check (a.leftovers().empty(), "a session does not offer itself"); check (a.note().startsWith ("Autosaved "), "it says so: " + a.note());
        check (own.getChildFile ("project.xml").loadFileAsString() == before && s.changedSinceSave, "the user's project is untouched, and still counts as unsaved");
        const auto dir = base.findChildFiles (juce::File::findDirectories, false)[0]; const auto files = tapesIn (dir); check (files.size() == 2, "a file for each tape with sound", files.size()); std::vector<juce::int64> times; for (auto& f : files) { f.setLastModificationTime (juce::Time (2020, 1, 1, 0, 0)); times.push_back (f.getLastModificationTime().toMilliseconds()); }
        s.hiss = -40; a.check(); a.wait(); bool kept = true; for (int i = 0; i < files.size(); ++i) kept = kept && files[i].getLastModificationTime().toMilliseconds() == times[(size_t) i]; check (kept, "tapes that have not changed are not written again");
        s.load (0, fromAudio (sine (220, 0.7), sr, 15), "One", "x"); a.check(); a.wait(); check (tapesIn (dir).size() == 2, "tapes no longer needed go", tapesIn (dir).size());
        // In the middle of a take.
        r.microphone = [] (int64_t i) { return 0.4f * (float) std::sin (2 * pi * 500 * (double) i / sr); }; s.decks[2].source = (int) Source::input1; check (r.record (2, true), "recording"); r.press (2, Transport::play); r.run (3); a.check(); a.wait(); check (s.decks[2].record, "recording goes on");
    }                                                      // the app vanishes here: nothing was tidied up
    {
        Room q; auto& o = q.studio; Autosave a (o, base); const auto found = a.leftovers(); check (found.size() == 1 && found[0].project == own, "the next session finds the work, and knows whose it is");
        if (! found.empty()) { check (o.open (found[0].folder, error), "it opens " + error); check (same (o.decks[1].strip, second) && o.hiss == -40, "with its tapes and knobs"); const auto take = Studio::soundOn (o.decks[2].strip); check (take.size() > (size_t) (2 * 96000) && rms (take) > 0.05, "and the take that was in progress, seconds", (double) take.size() / 96000); o.changedSinceSave = true; a.adopt (found[0]); check (a.leftovers().empty() && found[0].folder.isDirectory(), "its copy is kept until it is saved"); }
        a.seconds = 0; a.check(); a.wait(); check (o.save (own, error), "saved " + error); a.check(); a.wait(); check (base.findChildFiles (juce::File::findDirectories, false).isEmpty(), "then it goes"); check (a.note().isEmpty(), "and so does the note"); check (own.getChildFile ("project.xml").existsAsFile(), "the project stays");
        o.changedSinceSave = true; a.check(); a.wait(); check (base.findChildFiles (juce::File::findDirectories, false).size() == 1, "later changes are copied again"); a.clear();
    }                                                      // quitting straight after
    check (base.findChildFiles (juce::File::findDirectories, false).isEmpty(), "discarding clears it, even when quitting at once");
    {
        // Nowhere to write.
        const auto blocked = temp.getChildFile ("blocked"); blocked.replaceWithText ("a file, not a folder"); int told = 0; Autosave a (s, blocked); a.seconds = 0; a.onProblem = [&] (juce::String t) { ++told; problem = t; }; s.changedSinceSave = true; for (int i = 0; i < 3; ++i) { a.check(); a.wait(); } check (told == 1 && problem.startsWith ("Autosave failed"), "failure is reported once: " + problem, told); check (a.note().isEmpty(), "and is not called a success");
        // The usual pause between copies.
        Autosave b (s, temp.getChildFile ("slow")); b.check(); b.wait(); check (! temp.getChildFile ("slow").exists(), "not at every tick");
    }
    temp.deleteRecursively();
}

/** The eight-track (BBC Monograph 51, section 4.5). The plan's test for phase 8: a guide on track 1, each part recorded on 8
    while listening to it, copied to a free track, 8 cleared, and so on, with everything in step. */
static void eightTrack()
{
    Room r; auto& s = r.studio; auto& e = s.eight; juce::String why; s.wow = 0.002f; s.flutter = 0.001f;      // an unsteady machine must keep step too
    const auto free = [&] { for (int i = 0; i < 100; ++i) { bool all = e.reel.speed == 0; for (int t = 0; t < 8; ++t) all = all && s.isTrackFree (t); if (all) return true; r.run (0.02); } return false; };
    const auto rewind = [&] { s.moveEight (Transport::stop); r.run (0.4); const bool ok = free(); e.reel.goTo = 0.0; r.run (0.05); return ok; };
    const auto pass = [&] (int track, double seconds) { rewind(); check (track < 0 || s.armTrack (track, true, why), "armed " + why); s.moveEight (Transport::play); r.run (seconds); s.moveEight (Transport::stop); r.run (0.5); return free(); };
    const auto on = [&] (int t, double from, double seconds) { const auto a = inches (from); return e.track[(size_t) t].strip.piece (a, a + (int64_t) (seconds * 96000), 90, 90).samples(); };
    /** How many tape samples (1/6400 inch) b lies after a. */
    const auto apart = [] (const Audio& a, const Audio& b, int most)
    {
        const auto fit = [&] (int lag) { double sum = 0; for (size_t i = (size_t) most; i + (size_t) most < a.size(); i += 3) sum += (double) a[i] * b[(size_t) ((int64_t) i + lag)]; return sum; };
        int best = 0; double top = -1; for (int lag = -most; lag <= most; ++lag) if (const double v = fit (lag); v > top) { top = v; best = lag; }
        const double l = fit (best - 1), h = fit (best + 1), d = l - 2 * top + h; return best + (std::abs (best) < most && d != 0 ? 0.5 * (l - h) / d : 0.0);
    };
    const auto tone = [] (double hz, double seconds) { Audio x ((size_t) (seconds * sr)); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.3f * (float) std::sin (2 * pi * hz * (double) i / sr); return x; };
    Audio ticks (48000 * 5); { Noise n (77); for (size_t i = 0; i < ticks.size(); ++i) { static float y = 0; y += 0.3f * (n.next() - y); ticks[i] = y * (float) std::exp (-14 * std::fmod ((double) i / sr, 0.4 + 0.05 * (double) (i / 48000))); } }

    // Track 1: a rhythm from a loop on another machine. Both start together, from one button.
    check (e.track[0].source == (int) Source::machine1 && e.track[1].source == (int) Source::track8 && e.track[7].source == (int) Source::input1, "plugged ready for the method");
    s.load (0, fromAudio (ticks, sr, 15).looped(), "Rhythm", "x"); r.settle(); check (s.armTrack (0, true, why), "track 1 armed"); s.remoteStart (1 | 8); r.run (0.02); check (s.decks[0].place == e.reel.place && e.reel.place > 0, "START ALL: the loop and the eight-track at the same sample", e.reel.place, s.decks[0].place);
    r.run (4); s.remoteStop (1 | 8); r.run (0.5); check (free(), "track 1 is on the tape"); check (! e.track[0].record, "stopping takes it out of record"); const auto guide = on (0, 10, 2); check (rms (guide) > 0.02, "the guide", rms (guide)); s.decks[0].level = 0;

    // A player who hears the guide and plays exactly along. The interface delays what they hear, and what is heard of them.
    constexpr int delay = 2232; e.inputDelay = 1000; e.outputDelay = delay - 1000; s.master = 1; for (auto& t : e.track) t.level = 1;
    r.microphone = [&] (int64_t i) { const auto then = (int64_t) r.heard.size() + (i - r.clock) - delay; return then >= 0 && then < (int64_t) r.heard.size() ? r.heard[(size_t) then] : 0.0f; };
    r.heard.clear(); check (pass (7, 4), "a part on track 8"); near (apart (guide, on (7, 10, 2), 60), 0, 0.6, "it lies beside the guide it was played to, in 1/6400 inch");
    e.inputDelay = 0; e.outputDelay = 0; e.track[6].source = (int) Source::input1; r.heard.clear(); e.track[7].level = 0; check (pass (6, 4), "the same, not allowing for the interface"); near (apart (guide, on (6, 10, 2), 4600), 2.0 * delay, 3, "   would be late"); check (s.wipeTrack (6), "wiped"); e.track[6].source = (int) Source::track8; r.microphone = nullptr;

    // Copied to 2, directly; to 3 by way of a filter; to 4 by way of the whole console.
    check (pass (1, 4), "copied to track 2"); near (apart (on (7, 10, 2), on (1, 10, 2), 60), 0, 0.05, "exactly in step"); near (rms (on (1, 10, 2)) / rms (on (7, 10, 2)), 1, 0.05, "   at the same level");
    s.plug (intoResponse, Source::track8); e.track[2].source = (int) Source::response; check (pass (2, 4), "to track 3 through a treatment"); near (apart (on (7, 10, 2), on (2, 10, 2), 60), 0, 0.6, "   in step"); s.plug (intoResponse, Source::none);
    s.desk.source[7] = (float) Source::track8; s.desk.fader[7] = ConsoleControls::unity; e.track[3].source = (int) Source::console; check (pass (3, 4), "to track 4 through the console"); near (apart (on (7, 10, 2), on (3, 10, 2), 60), 0, 0.05, "   in step"); s.unplugConsole();
    { auto x = on (7, 10, 2); for (int again = 0; again < 3; ++again) { e.track[4].source = (int) Source::track8; e.track[7].source = (int) (Source) ((int) Source::track1 + 4); if (! pass (again % 2 == 0 ? 4 : 7, 4)) check (false, "pass"); } near (apart (x, on (4, 10, 2), 60), 0, 0.15, "still in step after going back and forth three times"); }

    // One head: a track is silent while it records, and the others play on.
    check (s.wipeTrack (7) && s.isTrackFree (7), "track 8 cleared, ready for the next part"); for (auto& t : e.track) t.level = 0; e.track[7].level = 1; e.track[7].source = (int) Source::wobbulator; s.bench.wobOn = 1; s.bench.monitor = 0; s.bench.wobLevel = 0.3f; r.run (0.5); s.wow = s.flutter = 0;
    rewind(); s.armTrack (7, true, why); s.moveEight (Transport::play); r.run (1); check (rms (r.listen (1)) < 1e-6, "no sound from a track that is recording", rms (r.heard)); s.moveEight (Transport::stop); r.run (0.5); free(); check (rms (on (7, 10, 0.5)) > 0.1, "but it is recorded");
    e.reel.goTo = 8.0; r.run (0.1); s.moveEight (Transport::play); r.run (0.6); near (rms (r.listen (0.3)), rms (on (7, 20, 0.3)), 0.01, "and plays back at its own level");

    // Dropping in and out, without a click.
    s.bench.wobOn = 0; { double step = 0; r.run (0.3); r.heard.clear(); s.armTrack (7, true, why); r.run (0.1); s.armTrack (7, false, why); r.run (0.3); for (size_t i = 1; i < r.heard.size(); ++i) step = std::max (step, (double) std::abs (r.heard[i] - r.heard[i - 1])); check (step < 0.06, "dropping in and out is smooth", step); } rewind();

    // Erasing. Only track 8 has a head for it.
    s.shelfToTrack (s.putOnShelf (fromAudio (tone (500, 4), sr, 15), "Tone", ""), 7); s.shelfToTrack ((int) s.shelf.size() - 1, 5); r.settle(); e.track[7].source = e.track[5].source = (int) Source::input2; near (rms (on (5, 20, 0.5)), 0.3 / std::sqrt (2.0), 0.01, "a tape from the shelf laid on a track");
    pass (7, 3); pass (5, 3); check (rms (on (7, 20, 0.5)) < 0.003, "recording silence on 8 erases it", rms (on (7, 20, 0.5))); check (rms (on (5, 20, 0.5)) > 0.03, "on 6 a ghost of the old sound stays", rms (on (5, 20, 0.5))); check (s.undoEight() && s.undoEight(), "both undone"); r.settle(); near (rms (on (5, 20, 0.5)), 0.3 / std::sqrt (2.0), 0.01, "   and back again"); near (rms (on (7, 20, 0.5)), 0.3 / std::sqrt (2.0), 0.01, "   both"); check (s.redoEight(), "redone"); r.settle(); check (rms (on (7, 20, 0.5)) < 0.003, "   the right one first"); s.undoEight(); r.settle(); e.eraseAll = true; pass (5, 3); check (rms (on (5, 20, 0.5)) < 0.003, "with erase heads on every track it goes completely"); e.eraseAll = false;
    { const auto tapes = s.shelf.size(); e.reel.markA = 10; e.reel.markB = 25; check (s.trackToShelf (7) && s.shelf.size() == tapes + 1, "a stretch of a track copied to the shelf"); near (s.shelf.back().strip.lengthInches(), 15, 0.001, "   A to B"); e.reel.markA = e.reel.markB = 0; check (! s.trackToShelf (6), "not from a blank track"); }

    // Speed, from nothing to 40 inches a second.
    const auto at = [&] (float ips) { e.speed = ips; rewind(); e.reel.goTo = 5.0; r.run (0.05); s.moveEight (Transport::play); r.run (0.6); const auto x = r.listen (0.3); s.moveEight (Transport::stop); return loudestPitch (x, 0, x.size(), 50, 2000); };
    near (at (30), 1000, 6, "twice the speed, twice the pitch"); near (at (40), 1333, 8, "40 inches a second"); near (at (3.75f), 125, 2, "a quarter"); e.speed = 0; rewind(); s.moveEight (Transport::play); r.run (1); near (e.reel.place, 0, 1e-6, "and at nothing it stands still"); e.speed = 15; r.run (1); check (e.reel.place > 8, "until it is turned up", e.reel.place); rewind();
    s.moveEight (Transport::windOn); r.run (1.5); check (e.reel.place > 25, "winds", e.reel.place); s.moveEight (Transport::windBack); r.run (6); near (e.reel.place, 0, 0.5, "and back to the start"); check (e.reel.transport == 0, "   where it stops"); e.reel.markA = e.reel.markB = 12; s.cue (8); r.run (0.3); near (e.reel.place, 12, 0.001, "CUE goes to its mark"); e.reel.markA = e.reel.markB = 0;

    // Even the shortest take must not be lost.
    e.track[6].source = (int) Source::noise; s.bench.noiseOn = 1; rewind(); s.moveEight (Transport::play); r.run (0.8); { Audio l (128); float* op[] = { l.data(), l.data() }; s.armTrack (6, true, why); for (int i = 0; i < 3; ++i) s.process (nullptr, 0, op, 2, 128); s.armTrack (6, false, why); for (int i = 0; i < 6; ++i) s.process (nullptr, 0, op, 2, 128); } r.run (0.3); rewind(); check (e.track[6].strip.usedLength() > 0, "a take of a few thousandths of a second is kept"); s.undoEight(); r.settle(); check (e.track[6].strip.usedLength() == 0, "   and can be undone"); s.bench.noiseOn = 0;

    // The mix: tracks 1 to 8 come up on channels 1 to 8.
    s.normalPlugging(); check (s.desk.plugged (0) == Source::track1 && s.desk.plugged (7) == Source::track8, "normal plugging puts the tracks on channels 1 to 8"); e.reel.goTo = 5.0; r.run (0.1); s.moveEight (Transport::play); r.run (0.6); for (int c = 0; c < 7; ++c) s.desk.fader[(size_t) c] = 0; s.desk.fader[7] = ConsoleControls::unity; r.run (0.3); near (rms (r.listen (0.3)), 0.3 / std::sqrt (2.0), 0.01, "track 8 through the console, heard once"); s.desk.fader[7] = 0; r.run (0.3); check (rms (r.listen (0.3)) < 1e-4, "and faded out by its fader"); rewind(); s.unplugConsole();

    // Saving.
    const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-eight", ""); juce::String error; e.track[1].name = "Bass"; e.reel.markA = 3; e.speed = 22; e.eraseAll = true; e.track[4].level = 0.33f;
    s.armTrack (0, true, why); s.moveEight (Transport::play); r.run (0.3); check (! s.save (dir, error), "not while recording: " + error); rewind(); s.undoEight(); r.settle(); check (s.save (dir, error), "saved " + error);
    Room q; auto& o = q.studio; check (o.open (dir, error), "opened " + error); bool same = true; for (size_t t = 0; t < 8; ++t) same = same && Studio::soundOn (o.eight.track[t].strip) == Studio::soundOn (e.track[t].strip) && o.eight.track[t].source == e.track[t].source; check (same, "all eight tracks return, with their plugging"); check (o.eight.track[1].name == "Bass" && o.eight.reel.markA == 3 && o.eight.speed == 22 && o.eight.eraseAll && o.eight.track[4].level == 0.33f, "and names, marks, speed and levels");
    check (s.save (dir, error) && dir.findChildFiles (juce::File::findFiles, false, "track*.wav").size() == 7, "saving again leaves no old tracks behind", dir.findChildFiles (juce::File::findFiles, false, "track*.wav").size());
    { const auto f = dir.getChildFile ("project.xml"); auto xml = juce::parseXML (f); xml->deleteAllChildElementsWithTagName ("track"); xml->deleteAllChildElementsWithTagName ("eight"); xml->writeTo (f); check (o.open (dir, error) && o.eight.track[0].strip.usedLength() == 0 && o.eight.speed == 22 && ! o.eight.eraseAll, "an older project opens with a blank eight-track " + error); }
    dir.deleteRecursively();

    // Cost.
    for (int t = 0; t < 8; ++t) s.shelfToTrack (s.putOnShelf (fromAudio (tone (300 + 50 * t, 5), sr, 15), "T", ""), t); r.settle(); e.speed = 15; const auto time = [&] { const auto t0 = juce::Time::getMillisecondCounterHiRes(); r.run (2); return (juce::Time::getMillisecondCounterHiRes() - t0) / 20; }; rewind(); const double idle = time(); s.moveEight (Transport::play); const double busy = time(); std::cout << "      load at rest " << idle << "%, playing eight tracks " << busy << "%\n"; check (busy - idle < 40, "eight tracks fit comfortably in real time", busy - idle);
}

/** Hearing a tape on the shelf without lacing it up. */
static void auditioning()
{
    const auto sine = [] (double hz, double seconds) { Audio x ((size_t) (seconds * sr)); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.4f * (float) std::sin (2 * pi * hz * (double) i / sr); return x; };
    Room r; auto& s = r.studio; s.tapeSound = false; juce::String why;
    const auto level = [&] (double hz) { return levelAt (r.heard, hz, 0, r.heard.size()); };
    check (! s.audition (0, why) && why.isNotEmpty(), "nothing to play on an empty shelf");
    s.putOnShelf (Strip::join (fromAudio (sine (440, 1), sr, 15), Strip::blank (300)), "One", {});
    s.putOnShelf (fromAudio (sine (660, 0.5), sr, 15).looped(), "Two", {});
    s.putOnShelf (Strip::blank (20), "Blank", {});
    check (! s.audition (2, why) && s.auditioning() == 0, "a blank tape is refused");
    s.changedSinceSave = false; const int laced[] = { s.decks[0].generation, s.decks[1].generation, s.decks[2].generation };

    check (s.audition (0, why) && s.auditioning() == s.shelf[0].id, "a tape plays from the shelf");
    r.listen (0.1); r.listen (0.5); near (level (440), 0.4, 0.02, "at its own level and pitch");
    r.listen (1.0); check (s.auditioning() == 0, "it stops where the sound ends, not at the end of the blank tape");
    check (rms (r.listen (0.3)) < 1e-5, "and leaves silence", rms (r.heard));

    // How a short sound begins: at full level and pitch, not swooping up to speed.
    s.audition (0, why); r.listen (0.25); size_t from = 0; while (from < r.heard.size() && std::abs (r.heard[from]) < 0.02f) ++from;
    near (levelAt (r.heard, 440, from, 2400), 0.4, 0.04, "the first 50 ms are at full speed and level");

    s.audition (1, why); r.listen (0.2); check (s.auditioning() == s.shelf[1].id, "choosing another changes over");
    r.listen (2.0); near (level (660), 0.4, 0.03, "a loop goes round"); check (level (440) < 0.002, "and the first tape has gone", level (440));
    check (s.auditioning() == s.shelf[1].id, "until it is stopped");
    s.stopAudition(); r.listen (0.1); check (s.auditioning() == 0 && rms (r.listen (0.3)) < 1e-5, "stopped", rms (r.heard));

    // Rapid presses, with no sound running in between, end with the last one.
    for (int i = 0; i < 9; ++i) s.audition (i % 2, why);
    r.listen (0.1); r.listen (0.4); near (level (440), 0.4, 0.02, "after many quick presses the last one plays"); s.stopAudition(); r.run (0.2);

    // Changing over is quiet: no step larger than the tones themselves could make.
    s.audition (1, why); r.run (0.3); r.heard.clear(); s.audition (0, why); r.run (0.3); s.stopAudition(); r.run (0.2);
    float step = 0; for (size_t i = 1; i < r.heard.size(); ++i) step = std::max (step, std::abs (r.heard[i] - r.heard[i - 1]));
    check (step < 0.045f, "no click on changing over or stopping", step, 0.035);

    // It is for the ear only.
    const auto file = juce::File::createTempFile (".wav"); juce::String error; check (s.startMaster (file, error), "recording to a file " + error);
    check (s.startMasterTape (why), "and to the master tape"); s.audition (1, why); r.listen (1); check (rms (r.heard, 24000) > 0.2, "the preview is heard", rms (r.heard, 24000));
    s.stopMaster(); const auto count = s.shelf.size(); s.stopMasterTape(); r.settle();
    Strip kept; float most = 0; if (Studio::readAudio (file, kept, error)) for (float v : kept.samples()) most = std::max (most, std::abs (v)); else check (false, error);
    check (kept.length() > 0 && most < 1e-4f, "but is not in the file", most);
    most = 1; if (s.shelf.size() == count + 1) { most = 0; for (float v : s.shelf.back().strip.samples()) most = std::max (most, std::abs (v)); s.takeOffShelf ((int) count); }
    check (most < 1e-4f, "nor on the master tape", most); file.deleteFile();
    check (s.decks[0].generation == laced[0] && s.decks[1].generation == laced[1] && s.decks[2].generation == laced[2] && s.decks[0].transport == 0 && s.decks[0].place == 0, "the machines are left alone");

    check (s.auditioning() == s.shelf[1].id, "still going"); s.takeOffShelf (0); check (s.auditioning() == s.shelf[0].id, "taking down another tape does not disturb it");
    s.takeOffShelf (0); check (s.auditioning() == 0, "taking down the one playing stops it"); r.run (0.2); check (rms (r.listen (0.2)) < 1e-5, "in silence", rms (r.heard));
    s.restoreToShelf(); s.audition ((int) s.shelf.size() - 1, why); r.run (0.2); check (s.auditioning() != 0, "back on the shelf, it plays again"); s.reset(); check (s.auditioning() == 0, "a new project stops it");
}

/** Each machine with a tape of its own, its replay head fed back to its own record head by its Echo knob. */
static void feedback()
{
    Room r; auto& s = r.studio; juce::String why;
    for (int m = 0; m < 3; ++m)
    {
        const auto name = "machine " + juce::String (m + 1) + ": "; auto& d = s.decks[(size_t) m];
        for (int k = 0; k < 3; ++k) s.decks[(size_t) k].level = k == m ? 0.8f : 0.0f;
        s.load (m, Strip::blank (1200), "Feedback", "Load"); r.settle(); d.source = (int) Source::input1; d.hearInput = true; d.echo = 0.6f;
        r.microphone = [start = r.clock] (int64_t i) { return strike (4 * ((double) (i - start) / sr - 1)) ; };
        check (s.setRecord (m, true, why), name + "records " + why); r.press (m, Transport::play); auto y = r.listen (2.2);
        const auto hit = [&] (int k) { const auto t = (size_t) ((1.0 + 0.1 * k) * sr); return rms (y, t, t + 2400); };         // the heads are 1.5 inches apart: a tenth of a second at 15 ips
        check (hit (1) > 0.02 && hit (4) > 0.002, name + "goes round and round", hit (4)); near (hit (4) / hit (3), 0.6, 0.12, name + "each time by as much as the knob says");
        d.echo = 0; r.run (1); r.microphone = nullptr; d.source = 0; y = r.listen (1); const double hiss = rms (y);
        d.echo = 1.3f; r.run (8); y = r.listen (1); const double howl = rms (y); float peak = 0; for (auto v : y) peak = std::max (peak, std::abs (v));
        check (howl > 30 * hiss && howl > 0.1, name + "over 100% the tape's own hiss builds into a howl", howl, hiss); check (peak <= 0.981f, name + "   which the tape holds down", peak, 0.98);
        d.echo = 0.4f; r.run (3); y = r.listen (1); check (rms (y) < 0.02 * howl, name + "turned down, it dies away", rms (y), howl);
        s.setRecord (m, false, why); r.press (m, Transport::stop); r.settle();
    }
}

/** The PA stabiliser between a machine's replay and its record head: the sound climbs at every pass. And projects made before there was one. */
static void spiral()
{
    Room r; auto& s = r.studio; juce::String why, error; s.patch (Studio::spiral); s.plug (intoMixer, Source::input1); s.decks[0].source = (int) Source::mixer; s.treat.hearInputs = 1;
    s.load (0, Strip::blank (600), "Spiral", "Load"); r.settle();
    for (int way : { 1, -1 })
    {
        s.treat.shift = (float) std::cbrt (way * 40.0 / 2000); r.run (0.2);
        r.microphone = [start = r.clock] (int64_t i) { const double t = (double) (i - start) / sr - 1; return t < 0 || t > 0.07 ? 0.0f : (float) (0.4 * std::sin (pi * t / 0.07) * std::sin (2 * pi * 1000 * t)); };
        check (s.setRecord (0, true, why), "records the mixer " + why); r.press (0, Transport::play); const auto y = r.listen (2.2);
        for (int k : { 1, 4, 8 }) near (loudestPitch (y, (size_t) ((1.0 + 0.1013 * k) * sr), 3600, 500, 1600), 1000 + way * 40 * k, 9, "pass " + juce::String (k) + (way > 0 ? " has climbed to" : " has fallen to"));
        const auto loud = [&] (int k) { const auto t = (size_t) ((1.0 + 0.1013 * k) * sr); return rms (y, t, t + 3600); }; check (loud (1) > 0.05 && loud (8) > 0.02 && loud (8) < loud (1), "   and they are heard, dying away slowly", loud (8), loud (1));
        s.setRecord (0, false, why); r.press (0, Transport::stop); r.microphone = nullptr; r.settle();
    }
    check (Studio::jackName (Source::stabiliser, false) == "PA stabiliser" && Studio::jackName (Source::track8, false) == "8-track 8", "jacks keep their names");

    const auto dir = juce::File::createTempFile ("spiral"); s.treat.shiftTrim = 0.5f; s.treat.shiftFine = 1.5f; check (s.save (dir, error), "saved " + error);
    { Room q; check (q.studio.open (dir, error), "opened " + error); check (q.studio.treat.plugged (intoStabiliser) == Source::machine1 && q.studio.treat.plugged (intoMixer + 1) == Source::stabiliser && q.studio.treat.shiftTrim == 0.5f && q.studio.treat.shiftFine == 1.5f, "the stabiliser returns as it was"); }
    const auto f = dir.getChildFile ("project.xml"); auto xml = juce::parseXML (f); int gone = 0;
    std::function<void (juce::XmlElement*)> strip = [&] (juce::XmlElement* e) { for (auto* c = e->getFirstChildElement(); c != nullptr;) { auto* next = c->getNextElement(); const auto id = c->getStringAttribute ("id"); if (id.startsWith ("stabiliser.") || id == "cord" + juce::String (intoStabiliser + 1)) { e->removeChildElement (c, true); ++gone; } else strip (c); c = next; } };
    strip (xml.get()); check (gone == 6, "made like an older project", gone, 6); xml->writeTo (f);
    { Room q; auto& t = q.studio.treat; t.shiftTrim = 1; t.shiftLevel = 0; check (q.studio.open (dir, error), "an older project opens " + error); check (t.plugged (intoStabiliser) == Source::none && t.shiftTrim == 0 && t.shiftLevel == 1 && t.plugged (intoMixer) == Source::input1, "   with the stabiliser at rest and its own cords in place"); }
    dir.deleteRecursively();
}

/** The loop stand: it may only play with what is heard, and must give back all the tape it takes. */
static void loopStand()
{
    const auto tone = [] (double hz) { Audio x (96000); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.4f * (float) std::sin (2 * pi * hz * (double) i / sr); return x; };
    const auto set = [&] (Room& r) { auto& s = r.studio; s.wow = s.flutter = 0; s.hiss = -90; s.master = 0.5f; for (int m = 0; m < 2; ++m) { s.load (m, fromAudio (tone (400), sr, 15).looped(), "Loop", "Load"); s.decks[(size_t) m].source = 0; s.decks[(size_t) m].level = m == 0 ? 0.8f : 0.0f; } r.settle(); };
    const auto pitchAt = [] (const Audio& y, double t) { return loudestPitch (y, (size_t) (t * sr), 2400, 120, 900); };
    Room r; auto& s = r.studio; juce::String why, error; set (r); auto& d = s.decks[0]; auto& other = s.decks[1];
    check (s.hasStand (0) && ! s.hasStand (2) && s.canFiddle(), "a loop has a stand and a reel has none");
    r.press (0, Transport::play); r.press (1, Transport::play); r.run (1); const double apart = d.place - other.place; const auto tape = d.strip.samples();
    d.standPull = 1; auto y = r.listen (0.6); double low = 1e9; for (double t = 0; t < 0.3; t += 0.02) low = std::min (low, pitchAt (y, t)); check (low < 350, "pulling the arm drags the pitch down", low, 400);
    near (pitchAt (y, 0.5), 400, 6, "held there, the pitch comes back"); near (apart - (d.place - other.place), 0.6, 0.02, "   with this much tape taken up, in inches");
    d.standPull = 0; y = r.listen (3); double high = 0; for (double t = 0; t < 0.4; t += 0.02) high = std::max (high, pitchAt (y, t)); check (high > 470, "let go, it leaps up", high, 400);
    near (d.place - other.place, apart, 0.001, "and the loop is exactly in step again"); near (pitchAt (y, 2.8), 400, 3, "   at its own pitch");

    s.changedSinceSave = false; s.breakStand (0); y = r.listen (0.3); check (d.standBroken && rms (y) > 0.05, "the spring breaks"); d.level = 0; r.run (2.5); s.breakStand (0); y = r.listen (0.5); check (rms (y) < 1e-3, "it cannot break twice", rms (y));
    s.mendStand (0); s.breakStand (0); y = r.listen (0.5); check (rms (y) > 0.01, "breaking makes a twang", rms (y)); d.level = 0.8f;
    y = r.listen (3); double least = 1e9, most = 0; for (double t = 0.1; t < 2.8; t += 0.05) { const double p = loudestPitch (y, (size_t) (t * sr), 4800, 300, 500); least = std::min (least, p); most = std::max (most, p); }
    check (most - least > 6 && most - least < 24, "broken, the loop wobbles a little", most - least, 13); check (std::abs (d.place - other.place - apart) < 0.05, "   but goes nowhere", d.place - other.place, apart);
    s.mendStand (0); r.run (3); near (d.place - other.place, apart, 0.001, "mended, it runs in step"); check (d.strip.samples() == tape && ! s.changedSinceSave && d.undo.size() <= 1, "none of it touches the tape or the project");

    // The same take, with and without somebody fiddling.
    std::array<Audio, 2> take;
    for (int fiddled = 0; fiddled < 2; ++fiddled)
    {
        Room q; auto& t = q.studio; set (q); t.load (2, Strip::blank (300), "Take", "Load"); q.settle(); t.decks[2].source = (int) Source::machine1; q.press (0, Transport::play); q.run (0.5);
        check (t.setRecord (2, true, why) && ! t.canFiddle(), "recording " + why); q.press (2, Transport::play); if (fiddled) { t.decks[0].standPull = 1; } q.run (0.5); if (fiddled) t.breakStand (0); q.run (1);
        t.setRecord (2, false, why); q.press (2, Transport::stop); q.settle(); take[(size_t) fiddled] = t.decks[2].strip.samples();
    }
    check (rms (take[0]) > 0.01 && take[0] == take[1], "a recording is the same whatever is done to the stand", rms (take[0]));
    const auto wav = juce::File::createTempFile (".wav"); check (s.startMaster (wav, error) && ! s.canFiddle(), "nor while REC MASTER runs " + error); s.stopMaster(); check (s.canFiddle(), "   and afterwards it can be"); wav.deleteFile();

    const auto dir = juce::File::createTempFile ("stand"); s.breakStand (0); check (s.save (dir, error), "saved " + error); check (! dir.getChildFile ("project.xml").loadFileAsString().containsIgnoreCase ("stand"), "the project says nothing of it");
    { Room q; q.studio.breakStand (0); check (q.studio.open (dir, error) && ! q.studio.decks[0].standBroken && q.studio.hasStand (0), "and opens with the stand mended " + error); } dir.deleteRecursively();
    s.setLaced (true, why); check (! s.hasStand (0), "one tape through all three has no stand " + why);
}

int main (int argc, char** argv)
{
    const std::map<std::string, void (*)()> groups { { "session", session }, { "stand", loopStand }, { "machines", machines }, { "kinds", kindsOfMachine }, { "edits", editing }, { "files", files }, { "character", character }, { "sources", soundSources }, { "treating", treating }, { "autosave", autosaving }, { "console", console }, { "eight", eightTrack }, { "audition", auditioning }, { "feedback", feedback }, { "spiral", spiral } };
    for (auto& [name, run] : groups) if (argc < 2 || name == argv[1]) { std::cout << "-- " << name << "\n"; run(); }
    std::cout << failures << " failure(s)\n";
    return failures != 0;
}
