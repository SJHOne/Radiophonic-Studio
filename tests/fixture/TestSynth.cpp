#include <juce_audio_utils/juce_audio_utils.h>

/** A sine per note, at the level set by its one parameter. RS_TEST_PLUGIN=crash or hang makes it misbehave. */
class TestSynth : public juce::AudioProcessor
{
public:
    TestSynth() : AudioProcessor (BusesProperties().withOutput ("Output", juce::AudioChannelSet::stereo()))
    {
        addParameter (level = new juce::AudioParameterFloat (juce::ParameterID { "level", 1 }, "Level", 0.0f, 1.0f, 0.5f));
        const auto mood = juce::SystemStats::getEnvironmentVariable ("RS_TEST_PLUGIN", {});
        if (mood == "crash") { volatile int* p = nullptr; *p = 1; }
        if (mood == "hang") for (;;) juce::Thread::sleep (100);
    }
    const juce::String getName() const override { return "Test Synth"; }
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return "Default"; }
    void changeProgramName (int, const juce::String&) override {}
    void prepareToPlay (double r, int) override { rate = r; }
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>& b, juce::MidiBuffer& midi) override
    {
        int at = 0;
        const auto render = [&] (int end)
        {
            for (; at < end; ++at)
            {
                const float x = note < 0 ? 0.0f : *level * (float) std::sin (phase);
                if (note >= 0) phase = std::fmod (phase + juce::MathConstants<double>::twoPi * juce::MidiMessage::getMidiNoteInHertz (note) / rate, juce::MathConstants<double>::twoPi);
                for (int c = 0; c < b.getNumChannels(); ++c) b.setSample (c, at, x);
            }
        };
        for (const auto e : midi)
        {
            render (juce::jmin (e.samplePosition, b.getNumSamples()));
            const auto m = e.getMessage();
            if (m.isNoteOn()) note = m.getNoteNumber(); else if ((m.isNoteOff() && m.getNoteNumber() == note) || m.isAllNotesOff()) note = -1;
        }
        render (b.getNumSamples());
    }
    bool hasEditor() const override { return true; }
    juce::AudioProcessorEditor* createEditor() override { return new juce::GenericAudioProcessorEditor (*this); }
    void getStateInformation (juce::MemoryBlock& m) override { juce::MemoryOutputStream (m, false).writeFloat (*level); }
    void setStateInformation (const void* d, int n) override { *level = juce::MemoryInputStream (d, (size_t) n, false).readFloat(); }

private:
    juce::AudioParameterFloat* level;
    double rate = 48000, phase = 0; int note = -1;
};
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new TestSynth(); }
