#pragma once
#include "Studio.h"
#include <juce_audio_utils/juce_audio_utils.h>
#if JUCE_WINDOWS
extern "C" __declspec (dllimport) unsigned int __stdcall SetErrorMode (unsigned int);
extern "C" __declspec (dllimport) int __stdcall TerminateProcess (void*, unsigned int);
extern "C" __declspec (dllimport) void* __stdcall GetCurrentProcess();
#endif

/** Three slots for VST3 plugins beside the tape machines. A slot's output can be recorded by any machine and
    heard directly; its input can come from a microphone, a machine or another slot.

    process(), midiIn() and prepare() are called by the audio, MIDI and device code; the rest belongs to the
    message thread. Machines reach an effect one audio block late. Plugins are heard and recorded in mono. */
class Rack : private juce::AudioProcessorListener
{
public:
    static constexpr int slots = 3;

    explicit Rack (Studio& s) : studio (s)
    {
        juce::addDefaultFormatsToManager (formats);
        prepare (48000, 512);
        studio.onSave = [this] (juce::XmlElement& x) { save (x); };
        studio.onOpen = [this] (const juce::XmlElement& x) { open (x); };
        studio.onReset = [this] { clear(); };
    }
    ~Rack() override
    {
        studio.onSave = nullptr; studio.onOpen = nullptr; studio.onReset = nullptr;
        *alive = false;
        stopping = true;
        jobs.removeAllJobs (true, 10000);
        clear();
    }

    // Audio ---------------------------------------------------------------------------------------

    /** With audio stopped. */
    void prepare (double sampleRate, int blockSize)
    {
        rate = sampleRate; block = juce::jmax (16, blockSize);
        collector.reset (rate);
        incoming.ensureSize (8192);
        for (auto& r : replay) r.assign ((size_t) block, 0.0f);
        for (auto& r : ring) r.assign ((size_t) juce::nextPowerOfTwo (2 * block), 0.0f);
        for (auto& r : jackSound) r.assign ((size_t) block, 0.0f);
        for (auto& r : jackRing) r.assign ((size_t) juce::nextPowerOfTwo (2 * block), 0.0f);
        written = 0;
        for (auto& s : slot)
        {
            const juce::SpinLock::ScopedLockType lock (s.lock);
            s.out.assign ((size_t) block, 0.0f);
            s.midi.ensureSize (8192);
            if (s.plugin != nullptr) { s.plugin->releaseResources(); ready (*s.plugin); s.buffer.setSize (channels (*s.plugin), block); }
        }
        studio.prepare (rate);
    }

    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples)
    {
        const juce::ScopedNoDenormals noDenormals;
        std::array<const float*, 8> ip {}; std::array<float*, 8> op {};
        numIn = juce::jmin (numIn, 8); numOut = juce::jmin (numOut, 8);
        for (int start = 0; start < numSamples; start += block)
        {
            const int n = juce::jmin (block, numSamples - start);
            for (int c = 0; c < numIn; ++c)  ip[(size_t) c] = in[c] != nullptr ? in[c] + start : nullptr;
            for (int c = 0; c < numOut; ++c) op[(size_t) c] = out[c] != nullptr ? out[c] + start : nullptr;
            runPlugins (ip.data(), numIn, n);
            studio.setTempo (head.bpm);
            for (size_t i = 0; i < 3; ++i) { studio.rackAudio[i] = slot[i].out.data(); studio.replayOut[i] = replay[i].data(); }
            for (size_t j = (size_t) Source::keying; j < jackSound.size(); ++j) studio.jackOut[j] = jackSound[j].data();
            uint64_t uses = 0; for (auto& s : slot) uses |= uint64_t (1) << s.input.load(); studio.rackUses = uses;
            studio.process (ip.data(), numIn, op.data(), numOut, n);
            for (size_t m = 0; m < 3; ++m)
                for (int i = 0; i < n; ++i) ring[m][(size_t) (written + i) & (ring[m].size() - 1)] = replay[m][(size_t) i];
            for (size_t j = (size_t) Source::keying; j < jackSound.size(); ++j)
                for (int i = 0; i < n; ++i) jackRing[j][(size_t) (written + i) & (jackRing[j].size() - 1)] = jackSound[j][(size_t) i];
            written += n;
            head.samples += n;
        }
    }

    /** Any thread. */
    void midiIn (const juce::MidiMessage& m) { if (keys >= 0) collector.addMessageToQueue (m); }

    // Control -------------------------------------------------------------------------------------

    /** Which slot the MIDI keyboard plays, or -1. */
    void setKeys (int n)
    {
        if (const int was = keys.exchange (n); was != n && was >= 0) slot[(size_t) was].quieten = true;
    }
    int getKeys() const { return keys; }
    void setInput (int n, Source s) { slot[(size_t) n].input = (int) s; studio.changedSinceSave = true; }
    Source getInput (int n) const { return (Source) slot[(size_t) n].input.load(); }
    void setTempo (double bpm) { head.bpm = bpm; }                       // read by plugins and by the Crystal Palace

    bool isLoaded (int n) const { return slot[(size_t) n].plugin != nullptr; }
    bool isBusy (int n) const { return slot[(size_t) n].busy; }
    bool isMissing (int n) const { return slot[(size_t) n].missing != nullptr; }
    bool isInstrument (int n) const { return isLoaded (n) && slot[(size_t) n].description.isInstrument; }
    bool takesAudio (int n) const { return isLoaded (n) && slot[(size_t) n].plugin->getMainBusNumInputChannels() > 0; }
    juce::String nameOf (int n) const { return slot[(size_t) n].name; }
    juce::String removedName (int n) const { const auto* x = slot[(size_t) n].removed.get(); return x != nullptr ? x->getStringAttribute ("name") : juce::String(); }
    juce::AudioPluginInstance* plugin (int n) const { return slot[(size_t) n].plugin.get(); }

    /** Installed VST3 files, without opening any of them. */
    juce::StringArray findFiles()
    {
        juce::StringArray found;
        for (auto* f : formats.getFormats()) if (f->getName() == "VST3") found = f->searchPathsForPlugins (f->getDefaultLocationsToSearch(), true, false);
        found.sort (true);
        return found;
    }
    /** The heading a plugin goes under in the menu: its folder, or for those of our own family their maker's name. Empty for the rest. */
    static juce::String groupOf (const juce::File& f)
    {
        static constexpr const char* family = "Radiophonic Instruments";
        if (const auto about = f.getChildFile ("Contents/Resources/moduleinfo.json"); about.existsAsFile() && about.getSize() < 100000 && about.loadFileAsString().contains (juce::String ("\"Vendor\": \"") + family + "\"")) return family;
        auto folder = f.getParentDirectory();
        while (folder.getParentDirectory().getFileName() != "VST3" && folder.getFileName() != "VST3" && folder.getParentDirectory() != folder) folder = folder.getParentDirectory();
        return folder.getFileName() == "VST3" || folder.getParentDirectory() == folder ? juce::String() : folder.getFileName();
    }
    /** Plugins that have been tried and work. */
    std::vector<juce::PluginDescription> known;

    /** Tries a plugin in a separate process if it is new or has changed, then loads it. */
    void load (int n, const juce::File& file, std::function<void (bool, juce::String)> done)
    {
        for (auto& d : known) if (juce::File (d.fileOrIdentifier) == file && d.lastFileModTime == file.getLastModificationTime()) { load (n, d, done); return; }
        auto& s = slot[(size_t) n];
        if (s.busy) { done (false, "That slot is still loading"); return; }
        s.busy = true;
        jobs.addJob ([this, n, file, done, ok = alive]
        {
            auto found = std::make_shared<std::vector<juce::PluginDescription>>();
            const auto problem = check (file, *found);
            juce::MessageManager::callAsync ([this, n, file, done, ok, found, problem]
            {
                if (! *ok) return;
                slot[(size_t) n].busy = false;
                if (problem.isNotEmpty()) { done (false, file.getFileNameWithoutExtension() + " " + problem); return; }
                known.erase (std::remove_if (known.begin(), known.end(), [&] (auto& d) { return juce::File (d.fileOrIdentifier) == file; }), known.end());
                known.insert (known.end(), found->begin(), found->end());
                if (onKnown) onKnown();
                load (n, found->front(), [&] (bool good, juce::String text)
                { done (good, found->size() > 1 && good ? text + ". That file holds " + juce::String (found->size()) + " plugins; the others are in the menu now." : text); });
            });
        });
    }
    void load (int n, const juce::PluginDescription& d, std::function<void (bool, juce::String)> done)
    {
        if (slot[(size_t) n].busy) { done (false, "That slot is still loading"); return; }
        juce::String error;
        auto p = create (d, error);
        if (p == nullptr) { done (false, d.name + " would not load: " + error); return; }
        remove (n);
        install (n, std::move (p), d);
        studio.changedSinceSave = true;
        done (true, d.name + " loaded");
    }
    void remove (int n)
    {
        auto& s = slot[(size_t) n];
        if (auto x = describe (n)) s.removed = std::move (x);
        empty (n);
        studio.changedSinceSave = true;
    }
    /** Puts back the plugin last taken out of a slot, with its sound. */
    bool bringBack (int n)
    {
        auto x = std::move (slot[(size_t) n].removed);
        if (x == nullptr) return false;
        remove (n);
        juce::String error;
        restore (n, *x, error);
        studio.changedSinceSave = true;
        return error.isEmpty();
    }

    void showWindow (int n)
    {
        auto& s = slot[(size_t) n];
        if (s.plugin == nullptr) return;
        if (s.window == nullptr) s.window = std::make_unique<Window> (*this, n);
        s.window->toFront (true);
    }
    bool isWindowOpen (int n) const { return slot[(size_t) n].window != nullptr; }
    juce::Component* window (int n) const { return slot[(size_t) n].window.get(); }

    void tick() { if (touched.exchange (false)) studio.changedSinceSave = true; }

    juce::String problem;                                // what could not be restored when a project was opened
    std::function<void()> onKnown;
    juce::File checker = juce::File::getSpecialLocation (juce::File::currentExecutableFile);
    int patience = 60;                                   // seconds a plugin may take to start

    std::unique_ptr<juce::XmlElement> knownToXml() const
    {
        auto x = std::make_unique<juce::XmlElement> ("known");
        for (auto& d : known) x->addChildElement (d.createXml().release());
        return x;
    }
    void knownFromXml (const juce::XmlElement& x)
    {
        known.clear();
        for (auto* e : x.getChildIterator()) if (juce::PluginDescription d; d.loadFromXml (*e)) known.push_back (d);
    }

    /** The separate process: opens a plugin, runs it for a moment and writes a report. Never returns. */
    static void checkPluginAndExit (const juce::String& file, const juce::File& report)
    {
       #if JUCE_WINDOWS
        SetErrorMode (0x0001 | 0x0002);                  // no crash dialogs
       #endif
        juce::XmlElement x ("plugins");
        juce::AudioPluginFormatManager formats; juce::addDefaultFormatsToManager (formats);
        juce::OwnedArray<juce::PluginDescription> found;
        for (auto* f : formats.getFormats()) if (f->fileMightContainThisPluginType (file)) f->findAllTypesForFile (found, file);
        juce::String error;
        if (found.isEmpty()) x.setAttribute ("problem", "is not a VST3 plugin this app can use");
        else if (auto p = formats.createPluginInstance (*found[0], 48000, 512, error))
        {
            p->setRateAndBufferSizeDetails (48000, 512); p->prepareToPlay (48000, 512);
            juce::AudioBuffer<float> b (juce::jmax (1, p->getTotalNumInputChannels(), p->getTotalNumOutputChannels()), 512);
            juce::MidiBuffer m;
            for (int i = 0; i < 20; ++i) { b.clear(); p->processBlock (b, m); }
            juce::MemoryBlock state; p->getStateInformation (state);
            for (auto* d : found) x.addChildElement (d->createXml().release());
            p.release();                                 // some plugins only misbehave when closing: not our concern here
        }
        else x.setAttribute ("problem", "would not start: " + error);
        const auto part = report.withFileExtension ("part");
        if (x.writeTo (part)) part.moveFileTo (report);
       #if JUCE_WINDOWS
        TerminateProcess (GetCurrentProcess(), 0);       // an ordinary exit can wait many seconds for the plugin's threads
       #endif
        juce::Process::terminate();
    }

private:
    struct Slot
    {
        juce::SpinLock lock;                             // held by the audio thread while it runs the plugin
        std::unique_ptr<juce::AudioPluginInstance> plugin;
        juce::AudioBuffer<float> buffer;
        juce::MidiBuffer midi;
        std::vector<float> out;
        std::atomic<int> input { 0 };
        std::atomic<bool> quieten { false };

        juce::PluginDescription description;
        juce::String name;
        std::unique_ptr<juce::XmlElement> missing, removed;
        std::unique_ptr<juce::DocumentWindow> window;
        bool busy = false;
    };

    struct Window : juce::DocumentWindow
    {
        Window (Rack& r, int n) : DocumentWindow (r.nameOf (n) + " - plugin " + juce::String (n + 1), juce::Colours::black, closeButton | minimiseButton), rack (r), number (n)
        {
            auto* p = r.plugin (n);
            juce::AudioProcessorEditor* e = p->hasEditor() ? p->createEditorAndMakeActive() : nullptr;
            if (e == nullptr) e = new juce::GenericAudioProcessorEditor (*p);
            setUsingNativeTitleBar (true);
            setContentOwned (e, true);
            setResizable (e->isResizable(), false);
            centreWithSize (getWidth(), getHeight());
            setVisible (true);
        }
        ~Window() override { clearContentComponent(); }
        void closeButtonPressed() override
        {
            juce::MessageManager::callAsync ([&r = rack, n = number, ok = rack.alive] { if (*ok) r.slot[(size_t) n].window.reset(); });
        }
        Rack& rack; const int number;
    };

    struct Head : juce::AudioPlayHead
    {
        juce::Optional<PositionInfo> getPosition() const override
        {
            PositionInfo p; const double t = bpm;
            p.setBpm (t); p.setTimeSignature (TimeSignature { 4, 4 }); p.setIsPlaying (false); p.setTimeInSamples (samples.load());
            return p;
        }
        std::atomic<double> bpm { 120 }; std::atomic<int64_t> samples { 0 };
    };

    void runPlugins (const float* const* in, int numIn, int n)
    {
        incoming.clear();
        collector.removeNextBlockOfMessages (incoming, n);
        const int target = keys;
        for (size_t k = 0; k < slots; ++k)
        {
            auto& s = slot[k];
            const juce::SpinLock::ScopedTryLockType lock (s.lock);
            if (! lock.isLocked() || s.plugin == nullptr || s.plugin->isSuspended()) { std::fill_n (s.out.data(), n, 0.0f); continue; }

            s.midi.clear();
            if (s.quieten.exchange (false))
                for (int c = 1; c <= 16; ++c) { s.midi.addEvent (juce::MidiMessage::controllerEvent (c, 64, 0), 0); s.midi.addEvent (juce::MidiMessage::allNotesOff (c), 0); }
            if ((int) k == target) s.midi.addEvents (incoming, 0, n, 0);

            juce::AudioBuffer<float> b (s.buffer.getArrayOfWritePointers(), s.buffer.getNumChannels(), n);
            b.clear();
            const int feeds = juce::jmin (2, s.plugin->getMainBusNumInputChannels());
            const auto src = (Source) s.input.load();
            for (int c = 0; c < feeds; ++c)
            {
                auto* to = b.getWritePointer (c);
                if (src == Source::input1 || src == Source::input2)
                {
                    const int i = (int) src - (int) Source::input1;
                    if (i < numIn && in[i] != nullptr) std::copy_n (in[i], n, to);
                }
                else if (src >= Source::machine1 && src <= Source::machine3)
                {
                    const auto& r = ring[(size_t) src - (size_t) Source::machine1];
                    for (int i = 0; i < n; ++i) to[i] = r[(size_t) (written - block + i) & (r.size() - 1)];
                }
                else if (src >= Source::keying)
                {
                    const auto& r = jackRing[(size_t) src];
                    for (int i = 0; i < n; ++i) to[i] = r[(size_t) (written - block + i) & (r.size() - 1)];
                }
                else if (src >= Source::plugin1 && src <= Source::plugin3 && (size_t) src - (size_t) Source::plugin1 != k)
                    std::copy_n (slot[(size_t) src - (size_t) Source::plugin1].out.data(), n, to);
            }

            { const juce::ScopedLock callback (s.plugin->getCallbackLock()); s.plugin->processBlock (b, s.midi); }

            const int outs = juce::jmin (2, s.plugin->getMainBusNumOutputChannels());
            for (int i = 0; i < n; ++i)
            {
                float x = 0;
                for (int c = 0; c < outs; ++c) x += b.getSample (c, i);
                x /= (float) juce::jmax (1, outs);
                s.out[(size_t) i] = std::isfinite (x) ? juce::jlimit (-8.0f, 8.0f, x) : 0.0f;
            }
        }
    }

    static int channels (const juce::AudioProcessor& p) { return juce::jmax (1, p.getTotalNumInputChannels(), p.getTotalNumOutputChannels()); }
    void ready (juce::AudioPluginInstance& p) { p.setPlayHead (&head); p.setRateAndBufferSizeDetails (rate, block); p.prepareToPlay (rate, block); }

    std::unique_ptr<juce::AudioPluginInstance> create (const juce::PluginDescription& d, juce::String& error)
    {
        auto p = formats.createPluginInstance (d, rate, block, error);
        if (p == nullptr && error.isEmpty()) error = "no reason given";
        return p;
    }
    void install (int n, std::unique_ptr<juce::AudioPluginInstance> p, const juce::PluginDescription& d)
    {
        auto& s = slot[(size_t) n];
        ready (*p);
        juce::AudioBuffer<float> b (channels (*p), block);
        s.description = d; s.name = d.name; s.missing.reset();
        studio.rackNames[(size_t) n] = d.name;
        p->addListener (this);
        const juce::SpinLock::ScopedLockType lock (s.lock);
        std::swap (s.buffer, b);
        s.plugin = std::move (p);
        s.quieten = false;
    }
    void empty (int n)
    {
        auto& s = slot[(size_t) n];
        s.window.reset();
        std::unique_ptr<juce::AudioPluginInstance> old;
        { const juce::SpinLock::ScopedLockType lock (s.lock); old = std::move (s.plugin); }
        if (old != nullptr) { old->removeListener (this); old->releaseResources(); }
        s.missing.reset(); s.name = {};
        studio.rackNames[(size_t) n] = {};
    }
    void clear()
    {
        for (int i = 0; i < slots; ++i) { empty (i); slot[(size_t) i].input = 0; slot[(size_t) i].removed.reset(); }
        setKeys (-1);
    }

    // Projects ------------------------------------------------------------------------------------

    std::unique_ptr<juce::XmlElement> describe (int n)
    {
        auto& s = slot[(size_t) n];
        if (s.missing != nullptr) return std::make_unique<juce::XmlElement> (*s.missing);
        if (s.plugin == nullptr) return nullptr;
        auto x = std::make_unique<juce::XmlElement> ("plugin");
        x->setAttribute ("name", s.name);
        x->addChildElement (s.description.createXml().release());
        juce::MemoryBlock state; s.plugin->getStateInformation (state);
        x->createNewChildElement ("state")->addTextElement (state.toBase64Encoding());
        return x;
    }
    void restore (int n, const juce::XmlElement& x, juce::String& error)
    {
        auto& s = slot[(size_t) n];
        const auto name = x.getStringAttribute ("name");
        juce::PluginDescription d; bool described = false;
        for (auto* e : x.getChildIterator()) described = described || d.loadFromXml (*e);
        std::unique_ptr<juce::AudioPluginInstance> p;
        if (! described) error = "its entry is damaged";
        else if (! juce::File (d.fileOrIdentifier).exists()) error = "it is not installed at " + d.fileOrIdentifier;
        else p = create (d, error);
        if (p == nullptr)
        {
            // Kept, so that saving the project again does not lose the sound.
            s.missing = std::make_unique<juce::XmlElement> (x);
            s.name = name;
            studio.rackNames[(size_t) n] = name;
            return;
        }
        juce::MemoryBlock state;
        if (const auto* e = x.getChildByName ("state"); e != nullptr && state.fromBase64Encoding (e->getAllSubText()) && ! state.isEmpty())
            p->setStateInformation (state.getData(), (int) state.getSize());
        install (n, std::move (p), d);
    }
    void save (juce::XmlElement& project)
    {
        auto* r = project.createNewChildElement ("rack");
        r->setAttribute ("keys", keys.load());
        for (int i = 0; i < slots; ++i)
        {
            auto* e = r->createNewChildElement ("slot");
            e->setAttribute ("input", slot[(size_t) i].input.load());
            if (auto x = describe (i)) e->addChildElement (x.release());
        }
        touched = false;
    }
    void open (const juce::XmlElement& project)
    {
        problem = {};
        const auto* r = project.getChildByName ("rack");
        if (r == nullptr) return;
        int n = 0;
        for (auto* e : r->getChildWithTagNameIterator ("slot"))
        {
            if (n >= slots) break;
            slot[(size_t) n].input = juce::jlimit (0, jacks - 1, e->getIntAttribute ("input"));
            if (const auto* x = e->getChildByName ("plugin"))
            {
                juce::String error;
                restore (n, *x, error);
                if (error.isNotEmpty()) problem << x->getStringAttribute ("name") << " could not be loaded: " << error << ". Its settings are kept. ";
            }
            ++n;
        }
        setKeys (juce::jlimit (-1, slots - 1, r->getIntAttribute ("keys", -1)));
        touched = false;
    }

    /** Background thread. Returns what is wrong, or nothing. */
    juce::String check (const juce::File& file, std::vector<juce::PluginDescription>& found) const
    {
        const auto report = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("radiophonic-check-" + juce::Uuid().toString() + ".xml");
        juce::ChildProcess child;
        if (! child.start (juce::StringArray { checker.getFullPathName(), "--check-plugin", file.getFullPathName(), report.getFullPathName() }, 0)) return "could not be checked";
        bool finished = false;
        for (int i = 0; i < patience * 10 && ! finished && ! stopping; ++i) finished = child.waitForProcessToFinish (100) || report.existsAsFile();
        if (child.isRunning()) child.kill();
        if (! finished) { report.deleteFile(); return "took too long to start, so it was not loaded"; }
        const auto x = juce::parseXML (report);
        report.deleteFile(); report.withFileExtension ("part").deleteFile();
        if (x == nullptr) return "crashed while starting, so it was not loaded";
        if (x->hasAttribute ("problem")) return x->getStringAttribute ("problem");
        for (auto* e : x->getChildIterator()) if (juce::PluginDescription d; d.loadFromXml (*e)) found.push_back (d);
        return found.empty() ? "is not a VST3 plugin this app can use" : juce::String();
    }

    // Only what a person does in the plugin's window counts as a change worth saving. Any thread.
    void audioProcessorParameterChanged (juce::AudioProcessor*, int, float) override {}
    void audioProcessorParameterChangeGestureBegin (juce::AudioProcessor*, int) override { touched = true; }
    void audioProcessorChanged (juce::AudioProcessor*, const ChangeDetails& d) override { if (d.programChanged || d.nonParameterStateChanged) touched = true; }

    Studio& studio;
    juce::AudioPluginFormatManager formats;
    std::array<Slot, slots> slot;
    juce::MidiMessageCollector collector;
    juce::MidiBuffer incoming;
    std::array<std::vector<float>, 3> replay, ring;
    std::array<std::vector<float>, (size_t) jacks> jackSound, jackRing;             // sources and treatments, for plugins
    int64_t written = 0;
    double rate = 48000; int block = 512;
    std::atomic<int> keys { -1 };
    std::atomic<bool> touched { false }, stopping { false };
    Head head;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);         // message thread only
    juce::ThreadPool jobs { juce::ThreadPoolOptions{}.withNumberOfThreads (1) };
};
