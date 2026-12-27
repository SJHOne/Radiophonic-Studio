#pragma once
#include "Look.h"

/** One tape machine, of whichever kind is chosen: reels to rock by hand, head block, transport and controls. */
class DeckView : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void()> onSelect;
    std::function<void (juce::String)> onMessage;
    bool selected = false;

    DeckView (Studio& s, MidiMap& m, int n)
        : studio (s), midi (m), number (n), deck (s.decks[(size_t) n]),
          speed (s, m, id ("speed"), "Varispeed", 0, [this] (double v) { return deck.machine().isVariable() ? juce::String (deck.ipsAt (v), 1) + " ips" : (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; }),
          input (s, m, id ("input"), "Record", 1, percent), level (s, m, id ("level"), "Replay", 0.8, percent), echo (s, m, id ("echo"), "Feedback", 0, percent)
    {
        for (auto* k : { &speed, &input, &level, &echo }) addAndMakeVisible (k);
        echo.slider.setTooltip ("Patches this machine's replay head back into its own record head (into machine 1's, when one tape runs through all three). Over 100% it builds into a howl. Only while recording. Double-click to reset, right-click to tie to a MIDI knob.");
        setTooltip (reelTip);

        const auto button = [this] (juce::TextButton& b, const char* text, const char* tip, std::function<void()> f)
        {
            b.setButtonText (text); b.setTooltip (tip); b.setWantsKeyboardFocus (false);
            b.onClick = [this, f] { choose(); f(); };
            addAndMakeVisible (b);
        };
        button (toStart, "|<", "Go to the start of the tape", [this] { press (Transport::stop); driver().goTo = 0.0; });
        button (back, "<<", "Wind back", [this] { press (Transport::windBack); });
        button (reverse, "REV", "Play backwards", [this] { press (Transport::reverse); });
        button (stop, "STOP", "Stop (Space)", [this] { stopAll(); });
        button (play, "PLAY", "Play (Space)", [this] { press (Transport::play); });
        button (on, ">>", "Wind on", [this] { press (Transport::windOn); });
        button (record, "REC", "Record from the chosen source, starting the tape (R). Press again to drop out of record.", [this] { toggleRecord(); });
        record.setColour (juce::TextButton::buttonOnColourId, colours::red);
        record.setColour (juce::TextButton::textColourOnId, colours::cream);

        for (int k = 0; k < tape::kinds; ++k)
        {
            const auto& kind = tape::KindOfMachine::of (k);
            if (k > 0) nominal.addSeparator();
            if (kind.isVariable()) { nominal.addItem (juce::String (kind.name) + " " + juce::String (kind.lowest, 0) + "-" + juce::String (kind.highest, 0), 2 * k + 2); continue; }
            if (kind.slow != kind.fast) nominal.addItem (juce::String (kind.name) + " " + juce::String (kind.slow, 1), 2 * k + 1);
            nominal.addItem (juce::String (kind.name) + " " + juce::String (kind.fast, 0), 2 * k + 2);
        }
        nominal.setTooltip ("The kind of tape machine, and its speed in inches per second. The speed also switches the equalisation. A Motosacoche takes 15 seconds to get up to speed.");
        nominal.onChange = [this]
        {
            const int kind = (nominal.getSelectedId() - 1) / 2; const auto& m = tape::KindOfMachine::of (kind); juce::String why;
            if (! studio.setKind (number, kind, nominal.getSelectedId() % 2 == 1 ? m.slow : m.fast, why) && onMessage) onMessage (why);
            refresh();
        };
        for (int i = 0; i < jacks; ++i)
        {
            const auto k = (Source) i;
            if (k == (Source) ((int) Source::machine1 + number) || (s.inPlugin && k >= Source::plugin1 && k <= Source::plugin3)) continue;
            if (k == Source::keying || k == Source::filter1 || k == Source::oscillator1 || k == Source::group1 || k == Source::stabiliser) source.addSeparator();
            source.addItem (i == 0 ? juce::String ("No source") : Studio::jackName (k, s.inPlugin), i + 1);
        }
        source.setTooltip ("What this machine records");
        source.onChange = [this] { deck.source = source.getSelectedId() - 1; studio.changedSinceSave = true; };
        erase.setButtonText ("Erase"); erase.setTooltip ("Erase old sound while recording. Turn off to add sound on sound.");
        erase.onClick = [this] { deck.erase = erase.getToggleState(); studio.changedSinceSave = true; };
        hear.setButtonText ("Hear rec"); hear.setTooltip ("Hear the replay head while recording from an input or plugin. With a microphone use headphones, or the loudspeakers may howl.");
        hear.onClick = [this] { deck.hearInput = hear.getToggleState(); };
        for (auto* c : std::initializer_list<juce::Component*> { &nominal, &source, &erase, &hear }) { c->setWantsKeyboardFocus (false); addAndMakeVisible (c); }
        refresh();
    }

    void press (Transport t) { driver().transport = (int) t; }
    void stopAll()
    {
        juce::String why;
        for (int i = 0; i < 3; ++i) if (studio.laced || i == number) studio.setRecord (i, false, why);
        press (Transport::stop);
    }
    void toggleRecord()
    {
        juce::String why;
        const bool start = ! deck.record;
        if (! studio.setRecord (number, start, why)) { if (onMessage) onMessage (why); return; }
        if (start) press (Transport::play);
    }

    /** Called 30 times a second. */
    void refresh()
    {
        for (auto* k : { &speed, &input, &level, &echo }) k->refresh();
        const auto t = (Transport) driver().transport.load();
        const bool other = studio.laced && number > 0;
        play.setToggleState (t == Transport::play, juce::dontSendNotification);
        reverse.setToggleState (t == Transport::reverse, juce::dontSendNotification);
        back.setToggleState (t == Transport::windBack, juce::dontSendNotification);
        on.setToggleState (t == Transport::windOn, juce::dontSendNotification);
        record.setToggleState (deck.record, juce::dontSendNotification);
        { const auto& m = driver().machine(); nominal.setSelectedId (2 * driver().kind + (m.slow != m.fast && driver().nominal < 11 ? 1 : 2), juce::dontSendNotification); }
        nominal.setEnabled (! other); speed.setEnabled (! other); speed.slider.setEnabled (! other);
        for (int i = 0; i < 3 && ! studio.inPlugin; ++i)
            if (const auto& n = studio.rackNames[(size_t) i]; n != shownPlugins[(size_t) i]) { shownPlugins[(size_t) i] = n; source.changeItemText (7 + i, n.isEmpty() ? "Plugin " + juce::String (i + 1) : juce::String (i + 1) + ": " + n); if (deck.source == 6 + i) source.setSelectedId (0, juce::dontSendNotification); }
        source.setSelectedId (deck.source + 1, juce::dontSendNotification);
        erase.setToggleState (deck.erase, juce::dontSendNotification);
        hear.setToggleState (deck.hearInput, juce::dontSendNotification);
        moveStand();
        angle = deck.place / 3.0;                       // radians turned by a reel three inches in radius
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto all = getLocalBounds().toFloat().reduced (3);
        g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRoundedRectangle (all.translated (0, 3), 6);
        const float scale = juce::jlimit (1.0f, 4.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
        if (! fixed.isValid() || scale != fixedScale) drawFixed (scale);
        g.setOpacity (1); g.drawImage (fixed, getLocalBounds().toFloat());
        g.setColour (selected ? colours::amber : colours::panelDark); g.drawRoundedRectangle (all, 6, selected ? 3.0f : 1.5f);

        const bool other = studio.laced && number > 0;
        const auto& tapeOwner = studio.decks[studio.laced ? 0 : (size_t) number];
        g.setColour (colours::ink);
        g.setFont (juce::FontOptions (15.0f, juce::Font::bold)); g.drawText (juce::String (number + 1), 14, 8, 20, 18, juce::Justification::left);
        g.setFont (juce::FontOptions (13.0f));
        g.drawText (other ? "Tape from machine 1" : tapeOwner.name + (tapeOwner.strip.isLoop() ? "  (loop)" : ""), 34, 8, getWidth() - 150, 18, juce::Justification::left);
        const double in = juce::jmax (0.0, deck.place.load());
        const double shownPlace = tapeOwner.strip.isLoop() ? std::fmod (in, juce::jmax (0.01, tapeOwner.strip.lengthInches())) : in;
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain));
        g.drawText (juce::String (shownPlace, 1) + " in  " + juce::String (shownPlace / 15, 1) + " s", getWidth() - 150, 8, 136, 18, juce::Justification::right);

        // Head block, then the tape across it, then the spools over the tape.
        const auto l = reel (0), r = reel (1);
        const auto h = heads(); const float u = h.getWidth() / 7, y = h.getCentreY() - 0.38f * u;      // u: the unit the artwork was modelled in
        const double full = juce::jmax (1.0, tapeOwner.strip.lengthInches()), done = juce::jlimit (0.0, 1.0, in / full);
        const bool loop = tapeOwner.strip.isLoop(), fromLeft = studio.laced && number > 0, toRight = studio.laced && number < 2;
        const double onReel = juce::jmin (1.0, full / Studio::reelInches), leftFill = loop ? 0.12 : 0.15 + 0.75 * std::sqrt ((1 - done) * onReel), rightFill = loop ? 0.12 : 0.15 + 0.75 * std::sqrt (done * onReel);
        juce::Path path;
        path.startNewSubPath (fromLeft ? 3.0f : l.getCentreX() - packRadius (l, leftFill), fromLeft ? y : l.getCentreY()); path.lineTo (h.getCentreX() - 2.4f * u, y); path.lineTo (h.getCentreX() + 2.7f * u, y);
        const juce::Point<float> wound (toRight ? (float) getWidth() - 3 : r.getCentreX() + packRadius (r, rightFill), toRight ? y : r.getCentreY());
        if (hasStand()) drawStand (g);
        if (hasStand() && ! deck.standBroken)
        {
            const auto tight = stand();
            // Out round the far side of the stand's drum, and back: always taut.
            const auto c = tight.drum (armAngle (tight)); const float rim = hub * tight.unit; const juce::Point<float> from (h.getCentreX() + 2.7f * u, y);
            const float meets = touch (from, c, rim, 1), leaves = touch (wound, c, rim, -1);
            path.addCentredArc (c.x, c.y, rim, rim, 0, meets, leaves < meets ? leaves : leaves - juce::MathConstants<float>::twoPi);
        }
        path.lineTo (wound);
        g.setColour (colours::tapeDark); g.strokePath (path, juce::PathStrokeType (2.6f));
        const char* names[] = { "E", "R", "P" };
        for (int i = 0; i < 3; ++i)
        {
            const auto box = juce::Rectangle<float> (0.74f * u, 0.64f * u).withCentre ({ h.getCentreX() + (-1.35f + 1.15f * (float) i) * u, h.getCentreY() + 0.3f * u });
            const bool lit = i == 2 ? deck.speed != 0 : deck.record && (i == 1 || deck.erase);
            if (lit) { g.setColour (i == 2 ? colours::green : colours::red); g.fillRoundedRectangle (box, 2.5f); }
            g.setColour (lit ? colours::cream : colours::ink); g.setFont (juce::FontOptions (12.0f, juce::Font::bold)); g.drawText (names[i], box, juce::Justification::centred);
        }
        if (! fromLeft) drawReel (g, l, leftFill);
        if (! toRight) drawReel (g, r, rightFill);

        g.setColour (colours::cream); g.setFont (juce::FontOptions (11.0f));
        g.drawText ("in", meterIn.toNearestInt().translated (-20, 0).withWidth (18), juce::Justification::right);
        g.drawText ("out", meterOut.toNearestInt().translated (-26, 0).withWidth (24), juce::Justification::right);
        drawMeter (g, meterIn, deck.inputMeter, true); drawMeter (g, meterOut, deck.outputMeter, true);
    }

    void resized() override
    {
        auto r = getLocalBounds().reduced (12);
        r.removeFromTop (18);
        auto bottom = r.removeFromBottom (84);
        const int w = bottom.getWidth() / 4;
        for (auto* k : { &speed, &input, &level, &echo }) k->setBounds (bottom.removeFromLeft (w));
        auto row = r.removeFromBottom (24); r.removeFromBottom (2);
        erase.setBounds (row.removeFromLeft (row.getWidth() / 2)); hear.setBounds (row);
        row = r.removeFromBottom (26); r.removeFromBottom (4);
        nominal.setBounds (row.removeFromLeft (row.getWidth() / 2).reduced (1)); source.setBounds (row.reduced (1));
        row = r.removeFromBottom (30); r.removeFromBottom (4);
        const int b = row.getWidth() / 7;
        for (auto* c : { &toStart, &back, &reverse, &stop, &play, &on, &record }) c->setBounds (row.removeFromLeft (b).reduced (1));
        row = r.removeFromBottom (14); r.removeFromBottom (6);
        auto half = row.removeFromLeft (row.getWidth() / 2);
        meterIn = half.withTrimmedLeft (24).withTrimmedRight (6).toFloat(); meterOut = row.withTrimmedLeft (30).toFloat();
        hear.setVisible (! studio.inPlugin);           // nothing howls in a host
        reels = r.toFloat(); fixed = {};
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        choose();
        holding = -1; fiddling = false;
        if (hasStand() && stand().area.contains (e.position)) { takeStand(); return; }
        for (int i = 0; i < 2; ++i) if (reel (i).contains (e.position)) holding = i;
        if (holding < 0 || deck.record || driver().busy) { holding = -1; return; }
        lastAngle = reel (holding).getCentre().getAngleToPoint (e.position);
        driver().handTarget = driver().place.load();
        driver().transport = (int) Transport::hand;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (fiddling) { pullStand ((float) e.getDistanceFromDragStartX() / (0.3f * stand().arm)); return; }
        if (holding < 0) return;
        const float a = reel (holding).getCentre().getAngleToPoint (e.position);
        float turn = a - lastAngle;
        turn = std::remainder (turn, juce::MathConstants<float>::twoPi);
        lastAngle = a;
        driver().handTarget = driver().handTarget + turn * 3.0;
    }
    void mouseMove (const juce::MouseEvent& e) override { setTooltip (hasStand() && stand().area.contains (e.position) ? (deck.standBroken ? "Somebody has fiddled with it. Click to mend it." : "DO NOT FIDDLE WITH") : reelTip); }
    /** Where the loop stand is, or nothing without a loop. For tests too. */
    juce::Rectangle<float> standArea() const { return hasStand() ? stand().area : juce::Rectangle<float>(); }
    void mouseUp (const juce::MouseEvent&) override { if (fiddling) { letGoOfStand(); return; } if (holding >= 0) driver().transport = (int) Transport::stop; holding = -1; }

    // Fiddling: what the mouse does to the loop stand.
    void takeStand()
    {
        if (deck.standBroken) { studio.mendStand (number); tell ("Mended. Now leave it alone"); return; }
        if (! studio.canFiddle()) { tell ("Not now. Best of all, never"); return; }
        fiddling = true; furthest = 0;
    }
    void pullStand (float x)
    {
        furthest = juce::jmax (furthest, x);
        deck.standPull = juce::jlimit (0.0f, 1.0f, x);
        if (x < 1.7f && (deck.standWear < 4 || x < 0.8f)) return;            // too far, or once too often
        fiddling = false; studio.breakStand (number); tell ("Now look what you've done. Click the stand to mend it");
    }
    void letGoOfStand()
    {
        fiddling = false; deck.standPull = 0;
        if (furthest < 0.4f) return;
        ++deck.standWear; tell (deck.standWear < 3 ? "It says do not fiddle with" : "That spring won't stand much more");
    }

private:
    juce::String id (const char* what) const { return "machine" + juce::String (number + 1) + "." + what; }
    Deck& driver() { return studio.decks[studio.laced ? 0 : (size_t) number]; }
    void choose() { if (onSelect) onSelect(); }
    float reelSize() const { return juce::jmin (reels.getHeight() - 56, reels.getWidth() * 0.44f); }
    juce::Rectangle<float> reel (int i) const
    {
        const float d = juce::jmax (20.0f, reelSize());
        return juce::Rectangle<float> (d, d).withCentre ({ reels.getX() + reels.getWidth() * (i == 0 ? 0.25f : 0.75f), reels.getY() + 4 + d / 2 });
    }
    juce::Rectangle<float> heads() const { const float w = juce::jmin (196.0f, reels.getWidth() * 0.7f); return juce::Rectangle<float> (w, w * 2.4f / 7).withCentre ({ reels.getCentreX(), reels.getBottom() - 27 }); }

    // The loop stand, after the Workshop's own: a drum on a sprung arm, which keeps a loop taut, and a label.
    struct Stand
    {
        juce::Rectangle<float> area; juce::Point<float> pivot; float arm = 0, unit = 0, rest = 0;       // unit: as the artwork was modelled. rest: clockwise from straight down
        juce::Point<float> drum (float a) const { return pivot.translated (-arm * std::sin (a), arm * std::cos (a)); }
    };
    static constexpr float swing = 0.25f, disc = 2.2f, armHalf = 1.06f, hub = 0.97f;
    bool hasStand() const { return ! studio.laced && deck.strip.isLoop(); }
    Stand stand() const
    {
        // As large as there is room for between the heads, the reel and the edge, with room to swing.
        const auto h = heads(), r = reel (1); const float left = h.getCentreX() + 3.35f * h.getWidth() / 7, right = (float) getWidth() - 9, low = reels.getBottom() + 3; Stand s;
        for (float k = 13; ; k -= 0.25f)
        {
            const float across = right - left - (disc + armHalf) * k; s.unit = k; s.arm = 5.8f * k; s.rest = std::asin (juce::jlimit (0.0f, 0.6f, across / s.arm));
            s.pivot = { right - armHalf * k, low - disc * k - s.arm * std::cos (s.rest - swing) };
            if (k <= 5 || (across > 1.9f * k && s.pivot.getDistanceFrom (r.getCentre()) > r.getWidth() / 2 + armHalf * k + 4)) break;
        }
        const auto d = s.drum (s.rest); const float k = s.unit;
        s.area = juce::Rectangle<float> (2 * armHalf * k, 2 * armHalf * k).withCentre (s.pivot).getUnion (juce::Rectangle<float> (2 * disc * k, 2 * disc * k).withCentre (d)); return s;
    }
    /** Clockwise from straight down. */
    float armAngle (const Stand& s) const { return s.rest - swing * (deck.standBroken ? 1.15f : armShown); }
    void moveStand()
    {
        // The picture has a spring of its own, so that it moves with no sound running. It is the engine's, at 30 pictures a second.
        if (! hasStand()) { fiddling = false; armShown = armRate = 0; if (deck.standPull > 0) deck.standPull = 0; return; }
        const double w = 2 * juce::MathConstants<double>::pi * 2.2, dt = 1.0 / 240;
        if (deck.standBroken) armShown = armRate = 0;
        else if (fiddling) { armShown = deck.standPull; armRate = 0; }
        else for (int i = 0; i < 8; ++i) { armRate += (float) ((-w * w * armShown - 2 * 0.16 * w * armRate) * dt); armShown += (float) (armRate * dt); }
    }
    void tell (const char* what) { if (onMessage) onMessage (what); }
    /** The angle, clockwise from straight up, at which a straight tape from p touches a drum: on its right going round one way, or the other. */
    static float touch (juce::Point<float> p, juce::Point<float> c, float radius, int side)
    {
        const float far = juce::jmax (radius * 1.01f, c.getDistanceFrom (p));
        return c.getAngleToPoint (p) - (float) side * std::acos (radius / far);
    }
    void drawStand (juce::Graphics& g) const
    {
        const auto s = stand(); const float k = s.unit, a = armAngle (s);
        if (deck.standBroken)
        {
            // What is left of the spring sticks out from under the arm.
            juce::Path p; p.startNewSubPath (s.pivot); for (int i = 0; i < 6; ++i) p.lineTo (s.pivot.translated ((i % 2 ? 0.34f : -0.34f) * k, -(0.9f + 0.3f * (float) i) * k));
            g.setColour (juce::Colour (0xff2b2d2d)); g.strokePath (p, juce::PathStrokeType (0.16f * k + 0.6f)); g.setColour (juce::Colour (0xffd4d6d4)); g.strokePath (p, juce::PathStrokeType (0.1f * k));
        }
        art::drawTurned (g, art::arm(), 1, 0, a - 0.5f, s.pivot, 17 * k);

        // The label: two strips of yellow tape along the arm, the second under the first and starting nearer the drum.
        const juce::Graphics::ScopedSaveState saved (g);
        g.addTransform (juce::AffineTransform::rotation (a - juce::MathConstants<float>::halfPi).translated (s.drum (a)));       // x now runs from the drum to the pivot
        const auto strip = [&] (const char* words, float from, float to, float y, float tilt)
        {
            const juce::Graphics::ScopedSaveState one (g); const juce::Rectangle<float> r (from * k, y * k, (to - from) * k, 0.8f * k); g.addTransform (juce::AffineTransform::rotation (tilt, r.getCentreX(), r.getCentreY()));
            g.setColour (juce::Colours::black.withAlpha (0.4f)); g.fillRect (r.translated (0.3f, 0.7f)); g.setGradientFill ({ juce::Colour (0xfff2c21c), r.getTopLeft(), juce::Colour (0xffdda70c), r.getBottomRight(), false }); g.fillRect (r);
            const juce::Font font (juce::FontOptions ("Arial", 0.86f * k, juce::Font::bold)); juce::GlyphArrangement line; line.addLineOfText (font, words, 0, 0); juce::Path p; line.createPath (p);
            g.setColour (juce::Colour (0xff17130c)); g.fillPath (p, p.getTransformToScaleToFit (r.reduced (0.16f * k, 0.13f * k), false));
        };
        strip ("DO NOT", 2.75f, 5.1f, -0.74f, -0.012f); strip ("FIDDLE WITH", 2.2f, 6.3f, 0.06f, 0.008f);
    }

    /** The parts that never change, drawn once for each size of window. */
    void drawFixed (float scale)
    {
        fixedScale = scale; fixed = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * scale)), juce::jmax (1, juce::roundToInt ((float) getHeight() * scale)), true);
        juce::Graphics g (fixed); g.addTransform (juce::AffineTransform::scale (scale));
        const auto all = getLocalBounds().toFloat().reduced (3);
        juce::Path edge; edge.addRoundedRectangle (all, 6); g.reduceClipRegion (edge);
        art::panel (g, all, 6, colours::panel);
        const auto dark = all.withTop (meterIn.getY() - 5).withBottom ((float) record.getBottom() + 3);
        art::panel (g, dark, 0, juce::Colour (0xff717676));
        for (const auto& at : { all.getBottomLeft().translated (10, -10), all.getBottomRight().translated (-10, -10) }) art::draw (g, art::screw(), juce::Rectangle<float> (13, 13).withCentre (at));
        art::draw (g, art::heads(), heads());
    }
    static float packRadius (juce::Rectangle<float> r, double fill) { return r.getWidth() / 2 * (float) juce::jlimit (0.0, 0.94, fill + 0.15); }
    void drawReel (juce::Graphics& g, juce::Rectangle<float> r, double fill) const
    {
        const float p = packRadius (r, fill);
        art::draw (g, art::pack(), juce::Rectangle<float> (2 * p, 2 * p).withCentre (r.getCentre()));
        art::drawSpool (g, r.getCentre(), r.getWidth() / 2, angle);
    }

    Studio& studio; MidiMap& midi; const int number; Deck& deck;
    Knob speed, input, level, echo;
    juce::TextButton toStart, back, reverse, stop, play, on, record;
    juce::ComboBox nominal, source;
    std::array<juce::String, 3> shownPlugins;
    juce::ToggleButton erase, hear;
    juce::Rectangle<float> reels, meterIn, meterOut;
    juce::Image fixed; float fixedScale = 0;
    double angle = 0; float lastAngle = 0; int holding = -1;
    static constexpr const char* reelTip = "Drag the reels to rock the tape past the replay head.";
    bool fiddling = false; float armShown = 0, armRate = 0, furthest = 0;
};
