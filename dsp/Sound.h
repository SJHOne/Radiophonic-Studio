#pragma once
#include "Resample.h"

namespace tape
{
/** Tape character. Apart from the equalisation time constants, every figure is a starting guess
    to be tuned by ear: no measurements of the Workshop's machines have been found. */
struct TapeSound
{
    bool clean = false;            // no character at all: for tests and pristine dubs
    float hissDb = -62;            // rms, relative to full scale, before replay losses
    float ceiling = 1.667f;        // saturation level: about 3% third harmonic at full scale
    float leftover = 0.35f;        // how much of the old recording survives re-recording without erasing
    double gapUm = 5, spacingUm = 1;
};

/** Equalisation pair. Record rolls off at the standard's time constant and replay restores it, so a
    tape played on the speed setting it was made for is flat and any other combination is not. */
struct Equaliser
{
    /** IEC values: 35 us at 15 ips, 70 us at 7.5. The Workshop's 1963 standard is unconfirmed. */
    static double microseconds (double nominalIps) { return nominalIps >= 11.0 ? 35.0 : nominalIps >= 5.5 ? 70.0 : 90.0; }

    void set (double sampleRate, double nominalIps, bool replay)
    {
        // Zero well above the audio band keeps the replay boost finite.
        const double k = 2 * sampleRate;
        const double pole = k * microseconds (nominalIps) * 1e-6;
        const double zero = k / (2 * pi * std::min (30000.0, 0.45 * sampleRate));
        b0 = (float) ((1 + zero) / (1 + pole)); b1 = (float) ((1 - zero) / (1 + pole));
        a1 = (float) ((1 - pole) / (1 + pole));
        if (replay) { const float g = 1 / b0; const float nb1 = a1 * g, na1 = b1 * g; b0 = g; b1 = nb1; a1 = na1; }
    }
    float process (float x)
    {
        const float y = b0 * x + s;
        s = b1 * x - a1 * y;
        return y;
    }
    float b0 = 1, b1 = 0, a1 = 0, s = 0;
};

/** Replay amplifiers do not pass DC, so a stopped tape is silent. */
struct DcBlock
{
    void prepare (double sampleRate) { r = 1 - 2 * pi * 12.0 / sampleRate; }
    float process (float x)
    {
        if (jumped) { last = x; jumped = false; }
        y = x - last + r * y;
        if (std::abs (y) < 1e-15) y = 0;
        last = x;
        return (float) y;
    }
    double r = 0.998, y = 0, last = 0;
    bool jumped = true;            // the tape has been moved or changed: no thump from the step
};

/** Repeatable noise. */
struct Noise
{
    Noise() = default;
    explicit Noise (uint32_t s) : seed (s) {}
    float next()          // uniform, -1..1
    {
        seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5;
        return (float) ((double) seed / 2147483648.0 - 1.0);
    }
    uint32_t seed = 0x1963u;
};

inline float saturate (float x, float ceiling) { return ceiling * std::tanh (x / ceiling); }

/** Amplifier overload: exactly linear up to half the ceiling, then rounding over to it. */
inline float overload (float x, float ceiling)
{
    const float knee = 0.5f * ceiling, a = std::abs (x);
    return a <= knee ? x : std::copysign (knee + saturate (a - knee, ceiling - knee), x);
}
}
