#pragma once
#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>

/** A beat frequency oscillator, after the Bruel & Kjaer Type 1022. Plain C++, no JUCE.
    Page numbers in these files are those printed in its instruction manual. */
namespace bfo
{
constexpr double pi = 3.14159265358979323846;
constexpr double lowest = 20, highest = 20000;

/** The main scale is logarithmic (p. 5): 0 is 20 c/s and 1 is 20,000 c/s. Keys may go beyond either end. */
inline double toDial (double hz) { return std::log (hz / lowest) / std::log (highest / lowest); }
inline double fromDial (double x) { return lowest * std::pow (highest / lowest, x); }

/** Panel markings, p. 13. */
constexpr std::array<double, 8> wobbleRates { 1, 1.6, 2.5, 4, 6.3, 10, 16, 25 };
constexpr std::array<double, 9> deviations { 0, 10, 16, 25, 40, 63, 100, 160, 250 };
constexpr std::array<double, 5> compressorSpeeds { 0, 30, 100, 300, 1000 };      // dB a second; 0 is off

/** Coefficient of a one-pole smoother with this time constant. */
inline double towards (double seconds, double sampleRate) { return seconds <= 0 ? 1.0 : 1 - std::exp (-1 / (seconds * sampleRate)); }
}
