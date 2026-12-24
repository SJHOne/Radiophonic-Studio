#pragma once
#include "Look.h"

/** The tape itself, passing a fixed replay head, with a ruler, marks and a razor blade. */
class EditBlock : public juce::Component, public juce::SettableTooltipClient
{
public:
    int current = 0;
    double pixelsPerInch = 40;
    bool showWave = true;

    explicit EditBlock (Studio& s) : studio (s)
    {
        setTooltip ("Drag the tape to rock it past the head. Drag the A and B flags to move the marks. Mouse wheel zooms.");
    }

    Deck& deck() { return studio.decks[studio.laced ? 0 : (size_t) current]; }
    const Deck& deck() const { return studio.decks[studio.laced ? 0 : (size_t) current]; }

    /** Position on the tape, wrapped if it is a loop. */
    double head() const { return wrap (deck().place); }
    double wrap (double x) const
    {
        const double len = juce::jmax (0.01, deck().strip.lengthInches());
        if (! deck().strip.isLoop()) return juce::jlimit (0.0, len, x);
        x = std::fmod (x, len);
        return x < 0 ? x + len : x;
    }

    void refresh()
    {
        const auto& d = deck();
        const double p = d.place;
        if (p != lastPlace || d.generation != lastGeneration || current != lastDeck || d.markA != lastA || d.markB != lastB
            || pixelsPerInch != lastZoom || showWave != lastWave || d.record != lastRecord)
        {
            lastPlace = p; lastGeneration = d.generation; lastDeck = current; lastA = d.markA; lastB = d.markB;
            lastZoom = pixelsPerInch; lastWave = showWave; lastRecord = d.record;
            repaint();
        }
    }

    void paint (juce::Graphics& g) override
    {
        const auto& d = deck();
        const auto area = getLocalBounds().toFloat();
        const float cx = area.getCentreX();
        const double place = d.place, len = d.strip.lengthInches();
        const bool loop = d.strip.isLoop();
        const auto xOf = [&] (double in) { return cx + (float) ((in - place) * pixelsPerInch); };

        g.setColour (juce::Colour (0xff8f938c)); g.fillRoundedRectangle (area, 5);           // the metal block
        const auto tapeArea = area.withTrimmedTop (34).withTrimmedBottom (26);
        g.setColour (juce::Colour (0xff6f736c)); g.fillRect (tapeArea.expanded (0, 4));

        const float x0 = loop ? 0 : juce::jmax (0.0f, xOf (0)), x1 = loop ? area.getRight() : juce::jmin (area.getRight(), xOf (len));
        if (x1 > x0) { g.setColour (colours::tapeBrown); g.fillRect (x0, tapeArea.getY(), x1 - x0, tapeArea.getHeight()); }

        // Selection.
        const double a = juce::jmin (d.markA, d.markB), b = juce::jmax (d.markA, d.markB);
        forEachTurn ([&] (double shift)
        {
            const float l = juce::jmax (0.0f, xOf (a + shift)), r = juce::jmin (area.getRight(), xOf (b + shift));
            if (r > l) { g.setColour (colours::amber.withAlpha (0.28f)); g.fillRect (l, tapeArea.getY(), r - l, tapeArea.getHeight()); }
        });

        if (showWave)
        {
            g.setColour (colours::cream.withAlpha (0.85f));
            const float mid = tapeArea.getCentreY(), h = tapeArea.getHeight() * 0.46f;
            const auto perPixel = tape::density / pixelsPerInch;
            const auto step = juce::jmax<int64_t> (1, (int64_t) (perPixel / 48));
            size_t hint = 0;
            for (int x = (int) x0; x < (int) x1; ++x)
            {
                const auto from = (int64_t) (((double) x - cx) / pixelsPerInch * tape::density + place * tape::density);
                // Fixed sampling points, so the picture does not shimmer as the tape moves.
                float lo = 1e9f, hi = -1e9f;
                for (auto s = (from / step) * step; s < from + (int64_t) perPixel + step; s += step) { const float v = d.strip.read (s, hint); lo = juce::jmin (lo, v); hi = juce::jmax (hi, v); }
                lo = juce::jlimit (-1.0f, 1.0f, lo); hi = juce::jlimit (-1.0f, 1.0f, hi);
                g.fillRect ((float) x, mid - hi * h, 1.0f, juce::jmax (1.0f, (hi - lo) * h));
            }
        }

        // Joins, as slivers of white splicing tape.
        g.setColour (juce::Colours::white.withAlpha (0.5f));
        const auto& joins = d.strip.joins();
        if (joins.size() < 2000)
            for (size_t j = loop ? 0 : 1; j < joins.size(); ++j)
                forEachTurn ([&] (double shift) { const float x = xOf ((double) joins[j] / tape::density + shift); if (x > 0 && x < area.getRight()) { juce::Path p; p.startNewSubPath (x - 4, tapeArea.getBottom()); p.lineTo (x + 4, tapeArea.getY()); g.strokePath (p, juce::PathStrokeType (2)); } });

        // Ruler.
        g.setColour (colours::ink); g.setFont (juce::FontOptions (11.0f));
        const double unit = pixelsPerInch > 70 ? 1 : pixelsPerInch > 25 ? 2 : pixelsPerInch > 9 ? 5 : 20;
        const double small = unit / (pixelsPerInch > 70 ? 8 : pixelsPerInch > 25 ? 8 : 5);
        const double left = place - cx / pixelsPerInch, right = place + cx / pixelsPerInch;
        forEachTurn ([&] (double shift)            // a loop's ruler starts again at each turn
        {
            const auto first = (int64_t) std::ceil (juce::jmax (0.0, left - shift) / small);
            for (auto n = first; (double) n * small <= juce::jmin (right - shift, loop ? len - small * 0.5 : len + 1e-9); ++n)
            {
                const double in = (double) n * small;
                const bool big = std::abs (in / unit - std::round (in / unit)) < 1e-6;
                const float x = xOf (in + shift);
                g.fillRect (x, tapeArea.getBottom() + 4, 1.0f, big ? 8.0f : 4.0f);
                if (big) g.drawText (juce::String (juce::roundToInt (in)), juce::Rectangle<float> (x - 30, tapeArea.getBottom() + 11, 60, 13), juce::Justification::centred);
            }
        });

        // Replay head and record head.
        g.setColour (colours::steel); g.fillRoundedRectangle (cx - 9, 16, 18, 20, 3);
        g.setColour (colours::green); g.fillRect (cx - 1, 34.0f, 2.0f, tapeArea.getHeight());
        const float rec = xOf (place + Studio::headGap);
        g.setColour (d.record ? colours::red : colours::ink.withAlpha (0.45f)); g.fillRect (rec - 1, 26.0f, 2.0f, tapeArea.getHeight() + 8);
        g.setFont (juce::FontOptions (10.0f, juce::Font::bold)); g.drawText ("REC", juce::Rectangle<float> (rec - 15, 14, 30, 12), juce::Justification::centred);
        g.setColour (colours::ink); g.drawText ("P", juce::Rectangle<float> (cx - 9, 18, 18, 12), juce::Justification::centred);

        // Flags.
        for (int m = 0; m < 2; ++m)
            forEachTurn ([&] (double shift)
            {
                const float x = xOf ((m == 0 ? d.markA : d.markB) + shift);
                if (x < -10 || x > area.getRight() + 10) return;
                g.setColour (colours::amber); g.fillRect (x - 1, 4.0f, 2.0f, tapeArea.getBottom() - 2);
                const auto flag = flagAt (x, m);
                g.fillRect (flag); g.setColour (colours::ink); g.setFont (juce::FontOptions (11.0f, juce::Font::bold)); g.drawText (m == 0 ? "A" : "B", flag, juce::Justification::centred);
            });
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        auto& d = deck();
        flag = -1; dragging = false;
        for (int m = 0; m < 2; ++m)
            forEachTurn ([&] (double shift) { if (flagAt (xNow ((m == 0 ? d.markA : d.markB) + shift), m).expanded (3).contains (e.position)) { flag = m; grab = (m == 0 ? d.markA : d.markB) - inchesAt (e.position.x); } });
        if (flag >= 0 || d.record || d.busy) return;
        dragging = true;
        start = d.place; d.handTarget = start; d.transport = (int) Transport::hand;
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto& d = deck();
        if (flag >= 0)
        {
            const double in = inchesAt (e.position.x) + grab;
            (flag == 0 ? d.markA : d.markB) = juce::jlimit (0.0, d.strip.lengthInches(), in);
        }
        else if (dragging)
            d.handTarget = start - e.getDistanceFromDragStartX() / pixelsPerInch;
    }
    void mouseUp (const juce::MouseEvent&) override { if (dragging) deck().transport = (int) Transport::stop; dragging = false; flag = -1; }
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    {
        pixelsPerInch = juce::jlimit (2.0, 1500.0, pixelsPerInch * std::pow (2.0, w.deltaY * 1.5));
        refresh();
    }

private:
    float xNow (double in) const { return (float) getWidth() / 2 + (float) ((in - deck().place) * pixelsPerInch); }
    double inchesAt (float x) const { return (x - (float) getWidth() / 2) / pixelsPerInch + deck().place; }
    static juce::Rectangle<float> flagAt (float x, int m) { return { m == 0 ? x - 16 : x, 2.0f, 16.0f, 14.0f }; }
    /** A loop shows as many turns as fit in the window. */
    template <typename F> void forEachTurn (F&& f) const
    {
        if (! deck().strip.isLoop()) { f (0.0); return; }
        const double len = deck().strip.lengthInches(), half = getWidth() / 2.0 / pixelsPerInch;
        for (auto n = (int64_t) std::floor ((deck().place - half) / len) - 1; (double) n * len <= deck().place + half; ++n) f ((double) n * len);
    }

    Studio& studio;
    int flag = -1; double grab = 0, start = 0; bool dragging = false;
    double lastPlace = -1, lastA = -1, lastB = -1, lastZoom = 0; int lastGeneration = -1, lastDeck = -1; bool lastWave = false, lastRecord = false;
};
