// How much of the processor each starter piece needs. Usage: profile [seconds]. Run it alone, with nothing else busy.
#include "Starters.h"
#include <algorithm>
#include <chrono>
#include <iostream>

static double now() { return std::chrono::duration<double> (std::chrono::steady_clock::now().time_since_epoch()).count(); }

/** Plays for a while, and prints the share of the time available that it used. */
static void measure (const char* name, double rate, int block, double seconds, const std::function<void (Studio&)>& lay)
{
    Studio s; s.prepare (rate); lay (s);
    std::vector<float> in ((size_t) block, 0.01f), l ((size_t) block), r ((size_t) block); const float* ip[] = { in.data() }; float* op[] = { l.data(), r.data() };
    const double each = block / rate; const int blocks = (int) (seconds / each), warm = (int) (1.5 / each), often = std::max (1, (int) (0.033 / each));
    std::vector<double> took; took.reserve ((size_t) blocks);
    for (int i = 0; i < warm + blocks; ++i)
    {
        const double t = now(); s.process (ip, 1, op, 2, block); const double used = now() - t;
        if (i >= warm) took.push_back (used);
        if (i % often == 0) s.tick();
    }
    std::sort (took.begin(), took.end()); double sum = 0; for (double t : took) sum += t;
    const auto share = [each] (double t) { return juce::String (100 * t / each, 1).paddedLeft (' ', 7) + "%"; };
    std::cout << juce::String (name).paddedRight (' ', 34) << juce::String (rate / 1000, 0).paddedLeft (' ', 4) << " kHz " << juce::String (block).paddedLeft (' ', 5) << share (sum / (double) took.size()) << share (took[took.size() * 999 / 1000]) << share (took.back()) << std::endl;
}

int main (int argc, char** argv)
{
    const double seconds = argc > 1 ? std::max (0.5, std::atof (argv[1])) : 3;
    Studio like; std::vector<starters::Kit> kits; for (int p = 0; p < starters::pieces; ++p) kits.push_back (starters::make (p, like.soundSettings()));
    const auto piece = [&] (int p) { return [&kits, p] (Studio& s)
    {
        starters::lay (s, kits[(size_t) p]); s.desk.main = ConsoleControls::unity;
        for (auto& d : s.decks) d.transport = (int) Transport::play;
        if (p == starters::multitrack || p == starters::timeTunnel || p == starters::takeOff || p == starters::dalekComputer) s.moveEight (Transport::play);
        if (p == starters::tapeEcho || p == starters::dalekComputer) { juce::String why; s.setRecord (0, true, why); }
        if (p == starters::platedKeys || p == starters::tapeEcho) for (int k = 60; k < 72; ++k) s.playKey (k, true);
    }; };
    const auto everything = [&] (Studio& s)
    {
        starters::lay (s, kits[starters::multitrack]); s.desk.main = ConsoleControls::unity; s.patch (Studio::bankThroughPalace);
        for (size_t i = 0; i < 3; ++i) { s.lace (s.decks[i], kits[0].reels[i].strip, "Loop"); s.decks[i].transport = (int) Transport::play; }
        auto& t = s.treat; t.cord[intoRing1] = (float) (int) Source::machine1; t.cord[intoCarrier1] = (float) (int) Source::wobbulator; t.cord[intoFilter1] = (float) (int) Source::ring1; t.cord[intoFilter2] = (float) (int) Source::machine2;
        t.cord[intoBands] = (float) (int) Source::noise; t.cord[intoMixer] = (float) (int) Source::filter1; t.cord[intoMixer + 1] = (float) (int) Source::filter2; t.cord[intoMixer + 2] = (float) (int) Source::bands; t.cord[intoResponse] = (float) (int) Source::mixer;
        s.bench.noiseOn = 1; s.bench.wobOn = 1; for (int k = 60; k < 72; ++k) s.playKey (k, true); s.moveEight (Transport::play);
    };
    std::cout << "Share of the time available        rate   block  average  99.9%   worst\n";
    measure ("Nothing playing", 48000, 256, seconds, [] (Studio&) {});
    for (int p = 0; p < starters::pieces; ++p) measure (starters::about (p).name, 48000, 256, seconds, piece (p));
    measure ("Everything at once", 48000, 256, seconds, everything); measure ("Everything at once", 48000, 64, seconds, everything); measure ("Everything at once", 96000, 128, seconds, everything);
    return 0;
}
