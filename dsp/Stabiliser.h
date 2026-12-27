#pragma once
#include "Sources.h"

/** The PA stabiliser: every frequency moved up or down by the same number of cycles a second. A few of them, and a public address system
    cannot build up a howl; many, and harmonics no longer belong together. The Workshop is known to have misused one, for phasing.
    We have found no circuit, so this is a guess: two signals a quarter turn apart, as in an analogue shifter, stand in for its radio carriers. */
namespace treatments
{
/** Two chains of all-pass filters whose outputs stay a quarter turn apart, from 15 c/s up. The poles are the published ones for an analogue
    frequency shifter's dome filter, so its slight smearing of low sounds is the real one's too. Also in our Sting Machine. */
struct Dome
{
    static constexpr double pi = tape::pi;
    std::array<double, 12> c {}, x {}, y {};
    void prepare (double rate) { const double p[] = { 0.3609, 2.7412, 11.1573, 44.7581, 179.6242, 798.4578, 1.2524, 5.5671, 22.3423, 89.6271, 364.7914, 2770.1114 }; for (size_t i = 0; i < 12; ++i) { const double a = 2 * pi * p[i] * 15 / (2 * rate); c[i] = -(1 - a) / (1 + a); } clear(); }
    void clear() { x.fill (0); y.fill (0); }
    double chain (double v, size_t from) { for (size_t i = from; i < from + 6; ++i) { const double o = c[i] * (v - y[i]) + x[i]; x[i] = v; y[i] = o; v = o; } return v; }
};

struct Stabiliser
{
    Dome dome; double phase = 0, step = 0, direct = 0, trim = 0, level = 1;
    /** x: already without the very highest sounds, which would come back down as false tones. */
    double process (double x)
    {
        const double a = dome.chain (x, 0), b = dome.chain (x, 6), w = 2 * tape::pi * phase, c = a * std::cos (w), s = b * std::sin (w);
        phase += step; phase -= std::floor (phase);
        // In balance one sideband remains. Out of it the other gets through as well, and so does the carrier, as a whistle.
        const double moved = c + s + trim * (0.5 * (c - s) + 0.12 * std::sin (w));
        return level * ((1 - 0.5 * direct) * moved + 0.5 * direct * x);
    }
};
}
