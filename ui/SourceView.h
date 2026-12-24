#pragma once
#include "Look.h"

namespace colours { const juce::Colour jason { 0xff9ec4c3 }, hammer { 0xff8d918c }, glow { 0xffe9b872 }; }

/** "440", "261.6", "A4", "C#3+20", "Bb2 -15": a frequency in cycles per second, or 0. */
inline double readFrequency (const juce::String& typed)
{
    const auto t = typed.trim().toLowerCase();
    if (t.isEmpty()) return 0;
    if (juce::CharacterFunctions::isDigit (t[0]) || t[0] == '.') { const double v = t.getDoubleValue() * (t.contains ("k") ? 1000 : 1); return v >= 10 && v <= 100000 ? v : 0; }
    const int letter = juce::String ("c d ef g a b").indexOfChar (t[0]);
    if (letter < 0 || t[0] == ' ') return 0;
    int at = 1, n = letter;
    if (t[at] == '#') { ++n; ++at; } else if (t[at] == 'b') { --n; ++at; }
    const auto rest = t.substring (at).removeCharacters (" ");
    if (rest.isEmpty() || ! juce::CharacterFunctions::isDigit (rest[0])) return 0;
    const double hz = 440 * std::pow (2.0, (n - 9 + 12 * (rest.substring (0, 1).getIntValue() - 4) + rest.substring (1).getDoubleValue() / 100) / 12);
    return hz >= 10 && hz <= 100000 ? hz : 0;
}
inline juce::String nameOfPitch (double hz)
{
    const double n = 69 + 12 * std::log2 (hz / 440); const int near = juce::roundToInt (n), cents = juce::roundToInt (100 * (n - near));
    if (near < 0 || near > 127) return {};
    return juce::MidiMessage::getMidiNoteName (near, true, true, 4) + (cents == 0 ? juce::String() : (cents > 0 ? " +" : " ") + juce::String (cents));
}

/** A switch of a few positions, tied to a control. Click to move on, right-click to move back. */
class Switch : public juce::TextButton
{
public:
    Switch (Studio& s, const juce::String& id, juce::StringArray names, const juce::String& tip, bool lights = false)
        : studio (s), control (s.controls.at (id)), positions (std::move (names)), light (lights)
    {
        setTooltip (tip); setTitle (control.label); setWantsKeyboardFocus (false); setTriggeredOnMouseDown (true);
        onClick = [this]
        {
            const int n = positions.size();
            set ((now() + (juce::ModifierKeys::currentModifiers.isPopupMenu() ? n - 1 : 1)) % n);
        };
        refresh();
    }
    int now() const { return juce::jlimit (0, positions.size() - 1, juce::roundToInt (control.value->load())); }
    void set (int i) { *control.value = (float) i; studio.changedSinceSave = true; refresh(); if (onChange) onChange(); }
    void refresh() { setButtonText (positions[now()]); setToggleState (light && now() > 0, juce::dontSendNotification); }
    std::function<void()> onChange;
private:
    Studio& studio; const Studio::Control& control; const juce::StringArray positions; const bool light;
};

/** One of the twelve, laid out like a Jason AG-10: output at the left, dial in the middle, wave and range at the right. */
class OscillatorView : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (juce::String)> onMessage;

    OscillatorView (Studio& s, MidiMap& m, int n)
        : studio (s), number (n), osc (s.bench.oscillator[(size_t) n]),
          dial (s, m, id ("dial"), {}, 0.5, percent), level (s, m, id ("level"), {}, 0.7, percent), mark (s, m, id ("mark"), {}, 0.5, percent),
          wave (s, id ("square"), { "SINE", "SQUARE" }, "Waveform"), range (s, id ("range"), { "10-100", "100-1k", "1k-10k", "10k-100k" }, "Range in cycles per second. Click for the next, right-click for the one before."),
          steady (s, id ("steady"), { "KEYED", "STEADY" }, "Keyed: heard only through the keying unit. Steady: sounds all the time.", true)
    {
        for (auto* k : { &dial, &level, &mark }) { k->bare(); addAndMakeVisible (k); }
        dial.slider.setMouseDragSensitivity (900);
        dial.slider.setRotaryParameters (juce::MathConstants<float>::pi * 2.5f, juce::MathConstants<float>::pi * 1.5f, true);     // backwards, like the scale
        dial.slider.setTooltip ("Frequency. Drag; hold Ctrl for fine tuning. Click the reading above to type a frequency or a note. Right-click to tie to a MIDI knob.");
        for (auto* w : { &wave, &range, &steady }) addAndMakeVisible (w);
        const auto words = [this] (juce::Label& l, bool twice, const char* tip)
        {
            l.setFont (juce::FontOptions (12.0f)); l.setJustificationType (juce::Justification::centred); l.setMinimumHorizontalScale (0.7f); l.setBorderSize ({ 0, 2, 0, 2 });
            l.setEditable (! twice, true); l.setTooltip (tip); addAndMakeVisible (l);
        };
        words (reading, false, "Click to type a frequency (440) or a note (A4, C#3+20)");
        words (strip, true, "Double-click to write a label");
        strip.setColour (juce::Label::backgroundColourId, colours::cream);
        reading.onTextChange = [this]
        {
            const double hz = readFrequency (reading.getText());
            if (hz > 0) { osc.tune (hz); studio.changedSinceSave = true; } else if (onMessage) onMessage ("Type a frequency such as 440, or a note such as A4 or C#3+20");
            refresh();
        };
        strip.onTextChange = [this] { osc.label = strip.getText().substring (0, 40); studio.changedSinceSave = true; };
        refresh();
    }
    void refresh()
    {
        for (auto* k : { &dial, &level, &mark }) k->refresh();
        for (auto* w : { &wave, &range, &steady }) w->refresh();
        const double hz = osc.hz();
        const auto name = nameOfPitch (hz);
        if (! reading.isBeingEdited()) reading.setText ((hz < 1000 ? juce::String (hz, 1) : juce::String (juce::roundToInt (hz))) + " c/s" + (name.isEmpty() ? juce::String() : "   " + name), juce::dontSendNotification);
        if (! strip.isBeingEdited()) strip.setText (osc.label, juce::dontSendNotification);
        mark.setEnabled (osc.square >= 0.5f); mark.slider.setEnabled (osc.square >= 0.5f);
        if (osc.dial != shown) { shown = osc.dial; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto all = getLocalBounds().toFloat().reduced (2);
        g.setColour (colours::hammer); g.fillRoundedRectangle (all, 6);
        g.setColour (colours::jason); g.fillRoundedRectangle (all.reduced (3), 4);
        g.setColour (colours::ink); g.setFont (juce::FontOptions (12.0f, juce::Font::bold));
        g.drawText (juce::String (number + 1), 8, 5, 18, 14, juce::Justification::left);

        // The scale: 1 at the right, 10 at the left, like the original.
        const float in = r - juce::jlimit (7.0f, 14.0f, r * 0.2f);
        juce::Path band; band.addCentredArc (c.x, c.y, r, r, 0, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
        band.addCentredArc (c.x, c.y, in, in, 0, juce::MathConstants<float>::halfPi, -juce::MathConstants<float>::halfPi, false); band.closeSubPath();
        g.setColour (colours::glow); g.fillPath (band);
        g.setColour (colours::ink); g.setFont (juce::FontOptions (juce::jlimit (8.0f, 11.0f, r * 0.17f)));
        for (int i = 10; i <= 100; i += i < 20 ? 1 : i < 50 ? 2 : 5)
        {
            const float a = angle (std::log10 ((float) i / 10)); const bool big = i % 10 == 0;
            g.drawLine ({ c.getPointOnCircumference (r, a), c.getPointOnCircumference (big ? in : (r + in) / 2, a) }, big ? 1.2f : 0.6f);
            if (big && (i <= 50 || i == 70 || i == 100)) g.drawText (juce::String (i / 10), juce::Rectangle<float> (16, 10).withCentre (c.getPointOnCircumference (in - 6, a)), juce::Justification::centred);
        }
        const float a = angle (osc.dial);
        g.setColour (colours::red); g.drawLine ({ c.getPointOnCircumference (r + 1, a), c.getPointOnCircumference (in - 2, a) }, 2.2f);
        g.setColour (colours::ink); g.setFont (juce::FontOptions (9.0f));
        g.drawText ("OUTPUT", level.getX() - 6, level.getBottom() - 2, level.getWidth() + 12, 10, juce::Justification::centred);
        g.drawText ("MARK", mark.getX() - 6, mark.getBottom() - 2, mark.getWidth() + 12, 10, juce::Justification::centred);
    }
    void resized() override
    {
        auto b = getLocalBounds().reduced (6, 5);
        reading.setBounds (b.removeFromTop (15).withTrimmedLeft (16)); strip.setBounds (b.removeFromBottom (14)); b.reduce (0, 2);
        const int h = b.getHeight(), side = juce::jlimit (30, 46, h / 2);
        auto left = b.removeFromLeft (side + 4);
        const int big = juce::jmin (side, h * 56 / 100 - 8), small = juce::jmin (side, h * 44 / 100 - 8);
        level.setBounds (left.removeFromTop (big).withSizeKeepingCentre (big, big)); left.removeFromTop (8); mark.setBounds (left.removeFromTop (small).withSizeKeepingCentre (small, small));
        auto right = b.removeFromRight (juce::jlimit (46, 62, getWidth() / 4));
        const int bh = juce::jmin (22, h / 3); right = right.withSizeKeepingCentre (right.getWidth(), 3 * bh);
        for (auto* w : { &wave, &range, &steady }) w->setBounds (right.removeFromTop (bh).reduced (0, 1));
        const auto mid = b.toFloat();
        r = juce::jmin (mid.getWidth() / 2 - 2, mid.getHeight() * 0.74f);
        c = { mid.getCentreX(), mid.getY() + r + (mid.getHeight() - r * 1.33f) / 2 };
        dial.setBounds (juce::Rectangle<float> (r * 1.0f, r * 1.0f).withCentre (c.translated (0, -r * 0.08f)).toNearestInt());
    }

private:
    juce::String id (const char* what) const { return "osc" + juce::String (number + 1) + "." + what; }
    static float angle (float x) { return juce::MathConstants<float>::halfPi * (1 - 2 * x); }
    Studio& studio; const int number; SourceControls::Oscillator& osc;
    Knob dial, level, mark; Switch wave, range, steady; juce::Label reading, strip;
    juce::Point<float> c; float r = 30, shown = -1;
};

/** The keying unit seen from above: a lever for attack and a knob for decay to each circuit, over an octave of piano keys. */
class KeyingView : public juce::Component
{
public:
    std::function<void (juce::String)> onMessage;

    KeyingView (Studio& s, MidiMap& m) : studio (s), level (s, m, "keying.level", "Output", 1, percent)
    {
        unit.addItem ("Second unit, all twelve keys", 3); unit.addItem ("Second unit as built: 8 white keys", 2); unit.addItem ("First unit: 12 keys, decay only", 1);
        unit.setTooltip ("The second unit had eight circuits with attack and decay. The first had twelve, with decay only and a click as each note starts.");
        unit.onChange = [this] { studio.setUnit ((SourceControls::Unit) (unit.getSelectedId() - 1)); refresh(); resized(); repaint(); };
        tuning.addItem ("Tuned: piano scale", 1); tuning.addItem ("Tuned: Pythagorean", 2); tuning.addItem ("Tuned: just", 3); tuning.addItem ("Tuned by hand", 4); tuning.addSeparator(); tuning.addItem ("Back to the tuning before", 5);
        tuning.setItemEnabled (4, false);
        tuning.setTooltip ("Tunes all twelve oscillators, with A at 440. Effectrode says the Workshop's were tuned to the Pythagorean scale. Each can then be tuned freely.");
        tuning.onChange = [this] { const int i = tuning.getSelectedId(); if (i == 5) studio.untune(); else if (i > 0 && i < 4) studio.tune ((Studio::Tuning) (i - 1)); refresh(); };
        octaves.setButtonText ("Every octave"); octaves.setTooltip ("Keys in other octaves play the same oscillators, octaves higher or lower. The real unit had one octave only.");
        octaves.onClick = [this] { studio.bench.octaves = octaves.getToggleState() ? 1.0f : 0.0f; studio.changedSinceSave = true; };
        alike.setButtonText ("All like 1"); alike.setTooltip ("Give every circuit the attack and decay of circuit 1");
        alike.onClick = [this] { auto& b = studio.bench; for (size_t i = 1; i < b.attack.size(); ++i) { b.attack[i] = b.attack[0].load(); b.decay[i] = b.decay[0].load(); } studio.changedSinceSave = true; };
        letGo.setButtonText ("Let go"); letGo.setTooltip ("End every note, including those held at infinity"); letGo.onClick = [this] { studio.releaseKeys (true); };
        for (auto* c : std::initializer_list<juce::Component*> { &unit, &tuning, &octaves, &alike, &letGo }) { c->setWantsKeyboardFocus (false); addAndMakeVisible (c); }
        addAndMakeVisible (level);
        for (int i = 0; i < sources::circuits; ++i)
        {
            const auto k = "key" + juce::String (i + 1) + ".";
            auto* a = attack.add (new Lever (s, k + "attack")); addAndMakeVisible (a);
            auto* d = decay.add (new Knob (s, m, k + "decay", {}, 4, percent)); d->bare(); d->snapTo (1); d->slider.setMouseDragSensitivity (160);
            d->slider.setTooltip ("Circuit " + juce::String (i + 1) + " decay: 0.2 to 5 seconds, or held until Let go"); addAndMakeVisible (d);
            auto* f = feed.add (new juce::ComboBox()); for (int o = 1; o <= sources::oscillators; ++o) f->addItem ("Osc " + juce::String (o), o);
            f->setTooltip ("The oscillator this circuit is plugged into"); f->setWantsKeyboardFocus (false);
            f->onChange = [this, i] { studio.bench.feed[(size_t) i] = (float) (feed[i]->getSelectedId() - 1); studio.changedSinceSave = true; }; addAndMakeVisible (f);
        }
        refresh();
    }
    void refresh()
    {
        auto& b = studio.bench;
        level.refresh();
        if (unit.getSelectedId() != b.unitNow() + 1) { unit.setSelectedId (b.unitNow() + 1, juce::dontSendNotification); resized(); repaint(); }
        tuning.setSelectedId (studio.tuning() + 1, juce::dontSendNotification);
        octaves.setToggleState (b.octaves >= 0.5f, juce::dontSendNotification);
        int lit = 0;
        for (int i = 0; i < sources::circuits; ++i)
        {
            attack[i]->refresh(); decay[i]->refresh(); feed[i]->setSelectedId (juce::roundToInt (b.feed[(size_t) i].load()) + 1, juce::dontSendNotification);
            if (studio.isCircuitSounding (i)) lit |= 1 << i;
            const int d = juce::roundToInt (b.decay[(size_t) i].load()); if (d != shownDecay[(size_t) i]) { shownDecay[(size_t) i] = d; repaint(); }
        }
        if (lit != shownLit) { shownLit = lit; repaint(); }
    }
    void paint (juce::Graphics& g) override
    {
        const auto all = getLocalBounds().toFloat();
        g.setColour (colours::panel); g.fillRoundedRectangle (all, 6);
        g.setColour (colours::ink); g.fillRoundedRectangle (bar.toFloat(), 4);
        g.setColour (colours::cream); g.setFont (juce::FontOptions (11.0f));
        const int n = studio.bench.keysInUse();
        for (int i = 0; i < n; ++i)
        {
            const auto k = column (i);
            g.drawText (juce::String (i + 1), k.getX() + 3, k.getY() + 1, 18, 12, juce::Justification::left);
            const int d = juce::roundToInt (studio.bench.decay[(size_t) i].load());
            g.drawText (d >= sources::holdPosition ? juce::String ("hold") : juce::String (sources::decaySeconds (d), d < 5 ? 2 : 1) + " s", decay[i]->getX() - 6, decay[i]->getBottom() - 1, decay[i]->getWidth() + 12, 12, juce::Justification::centred);
            if ((shownLit >> i) & 1) { g.setColour (colours::amber); g.fillEllipse ((float) k.getRight() - 11, (float) k.getY() + 4, 6, 6); g.setColour (colours::cream); }
        }
        for (int pass = 0; pass < 2; ++pass)
            for (int note = 60; note <= 72; ++note)
            {
                if (isBlack (note) != (pass == 1)) continue;
                const auto r = keyArea (note); const bool works = studio.bench.circuitFor (note).first >= 0;
                g.setColour (note == held ? colours::amber : pass == 1 ? works ? colours::ink : juce::Colour (0xff86857a) : juce::Colour (0xfff6f2e6));
                g.fillRoundedRectangle (r, 2); g.setColour (colours::faint); g.drawRoundedRectangle (r, 2, 0.8f);
            }
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8, 6);
        auto top = r.removeFromTop (26);
        unit.setBounds (top.removeFromLeft (juce::jmin (250, top.getWidth() * 30 / 100)).reduced (1)); tuning.setBounds (top.removeFromLeft (juce::jmin (190, top.getWidth() * 34 / 100)).reduced (1));
        letGo.setBounds (top.removeFromRight (70).reduced (1)); alike.setBounds (top.removeFromRight (80).reduced (1)); octaves.setBounds (top.reduced (6, 0));
        r.removeFromTop (4);
        keys = r.removeFromBottom (juce::jlimit (56, 100, r.getHeight() * 44 / 100)); r.removeFromBottom (4); bar = r;
        level.setBounds (keys.removeFromRight (62).withSizeKeepingCentre (62, juce::jmin (76, keys.getHeight())));
        keys = keys.withSizeKeepingCentre (juce::jmin (keys.getWidth() - 20, keys.getHeight() * 7), keys.getHeight());
        const int n = studio.bench.keysInUse(); const bool levers = studio.bench.unitNow() != SourceControls::first;
        for (int i = 0; i < sources::circuits; ++i)
        {
            const bool on = i < n;
            attack[i]->setVisible (on && levers); decay[i]->setVisible (on); feed[i]->setVisible (on);
            if (! on) continue;
            auto k = column (i).reduced (2, 1); k.removeFromTop (12);
            feed[i]->setBounds (k.removeFromBottom (19).reduced (1, 0));
            k.removeFromBottom (12);
            auto half = levers ? k.removeFromLeft (k.getWidth() * 42 / 100) : juce::Rectangle<int>();
            attack[i]->setBounds (half.withTrimmedBottom (-10));
            const int d = juce::jmin (k.getWidth(), k.getHeight()); decay[i]->setBounds (k.withSizeKeepingCentre (d, d));
        }
    }
    void mouseDown (const juce::MouseEvent& e) override { hold (keyAt (e.position)); }
    void mouseDrag (const juce::MouseEvent& e) override { if (held >= 0) hold (keyAt (e.position)); }
    void mouseUp (const juce::MouseEvent&) override { hold (-1); }
    juce::Rectangle<float> keyArea (int note) const
    {
        constexpr int white[] = { 0, 1, 1, 2, 2, 3, 4, 4, 5, 5, 6, 6 };
        const auto k = keys.toFloat(); const float w = k.getWidth() / 8; const int s = note - 60;
        const float x = k.getX() + w * (float) (s == 12 ? 7 : white[s]);
        return isBlack (note) ? juce::Rectangle<float> (x - w * 0.3f, k.getY(), w * 0.6f, k.getHeight() * 0.62f) : juce::Rectangle<float> (x, k.getY(), w, k.getHeight()).reduced (0.5f);
    }

private:
    /** Three positions, as on the original: sharp, medium, slow. */
    struct Lever : juce::Component, juce::SettableTooltipClient
    {
        Lever (Studio& s, const juce::String& id) : studio (s), control (s.controls.at (id)) { setTooltip ("Attack: sharp 0.01 s, medium 0.03 s, slow 0.07 s"); }
        void refresh() { if (now() != shown) repaint(); }
        int now() const { return juce::jlimit (0, 2, juce::roundToInt (control.value->load())); }
        void paint (juce::Graphics& g) override
        {
            shown = now(); const auto r = getLocalBounds().toFloat(); const float h = r.getHeight() - 12, y = 13 + (h - 16) * 0.5f * (float) shown, x = r.getCentreX();
            g.setColour (colours::faint); g.fillRoundedRectangle (x - 3, 5, 6, h, 3);
            g.setColour (colours::steel); g.fillRoundedRectangle (x - 5, y - 8, 10, 16, 4); g.setColour (colours::cream); g.drawRoundedRectangle (x - 5, y - 8, 10, 16, 4, 1);
            const char* names[] = { "sharp", "med", "slow" }; g.setFont (juce::FontOptions (11.0f)); g.drawText (names[shown], getLocalBounds().removeFromBottom (12), juce::Justification::centred);
        }
        void mouseDown (const juce::MouseEvent& e) override { move (e); }
        void mouseDrag (const juce::MouseEvent& e) override { move (e); }
        void move (const juce::MouseEvent& e) { *control.value = (float) juce::jlimit (0, 2, (int) (3 * e.position.y / (float) juce::jmax (1, getHeight() - 10))); studio.changedSinceSave = true; repaint(); }
        Studio& studio; const Studio::Control& control; int shown = -1;
    };
    static bool isBlack (int note) { return juce::MidiMessage::isMidiNoteBlack (note); }
    juce::Rectangle<int> column (int i) const { const int n = studio.bench.keysInUse(); return juce::Rectangle<int>::leftTopRightBottom (bar.getX() + bar.getWidth() * i / n, bar.getY(), bar.getX() + bar.getWidth() * (i + 1) / n, bar.getBottom()); }
    int keyAt (juce::Point<float> p) const
    {
        for (int black = 1; black >= 0; --black) for (int n = 60; n <= 72; ++n) if (isBlack (n) == (black == 1) && keyArea (n).contains (p)) return n;
        return -1;
    }
    void hold (int note)
    {
        if (note == held) return;
        if (held >= 0) studio.playKey (held, false);
        held = note;
        if (held >= 0) studio.playKey (held, true);
        if (held >= 0 && studio.bench.circuitFor (held).first < 0 && onMessage) onMessage ("The real second unit had only eight circuits, here on the white keys. Choose \"all twelve keys\" for the black ones.");
        repaint();
    }
    Studio& studio; Knob level;
    juce::ComboBox unit, tuning; juce::ToggleButton octaves; juce::TextButton alike, letGo;
    juce::OwnedArray<Lever> attack; juce::OwnedArray<Knob> decay; juce::OwnedArray<juce::ComboBox> feed;
    juce::Rectangle<int> bar, keys; int held = -1, shownLit = 0; std::array<int, sources::circuits> shownDecay {};
};

/** Wobbulator, white noise and gunfire. */
class EffectsView : public juce::Component
{
public:
    EffectsView (Studio& s, MidiMap& m) : studio (s),
        dial (s, m, "wob.dial", "Frequency", 0.45, [this] (double) { return juce::String (juce::roundToInt (studio.bench.wobHz())) + " c/s"; }),
        fine (s, m, "wob.fine", "Increment", 0, [] (double v) { return (v > 0 ? "+" : "") + juce::String (v, 1); }),
        rate (s, m, "wob.rate", "Mod freq", 4, [] (double v) { const double r = sources::wobbleRates[(size_t) juce::jlimit (0, 8, juce::roundToInt (v))]; return r > 0 ? juce::String (r) + " c/s" : juce::String ("off"); }),
        depth (s, m, "wob.depth", "Deviation", 4, [] (double v) { return juce::String::charToString (0xb1) + juce::String (juce::roundToInt (sources::wobbleDepths[(size_t) juce::jlimit (0, 8, juce::roundToInt (v))])); }),
        scan (s, m, "wob.scan", "Scan", 0, [] (double v) { return v < 0.5 ? juce::String ("off") : juce::String (juce::roundToInt (v)) + " s"; }), wobLevel (s, m, "wob.level", "Output", 0.4, percent),
        noiseLevel (s, m, "noise.level", "Output", 0.2, percent),
        gunDecay (s, m, "gun.decay", "Decay", 0.8, [] (double v) { return juce::String (v, 2) + " s"; }),
        cutoff (s, m, "gun.cutoff", "Distance", 0.835, [this] (double) { return juce::String (juce::roundToInt (studio.bench.cutoffHz())) + " c/s"; }),
        gunRate (s, m, "gun.rate", "Rapid", 0, [] (double v) { return v < 1 ? juce::String ("single") : juce::String (v, 1) + " /s"; }), gunLevel (s, m, "gun.level", "Output", 0.8, percent),
        wobOn (s, "wob.on", { "OFF", "ON" }, "Switch the wobbulator on", true), noiseOn (s, "noise.on", { "OFF", "ON" }, "Switch the white noise on", true),
        ricochet (s, "gun.ricochet", { "No ricochet", "Ricochet" }, "Follow each shot with a falling whine", true)
    {
        dial.slider.setTooltip ("Sweeps from 20 to 20,000 cycles per second in one turn. Hold Ctrl for fine control."); dial.slider.setMouseDragSensitivity (600);
        rate.snapTo (1); depth.snapTo (1); rate.slider.setMouseDragSensitivity (160); depth.slider.setMouseDragSensitivity (160);
        scan.slider.setTooltip ("Automatic scanning: seconds to sweep the whole range, over and over"); scan.centreOn (12);
        cutoff.slider.setTooltip ("Low-pass filter. The BBC found 5,000 best for a close revolver; lower sounds further away.");
        gunRate.slider.setTooltip ("Shots a second while the button is held, for a machine gun"); gunDecay.centreOn (0.8);
        for (auto* k : knobs()) addAndMakeVisible (k);
        for (auto* w : { &wobOn, &noiseOn, &ricochet }) addAndMakeVisible (w);
        fire.setButtonText ("FIRE"); fire.setTooltip ("The push-button on its long lead. Hold it for rapid fire."); fire.setWantsKeyboardFocus (false); fire.setColour (juce::TextButton::buttonColourId, colours::red); fire.setColour (juce::TextButton::textColourOffId, colours::cream);
        fire.onStateChange = [this] { if (fire.isDown() != firing) { firing = fire.isDown(); studio.fire (firing); } };
        addAndMakeVisible (fire);
    }
    void refresh() { for (auto* k : knobs()) k->refresh(); for (auto* w : { &wobOn, &noiseOn, &ricochet }) w->refresh(); }
    void paint (juce::Graphics& g) override
    {
        const char* names[] = { "WOBBULATOR", "NOISE", "GUNFIRE" };
        for (int i = 0; i < 3; ++i)
        {
            g.setColour (i == 0 ? juce::Colour (0xffd9d8cf) : i == 1 ? colours::panel : colours::steel); g.fillRoundedRectangle (box[i].toFloat(), 6);
            g.setColour (colours::ink); g.setFont (juce::FontOptions (12.0f, juce::Font::bold)); g.drawText (names[i], box[i].getX() + 9, box[i].getY() + 5, 120, 14, juce::Justification::left);
        }
    }
    void resized() override
    {
        auto r = getLocalBounds(); const int h = r.getHeight();
        box[0] = r.removeFromTop (h * 57 / 100).reduced (2); auto low = r;
        box[1] = low.removeFromLeft (low.getWidth() * 25 / 100).reduced (2); box[2] = low.reduced (2);
        auto w = box[0].reduced (8, 5); wobOn.setBounds (w.getRight() - 54, w.getY(), 54, 20); w.removeFromTop (20);
        auto big = w.removeFromLeft (w.getWidth() * 40 / 100); const int d = juce::jmin (big.getWidth(), big.getHeight()); dial.setBounds (big.withSizeKeepingCentre (d, big.getHeight()));
        auto up = w.removeFromTop (w.getHeight() / 2); const int c = w.getWidth() / 3;
        for (auto* k : { &fine, &rate, &depth }) k->setBounds (up.removeFromLeft (c));
        w.removeFromLeft (c / 2); for (auto* k : { &scan, &wobLevel }) k->setBounds (w.removeFromLeft (c));
        auto n = box[1].reduced (6, 5); n.removeFromTop (18); noiseOn.setBounds (n.removeFromTop (22).withSizeKeepingCentre (juce::jmin (54, n.getWidth()), 20)); noiseLevel.setBounds (n.withSizeKeepingCentre (n.getWidth(), juce::jmin (78, n.getHeight())));
        auto b = box[2].reduced (6, 5); ricochet.setBounds (b.getRight() - 92, b.getY(), 92, 20); b.removeFromTop (22);
        const int bh = juce::jlimit (22, 34, b.getHeight() / 3); fire.setBounds (b.removeFromBottom (bh).reduced (1)); const int k4 = b.getWidth() / 4;
        for (auto* k : { &gunDecay, &cutoff, &gunRate, &gunLevel }) k->setBounds (b.removeFromLeft (k4));
    }

private:
    std::array<Knob*, 11> knobs() { return { &dial, &fine, &rate, &depth, &scan, &wobLevel, &noiseLevel, &gunDecay, &cutoff, &gunRate, &gunLevel }; }
    Studio& studio; Knob dial, fine, rate, depth, scan, wobLevel, noiseLevel, gunDecay, cutoff, gunRate, gunLevel;
    Switch wobOn, noiseOn, ricochet; juce::TextButton fire; juce::Rectangle<int> box[3]; bool firing = false;
};

/** The whole page, with a strip of tape machine buttons so that nothing has to be recorded blind. */
class SourceView : public juce::Component
{
public:
    std::function<void (juce::String)> onMessage;

    SourceView (Studio& s, MidiMap& m) : studio (s), keying (s, m), effects (s, m),
        edge (s, m, "osc.edge", {}, 3500, percent), drift (s, m, "osc.drift", {}, 1.5, percent), monitor (s, m, "sources.monitor", {}, 0.8, percent)
    {
        for (int i = 0; i < sources::oscillators; ++i) { auto* o = bank.add (new OscillatorView (s, m, i)); o->onMessage = [this] (juce::String t) { if (onMessage) onMessage (t); }; addAndMakeVisible (o); }
        keying.onMessage = [this] (juce::String t) { if (onMessage) onMessage (t); };
        addAndMakeVisible (keying); addAndMakeVisible (effects);
        for (auto* k : { &edge, &drift, &monitor }) { k->bare(); addAndMakeVisible (k); }
        edge.centreOn (3500); edge.slider.setTooltip ("How sharp the square waves are. Turn down for a softer, more flute-like tone. Sine waves are not affected.");
        drift.slider.setTooltip ("How far the oscillators wander in pitch, in cents"); monitor.slider.setTooltip ("How loudly the sources are heard. Does not change what is recorded.");
        for (size_t i = 0; i < 3; ++i)
        {
            auto& x = machine[i];
            x.record.setButtonText ("REC"); x.record.setTooltip ("Record on machine " + juce::String (i + 1) + ". If it is not listening to a sound source, it is switched to all of them.");
            x.record.setColour (juce::TextButton::buttonOnColourId, colours::red); x.record.setColour (juce::TextButton::textColourOnId, colours::cream);
            x.stop.setButtonText ("STOP"); x.play.setButtonText ("PLAY");
            x.record.onClick = [this, i]
            {
                auto& d = studio.decks[i];
                if (! d.record && d.source < (int) Source::keying) { d.source = (int) Source::allSources; if (onMessage) onMessage ("Machine " + juce::String (i + 1) + " now records all the sound sources"); }
                if (machine[i].onRecord) machine[i].onRecord();
            };
            x.stop.onClick = [this, i] { if (machine[i].onStop) machine[i].onStop(); }; x.play.onClick = [this, i] { if (machine[i].onPlay) machine[i].onPlay(); };
            for (auto* b : { &x.record, &x.stop, &x.play }) { b->setWantsKeyboardFocus (false); addAndMakeVisible (b); }
        }
    }
    void refresh()
    {
        for (auto* o : bank) o->refresh();
        keying.refresh(); effects.refresh(); edge.refresh(); drift.refresh(); monitor.refresh();
        for (size_t i = 0; i < 3; ++i)
        {
            machine[i].record.setToggleState (studio.decks[i].record, juce::dontSendNotification);
            machine[i].play.setToggleState (studio.decks[studio.laced ? 0 : i].transport == (int) Transport::play, juce::dontSendNotification);
        }
        repaint (strip);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::bench); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4);
        g.setColour (colours::cream); g.setFont (juce::FontOptions (12.0f));
        const char* from[] = { "no source", "input 1", "input 2", "machine 1", "machine 2", "machine 3", "plugin 1", "plugin 2", "plugin 3", "inputs", "keying unit", "oscillators", "wobbulator", "white noise", "gunfire", "all sources" };
        for (size_t i = 0; i < 3; ++i)
        {
            auto n = machine[i].name; g.setColour (colours::cream);
            g.setFont (juce::FontOptions (12.0f)); g.drawText ("Machine " + juce::String (i + 1), n.removeFromTop (n.getHeight() / 2), juce::Justification::centredLeft);
            g.setFont (juce::FontOptions (10.5f)); g.drawText (from[juce::jlimit (0, 15, studio.decks[i].source.load())], n, juce::Justification::centredLeft);
            drawMeter (g, machine[i].meter.toFloat(), studio.decks[i].inputMeter, true);
        }
        g.setColour (colours::cream); g.setFont (juce::FontOptions (12.0f));
        g.drawText ("Edge", edge.getRight() + 2, strip.getY(), 32, strip.getHeight(), juce::Justification::centredLeft);
        g.drawText ("Drift", drift.getRight() + 2, strip.getY(), 32, strip.getHeight(), juce::Justification::centredLeft);
        g.drawText ("Monitor", monitor.getRight() + 2, strip.getY(), 50, strip.getHeight(), juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (4);
        strip = r.removeFromBottom (32); r.removeFromBottom (2);
        auto s = strip; auto right = s.removeFromRight (208);
        for (auto* k : { &edge, &drift }) { k->setBounds (right.removeFromLeft (30).withSizeKeepingCentre (30, 30)); right.removeFromLeft (35); }
        monitor.setBounds (right.removeFromLeft (30).withSizeKeepingCentre (30, 30));
        const int w = s.getWidth() / 3;
        for (auto& x : machine)
        {
            auto m = s.removeFromLeft (w).reduced (3, 3); x.name = m.removeFromLeft (62);
            const int bw = juce::jmin (46, (m.getWidth() - 22) / 3);
            for (auto* b : { &x.record, &x.stop, &x.play }) b->setBounds (m.removeFromLeft (bw).reduced (1));
            x.meter = m.reduced (4, 8).withWidth (juce::jmax (0, juce::jmin (90, m.getWidth() - 8)));
        }
        keying.setBounds (r.removeFromBottom (juce::jlimit (196, 260, r.getHeight() * 34 / 100)).reduced (2));
        effects.setBounds (r.removeFromRight (r.getWidth() * 37 / 100));
        for (int i = 0; i < bank.size(); ++i)
        { const int x = i % 3, y = i / 3; bank[i]->setBounds (juce::Rectangle<int>::leftTopRightBottom (r.getX() + r.getWidth() * x / 3, r.getY() + r.getHeight() * y / 4, r.getX() + r.getWidth() * (x + 1) / 3, r.getY() + r.getHeight() * (y + 1) / 4)); }
    }
    struct Machine { juce::TextButton record, stop, play; juce::Rectangle<int> name, meter; std::function<void()> onRecord, onStop, onPlay; };
    std::array<Machine, 3> machine;
    juce::OwnedArray<OscillatorView> bank; Studio& studio; KeyingView keying; EffectsView effects;

private:
    Knob edge, drift, monitor; juce::Rectangle<int> strip;
};
