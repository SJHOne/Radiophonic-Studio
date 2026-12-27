#pragma once
#include "MainView.h"
#include "TapeStore.h"

/** The tape bench inside a host: as an insert effect, or as an instrument with an output for each machine. */
class StudioProcessor : public juce::AudioProcessor, private juce::Timer
{
public:
    explicit StudioProcessor (bool isInstrument) : AudioProcessor (buses (isInstrument)), instrument (isInstrument)
    {
        // Every bench knob can be automated. Order and ids must never change, or saved automation breaks.
        for (auto* id : { "machine1.speed", "machine1.input", "machine1.level", "machine1.echo", "machine2.speed", "machine2.input", "machine2.level", "machine2.echo",
                          "machine3.speed", "machine3.input", "machine3.level", "machine3.echo", "spacing", "hiss", "saturation", "wow", "flutter", "master", "direct",
                          // Phase 5
                          "sources.monitor", "keying.level", "osc.drift", "wob.dial", "wob.fine", "wob.level", "noise.level", "gun.decay", "gun.cutoff", "gun.rate", "gun.level",
                          "osc1.dial", "osc2.dial", "osc3.dial", "osc4.dial", "osc5.dial", "osc6.dial", "osc7.dial", "osc8.dial", "osc9.dial", "osc10.dial", "osc11.dial", "osc12.dial",
                          "osc1.level", "osc2.level", "osc3.level", "osc4.level", "osc5.level", "osc6.level", "osc7.level", "osc8.level", "osc9.level", "osc10.level", "osc11.level", "osc12.level", "osc.edge",
                          // Phase 6
                          "filter1.high", "filter1.low", "filter2.high", "filter2.low", "band1", "band2", "band3", "band4", "band5", "band6", "band7", "band8", "response.pitch", "response.gain",
                          "ring1.pitch", "ring1.diodes", "ring1.level", "ring2.pitch", "ring2.diodes", "ring2.level", "shaper.drive", "shaper.level", "limiter.gain", "limiter.recovery",
                          "palace.speed", "palace.inertia", "palace.vane", "palace.gap", "palace.tremolo", "palace.vibrato", "palace.level", "mixer1", "mixer2", "mixer3", "mixer4", "treat.monitor", "treat.untreated",
                          // Phase 7
                          "channel1.fader", "channel2.fader", "channel3.fader", "channel4.fader", "channel5.fader", "channel6.fader", "channel7.fader", "channel8.fader", "channel9.fader", "channel10.fader", "channel11.fader", "channel12.fader", "channel13.fader", "channel14.fader", "channel15.fader", "channel16.fader", "channel17.fader", "channel18.fader", "channel19.fader", "channel20.fader",
                          "channel1.echo", "channel2.echo", "channel3.echo", "channel4.echo", "channel5.echo", "channel6.echo", "channel7.echo", "channel8.echo", "channel9.echo", "channel10.echo", "channel11.echo", "channel12.echo", "channel13.echo", "channel14.echo", "channel15.echo", "channel16.echo", "channel17.echo", "channel18.echo", "channel19.echo", "channel20.echo",
                          "group1.fader", "group2.fader", "group3.fader", "echo1.fader", "echo2.fader", "main.fader", "plate.time", "plate.bass", "drum.time", "drum.repeats", "room.time", "room.distance",
                          // Phase 8
                          "eight.speed", "track1.level", "track2.level", "track3.level", "track4.level", "track5.level", "track6.level", "track7.level", "track8.level",
                          "track1.input", "track2.input", "track3.input", "track4.input", "track5.input", "track6.input", "track7.input", "track8.input",
                          // The PA stabiliser
                          "stabiliser.shift", "stabiliser.fine", "stabiliser.direct", "stabiliser.trim", "stabiliser.level" })
        {
            auto& c = studio.controls.at (id);
            auto* p = new Parameter (id, c);
            addParameter (p);
            c.onTurn = [p] (float v) { p->setValueNotifyingHost (p->toHost (v)); };
            c.onHold = [p] (bool down) { if (down) p->beginChangeGesture(); else p->endChangeGesture(); };
        }
        if (instrument) midi.keysDeck = 0;
        startTimerHz (30);
    }
    ~StudioProcessor() override { stopTimer(); *alive = false; }

    // Audio ---------------------------------------------------------------------------------------

    void prepareToPlay (double rate, int) override
    {
        studio.hostTime (false, 0, 0, false);            // leaves any render
        studio.prepare (rate);
    }
    void releaseResources() override {}

    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& events) override
    {
        const juce::ScopedNoDenormals noDenormals;
        const int total = b.getNumSamples();
        const double rate = getSampleRate();
        bool playing = false; double seconds = 0, bpm = 120, ppq = 0;
        if (auto* h = getPlayHead())
            if (const auto p = h->getPosition())
            {
                playing = p->getIsPlaying(); bpm = p->getBpm().orFallback (120.0); ppq = p->getPpqPosition().orFallback (0.0);
                if (const auto s = p->getTimeInSamples()) seconds = (double) *s / rate;
                else if (const auto t = p->getTimeInSeconds()) seconds = *t;
            }

        const int numIn = getMainBusNumInputChannels(), numOut = getMainBusNumOutputChannels();
        std::array<float*, 3> single {};
        for (int m = 0; m < 3; ++m)
            if (auto* bus = getBus (false, m + 1); bus != nullptr && bus->isEnabled() && bus->getNumberOfChannels() > 0)
                single[(size_t) m] = b.getWritePointer (getChannelIndexInProcessBlockBuffer (false, m + 1, 0));

        const auto run = [&] (int from, int to)
        {
            if (to <= from) return;
            const float* in[2] = {}; float* out[2] = {};
            for (int c = 0; c < juce::jmin (2, numIn); ++c)  in[c] = b.getReadPointer (c) + from;
            for (int c = 0; c < juce::jmin (2, numOut); ++c) out[c] = b.getWritePointer (c) + from;
            for (size_t m = 0; m < 3; ++m) studio.separateOut[m] = single[m] != nullptr ? single[m] + from : nullptr;
            studio.hostTime (playing, seconds + (playing ? from / rate : 0.0), to - from, isNonRealtime());
            studio.setTempo (bpm, ppq + (playing ? from * bpm / (60 * rate) : 0.0), playing);
            studio.process (in, juce::jmin (2, numIn), out, juce::jmin (2, numOut), to - from);
        };
        studio.hostTime (playing, seconds, 0, isNonRealtime());       // starting the song clears the sources: before its first note, not after
        int at = 0;
        for (const auto e : events)                      // notes start exactly where they fall
        {
            const auto m = e.getMessage();
            const int when = juce::jlimit (at, total, e.samplePosition);
            if (m.isNoteOnOrOff() || m.isAllNotesOff()) { run (at, when); at = when; }
            midi.fromHost (m);
        }
        run (at, total);
        events.clear();
    }

    bool isBusesLayoutSupported (const BusesLayout& l) const override
    {
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        const auto in = l.getMainInputChannelSet(), out = l.getMainOutputChannelSet();
        if (instrument)
        {
            if (l.inputBuses.size() > 0 || out != stereo) return false;
            for (int i = 1; i < l.outputBuses.size(); ++i) if (! l.outputBuses[i].isDisabled() && l.outputBuses[i] != mono) return false;
            return true;
        }
        return (in == mono || in == stereo) && (out == mono || out == stereo) && ! (in == stereo && out == mono);
    }

    const juce::String getName() const override { return instrument ? "Radiophonic Studio Instrument" : "Radiophonic Studio"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return std::numeric_limits<double>::infinity(); }     // never to be put to sleep
    int getNumPrograms() override    { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}

    // Saving with the song ------------------------------------------------------------------------

    void getStateInformation (juce::MemoryBlock& block) override
    {
        onMessageThread ([this] { saveNow(); });
        const juce::ScopedLock lock (savedLock);
        block = saved;
    }
    void setStateInformation (const void* data, int size) override
    {
        const std::shared_ptr<juce::XmlElement> xml (getXmlFromBinary (data, size));
        if (xml == nullptr || ! xml->hasTagName ("radiophonicStudio")) return;
        onMessageThread ([this, xml] { restore (*xml); });
    }

    /** Writes every tape into a folder, such as the song's own, and keeps them there from now on. */
    bool keepTapesIn (const juce::File& folder)
    {
        const auto before = store.folder;
        store.folder = folder;
        if (saveNow()) { tellHost(); return true; }
        store.folder = before;
        return false;
    }
    int lookForTapes (const juce::File& folder) { const int n = studio.findLost (folder); if (n > 0) tellHost(); return n; }

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    Studio studio { true };
    MidiMap midi { studio };
    TapeStore store;
    juce::String problem;                                // of the last save or load, for the window to show
    std::function<void()> onRestored;
    const bool instrument;
    juce::Point<int> windowSize { 1240, 800 };

private:
    struct Parameter : juce::AudioProcessorParameterWithID
    {
        Parameter (const juce::String& id, const Studio::Control& c) : AudioProcessorParameterWithID (juce::ParameterID { id, 1 }, c.label), value (*c.value), low (c.low), high (c.high), show (c.show), initial (toHost (c.value->load())) {}
        float toHost (float v) const { return juce::jlimit (0.0f, 1.0f, (v - low) / (high - low)); }
        float getValue() const override { return toHost (value); }
        void setValue (float v) override { value = low + (high - low) * juce::jlimit (0.0f, 1.0f, v); }
        float getDefaultValue() const override { return initial; }
        juce::String getText (float v, int) const override { const float x = low + (high - low) * v; return show ? show (x) : juce::String (x, high <= 0.05f ? 4 : 2); }
        float getValueForText (const juce::String& t) const override { return toHost (t.getFloatValue()); }
        std::atomic<float>& value; const float low, high; const std::function<juce::String (float)> show; const float initial;
    };

    static BusesProperties buses (bool instrument)
    {
        const auto mono = juce::AudioChannelSet::mono(), stereo = juce::AudioChannelSet::stereo();
        if (! instrument) return BusesProperties().withInput ("Input", stereo).withOutput ("Output", stereo);
        return BusesProperties().withOutput ("Mix", stereo).withOutput ("Machine 1", mono, false).withOutput ("Machine 2", mono, false).withOutput ("Machine 3", mono, false);
    }

    bool saveNow()
    {
        juce::XmlElement xml ("radiophonicStudio"); juce::String error;
        const bool ok = studio.toXml (xml, [this] (juce::XmlElement& e, const juce::String&, const tape::Strip& s, juce::String& why) { return store.write (e, s, why); }, error);
        if (! ok) { problem = "The tapes could not be saved with the song. " + error; return false; }
        xml.setAttribute ("tapeFolder", store.folder.getFullPathName());
        xml.setAttribute ("keys", midi.keysDeck.load());
        xml.setAttribute ("midi", midi.toText());
        xml.setAttribute ("width", windowSize.x); xml.setAttribute ("height", windowSize.y);
        const juce::ScopedLock lock (savedLock);
        copyXmlToBinary (xml, saved);
        studio.changedSinceSave = false;
        return true;
    }
    void restore (const juce::XmlElement& xml)
    {
        const juce::File folder = juce::File::isAbsolutePath (xml.getStringAttribute ("tapeFolder")) ? juce::File (xml.getStringAttribute ("tapeFolder")) : TapeStore::defaultFolder();
        juce::String error;
        const bool ok = studio.fromXml (xml, [&] (const juce::XmlElement& e, tape::Strip& s) { return TapeStore::read (e, { folder, store.folder, TapeStore::defaultFolder() }, s); }, error);
        if (! ok) { problem = error; return; }
        store.folder = folder;
        midi.keysDeck = juce::jlimit (-1, MidiMap::keysFireGun, xml.getIntAttribute ("keys", -1));
        midi.fromText (xml.getStringAttribute ("midi"));
        windowSize = { juce::jlimit (1120, 6000, xml.getIntAttribute ("width", 1240)), juce::jlimit (760, 4000, xml.getIntAttribute ("height", 800)) };
        const auto lost = studio.lostTapes();
        problem = lost.isEmpty() ? juce::String() : "Missing: " + lost.joinIntoString (", ") + ". Press Tapes to look for them.";
        if (onRestored) onRestored();
    }

    /** Hosts normally save on the message thread; the tapes belong to it, so others wait their turn. */
    void onMessageThread (std::function<void()> f)
    {
        if (juce::MessageManager::getInstance()->isThisTheMessageThread()) { f(); return; }
        auto done = std::make_shared<juce::WaitableEvent>();
        juce::MessageManager::callAsync ([f, done, ok = alive] { if (*ok) f(); done->signal(); });
        done->wait (10000);
    }
    void tellHost() { updateHostDisplay (ChangeDetails().withNonParameterStateChanged (true)); }
    void timerCallback() override
    {
        studio.tick();
        midi.poll();
        if (studio.changedSinceSave && ! wasChanged) tellHost();       // so that the host asks to save the song
        wasChanged = studio.changedSinceSave;
    }

    juce::CriticalSection savedLock; juce::MemoryBlock saved;
    std::shared_ptr<bool> alive = std::make_shared<bool> (true);
    bool wasChanged = false;
};
