#pragma once
#include "Look.h"

/** The About box: version, dedication and credits, over a dimmed window. Escape, Close or a click outside it closes it. */
class AboutView : public juce::Component
{
public:
    AboutView()
    {
        close.setButtonText ("Close"); close.setWantsKeyboardFocus (false); close.onClick = [this] { setVisible (false); }; addAndMakeVisible (close);
        setTitle ("About Radiophonic Studio");
    }
    static juce::String version() { return RS_VERSION; }

    void paint (juce::Graphics& g) override
    {
        using juce::Justification; using juce::FontOptions;
        g.fillAll (juce::Colours::black.withAlpha (0.6f)); art::panel (g, card.toFloat(), 8, colours::panel);
        auto r = card.reduced (28, 22); auto top = r.removeFromTop (160);
        art::draw (g, art::lampshade(), top.removeFromLeft (160).toFloat()); top.removeFromLeft (22); top.removeFromTop (38);
        const auto line = [&g] (juce::Rectangle<int> where, const juce::String& text, float size, bool bold, juce::Colour c, Justification j) { g.setColour (c); g.setFont (FontOptions (size, bold ? juce::Font::bold : juce::Font::plain)); g.drawFittedText (text, where, j, 3, 1.0f); };
        line (top.removeFromTop (34), "Radiophonic Studio", 29, true, colours::ink, Justification::left);
        line (top.removeFromTop (22), "Version " + version(), 15, false, colours::ink, Justification::left);
        line (top.removeFromTop (22), "The tape rooms of the 1960s, in software", 15, false, colours::ink, Justification::left);

        r.removeFromTop (14); g.setColour (colours::ink.withAlpha (0.35f)); g.fillRect (r.removeFromTop (1)); r.removeFromTop (14);
        line (r.removeFromTop (22), "Dedicated to the pioneers of the BBC Radiophonic Workshop", 16.5f, true, colours::ink, Justification::centred);
        line (r.removeFromTop (22), "who made new worlds of sound from tape, test equipment and patience", 14.5f, false, colours::ink, Justification::centred);
        r.removeFromTop (12);
        const char* names[] = { "Daphne Oram", "Desmond Briscoe", "Dick Mills", "Maddalena Fagandini", "Brian Hodgson", "Delia Derbyshire", "John Baker", "David Cain" };
        for (int i = 0; i < 4; ++i)
        {
            auto row = r.removeFromTop (24);
            line (row.removeFromLeft (row.getWidth() / 2), names[2 * i], 17, false, colours::ink, Justification::centred); line (row, names[2 * i + 1], 17, false, colours::ink, Justification::centred);
        }
        line (r.removeFromTop (24), "and all their colleagues", 14.5f, false, colours::ink, Justification::centred);
        r.removeFromTop (12);
        const auto open = juce::String::charToString (0x201c), shut = juce::String::charToString (0x201d);
        g.setColour (colours::ink); g.setFont (FontOptions (16.0f, juce::Font::italic));
        g.drawFittedText (open + "It is the point where the desires of the creator\nare greater than the technology which is available." + shut, r.removeFromTop (42), Justification::centred, 2, 1.0f);
        line (r.removeFromTop (20), "David Cain, on what makes a golden age", 13, false, colours::ink, Justification::centred);      // The Alchemists of Sound, 2003

        r.removeFromBottom (36);
        line (r.removeFromBottom (50), "An independent tribute, not made or endorsed by the BBC.\nMade with JUCE. VST is a trademark of Steinberg Media Technologies GmbH.\nSome source sounds: Versilian Community Sample Library (CC0).", 12, false, colours::ink, Justification::centred);
    }
    void resized() override { card = getLocalBounds().withSizeKeepingCentre (560, 578); close.setBounds (card.getCentreX() - 45, card.getBottom() - 44, 90, 26); }
    void mouseUp (const juce::MouseEvent& e) override { if (! card.contains (e.getPosition())) setVisible (false); }

private:
    juce::Rectangle<int> card; juce::TextButton close;
};
