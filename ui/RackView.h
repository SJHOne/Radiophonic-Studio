#pragma once
#include "Look.h"
#include "Rack.h"

/** One plugin slot. */
class SlotView : public juce::Component
{
public:
    std::function<void (juce::String)> onMessage;

    SlotView (Studio& s, MidiMap& m, Rack& r, int n)
        : studio (s), rack (r), number (n), level (s, m, "plugin" + juce::String (n + 1) + ".level", "Level", 0.8, percent)
    {
        name.setTooltip ("Load, change or remove a VST3 plugin"); name.onClick = [this] { menu(); };
        open.setButtonText ("Open"); open.setTooltip ("Open the plugin's own window"); open.onClick = [this] { rack.showWindow (number); };
        play.setButtonText ("Keys"); play.setTooltip ("The MIDI keyboard plays this instrument"); play.onClick = [this] { if (setKeys) setKeys (rack.getKeys() != number); };
        for (int i = 0; i < jacks; ++i)
        {
            if (i == (int) Source::plugin1 + n) continue;
            if (i == (int) Source::keying || i == (int) Source::filter1 || i == (int) Source::oscillator1 || i == (int) Source::group1) input.addSeparator();
            input.addItem (i == 0 ? juce::String ("No input") : Studio::jackName ((Source) i, false), i + 1);
        }
        input.setTooltip ("Sound sent into the plugin, for effects");
        input.onChange = [this] { rack.setInput (number, (Source) (input.getSelectedId() - 1)); };
        for (auto* c : std::initializer_list<juce::Component*> { &name, &open, &input, &play }) { c->setWantsKeyboardFocus (false); addAndMakeVisible (c); }
        addAndMakeVisible (level);
        refresh();
    }
    void refresh()
    {
        level.refresh();
        name.setButtonText (juce::String (number + 1) + "  " + (rack.isBusy (number) ? "Checking..." : rack.isMissing (number) ? rack.nameOf (number) + " (missing)" : rack.isLoaded (number) ? rack.nameOf (number) : juce::String ("Load a plugin")));
        name.setEnabled (! rack.isBusy (number));
        open.setEnabled (rack.isLoaded (number));
        input.setEnabled (rack.takesAudio (number));
        if (const bool can = rack.isLoaded (number) && rack.isInstrument (number); can != play.isVisible()) { play.setVisible (can); resized(); }
        play.setToggleState (rack.getKeys() == number, juce::dontSendNotification);
        input.setSelectedId ((int) rack.getInput (number) + 1, juce::dontSendNotification);
        repaint (meter);
    }
    void paint (juce::Graphics& g) override { drawMeter (g, meter.toFloat(), studio.rackMeter[(size_t) number], true); }
    void resized() override
    {
        auto r = getLocalBounds();
        level.setBounds (r.removeFromRight (54).withHeight (62));
        name.setBounds (r.removeFromTop (28).reduced (1));
        meter = r.removeFromBottom (10).reduced (2, 1);
        auto row = r.removeFromTop (27);
        open.setBounds (row.removeFromLeft (60).reduced (1)); if (play.isVisible()) play.setBounds (row.removeFromLeft (52).reduced (1)); input.setBounds (row.reduced (1));
    }

private:
    void load (const juce::PluginDescription& d) { say ("Loading " + d.name + "..."); juce::Timer::callAfterDelay (50, [safe = SafePointer<SlotView> (this), d] { if (safe != nullptr) safe->rack.load (safe->number, d, safe->finished()); }); }
    std::function<void (bool, juce::String)> finished()
    {
        return [safe = SafePointer<SlotView> (this)] (bool ok, juce::String text)
        {
            if (safe == nullptr) return;
            auto& r = safe->rack; const int n = safe->number;
            safe->say (ok ? text + safe->claim() : text);
            if (ok) r.showWindow (n);
        };
    }
    void say (const juce::String& t) { if (onMessage) onMessage (t); }
    void menu()
    {
        juce::PopupMenu p;
        if (rack.isLoaded (number) || rack.isMissing (number)) { p.addItem ("Remove " + rack.nameOf (number), [this] { const auto n = rack.nameOf (number); rack.remove (number); say (n + " removed. The menu can bring it back."); }); }
        if (const auto was = rack.removedName (number); was.isNotEmpty())
            p.addItem ("Bring back " + was, [this, was] { bringBack (was); });
        if (p.getNumItems() > 0) p.addSeparator();

        auto known = rack.known;
        std::sort (known.begin(), known.end(), [] (auto& a, auto& b) { return a.name.compareIgnoreCase (b.name) < 0; });
        if (! known.empty()) p.addSectionHeader ("Used before");
        for (auto& d : known) p.addItem (d.name + (d.isInstrument ? "" : "  (effect)"), [this, d] { juce::File f (d.fileOrIdentifier); if (d.lastFileModTime == f.getLastModificationTime()) load (d); else load (f); });
        p.addSectionHeader ("Installed VST3");
        std::map<juce::String, juce::PopupMenu> folders; juce::PopupMenu loose;
        for (auto& path : rack.findFiles())
        {
            const juce::File f (path);
            const auto group = Rack::groupOf (f); auto& to = group.isEmpty() ? loose : folders[group];
            to.addItem (f.getFileNameWithoutExtension(), [this, f] { load (f); });
        }
        for (auto& [n, m] : folders) p.addSubMenu (n, m);
        if (loose.getNumItems() > 0) p.addSubMenu ("Others", loose);
        p.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (name));
    }

public:
    void load (const juce::File& f) { say ("Checking " + f.getFileNameWithoutExtension() + ". The first time takes a few seconds."); rack.load (number, f, finished()); }
    void bringBack (const juce::String& was) { const bool ok = rack.bringBack (number); say (ok ? was + " is back" + claim() : was + " could not be loaded"); }
    /** A new instrument takes the keyboard, if it may. What to say about it. */
    juce::String claim()
    {
        if (! rack.isInstrument (number) || rack.getKeys() == number) return {};
        if (rack.getKeys() >= 0 || ! keysFree || ! keysFree() || ! setKeys) return ". Press Keys to play it from the MIDI keyboard";
        setKeys (true); return ". The MIDI keyboard now plays it";
    }
    std::function<bool()> keysFree;                      // the keyboard is not playing a tape machine
    std::function<void (bool)> setKeys;                  // give it to this instrument, or take it away

private:
    Studio& studio; Rack& rack; const int number;
    Knob level;
    juce::TextButton name, open, play;
    juce::ComboBox input;
    juce::Rectangle<int> meter;
};
