#pragma once
#include "AboutView.h"
#include "Starters.h"
#include "DeckView.h"
#include "EditBlock.h"
#include "RackView.h"
#include "HostPanel.h"
#include "ConsoleView.h"
#include "EightView.h"

/** The whole bench. Knows nothing of audio devices, so it can be drawn and tested without them.
    In the app it has a plugin rack; in the plugin it has none, and shows how to keep time with the song. */
class MainView : public juce::Component, public juce::FileDragAndDropTarget, private juce::ListBoxModel, private juce::Timer
{
public:
    std::function<void()> onAudioSettings, onTapes;
    std::function<void()> onAssistant;                   // its menu; app only
    std::function<int()> assistantState;                 // 0 off, 1 on, 2 at work
    std::function<void()> onTitle;                       // project name or saved state changed
    juce::File project;
    juce::String deviceNote, autosaveNote;               // shown when no message is

    MainView (Studio& s, MidiMap& m, Rack* r) : studio (s), midi (m), rack (r), block (s),
        spacing (s, m, "spacing", "Spacing", 12, [] (double v) { return juce::String (v, 1) + " in"; }),
        hiss (s, m, "hiss", "Hiss", -62, [] (double v) { return v <= -90 ? juce::String ("off") : juce::String (v, 0) + " dB"; }),
        saturation (s, m, "saturation", "Saturation", 1, percent),
        wow (s, m, "wow", "Wow", 0.0008, [] (double v) { return juce::String (v * 100, 2) + "%"; }),
        flutter (s, m, "flutter", "Flutter", 0.0004, [] (double v) { return juce::String (v * 100, 2) + "%"; }),
        master (s, m, "master", "Monitor", 0.8, percent)
    {
        setLookAndFeel (&look);
        for (int i = 0; i < 3; ++i)
        {
            auto* d = decks.add (new DeckView (s, m, i));
            d->onSelect = [this, i] { choose (i); };
            d->onMessage = [this] (juce::String t) { say (t); };
            addAndMakeVisible (d);
        }
        if (rack == nullptr) { host = std::make_unique<HostPanel> (s, m); host->onMessage = [this] (juce::String t) { say (t); }; addAndMakeVisible (*host); }
        for (int i = 0; rack != nullptr && i < Rack::slots; ++i)
        {
            auto* v = plugins.add (new SlotView (s, m, *rack, i));
            v->onMessage = [this] (juce::String t) { say (t); };
            v->keysFree = [this] { return midi.keysDeck < 0 || midi.keysDeck >= MidiMap::keysPlayKeying; };       // the sources take the keyboard unasked, so they give it up too
            v->setKeys = [this, i] (bool on) { if (on) keys.setSelectedId (i + 5, juce::sendNotificationSync); else returnKeys(); };
            addAndMakeVisible (v);
        }
        addAndMakeVisible (block);
        bench.onMessage = [this] (juce::String t) { say (t); };
        for (size_t i = 0; i < 3; ++i)
        {
            for (auto* strip : { &bench.machines, &jackfield.machines })
            {
                strip->machine[i].onRecord = [this, i] { choose ((int) i); decks[(int) i]->toggleRecord(); };
                strip->machine[i].onStop = [this, i] { choose ((int) i); decks[(int) i]->stopAll(); };
                strip->machine[i].onPlay = [this, i] { choose ((int) i); decks[(int) i]->press (Transport::play); };
            }
        }
        jackfield.onMessage = [this] (juce::String t) { say (t); };
        desk.onMessage = [this] (juce::String t) { say (t); };
        multitrack.onMessage = [this] (juce::String t) { say (t); };
        addChildComponent (bench); addChildComponent (jackfield); addChildComponent (desk); addChildComponent (multitrack); addChildComponent (aboutBox);
        const char* pages[] = { "TAPE", "SOUNDS", "TREAT", "CONSOLE", "8-TRACK" }; const char* about[] = { "The tape machines and editing block", "The oscillators, keying unit, wobbulator, noise and gunfire", "The jackfield, treatments and Crystal Palace", "The mixing console, echo, remote starts and master tape", "The Leevers-Rich eight-track, for building up music in parts that keep step" };
        for (int i = 0; i < numPages; ++i) add (page[i], pages[i], juce::String (about[i]) + " (Tab for the next page)", [this, i] { showPage (i); });
        page[0].setToggleState (true, juce::dontSendNotification);
        for (auto* k : { &spacing, &hiss, &saturation, &wow, &flutter, &master }) addAndMakeVisible (k);
        wow.centreOn (0.003); flutter.centreOn (0.0015);

        add (newProject, "New", "Start again with blank reels, or with a starter piece to play with", [this] { newMenu(); });
        add (openProject, "Open", "Open a project folder", [this] { ifSaved ([this] { openAs(); }); });
        add (saveProject, "Save", "Save the project (Ctrl+S)", [this] { save ({}); });
        add (import, "Import", "Bring sound files in as tapes on the shelf. You can also drop files on the window.", [this] { importFiles(); });
        if (rack != nullptr) add (audio, "Audio", "Choose the audio interface and MIDI inputs", [this] { if (onAudioSettings) onAudioSettings(); });
        else                 add (audio, "Tapes", "Where this song's tapes are kept", [this] { if (onTapes) onTapes(); });
        add (help, "Help", "The manual (F1), and about this program", [this] { helpMenu(); });
        add (masterRec, "REC MASTER", "Record everything you hear to a WAV file", [this] { toggleMaster(); });
        masterRec.setVisible (rack != nullptr);          // a host does this itself
        masterRec.setColour (juce::TextButton::buttonOnColourId, colours::red);

        toggle (lace, "One tape through all three", "Lace machine 1's tape past all three sets of heads, for echoes and long delays", [this]
        {
            juce::String why;
            if (! studio.setLaced (lace.getToggleState(), why)) say (why); else { say (studio.laced ? "One tape now runs through all three machines" : "Three separate tapes"); choose (0); }
        });
        toggle (sound, "Tape sound", "Hiss, saturation, dullness, wow and flutter. Off gives perfectly clean tape.", [this] { studio.tapeSound = sound.getToggleState(); });
        for (auto id : { juce::ToggleButton::textColourId, juce::ToggleButton::tickColourId, juce::ToggleButton::tickDisabledColourId }) { lace.setColour (id, colours::cream); sound.setColour (id, colours::cream); }

        add (helper, "Assistant", "Let an AI assistant on this computer work the controls, while you watch. Green: switched on. Amber: at work.", [this] { if (onAssistant) onAssistant(); });
        helper.setVisible (rack != nullptr); helper.setClickingTogglesState (false);

        keys.addItem ("Keyboard off", 1);
        for (int i = 0; i < 3; ++i) keys.addItem ("Keys play machine " + juce::String (i + 1), i + 2);
        for (int i = 0; rack != nullptr && i < Rack::slots; ++i) keys.addItem ("Keys play plugin " + juce::String (i + 1), i + 5);
        keys.addItem ("Keys play the keying unit", 8); keys.addItem ("Keys fire the gun", 9);
        keys.setTooltip ("What the MIDI keyboard plays. A tape machine changes speed in semitones and plays from mark A; middle C is the recorded pitch.");
        keys.setSelectedId (1, juce::dontSendNotification);
        keys.onChange = [this] { const int k = keys.getSelectedId(), was = keysNow(); if (k >= 5 && k < 8 && (was < 5 || was >= 8)) keysBefore = was; midi.setKeys (k < 5 ? k - 2 : k >= 8 ? k - 5 : -1); if (rack != nullptr) rack->setKeys (k < 5 || k >= 8 ? -1 : k - 5); else studio.changedSinceSave = true; if (k >= 5 && k < 8 && waits (k - 5)) played = k - 5; };
        keys.setWantsKeyboardFocus (false); addAndMakeVisible (keys);

        // Editing.
        add (markA, "Mark A", "Mark the tape at the replay head (A)", [this] { mark (true); });
        add (markB, "Mark B", "Mark the tape at the replay head (B)", [this] { mark (false); });
        add (toSound, "A to silence", "Move mark A to the silence just before the nearest sound, for a clean cut (Q)", [this] { snap(); });
        add (goA, "Play from A", "Play from mark A (Enter)", [this] { studio.playFrom (selected, first()); });
        add (cut, "Cut out", "Cut out A to B, put it on the shelf and join the ends (X)", [this] { edit (studio.cutOut (deckNow(), angle()), "Cut out and put on the shelf"); });
        add (copy, "Copy", "Copy A to B to the shelf (C)", [this] { edit (studio.copyOut (deckNow(), angle()), "Copied to the shelf"); });
        add (keep, "Keep only", "Throw away everything outside A to B", [this] { edit (studio.keepOnly (deckNow(), angle()), "Trimmed"); });
        add (loop, "Make loop", "Join A to B into a loop and lace it up (L)", [this] { juce::String why; const bool ok = studio.loopOut (deckNow(), angle(), why); if (! ok && why.isNotEmpty()) say (why); else edit (ok, "Loop made"); });
        add (turn, "Turn over", "Turn the tape end for end, so it plays backwards", [this] { edit (studio.turnOver (deckNow()), "Turned over"); });
        add (leader, "Leader", "Insert silent leader at A, as long as the note length chosen", [this] { edit (studio.insertLeader (deckNow(), noteInches(), angle()), "Leader inserted"); });
        add (dub, "Dub at speed", "Dub A to B at this machine's present speed to a new tape on the shelf (D)", [this] { dubSelection(); });
        add (undo, "Undo", "Undo the last change to this tape (Ctrl+Z)", [this] { edit (studio.undo (deckNow()), "Undone", "Nothing to undo"); });
        add (redo, "Redo", "Redo (Ctrl+Y)", [this] { edit (studio.redo (deckNow()), "Redone", "Nothing to redo"); });
        add (setB, "B = A + note", "Set mark B one note length after A (N)", [this] { auto& d = studio.decks[(size_t) deckNow()]; d.markB = juce::jmin (d.strip.lengthInches(), d.markA + noteInches()); });
        angleBox.addItem ("45 deg cut", 45); angleBox.addItem ("60 deg cut", 60); angleBox.addItem ("90 deg cut", 90);
        angleBox.setSelectedId (45, juce::dontSendNotification); angleBox.setTooltip ("45 degrees makes smooth joins. 90 gives a hard edge, and may click.");
        const char* notes[] = { "Whole", "Half", "Quarter", "Eighth", "Sixteenth", "Quarter triplet", "Eighth triplet" };
        for (int i = 0; i < 7; ++i) noteBox.addItem (notes[i], i + 1);
        noteBox.setSelectedId (3, juce::dontSendNotification); noteBox.setTooltip ("Note length");
        for (auto* c : { &angleBox, &noteBox }) { c->setWantsKeyboardFocus (false); addAndMakeVisible (c); }
        bpm.setText ("120", juce::dontSendNotification); bpm.setEditable (true); bpm.setJustificationType (juce::Justification::centred);
        bpm.setTooltip ("Beats per minute"); bpm.setColour (juce::Label::backgroundColourId, colours::cream); addAndMakeVisible (bpm);
        toggle (wave, "Waveform", "Show the sound on the tape. Turn off to work by ear.", [this] { block.showWave = wave.getToggleState(); });
        wave.setToggleState (true, juce::dontSendNotification);

        // Shelf.
        list.setModel (this); list.setRowHeight (38); addAndMakeVisible (list);
        add (put, "Lace up", "Put the chosen tape on the selected machine (double-click)", [this] { lacePicked(); });
        add (preview, "Preview", "Hear the chosen tape without lacing it up (P). Press again to stop. It plays at 15 inches a second, over the loudspeaker only, and is not recorded.", [this] { previewPicked(); });
        add (insert, "Insert at A", "Splice the chosen tape in at mark A", [this] { edit (studio.insertShelf (deckNow(), picked(), false, angle()), "Inserted"); });
        add (join, "Join to end", "Splice the chosen tape on after the last sound on the selected machine (J)", [this] { edit (studio.insertShelf (deckNow(), picked(), true, angle()), "Joined on"); });
        add (more, "More", "Rename, export, remove", [this] { shelfMenu(); });

        setWantsKeyboardFocus (true);
        choose (0);
        setSize (1320, 860);
        startTimerHz (30);
        if (studio.shelf.empty() && ! studio.changedSinceSave) { say ("Something to play with: press New and choose a starter piece"); messageAge = -30 * 20; }
    }
    ~MainView() override { stopTimer(); jobs.removeAllJobs (true, -1);       /* however long: a thread stopped by force half way through a tape would crash */ setLookAndFeel (nullptr); }

    /** Makes a starter piece, which takes a second or three, and then puts it in place of the present project. */
    void startPiece (int piece)
    {
        if (preparing) return;
        preparing = true; say ("Dubbing and cutting the tapes...");
        jobs.addJob ([safe = SafePointer<MainView> (this), piece, like = studio.soundSettings()]
        {
            auto kit = std::make_shared<starters::Kit> (starters::make (piece, like));
            juce::MessageManager::callAsync ([safe, kit]
            {
                if (safe == nullptr) return;
                safe->preparing = false; safe->say ({});
                safe->ifSaved ([safe, kit]
                {
                    if (safe == nullptr) return;
                    auto& v = *safe; const auto& a = starters::about (kit->piece); starters::lay (v.studio, *kit);
                    v.project = juce::File(); v.keys.setSelectedId (a.keys ? 8 : 1, juce::sendNotificationSync); v.choose (0); v.showPage (a.page);
                    v.studio.changedSinceSave = v.rack == nullptr;          // a host has to be told
                    v.say (a.help); v.messageAge = -30 * 30; v.changed();
                    v.opening = v.studio.desk.main == 0 ? 0.0f : -1.0f;      // the ones that sound all the time come up gently
                });
            });
        });
    }
    void say (const juce::String& t) { message = t; messageAge = 0; repaint (statusArea); }
    void choose (int i)
    {
        selected = studio.laced ? 0 : i; block.current = selected;
        for (int k = 0; k < 3; ++k) decks[k]->selected = k == i;
        repaint();
    }
    /** The manual that came with this program: beside the app, or in the plugin's Resources folder. */
    static juce::File manualFor (const juce::File& program)
    {
        const auto beside = program.getSiblingFile ("Radiophonic Studio Manual.pdf");
        return beside.existsAsFile() ? beside : program.getParentDirectory().getSiblingFile ("Resources").getChildFile (beside.getFileName());
    }
    void openManual()
    {
        const auto f = manualFor (juce::File::getSpecialLocation (juce::File::currentExecutableFile));
        if (! f.existsAsFile()) say ("The manual is missing. It should be at " + f.getFullPathName());
        else say (f.startAsProcess() ? "Opening the manual" : "No program on this computer opens PDF files. The manual is at " + f.getFullPathName());
    }
    void helpMenu()
    {
        juce::PopupMenu m; const juce::Component::SafePointer<MainView> safe (this);
        m.addItem ("Open the manual (F1)", [safe] { if (safe != nullptr) safe->openManual(); });
        m.addItem ("About Radiophonic Studio", [safe] { if (safe != nullptr) safe->showAbout(); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&help));
    }
    static constexpr int smallestWide = 1120, smallestHigh = 760;
    /** Restores a window's size and place, never so small that the spools shrink away. JUCE counts the title bar in its limits, so it is added. */
    static bool restoreWindow (juce::ResizableWindow& w, const juce::String& state)
    {
        const auto limit = [&w]
        {
            juce::BorderSize<int> frame; if (auto* p = w.getPeer()) if (const auto f = p->getFrameSizeIfPresent()) frame = *f;
            w.setResizeLimits (smallestWide + frame.getLeftAndRight(), smallestHigh + frame.getTopAndBottom(), 6000, 4000);
        };
        limit(); const bool restored = state.isNotEmpty() && w.restoreWindowStateFromString (state); if (restored) limit();       // again, as another screen may have another frame
        return restored;
    }
    void showAbout() { aboutBox.setVisible (true); aboutBox.toFront (false); if (isShowing()) grabKeyboardFocus(); }
    bool isAboutOpen() const { return aboutBox.isVisible(); }
    void refreshNow() { timerCallback(); }
    void refreshShelf() { list.updateContent(); list.repaint(); }
    juce::Component& assistantButton() { return helper; }
    /** Rings a knob or fader for a few seconds. False if it is not to be seen. */
    bool point (const juce::String& id)
    {
        const auto* k = knobFor (id, this); if (k == nullptr) return false;
        rings[id] = juce::Time::getMillisecondCounter() + 4000; repaint (ringRound (*k).getSmallestIntegerContainer().expanded (4)); return true;
    }
    void paintOverChildren (juce::Graphics& g) override
    {
        if (aboutBox.isVisible()) return;
        for (auto& [id, until] : rings) if (const auto* k = knobFor (id, this)) { g.setColour (colours::amber); g.drawRoundedRectangle (ringRound (*k), 7, 3); }
    }
    enum Page { tapePage, soundPage, treatmentPage, consolePage, eightPage, numPages };
    int shownPage() const { return shown; }
    SourceView& sourcesPage() { return bench; }
    TreatmentView& treatmentsPage() { return jackfield; }
    ConsoleView& consoleView() { return desk; }
    EightView& eightView() { return multitrack; }
    /** The other pages take the place of the machines and the editing block; the shelf stays. */
    void showPage (int p)
    {
        shown = p; const bool tape = p == tapePage;
        bench.setVisible (p == soundPage); jackfield.setVisible (p == treatmentPage); desk.setVisible (p == consolePage); multitrack.setVisible (p == eightPage); block.setVisible (tape);
        // The shelf serves whichever machine is on show.
        put.setButtonText (p == eightPage ? "Lay at A" : "Lace up"); put.setTooltip (p == eightPage ? "Put the chosen tape on the chosen track, from mark A (double-click)" : "Put the chosen tape on the selected machine (double-click)"); insert.setEnabled (p != eightPage); join.setEnabled (p != eightPage);
        for (auto* d : decks) d->setVisible (tape);
        for (auto* c : std::initializer_list<juce::Component*> { &markA, &markB, &toSound, &goA, &cut, &copy, &keep, &loop, &turn, &leader, &dub, &undo, &redo, &setB, &angleBox, &noteBox, &bpm, &wave }) c->setVisible (tape);
        for (int i = 0; i < numPages; ++i) page[i].setToggleState (i == p, juce::dontSendNotification);
        // Nothing else is using the keyboard: let it play what is on show.
        if (p == soundPage && midi.keysDeck < 0 && (rack == nullptr || rack->getKeys() < 0 || ! waits (rack->getKeys()))) { if (rack != nullptr) rack->setKeys (-1); midi.setKeys (MidiMap::keysPlayKeying); say ("The MIDI keyboard now plays the keying unit"); }
        repaint();
    }
    /** After the whole session has been replaced. */
    void reload() { shelfCount = studio.shelf.size(); list.updateContent(); list.repaint(); choose (0); }
    bool working() const { return jobs.getNumJobs() > 0; }

    /** Runs next at once if there is nothing to lose, or after asking. */
    void ifSaved (std::function<void()> next)
    {
        if (! studio.changedSinceSave) { next(); return; }
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle ("Save this project?")
                                          .withMessage ("There are tapes here that have not been saved.").withButton ("Save", 1).withButton ("Discard", 2).withButton ("Cancel", 0).withAssociatedComponent (this),
                                      [safe = SafePointer<MainView> (this), next] (int r)
                                      {
                                          if (safe == nullptr) return;
                                          if (r == 1) safe->save (next); else if (r == 2) next();
                                      });
    }

    /** Brings back an autosaved copy of the work in belongsTo, which may be none. Saving then goes there. */
    bool recover (const juce::File& kept, const juce::File& belongsTo)
    {
        if (! openFrom (kept, belongsTo.isDirectory() ? belongsTo : juce::File(), "Your unsaved work is back. Press Save to keep it.")) return false;
        studio.changedSinceSave = true; changed();
        return true;
    }

    void save (std::function<void()> then)
    {
        if (project != juce::File()) { saveTo (project, then); return; }
        chooser = std::make_unique<juce::FileChooser> ("Name this project (a folder will be made for it)", startFolder().getChildFile ("Radiophonic project"));
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles, [this, then] (const juce::FileChooser& c)
        {
            const auto f = c.getResult();
            if (f == juce::File()) return;
            if (f.existsAsFile() || (f.isDirectory() && f.getNumberOfChildFiles (juce::File::findFilesAndDirectories) > 0 && ! f.getChildFile ("project.xml").existsAsFile()))
            { say ("That name is already used by something else. Choose another."); return; }
            saveTo (f, then);
        });
    }

    // Juce ----------------------------------------------------------------------------------------

    void paint (juce::Graphics& g) override
    {
        g.fillAll (colours::room);
        g.setColour (colours::bench); g.fillRect (benchArea);
        if (shown == tapePage) art::panel (g, editArea.toFloat(), 6, colours::panel);
        for (const auto& a : { shelfArea, rackArea, knobArea }) art::panel (g, a.toFloat(), 6, colours::panel);
        g.setColour (colours::ink); g.setFont (juce::FontOptions (13.0f, juce::Font::bold));
        g.drawText (rack != nullptr ? "PLUGINS" : "WITH THE SONG", rackArea.reduced (10, 6).removeFromTop (16), juce::Justification::left);
        g.drawText ("TAPE SHELF", shelfArea.reduced (10, 6).removeFromTop (16), juce::Justification::left);

        if (shown == tapePage) paintInfo (g);
        g.setColour (colours::cream); g.setFont (juce::FontOptions (13.0f));
        g.drawText (jobs.getNumJobs() > 0 ? "Working..." : message.isNotEmpty() ? message : autosaveNote.isEmpty() ? deviceNote : deviceNote + "    " + autosaveNote, statusArea, juce::Justification::left);
        drawMeter (g, meterArea.toFloat(), studio.masterMeter, true);
        if (dropping) { g.setColour (colours::amber); g.drawRect (getLocalBounds(), 4); }
    }
    void paintInfo (juce::Graphics& g)
    {
        const auto& d = studio.decks[(size_t) deckNow()];
        const double len = std::abs (d.markB - d.markA), ips = d.ips();
        g.setFont (juce::FontOptions (12.5f));
        g.drawText ("Machine " + juce::String (deckNow() + 1) + "    A " + juce::String (d.markA, 2) + " in    B " + juce::String (d.markB, 2) + " in    length "
                        + juce::String (len, 2) + " in = " + juce::String (len / ips, 3) + " s at " + juce::String (ips, 1) + " ips        one note = " + juce::String (noteInches(), 2) + " in",
                    infoArea, juce::Justification::left);
    }

    void resized() override
    {
        aboutBox.setBounds (getLocalBounds());
        auto r = getLocalBounds().reduced (8);
        auto top = r.removeFromTop (64);
        auto bar = top.removeFromLeft (350);
        auto row = bar.removeFromTop (30);
        for (auto* b : { &newProject, &openProject, &saveProject, &import, &audio, &help }) b->setBounds (row.removeFromLeft (58).reduced (2));
        row = bar.removeFromTop (28); lace.setBounds (row.removeFromLeft (168).reduced (2)); if (rack != nullptr) helper.setBounds (row.removeFromRight (80).reduced (2)); sound.setBounds (row.reduced (2));
        auto right = top.removeFromRight (354);
        row = right.removeFromTop (30);
        masterRec.setBounds (row.removeFromLeft (140).reduced (2)); keys.setBounds (row.reduced (2));
        row = right.removeFromTop (30); meterArea = row.removeFromLeft (64).reduced (4, 9);
        for (int i = 0; i < numPages; ++i) page[i].setBounds (row.removeFromLeft (i == 0 ? 46 : i >= 3 ? 66 : 56).reduced (1, 3));
        knobArea = top.withSizeKeepingCentre (juce::jmin (480, top.getWidth() - 10), 64);
        auto k = knobArea.reduced (6, 0);
        const int kw = k.getWidth() / 6;
        for (auto* c : { &spacing, &hiss, &saturation, &wow, &flutter, &master }) c->setBounds (k.removeFromLeft (kw));
        r.removeFromTop (6);
        statusArea = r.removeFromBottom (20); r.removeFromBottom (4);

        shelfArea = r.removeFromRight (250); r.removeFromRight (8);
        rackArea = shelfArea.removeFromBottom (244); shelfArea.removeFromBottom (8);
        auto q = rackArea.reduced (8); q.removeFromTop (20);
        if (host != nullptr) host->setBounds (q);
        for (auto* v : plugins) { v->setBounds (q.removeFromTop (66)); q.removeFromTop (4); }
        auto s = shelfArea.reduced (8); s.removeFromTop (20);
        auto buttons = s.removeFromBottom (60); s.removeFromBottom (4);
        list.setBounds (s);
        row = buttons.removeFromTop (30); { const int third = row.getWidth() / 3; preview.setBounds (row.removeFromLeft (third).reduced (2)); put.setBounds (row.removeFromLeft (third).reduced (2)); insert.setBounds (row.reduced (2)); }
        join.setBounds (buttons.removeFromLeft (buttons.getWidth() / 2).reduced (2)); more.setBounds (buttons.reduced (2));

        bench.setBounds (r); jackfield.setBounds (r); desk.setBounds (r); multitrack.setBounds (r);
        editArea = r.removeFromBottom (juce::jlimit (230, 330, r.getHeight() * 36 / 100)); r.removeFromBottom (8);
        benchArea = r;
        auto dr = r.reduced (4);
        const int w = dr.getWidth() / 3;
        for (auto* d : decks) d->setBounds (dr.removeFromLeft (w).reduced (2));

        auto e = editArea.reduced (10, 8);
        auto rowB = e.removeFromBottom (30), rowA = e.removeFromBottom (30);
        infoArea = e.removeFromBottom (20);
        block.setBounds (e);
        const auto spread = [] (juce::Rectangle<int> line, std::initializer_list<juce::Component*> items)
        { const int n = (int) items.size(); int i = 0; const int x = line.getX(), total = line.getWidth(); for (auto* c : items) { c->setBounds (juce::Rectangle<int>::leftTopRightBottom (x + total * i / n, line.getY(), x + total * (i + 1) / n, line.getBottom()).reduced (2)); ++i; } };
        spread (rowA, { &markA, &markB, &toSound, &goA, &bpm, &noteBox, &setB, &leader, &wave });
        spread (rowB, { &cut, &copy, &keep, &loop, &turn, &dub, &angleBox, &undo, &redo });
    }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (aboutBox.isVisible())                                          // nothing behind it can be worked
        {
            const bool shut = k == juce::KeyPress::escapeKey || k == juce::KeyPress::returnKey; if (shut) aboutBox.setVisible (false);
            return shut || rack != nullptr;
        }
        const auto c = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
        if (k.getModifiers().isCommandDown())
        {
            if (c == 'z') (shown == eightPage ? multitrack.undo : undo).triggerClick(); else if (c == 'y') (shown == eightPage ? multitrack.redo : redo).triggerClick(); else if (c == 's') saveProject.triggerClick(); else return false;
            return true;
        }
        auto* d = decks[selected];
        if (k == juce::KeyPress::F1Key) { openManual(); return true; }
        if (k == juce::KeyPress::tabKey) { showPage ((shown + 1) % numPages); return true; }
        if (c == 'p') { preview.triggerClick(); return true; }          // the shelf is on every page
        if (shown == eightPage) return (rack != nullptr || (k != juce::KeyPress::spaceKey && k != juce::KeyPress::returnKey)) && multitrack.key (k);
        if (shown != tapePage && c != 'r' && k != juce::KeyPress::spaceKey && ! (c >= '1' && c <= '3')) return false;    // no unseen editing
        if (rack == nullptr && (k == juce::KeyPress::spaceKey || k == juce::KeyPress::returnKey)) return false;      // the host's own transport keys
        if (k == juce::KeyPress::spaceKey)
        {
            if (studio.decks[(size_t) deckNow()].transport != 0) d->stopAll(); else d->press (Transport::play);
            return true;
        }
        if (k == juce::KeyPress::returnKey) { goA.triggerClick(); return true; }
        if (c >= '1' && c <= '3') { choose ((int) c - '1'); return true; }
        const std::map<juce::juce_wchar, juce::TextButton*> shortcuts { { 'a', &markA }, { 'b', &markB }, { 'q', &toSound }, { 'x', &cut }, { 'c', &copy }, { 'l', &loop }, { 'd', &dub }, { 'n', &setB }, { 'j', &join } };
        if (const auto i = shortcuts.find (c); i != shortcuts.end()) { i->second->triggerClick(); return true; }
        if (c == 'r') { d->toggleRecord(); return true; }
        return false;
    }

    bool isInterestedInFileDrag (const juce::StringArray& f) override { return std::any_of (f.begin(), f.end(), [] (auto& n) { return juce::File (n).hasFileExtension ("wav;mp3;flac;aif;aiff;ogg;m4a;wma"); }); }
    void fileDragEnter (const juce::StringArray&, int, int) override { dropping = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { dropping = false; repaint(); }
    void filesDropped (const juce::StringArray& f, int, int) override { dropping = false; for (auto& n : f) importFile (juce::File (n)); }

private:
    /** What the MIDI keyboard plays, as numbered in its menu. */
    int keysNow() const { return rack != nullptr && rack->getKeys() >= 0 ? rack->getKeys() + 5 : midi.keysDeck < 3 ? midi.keysDeck + 2 : midi.keysDeck + 5; }
    void returnKeys()
    {
        const int to = keysBefore == 1 && shown == soundPage ? 8 : keysBefore; keysBefore = 1; keys.setSelectedId (to, juce::dontSendNotification); keys.onChange();
        say (to == 1 ? juce::String ("The MIDI keyboard is off") : keys.getText().replace ("Keys play", "The MIDI keyboard now plays").replace ("Keys fire", "The MIDI keyboard now fires"));
    }
    /** Something is in this slot for the keyboard to play, or will be. */
    bool waits (int n) const { return rack->isMissing (n) || rack->isBusy (n) || (rack->isLoaded (n) && rack->isInstrument (n)); }
    int keysBefore = 1, played = -1;                     // what the keyboard played before an instrument had it; and that instrument's slot
    void timerCallback() override
    {
        if (rack != nullptr) { studio.tick(); rack->tick(); rack->setTempo (tempo()); }   // the plugin does this with its window shut
        if (host != nullptr) host->refresh();
        openMain();
        for (auto* d : decks) d->refresh();
        for (auto* v : plugins) v->refresh();
        // The instrument has gone, or an effect is in its place: the keyboard goes back to what it played before.
        if (const int n = rack != nullptr ? rack->getKeys() : -1; n >= 0 && n == played && ! waits (n)) returnKeys(); else played = n >= 0 && waits (n) ? n : -1;
        keys.setSelectedId (keysNow(), juce::dontSendNotification);
        for (auto* k : { &spacing, &hiss, &saturation, &wow, &flutter, &master }) k->refresh();
        if (shown == soundPage) bench.refresh(); else if (shown == treatmentPage) jackfield.refresh(); else if (shown == consolePage) desk.refresh(); else if (shown == eightPage) multitrack.refresh(); else block.refresh();
        lace.setToggleState (studio.laced, juce::dontSendNotification); sound.setToggleState (studio.tapeSound, juce::dontSendNotification);
        masterRec.setToggleState (studio.isMasterRunning(), juce::dontSendNotification);
        if (++messageAge > 30 * 8) message.clear();
        for (auto i = rings.begin(); i != rings.end();) { const bool over = juce::Time::getMillisecondCounter() > i->second; if (const auto* k = knobFor (i->first, this)) repaint (ringRound (*k).getSmallestIntegerContainer().expanded (4)); if (over) i = rings.erase (i); else ++i; }
        if (assistantState) { const int now = assistantState(); if (now != helperShown) { helperShown = now; helper.setColour (juce::TextButton::buttonOnColourId, now == 2 ? colours::amber : colours::green); helper.setToggleState (now > 0, juce::dontSendNotification); helper.repaint(); } }
        if (list.getNumRowsOnScreen() >= 0 && shelfCount != studio.shelf.size()) { const bool grew = studio.shelf.size() > shelfCount; shelfCount = studio.shelf.size(); list.updateContent(); if (grew) list.selectRow ((int) shelfCount - 1); }
        const int heard = studio.auditioning();
        if (heard != previewShown) { previewShown = heard; list.repaint(); }
        const bool thisOne = heard != 0 && juce::isPositiveAndBelow (picked(), (int) studio.shelf.size()) && studio.shelf[(size_t) picked()].id == heard;
        preview.setButtonText (thisOne ? "Stop" : "Preview"); preview.setToggleState (thisOne, juce::dontSendNotification);
        if (studio.changedSinceSave != wasChanged) changed();
        repaint (infoArea); repaint (statusArea); repaint (meterArea);
    }
    /** Brings the Main fader up over four seconds, unless someone else moves it. */
    void openMain()
    {
        if (opening < 0) return;
        if (studio.desk.main != opening) { opening = -1; return; }
        opening = juce::jmin (ConsoleControls::unity, opening + ConsoleControls::unity / (30 * 4)); studio.desk.main = opening;
        if (opening >= ConsoleControls::unity) opening = -1;
    }
    void changed() { wasChanged = studio.changedSinceSave; if (onTitle) onTitle(); }

    void add (juce::TextButton& b, const juce::String& text, const juce::String& tip, std::function<void()> f)
    {
        b.setButtonText (text); b.setTooltip (tip); b.setWantsKeyboardFocus (false); b.onClick = std::move (f); addAndMakeVisible (b);
    }
    void toggle (juce::ToggleButton& b, const juce::String& text, const juce::String& tip, std::function<void()> f)
    {
        b.setButtonText (text); b.setTooltip (tip); b.setWantsKeyboardFocus (false); b.onClick = std::move (f); addAndMakeVisible (b);
    }

    static const Knob* knobFor (const juce::String& id, const juce::Component* in)
    {
        for (auto* c : in->getChildren()) if (c->isVisible()) { if (auto* k = dynamic_cast<const Knob*> (c); k != nullptr && k->controlId() == id) return k; if (auto* k = knobFor (id, c)) return k; }
        return nullptr;
    }
    juce::Rectangle<float> ringRound (const Knob& k) const { return getLocalArea (&k, k.getLocalBounds()).toFloat().expanded (1); }
    int deckNow() const { return studio.laced ? 0 : selected; }
    double angle() const { return angleBox.getSelectedId(); }
    double first() const { const auto& d = studio.decks[(size_t) deckNow()]; return juce::jmin (d.markA, d.markB); }
    double tempo() const { const double t = bpm.getText().getDoubleValue(); return juce::jlimit (20.0, 400.0, t > 0 ? t : 120.0); }
    double noteInches() const
    {
        const double beats[] = { 4, 2, 1, 0.5, 0.25, 2.0 / 3, 1.0 / 3 };
        return beats[juce::jlimit (0, 6, noteBox.getSelectedId() - 1)] * 60 / tempo() * studio.decks[(size_t) deckNow()].ips();
    }
    void mark (bool a) { auto& d = studio.decks[(size_t) deckNow()]; (a ? d.markA : d.markB) = block.head(); }
    void snap()
    {
        auto& d = studio.decks[(size_t) deckNow()];
        d.markA = edits::beforeSound (d.strip, d.markA, angle());
        if (d.transport == (int) Transport::stop && ! d.record) d.goTo = d.markA;
    }
    void edit (bool ok, const juce::String& done, const juce::String& failed = "Set marks A and B first, and stop recording")
    {
        say (ok ? done : studio.canEdit (deckNow()) ? failed : "Wait for the recording to finish");
    }
    void dubSelection()
    {
        const int n = deckNow();
        const auto& d = studio.decks[(size_t) n];
        const double a = juce::jmin (d.markA, d.markB), b = juce::jmax (d.markA, d.markB), ips = d.ips(), nominal = d.nominal;
        if (! studio.canEdit (n) || b - a < 0.05) { edit (false, {}); return; }
        if (b - a > Studio::reelInches || (b - a) / ips * 15 > Studio::reelInches * 2) { say ("That is too long to dub in one go"); return; }
        const auto piece = edits::copy (d.strip, a, b, angle());
        const auto notes = juce::String (d.machine().name) + " dub of \"" + d.name + "\" " + juce::String (a, 2) + " to " + juce::String (b, 2) + " in, at " + juce::String (ips, 2) + " ips (" + juce::String (d.semitones.load(), 1) + " st)";
        jobs.addJob ([safe = SafePointer<MainView> (this), piece, ips, nominal, notes, settings = studio.soundSettings (n)]
        {
            auto made = std::make_shared<tape::Strip> (edits::dub (piece, ips, nominal, settings));
            juce::MessageManager::callAsync ([safe, made, notes] { if (safe != nullptr) { safe->studio.putOnShelf (*made, safe->studio.freshName ("Dub"), notes); safe->say ("Dubbed to the shelf"); } });
        });
    }

    // Starters
    void newMenu()
    {
        juce::PopupMenu p; const SafePointer<MainView> safe (this);
        p.addItem ("Blank reels", [safe] { if (safe != nullptr) safe->ifSaved ([safe] { if (safe == nullptr) return; safe->studio.reset(); safe->project = juce::File(); safe->say ("New project"); safe->changed(); }); });
        p.addSectionHeader ("Starter pieces");
        for (int i = 0; i < starters::pieces; ++i) p.addItem (starters::about (i).name, [safe, i] { if (safe != nullptr) safe->startPiece (i); });
        p.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (newProject));
    }
    void addStarterTapes()
    {
        say ("Making the starter tapes...");
        jobs.addJob ([safe = SafePointer<MainView> (this), like = studio.soundSettings()]
        {
            auto made = std::make_shared<std::vector<starters::Tape>> (starters::makeTapes (like));
            juce::MessageManager::callAsync ([safe, made] { if (safe == nullptr) return; for (auto& t : *made) safe->studio.putOnShelf (t.strip, t.name, t.notes); safe->say ("The starter tapes are on the shelf"); });
        });
    }

    // Files
    juce::File startFolder() const { return project != juce::File() ? project.getParentDirectory() : juce::File::getSpecialLocation (juce::File::userDocumentsDirectory); }
    void saveTo (const juce::File& f, std::function<void()> then)
    {
        juce::String error;
        if (! studio.save (f, error)) { say (error); return; }
        project = f; say ("Saved to " + f.getFullPathName()); changed();
        if (then) then();
    }
    bool openFrom (const juce::File& f, const juce::File& belongsTo, const juce::String& done)
    {
        juce::String error;
        if (! studio.open (f, error)) { say (error); return false; }
        keysBefore = 1; if (rack != nullptr && rack->getKeys() >= 0) midi.keysDeck = -1;
        project = belongsTo; choose (0); say (rack != nullptr && rack->problem.isNotEmpty() ? rack->problem : done); if (rack == nullptr) studio.changedSinceSave = true; changed();
        return true;
    }
    void openAs()
    {
        chooser = std::make_unique<juce::FileChooser> ("Open a project folder", startFolder());
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectDirectories, [this] (const juce::FileChooser& c)
        {
            const auto f = c.getResult();
            if (f != juce::File()) openFrom (f, f, "Opened " + f.getFileName());
        });
    }
    void importFiles()
    {
        chooser = std::make_unique<juce::FileChooser> ("Import sound files", juce::File(), "*.wav;*.mp3;*.flac;*.aif;*.aiff;*.ogg;*.m4a;*.wma");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                              [this] (const juce::FileChooser& c) { for (auto& f : c.getResults()) importFile (f); });
    }
    void importFile (const juce::File& f)
    {
        jobs.addJob ([safe = SafePointer<MainView> (this), f]
        {
            auto made = std::make_shared<tape::Strip>(); juce::String error;
            const bool ok = Studio::readAudio (f, *made, error);
            juce::MessageManager::callAsync ([safe, made, ok, error, f]
            {
                if (safe == nullptr) return;
                if (ok) safe->studio.putOnShelf (*made, f.getFileNameWithoutExtension(), "Imported from " + f.getFullPathName());
                safe->say (ok ? "Imported " + f.getFileName() : f.getFileName() + ": " + error);
            });
        });
    }
    void exportTape (const tape::Strip& s, const juce::String& name)
    {
        chooser = std::make_unique<juce::FileChooser> ("Export as WAV", startFolder().getChildFile (juce::File::createLegalFileName (name) + ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this, s] (const juce::FileChooser& c)
        {
            if (c.getResult() == juce::File()) return;
            const auto f = c.getResult().withFileExtension ("wav"); juce::String error;
            say (Studio::writeTape (f, s, 15, error) ? "Exported " + f.getFullPathName() : error);
        });
    }
    void toggleMaster()
    {
        if (studio.isMasterRunning()) { studio.stopMaster(); say ("Master recording finished: " + masterFile.getFullPathName()); return; }
        chooser = std::make_unique<juce::FileChooser> ("Record the master to", startFolder().getNonexistentChildFile ("Master", ".wav"), "*.wav");
        chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting, [this] (const juce::FileChooser& c)
        {
            if (c.getResult() == juce::File()) return;
            masterFile = c.getResult().withFileExtension ("wav"); juce::String error;
            say (studio.startMaster (masterFile, error) ? "Recording the master. Press again to stop." : error);
        });
    }

    // Shelf
    int picked() const { return list.getSelectedRow(); }
    int getNumRows() override { return (int) studio.shelf.size(); }
    void paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool on) override
    {
        if (! juce::isPositiveAndBelow (row, (int) studio.shelf.size())) return;
        const auto& t = studio.shelf[(size_t) row];
        g.setColour (on ? colours::amber : row % 2 == 0 ? colours::cream : colours::cream.darker (0.05f)); g.fillRect (0, 0, w, h - 1);
        art::cached (g, { 2, 4, 30, 30 }, "reel", [] (juce::Graphics& p, juce::Rectangle<float> r, juce::Image&) { art::draw (p, art::pack(), r.withSizeKeepingCentre (21, 21)); art::drawSpool (p, r.getCentre(), 11.5f, 0); });
        g.setColour (colours::ink); g.setFont (juce::FontOptions (13.0f, juce::Font::bold)); g.drawText (t.name, 34, 3, w - 38, 17, juce::Justification::left);
        g.setFont (juce::FontOptions (11.5f));
        g.drawText (juce::String (t.strip.lengthInches(), 2) + " in, " + juce::String (t.strip.lengthInches() / 15, 2) + " s" + (t.strip.isLoop() ? ", loop" : "") + (t.lost.isNotEmpty() ? ", MISSING" : t.id == studio.auditioning() ? ", PLAYING" : ""), 34, 19, w - 38, 15, juce::Justification::left);
    }
    juce::String getTooltipForRow (int row) override { return juce::isPositiveAndBelow (row, (int) studio.shelf.size()) ? studio.shelf[(size_t) row].notes : juce::String(); }
    void listBoxItemDoubleClicked (int, const juce::MouseEvent&) override { lacePicked(); }
    void listBoxItemClicked (int, const juce::MouseEvent& e) override { if (e.mods.isPopupMenu()) shelfMenu (true); }
    /** Plays the chosen tape, or stops it if it is the one playing. */
    void previewPicked()
    {
        const int row = picked(); juce::String why;
        if (juce::isPositiveAndBelow (row, (int) studio.shelf.size()) && studio.shelf[(size_t) row].id == studio.auditioning()) studio.stopAudition();
        else if (studio.audition (row, why)) say ("Playing " + studio.shelf[(size_t) row].name + " from the shelf");
        else say (why);
    }
    void lacePicked()
    {
        if (shown == eightPage) { multitrack.layDown (picked()); return; }
        if (picked() < 0) { say ("Choose a tape on the shelf first"); return; }
        if (! studio.canEdit (deckNow())) { say ("Wait for the recording to finish"); return; }
        const auto t = studio.shelf[(size_t) picked()];
        if (t.lost.isNotEmpty()) { say (t.name + " is missing. Press Tapes to look for it."); return; }
        if (studio.laced && t.strip.isLoop() && t.strip.lengthInches() < 2.0 * studio.spacing + Studio::shortestRecordableLoop) { say ("That loop is too short to reach round all three machines"); return; }
        studio.stopAudition();
        studio.load (deckNow(), t.strip, t.name, "Lace up " + t.name);
        say (t.name + " is on machine " + juce::String (deckNow() + 1));
    }
    void shelfMenu (bool atMouse = false)              // a right-click, or the More button
    {
        const int row = picked(); const bool any = row >= 0;
        juce::PopupMenu p;
        p.addItem ("Rename", any, false, [this, row] { rename (row); });
        p.addItem ("Export as WAV", any, false, [this, row] { exportTape (studio.shelf[(size_t) row].strip, studio.shelf[(size_t) row].name); });
        p.addItem ("Export the tape on machine " + juce::String (deckNow() + 1), [this] { auto& d = studio.decks[(size_t) deckNow()]; exportTape (d.strip, d.name); });
        p.addItem ("Put the tape on machine " + juce::String (deckNow() + 1) + " on the shelf", [this] { auto& d = studio.decks[(size_t) deckNow()]; studio.putOnShelf (d.strip, d.name == "Blank reel" ? studio.freshName ("Reel") : d.name, "Copied from machine " + juce::String (deckNow() + 1)); });
        p.addItem ("New blank reel on machine " + juce::String (deckNow() + 1), studio.canEdit (deckNow()), false, [this] { studio.load (deckNow(), tape::Strip::blank (Studio::reelInches), "Blank reel", "Blank reel"); });
        p.addSeparator();
        p.addItem ("Remove from shelf", any, false, [this, row] { studio.takeOffShelf (row); say ("Removed. \"Restore last removed\" brings it back."); });
        p.addItem ("Add the starter tapes", [this] { addStarterTapes(); });
        p.addItem ("Restore last removed", [this] { if (! studio.restoreToShelf()) say ("Nothing to restore"); });
        const auto beside = juce::PopupMenu::Options().withTargetComponent (more); p.showMenuAsync (atMouse ? beside.withMousePosition() : beside);
    }
    void rename (int row)
    {
        auto* w = new juce::AlertWindow ("Rename tape", {}, juce::MessageBoxIconType::NoIcon, this);
        w->addTextEditor ("name", studio.shelf[(size_t) row].name);
        w->addButton ("OK", 1, juce::KeyPress (juce::KeyPress::returnKey)); w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
        w->enterModalState (true, juce::ModalCallbackFunction::create ([this, w, row, safe = SafePointer<MainView> (this)] (int r)
        {
            const auto name = w->getTextEditorContents ("name").trim();
            if (safe != nullptr && r == 1 && name.isNotEmpty() && juce::isPositiveAndBelow (row, (int) studio.shelf.size())) { studio.shelf[(size_t) row].name = name; studio.changedSinceSave = true; list.repaint(); }
        }), true);
    }

    Look look;
    Studio& studio; MidiMap& midi; Rack* rack;
    std::unique_ptr<HostPanel> host;
    juce::OwnedArray<SlotView> plugins;
    juce::OwnedArray<DeckView> decks;
    EditBlock block;
    SourceView bench { studio, midi };
    TreatmentView jackfield { studio, midi };
    ConsoleView desk { studio, midi };
    EightView multitrack { studio, midi };
    AboutView aboutBox;
    int shown = tapePage;
    Knob spacing, hiss, saturation, wow, flutter, master;
    juce::TextButton newProject, openProject, saveProject, import, audio, help, helper, masterRec, page[numPages], markA, markB, toSound, goA, cut, copy, keep, loop, turn, leader, dub, undo, redo, setB, preview, put, insert, join, more;
    juce::ToggleButton lace, sound, wave;
    juce::ComboBox keys, angleBox, noteBox;
    juce::Label bpm;
    juce::ListBox list;
    juce::TooltipWindow tips { this, 600 };
    std::unique_ptr<juce::FileChooser> chooser;
    juce::ThreadPool jobs { juce::ThreadPoolOptions{}.withNumberOfThreads (2) };
    juce::Rectangle<int> benchArea, editArea, shelfArea, rackArea, infoArea, statusArea, meterArea, knobArea;
    juce::String message; juce::File masterFile;
    std::map<juce::String, juce::uint32> rings; int helperShown = 0;
    float opening = -1;                                  // where openMain has got to, or -1
    int selected = 0, messageAge = 0, previewShown = 0; size_t shelfCount = 0; bool wasChanged = false, dropping = false, preparing = false;
};
