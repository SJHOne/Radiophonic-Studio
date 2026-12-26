#pragma once
#include "Common.h"

namespace bfo
{
/** The real one makes only a saw-tooth (p. 6), and the manual does not say which way it runs. */
enum class Shape { sawUp, sawDown, sine, triangle };

struct Wobble
{
    double phase = 0;
    void restart() { phase = 0; }

    static double value (Shape shape, double p)
    {
        switch (shape)
        {
            case Shape::sawUp:    return 2 * p - 1;
            case Shape::sawDown:  return 1 - 2 * p;
            case Shape::sine:     return std::sin (2 * pi * p);
            case Shape::triangle: return p < 0.25 ? 4 * p : p < 0.75 ? 2 - 4 * p : 4 * p - 4;
        }
        return 0;
    }

    double next (Shape shape, double rate, double sampleRate)
    {
        const double v = value (shape, phase);
        phase += rate / sampleRate;
        phase -= std::floor (phase);
        return v;
    }
};
}
