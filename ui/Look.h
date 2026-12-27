#pragma once
#include "Studio.h"
#include "Art.h"

class Look : public juce::LookAndFeel_V4
{
public:
    Look()
    {
        using namespace colours;
        setColour (juce::ResizableWindow::backgroundColourId, room);
        setColour (juce::TextButton::buttonColourId, juce::Colour (0xffe0dccb));
        setColour (juce::TextButton::buttonOnColourId, amber);
        setColour (juce::Slider::rotarySliderOutlineColourId, ink.withAlpha (0.75f));
        setColour (juce::TextButton::textColourOffId, ink);
        setColour (juce::TextButton::textColourOnId, ink);
        setColour (juce::ComboBox::backgroundColourId, cream);
        setColour (juce::ComboBox::textColourId, ink);
        setColour (juce::ComboBox::outlineColourId, faint);
        setColour (juce::ComboBox::arrowColourId, ink);
        setColour (juce::Label::textColourId, ink);
        setColour (juce::ToggleButton::textColourId, ink);
        setColour (juce::ToggleButton::tickColourId, ink);
        setColour (juce::ToggleButton::tickDisabledColourId, faint);
        setColour (juce::TextEditor::backgroundColourId, cream);
        setColour (juce::TextEditor::textColourId, ink);
        setColour (juce::Label::textWhenEditingColourId, ink);              // the standard ones are white
        setColour (juce::Label::backgroundWhenEditingColourId, cream);
        setColour (juce::TextEditor::highlightedTextColourId, ink);
        setColour (juce::TextEditor::highlightColourId, amber);
        setColour (juce::CaretComponent::caretColourId, ink);
        setColour (juce::ListBox::backgroundColourId, cream);
        setColour (juce::ScrollBar::thumbColourId, juce::Colour (0xff868a86));
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s) override
    {
        const auto area = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (1);
        const float r = juce::jmin (area.getWidth(), area.getHeight()) / 2, k = r * 0.815f; const auto c = area.getCentre();
        g.setColour (s.findColour (juce::Slider::rotarySliderOutlineColourId));
        for (int i = 0; i <= 10; ++i) { const float a = a0 + (a1 - a0) * (float) i / 10; g.drawLine ({ c.getPointOnCircumference (r, a), c.getPointOnCircumference (k + 0.35f * (r - k), a) }, 1.2f); }
        art::drawKnob (g, c, k, a0 + pos * (a1 - a0), s.isEnabled() ? 1.0f : 0.45f);
        if (s.hasKeyboardFocus (true)) { g.setColour (colours::amber); g.drawEllipse (juce::Rectangle<float> (2 * k + 3, 2 * k + 3).withCentre (c), 1.5f); }
    }
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down) override
    {
        const bool on = b.getToggleState(); const auto c = b.findColour (on ? juce::TextButton::buttonOnColourId : juce::TextButton::buttonColourId);
        const auto r = b.getLocalBounds().toFloat();
        if (! b.isEnabled()) g.beginTransparencyLayer (0.5f);
        const bool red = c == colours::red, green = c == colours::green, amber = c == colours::amber;
        art::key (g, r, green || amber || (red && (on || down)), juce::Colour (red ? 0xffe9524a : green ? 0xff66a566 : amber ? 0xffffc34f : 0xfff6efd7));
        if (! b.isEnabled()) g.endTransparencyLayer();
        if (down || over) { g.setColour ((down ? juce::Colours::black : juce::Colours::white).withAlpha (down ? 0.18f : 0.12f)); g.fillRoundedRectangle (r.reduced (2), 3); }
    }
    /** A console fader: a black plate with a scale in decibels engraved in white on it, held by four screws, and a coloured grip with a black line. */
    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float lo, float hi, juce::Slider::SliderStyle style, juce::Slider& s) override
    {
        if (style != juce::Slider::LinearVertical) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, lo, hi, style, s); return; }
        const auto whole = juce::Rectangle<int> (x, y, w, h).toFloat().expanded (0, (float) getSliderThumbRadius (s)); const float margin = (float) getSliderThumbRadius (s), k = juce::jlimit (0.85f, 1.5f, whole.getWidth() / 33), slot = whole.getWidth() * 0.66f;
        art::cached (g, whole, "scale", [&] (juce::Graphics& p, juce::Rectangle<float> all, juce::Image&)
        {
            p.setGradientFill (juce::ColourGradient (juce::Colour (0xff2b2a28), 0, 0, juce::Colour (0xff1a1918), all.getWidth() * 0.6f, all.getBottom(), false)); p.fillRoundedRectangle (all.reduced (0.5f), 2.5f);
            p.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.42f), 0, 0, juce::Colours::black.withAlpha (0.6f), 0, all.getBottom(), false)); p.drawRoundedRectangle (all.reduced (0.5f), 2.5f, 1);
            const auto engraved = juce::Colour (0xfff6f3ea); const float ends = slot - 4.6f * k; p.setFont (juce::Font (juce::FontOptions (8.8f * k, juce::Font::bold)).withHorizontalScale (0.84f));
            const auto height = [&] (float db) { const float v = db > 0 ? 0.75f + db / 40 : db >= -30 ? 0.75f + db / 60 : 0.25f + (db + 30) / 160; return margin + (float) h * (1 - v); };
            for (float db : { 10.0f, 5.0f, 0.0f, -5.0f, -10.0f, -15.0f, -20.0f, -25.0f, -30.0f, -40.0f, -50.0f, -60.0f, -70.0f })
            {
                const float at = height (db); const bool line = db == 0, named = line || db == 10 || db == 5 || db == -5 || db == -10 || db == -20 || db == -30 || db == -50; p.setColour (line ? juce::Colour (0xffff6248) : engraved.withAlpha (named ? 0.95f : 0.65f));
                p.fillRect (juce::Rectangle<float>::leftTopRightBottom (ends - (named ? 4.0f : 2.2f) * k, at - (line ? 0.9f : 0.5f), ends, at + (line ? 0.9f : 0.5f))); if (line) p.fillRect (juce::Rectangle<float> (slot + 4.6f * k, at - 0.9f, 4 * k, 1.8f));
                if (named) p.drawText (juce::String (juce::roundToInt (std::abs (db))), juce::Rectangle<float> (0, at - 5 * k, ends - 4.7f * k, 10 * k), juce::Justification::centredRight, false);
            }
            p.setColour (engraved); const auto off = juce::Rectangle<float> (ends - 8.6f * k, height (-70) - 2 * k, 4 * k, 4 * k); p.drawEllipse (off, 0.9f); p.drawEllipse (off.translated (-3.6f * k, 0), 0.9f);      // infinitely far down
            const auto cut = juce::Rectangle<float> (4, all.getHeight() - 14).withCentre ({ slot, all.getCentreY() }); p.setColour (juce::Colours::white.withAlpha (0.28f)); p.fillRoundedRectangle (cut.translated (0.8f, 0.8f), 2); p.setColour (juce::Colours::black); p.fillRoundedRectangle (cut, 2);
            for (float cx : { 4.2f, all.getWidth() - 4.2f }) for (float cy : { 4.2f, all.getHeight() - 4.2f }) art::draw (p, art::screw(), juce::Rectangle<float> (6, 6).withCentre ({ cx, cy }));
        });
        const auto grip = juce::Rectangle<float> (whole.getWidth() * 0.70f, whole.getWidth() * 0.62f).withCentre ({ whole.getX() + slot, pos });
        const auto colour = s.findColour (juce::Slider::thumbColourId);
        art::cached (g, grip.expanded (grip.getWidth() * 0.1f, grip.getHeight() * 0.119f), "fader" + colour.toString(), [&] (juce::Graphics& p, juce::Rectangle<float> all, juce::Image&) { auto i = art::fader().createCopy(); art::tint (i, colour, 196); art::draw (p, i, all); });
        g.setColour (juce::Colour (0xff14120f)); g.fillRect (grip.withSizeKeepingCentre (grip.getWidth() - 1.5f * k, 2.2f * k));
    }
    int getSliderThumbRadius (juce::Slider& s) override { return s.getSliderStyle() == juce::Slider::LinearVertical ? juce::jmax (11, juce::roundToInt ((float) s.getWidth() * 0.32f)) : LookAndFeel_V4::getSliderThumbRadius (s); }
    juce::Font getTextButtonFont (juce::TextButton&, int h) override { return juce::FontOptions (juce::jmin (13.0f, (float) h * 0.6f), juce::Font::bold); }
    juce::Font getComboBoxFont (juce::ComboBox&) override { return juce::FontOptions (13.0f); }
    void drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool) override
    {
        g.setFont (getTextButtonFont (b, b.getHeight()));
        g.setColour (b.findColour (b.getToggleState() ? juce::TextButton::textColourOnId : juce::TextButton::textColourOffId).withMultipliedAlpha (b.isEnabled() ? 1.0f : 0.5f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (juce::jmin (5, b.getWidth() / 12), 0), juce::Justification::centred, 1, 0.6f);
    }
    void drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& c) override
    {
        const auto r = juce::Rectangle<int> (w, h).toFloat().reduced (0.5f);
        g.setColour (c.findColour (juce::ComboBox::backgroundColourId)); g.fillRoundedRectangle (r, 3);
        g.setColour (c.findColour (juce::ComboBox::outlineColourId)); g.drawRoundedRectangle (r, 3, 1);
        juce::Path p; const float x = (float) w - 11, y = (float) h / 2 - 2; p.addTriangle (x - 4, y, x + 4, y, x, y + 5);
        g.setColour (c.findColour (juce::ComboBox::arrowColourId).withAlpha (c.isEnabled() ? 0.9f : 0.3f)); g.fillPath (p);
    }
    void positionComboBoxText (juce::ComboBox& c, juce::Label& l) override
    {
        l.setBounds (1, 1, c.getWidth() - 18, c.getHeight() - 2); l.setFont (getComboBoxFont (c)); l.setBorderSize ({ 0, 4, 0, 0 });
    }
    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        const float s = 15, y = ((float) b.getHeight() - s) / 2;
        drawTickBox (g, b, 3, y, s, s, b.getToggleState(), b.isEnabled(), false, false);
        g.setColour (b.findColour (juce::ToggleButton::textColourId)); g.setFont (juce::FontOptions (13.0f));
        g.drawFittedText (b.getButtonText(), b.getLocalBounds().withTrimmedLeft (22), juce::Justification::centredLeft, 1, 0.75f);
    }
};

/** MIDI: any knob can be tied to any controller; keys can set a machine's speed in semitones. */
class MidiMap
{
public:
    explicit MidiMap (Studio& s) : studio (s) {}

    juce::String learning;                               // id of the control waiting for a knob
    std::map<int, juce::String> map;                     // channel * 128 + controller -> control id
    std::atomic<int> keysDeck { -1 };                                   // machine played from the keyboard, none, or:
    static constexpr int keysPlayKeying = 3, keysFireGun = 4;

    /** Any thread: notes for the sound sources go straight there, without waiting for the window. True if taken. */
    bool toSources (const juce::MidiMessage& m)
    {
        const int d = keysDeck;
        if (d < keysPlayKeying) return false;
        if (m.isAllNotesOff()) studio.releaseKeys();
        else if (! m.isNoteOnOrOff()) return false;
        else if (d == keysPlayKeying) studio.playKey (m.getNoteNumber(), m.isNoteOn());
        else studio.fire (m.isNoteOn());
        return true;
    }
    /** Changing what the keys play must not leave notes sounding. */
    void setKeys (int k) { if (k != keysDeck) { studio.releaseKeys(); keysDeck = k; } }
    std::function<void()> onLearned;

    void handle (const juce::MidiMessage& m)             // message thread
    {
        if (m.isController())
        {
            const int key = m.getChannel() * 128 + m.getControllerNumber();
            if (learning.isNotEmpty())
            {
                forget (learning);
                map[key] = learning; learning.clear(); publish();
                if (onLearned) onLearned();
            }
            if (const auto at = map.find (key); at != map.end())
                if (const auto c = studio.controls.find (at->second); c != studio.controls.end())
                    *c->second.value = c->second.low + (c->second.high - c->second.low) * (float) m.getControllerValue() / 127.0f;
        }
        else if (keysDeck >= keysPlayKeying) return;     // toSources() has had it
        else if (m.isNoteOn() && keysDeck >= 0)
        {
            auto& d = studio.decks[studio.laced ? 0 : (size_t) keysDeck];
            const int n = m.getNoteNumber() - 60;        // middle C is the speed it was recorded at
            if (n < -24 || n > 12) return;
            d.semitones = (float) n;
            held = m.getNoteNumber();
            if (! d.record) studio.playFrom (keysDeck, juce::jmin (d.markA, d.markB));
        }
        else if (m.isNoteOff() && keysDeck >= 0 && m.getNoteNumber() == held)
        {
            held = -1;
            auto& d = studio.decks[studio.laced ? 0 : (size_t) keysDeck];
            if (! d.record) d.transport = (int) Transport::stop;
        }
    }
    /** The plugin's way in, on the audio thread: notes and tied knobs act at once. */
    void fromHost (const juce::MidiMessage& m)
    {
        if (m.isController())
        {
            const int k = m.getChannel() * 128 + m.getControllerNumber();
            heard = k;
            if (const auto* c = tied[(size_t) k].load()) *c->value = c->low + (c->high - c->low) * (float) m.getControllerValue() / 127.0f;
        }
        else if (toSources (m)) return;
        else if (const int d = keysDeck; d >= 0 && d < 3)
        {
            if (m.isNoteOn()) { held = m.getNoteNumber(); studio.key (d, held, true); }
            else if ((m.isNoteOff() && m.getNoteNumber() == held) || (m.isAllNotesOff() && held >= 0)) { studio.key (d, held, false); held = -1; }
        }
    }
    /** Message thread, regularly, in the plugin: finishes tying a knob that fromHost() has heard. */
    void poll()
    {
        const int k = heard.exchange (-1);
        if (k < 0 || learning.isEmpty()) return;
        forget (learning);
        map[k] = learning; learning.clear(); publish();
        if (onLearned) onLearned();
    }
    void forget (const juce::String& id)
    {
        for (auto i = map.begin(); i != map.end();) i = i->second == id ? map.erase (i) : std::next (i);
        publish();
    }
    bool isMapped (const juce::String& id) const { return std::any_of (map.begin(), map.end(), [&] (auto& e) { return e.second == id; }); }
    juce::String toText() const { juce::StringArray a; for (auto& [k, v] : map) a.add (juce::String (k) + "=" + v); return a.joinIntoString (";"); }
    void fromText (const juce::String& t)
    {
        map.clear();
        for (auto& e : juce::StringArray::fromTokens (t, ";", ""))
            if (e.contains ("=")) map[e.upToFirstOccurrenceOf ("=", false, false).getIntValue()] = e.fromFirstOccurrenceOf ("=", false, false);
        publish();
    }
    /** Any thread: is this a controller tied to one of our knobs, and so not for plugins? */
    bool takes (const juce::MidiMessage& m) const { return m.isController() && taken[(size_t) (m.getChannel() * 128 + m.getControllerNumber())]; }

private:
    void publish()
    {
        for (size_t i = 0; i < taken.size(); ++i)
        {
            const auto at = map.find ((int) i);
            const auto c = at != map.end() ? studio.controls.find (at->second) : studio.controls.end();
            taken[i] = at != map.end(); tied[i] = c != studio.controls.end() ? &c->second : nullptr;
        }
    }
    std::array<std::atomic<const Studio::Control*>, 17 * 128> tied {};
    std::atomic<int> heard { -1 };
    std::array<std::atomic<bool>, 17 * 128> taken {};
    Studio& studio;
    int held = -1;
};

/** A knob tied to one of the studio's named controls. Right-click for MIDI learn; double-click to reset. */
class Knob : public juce::Component
{
public:
    Knob (Studio& s, MidiMap& m, const juce::String& controlId, const juce::String& caption, double reset, std::function<juce::String (double)> toText)
        : studio (s), midi (m), id (controlId), control (s.controls.at (controlId))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, true, 0, 0);
        slider.setRange (control.low, control.high);
        slider.setDoubleClickReturnValue (true, reset);
        slider.setPopupMenuEnabled (false);
        slider.setTooltip (control.label + ". Double-click to reset, right-click to tie to a MIDI knob.");
        slider.setTitle (control.label);
        slider.onValueChange = [this]
        {
            *control.value = (float) slider.getValue(); studio.changedSinceSave = true;
            if (control.onTurn) { if (! held) hold (true); control.onTurn ((float) slider.getValue()); if (! dragging) hold (false); }
            refresh();
        };
        slider.onDragStart = [this] { if (slider.getSliderStyle() == juce::Slider::LinearVertical) slider.setMouseDragSensitivity (juce::jmax (1, juce::roundToInt (slider.getPositionOfValue (control.low) - slider.getPositionOfValue (control.high)))); dragging = true; hold (true); };
        slider.onDragEnd = [this] { dragging = false; hold (false); };
        slider.addMouseListener (this, false);
        text = std::move (toText); name = caption;
        addAndMakeVisible (slider);
        refresh();
    }
    ~Knob() override { slider.removeMouseListener (this); }

    void refresh()
    {
        slider.setValue (control.value->load(), juce::dontSendNotification);
        const auto now = midi.learning == id ? juce::String ("turn a knob") : text (control.value->load());
        const bool m = midi.isMapped (id);
        if (now != shown || m != mapped) { shown = now; mapped = m; repaint(); }
    }
    /** Puts this value at the middle of the knob's travel, for finer control near the bottom. */
    void centreOn (double value) { slider.setSkewFactorFromMidPoint (value); refresh(); }
    void snapTo (double interval) { slider.setRange (control.low, control.high, interval); }
    /** No words, only the knob: for panels that print their own. */
    void bare() { plain = true; resized(); }
    /** Pale marks round the knob, where the panel behind it is dark. */
    void onDark() { slider.setColour (juce::Slider::rotarySliderOutlineColourId, colours::cream.withAlpha (0.65f)); }
    /** A console fader. Its grip stays under the mouse, wherever it is taken hold of. */
    void asFader (juce::Colour grip) { slider.setSliderStyle (juce::Slider::LinearVertical); slider.setSliderSnapsToMousePosition (false); slider.setColour (juce::Slider::thumbColourId, grip); bare(); }
    void paint (juce::Graphics& g) override
    {
        if (mapped) { g.setColour (colours::green); g.fillEllipse ((float) getWidth() - (plain ? 5.0f : 9.0f), plain ? 0.0f : 4.0f, 5, 5); }
        if (plain) return;
        g.setColour (colours::ink);
        g.setFont (juce::FontOptions (11.5f, juce::Font::bold)); g.drawText (name, getLocalBounds().removeFromTop (14), juce::Justification::centred);
        g.setFont (juce::FontOptions (11.5f)); g.drawText (shown, getLocalBounds().removeFromBottom (14), juce::Justification::centred);
    }
    void resized() override { slider.setBounds (plain ? getLocalBounds() : getLocalBounds().reduced (0, 14)); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! e.mods.isPopupMenu()) return;
        juce::PopupMenu p;
        p.addItem ("Tie to a MIDI knob: turn it now", [this] { midi.learning = id; refresh(); });
        p.addItem ("Untie", midi.isMapped (id), false, [this] { midi.forget (id); refresh(); });
        if (midi.learning.isNotEmpty()) p.addItem ("Cancel", [this] { midi.learning.clear(); refresh(); });
        p.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this));
    }
    juce::Slider slider;
    const juce::String& controlId() const { return id; }

private:
    Studio& studio; MidiMap& midi;
    juce::String id, name, shown;
    Studio::Control control;
    std::function<juce::String (double)> text;
    void hold (bool on) { if (on != held && control.onHold) control.onHold (on); held = on; }
    bool plain = false, mapped = false, held = false, dragging = false;
};

inline juce::String percent (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; }

/** A level meter in the manner of a peak programme meter: marks 1 to 7, 4 dB apart, 6 at full level. */
inline void drawMeter (juce::Graphics& g, juce::Rectangle<float> r, float level, bool horizontal)
{
    g.setColour (colours::ink); g.fillRoundedRectangle (r, 2);
    const float db = juce::Decibels::gainToDecibels (level, -60.0f), p = juce::jlimit (0.0f, 1.0f, (db + 24) / 28.0f);
    auto in = r.reduced (2);
    g.setColour (db > -0.5f ? colours::red : db > -6 ? colours::amber : juce::Colour (0xff8fbf7f));
    g.fillRect (horizontal ? in.withWidth (in.getWidth() * p) : in.withTop (in.getBottom() - in.getHeight() * p));
    g.setColour (colours::cream.withAlpha (0.5f));
    for (int i = 1; i < 7; ++i)
        if (horizontal) g.fillRect (in.getX() + in.getWidth() * (float) i / 7, in.getY(), 1.0f, in.getHeight());
        else            g.fillRect (in.getX(), in.getBottom() - in.getHeight() * (float) i / 7, in.getWidth(), 1.0f);
}
