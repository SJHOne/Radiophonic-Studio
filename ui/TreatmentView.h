#pragma once
#include "SourceView.h"

/** The jackfield. Every output is along the top, every input along the bottom, and cords hang between them.
    Drag from one to the other, or click one and then the other. Lifting a cord out of an input unplugs it. */
class Jackfield : public juce::Component, public juce::TooltipClient
{
public:
    std::function<void (juce::String)> onMessage;
    static constexpr int firstRecord = sockets, firstTrack = sockets + 3, ends = firstTrack + EightTrack::tracks;          // the tape machines' record amplifiers follow the treatments' inputs

    explicit Jackfield (Studio& s) : studio (s) { setTitle ("Jackfield"); shown.fill (-1); }

    /** What is plugged into an input. */
    Source at (int socket) const { return socket >= firstRecord ? (Source) recorder (socket).source.load() : studio.treat.plugged (socket); }
    bool isAllowed (int socket, Source s) const { return socket < firstRecord || s != (socket >= firstTrack ? EightTrack::jack (socket - firstTrack) : (Source) ((int) Source::machine1 + socket - firstRecord)); }
    Deck& recorder (int socket) const { return socket >= firstTrack ? (Deck&) studio.eight.track[(size_t) (socket - firstTrack)] : studio.decks[(size_t) (socket - firstRecord)]; }
    void plug (int socket, Source s)
    {
        if (! isAllowed (socket, s)) { say (socket >= firstTrack ? "A track is silent while it records, so it cannot record itself. Copy it to another track." : "A machine cannot record its own replay directly: that would howl. Send it through a treatment or the mixer."); return; }
        if (socket >= firstRecord) { recorder (socket).source = (int) s; studio.changedSinceSave = true; }
        else studio.plug (socket, s);
        if (s != Source::none) say (Studio::jackName (s, studio.inPlugin) + " into " + nameOf (socket) + (studio.isLate (socket) ? ". This cord closes a loop, so its sound arrives " + lateness() + " late." : juce::String()));
        repaint();
    }
    static juce::String nameOf (int socket)
    {
        static const char* names[] = { "Filter 1", "Filter 2", "Octave filter", "Response", "Ring mod 1", "Ring mod 1 carrier", "Ring mod 2", "Ring mod 2 carrier", "Shaper", "Limiter" };
        if (socket >= firstTrack) return "8-track " + juce::String (socket - firstTrack + 1) + " record";
        if (socket >= firstRecord) return "Machine " + juce::String (socket - firstRecord + 1) + " record";
        if (socket == intoStabiliser) return "PA stabiliser";
        if (socket >= intoGroup1) return "Group " + juce::String (socket - intoGroup1 + 1) + " return";
        if (socket >= intoMixer) return "Mixer " + juce::String (socket - intoMixer + 1);
        if (socket >= intoPalace) return "Crystal Palace " + juce::String (socket - intoPalace + 1);
        return names[socket];
    }
    juce::Point<float> outputAt (Source s) const { for (auto& h : holes) if (h.out && h.index == (int) s) return h.place; return {}; }
    juce::Point<float> inputAt (int socket) const { for (auto& h : holes) if (! h.out && h.index == socket) return h.place; return {}; }

    void refresh() { std::array<int, ends> now; for (int i = 0; i < ends; ++i) now[(size_t) i] = (int) at (i); if (now != shown) { shown = now; repaint(); } }

    void paint (juce::Graphics& g) override
    {
        const auto all = getLocalBounds().toFloat();
        art::panel (g, all, 6, juce::Colour (0xff2e302d));
        for (auto& r : rows)
        {
            art::panel (g, r.area.toFloat(), 3, r.out ? juce::Colour (0xff474a46) : juce::Colour (0xff3b4240));
            g.setColour (colours::cream.withAlpha (0.65f)); g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (r.name, r.area.withHeight (12).reduced (5, 0), juce::Justification::centredLeft);
        }
        for (auto& h : holes)
        {
            art::draw (g, art::jack(), juce::Rectangle<float> (2.6f * ring, 2.6f * ring).withCentre (h.place));
            const bool over = &h == hover, offer = held.active && h.out != held.out;
            if (over || offer) { g.setColour (colours::amber.withAlpha (over ? 1.0f : 0.45f)); g.drawEllipse (juce::Rectangle<float> (2 * ring + 4, 2 * ring + 4).withCentre (h.place), 1.8f); }
        }
        for (int i = 0; i < ends; ++i) if (const auto s = at (i); s != Source::none) if (const auto a = outputAt (s); a != juce::Point<float>())
        {
            // Pointing at a jack picks its own cords out of the tangle.
            const bool dim = hover != nullptr && ! held.active && (hover->out ? hover->index != (int) s : hover->index != i);
            drawCord (g, a, inputAt (i), colourOf (s).withMultipliedAlpha (dim ? 0.25f : 1.0f), i < sockets && studio.isLate (i));
        }
        for (auto& h : holes)                              // over the cords, to stay readable
        {
            const bool used = h.out ? std::any_of (shown.begin(), shown.end(), [&] (int s) { return s == h.index; }) : at (h.index) != Source::none;
            g.setFont (juce::FontOptions (10.5f));
            g.setColour (juce::Colours::black.withAlpha (0.7f)); for (int d : { -1, 1 }) { g.drawFittedText (h.label, h.text.translated (d, 0), juce::Justification::centred, 2, 0.7f); g.drawFittedText (h.label, h.text.translated (0, d), juce::Justification::centred, 2, 0.7f); }
            g.setColour (colours::cream.withAlpha (used || &h == hover ? 1.0f : 0.8f)); g.drawFittedText (h.label, h.text, juce::Justification::centred, 2, 0.7f);
        }
        if (held.active) { const auto a = held.out ? outputAt ((Source) held.index) : inputAt (held.index); drawCord (g, a, mouse, held.out ? colourOf ((Source) held.index) : colours::cream, false); }
    }
    void resized() override
    {
        holes.clear(); rows.clear(); hover = nullptr;
        auto r = getLocalBounds().reduced (6, 5); const int gap = juce::jmax (4, r.getHeight() / 9), h = (r.getHeight() - gap) / 5;
        ring = juce::jlimit (5.0f, 8.0f, (float) h * 0.15f);
        std::vector<int> sound, treated, single, in, record, palace, desk, back, tracks, onTracks;
        for (int i = (int) Source::input1; i <= (int) Source::allSources; ++i) if (! (studio.inPlugin && i >= (int) Source::plugin1 && i <= (int) Source::plugin3)) sound.push_back (i);
        for (int i = (int) Source::filter1; i <= (int) Source::mixer; ++i) treated.push_back (i);
        treated.push_back ((int) Source::stabiliser);
        for (int i = (int) Source::oscillator1; i <= (int) Source::oscillator12; ++i) single.push_back (i);
        for (int i = 0; i < intoPalace; ++i) in.push_back (i);
        for (int i = intoMixer; i < intoGroup1; ++i) in.push_back (i);
        in.push_back (intoStabiliser);
        for (int i = intoGroup1; i < intoStabiliser; ++i) back.push_back (i);
        for (int i = (int) Source::group1; i <= (int) Source::console; ++i) desk.push_back (i);
        for (int t = 0; t < EightTrack::tracks; ++t) { tracks.push_back ((int) EightTrack::jack (t)); onTracks.push_back (firstTrack + t); }
        for (int i = firstRecord; i < firstTrack; ++i) record.push_back (i);
        for (int i = intoPalace; i < intoMixer; ++i) palace.push_back (i);
        const auto line = [this] (juce::Rectangle<int> a, juce::String name, bool out, const std::vector<int>& what)
        {
            rows.push_back ({ a.reduced (1), std::move (name), out }); const float w = (float) a.getWidth() / (float) what.size();
            for (size_t i = 0; i < what.size(); ++i)
            {
                const float x = (float) a.getX() + w * ((float) i + 0.5f);
                holes.push_back ({ out, what[i], { x, (float) a.getY() + 14 + ring }, juce::Rectangle<float> (w - 2, (float) a.getBottom() - (float) a.getY() - 17 - 2 * ring).withCentre ({ x, 0 }).withY ((float) a.getY() + 15 + 2 * ring).toNearestInt(), labelOf (out, what[i]) });
            }
        };
        line (r.removeFromTop (h), "SOUNDS OUT", true, sound);
        auto b = r.removeFromTop (h); line (b.removeFromLeft (b.getWidth() * 11 / 17), "TREATMENTS OUT", true, treated); line (b, "CONSOLE OUT", true, desk);
        auto o = r.removeFromTop (h); line (o.removeFromLeft (o.getWidth() * 12 / 20), "OSCILLATORS OUT, ONE BY ONE", true, single); line (o, "EIGHT-TRACK OUT", true, tracks);
        r.removeFromTop (gap);
        auto c = r.removeFromTop (h); const int each = c.getWidth() / 21; line (c.removeFromLeft (each * 15), "INTO TREATMENTS", false, in); line (c.removeFromLeft (each * 3), "BACK INTO GROUPS", false, back); line (c, "INTO TAPE", false, record);
        line (r.removeFromLeft (r.getWidth() * 16 / 24), "INTO THE CRYSTAL PALACE  (an empty one carries on the sound before it)", false, palace); line (r, "INTO THE EIGHT-TRACK", false, onTracks);
    }

    void mouseMove (const juce::MouseEvent& e) override { mouse = e.position; const auto* h = holeAt (mouse); if (h != hover || held.active) { hover = h; repaint(); } }
    void mouseExit (const juce::MouseEvent&) override { hover = nullptr; repaint(); }
    void mouseDown (const juce::MouseEvent& e) override
    {
        mouse = e.position; const auto* h = holeAt (mouse);
        if (e.mods.isPopupMenu()) { held = {}; if (h != nullptr) menu (*h); repaint(); return; }
        if (held.active) { finish (h); return; }                                // the second click
        if (h == nullptr) return;
        if (! h->out && at (h->index) != Source::none) { const auto s = at (h->index); plug (h->index, Source::none); held = { true, true, (int) s, true }; }        // lift the cord out
        else held = { true, h->out, h->index, false };
        repaint();
    }
    void mouseDrag (const juce::MouseEvent& e) override { mouse = e.position; hover = holeAt (mouse); repaint(); }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (! held.active) return;
        const auto* h = holeAt (e.position);
        if (e.getDistanceFromDragStart() < 6 && h != nullptr) { if (held.lifted) { say ("Unplugged " + nameOf (h->index)); held = {}; repaint(); } return; }     // a click: wait for the other end
        finish (h);
    }
    juce::String getTooltip() override
    {
        const auto* h = holeAt (getMouseXYRelative().toFloat());
        if (h == nullptr) return {};
        if (h->out) return Studio::jackName ((Source) h->index, studio.inPlugin) + (h->index >= (int) Source::oscillator1 && h->index <= (int) Source::oscillator12 ? ", at half level. Sounds here even when it is only keyed." : ".") + " Drag to an input below, or click both ends.";
        const auto s = at (h->index);
        return nameOf (h->index) + ": " + (s == Source::none ? juce::String ("nothing plugged in") : Studio::jackName (s, studio.inPlugin)) + (h->index < sockets && studio.isLate (h->index) ? ". Closes a loop: " + lateness() + " late." : ". ") + (h->index >= intoGroup1 && h->index < intoStabiliser ? " Empty, the group goes straight to its fader; plugged, the fader gets this instead." : "") + " Right-click for a list.";
    }

private:
    struct Hole { bool out; int index; juce::Point<float> place; juce::Rectangle<int> text; juce::String label; };
    struct Row { juce::Rectangle<int> area; juce::String name; bool out; };
    struct Held { bool active = false, out = false; int index = 0; bool lifted = false; };

    juce::String lateness() const { return juce::String (64000 / studio.sampleRate(), 1) + " ms"; }
    void say (const juce::String& t) { if (onMessage) onMessage (t); }
    juce::String labelOf (bool out, int i) const
    {
        if (out && i >= (int) Source::track1 && i <= (int) Source::track8) return juce::String (i - (int) Source::track1 + 1);
        if (out) return i >= (int) Source::oscillator1 && i <= (int) Source::oscillator12 ? juce::String (i - (int) Source::oscillator1 + 1) : Studio::jackName ((Source) i, studio.inPlugin);
        if (i >= firstTrack) return juce::String (i - firstTrack + 1);
        if (i >= firstRecord) return "Rec " + juce::String (i - firstRecord + 1);
        if (i >= intoPalace && i < intoMixer) return juce::String (i - intoPalace + 1);
        if (i == intoStabiliser) return nameOf (i);
        if (i >= intoGroup1) return "Group " + juce::String (i - intoGroup1 + 1);
        return i == intoCarrier1 ? "Carrier 1" : i == intoCarrier2 ? "Carrier 2" : i == intoBands ? "Octave filter" : nameOf (i);
    }
    static juce::Colour colourOf (Source s)
    {
        const juce::uint32 c[] = { 0xffc8473a, 0xff4f86b8, 0xffd9a531, 0xff5f9e58, 0xffc97fa8, 0xff8a72b5, 0xffd97b33, 0xff5fb0a8, 0xffa8a39a, 0xff9b5b3c };
        return juce::Colour (c[(size_t) s % 10]);
    }
    static void drawCord (juce::Graphics& g, juce::Point<float> a, juce::Point<float> b, juce::Colour c, bool late)
    {
        const float sag = 14 + 0.10f * std::abs (b.x - a.x); juce::Path p; p.startNewSubPath (a); p.cubicTo (a.x, a.y + 0.35f * std::abs (b.y - a.y) + sag, b.x, b.y - 0.2f * std::abs (b.y - a.y) + sag, b.x, b.y);
        const juce::PathStrokeType wide (4.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded), thin (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (juce::Colours::black.withAlpha (0.35f * c.getFloatAlpha())); g.strokePath (p, wide); g.setColour (c.withMultipliedAlpha (0.9f)); g.strokePath (p, thin);
        for (auto e : { a, b }) { g.setColour (c.darker (0.3f)); g.fillEllipse (juce::Rectangle<float> (9, 9).withCentre (e)); }
        if (late)
        {
            const auto m = p.getPointAlongPath (p.getLength() * 0.5f); const auto tag = juce::Rectangle<float> (30, 13).withCentre (m);
            g.setColour (colours::amber); g.fillRoundedRectangle (tag, 3); g.setColour (colours::ink); g.setFont (juce::FontOptions (10.0f, juce::Font::bold)); g.drawText ("LOOP", tag, juce::Justification::centred);
        }
    }
    const Hole* holeAt (juce::Point<float> p) const
    {
        const Hole* best = nullptr; float near = ring + 9;
        for (auto& h : holes) { const float d = h.place.getDistanceFrom (p); if (d < near || h.text.toFloat().contains (p)) { best = &h; near = juce::jmin (near, d); } }
        return best;
    }
    void finish (const Hole* h)
    {
        const auto was = held; held = {};
        if (h != nullptr && h->out != was.out) plug (was.out ? h->index : was.index, (Source) (was.out ? was.index : h->index));
        else if (was.lifted) say ("Unplugged");
        else if (h != nullptr) say (was.out ? "Both of those are outputs. Choose one of the inputs below." : "Both of those are inputs. Choose one of the outputs above.");
        repaint();
    }
    void menu (const Hole& h)
    {
        juce::PopupMenu p; const juce::Component::SafePointer<Jackfield> safe (this);
        if (h.out)
        {
            const auto s = (Source) h.index; p.addSectionHeader (Studio::jackName (s, studio.inPlugin) + " into");
            for (int i = 0; i < ends; ++i) p.addItem (nameOf (i), isAllowed (i, s), at (i) == s, [safe, i, s] { if (safe != nullptr) safe->plug (i, safe->at (i) == s ? Source::none : s); });
        }
        else
        {
            const int i = h.index; p.addSectionHeader (nameOf (i) + " from");
            for (int k = 0; k < jacks; ++k) if (k == 0 || outputAt ((Source) k) != juce::Point<float>()) p.addItem (Studio::jackName ((Source) k, studio.inPlugin), isAllowed (i, (Source) k), at (i) == (Source) k, [safe, i, k] { if (safe != nullptr) safe->plug (i, (Source) k); });
        }
        p.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (this).withMousePosition());
    }

    Studio& studio; std::vector<Hole> holes; std::vector<Row> rows; const Hole* hover = nullptr; Held held; juce::Point<float> mouse; float ring = 7;
    std::array<int, ends> shown;
};

/** The Crystal Palace seen from the end: sixteen fixed plates in a clear box, and the pickup going round. */
class Rotor : public juce::Component, public juce::SettableTooltipClient
{
public:
    explicit Rotor (Studio& s) : studio (s) { setTooltip ("The sixteen input plates, with the pickup going round. Lit plates have a cord of their own."); }
    void refresh() { const double a = studio.palaceAngle; if (a != angle) { angle = a; repaint(); } }
    void paint (juce::Graphics& g) override
    {
        const auto box = getLocalBounds().toFloat().withSizeKeepingCentre ((float) juce::jmin (getWidth(), getHeight()), (float) juce::jmin (getWidth(), getHeight())).reduced (2);
        g.setColour (juce::Colours::white.withAlpha (0.25f)); g.fillRoundedRectangle (box, 5); g.setColour (juce::Colours::white.withAlpha (0.7f)); g.drawRoundedRectangle (box, 5, 1.2f);
        const auto c = box.getCentre(); const float r = box.getWidth() * 0.43f, turn = juce::MathConstants<float>::twoPi;
        for (int i = 0; i < 16; ++i)
        {
            juce::Path p; const float a = turn * (float) i / 16; p.addCentredArc (c.x, c.y, r, r, 0, a - turn / 40, a + turn / 40, true);
            g.setColour (studio.treat.plugged (intoPalace + i) != Source::none ? colours::amber : colours::faint); g.strokePath (p, juce::PathStrokeType (5.0f));
        }
        const float a = turn * (float) angle, half = turn / 32 * studio.treat.vane;
        juce::Path v; v.addPieSegment (juce::Rectangle<float> (1.7f * r, 1.7f * r).withCentre (c), a - half, a + half, 0.15f); g.setColour (juce::Colour (0xffc58a3d)); g.fillPath (v);
        g.setColour (colours::ink); g.fillEllipse (juce::Rectangle<float> (0.3f * r, 0.3f * r).withCentre (c));
    }
private:
    Studio& studio; double angle = -1;
};

/** The third page: jackfield above, treatments below. */
class TreatmentView : public juce::Component
{
public:
    std::function<void (juce::String)> onMessage;

    TreatmentView (Studio& s, MidiMap& m) : studio (s), field (s), machines (s), rotor (s),
        narrow (s, "bands.narrow", { "OCTAVE", "THIRD" }, "Width of each band: an octave, or a third of one", true),
        reverse (s, "palace.reverse", { "FORWARD", "REVERSE" }, "Which way the rotor turns", true),
        motor (s, "palace.run", { "MOTOR OFF", "MOTOR ON" }, "Stop the motor and the rotor runs down, resting on whichever input it reaches", true),
        hear (s, "treat.hearInputs", { "MICS MUTED", "MICS HEARD" }, "Treated inputs are kept off the loudspeakers, as a microphone may howl. They still go to tape. Use headphones before switching this on.", true),
        monitor (s, m, "treat.monitor", {}, 0.8, percent), untreated (s, m, "treat.untreated", {}, 0, percent)
    {
        const auto dial = [&] (int box, const char* id, const char* name, double reset, std::function<juce::String (double)> text = percent) { auto* k = knobs.add (new Knob (s, m, id, name, reset, std::move (text))); inBox.add (box); addAndMakeVisible (k); return k; };
        const auto stepped = [&] (int box, const char* id, const char* name) { const auto c = s.controls.at (id); auto* k = dial (box, id, name, 0, [c] (double v) { return c.show ((float) v); }); k->snapTo (1); k->slider.setMouseDragSensitivity (160); };
        const auto shows = [&] (int box, const char* id, const char* name, double reset) { const auto c = s.controls.at (id); return dial (box, id, name, reset, [c] (double v) { return c.show ((float) v); }); };
        const double thirty = std::log (30.0) / std::log (5000.0);
        stepped (0, "filter1.high", "High-pass"); stepped (0, "filter1.low", "Low-pass"); stepped (1, "filter2.high", "High-pass"); stepped (1, "filter2.low", "Low-pass");
        shows (2, "response.pitch", "Frequency", 0.6); shows (2, "response.gain", "Lift", 0);
        for (int i = 0; i < 2; ++i)
        {
            const auto id = [i] (const char* x) { return "ring" + juce::String (i + 1) + "." + x; };
            shows (3 + i, id ("pitch").toRawUTF8(), "Oscillator", thirty)->slider.setTooltip ("The ring modulator's own carrier, used when nothing is plugged into its carrier jack. 30 c/s makes a Dalek.");
            dial (3 + i, id ("diodes").toRawUTF8(), "Diodes", 0.6)->slider.setTooltip ("0% multiplies perfectly. 100% behaves like real diodes, with their gritty distortion."); dial (3 + i, id ("level").toRawUTF8(), "Output", 1);
        }
        const char* bands[] = { "63", "125", "250", "500", "1k", "2k", "4k", "8k" };
        for (int i = 0; i < 8; ++i) dial (5, ("band" + juce::String (i + 1)).toRawUTF8(), bands[i], 1);
        shows (6, "shaper.drive", "Drive", 30); dial (6, "shaper.level", "Output", 0.3); shows (7, "limiter.gain", "Gain", 12); shows (7, "limiter.recovery", "Recover", 0.4)->centreOn (0.4);
        for (int i = 0; i < 4; ++i) dial (8, ("mixer" + juce::String (i + 1)).toRawUTF8(), (juce::String (i + 1)).toRawUTF8(), 1);
        speed = dial (9, "palace.speed", "Speed", std::log (25.0) / std::log (1000.0), [] (double v) { return juce::String (TreatmentControls::turns ((float) v), 2) + "/s"; }); speed->slider.setTooltip ("Turns a second");
        dial (9, "palace.beats", "Lock", 0, [] (double v) { const int b = TreatmentControls::beatsFor ((float) v); return b == 0 ? juce::String ("free") : juce::String (b) + (b == 1 ? " beat" : " beats"); })->snapTo (1); knobs.getLast()->slider.setMouseDragSensitivity (160);
        knobs.getLast()->slider.setTooltip ("Beats for one turn, at the song's tempo (in the app, the tempo on the tape bench). Free: use the speed knob.");
        shows (9, "palace.inertia", "Inertia", 1)->centreOn (1.5); dial (9, "palace.vane", "Vane", 1)->slider.setTooltip ("Width of the pickup. Wide ones blend neighbouring inputs."); dial (9, "palace.gap", "Gap", 0.1)->slider.setTooltip ("Silence between one input and the next");
        dial (9, "palace.tremolo", "Tremolo", 0); shows (9, "palace.vibrato", "Vibrato", 0); dial (9, "palace.level", "Output", 1);
        shows (10, "stabiliser.shift", "Shift", std::cbrt (5.0 / 2000))->slider.setTooltip ("Moves every frequency up or down by the same amount. 5 c/s stops a public address system howling, which was its proper job. In a loop of tape, the sound climbs or falls at every pass.");
        shows (10, "stabiliser.fine", "Fine", 0)->slider.setTooltip ("Added to Shift. With Shift at nothing and Direct at 100%, a fraction of a cycle makes slow phasing.");
        dial (10, "stabiliser.direct", "Direct", 0)->slider.setTooltip ("Mixes in the sound that has not been moved. At 100% the two are equal, for phasing.");
        dial (10, "stabiliser.trim", "Trim", 0)->slider.setTooltip ("DO NOT FIDDLE WITH. Out of balance, the other sideband gets through and the carrier whistles."); dial (10, "stabiliser.level", "Output", 1);

        for (auto* c : std::initializer_list<juce::Component*> { &field, &machines, &rotor, &narrow, &reverse, &motor, &hear, &monitor, &untreated, &patches, &undo }) addAndMakeVisible (c);
        hear.setVisible (! s.inPlugin);
        monitor.bare(); untreated.bare(); monitor.onDark(); untreated.onDark(); monitor.slider.setTooltip ("How loudly the treatments are heard. Does not change what is recorded.");
        untreated.slider.setTooltip ("A sound plugged into a treatment is no longer heard directly. Turn this up to hear the original as well.");
        for (auto* b : { &patches, &undo }) b->setWantsKeyboardFocus (false);
        patches.setButtonText ("SET-UPS"); patches.setTooltip ("Ready-made ways to plug things together"); patches.onClick = [this] { menu(); };
        undo.setButtonText ("CORDS BACK"); undo.setTooltip ("Put the cords back as they were before the last change. Press again to swap once more. Knobs are not touched."); undo.onClick = [this] { studio.swapCords(); field.refresh(); };
        field.onMessage = [this] (juce::String t) { say (t); };
        machines.onReady = [this] (int i) { if (studio.decks[(size_t) i].source != 0) return true; say ("Nothing is plugged into Rec " + juce::String (i + 1) + " yet"); return false; };
    }
    void apply (Studio::Patch p)
    {
        studio.patch (p); field.refresh(); refresh();
        const char* help[] = { "All the treatments' cords are out", "Speak into input 1 and press REC on a machine set to the Limiter. To hear it as you speak, put on headphones and press MICS MUTED.",
                               "The twelve oscillators go round the Crystal Palace. Tune them on the sound sources' page.", "White noise through two narrow bands. Raise and lower the other bands to change its colour.",
                               "For repeats that change each time: plug the Mixer into Rec 1 and record. Mixer 2 sets how much comes round again.",
                               "To hear it climb: plug the Mixer into Rec 1, press REC and play a note. Shift sets how fast, Mixer 2 how long it lasts." };
        say (studio.inPlugin && p == Studio::dalek ? juce::String ("The track goes through a ring modulator at 30 c/s, then the limiter") : juce::String (help[(int) p]));
    }
    void refresh()
    {
        field.refresh(); machines.refresh(); rotor.refresh();
        for (auto* k : knobs) k->refresh();
        for (auto* w : { &narrow, &reverse, &motor, &hear }) w->refresh();
        monitor.refresh(); untreated.refresh();
        const bool free = TreatmentControls::beatsFor (studio.treat.beats) == 0; if (speed->slider.isEnabled() != free) speed->slider.setEnabled (free);
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::bench); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4);
        const char* names[] = { "FILTER 1", "FILTER 2", "RESPONSE", "RING MOD 1", "RING MOD 2", "OCTAVE FILTER", "SHAPER", "LIMITER", "MIXER", "CRYSTAL PALACE", "PA STABILISER" };
        for (int i = 0; i < 11; ++i)
        {
            art::panel (g, box[i].toFloat(), 5, i == 5 ? colours::jason : i == 9 ? juce::Colour (0xffb4c1bf) : colours::panel);
            g.setColour (colours::ink); g.setFont (juce::FontOptions (11.5f, juce::Font::bold)); g.drawText (names[i], box[i].getX() + 7, box[i].getY() + 4, 110, 13, juce::Justification::left);
        }
        {
            // The warning somebody stuck on it.
            const auto tag = juce::Rectangle<float> (118, 14).withPosition ((float) box[10].getRight() - 126, (float) box[10].getY() + 3.5f); juce::Graphics::ScopedSaveState keep (g);
            g.addTransform (juce::AffineTransform::rotation (-0.02f, tag.getCentreX(), tag.getCentreY())); g.setColour (juce::Colours::black.withAlpha (0.25f)); g.fillRect (tag.translated (0.8f, 1.2f)); g.setColour (colours::cream); g.fillRect (tag);
            g.setColour (colours::red); g.setFont (juce::FontOptions (10.5f, juce::Font::bold)); g.drawFittedText ("DO NOT FIDDLE WITH", tag.toNearestInt(), juce::Justification::centred, 1, 0.8f);
        }
        g.setColour (colours::cream); g.setFont (juce::FontOptions (12.0f));
        g.drawText ("Monitor", monitor.getRight() + 2, monitor.getY(), 48, monitor.getHeight(), juce::Justification::centredLeft); g.drawText ("Untreated", untreated.getRight() + 2, untreated.getY(), 58, untreated.getHeight(), juce::Justification::centredLeft);
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (4);
        auto strip = r.removeFromBottom (32); r.removeFromBottom (2);
        auto right = strip.removeFromRight (178); machines.setBounds (strip);
        monitor.setBounds (right.removeFromLeft (30).withSizeKeepingCentre (30, 30)); right.removeFromLeft (52); untreated.setBounds (right.removeFromLeft (30).withSizeKeepingCentre (30, 30));
        const int h = juce::jlimit (92, 124, r.getHeight() * 16 / 100);
        auto low = r.removeFromBottom (h), mid = r.removeFromBottom (h), high = r.removeFromBottom (h);
        auto tools = r.removeFromTop (24); patches.setBounds (tools.removeFromLeft (86).reduced (1)); undo.setBounds (tools.removeFromLeft (100).reduced (1)); hear.setBounds (tools.removeFromRight (100).reduced (1));
        field.setBounds (r.reduced (2));
        const auto share = [this] (juce::Rectangle<int> row, std::initializer_list<std::pair<int, int>> parts) { int all = 0; for (auto& p : parts) all += p.second; const int x = row.getX(), w = row.getWidth(); int at = 0; for (auto& p : parts) { box[p.first] = juce::Rectangle<int>::leftTopRightBottom (x + w * at / all, row.getY(), x + w * (at + p.second) / all, row.getBottom()).reduced (2); at += p.second; } };
        share (high, { { 0, 2 }, { 1, 2 }, { 2, 2 }, { 3, 3 }, { 4, 3 } }); share (mid, { { 5, 8 }, { 6, 2 }, { 7, 2 }, { 8, 4 } }); share (low, { { 9, 11 }, { 10, 5 } });
        for (int i = 0; i < 11; ++i)
        {
            auto b = box[i].reduced (4, 3); b.removeFromTop (i == 9 ? 0 : 15);
            if (i == 5) narrow.setBounds (box[i].getRight() - 66, box[i].getY() + 3, 62, 17);
            if (i == 9)
            {
                auto left = b.removeFromLeft (108); left.removeFromTop (18); reverse.setBounds (left.removeFromTop (24).reduced (2)); motor.setBounds (left.removeFromTop (24).reduced (2));
                rotor.setBounds (b.removeFromLeft (b.getHeight()));
                b.removeFromLeft (4);
            }
            int n = 0, k = 0; for (int x : inBox) n += x == i;
            for (int j = 0; j < knobs.size(); ++j) if (inBox[j] == i) { knobs[j]->setBounds (juce::Rectangle<int>::leftTopRightBottom (b.getX() + b.getWidth() * k / n, b.getY(), b.getX() + b.getWidth() * (k + 1) / n, b.getBottom())); ++k; }
        }
    }
    Studio& studio; Jackfield field; MachineStrip machines;

private:
    void say (const juce::String& t) { if (onMessage) onMessage (t); }
    void menu()
    {
        juce::PopupMenu p; const juce::Component::SafePointer<TreatmentView> safe (this);
        const std::pair<const char*, Studio::Patch> list[] = { { "Dalek voice", Studio::dalek }, { "Oscillators round the Crystal Palace", Studio::bankThroughPalace }, { "Two bands of noise", Studio::noiseBands }, { "Tape repeats through a filter", Studio::tapeLoop }, { "Tape repeats that climb", Studio::spiral }, { "Take every cord out", Studio::unplugged } };
        for (auto& [name, which] : list) { if (which == Studio::unplugged) p.addSeparator(); p.addItem (name, [safe, w = which] { if (safe != nullptr) safe->apply (w); }); }
        p.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&patches));
    }
    Rotor rotor; Switch narrow, reverse, motor, hear; Knob monitor, untreated; Knob* speed = nullptr;
    juce::OwnedArray<Knob> knobs; juce::Array<int> inBox; juce::TextButton patches, undo; juce::Rectangle<int> box[11];
};
