#include "MainView.h"

/** Usage: ui_snapshot folder. Draws the bench in a few states.
    Usage: ui_snapshot --manual folder. Draws the pictures for the manual, at twice the size. */
class Snapshot : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override { return "ui_snapshot"; }
    const juce::String getApplicationVersion() override { return "1"; }
    void initialise (const juce::String& args) override
    {
        if (args.startsWith ("--manual ")) { manual (juce::File (args.fromFirstOccurrenceOf (" ", false, false).unquoted())); quit(); return; }
        const juce::File dir (args.unquoted());
        Studio s; MidiMap m (s); Rack rack (s); rack.prepare (48000, 480);
        {
            MainView v (s, m, &rack);
            const auto run = [&] (double seconds)
            {
                std::vector<float> in (480), l (480), r (480); static int64_t clock = 0;
                for (int i = 0; i < (int) (seconds * 100); ++i)
                {
                    for (auto& x : in) { const double t = std::fmod ((double) clock++ / 48000, 0.6); x = (float) (0.5 * std::exp (-6 * t) * std::sin (2 * tape::pi * 330 * t)); }
                    const float* ip[] = { in.data() }; float* op[] = { l.data(), r.data() };
                    rack.process (ip, 1, op, 2, 480);
                    if (i % 3 == 0) v.refreshNow();
                }
            };
            const auto shoot = [&] (const char* name)
            {
                v.refreshNow();
                const auto f = dir.getChildFile (name); f.deleteFile(); juce::FileOutputStream out (f);
                juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), out);
            };
            juce::String why;
            shoot ("1 empty.png");
            s.setRecord (0, true, why); s.decks[0].transport = 1; run (5); shoot ("2 recording.png");
            s.setRecord (0, false, why); s.decks[0].transport = 0; run (0.5);
            s.decks[0].markA = 40; s.decks[0].markB = 49; s.copyOut (0, 45); s.decks[0].markA = edits::beforeSound (s.decks[0].strip, 40, 45); s.decks[0].goTo = 43.0; run (0.1);
            s.load (1, s.shelf[0].strip.looped(), "Loop 1", "x"); s.putOnShelf (s.decks[1].strip, "A tape with quite a long name to check", "notes"); run (0.2); s.decks[1].transport = 1; run (1);
            s.rackNames[0] = "Synthi V"; s.decks[2].source = (int) Source::plugin1; s.setKind (1, tape::motosacoche, 15, why); s.setKind (2, tape::reflectograph, 7.5, why); run (0.05);
            shoot ("3 marked.png");
            {
                // How long the window takes to draw without help from the graphics card.
                juce::Image to (juce::Image::ARGB, v.getWidth(), v.getHeight(), true); const auto t0 = juce::Time::getMillisecondCounterHiRes();
                for (int i = 0; i < 50; ++i) { v.refreshNow(); juce::Graphics g (to); v.paintEntireComponent (g, false); }
                dir.getChildFile ("time to draw.txt").replaceWithText (juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 50, 2) + " ms for the tape page\n");
            }
            v.choose (1); shoot ("4 loop.png");
            { DeckView* w = nullptr; for (auto* c : v.getChildren()) if (auto* x = dynamic_cast<DeckView*> (c)) if (! x->standArea().isEmpty()) w = x; const auto close = [&] (const char* name) { const auto f = dir.getChildFile (name); f.deleteFile(); juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (w->createComponentSnapshot (w->getLocalBounds(), true, 3.0f), out); };
              close ("21 stand.png"); w->takeStand(); w->pullStand (1); v.refreshNow(); close ("22 stand pulled.png"); w->letGoOfStand(); s.breakStand (1); v.refreshNow(); close ("23 stand broken.png"); s.mendStand (1); const auto was = v.getBounds(); v.setSize (1120, 760); v.refreshNow(); close ("24 stand small.png"); v.setBounds (was); v.refreshNow(); }
            { v.assistantState = [] { return 1; }; v.showPage (MainView::treatmentPage); v.point ("palace.speed"); v.point ("filter1.low"); v.say ("Assistant: Filter 1 low-pass to 1000 c/s"); shoot ("9 assistant.png"); v.showPage (MainView::tapePage); }
            s.decks[1].transport = 0; run (0.5); v.choose (0); s.setLaced (true, why); s.decks[0].transport = 1; run (1); v.setSize (1120, 760); shoot ("5 laced small.png"); v.showAbout(); shoot ("10 about.png");
        }
        {
            Studio p (true); MidiMap k (p); p.prepare (48000);
            MainView v (p, k, nullptr); v.setSize (1240, 800);
            p.decks[0].follow = true; p.decks[0].cueTime = 72.5; p.decks[0].cuePlace = 12; v.refreshNow();
            const auto f = dir.getChildFile ("6 plugin.png"); f.deleteFile(); juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), out);
        }
        for (int size = 0; size < 3; ++size)
        {
            Studio p; MidiMap k (p); Rack q (p); q.prepare (48000, 480); MainView v (p, k, &q); v.setSize (size == 2 ? 2200 : size ? 1120 : 1320, size == 2 ? 1400 : size ? 760 : 860); v.showPage (MainView::soundPage);
            if (size == 1) p.setUnit (SourceControls::second);
            p.bench.oscillator[2].square = 1; p.bench.oscillator[4].steady = 1; p.bench.oscillator[0].label = "Theme, bass"; p.bench.oscillator[5].tune (3210); p.bench.decay[2] = 11; p.bench.attack[1] = 2; p.playKey (64, true);
            std::vector<float> l (480), r (480); float* op[] = { l.data(), r.data() }; for (int i = 0; i < 50; ++i) q.process (nullptr, 0, op, 2, 480);
            v.refreshNow();
            const auto f = dir.getChildFile (size == 2 ? "8 sources large.png" : size ? "8 sources small.png" : "7 sources.png"); f.deleteFile(); juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), out);
        }
        for (int piece = 0; piece < starters::pieces; ++piece)     // the starter pieces, as laid out
        {
            Studio p; MidiMap k (p); Rack q (p); q.prepare (48000, 480); MainView v (p, k, &q); v.setSize (1320, 860);
            const auto& a = starters::about (piece); starters::lay (p, starters::make (piece, p.soundSettings())); v.showPage (a.page); v.say (a.help);
            std::vector<float> l (480), r (480); float* op[] = { l.data(), r.data() }; for (int i = 0; i < 50; ++i) { q.process (nullptr, 0, op, 2, 480); if (i % 3 == 0) v.refreshNow(); }
            const auto f = dir.getChildFile ("starter " + juce::String (piece + 1) + ".png"); f.deleteFile(); juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), out);
        }
        for (int peaks = 0; peaks < 2; ++peaks)                // the console's meter close to, with line-up tone
        {
            Studio p; MidiMap k (p); Rack q (p); q.prepare (48000, 480); DeskMeter v (p); v.setSize (166, 118); v.show (peaks == 1); p.desk.tone = 1;
            std::vector<float> l (480), r (480); float* op[] = { l.data(), r.data() }; for (int i = 0; i < 100; ++i) q.process (nullptr, 0, op, 2, 480);
            v.refresh();
            const auto f = dir.getChildFile (peaks ? "21 peak meter.png" : "20 VU meter.png"); f.deleteFile(); juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds(), true, 4.0f), out);
        }
        for (int down = 0; down < 2; ++down)                    // the keys close to, with a white one or a black one held
        {
            Studio p; MidiMap k (p); p.prepare (48000); KeyingView v (p, k); v.setSize (1034, 236);
            const auto at = v.keyArea (down ? 66 : 64).getCentre(); const auto now = juce::Time::getCurrentTime();
            v.mouseDown ({ juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0, 0, 0, 0, 0, &v, &v, now, at, now, 1, false });
            const auto f = dir.getChildFile (down ? "19 black key.png" : "18 white key.png"); f.deleteFile(); juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.keyArea (60).getUnion (v.keyArea (72)).toNearestInt().expanded (8), true, 2.0f), out);
        }
        for (int size = 0; size < 3; ++size)
        {
            const bool plugin = size == 2; Studio p (plugin); MidiMap k (p); Rack q (p); q.prepare (48000, 480); MainView v (p, k, plugin ? nullptr : &q); v.setSize (size ? 1120 : 1320, size ? 760 : 860); v.showPage (MainView::consolePage);
            if (size != 1) p.normalPlugging(); p.bench.wobOn = 1; p.bench.wobLevel = 0.35f; if (size == 0) { p.desk.echo[15] = 5; p.desk.chain[15] = 1; p.desk.fader[9] = 0.3f; p.desk.fader[11] = 0.7f; p.desk.group1To = 1; }
            juce::String why; p.startMasterTape (why); std::vector<float> l (480), r (480); float* op[] = { l.data(), r.data() }; for (int i = 0; i < 300; ++i) { if (i == 200) p.remoteStart (1); q.process (nullptr, 0, op, 2, 480); }
            v.refreshNow(); const char* names[] = { "12 console.png", "13 console small.png", "14 console plugin.png" };
            const auto f = dir.getChildFile (names[size]); f.deleteFile(); juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), out);
        }
        for (int size = 0; size < 3; ++size)
        {
            const bool plugin = size == 2; Studio p (plugin); MidiMap k (p); Rack q (p); q.prepare (48000, 480); MainView v (p, k, plugin ? nullptr : &q); v.setSize (size ? 1120 : 1320, size ? 760 : 860); v.showPage (MainView::treatmentPage);
            p.patch (size == 1 ? Studio::tapeLoop : size ? Studio::dalek : Studio::bankThroughPalace);
            if (size == 0) { p.plug (intoRing1, Source::input1); p.plug (intoCarrier1, Source::wobbulator); p.plug (intoFilter1, Source::ring1); p.plug (intoMixer, Source::filter1); p.plug (intoMixer + 1, Source::response); p.plug (intoResponse, Source::mixer); p.decks[0].source = (int) Source::palace; p.decks[1].source = (int) Source::mixer; }
            std::vector<float> l (480), r (480); float* op[] = { l.data(), r.data() }; for (int i = 0; i < 100; ++i) q.process (nullptr, 0, op, 2, 480);
            v.refreshNow(); const char* names[] = { "9 treatments.png", "10 treatments small.png", "11 treatments plugin.png" };
            const auto f = dir.getChildFile (names[size]); f.deleteFile(); juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), out);
        }
        for (int size = 0; size < 3; ++size)
        {
            const bool plugin = size == 2; Studio p (plugin); MidiMap k (p); Rack q (p); q.prepare (48000, 480); MainView v (p, k, plugin ? nullptr : &q); v.setSize (size ? 1120 : 1320, size ? 760 : 860); v.showPage (MainView::eightPage); juce::String why;
            for (int t = 0; t < 6 && size != 1; ++t) { std::vector<float> x (48000 * 8); for (size_t i = 0; i < x.size(); ++i) { const double beat = std::fmod ((double) i / 48000, 0.25 * (t + 1)); x[i] = (float) (0.7 * std::exp (-(9 - t) * beat) * std::sin (2 * tape::pi * (110 << (t % 3)) * beat)); } p.shelfToTrack (p.putOnShelf (tape::fromAudio (x, 48000, 15), "Part " + juce::String (t + 1), ""), t); }
            const char* names[] = { "Rhythm", "Bass", "Swoops", "Tune", "Clouds", "Bubbles" }; for (int t = 0; t < 6 && size != 1; ++t) p.eight.track[(size_t) t].name = names[t];
            std::vector<float> l (480), r (480); float* op[] = { l.data(), r.data() }; const auto run = [&] (int blocks) { for (int i = 0; i < blocks; ++i) { q.process (nullptr, 0, op, 2, 480); if (i % 3 == 0) { if (plugin) p.tick(); v.refreshNow(); } } };
            p.bench.wobOn = 1; p.eight.track[7].source = (int) Source::wobbulator; run (20); p.eight.reel.goTo = 30.0; p.eight.reel.markA = 45; p.eight.reel.markB = 75; if (size != 1) { p.armTrack (7, true, why); p.moveEight (Transport::play); } run (300);
            const char* files[] = { "15 eight-track.png", "16 eight-track small.png", "17 eight-track plugin.png" };
            const auto f = dir.getChildFile (files[size]); f.deleteFile(); juce::FileOutputStream out (f);
            juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds()), out);
        }
        quit();
    }
    void shutdown() override {}

    static void manual (const juce::File& dir)
    {
        dir.createDirectory(); juce::String why;
        const auto draw = [&] (const char* name, bool plugin, std::function<void (Studio&, MainView&, std::function<void (double)>)> set)
        {
            Studio s (plugin); MidiMap k (s); Rack q (s); q.prepare (48000, 480); if (plugin) s.prepare (48000); MainView v (s, k, plugin ? nullptr : &q); v.setSize (1320, 860);
            std::vector<float> l (480), r (480); float* op[] = { l.data(), r.data() };
            set (s, v, [&] (double seconds) { for (int i = 0; i < (int) (seconds * 100); ++i) { if (plugin) s.process (nullptr, 0, op, 2, 480); else q.process (nullptr, 0, op, 2, 480); if (i % 3 == 0) { if (plugin) s.tick(); v.refreshNow(); } } });
            const auto f = dir.getChildFile (name); f.deleteFile(); juce::FileOutputStream out (f); juce::PNGImageFormat().writeImageToStream (v.createComponentSnapshot (v.getLocalBounds(), true, 2.0f), out);
        };
        const auto lay = [] (Studio& s, int piece) { starters::lay (s, starters::make (piece, s.soundSettings())); };
        draw ("tape.png", false, [&] (Studio& s, MainView& v, auto run)
        {
            lay (s, starters::loops); v.reload(); run (0.2); s.decks[0].markA = 7.5; s.decks[0].markB = 15; s.decks[0].goTo = 7.5; run (0.6);
            s.decks[1].transport = s.decks[2].transport = (int) Transport::play; { juce::String why; s.audition (3, why); } run (1.3); v.say ("Copied to the shelf");
        });
        // For the web page: a loop on the first machine, and so one loop stand, with ordinary tapes on the others.
        draw ("web tape.png", false, [&] (Studio& s, MainView& v, auto run)
        {
            lay (s, starters::loops); for (auto& [deck, name] : { std::pair (1, "Lampshade, struck"), std::pair (2, "Cloud, four oscillators") }) for (auto& t : s.shelf) if (t.name == name) { const auto strip = t.strip; s.lace (s.decks[(size_t) deck], strip, name); break; }
            v.reload(); run (0.2); s.decks[0].markA = 7.5; s.decks[0].markB = 15; s.decks[0].goTo = 7.5; run (0.6); s.decks[1].transport = s.decks[2].transport = (int) Transport::play; run (1.3); v.say ({});
        });
        draw ("sounds.png", false, [&] (Studio& s, MainView& v, auto run)
        {
            v.showPage (MainView::soundPage); auto& b = s.bench; b.oscillator[2].square = 1; b.oscillator[4].steady = 1; b.oscillator[0].label = "Theme, bass"; b.decay[2] = 11; b.attack[1] = 2; s.playKey (64, true); run (0.4); v.say ({});
        });
        draw ("treat.png", false, [&] (Studio& s, MainView& v, auto run)
        {
            s.patch (Studio::dalek); s.decks[0].source = (int) Source::limiter; for (int i = 0; i < 4; ++i) s.plug (intoPalace + i * 4, (Source) ((int) Source::oscillator1 + i * 2)); v.showPage (MainView::treatmentPage); run (0.6); v.say ({});
        });
        draw ("console.png", false, [&] (Studio& s, MainView& v, auto run) { lay (s, starters::multitrack); v.reload(); v.showPage (MainView::consolePage); s.moveEight (Transport::play); run (18.2); v.say ({}); });
        // The console at its smallest and large, with faders all the way along their travel, and how long it takes to draw.
        for (const auto& [name, w, h] : { std::tuple ("console small.png", 1120, 760), std::tuple ("console large.png", 2000, 1240) }) draw (name, false, [&, w = w, h = h, name = name] (Studio& s, MainView& v, auto run)
        {
            v.setSize (w, h); s.normalPlugging(); v.showPage (MainView::consolePage); run (0.2); for (size_t i = 0; i < 20; ++i) s.desk.fader[i] = (float) i / 19; run (0.1); v.say ({});
            juce::Image to (juce::Image::ARGB, w, h, true, juce::SoftwareImageType()); { juce::Graphics g (to); v.paintEntireComponent (g, false); } const auto t0 = juce::Time::getMillisecondCounterHiRes(); for (int i = 0; i < 30; ++i) { juce::Graphics g (to); v.paintEntireComponent (g, false); }
            dir.getChildFile (juce::String (name) + ".txt").replaceWithText (juce::String ((juce::Time::getMillisecondCounterHiRes() - t0) / 30, 2) + " ms to draw\n");
        });
        draw ("eight.png", false, [&] (Studio& s, MainView& v, auto run)
        {
            lay (s, starters::multitrack); v.reload(); v.showPage (MainView::eightPage); s.eight.reel.markA = 240; s.eight.reel.markB = 300; s.eight.reel.goTo = 255.0; run (1); s.moveEight (Transport::play); run (1.6); v.say ({});
        });
        draw ("cubase.png", true, [&] (Studio& s, MainView& v, auto run) { s.decks[0].follow = true; s.decks[0].cueTime = 72.5; s.decks[0].cuePlace = 12; run (0.2); v.say ({}); });
    }
};
START_JUCE_APPLICATION (Snapshot)
