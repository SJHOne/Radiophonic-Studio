#pragma once
#include "Starters.h"

/** A studio with a script for hands, for making starter pieces from the tapes on the shelf. Only controls on the panels are touched. */
namespace starters::session
{
using namespace tape;
constexpr double sr = 48000;
struct Point { double at, value; };
/** A hand that moves from place to place. */
inline double along (const std::vector<Point>& p, double t)
{
    if (t <= p.front().at) return p.front().value;
    for (size_t i = 1; i < p.size(); ++i) if (t < p[i].at) return p[i - 1].value + (p[i].value - p[i - 1].value) * (t - p[i - 1].at) / (p[i].at - p[i - 1].at);
    return p.back().value;
}
inline float fader (double decibels) { return decibels <= -89 ? 0.0f : (float) juce::jlimit (0.0, 1.0, decibels > -30 ? ConsoleControls::unity + decibels / (decibels > 0 ? 40 : 60) : 0.25 + (decibels + 30) / 160); }

struct Session
{
    using Hand = std::function<void (double)>;
    Studio s; int blocks = 0;
    Session() { s.prepare (sr); run (0.1); }
    void run (double seconds, const Hand& hand = {})
    {
        std::vector<float> l (480), r (480); float* out[] = { l.data(), r.data() };
        for (int i = 0; i < juce::roundToInt (seconds * 100); ++i) { if (hand) hand (i / 100.0); s.process (nullptr, 0, out, 2, 480); if (++blocks % 3 == 0) s.tick(); }
    }
    /** Plugs a jack into the console. Echo: 0 to 9 on the mixture switch, of the plate or the drum. */
    void plug (int channel, Source from, double decibels, int echo = 0, bool drum = false)
    {
        const auto c = (size_t) channel - 1; s.desk.source[c] = (float) from; s.desk.fader[c] = fader (decibels); s.desk.echo[c] = (float) echo; s.desk.chain[c] = drum ? 1.0f : 0.0f;
    }
    void ride (int channel, double decibels) { s.desk.fader[(size_t) channel - 1] = fader (decibels); }
    /** Runs machine 1 up, records, and cuts out what was played. */
    Strip record (Source from, double seconds, const Hand& hand = {})
    {
        auto& d = s.decks[0]; juce::String why; d.source = (int) from; s.setRecord (0, true, why); d.transport = (int) Transport::play;
        run (0.6); const double at = d.place + Studio::headGap; run (seconds, hand);
        d.transport = (int) Transport::stop; d.record = false; for (int i = 0; i < 100 && ! s.canEdit (0); ++i) run (0.03);
        return d.strip.piece (inches (at), inches (at + seconds * 15), 90, 90);
    }
    void lace (int deck, const Strip& t) { s.load (deck, t, "Tape", "Lace up"); run (0.06); }
    void play (int deck) { s.decks[(size_t) deck].transport = (int) Transport::play; }
};

inline const Strip& find (const std::vector<Tape>& shelf, const char* name) { for (auto& t : shelf) if (t.name == name) return t.strip; jassertfalse; return shelf.front().strip; }
inline Strip dubbed (const Strip& t, double semitones) { static const auto like = Studio().soundSettings(); return edits::dub (t, 15 * std::pow (2.0, semitones / 12), 15, like); }
inline Strip leader (double seconds) { return Strip::blank (juce::jmax (0.01, seconds * 15)); }
}
