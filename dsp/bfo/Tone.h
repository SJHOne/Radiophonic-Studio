#pragma once
#include "Common.h"

namespace bfo
{
/** The difference tone. The 120 kHz oscillators are not simulated: only their difference is heard, and it is
    calculated directly. The frequency has a sign, so it can pass through zero and rise again on the other side,
    as the difference between two real oscillators does. */
struct Tone
{
    double phase = 0;

    /** Distortion at the attenuator, as a fraction, from the specification (p. 54). */
    static double distortion (double hz)
    {
        constexpr std::array<double, 4> at { 0.010, 0.001, 0.001, 0.007 };      // 20, 200, 2000 and 20,000 c/s
        const double x = std::clamp (std::log10 (std::max (1.0, std::abs (hz)) / 20), 0.0, 3.0);
        const auto i = (size_t) std::min (2.0, std::floor (x));
        return at[i] * std::pow (at[i + 1] / at[i], x - (double) i);
    }

    double next (double hz, double sampleRate)
    {
        phase += hz / sampleRate;
        phase -= std::floor (phase);
        const double angle = 2 * pi * phase, d = distortion (hz);
        // The manual gives only the total. Sharing it between second and third harmonics like this is a guess.
        return std::sin (angle) + d * (0.8 * room (2 * hz, sampleRate) * std::sin (2 * angle)
                                     + 0.6 * room (3 * hz, sampleRate) * std::sin (3 * angle));
    }

private:
    /** Fades out a harmonic before it reaches half the sample rate, where it would fold back. */
    static double room (double hz, double sampleRate) { return std::clamp ((0.48 - std::abs (hz) / sampleRate) / 0.04, 0.0, 1.0); }
};
}
