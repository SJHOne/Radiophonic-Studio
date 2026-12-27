#include "MainView.h"
#include "Autosave.h"
#include "Assistant.h"
#include "Splash.h"

/** Connects the bench to an audio interface and MIDI. */
class Devices : private juce::AudioIODeviceCallback, private juce::MidiInputCallback
{
public:
    Devices (Studio& s, MidiMap& m, Rack& r, juce::PropertiesFile& p) : studio (s), midi (m), rack (r), settings (p)
    {
        const auto saved = settings.getXmlValue ("audio");
        juce::String error;
        if (saved != nullptr) error = manager.initialise (2, 2, saved.get(), true);
        else if (! tryAsio()) error = manager.initialiseWithDefaultDevices (2, 2);
        if (saved == nullptr) for (auto& d : juce::MidiInput::getAvailableDevices()) manager.setMidiInputDeviceEnabled (d.identifier, true);
        problem = error;
        manager.addAudioCallback (this);
        manager.addMidiInputDeviceCallback ({}, this);
    }
    ~Devices() override
    {
        manager.removeMidiInputDeviceCallback ({}, this);
        manager.removeAudioCallback (this);
        remember();
        *alive = false;
    }
    std::atomic<int> blocks { 0 };
    bool keepSettings = true;
    void remember() { if (! keepSettings) return; if (const auto x = manager.createStateXml()) settings.setValue ("audio", x.get()); }
    juce::String describe() const
    {
        auto* d = manager.getCurrentAudioDevice();
        if (d == nullptr) return "No audio device is open. " + problem + "  Press Audio to choose one.";
        const double ms = 1000.0 * (d->getInputLatencyInSamples() + d->getOutputLatencyInSamples()) / juce::jmax (1.0, d->getCurrentSampleRate());
        return d->getTypeName() + ": " + d->getName() + ", " + juce::String (d->getCurrentSampleRate() / 1000, 1) + " kHz, " + juce::String (d->getCurrentBufferSizeSamples())
             + " samples, " + juce::String (d->getActiveInputChannels().countNumberOfSetBits()) + " in, round trip " + juce::String (ms, 1) + " ms";
    }
    juce::AudioDeviceManager manager;

private:
    /** First run: use the first ASIO driver that opens with an input. */
    bool tryAsio()
    {
        manager.initialise (0, 0, nullptr, false);
        for (auto* type : manager.getAvailableDeviceTypes())
        {
            if (type->getTypeName() != "ASIO") continue;
            type->scanForDevices();
            for (auto& name : type->getDeviceNames())
            {
                manager.setCurrentAudioDeviceType ("ASIO", true);
                juce::AudioDeviceManager::AudioDeviceSetup setup;
                setup.inputDeviceName = setup.outputDeviceName = name;
                setup.useDefaultInputChannels = setup.useDefaultOutputChannels = false;
                setup.inputChannels.setRange (0, 2, true); setup.outputChannels.setRange (0, 2, true);
                if (manager.setAudioDeviceSetup (setup, true).isEmpty())
                    if (auto* d = manager.getCurrentAudioDevice(); d != nullptr && d->getActiveInputChannels().countNumberOfSetBits() > 0) return true;
            }
        }
        return false;
    }
    void audioDeviceAboutToStart (juce::AudioIODevice* d) override { studio.stopMaster(); studio.eight.inputDelay = d->getInputLatencyInSamples(); studio.eight.outputDelay = d->getOutputLatencyInSamples(); rack.prepare (d->getCurrentSampleRate(), d->getCurrentBufferSizeSamples()); }
    void audioDeviceStopped() override {}
    void audioDeviceIOCallbackWithContext (const float* const* in, int numIn, float* const* out, int numOut, int n, const juce::AudioIODeviceCallbackContext&) override
    {
        rack.process (in, numIn, out, numOut, n);
        ++blocks;
    }
    void handleIncomingMidiMessage (juce::MidiInput*, const juce::MidiMessage& m) override
    {
        if (! midi.takes (m)) { if (! midi.toSources (m)) rack.midiIn (m); }      // straight to what is being played, with no delay
        if (m.isController() || m.isNoteOnOrOff())
            juce::MessageManager::callAsync ([this, m, ok = alive] { if (*ok) midi.handle (m); });
    }

    Studio& studio; MidiMap& midi; Rack& rack; juce::PropertiesFile& settings;
    juce::String problem;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);         // message thread only
};

class StudioApp : public juce::JUCEApplication
{
public:
    const juce::String getApplicationName() override    { return JUCE_APPLICATION_NAME_STRING; }
    const juce::String getApplicationVersion() override { return JUCE_APPLICATION_VERSION_STRING; }
    bool moreThanOneInstanceAllowed() override          { return getCommandLineParameters().contains ("--check-plugin"); }

    /** --check-audio <file>: opens the default interface for two seconds, writes a report, and quits.
        Plays only silence, keeps no sound and changes no settings. */
    void checkAudio (const juce::File& report)
    {
        blank = std::make_unique<juce::PropertiesFile> (juce::File::createTempFile (".settings"), juce::PropertiesFile::Options{});
        studio = std::make_unique<Studio>(); midi = std::make_unique<MidiMap> (*studio); rack = std::make_unique<Rack> (*studio);
        devices = std::make_unique<Devices> (*studio, *midi, *rack, *blank);
        devices->keepSettings = false;
        juce::Timer::callAfterDelay (2000, [this, report]
        {
            juce::StringArray inputs;
            for (auto& d : juce::MidiInput::getAvailableDevices()) if (devices->manager.isMidiInputDeviceEnabled (d.identifier)) inputs.add (d.name);
            auto* d = devices->manager.getCurrentAudioDevice();
            report.replaceWithText (devices->describe() + "\nblocks in 2 s: " + juce::String (devices->blocks.load())
                + "\ninput 1 peak: " + juce::String (juce::Decibels::gainToDecibels (studio->decks[0].inputMeter.load(), -140.0f), 1) + " dBFS"
                + "\ndropouts: " + juce::String (d != nullptr ? d->getXRunCount() : -1) + "\nprocessor load: " + percent (devices->manager.getCpuUsage())
                + "\nMIDI inputs open: " + inputs.joinIntoString (", ") + "\n");
            quit();
        });
    }

    void initialise (const juce::String& args) override
    {
        if (const auto a = getCommandLineParameterArray(); a.size() == 3 && a[0] == "--check-plugin")
        {
            juce::MessageManager::callAsync ([a] { Rack::checkPluginAndExit (a[1], juce::File (a[2])); });
            return;
        }
        if (args.startsWith ("--check-audio ")) { checkAudio (juce::File (args.fromFirstOccurrenceOf (" ", false, false).unquoted())); return; }
        splash = std::make_unique<Splash> (getApplicationVersion());
        juce::PropertiesFile::Options o;
        o.applicationName = getApplicationName(); o.folderName = "Radiophonic Studio"; o.filenameSuffix = ".settings"; o.osxLibrarySubFolder = "Application Support";
        properties.setStorageParameters (o);
        auto& p = *properties.getUserSettings();
        studio = std::make_unique<Studio>();
        midi = std::make_unique<MidiMap> (*studio); rack = std::make_unique<Rack> (*studio);
        midi->fromText (p.getValue ("midi"));
        if (const auto x = p.getXmlValue ("plugins")) rack->knownFromXml (*x);
        rack->onKnown = [this] { properties.getUserSettings()->setValue ("plugins", rack->knownToXml().get()); };
        midi->onLearned = [this] { properties.getUserSettings()->setValue ("midi", midi->toText()); window->view->say ("MIDI knob tied"); };
        devices = std::make_unique<Devices> (*studio, *midi, *rack, p);
        window = std::make_unique<Window> (*this);
        autosave = std::make_unique<Autosave> (*studio);
        autosave->project = [this] { return window->view->project; };
        autosave->onProblem = [this] (juce::String t) { window->view->say (t); };
        setUpAssistant();
        offerRecovery();
        everySecond.startTimer (1000);
        splash->finish();
    }
    /** Off until someone switches it on; after that it is remembered, and the button shows it. */
    void setUpAssistant()
    {
        auto& p = *properties.getUserSettings(); helper = std::make_unique<Assistant> (*studio, p.getValue ("assistantKey"), getApplicationVersion()); p.setValue ("assistantKey", helper->getKey());
        helper->showIn (*window->view); window->view->onAssistant = [this] { assistantMenu(); };
        if (p.getBoolValue ("assistant")) turnAssistant (true);
    }
    void turnAssistant (bool on)
    {
        juce::String why; const bool ok = helper->turn (on, why); if (ok) properties.getUserSettings()->setValue ("assistant", on);
        window->view->say (! ok ? why : on ? "An assistant on this computer may now work the controls. To connect one, press Assistant and copy the command." : "The assistant is switched off");
    }
    void assistantMenu()
    {
        juce::PopupMenu m, did; const auto& diary = helper->tools.diary(); for (int i = juce::jmax (0, diary.size() - 25); i < diary.size(); ++i) did.addItem (diary[i], false, false, nullptr);
        m.addItem ("Let an assistant work the controls", true, helper->isOn(), [this] { turnAssistant (! helper->isOn()); }); m.addSeparator();
        m.addItem ("Copy the command for Claude Code", [this] { juce::SystemClipboard::copyTextToClipboard (helper->claudeCommand()); window->view->say ("Copied. Paste it into a terminal once, then start Claude Code again. It holds a private key."); });
        m.addItem ("Copy the settings for other assistants", [this] { juce::SystemClipboard::copyTextToClipboard (helper->details()); window->view->say ("Copied, as the JSON that most assistants take. It holds a private key."); }); m.addSeparator();
        m.addSubMenu ("What it has done", did, diary.size() > 0);
        m.addItem ("Undo its last change", diary.size() > 0, false, [this] { juce::String t; if (! helper->tools.undoLast (t)) window->view->say (t); });
        m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (window->view->assistantButton()));
    }
    /** If the last session ended without saving or discarding its work, offer it back. */
    void offerRecovery()
    {
        const auto found = autosave->leftovers();
        if (found.empty()) return;
        splash->dismiss();                                               // it would cover the question
        const auto x = found.front();
        juce::AlertWindow::showAsync (juce::MessageBoxOptions().withIconType (juce::MessageBoxIconType::QuestionIcon).withTitle ("Bring back unsaved work?")
                                          .withMessage ("The studio closed before " + (x.project == juce::File() ? juce::String ("an untitled project") : x.project.getFileName()) + " was saved. There is a copy from "
                                                        + x.when.formatted ("%H:%M on %d %B") + ".\n\nBringing it back does not change your saved project until you press Save.")
                                          .withButton ("Bring back", 1).withButton ("Delete it", 2).withButton ("Later", 0).withAssociatedComponent (window->view),
                                      [this, x] (int r)
                                      {
                                          if (window == nullptr) return;
                                          if (r == 1) { if (window->view->recover (x.folder, x.project)) autosave->adopt (x); }
                                          else if (r == 2) { autosave->remove (x); offerRecovery(); }
                                      });
    }
    void shutdown() override
    {
        splash.reset();
        if (window == nullptr) { devices.reset(); rack.reset(); midi.reset(); studio.reset(); return; }
        properties.getUserSettings()->setValue ("window", window->getWindowStateAsString());
        properties.getUserSettings()->setValue ("midi", midi->toText());
        everySecond.stopTimer(); if (window != nullptr) { window->view->assistantState = nullptr; window->view->onAssistant = nullptr; } helper.reset(); autosave.reset();
        devices.reset(); window.reset(); rack.reset(); midi.reset(); studio.reset();
        properties.saveIfNeeded();
    }
    void systemRequestedQuit() override { window->view->ifSaved ([this] { if (autosave != nullptr) autosave->clear(); quit(); }); }

private:
    struct Window : juce::DocumentWindow
    {
        explicit Window (StudioApp& a) : DocumentWindow (JUCE_APPLICATION_NAME_STRING, colours::room, allButtons)
        {
            setUsingNativeTitleBar (true);
            view = new MainView (*a.studio, *a.midi, a.rack.get());
            view->deviceNote = a.devices->describe();
            view->onAudioSettings = [this, &a] { showAudio (a); };
            view->onTitle = [this, &a]
            {
                setName ((view->project == juce::File() ? juce::String ("Untitled") : view->project.getFileName()) + (a.studio->changedSinceSave ? " *" : "") + " - " + JUCE_APPLICATION_NAME_STRING);
            };
            setContentOwned (view, true);
            setResizable (true, false);
            if (! MainView::restoreWindow (*this, a.properties.getUserSettings()->getValue ("window"))) centreWithSize (getWidth(), getHeight());
            setVisible (true); view->onTitle(); view->grabKeyboardFocus();
        }
        void showAudio (StudioApp& a)
        {
            auto selector = std::make_unique<juce::AudioDeviceSelectorComponent> (a.devices->manager, 1, 2, 1, 2, true, false, false, false);
            selector->setLookAndFeel (&plain); selector->setSize (560, 520);
            struct Holder : juce::Component
            {
                Holder (std::unique_ptr<juce::Component> c, std::function<void()> f) : child (std::move (c)), done (std::move (f)) { setSize (child->getWidth(), child->getHeight()); addAndMakeVisible (*child); }
                ~Holder() override { child->setLookAndFeel (nullptr); done(); }
                void resized() override { child->setBounds (getLocalBounds()); }
                std::unique_ptr<juce::Component> child; std::function<void()> done;
            };
            juce::DialogWindow::LaunchOptions o;
            o.dialogTitle = "Audio and MIDI"; o.dialogBackgroundColour = plain.findColour (juce::ResizableWindow::backgroundColourId); o.resizable = false;
            o.content.setOwned (new Holder (std::move (selector), [safe = juce::Component::SafePointer<MainView> (view), &a]
            { if (safe != nullptr && a.devices != nullptr) { safe->deviceNote = a.devices->describe(); a.devices->remember(); } }));
            o.componentToCentreAround = this;
            o.launchAsync();
        }
        void closeButtonPressed() override { JUCEApplication::getInstance()->systemRequestedQuit(); }
        MainView* view = nullptr;
        juce::LookAndFeel_V4 plain;
    };

    juce::ApplicationProperties properties;
    std::unique_ptr<juce::PropertiesFile> blank;
    std::unique_ptr<Splash> splash;
    std::unique_ptr<Studio> studio; std::unique_ptr<MidiMap> midi; std::unique_ptr<Rack> rack; std::unique_ptr<Devices> devices; std::unique_ptr<Window> window;
    std::unique_ptr<Autosave> autosave; std::unique_ptr<Assistant> helper;
    juce::TimedCallback everySecond { [this] { autosave->check(); window->view->autosaveNote = autosave->note(); } };
};

START_JUCE_APPLICATION (StudioApp)
