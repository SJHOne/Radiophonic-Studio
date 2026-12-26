#pragma once
#include "Common.h"

namespace bfo
{
enum class ScanMode { once, repeat, thereAndBack };

/** Stands in for the outside motor that turned the dial through a clutch (p. 5): 0 is where the dial is set, 1 is the far end. */
struct Scan
{
    double travelled = 0;
    void restart() { travelled = 0; }

    double next (bool on, ScanMode mode, double seconds, double sampleRate)
    {
        if (! on) { travelled = 0; return 0; }
        const double t = travelled;
        travelled += 1 / (std::max (0.001, seconds) * sampleRate);
        if (mode == ScanMode::once) { travelled = std::min (travelled, 1.0); return std::min (t, 1.0); }
        if (mode == ScanMode::repeat) { travelled -= std::floor (travelled); return t - std::floor (t); }
        if (travelled >= 2) travelled -= 2;
        return t <= 1 ? t : 2 - t;
    }
};
}
