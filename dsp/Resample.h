#pragma once
#include "Strip.h"

namespace tape
{
/** Windowed-sinc kernel for moving between audio time and tape distance at any, changing, ratio. */
class Kernel
{
public:
    static constexpr int half = 16;            // zero crossings each side
    static const Kernel& get() { static const Kernel k; return k; }

    /** x in zero crossings, |x| <= half. */
    float operator() (double x) const
    {
        const double at = std::abs (x) * steps;
        const auto i = (size_t) at;
        if (i >= (size_t) half * steps) return 0.0f;
        const float f = (float) (at - (double) i);
        return table[i] + f * (table[i + 1] - table[i]);
    }

private:
    static constexpr int steps = 512;
    Kernel() : table ((size_t) half * steps + 2, 0.0f)
    {
        constexpr double beta = 8.0;
        for (size_t i = 0; i < (size_t) half * steps; ++i)
        {
            const double x = (double) i / steps, r = x / half;
            const double sinc = i == 0 ? 1.0 : std::sin (pi * x) / (pi * x);
            table[i] = (float) (sinc * bessel (beta * std::sqrt (1.0 - r * r)) / bessel (beta));
        }
    }
    static double bessel (double x)
    {
        double sum = 1, term = 1;
        for (int k = 1; k < 40; ++k) { term *= (x / (2 * k)) * (x / (2 * k)); sum += term; }
        return sum;
    }
    std::vector<float> table;
};

/** Losses that depend on wavelength on the tape, so they follow tape speed by themselves.
    Coating-thickness loss is left out, as replay equalisation is assumed to correct it. */
class HeadLoss
{
public:
    static constexpr int half = 24;
    using Taps = std::array<float, 2 * half + 1>;

    /** Gap and spacing in micrometres. Both zero gives a perfect head. */
    static Taps design (double gapUm, double spacingUm)
    {
        // Quick enough (microseconds) to run on the audio thread when a setting changes.
        std::array<double, half + 1> v {};
        constexpr int bins = 128;
        for (int b = 0; b < bins; ++b)
        {
            const double cyclesPerSample = 0.5 * (b + 0.5) / bins;
            const double perUm = cyclesPerSample * density / 25400.0;
            const double g = pi * gapUm * perUm;
            const double loss = (g > 1e-9 ? std::sin (g) / g : 1.0) * std::exp (-2 * pi * spacingUm * perUm);
            const double step = std::cos (2 * pi * cyclesPerSample);
            double c0 = 1, c1 = step;                       // cos (n w) by recurrence
            for (auto& x : v) { x += loss * c0; const double c2 = 2 * step * c1 - c0; c0 = c1; c1 = c2; }
        }
        double sum = 0;
        for (int n = 0; n <= half; ++n)
        {
            v[(size_t) n] *= 0.5 + 0.5 * std::cos (pi * n / (half + 1));
            sum += (n == 0 ? 1 : 2) * v[(size_t) n];
        }
        Taps taps {};
        for (int n = 0; n <= half; ++n)
            taps[(size_t) (half + n)] = taps[(size_t) (half - n)] = (float) (v[(size_t) n] / sum);
        return taps;
    }
};

/** Reads a strip at any position and speed. Keeps the tape near the head already filtered,
    so each tape sample is fetched and filtered once as it passes. */
class ReplayHead
{
public:
    static constexpr double maxRatio = 32;      // beyond this, fast spooling just gets duller

    void setLoss (const HeadLoss::Taps& t) { taps = t; perfect = t[HeadLoss::half] > 0.99999f; reset(); }
    void reset() { lo = hi = 0; rawLo = rawHi = 0; }

    /** ratio: tape samples per audio sample. */
    float read (const Strip& s, double position, double ratio)
    {
        ratio = std::clamp (std::abs (ratio), 1.0, maxRatio);
        const double c = 1.0 / ratio;
        const auto w = (int64_t) std::ceil (Kernel::half * ratio);
        const auto centre = (int64_t) std::floor (position);
        prepare (s, centre - w, centre + w + 2);

        const auto& k = Kernel::get();
        double sum = 0;
        for (auto x = centre - w + 1; x <= centre + w; ++x)
            sum += filtered[(size_t) x & mask] * k (((double) x - position) * c);
        return (float) (sum * c);
    }

private:
    static constexpr size_t size = 4096, mask = size - 1;
    static constexpr int pad = HeadLoss::half;

    void prepare (const Strip& s, int64_t from, int64_t to)
    {
        if (from >= hi || to <= lo) { lo = hi = from; rawLo = rawHi = from - pad; }
        // Forget tape well away from the head: it may have changed by the time it returns.
        lo = std::max (lo, from - 64);   rawLo = std::max (rawLo, lo - pad);
        hi = std::min (hi, to + 64);     rawHi = std::min (rawHi, hi + pad);

        while (rawHi < to + pad)   { raw[(size_t) rawHi & mask] = s.read (rawHi, hint); ++rawHi; }
        while (rawLo > from - pad) { --rawLo; raw[(size_t) rawLo & mask] = s.read (rawLo, hint); }
        while (hi < to)            { filtered[(size_t) hi & mask] = filter (hi); ++hi; }
        while (lo > from)          { --lo; filtered[(size_t) lo & mask] = filter (lo); }
    }
    float filter (int64_t x) const
    {
        if (perfect) return raw[(size_t) x & mask];
        float sum = 0;
        for (int n = -pad; n <= pad; ++n) sum += taps[(size_t) (n + pad)] * raw[(size_t) (x + n) & mask];
        return sum;
    }

    HeadLoss::Taps taps = HeadLoss::design (0, 0);
    bool perfect = true;
    std::array<float, size> raw {}, filtered {};
    int64_t lo = 0, hi = 0, rawLo = 0, rawHi = 0;
    size_t hint = 0;
};

/** Offline: lays audio on tape as if recorded perfectly at this speed. */
inline Strip fromAudio (const std::vector<float>& x, double sampleRate, double ips)
{
    const double ratio = ips * density / sampleRate, c = std::min (1.0, ratio);
    const auto& k = Kernel::get();
    std::vector<float> out ((size_t) std::ceil ((double) x.size() * ratio));
    for (size_t i = 0; i < out.size(); ++i)
    {
        const double t = (double) i / ratio, w = Kernel::half / c;
        const auto a = std::max<int64_t> (0, (int64_t) std::ceil (t - w));
        const auto b = std::min<int64_t> ((int64_t) x.size() - 1, (int64_t) std::floor (t + w));
        double sum = 0;
        for (auto n = a; n <= b; ++n) sum += x[(size_t) n] * k ((t - (double) n) * c);
        out[i] = (float) (sum * c);
    }
    return Strip::fromSamples (out);
}

/** Offline: plays a tape perfectly at this speed. */
inline std::vector<float> toAudio (const Strip& s, double sampleRate, double ips)
{
    const double ratio = ips * density / sampleRate;
    ReplayHead head;
    std::vector<float> out ((size_t) std::ceil ((double) s.length() / ratio));
    for (size_t i = 0; i < out.size(); ++i) out[i] = head.read (s, (double) i * ratio, ratio);
    return out;
}
}
