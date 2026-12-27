#include "MainView.h"
#include "Assistant.h"
#include <thread>

/** Works through a session by clicking and typing. Steps wait for the message loop between actions. */
class UiTest : public juce::JUCEApplication, private juce::Timer
{
public:
    const juce::String getApplicationName() override { return "ui_test"; }
    const juce::String getApplicationVersion() override { return "1"; }
    void initialise (const juce::String& args) override
    {
        const auto given = juce::StringArray::fromTokens (args, true); report = juce::File (given[0].unquoted()); synth = juce::File (given[1].unquoted()); r.prepare (48000, 480);
        v = std::make_unique<MainView> (s, m, &r);
        v->addToDesktop (0); v->setVisible (false);
        script(); startTimer (60);
    }
    void shutdown() override { v.reset(); }

private:
    juce::TextButton* find (const juce::String& text, juce::Component* in = nullptr, int skip = 0)
    {
        std::function<juce::TextButton* (juce::Component*)> look = [&] (juce::Component* c) -> juce::TextButton*
        {
            for (auto* k : c->getChildren()) { if (auto* b = dynamic_cast<juce::TextButton*> (k); b != nullptr && b->getButtonText() == text && skip-- == 0) return b; if (auto* f = look (k)) return f; }
            return nullptr;
        };
        return look (in != nullptr ? in : v.get());
    }
    void run (double seconds)
    {
        std::vector<float> in (480), l (480), r (480);
        for (int i = 0; i < (int) (seconds * 100); ++i)
        {
            for (auto& x : in) { const double t = (double) clock++ / 48000 - 0.8; x = t < 0 ? 0.0f : (float) (0.5 * std::exp (-5 * t) * std::sin (2 * tape::pi * 330 * t)); }
            const float* ip[] = { in.data() }; float* op[] = { l.data(), r.data() };
            this->r.process (ip, 1, op, 2, 480);
            if (i % 3 == 0) v->refreshNow();
        }
    }
    void check (bool ok, const juce::String& what) { log << (ok ? "ok    " : "FAIL  ") << what << "\n"; if (! ok) ++failures; }
    void near (double got, double want, double tol, const juce::String& what) { check (std::abs (got - want) <= tol, what + ": " + juce::String (got, 3)); }
    void step (std::function<void()> f) { steps.push_back (std::move (f)); }
    void click (const juce::String& t, int skip = 0) { step ([this, t, skip] { auto* b = find (t, nullptr, skip); check (b != nullptr, "button " + t); if (b == nullptr) return;
        b->triggerClick(); clicked = false; juce::MessageManager::callAsync ([this] { clicked = true; }); waiting = [this] { return clicked; }; }); }      // the press is a message, so let it arrive
    void key (int k, int mods = 0) { step ([this, k, mods] { check (v->keyPressed (juce::KeyPress (k, mods, 0)), "key " + juce::KeyPress (k, mods, 0).getTextDescription()); }); }
    void drag (juce::Component& c, juce::Point<float> a, juce::Point<float> b, bool mid)
    {
        const auto now = juce::Time::getCurrentTime();
        const auto e = [&] (juce::Point<float> p) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier, 0.5f, 0, 0, 0, 0, &c, &c, now, a, now, 1, true); };
        c.mouseDown (e (a));
        for (int i = 1; i <= 10; ++i) { c.mouseDrag (e (a + (b - a) * ((float) i / 10))); if (mid) run (0.03); }
        c.mouseUp (e (b)); run (0.05);
    }

    void script()
    {
        auto& d = s.decks[0];
        step ([&]
        {
            int boxes = 0; juce::StringArray pale;                 // every box that can be typed in, on every page
            std::function<void (juce::Component*)> look = [&] (juce::Component* c)
            {
                for (int i = 0; i < c->getNumChildComponents(); ++i)
                {
                    auto* k = c->getChildComponent (i); auto* l = dynamic_cast<juce::Label*> (k);
                    if (l == nullptr || ! l->isEditable()) { look (k); continue; }
                    l->showEditor(); auto* e = l->getCurrentTextEditor(); if (e == nullptr) continue;
                    ++boxes; const auto dark = [e] (int text, int behind) { return e->findColour (behind).getPerceivedBrightness() - e->findColour (text).getPerceivedBrightness() > 0.45f; };
                    if (! dark (juce::TextEditor::textColourId, juce::TextEditor::backgroundColourId) || ! dark (juce::TextEditor::highlightedTextColourId, juce::TextEditor::highlightColourId)) pale.add (l->getText());
                    if (boxes == 1 || l->getText() == "120") if (const auto to = juce::SystemStats::getEnvironmentVariable ("TYPING_PICTURE", {}); to.isNotEmpty()) { juce::File f (to + juce::String (boxes) + ".png"); f.deleteFile(); if (auto o = f.createOutputStream()) juce::PNGImageFormat().writeImageToStream (l->createComponentSnapshot (l->getLocalBounds(), true, 4), *o); }
                    l->hideEditor (true);
                }
            };
            look (v.get()); check (boxes > 10 && pale.isEmpty(), "what is typed is dark on pale in all " + juce::String (boxes) + " boxes " + pale.joinIntoString (", ").substring (0, 80));
        });
        click ("REC"); step ([&] { check (d.record && d.transport == 1, "recording"); run (3); });
        click ("STOP"); step ([&] { run (0.4); check (! d.record && s.canEdit (0), "stopped and ready to edit"); check (d.place > 35, "tape has moved"); });
        step ([&] { d.goTo = 14.0; run (0.05); }); key ('a'); key ('q');
        step ([&] { const auto e = edits::envelope (d.strip, d.markA - 0.1, d.markA + 0.4); float early = 0, late = 0; for (size_t i = 0; i < e.size(); ++i) (i < 20 ? early : late) = juce::jmax (i < 20 ? early : late, e[i]);
            check (early < 0.02f && late > 0.2f, "A moved to the silence before the strike: " + juce::String (d.markA, 2)); }); key ('n');
        step ([&] { check (std::abs (d.markB - d.markA - 7.5) < 0.01, "a quarter note at 120 is 7.5 inches"); });
        key ('c'); step ([&] { check (s.shelf.size() == 1, "copied to the shelf"); });
        step ([&] { d.semitones = 7; }); key ('d');
        step ([&] { waiting = [&] { return s.shelf.size() == 2; }; });
        step ([&] { check (std::abs (s.shelf[1].strip.lengthInches() - 7.5 / std::pow (2, 7 / 12.0)) < 0.01, "dub up a fifth is shorter"); d.semitones = 0; });
        key ('2'); step ([&] { v->refreshNow(); }); click ("Lace up"); step ([&] { run (0.1); check (s.decks[1].name == "Dub 1", "laced on machine 2"); });
        key ('l'); step ([&] { run (0.1); check (s.decks[1].strip.isLoop() && s.shelf.size() == 3, "made into a loop"); });
        key ('z', juce::ModifierKeys::commandModifier); step ([&] { run (0.1); check (! s.decks[1].strip.isLoop(), "undone"); });
        key ('y', juce::ModifierKeys::commandModifier); step ([&] { run (0.1); check (s.decks[1].strip.isLoop(), "redone"); });
        key ('x'); step ([&] { check (s.decks[1].strip.isLoop(), "cutting out a whole loop is refused"); });
        key (juce::KeyPress::spaceKey); step ([&] { run (1); check (s.decks[1].transport == 1 && s.masterMeter > 0.05f, "loop plays"); });
        key (juce::KeyPress::spaceKey); step ([&] { run (0.3); check (s.decks[1].transport == 0, "loop stops"); });

        step ([&]
        {
            v->choose (0); d.goTo = 20.0; run (0.05); v->refreshNow();
            EditBlock* e = nullptr; juce::Array<DeckView*> dv;
            for (auto* c : v->getChildren()) { if (auto* x = dynamic_cast<EditBlock*> (c)) e = x; if (auto* x = dynamic_cast<DeckView*> (c)) dv.add (x); }
            const auto mid = e->getLocalBounds().getCentre().toFloat();
            drag (*e, mid, mid.translated (-80, 0), true);
            check (std::abs (d.place - 22) < 0.1, "dragging the tape 80 pixels left moves it on 2 inches: " + juce::String (d.place.load(), 2));
            check (d.transport == 0, "and it stops when let go");
            d.markA = 23; const auto flag = mid.translated (40 - 8, 0).withY (9);
            drag (*e, flag, flag.translated (40, 0), false);
            check (std::abs (d.markA - 24) < 0.05, "flag A can be dragged: " + juce::String (d.markA, 2));
            const double before = d.place; const auto w = (float) dv[0]->getWidth();
            drag (*dv[0], { w * 0.27f, 40.0f }, { w * 0.42f, 110.0f }, true);
            check (std::abs (d.place - before) > 0.5, "turning a reel moves the tape: " + juce::String (d.place - before, 2));
        });

        // The loop stand on machine 2, which has a loop.
        step ([&]
        {
            DeckView* view = nullptr; int stands = 0; for (auto* c : v->getChildren()) if (auto* x = dynamic_cast<DeckView*> (c)) if (! x->standArea().isEmpty()) { view = x; ++stands; }
            check (stands == 1, "only the loop has a stand"); if (view == nullptr) return;
            auto& e = s.decks[1]; const auto at = view->standArea().getCentre(); const float far = view->standArea().getWidth() * 0.28f; const bool changed = s.changedSinceSave;
            check (view->getLocalBounds().toFloat().contains (view->standArea()), "the stand is all on the machine");
            for (int i = 0; i < 4; ++i) drag (*view, at, at.translated (far, 0), true);
            check (e.standWear == 4 && ! e.standBroken && e.standPull == 0 && e.transport == 0, "it can be fiddled with four times"); drag (*view, at, at.translated (far, 0), true); check (e.standBroken, "and then the spring breaks");
            drag (*view, at, at, false); check (! e.standBroken && e.standWear == 0, "a click mends it"); drag (*view, at, at.translated (4 * far, 0), true); check (e.standBroken && e.standPull == 0, "one hard pull breaks it"); drag (*view, at, at, false);
            juce::String why; s.setRecord (0, true, why); drag (*view, at, at.translated (4 * far, 0), true); check (! e.standBroken && e.standWear == 0, "nothing happens while a machine records " + why); s.setRecord (0, false, why); d.transport = 0; run (0.4);
            check (s.changedSinceSave == changed || changed, "nothing to save");
        });

        // MIDI: learn a knob, turn it, play a key.
        step ([&]
        {
            m.learning = "machine1.echo"; m.handle (juce::MidiMessage::controllerEvent (1, 20, 0)); m.handle (juce::MidiMessage::controllerEvent (1, 20, 127));
            check (std::abs (d.echo - 1.3f) < 1e-4, "MIDI knob drives echo"); d.echo = 0;
            const auto t = m.toText(); MidiMap n (s); n.fromText (t); check (n.map == m.map && ! m.map.empty(), "MIDI map survives saving");
            m.keysDeck = 0; d.markA = 11.5; d.markB = 19; m.handle (juce::MidiMessage::noteOn (1, 67, 1.0f)); run (0.3);
            check (d.semitones == 7 && d.transport == 1 && d.place > 14, "MIDI key plays from A a fifth up");
            m.handle (juce::MidiMessage::noteOff (1, 67)); check (d.transport == 0, "and stops on release"); m.keysDeck = -1; d.semitones = 0;
        });

        // The keyboard plays either a machine or a plugin, never both.
        step ([&]
        {
            juce::ComboBox* keys = nullptr;
            for (auto* c : v->getChildren()) if (auto* b = dynamic_cast<juce::ComboBox*> (c); b != nullptr && b->indexOfItemId (7) >= 0 && b->getItemText (0) == "Keyboard off") keys = b;
            check (keys != nullptr, "keyboard menu"); if (keys == nullptr) return;
            keys->setSelectedId (6, juce::sendNotificationSync); check (r.getKeys() == 1 && m.keysDeck == -1, "keys play plugin 2");
            v->refreshNow(); check (keys->getSelectedId() == 6, "and the menu shows it");
            keys->setSelectedId (3, juce::sendNotificationSync); check (r.getKeys() == -1 && m.keysDeck == 1, "keys play machine 2");
            keys->setSelectedId (1, juce::sendNotificationSync); check (r.getKeys() == -1 && m.keysDeck == -1, "keyboard off");
 // An instrument takes the keyboard from the sources, which take it unasked, but not from a machine.
            juce::AudioPluginFormatManager formats; juce::addDefaultFormatsToManager (formats); juce::OwnedArray<juce::PluginDescription> found; for (auto* f : formats.getFormats()) f->findAllTypesForFile (found, synth.getFullPathName()); check (found.size() == 1, "the test synth is there"); if (found.isEmpty()) return; r.known.push_back (*found[0]);
            SlotView* slot = nullptr; for (auto* c : v->getChildren()) if (slot == nullptr) slot = dynamic_cast<SlotView*> (c); check (slot != nullptr, "first slot"); if (slot == nullptr) return; auto* play = find ("Keys", slot); check (play != nullptr && ! play->isVisible(), "an empty slot has no Keys button"); if (play == nullptr) return;
            const auto sounds = [&] { m.keysDeck >= MidiMap::keysPlayKeying ? (void) m.toSources (juce::MidiMessage::noteOn (1, 60, 1.0f)) : r.midiIn (juce::MidiMessage::noteOn (1, 60, 1.0f)); run (0.1); const bool circuit = s.isCircuitSounding (0); const juce::MidiMessage up = juce::MidiMessage::noteOff (1, 60); if (! m.toSources (up)) r.midiIn (up); run (1); return circuit; };
            m.setKeys (MidiMap::keysPlayKeying); check (sounds(), "the keyboard plays the keying unit"); slot->load (synth); v->refreshNow(); check (r.isLoaded (0) && r.getKeys() == 0 && m.keysDeck == -1 && ! sounds(), "until an instrument is loaded, which takes it"); check (play->isVisible() && play->getToggleState(), "and its Keys button is lit"); { auto o = report.getSiblingFile ("slot.png"); o.deleteFile(); juce::FileOutputStream f (o); juce::PNGImageFormat().writeImageToStream (slot->createComponentSnapshot (slot->getLocalBounds(), true, 2), f); }
            play->onClick(); v->refreshNow(); check (r.getKeys() == -1 && ! play->getToggleState() && m.keysDeck == MidiMap::keysPlayKeying && sounds(), "Keys gives it back to the keying unit"); play->onClick(); check (r.getKeys() == 0 && m.keysDeck == -1, "and takes it again");
            r.remove (0); v->refreshNow(); check (r.getKeys() == -1 && m.keysDeck == MidiMap::keysPlayKeying && sounds(), "removing the instrument gives the keyboard back to the keying unit"); check (keys->getSelectedId() == 8, "and the menu shows it"); slot->bringBack ("it"); check (r.getKeys() == 0 && m.keysDeck == -1, "brought back, it plays again");
            keys->setSelectedId (1, juce::sendNotificationSync); keys->setSelectedId (5, juce::sendNotificationSync); r.remove (0); v->refreshNow(); check (r.getKeys() == -1 && m.keysDeck == -1, "a keyboard that was off is off again"); v->showPage (MainView::soundPage); check (m.keysDeck == MidiMap::keysPlayKeying && sounds(), "and the sounds page can have it"); v->showPage (MainView::tapePage);
            keys->setSelectedId (5, juce::sendNotificationSync); v->refreshNow(); check (r.getKeys() == 0, "an empty slot can be given the keyboard in advance"); v->showPage (MainView::soundPage); check (r.getKeys() == -1 && m.keysDeck == MidiMap::keysPlayKeying, "and the sounds page takes it from there"); v->showPage (MainView::tapePage);
            keys->setSelectedId (3, juce::sendNotificationSync); slot->load (synth); check (r.getKeys() == -1 && m.keysDeck == 1, "a machine keeps the keyboard when an instrument is loaded"); r.remove (0); keys->setSelectedId (1, juce::sendNotificationSync); v->refreshNow(); check (! play->isVisible(), "the button goes with the instrument");
            m.map[128 + 21] = "hiss"; m.fromText (m.toText());
            check (m.takes (juce::MidiMessage::controllerEvent (1, 21, 5)) && ! m.takes (juce::MidiMessage::controllerEvent (1, 1, 5)), "only knobs tied to the bench are kept from plugins");
        });

        // The sound sources' page.
        key (juce::KeyPress::tabKey);
        step ([&]
        {
            check (v->shownPage() == MainView::soundPage && m.keysDeck == MidiMap::keysPlayKeying, "Tab shows the sources, and the keyboard plays them"); v->refreshNow();
            auto& b = v->sourcesPage(); auto& k = b.keying; const auto at = [&] (int n) { return k.keyArea (n).getCentre().withY (k.keyArea (n).getBottom() - 6); };
            const auto now = juce::Time::getCurrentTime(); const auto press = [&] (juce::Point<float> p) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier, 0.5f, 0, 0, 0, 0, &k, &k, now, p, now, 1, false); };
            k.mouseDown (press (at (64))); run (0.1); check (s.isCircuitSounding (4), "pressing a key on screen plays its circuit"); k.mouseDrag (press (at (67))); run (0.1); check (s.isCircuitSounding (7), "sliding to the next plays that"); k.mouseUp (press (at (67))); run (1); check (! s.isCircuitSounding (7), "letting go ends it");
            k.mouseDown (press (k.keyArea (61).getCentre())); run (0.1); check (s.isCircuitSounding (1), "a black key on screen sounds"); k.mouseUp (press (at (60))); run (1);
            m.toSources (juce::MidiMessage::noteOn (1, 60, 1.0f)); run (0.1); check (s.isCircuitSounding (0), "the MIDI keyboard plays too"); m.setKeys (-1); run (1); check (! s.isCircuitSounding (0), "switching the keyboard away ends its notes"); m.setKeys (MidiMap::keysPlayKeying);
            auto* o = b.bank[3]; for (auto* c : o->getChildren()) if (auto* l = dynamic_cast<juce::Label*> (c); l != nullptr && l->getText().contains ("c/s")) l->setText ("Bb3 +10", juce::sendNotificationSync); near (s.bench.oscillator[3].hz(), 233.08 * std::pow (2, 10 / 1200.0), 0.05, "a pitch can be typed"); check (s.tuning() == Studio::own, "and counts as tuned by hand");
            check (readFrequency ("440") == 440 && readFrequency ("1.5k") == 1500 && std::abs (readFrequency ("C#4") - 277.18) < 0.01 && readFrequency ("hello") == 0 && readFrequency ("") == 0 && readFrequency ("B") == 0 && readFrequency ("5") == 0, "and nonsense is refused");
            s.decks[2].source = (int) Source::machine1; b.machines.machine[2].record.onClick(); run (0.2); check (s.decks[2].record && s.decks[2].source == (int) Source::allSources && s.decks[2].transport == 1, "REC here records the sources"); b.machines.machine[2].stop.onClick(); run (0.4); check (! s.decks[2].record && s.decks[2].transport == 0, "and STOP stops");
            count = s.shelf.size();
        });
        step ([&] { check (! v->keyPressed (juce::KeyPress ('c', juce::ModifierKeys(), 'c')) && s.shelf.size() == count, "editing keys do nothing while the tape is out of sight"); }); key (juce::KeyPress::tabKey);

        // The jackfield, worked with the mouse.
        step ([&]
        {
            check (v->shownPage() == MainView::treatmentPage, "Tab again shows the treatments"); m.setKeys (-1); v->refreshNow(); auto& f = v->treatmentsPage().field;
            const auto now = juce::Time::getCurrentTime(); const auto event = [&] (juce::Point<float> p, juce::Point<float> from) { return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), p, juce::ModifierKeys::leftButtonModifier, 0.5f, 0, 0, 0, 0, &f, &f, now, from, now, 1, p != from); };
            const auto drag = [&] (juce::Point<float> a, juce::Point<float> b) { f.mouseDown (event (a, a)); f.mouseDrag (event (b, a)); f.mouseUp (event (b, a)); }; const auto click = [&] (juce::Point<float> a) { f.mouseDown (event (a, a)); f.mouseUp (event (a, a)); };
            drag (f.outputAt (Source::wobbulator), f.inputAt (intoRing1)); check (s.treat.plugged (intoRing1) == Source::wobbulator, "dragging plugs a cord in");
            click (f.outputAt (Source::oscillator12)); click (f.inputAt (intoPalace + 15)); check (s.treat.plugged (intoPalace + 15) == Source::oscillator12, "so does clicking both ends");
            drag (f.inputAt (intoLimiter), f.outputAt (Source::ring1)); check (s.treat.plugged (intoLimiter) == Source::ring1, "or dragging backwards");
            drag (f.outputAt (Source::limiter), f.inputAt (Jackfield::firstRecord + 1)); check (s.decks[1].source == (int) Source::limiter, "and into tape");
            drag (f.outputAt (Source::machine2), f.inputAt (Jackfield::firstRecord + 1)); check (s.decks[1].source == (int) Source::limiter, "a machine is not plugged straight into itself");
            drag (f.inputAt (intoLimiter), f.inputAt (intoShaper)); check (s.treat.plugged (intoLimiter) == Source::none && s.treat.plugged (intoShaper) == Source::ring1, "a cord can be moved");
            click (f.inputAt (intoShaper)); check (s.treat.plugged (intoShaper) == Source::none, "a click unplugs"); s.swapCords(); check (s.treat.plugged (intoShaper) == Source::ring1, "and it can be put back");
            drag (f.inputAt (intoShaper), { 3, 3 }); check (s.treat.plugged (intoShaper) == Source::none, "dropping the end anywhere else unplugs it");
            s.decks[2].source = 0; v->treatmentsPage().machines.machine[2].record.onClick(); check (! s.decks[2].record, "REC with nothing plugged in says so instead");
            v->treatmentsPage().apply (Studio::bankThroughPalace); s.treat.speed = 0.7f; run (1); v->refreshNow(); check (s.palaceSpeed > 0.2, "a set-up runs"); v->treatmentsPage().apply (Studio::unplugged); s.decks[1].source = 0;
            for (int i = 0; i < Jackfield::ends; ++i) if (f.inputAt (i) == juce::Point<float>()) check (false, "every input has a jack");
            int hidden = 0; for (int i = 1; i < jacks; ++i) hidden += f.outputAt ((Source) i) == juce::Point<float>(); check (hidden == 0, "every output has a jack"); count = s.shelf.size();
        });
        step ([&] { check (! v->keyPressed (juce::KeyPress ('c', juce::ModifierKeys(), 'c')) && s.shelf.size() == count, "no unseen editing here either"); });
        key (juce::KeyPress::tabKey);

        // The console, worked with its buttons and faders.
        step ([&]
        {
            auto& c = v->consoleView(); check (v->shownPage() == MainView::consolePage, "then the console"); v->refreshNow(); count = s.shelf.size(); c.normalPlugging(); s.bench.wobOn = 1; s.bench.wobDial = 0.5f; s.bench.wobLevel = 0.3f; run (0.5); check (s.deskMeter > 0.2f, "normal plugging brings the sources in"); check (s.channelMeter[15] > 0.2f, "and channel 16's lamp lights");
            check (c.strip[15]->fader.slider.getSliderStyle() == juce::Slider::LinearVertical, "it has a fader"); c.strip[15]->fader.slider.setValue (0, juce::sendNotificationSync); run (2); check (s.desk.fader[15] == 0 && s.deskMeter < 0.1f, "pulling it down closes the channel"); c.strip[15]->fader.slider.setValue (0.75, juce::sendNotificationSync);
            {
                // A fader's grip stays under the mouse, wherever it was taken hold of and whatever the window's size, until it comes to the end of its travel.
                auto& f = c.strip[15]->fader.slider; const auto was = v->getBounds(); float worst = 0, jump = 0;
                for (const auto& [w, h] : { std::pair (1120, 760), std::pair (1320, 860), std::pair (2000, 1240) })
                {
                    v->setSize (w, h); f.setValue (0.75, juce::sendNotificationSync);
                    const auto now = juce::Time::getCurrentTime(); const juce::Point<float> from ((float) f.getWidth() / 2, f.getPositionOfValue (0.75) + 6);
                    const auto event = [&] (float down) { const auto at = from.translated (0, down); return juce::MouseEvent (juce::Desktop::getInstance().getMainMouseSource(), at, juce::ModifierKeys::leftButtonModifier, 0.5f, 0, 0, 0, 0, &f, &f, now, from, now, 1, down != 0); };
                    f.mouseDown (event (0)); jump = juce::jmax (jump, (float) std::abs (f.getValue() - 0.75));
                    for (float down : { 1.0f, 20.0f, 90.0f, 200.0f, -30.0f }) { f.mouseDrag (event (down)); worst = juce::jmax (worst, std::abs (f.getPositionOfValue (f.getValue()) - juce::jlimit (f.getPositionOfValue (f.getMaximum()), f.getPositionOfValue (f.getMinimum()), from.y - 6 + down))); }
                    f.mouseUp (event (-30));
                }
                check (jump == 0, "taking hold of a fader does not move it"); check (worst < 0.6f, "and it goes exactly as far as the mouse (within " + juce::String (worst, 2) + " of a pixel)"); v->setBounds (was); f.setValue (0.75, juce::sendNotificationSync);
            }
            c.tape.onClick(); run (0.5); check (s.isMasterTapeRunning(), "REC runs the master tape"); c.start[0].go.onClick(); run (0.2); check (s.decks[0].transport == 1 && s.decks[1].transport == 0, "START 1 starts machine 1 alone"); c.start[0].go.onClick(); run (0.2); check (s.decks[0].transport == 0, "and stops it"); c.start[1].with.onClick(); c.all.onClick(); run (0.2); check (s.decks[0].transport == 1 && s.decks[1].transport == 0 && s.decks[2].transport == 1, "START ALL leaves out the one switched off"); c.stopAll.onClick(); run (0.3); check (s.decks[0].transport == 0 && s.decks[2].transport == 0, "STOP stops them"); c.start[1].with.onClick();
            c.tape.onClick(); run (0.3); check (s.shelf.size() == count + 1 && s.shelf.back().name.startsWith ("Master"), "and the master is on the shelf"); s.takeOffShelf ((int) s.shelf.size() - 1); s.unplugConsole(); s.bench.wobOn = 0; run (0.2); v->refreshNow(); count = s.shelf.size();
        });
        step ([&] { check (! v->keyPressed (juce::KeyPress ('c', juce::ModifierKeys(), 'c')) && s.shelf.size() == count, "no unseen editing at the console"); });
        key (juce::KeyPress::tabKey);

        // The eight-track: a part on 8, copied to 2, and 8 wiped.
        step ([&]
        {
            check (v->shownPage() == MainView::eightPage, "last the eight-track"); v->refreshNow(); auto& e = v->eightView(); auto& m8 = s.eight; count = s.shelf.size(); s.bench.wobOn = 1; s.bench.wobLevel = 0.3f; m8.track[7].source = (int) Source::wobbulator;
            e.rows[7]->record.onClick(); check (m8.track[7].record && e.lanes.chosen == 7 && m8.reel.transport == 0, "REC gets a track ready without starting the tape");
        });
        const auto wait = [this] { for (int i = 0; i < 60; ++i) { run (0.03); bool all = true; for (int t = 0; t < 8; ++t) all = all && s.isTrackFree (t); if (all) break; } };
        key (juce::KeyPress::spaceKey);
        step ([&] { auto& m8 = s.eight; run (2); check (m8.track[7].busy && s.decks[0].transport == 0, "Space records on it, and leaves the machines alone"); });
        key (juce::KeyPress::spaceKey);
        step ([&, wait]
        {
            auto& e = v->eightView(); auto& m8 = s.eight; run (0.5); wait(); check (! m8.track[7].record && m8.track[7].strip.usedLength() > 0, "Space again stops it and takes it out of record"); s.bench.wobOn = 0;
            e.toStart.onClick(); run (0.2); check (std::abs (m8.reel.place) < 0.01, "back to the start"); check (v->keyPressed (juce::KeyPress ('2')) && e.lanes.chosen == 1 && v->keyPressed (juce::KeyPress ('r')) && m8.track[1].record, "2 and R get track 2 ready"); e.play.onClick(); run (2); e.stop.onClick(); run (0.5); wait(); check (m8.track[1].strip.usedLength() > 0, "8 is copied to 2");
            e.rows[7]->wipe.onClick(); wait(); check (m8.track[7].strip.usedLength() == 0, "WIPE clears 8");
        });
        key ('z', juce::ModifierKeys::commandModifier);
        step ([&]
        {
            run (0.3); auto& e = v->eightView(); auto& m8 = s.eight; check (m8.track[7].strip.usedLength() > 0, "brings it back, on this page"); check (! v->keyPressed (juce::KeyPress ('x')) && s.shelf.size() == count, "and no unseen cutting of the other tapes");
            m8.reel.markA = 2; m8.reel.markB = 9; e.toShelf.onClick(); check (s.shelf.size() == count + 1 && std::abs (s.shelf.back().strip.lengthInches() - 7) < 0.01, "TO SHELF copies A to B"); m8.reel.markA = 40; m8.reel.markB = 45; v->keyPressed (juce::KeyPress ('4')); e.layDown ((int) s.shelf.size() - 1); run (0.2); check (std::abs ((double) m8.track[3].strip.usedLength() / tape::density - 47) < 1.3, "and it can be laid on track 4 at A"); s.takeOffShelf ((int) s.shelf.size() - 1); run (0.1); count = s.shelf.size();
            e.lanes.pixelsPerInch = 10; const auto at = e.lanes.laneAt (5).getCentre().toFloat(); drag (e.lanes, at, at.translated (-80, 0), true); check (e.lanes.chosen == 5, "pressing on a lane chooses it"); check (std::abs (m8.reel.place - 8 - 0) < 40 && m8.reel.place > 1 && m8.reel.transport == 0, "the tape can be rocked by hand: " + juce::String (m8.reel.place, 2));
            auto& f = v->treatmentsPage().field; f.plug (Jackfield::firstTrack + 2, Source::ring1); check (m8.track[2].source == (int) Source::ring1, "a cord into a track"); f.plug (Jackfield::firstTrack + 2, (Source) ((int) Source::track1 + 2)); check (m8.track[2].source == (int) Source::ring1, "but not its own output"); check (f.outputAt (Source::track8) != juce::Point<float>() && f.inputAt (Jackfield::firstTrack) != juce::Point<float>(), "and there are jacks for it");
            auto& c = v->consoleView(); c.start[3].go.onClick(); run (0.2); check (m8.reel.transport == 1, "the console starts it"); c.stopAll.onClick(); run (0.3); check (m8.reel.transport == 0, "and stops it"); v->refreshNow();
        });
        key (juce::KeyPress::tabKey); step ([&] { check (v->shownPage() == MainView::tapePage, "and back to the tape bench"); });

        // Import a file dropped on the window; a bad one must only be reported.
        step ([&]
        {
            wav = juce::File::createTempFile (".wav"); juce::String error; Studio::writeTape (wav, s.shelf[0].strip, 15, error);
            bad = juce::File::createTempFile (".wav"); bad.replaceWithText ("not audio");
            count = s.shelf.size(); v->filesDropped ({ wav.getFullPathName(), bad.getFullPathName() }, 0, 0);
            waiting = [&] { return s.shelf.size() == count + 1 && ! v->working(); };
        });
        step ([&] { check (s.shelf.size() == count + 1, "one file imported, one refused"); wav.deleteFile(); bad.deleteFile(); });

        // Where the manual is looked for.
        step ([&]
        {
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-manual", ""); const juce::String name ("Radiophonic Studio Manual.pdf");
            const auto app = dir.getChildFile ("app/x.exe"), plugin = dir.getChildFile ("p.vst3/Contents/x86_64-win/p.vst3"); app.getSiblingFile (name).create(); dir.getChildFile ("p.vst3/Contents/Resources").getChildFile (name).create();
            check (MainView::manualFor (app).existsAsFile() && MainView::manualFor (plugin).existsAsFile(), "the app and the plugins find their manual"); check (! MainView::manualFor (dir.getChildFile ("none/x.exe")).existsAsFile(), "and know when it is missing"); dir.deleteRecursively();
        });

        // Starter pieces, on a saved project so that nothing is asked.
        for (int p = 0; p < starters::pieces; ++p)
        {
            step ([this, p] { s.changedSinceSave = false; count = 0; v->startPiece (p); v->startPiece (0); waiting = [this, p] { return ! v->working() && s.shelf.size() == (p == starters::takeOff ? 14u : 14u) && ! s.changedSinceSave && ++count > 3; }; });
            step ([this, p]
            {
                run (0.3); const auto& a = starters::about (p); check (v->shownPage() == a.page && s.shelf.size() == (p == starters::takeOff ? 14u : 14u), juce::String (a.name) + " is laid out on its page"); check ((m.keysDeck == 3) == a.keys, "   and the keyboard plays the right thing");
                check (p != starters::multitrack || s.eight.track[3].name == "Tune", "   with its tracks"); check (p != starters::tapeEcho || s.laced, "   with one tape through all three"); s.shelf.clear();
                if (p == starters::nightWind || p == starters::palaceChord)
                {
                    const float early = s.desk.main; check (early < 0.4f, "   and its Main fader starts low"); for (int i = 0; i < 130; ++i) { v->refreshNow(); if (i % 10 == 0) run (0.05); }
                    run (1); check (std::abs (s.desk.main - ConsoleControls::unity) < 0.001f && s.deskMeter > 0.02f && ! s.changedSinceSave, "   then opens by itself, and it is heard");
                    juce::String said; auto& c = v->consoleView(); const auto before = c.onMessage; c.onMessage = [&] (juce::String t) { said = t; }; c.all.onClick(); c.onMessage = before;
                    check (said.contains ("blank tape") == (p == starters::palaceChord), "   START ALL says when there is no tape to hear"); run (0.2); c.stopAll.onClick(); run (0.2);
                }
            });
            if (p == starters::palaceChord)
            {
                step ([this] { s.changedSinceSave = false; count = 0; v->startPiece (starters::palaceChord); waiting = [this] { return ! v->working() && s.shelf.size() == 14 && ++count > 3; }; });
                step ([this] { v->refreshNow(); s.desk.main = 0.2f; for (int i = 0; i < 20; ++i) v->refreshNow(); check (s.desk.main == 0.2f, "moving the Main fader yourself stops it opening"); s.shelf.clear(); });
            }
        }
        step ([&] { s.reset(); v->showPage (MainView::tapePage); run (0.2); s.putOnShelf (tape::Strip::blank (9), "Piece", {}); });

        // Hearing a tape before lacing it up.
        step ([&]
        {
            std::vector<float> x (48000); for (size_t i = 0; i < x.size(); ++i) x[i] = 0.4f * (float) std::sin (2 * tape::pi * 440 * (double) i / 48000);
            s.putOnShelf (tape::fromAudio (x, 48000, 15).looped(), "Tone", {}); run (0.1);
        });
        click ("Preview"); step ([&] { run (0.2); check (s.auditioning() == s.shelf[1].id && find ("Stop") != nullptr, "Preview plays the chosen tape, and becomes Stop"); check (s.decks[0].name == "Blank reel", "with nothing laced"); });
        click ("Stop"); step ([&] { run (0.1); check (s.auditioning() == 0 && find ("Preview") != nullptr, "which stops it"); });
        step ([&] { v->showPage (MainView::eightPage); }); key ('p'); step ([&] { run (0.1); check (s.auditioning() != 0, "P plays it, on the eight-track page too"); v->showPage (MainView::tapePage); });
        click ("Lace up"); step ([&] { run (0.1); check (s.auditioning() == 0 && s.decks[0].name == "Tone", "lacing it up ends the preview"); s.reset(); run (0.2); s.putOnShelf (tape::Strip::blank (9), "Piece", {}); });

        // The app's window: opens at the size it was left, but never too small for the spools.
        for (int i = 0; i < 4; ++i)
        {
            step ([&, i]
            {
                struct Plain : juce::DocumentWindow { Plain() : DocumentWindow ("Radiophonic Studio test", juce::Colours::black, allButtons) {} void closeButtonPressed() override {} };
                auto w = std::make_unique<Plain>(); w->setUsingNativeTitleBar (true); auto* c = new juce::Component(); c->setSize (1320, 860); w->setContentOwned (c, true); w->setResizable (true, false);
                const auto state = i == 0 ? juce::String ("100 60 1300 850") : i == 1 ? left : i == 2 ? juce::String ("100 60 1320 723") : juce::String ("100 60 400 300");
                check (MainView::restoreWindow (*w, state), "window restored from " + state); w->setVisible (true); window = std::move (w); shownAt = juce::Time::getMillisecondCounter(); waiting = [&] { return juce::Time::getMillisecondCounter() - shownAt > 200; };
            });
            step ([&, i]
            {
                const auto* c = window->getContentComponent(); near (c->getHeight(), i < 2 ? 850 : MainView::smallestHigh, 2, "its height"); near (c->getWidth(), i < 2 ? 1300 : i == 2 ? 1320 : MainView::smallestWide, 2, "its width"); left = window->getWindowStateAsString();
                window->setSize (500, 400); window->getConstrainer()->setBoundsForComponent (window.get(), window->getBounds(), false, false, true, true); check (c->getHeight() >= MainView::smallestHigh - 2 && c->getWidth() >= MainView::smallestWide - 2, "and it cannot be made smaller: " + juce::String (c->getWidth()) + " x " + juce::String (c->getHeight())); window.reset();
            });
        }

        // The About box: over everything, and nothing behind it can be worked.
        step ([&] { v->showAbout(); check (v->isAboutOpen() && v->getComponentAt (v->getLocalBounds().getCentre()) != v.get() && AboutView::version().isNotEmpty(), "about, version " + AboutView::version()); check (v->getComponentAt (10, 10) == v->getComponentAt (v->getWidth() - 10, v->getHeight() - 10), "it covers the whole window"); });
        key (juce::KeyPress::tabKey); step ([&] { check (v->isAboutOpen() && v->shownPage() == MainView::tapePage, "keys do nothing behind it"); });
        key (juce::KeyPress::escapeKey); step ([&] { check (! v->isAboutOpen(), "Escape closes it"); v->showAbout(); }); click ("Close"); step ([&] { check (! v->isAboutOpen(), "so does Close"); });

        // The assistant's button, and the ring that shows what it touches.
        step ([&]
        {
            auto& b = dynamic_cast<juce::TextButton&> (v->assistantButton()); int state = 0, menus = 0; v->assistantState = [&state] { return state; }; v->onAssistant = [&menus] { ++menus; }; v->refreshNow(); check (! b.getToggleState(), "the assistant's light is out");
            state = 1; v->refreshNow(); const auto on = b.findColour (juce::TextButton::buttonOnColourId); check (b.getToggleState(), "lit when it is on"); state = 2; v->refreshNow(); check (b.findColour (juce::TextButton::buttonOnColourId) != on, "another colour when it is at work"); b.onClick(); check (menus == 1, "its menu");
            v->showPage (MainView::treatmentPage); check (v->point ("palace.speed") && ! v->point ("machine1.speed") && ! v->point ("nonsense"), "rings what is on show, and nothing else"); v->createComponentSnapshot (v->getLocalBounds()); v->assistantState = nullptr; v->onAssistant = nullptr; v->showPage (MainView::tapePage);
        });

        // The same, by a real request from another program, through this window's own message loop.
        step ([&]
        {
            helper = std::make_unique<Assistant> (s, juce::String(), "1", 47291); helper->showIn (*v); juce::String why; check (helper->getKey().length() == 32 && helper->turn (true, why), "switched on " + why); v->refreshNow(); check (dynamic_cast<juce::TextButton&> (v->assistantButton()).getToggleState(), "and its light is lit");
            caller = std::thread ([&]
            {
                const juce::String body = R"({"jsonrpc":"2.0","id":1,"method":"tools/call","params":{"name":"set_controls","arguments":{"changes":[{"id":"spacing","value":21}]}}})"; juce::StreamingSocket c; if (! c.connect ("127.0.0.1", 47291, 2000)) { answered = true; return; }
                const auto m = "POST /mcp HTTP/1.1\r\nHost: 127.0.0.1:47291\r\nAuthorization: Bearer " + helper->getKey() + "\r\nContent-Length: " + juce::String (body.length()) + "\r\n\r\n" + body; c.write (m.toRawUTF8(), (int) m.getNumBytesAsUTF8());
                char part[4096]; for (;;) { if (c.waitUntilReady (true, 5000) != 1) break; const int n = c.read (part, 4096, false); if (n <= 0) break; reply << juce::String::fromUTF8 (part, n); } answered = true;
            });
            waiting = [&] { return answered.load(); };
        });
        step ([&] { caller.join(); check (reply.startsWith ("HTTP/1.1 200") && s.spacing == 21, "a request turns a knob: " + reply.fromFirstOccurrenceOf ("\r\n\r\n", false, false).substring (0, 120)); juce::String why; check (helper->turn (false, why) && ! helper->isOn(), "switched off"); v->assistantState = nullptr; helper.reset(); s.spacing = 12; });

        // Bringing back autosaved work.
        step ([&]
        {
            const auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getNonexistentChildFile ("radiophonic-back", ""); juce::String error; const auto tapes = s.shelf.size(); s.shelf[0].name = "Rescued";
            check (s.save (dir, error), "a copy " + error); s.reset(); check (v->recover (dir, dir.getChildFile ("gone")), "brought back"); check (s.shelf.size() == tapes && s.shelf[0].name == "Rescued", "with its shelf");
            check (s.changedSinceSave && v->project == juce::File(), "still unsaved, and with no project folder, as the old one is gone"); check (v->recover (dir, dir) && v->project == dir, "otherwise Save goes to the project it came from");
            check (! v->recover (dir.getChildFile ("none"), dir) && s.shelf.size() == tapes, "a bad copy changes nothing"); dir.deleteRecursively();
        });
    }

    void timerCallback() override
    {
        if (waiting) { if (waiting()) waiting = nullptr; else { if (++patience > 1500) { check (false, "timed out"); finish(); } return; } }
        patience = 0;
        if (next < steps.size() && failures == 0) { steps[next++](); return; }      // later steps count on what earlier ones made
        if (failures > 0) log << "stopped there, after step " << (int) next << " of " << (int) steps.size() << "\n";
        finish();
    }
    void finish()
    {
        stopTimer(); log << failures << " failure(s)\n"; report.replaceWithText (log);
        setApplicationReturnValue (failures != 0); quit();
    }

    Studio s; MidiMap m { s }; Rack r { s }; std::unique_ptr<MainView> v;
    std::vector<std::function<void()>> steps; std::function<bool()> waiting;
    size_t next = 0, count = 0; int failures = 0, patience = 0; bool clicked = false; int64_t clock = 0;
    std::unique_ptr<juce::DocumentWindow> window; juce::String left; juce::uint32 shownAt = 0;
    juce::String log, reply; juce::File report, synth, wav, bad; std::unique_ptr<Assistant> helper; std::thread caller; std::atomic<bool> answered { false };
};
START_JUCE_APPLICATION (UiTest)
