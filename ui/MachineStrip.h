#pragma once
#include "Look.h"

/** Tape machine buttons for the pages where the machines themselves are out of sight, so that nothing is recorded blind. */
class MachineStrip : public juce::Component
{
public:
    /** Called before recording starts on a machine. False stops it. */
    std::function<bool (int)> onReady;
    struct Machine { juce::TextButton record, stop, play; juce::Rectangle<int> name, meter; std::function<void()> onRecord, onStop, onPlay; };
    std::array<Machine, 3> machine;

    explicit MachineStrip (Studio& s) : studio (s)
    {
        for (size_t i = 0; i < 3; ++i)
        {
            auto& x = machine[i];
            x.record.setButtonText ("REC"); x.record.setTooltip ("Record on machine " + juce::String (i + 1));
            x.record.setColour (juce::TextButton::buttonOnColourId, colours::red); x.record.setColour (juce::TextButton::textColourOnId, colours::cream);
            x.stop.setButtonText ("STOP"); x.play.setButtonText ("PLAY");
            x.record.onClick = [this, i] { if (! studio.decks[i].record && onReady && ! onReady ((int) i)) return; if (machine[i].onRecord) machine[i].onRecord(); };
            x.stop.onClick = [this, i] { if (machine[i].onStop) machine[i].onStop(); }; x.play.onClick = [this, i] { if (machine[i].onPlay) machine[i].onPlay(); };
            for (auto* b : { &x.record, &x.stop, &x.play }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
        }
    }
    void refresh()
    {
        for (size_t i = 0; i < 3; ++i)
        {
            machine[i].record.setToggleState (studio.decks[i].record, juce::dontSendNotification);
            machine[i].play.setToggleState (studio.decks[studio.laced ? 0 : i].transport == (int) Transport::play, juce::dontSendNotification);
        }
        repaint();
    }
    void paint (juce::Graphics& g) override
    {
        for (size_t i = 0; i < 3; ++i)
        {
            auto n = machine[i].name; g.setColour (colours::cream);
            g.setFont (juce::FontOptions (12.0f)); g.drawText ("Machine " + juce::String (i + 1), n.removeFromTop (n.getHeight() / 2), juce::Justification::centredLeft);
            g.setFont (juce::FontOptions (10.5f)); g.drawText (Studio::jackName ((Source) studio.decks[i].source.load(), studio.inPlugin).toLowerCase(), n, juce::Justification::centredLeft);
            drawMeter (g, machine[i].meter.toFloat(), studio.decks[i].inputMeter, true);
        }
    }
    void resized() override
    {
        auto s = getLocalBounds(); const int w = s.getWidth() / 3;
        for (auto& x : machine)
        {
            auto m = s.removeFromLeft (w).reduced (3, 3); x.name = m.removeFromLeft (66);
            const int bw = juce::jmin (46, (m.getWidth() - 22) / 3);
            for (auto* b : { &x.record, &x.stop, &x.play }) b->setBounds (m.removeFromLeft (bw).reduced (1));
            x.meter = m.reduced (4, 8).withWidth (juce::jmax (0, juce::jmin (90, m.getWidth() - 8)));
        }
    }
private:
    Studio& studio;
};
