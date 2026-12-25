#pragma once
#include "Edits.h"
#include <juce_core/juce_core.h>
#include <complex>

/** Measuring a piece of tape: how loud, when, and what is in it. */
namespace assistant
{
inline juce::var object (std::initializer_list<std::pair<const char*, juce::var>> items) { auto* o = new juce::DynamicObject(); for (auto& [k, v] : items) if (! v.isVoid()) o->setProperty (k, v); return juce::var (o); }
inline double rounded (double x, int places = 2) { const double k = std::pow (10.0, places); return std::round (x * k) / k; }
inline double decibels (double x) { return rounded (20 * std::log10 (std::max (x, 1e-6)), 1); }

inline void fft (std::vector<std::complex<double>>& x)
{
    const size_t n = x.size();
    for (size_t i = 1, j = 0; i < n; ++i) { size_t bit = n >> 1; for (; j & bit; bit >>= 1) j ^= bit; j ^= bit; if (i < j) std::swap (x[i], x[j]); }
    for (size_t len = 2; len <= n; len <<= 1)
    {
        const auto step = std::polar (1.0, -2 * tape::pi / (double) len);
        std::vector<std::complex<double>> w (len / 2, 1.0); for (size_t k = 1; k < w.size(); ++k) w[k] = k % 64 == 0 ? std::polar (1.0, -2 * tape::pi * (double) k / (double) len) : w[k - 1] * step;
        for (size_t i = 0; i < n; i += len) for (size_t k = 0; k < len / 2; ++k) { const auto a = x[i + k], b = x[i + k + len / 2] * w[k]; x[i + k] = a + b; x[i + k + len / 2] = a - b; }
    }
}

inline juce::var measure (const std::vector<float>& x, double sr)
{
    double sum = 0, peak = 0; for (float v : x) { sum += (double) v * v; peak = std::max (peak, (double) std::abs (v)); }
    const auto rms = [&] (size_t a, size_t b) { double e = 0; for (size_t i = a; i < b; ++i) e += (double) x[i] * x[i]; return std::sqrt (e / (double) std::max<size_t> (1, b - a)); };

    // Loudness in at most a hundred equal steps, and where sounds begin, to a hundredth of a second.
    juce::Array<juce::var> loudness, starts; const size_t steps = std::clamp<size_t> (x.size() / 480, 1, 100);
    for (size_t i = 0; i < steps; ++i) loudness.add (decibels (rms (x.size() * i / steps, x.size() * (i + 1) / steps)));
    const auto hop = (size_t) (sr / 100); double loudest = 0; std::vector<double> fine; for (size_t i = 0; i + hop <= x.size(); i += hop) { fine.push_back (rms (i, i + hop)); loudest = std::max (loudest, fine.back()); }
    bool on = false; for (size_t i = 0; i < fine.size() && starts.size() < 60; ++i) { const bool now = fine[i] > loudest * (on ? 0.18 : 0.35); if (now && ! on && loudest > 1e-4) starts.add (rounded ((double) i * 0.01)); on = now; }

    constexpr size_t size = 16384; std::vector<double> power (size / 2, 0.0); int frames = 0;
    for (size_t at = 0; at == 0 || at + size <= x.size(); at += size / 2, ++frames)
    {
        std::vector<std::complex<double>> f (size); for (size_t i = 0; i < size && at + i < x.size(); ++i) f[i] = x[at + i] * (0.5 - 0.5 * std::cos (2 * tape::pi * (double) i / (double) size));
        fft (f); for (size_t i = 0; i < power.size(); ++i) power[i] += std::norm (f[i]);
    }
    const double scale = 4.0 * 4.0 / ((double) size * (double) size * frames);          // a steady tone reads its peak
    for (auto& p : power) p = std::sqrt (p * scale);
    auto bands = juce::var (new juce::DynamicObject()); double weighted = 0, all = 0;
    for (double centre = 31.25; centre < sr / 2.5; centre *= 2)
    {
        double e = 0; for (auto i = (size_t) (centre / std::sqrt (2.0) / sr * size); i < std::min (power.size(), (size_t) (centre * std::sqrt (2.0) / sr * size)); ++i) e += power[i] * power[i];
        bands.getDynamicObject()->setProperty (juce::String (juce::roundToInt (centre)) + " c/s", decibels (std::sqrt (e / 1.5 / 2)));      // as rms; 1.5 for the window
    }
    for (size_t i = 1; i < power.size(); ++i) { const double e = power[i] * power[i]; weighted += e * (double) i; all += e; }
    std::vector<size_t> tops; for (size_t i = 3; i + 3 < power.size(); ++i) if (power[i] > power[i - 1] && power[i] >= power[i + 1] && power[i] > power[i - 3] * 1.5 && power[i] > power[i + 3] * 1.5) tops.push_back (i);
    std::sort (tops.begin(), tops.end(), [&] (size_t a, size_t b) { return power[a] > power[b]; }); if (tops.size() > 12) tops.resize (12);
    juce::Array<juce::var> partials;
    for (size_t i : tops)
    {
        if (power[i] < 1e-5 || power[i] < power[tops[0]] * 0.003) break;
        const double a = std::log (power[i - 1] + 1e-12), b = std::log (power[i] + 1e-12), c = std::log (power[i + 1] + 1e-12), shift = 0.5 * (a - c) / (a - 2 * b + c);
        partials.add (object ({ { "hz", rounded (((double) i + shift) * sr / size, 1) }, { "db", decibels (std::exp (b - 0.25 * (a - c) * shift)) } }));
    }
    return object ({ { "seconds", rounded ((double) x.size() / sr, 3) }, { "peak_db", decibels (peak) }, { "rms_db", decibels (std::sqrt (sum / (double) std::max<size_t> (1, x.size()))) },
                     { "centre_of_brightness_hz", all > 0 ? rounded (weighted / all * sr / size, 0) : 0.0 }, { "octave_bands_rms_db", bands }, { "strongest_partials", partials },
                     { "sounds_begin_at_seconds", starts }, { "loudness_step_seconds", rounded ((double) x.size() / sr / (double) steps, 4) }, { "loudness_db", loudness } });
}
}
