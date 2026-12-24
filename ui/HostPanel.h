#pragma once
#include "Look.h"

/** In the plugin, where the app has its plugin slots: how the machines keep time with the song. */
class HostPanel : public juce::Component
{
public:
    std::function<void (juce::String)> onMessage;

    HostPanel (Studio& s, MidiMap& m) : studio (s), direct (s, m, "direct", "Direct", 1, percent)
    {
        for (size_t i = 0; i < row.size(); ++i)
        {
            auto& r = row[i];
            r.follow.setButtonText (nameOf (i) + " starts with the song");
            r.follow.setTooltip ("The tape starts, stops and finds its place with the host's transport");
            r.follow.onClick = [this, i] { mover (i).follow = row[i].follow.getToggleState(); studio.changedSinceSave = true; };
            r.cue.setButtonText ("A at cursor");
            r.cue.setTooltip ("Line up mark A on this tape with the song's present position");
            r.cue.onClick = [this, i]
            {
                auto& d = mover (i);
                d.cueTime = studio.hostSeconds.load(); d.cuePlace = juce::jmin (d.markA, d.markB); d.follow = true; studio.changedSinceSave = true;
                if (onMessage) onMessage (nameOf (i) + " plays from " + juce::String (d.cuePlace.load(), 2) + " in at " + clock (d.cueTime) + " in the song");
            };
            r.where.setFont (juce::FontOptions (12.0f)); r.where.setJustificationType (juce::Justification::centredLeft); r.where.setInterceptsMouseClicks (false, false);
            for (auto* c : std::initializer_list<juce::Component*> { &r.follow, &r.cue, &r.where }) { c->setWantsKeyboardFocus (false); addAndMakeVisible (c); }
        }
        addAndMakeVisible (direct);
        refresh();
    }
    void refresh()
    {
        direct.refresh();
        for (size_t i = 0; i < row.size(); ++i)
        {
            auto& r = row[i]; const auto& d = mover (i);
            const bool own = ! studio.laced || i == 0 || i == 3;
            r.follow.setToggleState (d.follow && own, juce::dontSendNotification); r.follow.setEnabled (own); r.cue.setEnabled (own);
            r.where.setText (d.follow && own ? juce::String (d.cuePlace.load(), 1) + " in at " + clock (d.cueTime) : juce::String(), juce::dontSendNotification);
        }
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::ink); g.setFont (juce::FontOptions (11.5f));
        g.drawFittedText ("Direct is the track's own sound, passed straight through. Turn it down to hear only tape.", getLocalBounds().removeFromBottom (58).withTrimmedRight (66), juce::Justification::centredLeft, 3);
    }
    void resized() override
    {
        auto r = getLocalBounds();
        direct.setBounds (r.removeFromBottom (58).removeFromRight (62));
        const int h = juce::jmin (50, r.getHeight() / (int) row.size());
        for (auto& x : row)
        {
            auto one = r.removeFromTop (h);
            x.follow.setBounds (one.removeFromTop (h / 2)); one = one.removeFromTop (juce::jmin (24, h - h / 2));
            x.cue.setBounds (one.removeFromLeft (92).reduced (1)); x.where.setBounds (one);
        }
    }

private:
    static juce::String clock (double s) { return juce::String ((int) s / 60) + ":" + juce::String (std::fmod (s, 60.0), 2).paddedLeft ('0', 5); }
    Deck& mover (size_t i) { return i < 3 ? studio.decks[i] : (Deck&) studio.eight.reel; }
    static juce::String nameOf (size_t i) { return i < 3 ? "Machine " + juce::String (i + 1) : juce::String ("Eight-track"); }
    struct Row { juce::ToggleButton follow; juce::TextButton cue; juce::Label where; };
    Studio& studio;
    std::array<Row, 4> row;
    Knob direct;
};
