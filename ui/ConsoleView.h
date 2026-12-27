#pragma once
#include "TreatmentView.h"

/** The meter on the main output, in a moulded case. A VU meter: the average level, with line-up tone at 0. Click it for the
    peak programme meter the Workshop used: white needle on black, marks 1 to 7, 4 dB apart, quick to rise and slow to fall. */
class DeskMeter : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit DeskMeter (Studio& s) : studio (s) { setMouseCursor (juce::MouseCursor::PointingHandCursor); show (false); }
    void show (bool peaks)
    {
        programme = peaks; shown = 0;
        setTooltip (peaks ? "Peak programme meter on the console's main output. Line-up tone reads 4; aim for peaks of 6. Click for the VU meter."
                          : "VU meter on the console's main output: the average level. Line-up tone reads 0; keep the loud parts near it. Click for the peak programme meter.");
        refresh(); repaint();
    }
    void mouseUp (const juce::MouseEvent& e) override { if (e.mods.isLeftButtonDown() && getLocalBounds().contains (e.getPosition())) show (! programme); }
    void refresh()
    {
        const auto now = juce::Time::getMillisecondCounter(); const float passed = juce::jmin (0.2f, (float) (now - last) / 1000); last = now;
        float next = 0;
        if (programme) next = juce::jmax (juce::jlimit (0.0f, 7.4f, 6 + juce::Decibels::gainToDecibels (studio.deskMeter.load(), -60.0f) / 4), shown - passed * 6 / 2.8f);       // 24 dB in 2.8 seconds
        else next = juce::jmin (1.06f, studio.deskVu.load() / 0.398f * zero);                                    // the needle moves in proportion to the level
        if (std::abs (next - shown) > 0.0005f) { shown = next; repaint(); }
    }
    float reading() const { return shown; }
    static constexpr float zero = 0.708f;                                                                       // 0 VU on a scale that ends at +3
    void paint (juce::Graphics& g) override
    {
        // Measured in the units the case was modelled in: 3.2 by 2.3, middle at 0, 0.
        const auto r = getLocalBounds().toFloat(); const float u = juce::jmin (r.getWidth() / 3.0f, r.getHeight() / 2.12f); const auto mid = r.getCentre();
        const auto at = [&] (float x, float y) { return juce::Point<float> (mid.x + x * u, mid.y - y * u); };
        const auto whole = juce::Rectangle<float> (3.2f * u, 2.3f * u).withCentre (mid), window = juce::Rectangle<float> (at (-1.26f, 0.83f), at (1.26f, -0.49f));
        art::draw (g, art::meter(), whole);
        juce::Path glass; glass.addRoundedRectangle (window, 0.06f * u); juce::Graphics::ScopedSaveState save (g); g.reduceClipRegion (glass);
        if (programme) g.fillAll (juce::Colour (0xf2121311));
        const auto c = at (0, -0.80f); const float len = 1.22f * u; const auto ink = programme ? colours::cream : juce::Colour (0xff1d1a17), red = juce::Colour (0xffb3261e);
        const auto angle = [this] (float v) { return programme ? juce::jmap (v, 0.0f, 7.4f, -0.86f, 0.86f) : juce::jmap (v, 0.0f, 1.0f, -0.84f, 0.84f); };
        const auto mark = [&] (float v, float from, float to, float thick) { const float a = angle (v); g.drawLine ({ c.getPointOnCircumference (len * from, a), c.getPointOnCircumference (len * to, a) }, juce::jmax (0.8f, thick * u)); };
        const auto label = [&] (float v, const juce::String& t) { g.drawText (t, juce::Rectangle<float> (0.4f * u, 0.24f * u).withCentre (c.getPointOnCircumference (len * 1.20f, angle (v))), juce::Justification::centred, false); };
        if (programme)
        {
            g.setColour (ink); g.setFont (juce::FontOptions (juce::jmax (9.0f, 0.22f * u), juce::Font::bold));
            for (int i = 1; i <= 7; ++i) { mark ((float) i, 1.0f, 1.10f, 0.03f); label ((float) i, juce::String (i)); }
        }
        else
        {
            const auto arc = [&] (float from, float to, float radius, float thick) { juce::Path p; p.addCentredArc (c.x, c.y, len * radius, len * radius, 0, angle (from), angle (to), true); g.strokePath (p, juce::PathStrokeType (juce::jmax (0.8f, thick * u))); };
            g.setColour (ink); arc (0.0f, zero, 1.0f, 0.016f); g.setColour (red); arc (zero, 1.0f, 1.025f, 0.075f);
            g.setFont (juce::FontOptions (juce::jmax (7.5f, 0.155f * u), juce::Font::bold)); const bool roomy = u > 70;                                // on a small one, fewer numbers
            for (int db : { -20, -10, -7, -5, -3, -2, -1, 0, 1, 2, 3 })
            {
                const float v = zero * juce::Decibels::decibelsToGain ((float) db); g.setColour (db > 0 ? red : ink); mark (v, 1.0f, 1.09f, 0.022f);
                if (roomy || (std::abs (db) != 1 && std::abs (db) != 2)) label (v, juce::String (std::abs (db)));
            }
            g.setColour (ink); g.setFont (juce::FontOptions (juce::jmax (10.0f, 0.26f * u), juce::Font::bold)); g.drawText ("VU", juce::Rectangle<float> (u, 0.3f * u).withCentre (at (0, -0.08f)), juce::Justification::centred, false);
        }
        const float a = angle (shown); const juce::Line<float> needle (c, c.getPointOnCircumference (len * 1.06f, a)); const float thick = juce::jmax (1.1f, 0.026f * u);
        g.setColour (juce::Colours::black.withAlpha (0.22f)); g.drawLine (juce::Line<float> (needle.getStart().translated (0.05f * u, 0.05f * u), needle.getEnd().translated (0.05f * u, 0.05f * u)), thick * 1.4f);
        g.setColour (ink); g.drawLine (needle, thick);
        juce::Path shine; shine.addQuadrilateral (at (-1.0f, 0.9f).x, at (0, 0.9f).y, at (-0.35f, 0).x, at (0, 0.9f).y, at (-0.95f, 0).x, at (0, -0.55f).y, at (-1.6f, 0).x, at (0, -0.55f).y);        // the window, in the glass
        g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (programme ? 0.10f : 0.22f), 0, window.getY(), juce::Colours::white.withAlpha (0.02f), 0, window.getBottom(), false)); g.fillPath (shine);
    }
private:
    Studio& studio; bool programme = false; float shown = 0; juce::uint32 last = 0;
};

/** Twenty channels, three groups, two echoes and the main fader, with the echo devices, remote starts and master tape above. */
class ConsoleView : public juce::Component
{
public:
    std::function<void (juce::String)> onMessage;

    ConsoleView (Studio& s, MidiMap& m) : studio (s), meter (s),
        echo1 (s, "echo1.device", { "PLATE", "DRUM", "ROOM" }, "What echo 1 goes through. The plate was the usual one."), echo2 (s, "echo2.device", { "PLATE", "DRUM", "ROOM" }, "What echo 2 goes through. The two cannot share a device."),
        tone (s, "desk.tone", { "TONE OFF", "TONE ON" }, "Line-up tone: 1,000 c/s, which should read 0 on the VU meter and 4 on the peak meter", true), dim (s, "desk.dim", { "DIM OFF", "DIM ON" }, "Turn the loudspeaker down 20 dB for a moment. Recordings are not changed.", true),
        hear (s, "treat.hearInputs", { "MICS MUTED", "MICS HEARD" }, "Opening a microphone's fader mutes the loudspeaker, or it would howl. With headphones on, switch this to hear yourself.", true)
    {
        const auto add = [&] (int box, const char* id, const char* name, double reset, const char* tip) { const auto c = s.controls.at (id); auto* k = knobs.add (new Knob (s, m, id, name, reset, [c] (double v) { return c.show ? c.show ((float) v) : percent (v); })); k->slider.setTooltip (tip); inBox.add (box); addAndMakeVisible (k); return k; };
        const echo::Settings e;
        add (1, "plate.time", "Time", e.plateSeconds, "A steel sheet, 3 feet by 6. The damping plate is moved nearer or further by a hand wheel: one to five seconds."); add (1, "plate.bass", "Bass cut", e.plateBass, "Plates are heavy in the bass. Turn up to clear the mud.")->centreOn (120);
        add (2, "drum.time", "Time", e.drumSeconds, "A magnetic drum with seven playback heads, unevenly spaced. This is the time to the last one; the pitch bends as the drum changes speed.")->centreOn (0.24); add (2, "drum.repeats", "Repeats", e.drumRepeats, "How much of the last head's sound goes round again. Above 100% it builds up.");
        add (3, "room.time", "Time", e.roomSeconds, "A bare room with a loudspeaker and a microphone: how long it rings")->centreOn (1.4); add (3, "room.distance", "Distance", e.roomDistance, "Microphone near the loudspeaker, or in the far corner");

        for (int i = 0; i < strips; ++i) { auto* x = strip.add (new Strip (*this, m, i)); addAndMakeVisible (x); }
        for (auto* c : std::initializer_list<juce::Component*> { &meter, &echo1, &echo2, &tone, &dim, &hear, &plugging, &all, &cueAll, &stopAll, &tape }) addAndMakeVisible (c);
        dim.setVisible (! s.inPlugin); hear.setVisible (! s.inPlugin);
        const auto button = [] (juce::TextButton& b, const char* name, const char* tip, std::function<void()> f) { b.setButtonText (name); b.setTooltip (tip); b.setWantsKeyboardFocus (false); b.onClick = std::move (f); };
        button (plugging, "PLUGGING", "Connect the usual things to the console, or take them all out", [this] { menu(); });
        for (int i = 0; i < 4; ++i)                        // the fourth is the eight-track
        {
            auto& x = start[(size_t) i]; const auto n = juce::String (i + 1);
            button (x.go, ("START " + n).toRawUTF8(), ((i < 3 ? "Start or stop machine " + n : juce::String ("Start or stop the eight-track")) + " from here").toRawUTF8(), [this, i] { if (isRunning (i)) studio.remoteStop (1 << i); else studio.remoteStart (1 << i); });
            button (x.with, "WITH ALL", ((i < 3 ? "Machine " + n : juce::String ("The eight-track")) + " obeys the three buttons below").toRawUTF8(), [this, i] { auto& w = start[(size_t) i].with; w.setToggleState (! w.getToggleState(), juce::dontSendNotification); });
            x.go.setColour (juce::TextButton::buttonOnColourId, colours::green); x.go.setColour (juce::TextButton::textColourOnId, colours::cream); x.with.setToggleState (true, juce::dontSendNotification);
            addAndMakeVisible (x.go); addAndMakeVisible (x.with);
        }
        button (cueAll, "CUE", "Wind each machine to its own mark A, ready to start", [this] { studio.cue (chosen()); say ("Cued to mark A"); });
        button (all, "START ALL", "Start the chosen machines at exactly the same moment", [this] { startAll(); });
        button (stopAll, "STOP", "Stop the chosen machines", [this] { studio.remoteStop (chosen()); });
        button (tape, "REC", "Record the console on to a master tape. Press again to stop, and it goes on the tape shelf.", [this] { toggleTape(); });
        tape.setColour (juce::TextButton::buttonOnColourId, colours::red); tape.setColour (juce::TextButton::textColourOnId, colours::cream);
        studio.onMasterTape = [this] (juce::String n) { say (n + " is on the tape shelf"); };
        // The second chain gives way, so show what it really uses.
        const auto apart = [this] (Switch& moved, Switch& other) { if (moved.now() == other.now()) other.set ((moved.now() + 1) % 3); };
        echo1.onChange = [this, apart] { apart (echo1, echo2); }; echo2.onChange = [this, apart] { apart (echo2, echo1); };
    }
    ~ConsoleView() override { studio.onMasterTape = nullptr; }

    void refresh()
    {
        for (auto* x : strip) x->refresh();
        for (auto* k : knobs) k->refresh();
        for (auto* w : { &echo1, &echo2, &tone, &dim, &hear }) w->refresh();
        meter.refresh();
        for (int i = 0; i < 4; ++i) { auto& x = start[(size_t) i]; const bool own = i == 0 || i == 3 || ! studio.laced; x.go.setToggleState (isRunning (i), juce::dontSendNotification); x.go.setButtonText ((isRunning (i) ? "STOP " : "START ") + (i < 3 ? juce::String (i + 1) : juce::String ("8-TR"))); x.go.setEnabled (own); x.with.setEnabled (own); }
        const bool on = studio.isMasterTapeRunning(); tape.setToggleState (on, juce::dontSendNotification); tape.setButtonText (on ? "STOP" : "REC");
        const bool empty = std::none_of (studio.desk.source.begin(), studio.desk.source.end(), [] (auto& x) { return x > 0; });
        if (empty != nothing) { nothing = empty; repaint(); }
        if (muted != studio.speakerMuted) { muted = studio.speakerMuted; repaint (heading); }
        repaint (clock);
    }
    void toggleTape()
    {
        if (studio.isMasterTapeRunning()) { studio.stopMasterTape(); return; }
        juce::String why;
        if (! studio.startMasterTape (why)) say (why); else say (nothing ? "Recording, but nothing is plugged into the console yet" : "Recording the console. Now perform the mix.");
    }
    void normalPlugging() { studio.normalPlugging(); refresh(); say ("The eight-track is on channels 1 to 8, machines on 9 to 11, then inputs and sound sources. Microphone faders start closed."); }

    void paint (juce::Graphics& g) override
    {
        g.setColour (juce::Colour (0xff9a7b52)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 6); art::panel (g, getLocalBounds().toFloat().reduced (4), 4, colours::panelDark);
        const char* names[] = { "ECHO", "PLATE", "DRUM", "ROOM", "REMOTE START", "MASTER TAPE" };
        for (int i = 0; i < 6; ++i)
        {
            const bool inUse = i < 1 || i > 3 || echo1.now() == i - 1 || echo2.now() == i - 1;
            art::panel (g, box[i].toFloat(), 5, colours::panel.withMultipliedBrightness (inUse ? 1.0f : 0.82f)); g.setColour (colours::ink); g.setFont (juce::FontOptions (11.5f, juce::Font::bold));
            g.drawText (juce::String (names[i]) + (i >= 1 && i <= 3 ? (echo1.now() == i - 1 ? "  (echo 1)" : echo2.now() == i - 1 ? "  (echo 2)" : "  (not in use)") : ""), box[i].reduced (7, 4).removeFromTop (13), juce::Justification::left);
        }
        g.setFont (juce::FontOptions (12.0f)); g.drawText ("1", echo1.getX() - 14, echo1.getY(), 12, echo1.getHeight(), juce::Justification::centredLeft); g.drawText ("2", echo2.getX() - 14, echo2.getY(), 12, echo2.getHeight(), juce::Justification::centredLeft);
        const auto time = [] (double s) { return juce::String ((int) s / 60) + ":" + juce::String ((int) s % 60).paddedLeft ('0', 2); };
        g.drawFittedText (studio.isMasterTapeRunning() ? time (studio.masterSeconds) + " of " + time (Studio::masterInches / 15) : juce::String ("Records the main fader's output"), clock, juce::Justification::centred, 2);
        if (muted) { g.setColour (colours::red); g.fillRoundedRectangle (heading.toFloat().reduced (0, 2), 4); }
        g.setColour (muted ? colours::cream : colours::ink); g.setFont (juce::FontOptions (12.5f, muted ? juce::Font::bold : juce::Font::plain));
        g.drawFittedText (muted ? "MICROPHONE OPEN: LOUDSPEAKER MUTED. Close its fader, or put on headphones and press MICS MUTED." : nothing ? "Nothing is plugged in yet. Press PLUGGING and choose Normal plugging, or press a name strip above a fader." : "", heading.reduced (8, 0), juce::Justification::centredLeft, 1);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (8); const int h = juce::jlimit (104, 126, r.getHeight() * 17 / 100);
        auto top = r.removeFromTop (h); r.removeFromTop (2); auto low = r.removeFromTop (juce::jmin (h, 108)); r.removeFromTop (2);
        const auto share = [] (juce::Rectangle<int> row, int at, int width, int whole) { return juce::Rectangle<int>::leftTopRightBottom (row.getX() + row.getWidth() * at / whole, row.getY(), row.getX() + row.getWidth() * (at + width) / whole, row.getBottom()).reduced (2); };
        box[0] = share (top, 0, 3, 18); for (int i = 0; i < 3; ++i) box[1 + i] = share (top, 3 + 4 * i, 4, 18); meter.setBounds (share (top, 15, 3, 18));
        box[4] = share (low, 0, 9, 18); box[5] = share (low, 9, 4, 18); auto keys = share (low, 13, 5, 18);
        auto e = box[0].reduced (6, 4); e.removeFromTop (16); e.removeFromLeft (14); const int eh = e.getHeight() / 2; echo1.setBounds (e.removeFromTop (eh).withSizeKeepingCentre (e.getWidth(), juce::jmin (28, eh))); echo2.setBounds (e.withSizeKeepingCentre (e.getWidth(), juce::jmin (28, eh)));
        for (int i = 1; i <= 3; ++i) { auto b = box[i].reduced (4, 3); b.removeFromTop (15); const int w = b.getWidth() / 2; for (int j = 0; j < knobs.size(); ++j) if (inBox[j] == i) knobs[j]->setBounds (b.removeFromLeft (w)); }
        auto s = box[4].reduced (6, 4); s.removeFromTop (15); const int row = s.getHeight() / 3; auto a = s.removeFromTop (row), b = s.removeFromTop (row);
        for (int i = 0; i < 4; ++i) { start[(size_t) i].go.setBounds (a.removeFromLeft (s.getWidth() / 4).reduced (2, 1)); start[(size_t) i].with.setBounds (b.removeFromLeft (s.getWidth() / 4).reduced (8, 3)); }
        const int third = s.getWidth() / 3; cueAll.setBounds (s.removeFromLeft (third).reduced (2, 1)); all.setBounds (s.removeFromLeft (third).reduced (2, 1)); stopAll.setBounds (s.reduced (2, 1));
        auto t = box[5].reduced (6, 4); t.removeFromTop (15); tape.setBounds (t.removeFromTop (t.getHeight() / 2).reduced (2, 1)); clock = t;
        const int kh = keys.getHeight() / 3; tone.setBounds (keys.removeFromTop (kh).reduced (2, 2)); dim.setBounds (keys.removeFromTop (kh).reduced (2, 2)); hear.setBounds (keys.reduced (2, 2));
        auto bar = r.removeFromTop (24); plugging.setBounds (bar.removeFromLeft (92).reduced (1)); heading = bar;
        r.removeFromTop (2); const int gaps[] = { 8, 19, 20, 23, 25 }, gap = 5; const int w = r.getWidth() - 5 * gap; int extra = 0;
        for (int i = 0; i < strips; ++i) { for (int k : gaps) extra += k == i ? gap : 0; strip[i]->setBounds (juce::Rectangle<int>::leftTopRightBottom (r.getX() + extra + w * i / strips, r.getY(), r.getX() + extra + w * (i + 1) / strips, r.getBottom()).reduced (1, 0)); }
    }

    static constexpr int strips = 26;                      // twenty channels, three groups, two echoes, main
    class Strip : public juce::Component, public juce::SettableTooltipClient
    {
    public:
        Strip (ConsoleView& v, MidiMap& m, int n) : view (v), studio (v.studio), number (n), fader (v.studio, m, idFor (n), {}, n < 20 ? 0.75 : 0.75, percent)
        {
            fader.asFader (n < 8 ? colours::cream : n < 20 ? juce::Colour (0xff7ba3ba) : n < 23 ? juce::Colour (0xff5a9f55) : n < 25 ? juce::Colour (0xffe9a42f) : juce::Colour (0xffcf3a2a));
            addAndMakeVisible (fader);
            if (n < 20)
            {
                const auto id = "channel" + juce::String (n + 1) + ".";
                mix = std::make_unique<Knob> (studio, m, id + "echo", juce::String(), 0, percent); mix->bare(); mix->onDark(); mix->snapTo (1); mix->slider.setMouseDragSensitivity (140); addAndMakeVisible (*mix);
                chain = std::make_unique<Switch> (studio, id + "chain", juce::StringArray { "E1", "E2" }, "Which echo this channel uses"); addAndMakeVisible (*chain);
                if (n < 19) { route = std::make_unique<Switch> (studio, id + "route", n < 8 ? juce::StringArray { "G1", "MAIN" } : juce::StringArray { "G2", "G3", "MAIN" }, "Which group fader this channel goes by, or straight to the main fader"); addAndMakeVisible (*route); }
                name.setTooltip ("What is plugged into channel " + juce::String (n + 1)); name.setWantsKeyboardFocus (false); name.onClick = [this] { menu(); }; addAndMakeVisible (name);
            }
            else if (n == 20) { route = std::make_unique<Switch> (studio, "group1.to", juce::StringArray { "MAIN", "G2", "G3" }, "Where group 1 goes next"); addAndMakeVisible (*route); }
        }
        void refresh()
        {
            fader.refresh(); if (mix) mix->refresh(); if (chain) chain->refresh(); if (route) route->refresh();
            if (mix) { const auto t = "Echo mixture " + juce::String (studio.desk.echoStep (number)) + " of 9: 0 is all direct, 9 is all echo. Right-click to tie to a MIDI knob."; if (mix->slider.getTooltip() != t) mix->slider.setTooltip (t); }
            const auto t = view.studio.controls.at (idFor (number)).label + ": " + studio.controls.at (idFor (number)).show (fader.slider.getValue() > 0 ? (float) fader.slider.getValue() : 0.0f) + ". Double-click for the line-up mark, right-click to tie to a MIDI fader."; if (fader.slider.getTooltip() != t) fader.slider.setTooltip (t);
            const auto w = words(); const float level = number < 20 ? studio.channelMeter[(size_t) number].load() : 0; if (w != shown || std::abs (level - light) > 0.004f) { shown = w; light = level; name.setButtonText (number < 20 ? shown : juce::String()); repaint(); }
        }
        void choose (Source s)
        {
            studio.desk.source[(size_t) number] = (float) s; studio.changedSinceSave = true; refresh();
            if (s != Source::none) view.say (Studio::jackName (s, studio.inPlugin) + " is on channel " + juce::String (number + 1) + ". It is now heard only through the console.");
        }
        /** How much bigger everything above and below the fader is than in a window of the usual size. */
        float scale() const { return juce::jlimit (1.0f, 1.8f, juce::jmin ((float) getWidth() / 37, (float) getHeight() / 460)); }
        void paint (juce::Graphics& g) override
        {
            const float k = scale(); const auto px = [k] (float v) { return juce::roundToInt (v * k); };
            art::panel (g, getLocalBounds().toFloat(), 4, number < 20 && studio.desk.plugged (number) == Source::none ? juce::Colour (0xff6e726d) : juce::Colour (0xff595d58));
            g.setColour (colours::cream);
            // Engraved plates: what the groups, echoes and main are, and every strip's number.
            const auto plate = [&g] (juce::Rectangle<float> r) { g.setColour (juce::Colour (0xff1f1e1c)); g.fillRoundedRectangle (r, 2); g.setColour (juce::Colours::white.withAlpha (0.22f)); g.drawRoundedRectangle (r.reduced (0.5f), 2, 0.8f); g.setColour (juce::Colour (0xffe9e2cd)); };
            if (number >= 20) { const auto lines = juce::StringArray::fromLines (shown); plate (title.withHeight (px (6.0f + 14.0f * (float) lines.size())).toFloat()); g.setFont (juce::FontOptions (10.5f * k, juce::Font::bold)); for (int i = 0; i < lines.size(); ++i) g.drawFittedText (lines[i], title.reduced (2, 0).withHeight (px (14)).translated (0, px (3.0f + 14.0f * (float) i)), juce::Justification::centred, 1, 0.5f); }
            plate (foot.toFloat().withSizeKeepingCentre ((float) juce::jmin (px (24), foot.getWidth()), (float) foot.getHeight() - 1)); g.setFont (juce::FontOptions (10.5f * k, juce::Font::bold)); g.drawText (number < 20 ? juce::String (number + 1) : number < 23 ? "G" + juce::String (number - 19) : number < 25 ? "E" + juce::String (number - 22) : juce::String ("M"), foot, juce::Justification::centred);
            if (number < 20)
            {
                const float p = juce::jlimit (0.0f, 1.0f, (juce::Decibels::gainToDecibels (light, -60.0f) + 40) / 40); auto l = lamp.toFloat(); g.setColour (juce::Colour (0xff2a2c29)); g.fillRect (l);
                g.setColour (light > 0.95f ? colours::red : juce::Colour (0xff8fbf7f)); g.fillRect (l.withWidth (l.getWidth() * p));
                if (mix) { g.setColour (colours::cream); g.setFont (juce::FontOptions (10.0f * k)); g.drawText ("echo " + juce::String (studio.desk.echoStep (number)), mix->getBounds().translated (0, mix->getHeight() - 1).withHeight (px (11)).withX (0).withWidth (getWidth()), juce::Justification::centred); }
            }
        }
        void resized() override
        {
            const auto px = [k = scale()] (float v) { return juce::roundToInt (v * k); };
            auto r = getLocalBounds().reduced (2); foot = r.removeFromBottom (px (14)); lamp = r.removeFromBottom (px (5)).reduced (3, 0); r.removeFromBottom (2);
            auto up = r.removeFromTop (px (118)); title = up; const auto top = up.removeFromTop (px (34)); if (number < 20) name.setBounds (top);
            up.removeFromTop (px (2)); const int k = juce::jmin (px (32), up.getWidth()); auto dialPlace = up.removeFromTop (px (32)); if (mix) mix->setBounds (dialPlace.withSizeKeepingCentre (k, k)); up.removeFromTop (px (12));
            auto a = up.removeFromTop (px (18)), b = up.removeFromTop (px (18)); if (chain) chain->setBounds (a.reduced (0, 1)); if (route) route->setBounds (b.reduced (0, 1));
            fader.setBounds (r);
        }
        Knob fader;
    private:
        /** The name: typed on a card, in a small nickel holder. */
        struct Name : juce::TextButton
        {
            void paintButton (juce::Graphics& g, bool over, bool) override
            {
                const auto r = getLocalBounds().toFloat(); const bool none = getButtonText().isEmpty(); const auto card = r.reduced (1.8f, 2.5f);
                g.setGradientFill (juce::ColourGradient (juce::Colour (0xffd9d8d2), 0, 0, juce::Colour (0xff77756f), 0, r.getBottom(), false)); g.fillRoundedRectangle (r, 2.5f); g.setColour (juce::Colours::black.withAlpha (0.45f)); g.drawRoundedRectangle (r.reduced (0.4f), 2.5f, 0.8f);
                g.setColour (none ? juce::Colour (0xff45433e) : over ? juce::Colour (0xfffaf3df) : juce::Colour (0xffe8dcbb)); g.fillRect (card); g.setGradientFill (juce::ColourGradient (juce::Colours::black.withAlpha (0.35f), 0, card.getY(), juce::Colours::transparentBlack, 0, card.getY() + 3, false)); g.fillRect (card);
                g.setColour (none ? colours::cream.withAlpha (over ? 1.0f : 0.75f) : juce::Colour (0xff2b2622)); g.setFont (juce::FontOptions ("Courier New", 11.0f * juce::jmax (1.0f, r.getHeight() / 34), juce::Font::bold)); const auto t = none ? juce::String ("plug in") : getButtonText(); auto words = juce::StringArray::fromTokens (t, " ", {});
                if (words.size() == 1 && t.length() > 8) words = { t.substring (0, t.length() / 2) + "-", t.substring (t.length() / 2) };      // as a typist would
                if (words.size() < 2) { g.drawFittedText (t, card.toNearestInt(), juce::Justification::centred, 1, 0.45f); return; }
                auto place = card.reduced (0, 2); const float each = place.getHeight() / 2; g.drawFittedText (words[0], place.removeFromTop (each).toNearestInt(), juce::Justification::centred, 1, 0.45f); g.drawFittedText (words.joinIntoString (" ", 1), place.toNearestInt(), juce::Justification::centred, 1, 0.45f);
            }
        };
        static juce::String idFor (int n) { return n < 20 ? "channel" + juce::String (n + 1) + ".fader" : n < 23 ? "group" + juce::String (n - 19) + ".fader" : n < 25 ? "echo" + juce::String (n - 22) + ".fader" : juce::String ("main.fader"); }
        juce::String words() const
        {
            if (number < 20) { const auto s = studio.desk.plugged (number); return s == Source::none ? juce::String() : Studio::jackName (s, studio.inPlugin); }
            if (number < 23) { const auto back = studio.treat.plugged (intoGroup1 + number - 20); return "Group " + juce::String (number - 19) + (back == Source::none ? juce::String() : "\nvia\n" + Studio::jackName (back, studio.inPlugin)); }
            if (number < 25) { const char* d[] = { "plate", "drum", "room" }; return "Echo " + juce::String (number - 22) + "\n" + d[studio.desk.settings().deviceFor (number - 23)]; }
            return "Main";
        }
        void menu()
        {
            juce::PopupMenu p; const juce::Component::SafePointer<Strip> safe (this); const auto now = studio.desk.plugged (number); p.addSectionHeader ("Channel " + juce::String (number + 1));
            for (int i = 0; i < jacks; ++i)
            {
                const auto s = (Source) i; if (studio.inPlugin && s >= Source::plugin1 && s <= Source::plugin3) continue;
                if (s == Source::keying || s == Source::filter1 || s == Source::oscillator1 || s == Source::group1) p.addSeparator();
                p.addItem (i == 0 ? juce::String ("Unplug") : Studio::jackName (s, studio.inPlugin), true, now == s, [safe, s] { if (safe != nullptr) safe->choose (s); });
            }
            p.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&name));
        }
        ConsoleView& view; Studio& studio; const int number; std::unique_ptr<Knob> mix; std::unique_ptr<Switch> chain, route; Name name; juce::String shown; float light = 0; juce::Rectangle<int> foot, lamp, title;
    };
    juce::OwnedArray<Strip> strip; Studio& studio; juce::TextButton tape, all, cueAll, stopAll;
    struct Start { juce::TextButton go, with; }; std::array<Start, 4> start;

private:
    void say (const juce::String& t) { if (onMessage) onMessage (t); }
    bool isRunning (int m) const { return m == 3 ? studio.eight.reel.transport != (int) Transport::stop : studio.decks[studio.laced ? 0 : (size_t) m].transport != (int) Transport::stop; }
    /** Starts them whatever is on them, but says so if nothing will be heard. */
    void startAll()
    {
        const int which = chosen(); studio.remoteStart (which);
        const auto recorded = [] (const Deck& d) { return d.strip.usedLength() > 0; };
        bool any = (which >> 3) & 1 && std::any_of (studio.eight.track.begin(), studio.eight.track.end(), recorded);
        for (size_t m = 0; m < 3; ++m) any = any || ((which >> m) & 1 && (m == 0 || ! studio.laced) && recorded (studio.decks[m]));
        if (which == 0) say ("No machine is chosen: light its WITH ALL first");
        else if (! any) say ("Started, but there is only blank tape on them. Sound sources and treatments sound without a tape.");
        else if (studio.desk.main <= 0) say ("Started, but the Main fader is closed");
    }
    int chosen() const { int w = 0; for (int i = 0; i < 4; ++i) if (start[(size_t) i].with.getToggleState()) w |= 1 << i; return w; }
    void menu()
    {
        juce::PopupMenu p; const juce::Component::SafePointer<ConsoleView> safe (this);
        p.addItem ("Normal plugging", [safe] { if (safe != nullptr) safe->normalPlugging(); });
        p.addItem ("Unplug every channel", [safe] { if (safe != nullptr) { safe->studio.unplugConsole(); safe->refresh(); safe->say ("Nothing is plugged into the console, so everything is heard directly again"); } });
        p.addItem ("Back to the plugging before", [safe] { if (safe != nullptr) { safe->studio.swapConsole(); safe->refresh(); } });
        p.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&plugging));
    }
    DeskMeter meter; Switch echo1, echo2, tone, dim, hear; juce::TextButton plugging;
    juce::OwnedArray<Knob> knobs; juce::Array<int> inBox; juce::Rectangle<int> box[6], heading, clock; bool nothing = false, muted = false;
};
