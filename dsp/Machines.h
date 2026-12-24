#pragma once
#include "Bench.h"
#include <algorithm>
#include <cmath>

namespace tape
{
/** The kinds of quarter-inch machine in the Workshop. Projects save these as numbers: add new ones at the end. */
enum Kind { philips, motosacoche, reflectograph, ferrograph, btr2, kinds };

/** One engine, different settings. Known: the speeds (equipment list; for the Ferrograph and BTR/2 only our own plan) and the Motosacoche's
    fifteen seconds to get up to speed (Ray White, "Early Days"). Everything else is a guess, to be tuned by ear: other starting
    and stopping times, and all differences in sound. The Philips is the standard that the others are measured against. */
struct KindOfMachine
{
    const char* name;
    double slow, fast;                     // speeds on its switch, ips; equal if it has only one
    double lowest, highest;                // limits of a continuously variable machine; 0 for none
    double startSeconds, stopSeconds;
    float hissDb;                          // added to the hiss knob
    float ceiling, wow, flutter;           // times what the knobs say
    double gapUm;                          // a wider gap is duller

    static const KindOfMachine& of (int kind)
    {
        static constexpr KindOfMachine all[kinds] {
            { "Philips",       7.5, 15,  0, 0, 0.3,  0.15,  0, 1.0f,  1.0f, 1.0f, 5 },
            { "Motosacoche",   15,  15,  0, 0, 15.0, 0.5,   2, 1.0f,  0.6f, 1.5f, 6 },
            { "Reflectograph", 7.5, 7.5, 3, 8, 0.5,  0.2,   3, 0.85f, 2.0f, 1.5f, 7 },
            { "Ferrograph",    7.5, 15,  0, 0, 0.5,  0.2,   3, 0.85f, 1.5f, 2.0f, 7 },
            { "BTR/2",         7.5, 15,  0, 0, 0.8,  0.3,  -3, 1.25f, 0.5f, 0.5f, 4 },
        };
        return all[std::clamp (kind, 0, (int) kinds - 1)];
    }

    bool isVariable() const { return highest > 0; }
    double nearestSpeed (double nominal) const { return nominal < (slow + fast) / 2 ? slow : fast; }
    double ips (double nominal, double semitones) const
    {
        const double v = nominal * std::pow (2.0, semitones / 12.0);
        return isVariable() ? std::clamp (v, lowest, highest) : v;
    }
    void apply (BenchSettings& s) const
    {
        s.startSeconds = startSeconds; s.stopSeconds = stopSeconds;
        s.sound.hissDb += hissDb; s.sound.ceiling *= ceiling; s.sound.gapUm = gapUm;
        s.wow *= wow; s.flutter *= flutter;
    }
};
}
