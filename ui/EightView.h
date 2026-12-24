#pragma once
#include "SourceView.h"

/** The one-inch tape with its eight tracks, passing a single line of heads. */
class EightLanes : public juce::Component, public juce::SettableTooltipClient
{
public:
    std::function<void (int)> onChoose;
    int chosen = 7;
    double pixelsPerInch = 7;
    static constexpr int rulerHeight = 30;

    explicit EightLanes (Studio& s) : studio (s), eight (s.eight)
    {
        setTooltip ("Drag the tape to rock it past the heads. Drag the A and B flags to move the marks. Mouse wheel zooms.");
        for (auto& l : lane) { l.peak.assign ((size_t) (blocks * perBlock), 0.0f); l.stale.assign ((size_t) blocks, false); }
    }
    juce::Rectangle<int> laneAt (int t) const { const int h = getHeight() - rulerHeight; return juce::Rectangle<int>::leftTopRightBottom (0, rulerHeight + h * t / 8, getWidth(), rulerHeight + h * (t + 1) / 8); }

    void refresh()
    {
        bool changed = false;
        for (size_t t = 0; t < lane.size(); ++t) changed = follow (lane[t], eight.track[t]) || changed;
        const auto until = juce::Time::getMillisecondCounterHiRes() + 5;       // a long tape is drawn bit by bit, what can be seen first
        const auto here = (int) (inchesAt (0) * tape::density / tape::pageSize), there = (int) (inchesAt ((float) getWidth()) * tape::density / tape::pageSize) + 1;
        for (auto& l : lane) changed = measure (l, juce::jmax (0, here), juce::jmin (blocks, there), until) || changed;
        for (auto& l : lane) if (l.waiting > 0) measure (l, 0, blocks, until);
        int lit = chosen; for (auto& d : eight.track) lit = lit * 4 + (d.record ? 2 : 0) + (d.busy ? 1 : 0);
        const auto now = std::make_tuple (eight.reel.place.load(), eight.reel.markA, eight.reel.markB, pixelsPerInch, lit);
        if (changed || now != last) { last = now; repaint(); }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& r = eight.reel; const float w = (float) getWidth(), cx = w / 2, top = (float) rulerHeight, bottom = (float) getHeight(); const double place = r.place;
        g.setColour (juce::Colour (0xff8f938c)); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4);
        const float x0 = juce::jmax (0.0f, xOf (0)), x1 = juce::jmin (w, xOf (EightTrack::inches));
        if (x1 > x0) { g.setColour (colours::tapeBrown); g.fillRect (x0, top, x1 - x0, bottom - top); }
        const double a = juce::jmin (r.markA, r.markB), b = juce::jmax (r.markA, r.markB);
        if (const float l = juce::jmax (0.0f, xOf (a)), e = juce::jmin (w, xOf (b)); e > l) { g.setColour (colours::amber.withAlpha (0.20f)); g.fillRect (l, top, e - l, bottom - top); }

        for (int t = 0; t < 8; ++t)
        {
            const auto area = laneAt (t).toFloat(); const auto& d = eight.track[(size_t) t]; const auto& peak = lane[(size_t) t].peak;
            if (t == chosen) { g.setColour (colours::amber.withAlpha (0.13f)); g.fillRect (area); }
            g.setColour (juce::Colours::black.withAlpha (0.35f)); g.fillRect (area.withHeight (1));
            g.setColour (d.busy ? juce::Colour (0xfff0b0a4) : colours::cream.withAlpha (0.85f));
            const float mid = area.getCentreY(), h = area.getHeight() * 0.44f; const double perPixel = tape::density / pixelsPerInch / binSize;
            for (int x = juce::jmax (0, (int) x0); x < (int) x1; ++x)
            {
                const double from = inchesAt ((float) x) * tape::density / binSize; float hi = 0;
                for (auto k = juce::jmax ((int64_t) 0, (int64_t) from); k <= (int64_t) (from + juce::jmax (0.0, perPixel - 1)) && k < (int64_t) peak.size(); ++k) hi = juce::jmax (hi, peak[(size_t) k]);
                hi = juce::jmin (1.0f, hi) * h; if (hi > 0.4f) g.fillRect ((float) x, mid - hi, 1.0f, 2 * hi);
            }
            if (d.strip.usedLength() == 0 && ! d.busy) { g.setColour (colours::cream.withAlpha (0.35f)); g.setFont (juce::FontOptions (12.0f)); g.drawText ("blank", area.withTrimmedRight (10), juce::Justification::centredRight); }
            const auto head = juce::Rectangle<float> (12, area.getHeight() - 10).withCentre ({ cx, mid });
            g.setColour (d.busy ? colours::red : d.record ? colours::amber : r.speed != 0 ? colours::green : colours::steel); g.fillRoundedRectangle (head, 3);
            if (studio.eight.hasEraseHead (t)) { g.setColour (d.busy ? colours::red : colours::faint); g.fillRoundedRectangle (juce::Rectangle<float> (5, head.getHeight()).withCentre ({ xOf (place + 1.5), mid }), 2); }
        }
        g.setColour (colours::ink); g.fillRect (cx - 0.5f, top, 1.0f, bottom - top);

        g.setFont (juce::FontOptions (11.0f)); const double unit = pixelsPerInch > 25 ? 5 : pixelsPerInch > 9 ? 10 : pixelsPerInch > 4 ? 15 : pixelsPerInch > 1.5 ? 60 : 150;
        for (auto n = (int64_t) std::ceil (juce::jmax (0.0, inchesAt (0)) / unit * 5); (double) n * unit / 5 <= juce::jmin (EightTrack::inches, inchesAt (w)); ++n)
        {
            const float x = xOf ((double) n * unit / 5); const bool big = n % 5 == 0; g.setColour (colours::ink); g.fillRect (x, top - (big ? 8.0f : 4.0f), 1.0f, big ? 8.0f : 4.0f);
            if (big) g.drawText (juce::String (juce::roundToInt ((double) n * unit / 5)), juce::Rectangle<float> (x - 30, top - 21, 60, 12), juce::Justification::centred);
        }
        for (int m = 0; m < 2; ++m)
        {
            const float x = xOf (m == 0 ? r.markA : r.markB); if (x < -10 || x > w + 10) continue;
            g.setColour (colours::amber); g.fillRect (x - 1, 2.0f, 2.0f, bottom - 2); g.fillRect (flagAt (x, m)); g.setColour (colours::ink); g.setFont (juce::FontOptions (11.0f, juce::Font::bold)); g.drawText (m == 0 ? "A" : "B", flagAt (x, m), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto& r = eight.reel; flag = -1; dragging = false;
        for (int m = 0; m < 2; ++m) if (flagAt (xOf (m == 0 ? r.markA : r.markB), m).expanded (3).contains (e.position)) { flag = m; grab = (m == 0 ? r.markA : r.markB) - inchesAt (e.position.x); }
        if (flag >= 0) return;
        for (int t = 0; t < 8; ++t) if (laneAt (t).contains (e.getPosition()) && onChoose) onChoose (t);
        if (std::any_of (eight.track.begin(), eight.track.end(), [] (auto& d) { return d.record || d.busy; })) return;      // never disturb a take
        dragging = true; start = r.place; r.handTarget = start;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto& r = eight.reel;
        if (flag >= 0) { (flag == 0 ? r.markA : r.markB) = juce::jlimit (0.0, EightTrack::inches, inchesAt (e.position.x) + grab); studio.changedSinceSave = true; }
        else if (dragging) { r.handTarget = start - e.getDistanceFromDragStartX() / pixelsPerInch; if (r.transport != (int) Transport::hand) studio.moveEight (Transport::hand); }
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging && eight.reel.transport == (int) Transport::hand) studio.moveEight (Transport::stop); dragging = false; flag = -1; }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override { pixelsPerInch = juce::jlimit (0.5, 80.0, pixelsPerInch * std::pow (2.0, w.deltaY * 1.5)); refresh(); }

private:
    static constexpr int binSize = 256, perBlock = tape::pageSize / binSize, blocks = (int) (EightTrack::inches * tape::density / tape::pageSize) + 1;
    /** The picture of one track. It keeps the tape it was drawn from, so that a page is only measured again when it is another page. */
    struct Lane { tape::Strip strip; int generation = -1, waiting = 0; std::vector<float> peak; std::vector<bool> stale; };

    static bool follow (Lane& l, const Deck& d)
    {
        if (l.generation == d.generation) return false;
        const bool moved = l.strip.joins() != d.strip.joins(); size_t h1 = 0, h2 = 0;
        for (int b = 0; b < blocks; ++b)
        {
            bool same = ! moved;
            for (int64_t x : { (int64_t) b * tape::pageSize, (int64_t) (b + 1) * tape::pageSize - 1 }) same = same && l.strip.pageAt (x, h1) == d.strip.pageAt (x, h2);
            if (! same && ! l.stale[(size_t) b]) { l.stale[(size_t) b] = true; ++l.waiting; }
        }
        l.strip = d.strip; l.generation = d.generation;
        return true;
    }
    static bool measure (Lane& l, int from, int to, double until)
    {
        bool any = false; size_t hint = 0; const auto* blank = tape::blankPage().page; const bool whole = l.strip.joins().size() < 2;
        for (int b = from; b < to && l.waiting > 0 && juce::Time::getMillisecondCounterHiRes() < until; ++b)
        {
            if (! l.stale[(size_t) b]) continue;
            l.stale[(size_t) b] = false; --l.waiting; any = true; const auto at = (int64_t) b * tape::pageSize;
            const bool empty = whole && (l.strip.pageAt (at, hint) == blank || l.strip.pageAt (at, hint) == nullptr);
            for (int k = 0; k < perBlock; ++k)
            {
                float hi = 0; for (int i = 0; ! empty && i < binSize; i += 2) hi = juce::jmax (hi, std::abs (l.strip.read (at + k * binSize + i, hint)));
                l.peak[(size_t) (b * perBlock + k)] = hi;
            }
        }
        return any;
    }
    float xOf (double in) const { return (float) getWidth() / 2 + (float) ((in - eight.reel.place) * pixelsPerInch); }
    double inchesAt (float x) const { return (x - (float) getWidth() / 2) / pixelsPerInch + eight.reel.place; }
    static juce::Rectangle<float> flagAt (float x, int m) { return { m == 0 ? x - 16 : x, 0.0f, 16.0f, 13.0f }; }

    Studio& studio; EightTrack& eight; std::array<Lane, 8> lane;
    std::tuple<double, double, double, double, int> last; int flag = -1; double grab = 0, start = 0; bool dragging = false;
};

/** The fifth page: the Leevers-Rich eight-track. */
class EightView : public juce::Component
{
public:
    std::function<void (juce::String)> onMessage;
    EightLanes lanes;
    juce::TextButton toStart, back, reverse, stop, play, on, markA, markB, fromA, toShelf, undo, redo;
    juce::ToggleButton eraseAll;

    class Row : public juce::Component
    {
    public:
        Row (EightView& v, MidiMap& m, int n) : view (v), studio (v.studio), number (n), deck (v.studio.eight.track[(size_t) n]),
            input (v.studio, m, "track" + juce::String (n + 1) + ".input", {}, 1, percent), level (v.studio, m, "track" + juce::String (n + 1) + ".level", {}, 0.8, percent)
        {
            for (auto* k : { &input, &level }) { k->bare(); addAndMakeVisible (k); }
            for (int i = 0; i < jacks; ++i)
            {
                const auto s = (Source) i; if (s == EightTrack::jack (n) || (studio.inPlugin && s >= Source::plugin1 && s <= Source::plugin3)) continue;
                if (s == Source::keying || s == Source::filter1 || s == Source::oscillator1 || s == Source::group1 || s == Source::track1 || (n == 0 && s == (Source) ((int) Source::track1 + 1))) source.addSeparator();
                source.addItem (i == 0 ? juce::String ("No source") : Studio::jackName (s, studio.inPlugin), i + 1);
            }
            source.setTooltip ("What track " + juce::String (n + 1) + " records. Choose another track to copy it across, exactly in step."); source.setWantsKeyboardFocus (false);
            source.onChange = [this] { deck.source = source.getSelectedId() - 1; studio.changedSinceSave = true; view.choose (number); };
            name.setEditable (false, true); name.setTooltip ("Double-click to name this track"); name.setFont (juce::FontOptions (12.5f)); name.setColour (juce::Label::backgroundColourId, colours::cream); name.addMouseListener (this, false);
            name.onTextChange = [this] { deck.name = name.getText().substring (0, 40); studio.changedSinceSave = true; };
            record.setButtonText ("REC"); record.setTooltip ("Get track " + juce::String (n + 1) + " ready to record. It records while the tape plays; stopping takes it out of record.");
            record.setColour (juce::TextButton::buttonOnColourId, colours::red); record.setColour (juce::TextButton::textColourOnId, colours::cream); record.onClick = [this] { view.arm (number); };
            wipe.setButtonText ("WIPE"); wipe.setTooltip ("Clear the whole of track " + juce::String (n + 1) + ". Undo brings it back."); wipe.onClick = [this] { view.wipe (number); };
            for (auto* b : { &record, &wipe }) b->setWantsKeyboardFocus (false);
            for (auto* c : std::initializer_list<juce::Component*> { &source, &name, &record, &wipe }) addAndMakeVisible (c);
        }
        void refresh()
        {
            input.refresh(); level.refresh(); source.setSelectedId (deck.source + 1, juce::dontSendNotification); record.setToggleState (deck.record, juce::dontSendNotification);
            if (! name.isBeingEdited()) name.setText (deck.name, juce::dontSendNotification);
            const bool free = studio.isTrackFree (number); if (wipe.isEnabled() != free) wipe.setEnabled (free);
            repaint (meterIn); repaint (meterOut);
        }
        void paint (juce::Graphics& g) override
        {
            const bool lit = view.lanes.chosen == number; g.setColour (lit ? colours::panel.brighter (0.25f) : colours::panel); g.fillRoundedRectangle (getLocalBounds().toFloat().reduced (0, 1), 4);
            if (lit) { g.setColour (colours::amber); g.fillRoundedRectangle (juce::Rectangle<float> (0, 1, 4, (float) getHeight() - 2), 2); }
            g.setColour (colours::ink); g.setFont (juce::FontOptions (17.0f, juce::Font::bold)); g.drawText (juce::String (number + 1), 6, 0, 18, getHeight(), juce::Justification::centred);
            drawMeter (g, meterIn.toFloat(), deck.inputMeter, false); drawMeter (g, meterOut.toFloat(), deck.outputMeter, false);
        }
        void resized() override
        {
            auto r = getLocalBounds().reduced (3, 4); r.removeFromLeft (24);
            wipe.setBounds (r.removeFromRight (44).withSizeKeepingCentre (42, 24));
            meterOut = r.removeFromRight (10).reduced (1, 2); level.setBounds (r.removeFromRight (40).withSizeKeepingCentre (38, 38));
            meterIn = r.removeFromRight (10).reduced (1, 2); input.setBounds (r.removeFromRight (40).withSizeKeepingCentre (38, 38)); record.setBounds (r.removeFromRight (46).withSizeKeepingCentre (42, 30));
            r.removeFromRight (2); name.setBounds (r.removeFromTop (r.getHeight() / 2).reduced (0, 1)); source.setBounds (r.reduced (0, 1));
        }
        void mouseDown (const juce::MouseEvent&) override { view.choose (number); }
        juce::TextButton record, wipe; juce::ComboBox source; juce::Label name;
    private:
        EightView& view; Studio& studio; const int number; Deck& deck; Knob input, level; juce::Rectangle<int> meterIn, meterOut;
    };
    juce::OwnedArray<Row> rows;

    EightView (Studio& s, MidiMap& m) : lanes (s), studio (s), speed (s, m, "eight.speed", "Speed", 15, [] (double v) { return juce::String (v, 1) + " ips"; })
    {
        const auto button = [this] (juce::TextButton& b, const char* text, const char* tip, std::function<void()> f) { b.setButtonText (text); b.setTooltip (tip); b.setWantsKeyboardFocus (false); b.onClick = std::move (f); addAndMakeVisible (b); };
        button (toStart, "|<", "Go to the start of the tape", [this] { studio.moveEight (Transport::stop); studio.eight.reel.goTo = 0.0; });
        button (back, "<<", "Wind back", [this] { studio.moveEight (Transport::windBack); });
        button (reverse, "REV", "Play backwards", [this] { studio.moveEight (Transport::reverse); });
        button (stop, "STOP", "Stop (Space). Every track drops out of record.", [this] { studio.moveEight (Transport::stop); });
        button (play, "PLAY", "Play (Space), recording on the tracks whose REC is lit", [this] { run(); });
        button (on, ">>", "Wind on", [this] { studio.moveEight (Transport::windOn); });
        button (markA, "MARK A", "Mark the tape at the heads (A)", [this] { mark (true); });
        button (markB, "MARK B", "Mark the tape at the heads (B)", [this] { mark (false); });
        button (fromA, "FROM A", "Play from the mark (Enter). Tracks whose REC is lit record from there.", [this] { auto& r = studio.eight.reel; r.goTo = juce::jmin (r.markA, r.markB); run(); });
        button (toShelf, "TO SHELF", "Copy the chosen track to the tape shelf: A to B, or all that is on it", [this] { const int t = lanes.chosen; say (studio.trackToShelf (t) ? "Copied to the shelf" : ! studio.isTrackFree (t) ? "Wait for the recording to finish" : "Track " + juce::String (t + 1) + " is blank"); });
        button (undo, "UNDO", "Undo the last change to any track (Ctrl+Z)", [this] { say (studio.undoEight() ? "Undone" : "Nothing to undo, or a track is still recording"); });
        button (redo, "REDO", "Redo (Ctrl+Y)", [this] { say (studio.redoEight() ? "Redone" : "Nothing to redo"); });
        eraseAll.setButtonText ("Erase head on every track"); eraseAll.setTooltip ("The real machine had an erase head on track 8 only: recording again on any other track left a ghost of the old sound. Tick this for a clean recording on all of them.");
        eraseAll.setWantsKeyboardFocus (false); eraseAll.onClick = [this] { studio.eight.eraseAll = eraseAll.getToggleState(); studio.changedSinceSave = true; }; addAndMakeVisible (eraseAll);
        speed.centreOn (15); addAndMakeVisible (speed); addAndMakeVisible (lanes);
        lanes.onChoose = [this] (int t) { choose (t); };
        for (int i = 0; i < 8; ++i) addAndMakeVisible (rows.add (new Row (*this, m, i)));
    }

    void choose (int t) { if (t == lanes.chosen) return; lanes.chosen = t; for (auto* r : rows) r->repaint(); lanes.repaint(); }
    void arm (int t)
    {
        choose (t); juce::String why; auto& d = studio.eight.track[(size_t) t]; const bool start = ! d.record;
        if (! studio.armTrack (t, start, why)) { say (why); return; }
        if (! start) return;
        const auto from = Studio::jackName ((Source) d.source.load(), studio.inPlugin);
        say (studio.eight.reel.transport == (int) Transport::play ? "Track " + juce::String (t + 1) + " is recording " + from
             : "Track " + juce::String (t + 1) + " will record " + from + " when the tape plays" + (d.strip.usedLength() > 0 && ! studio.eight.hasEraseHead (t) ? ". It has no erase head: WIPE it first, or the old sound will show through." : ""));
    }
    void wipe (int t) { choose (t); say (studio.wipeTrack (t) ? "Track " + juce::String (t + 1) + " is blank. Undo brings it back." : "Wait for the recording to finish"); }
    /** Puts a tape from the shelf on the chosen track, at mark A. */
    void layDown (int shelfIndex)
    {
        const int t = lanes.chosen; if (shelfIndex < 0) { say ("Choose a tape on the shelf first"); return; }
        say (studio.shelfToTrack (shelfIndex, t) ? "Laid on track " + juce::String (t + 1) + " from mark A" : ! studio.isTrackFree (t) ? "Wait for the recording to finish" : "That tape cannot be used here");
    }
    bool key (const juce::KeyPress& k)
    {
        const auto c = juce::CharacterFunctions::toLowerCase ((juce::juce_wchar) k.getKeyCode());
        if (k == juce::KeyPress::spaceKey) { if (studio.eight.reel.transport != 0) stop.triggerClick(); else play.triggerClick(); }
        else if (k == juce::KeyPress::returnKey) fromA.triggerClick();
        else if (c >= '1' && c <= '8') choose ((int) c - '1');
        else if (c == 'r') arm (lanes.chosen);
        else if (c == 'a') mark (true); else if (c == 'b') mark (false);
        else return false;
        return true;
    }
    void refresh()
    {
        for (auto* r : rows) r->refresh();
        speed.refresh(); lanes.refresh();
        const auto t = (Transport) studio.eight.reel.transport.load();
        play.setToggleState (t == Transport::play, juce::dontSendNotification); reverse.setToggleState (t == Transport::reverse, juce::dontSendNotification);
        back.setToggleState (t == Transport::windBack, juce::dontSendNotification); on.setToggleState (t == Transport::windOn, juce::dontSendNotification);
        eraseAll.setToggleState (studio.eight.eraseAll, juce::dontSendNotification);
        if (const double p = studio.eight.reel.place; p != shown) { shown = p; repaint (machine); }
    }
    void paint (juce::Graphics& g) override
    {
        g.setColour (colours::bench); g.fillRoundedRectangle (getLocalBounds().toFloat(), 4); g.setColour (juce::Colour (0xffb4b9b2)); g.fillRoundedRectangle (top.toFloat(), 6);
        const auto& reel = studio.eight.reel; auto m = machine; g.setColour (colours::ink); g.setFont (juce::FontOptions (13.0f, juce::Font::bold)); g.drawText ("LEEVERS-RICH EIGHT-TRACK", m.removeFromTop (18), juce::Justification::left);
        const double in = juce::jmax (0.0, reel.place.load()), ips = juce::jmax (0.01, (double) studio.eight.speed), done = juce::jlimit (0.0, 1.0, in / EightTrack::inches);
        auto counter = m.removeFromBottom (18); g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 13.0f, juce::Font::plain)); g.drawText (juce::String (in, 1) + " in   " + juce::String (in / ips, 1) + " s", counter, juce::Justification::centred);
        const float d = (float) juce::jmin (m.getHeight() - 2, m.getWidth() * 42 / 100), y = (float) m.getCentreY();
        for (int i = 0; i < 2; ++i)
        {
            const juce::Point<float> c ((float) m.getX() + (float) m.getWidth() * (i == 0 ? 0.25f : 0.75f), y); const float R = d / 2;
            const auto disc = [&] (float radius, juce::Colour k) { g.setColour (k); g.fillEllipse (juce::Rectangle<float> (2 * radius, 2 * radius).withCentre (c)); };
            disc (R, colours::steel.brighter (0.3f)); disc (R * (float) (0.32 + 0.62 * std::sqrt (i == 0 ? 1 - done : done)), colours::tapeBrown);
            for (int k = 0; k < 3; ++k) { const float a = (float) (in / 4.5) + (float) k * juce::MathConstants<float>::twoPi / 3; g.setColour (colours::steel); g.drawLine ({ c.getPointOnCircumference (R * 0.2f, a), c.getPointOnCircumference (R * 0.96f, a) }, R * 0.14f); }
            disc (R * 0.28f, colours::steel); disc (R * 0.1f, colours::ink); g.setColour (colours::faint); g.drawEllipse (juce::Rectangle<float> (d, d).withCentre (c), 1.3f);
        }
        if (rows.isEmpty()) return;
        const auto* r = rows[0]; g.setColour (colours::cream); g.setFont (juce::FontOptions (10.5f, juce::Font::bold)); const auto over = [&] (int x, int w, const char* t) { g.drawText (t, r->getX() + x, lanes.getY() + 10, w, 16, juce::Justification::centred); };
        const int w = r->getWidth(); over (27, w - 27 - 193, "NAME, SOURCE"); over (w - 147, 50, "RECORD"); over (w - 97, 50, "REPLAY");
    }
    void resized() override
    {
        auto r = getLocalBounds().reduced (5); top = r.removeFromTop (juce::jlimit (112, 150, r.getHeight() * 18 / 100)); r.removeFromTop (5);
        auto t = top.reduced (10, 7); machine = t.removeFromLeft (juce::jlimit (190, 260, t.getWidth() / 4)); t.removeFromLeft (10); speed.setBounds (t.removeFromRight (84)); t.removeFromRight (6);
        const auto spread = [] (juce::Rectangle<int> line, std::initializer_list<juce::Component*> items) { const int n = (int) items.size(); int i = 0; for (auto* c : items) { c->setBounds (juce::Rectangle<int>::leftTopRightBottom (line.getX() + line.getWidth() * i / n, line.getY(), line.getX() + line.getWidth() * (i + 1) / n, line.getBottom()).reduced (2)); ++i; } };
        auto last = t.removeFromBottom (22); eraseAll.setBounds (last.removeFromLeft (220)); const int h = t.getHeight() / 2; spread (t.removeFromTop (h), { &toStart, &back, &reverse, &stop, &play, &on }); spread (t, { &markA, &markB, &fromA, &toShelf, &undo, &redo });
        const int w = juce::jlimit (330, 390, r.getWidth() * 36 / 100); lanes.setBounds (r.withTrimmedLeft (w + 4));
        for (int i = 0; i < rows.size(); ++i) { const auto l = lanes.laneAt (i); rows[i]->setBounds (r.getX(), r.getY() + l.getY(), w, l.getHeight()); }
    }

private:
    void say (const juce::String& t) { if (onMessage) onMessage (t); }
    void mark (bool a) { auto& r = studio.eight.reel; (a ? r.markA : r.markB) = juce::jlimit (0.0, EightTrack::inches, r.place.load()); studio.changedSinceSave = true; }
    void run()
    {
        const int n = (int) std::count_if (studio.eight.track.begin(), studio.eight.track.end(), [] (auto& d) { return d.record.load(); });
        studio.moveEight (Transport::play); if (n > 0) say (n == 1 ? juce::String ("Recording on one track") : "Recording on " + juce::String (n) + " tracks");
    }
    Studio& studio; Knob speed; juce::Rectangle<int> top, machine; double shown = -1;
};
