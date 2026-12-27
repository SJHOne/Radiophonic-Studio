#pragma once
#include "Sources.h"
#include "Stabiliser.h"
#include "crystal/Engine.h"

/** The Workshop's treatments, listed in BBC Monograph 51: filters, response control, octave filter, ring modulators,
    square-wave shaper and limiter, with Dave Young's Crystal Palace. The monograph names them but gives no circuits,
    so every figure here is a guess to be tuned by ear. Plain C++; results do not depend on block size. */
namespace treatments
{
using tape::pi;
enum Unit { filter1, filter2, bands, response, ring1, ring2, shaper, limiter, palace, mixer, stabiliser, units };

/** Nine cut-offs each, as stated; which nine is not. Position 0 is out of circuit. */
constexpr std::array<double, 10> highPass { 0, 60, 120, 250, 500, 1000, 1600, 2500, 4000, 6000 }, lowPass { 0, 10000, 7000, 5000, 3500, 2500, 1500, 1000, 500, 250 };
constexpr std::array<double, 8> bandCentres { 63, 125, 250, 500, 1000, 2000, 4000, 8000 };
constexpr std::array<int, 7> beatsPerTurn { 0, 1, 2, 4, 8, 16, 32 };

struct Settings
{
    struct { int high = 0, low = 0; } filter[2];
    std::array<float, 8> band {}; bool narrow = false;
    double responseHz = 1000, responseDb = 0;
    struct { double hz = 30; float diodes = 0.5f, level = 1; bool carrierIn = false; } ring[2];
    double shaperDb = 30; float shaperLevel = 0.5f;
    double limiterDb = 12, recovery = 0.4;
    crystal::Params palace;
    std::array<float, 4> mix { 1, 1, 1, 1 };
    struct { double hz = 5; float direct = 0, trim = 0, level = 1; } shift;          // direct at 1: as much as the moved sound. trim: how far out of balance
    crystal::Transport transport;
};

/** Doubles the sample rate and back, so that shaping a wave makes no false tones. Two chains of allpass filters. */
class Doubler
{
public:
    void clear() { for (auto* c : { &ua, &ub, &da, &db }) *c = {}; }
    void up (double x, double& first, double& second) { first = ua.run (a, x); second = ub.run (b, x); }
    double down (double first, double second) { return 0.5 * (da.run (a, second) + db.run (b, first)); }
private:
    using Set = std::array<double, 6>;
    static constexpr Set a { 0.036681502163648017, 0.2746317593794541, 0.56109896978791948, 0.769741833862266, 0.8922608180038789, 0.962094548378084 },
                         b { 0.13654762463195771, 0.42313861743656667, 0.6775400499741616, 0.839889624849638, 0.9315419599631839, 0.9878163707328971 };
    struct Chain
    {
        std::array<double, 6> in {}, out {};
        double run (const Set& k, double x) { for (size_t i = 0; i < 6; ++i) { const double y = k[i] * (x - out[i]) + in[i]; in[i] = x; out[i] = y; x = y; } return x; }
    };
    Chain ua, ub, da, db;
};

class Treatments
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate; engine.prepare (sr);
        for (auto& d : dc) d.prepare (sr);
        shifter.dome.prepare (sr);
        begin();
    }
    /** Everything into a known state. */
    void begin() { for (int u = 0; u < units; ++u) rest (u); awake.fill (false); }

    /** Runs one unit. in: one signal, two for a ring modulator (signal, carrier), sixteen for the Crystal Palace, four for the mixer; any may be
        null. A unit with nothing plugged in rests, and starts afresh when something is. */
    void run (int u, const Settings& s, const float* const* in, float* out, int n)
    {
        bool fed = in[0] != nullptr;
        for (int i = 1; i < (u == palace ? crystal::numInputs : u == mixer ? 4 : 1); ++i) fed = fed || in[i] != nullptr;
        auto& on = awake[(size_t) u];
        if (! fed) { if (on) { rest (u); on = false; } std::fill_n (out, n, 0.0f); return; }
        on = true;
        if (u == palace)
        {
            if (fresh[palace]) { engine.restart (s.palace, s.transport); fresh[palace] = false; }
            std::array<float, 64> spare;
            for (int at = 0; at < n; at += 64)
            {
                std::array<const float*, crystal::numInputs> p; for (size_t i = 0; i < p.size(); ++i) p[i] = in[i] != nullptr ? in[i] + at : nullptr;
                auto t = s.transport; t.ppq += at * t.bpm / (60 * sr);
                engine.process (p.data(), out + at, spare.data(), std::min (64, n - at), s.palace, t, false);
            }
        }
        else for (int i = 0; i < n; ++i)
        {
            if (count[(size_t) u]++ % tick == 0) update (u, s);
            if (u == mixer) { double y = 0; for (size_t k = 0; k < 4; ++k) if (in[k] != nullptr) y += mixing[k].value * in[k][i]; out[i] = (float) y; continue; }
            const double x = in[0][i];
            switch (u)
            {
                case filter1: case filter2: out[i] = (float) filters[u - filter1].process (x); break;
                case bands:    out[i] = (float) band (x); break;
                case response: out[i] = (float) peak.process (x); break;
                case ring1: case ring2: { auto& r = rings[u - ring1]; out[i] = (float) dc[(size_t) u].process ((float) r.process (x, in[1] != nullptr ? in[1][i] : r.oscillator (sr))); break; }
                case shaper:   out[i] = (float) dc[(size_t) u].process ((float) square.process (x)); break;
                case stabiliser: out[i] = (float) dc[(size_t) u].process ((float) shifter.process (below12k[1].process (below12k[0].process (x)))); break;
                case limiter:  out[i] = (float) limit.process (x); break;
                default: break;
            }
        }
        // Loops of cords can build up; amplifiers give out before numbers do.
        bool broken = false;
        for (int i = 0; i < n; ++i) { broken = broken || ! std::isfinite (out[i]); out[i] = broken ? 0.0f : tape::overload (out[i], 4.0f); }
        if (broken) rest (u);
    }

    double palaceAngle() const { return engine.pickupAngle(); }
    double palaceSpeed() const { return engine.motor.velocity; }

private:
    static constexpr int tick = 32;
    using Biquad = sources::Biquad;

    /** Moves a setting smoothly, once a tick. */
    struct Glide
    {
        double value = 0;
        double to (double target, bool now, double k) { value = now ? target : value + k * (target - value); if (std::abs (target - value) < 1e-9 * (1 + std::abs (target))) value = target; return value; }
    };

    /** Second-order section with its own three numerators. */
    struct Section
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
        double process (double x) { const double y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b2 * x - a2 * y; return y; }
        void high (double sr, double hz, double q) { const double w = 2 * pi * std::min (hz, 0.45 * sr) / sr, a = std::sin (w) / (2 * q), c = std::cos (w), n = 1 / (1 + a); b0 = b2 = 0.5 * (1 + c) * n; b1 = -(1 + c) * n; a1 = -2 * c * n; a2 = (1 - a) * n; }
        void band (double sr, double hz, double q) { const double w = 2 * pi * std::min (hz, 0.45 * sr) / sr, a = std::sin (w) / (2 * q), n = 1 / (1 + a); b0 = a * n; b1 = 0; b2 = -b0; a1 = -2 * std::cos (w) * n; a2 = (1 - a) * n; }
        void bell (double sr, double hz, double db, double q) { const double A = std::pow (10.0, db / 40), w = 2 * pi * std::min (hz, 0.45 * sr) / sr, a = std::sin (w) / (2 * q), n = 1 / (1 + a / A); b0 = (1 + a * A) * n; b1 = a1 = -2 * std::cos (w) * n; b2 = (1 - a * A) * n; a2 = (1 - a / A) * n; }
    };

    struct Pass
    {
        Section high[2]; Biquad low[2]; double highIn = 0, lowIn = 0; Glide highHz, lowHz, highMix, lowMix;
        double process (double x)
        {
            const double h = high[1].process (high[0].process (x)); x += highIn * (h - x);
            const double l = low[1].process (low[0].process (x)); return x + lowIn * (l - x);
        }
    };
    /** Four diodes in a ring. Fully "diode" they switch the signal over by the carrier, with a dead zone where
        neither pair conducts: the gritty edge that White credits for the Dalek voice. At zero it multiplies perfectly. */
    struct Ring
    {
        Doubler signal, carrier; double phase = 0, hz = 30, mix = 0.5, level = 1; Glide pitch, diodes, output;
        static double conduct (double v) { v = std::abs (v); constexpr double from = 0.05, full = 0.2; return v <= from ? 0 : v < full ? (v - from) * (v - from) / (2 * (full - from)) : v - 0.5 * (full + from); }
        double oscillator (double sr) { phase += hz / sr; phase -= std::floor (phase); return std::sin (2 * pi * phase); }
        double mixed (double x, double c) const { return (1 - mix) * x * c + mix * (conduct (0.5 * c + x) - conduct (0.5 * c - x)) * 0.5; }
        double process (double x, double c)
        {
            double x0, x1, c0, c1; signal.up (x, x0, x1); carrier.up (c, c0, c1);
            return level * signal.down (mixed (x0, c0), mixed (x1, c1));
        }
    };

    struct Shaper
    {
        Doubler outer, inner; double drive = 1, level = 0.5, loud = 0, fall = 0.999; Biquad soft; Glide db, output;
        double process (double x)
        {
            // Amplified until it is square. Hiss alone is not enough to set it off.
            loud = std::max (std::abs (x), loud * fall);
            const double e = loud * loud * loud * loud, gate = e / (e + 1.6e-11), d = drive * gate;
            double p[2], y[2]; outer.up (x, p[0], p[1]);
            for (int i = 0; i < 2; ++i) { double a, b; inner.up (p[i], a, b); y[i] = inner.down (std::tanh (d * a), std::tanh (d * b)); }
            return level * soft.process (outer.down (y[0], y[1]));
        }
    };

    struct Limit
    {
        double gain = 1, envelope = 0, rise = 0.1, fall = 0.999; Glide db;
        double process (double x)
        {
            constexpr double ceiling = 0.5;
            x *= gain; const double a = std::abs (x);
            envelope = a > envelope ? envelope + rise * (a - envelope) : std::max (a, envelope * fall);
            return tape::overload ((float) (envelope > ceiling ? x * ceiling / envelope : x), 1.2f);
        }
    };

    double band (double x)
    {
        double y = 0;
        // Neighbours are turned over in turn, so that they join smoothly instead of cancelling where they meet.
        for (size_t b = 0; b < bandCentres.size(); ++b) { const double v = bank[b][1].process (bank[b][0].process (x)); y += (b % 2 == 0 ? 1 : -1) * bandLevel[b].value * v; }
        return y;
    }

    void rest (int u)
    {
        count[(size_t) u] = 0; fresh[(size_t) u] = true; dc[(size_t) u].y = dc[(size_t) u].last = 0; dc[(size_t) u].jumped = true;
        if (u == filter1 || u == filter2) filters[u - filter1] = {};
        else if (u == bands) bank = {};
        else if (u == response) peak = {};
        else if (u == ring1 || u == ring2) rings[u - ring1] = {};
        else if (u == shaper) square = {};
        else if (u == limiter) limit = {};
        else if (u == stabiliser) { shifter.dome.clear(); shifter.phase = 0; for (auto& c : below12k) c = {}; }
    }

    void update (int u, const Settings& s)
    {
        const bool now = fresh[(size_t) u]; const double k = 1 - std::exp (-tick / (0.012 * sr)); fresh[(size_t) u] = false;
        if (u == filter1 || u == filter2)
        {
            auto& f = filters[u - filter1]; const auto& p = s.filter[u - filter1];
            f.highIn = f.highMix.to (p.high > 0 ? 1 : 0, now, k); f.lowIn = f.lowMix.to (p.low > 0 ? 1 : 0, now, k);
            const double h = std::exp (f.highHz.to (std::log (p.high > 0 ? highPass[(size_t) p.high] : f.highHz.value > 0 ? std::exp (f.highHz.value) : 60), now, k)),
                         l = std::exp (f.lowHz.to (std::log (p.low > 0 ? lowPass[(size_t) p.low] : f.lowHz.value > 0 ? std::exp (f.lowHz.value) : 10000), now, k));
            const double q[] = { 0.541, 1.307 }; for (int i = 0; i < 2; ++i) { f.high[i].high (sr, h, q[i]); f.low[i].lowPass (sr, l, q[i]); }
        }
        else if (u == bands)
        {
            const double q = width.to (s.narrow ? 5.0 : 1.414, now, k);
            for (size_t b = 0; b < bandCentres.size(); ++b) { bandLevel[b].to (s.band[b], now, k); for (auto& f : bank[b]) f.band (sr, bandCentres[b], q); }
        }
        else if (u == stabiliser)
        {
            shifter.step = shiftHz.to (s.shift.hz, now, k) / sr; shifter.direct = shiftDirect.to (s.shift.direct, now, k); shifter.trim = shiftTrim.to (s.shift.trim, now, k); shifter.level = shiftLevel.to (s.shift.level, now, k);
            const double q[] = { 0.541, 1.307 }; for (size_t i = 0; i < 2; ++i) below12k[i].lowPass (sr, 12000, q[i]);
        }
        else if (u == mixer) for (size_t i = 0; i < 4; ++i) mixing[i].to (s.mix[i], now, k);
        else if (u == response) peak.bell (sr, std::exp (peakHz.to (std::log (s.responseHz), now, k)), peakDb.to (s.responseDb, now, k), 1.0);
        else if (u == ring1 || u == ring2)
        {
            auto& r = rings[u - ring1]; const auto& p = s.ring[u - ring1];
            r.hz = std::exp (r.pitch.to (std::log (p.hz), now, k)); r.mix = r.diodes.to (p.diodes, now, k); r.level = r.output.to (p.level, now, k);
        }
        else if (u == shaper)
        {
            square.drive = std::pow (10.0, square.db.to (s.shaperDb, now, k) / 20); square.level = square.output.to (s.shaperLevel, now, k);
            square.fall = std::exp (-1 / (0.05 * sr)); square.soft.lowPass (sr, 7000, 0.7);
        }
        else if (u == limiter) { limit.gain = std::pow (10.0, limit.db.to (s.limiterDb, now, k) / 20); limit.rise = 1 - std::exp (-1 / (0.0005 * sr)); limit.fall = std::exp (-1 / (s.recovery * sr)); }
    }

    double sr = 48000;
    std::array<int64_t, units> count {}; std::array<bool, units> fresh {}, awake {}; std::array<tape::DcBlock, units> dc;
    Pass filters[2]; std::array<std::array<Section, 2>, 8> bank {}; std::array<Glide, 8> bandLevel; Glide width; std::array<Glide, 4> mixing;
    Section peak; Glide peakHz, peakDb; Ring rings[2]; Shaper square; Limit limit; crystal::Engine engine;
    Stabiliser shifter; Biquad below12k[2]; Glide shiftHz, shiftDirect, shiftTrim, shiftLevel;
};

/** Works out in what order to run things that feed one another, so that sound passes along a chain of cords with no delay. Only a cord that
    closes a loop has to carry sound from a moment before. from[u] lists, as bits, what is plugged into u. */
template <int count> struct OrderOf
{
    std::array<int, count> sequence {}, place {};
    bool isLate (int source, int into) const { return place[(size_t) source] >= place[(size_t) into]; }
    explicit OrderOf (const std::array<unsigned, count>& from)
    {
        std::array<int, count> state {}; int n = 0;
        const auto visit = [&] (const auto& self, int u) -> void
        {
            if (state[(size_t) u] != 0) return;
            state[(size_t) u] = 1;
            for (int v = 0; v < count; ++v) if ((from[(size_t) u] >> v) & 1) self (self, v);
            place[(size_t) u] = n; sequence[(size_t) n++] = u;
        };
        for (int u = 0; u < count; ++u) visit (visit, u);
    }
};
using Order = OrderOf<units>;
}
