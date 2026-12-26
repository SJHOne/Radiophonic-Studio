#pragma once
#include "Common.h"

namespace bfo
{
/** Turns the tone down as an outside signal gets louder (p. 7 and 8). Full scale at the input counts as 1 volt.
    Left out: the real one also gets about 10 dB louder when the compressor is switched in. */
struct Compressor
{
    double average = 0, reduction = 0;
    void reset() { average = reduction = 0; }

    /** Read from fig. 1.2: nothing up to 0.4 V, then a steep fall. The range is 50 dB. */
    static double target (double volts)
    {
        const double x = std::clamp ((volts - 0.4) / 0.3, 0.0, 1.0);
        return 50 * x * x * (3 - 2 * x);
    }

    /** Returns the gain. A speed of 0 switches it off. */
    double next (double in, double voltage, double speed, double sampleRate, double averaging)
    {
        if (speed <= 0) { average = 0; reduction = std::max (0.0, reduction - 1000 / sampleRate); }
        else
        {
            // The average of the full-wave rectified signal, scaled to read r.m.s. on a sine.
            average += averaging * (std::abs (in) * voltage * 1.1107 - average);
            const double step = speed / sampleRate;
            reduction += std::clamp (target (average) - reduction, -step, step);
        }
        return reduction > 0 ? std::pow (10.0, -reduction / 20) : 1.0;
    }
};
}
