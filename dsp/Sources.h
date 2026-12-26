#pragma once
#include "bfo/Engine.h"
#include "Sound.h"
#include <array>
#include <vector>

/** The Workshop's sound sources: twelve oscillators, the keying units, a wobbulator, noise and the gunfire
    generator. Plain C++. Everything advances sample by sample or on a fixed 32-sample tick counted from
    begin(), so the result does not depend on the size of the audio blocks. */
namespace sources
{
using tape::pi;
constexpr int oscillators = 12, circuits = 12;

/** Attack time constants in seconds, from BBC Monograph 51: 10k with 1, 3 and 7 uF. */
constexpr std::array<double, 3> attackSeconds { 0.01, 0.03, 0.07 };
/** The monograph gives 0.2 to 5 s in ten steps, then infinity. Equal ratios between steps are a guess. */
constexpr int decaySteps = 11, holdPosition = decaySteps;
inline double decaySeconds (int position) { return position >= holdPosition ? -1.0 : 0.2 * std::pow (25.0, std::max (0, position) / 10.0); }

/** Read from the front panel of a Bruel & Kjaer 1022. Position 0 is off. */
constexpr std::array<double, 9> wobbleRates { 0, 1, 1.6, 2.5, 4, 6.3, 10, 16, 25 }, wobbleDepths { 0, 10, 16, 25, 40, 63, 100, 160, 250 };

constexpr std::array<bfo::Shape, 4> wobbleShapes { bfo::Shape::sawUp, bfo::Shape::sawDown, bfo::Shape::sine, bfo::Shape::triangle };

struct Settings
{
    struct Oscillator { double hz = 440; bool square = false; float mark = 0.5f, level = 0.7f; bool steady = false; };
    struct Circuit { int attack = 0; double decay = 0.2; int feed = 0; };       // attack -1: simply switched on; decay < 0: held
    std::array<Oscillator, oscillators> oscillator;
    unsigned tapped = 0;                                                        // oscillators whose own jacks are in use, as bits
    std::array<Circuit, circuits> circuit;
    double edge = 13000;                                                        // how far up a square wave's harmonics reach, c/s
    float keyLevel = 1, drift = 1.5f;                                           // drift in cents
    struct { bool on = false; double hz = 440, rate = 0, depth = 0, scan = 0; float level = 0.5f; int shape = 0; double increment = 0; } wobbulator;       // shape 0: the plain sine of version 0.9; then as wobbleShapes, by the 1022 engine
    struct { bool on = false; float level = 0.3f; } noise;
    struct { double decay = 0.6, cutoff = 5000, rate = 0; bool ricochet = false; float level = 0.8f; } gun;    // rate 0: single shots
};
struct Outputs { float *steady, *keyed, *wobbulator, *noise, *gun; float* const* single = nullptr; };       // single: one for each oscillator

/** A step with nothing above the audio band, for square waves without false tones. */
class SmoothStep
{
public:
    static constexpr int half = 8, taps = 2 * half, fine = 128;
    static const SmoothStep& get() { static const SmoothStep s; return s; }
    /** Height at t samples after the step, less that of a sudden one. */
    float residue (double t) const
    {
        const double at = (t + half) * fine; const auto i = (size_t) at;
        if (at < 0 || i + 1 >= table.size()) return 0;
        const double f = at - (double) i;
        return (float) (table[i] + f * (table[i + 1] - table[i]) - (t >= 0 ? 1.0 : 0.0));
    }
private:
    SmoothStep() : table ((size_t) (taps * fine + 1))
    {
        const auto slope = [] (double t)
        {
            const double x = 0.92 * t, w = 0.42 + 0.5 * std::cos (pi * t / half) + 0.08 * std::cos (2 * pi * t / half);
            return w * (std::abs (x) < 1e-9 ? 1.0 : std::sin (pi * x) / (pi * x));
        };
        double sum = 0;
        for (size_t i = 1; i < table.size(); ++i)
        {
            const double a = (double) (i - 1) / fine - half, h = 1.0 / fine;
            sum += h / 6 * (slope (a) + 4 * slope (a + h / 2) + slope (a + h));
            table[i] = sum;
        }
        for (auto& v : table) v /= sum;
    }
    std::vector<double> table;
};

struct Biquad
{
    void lowPass (double sr, double hz, double q)
    {
        const double w = 2 * pi * std::min (hz, 0.45 * sr) / sr, a = std::sin (w) / (2 * q), c = std::cos (w), n = 1 / (1 + a);
        b0 = 0.5 * (1 - c) * n; b1 = (1 - c) * n; a1 = -2 * c * n; a2 = (1 - a) * n;
    }
    double process (double x) { const double y = b0 * x + s1; s1 = b1 * x - a1 * y + s2; s2 = b0 * x - a2 * y; return y; }
    double b0 = 1, b1 = 0, a1 = 0, a2 = 0, s1 = 0, s2 = 0;
};

/** The waveforms of a Jason AG-10. Described by Effectrode: the sine slightly misshapen, the square with sloping
    tops and ringing edges. The third harmonic is set near the 45 dB down heard in their clips; the rest is guessed. */
class Wave
{
public:
    void prepare (double sr) { soften (sr, 13000); slope = 1 - 2 * pi * 12 / sr; clear(); }
    /** Rounds off a square wave. Fully open it rings a little; lower settings only soften. */
    void soften (double sr, double hz) { ring.lowPass (sr, std::min (hz, 0.3 * sr), 0.6 + 0.7 * std::clamp ((hz - 6000) / 7000, 0.0, 1.0)); }
    void clear() { late.fill (0); fix.fill (0); at = 0; ring.s1 = ring.s2 = 0; last = tilt = 0; }

    static float sine (uint64_t phase)
    {
        const double s = std::sin (2 * pi * (double) phase / two64);
        return (float) (s + 0.006 * (s * s - 0.5) + 0.0056 * s * (3 - 4 * s * s));      // second at -50 dB, third at -45
    }
    /** phase and step: a whole cycle is 2^64. */
    float square (uint64_t phase, uint64_t step, double mark)
    {
        const auto fall = (uint64_t) (mark * two64);
        if (phase < step) edge (2, (double) phase / (double) step);
        if (phase >= fall && phase - fall < step) edge (-2, (double) (phase - fall) / (double) step);
        const auto old = (at + SmoothStep::half) % late.size();
        const double x = late[old] + fix[at] - (2 * mark - 1);
        fix[at] = 0; late[at] = phase < fall ? 1.0f : -1.0f;
        at = (at + 1) % late.size();
        const double y = ring.process (x);
        tilt = y - last + slope * tilt; last = y;
        return (float) (0.7 * tilt);
    }
private:
    static constexpr double two64 = 18446744073709551616.0;
    void edge (float height, double ago)
    {
        const auto& s = SmoothStep::get();
        for (size_t j = 0; j < fix.size(); ++j) fix[(at + j) % fix.size()] += height * s.residue ((double) j - SmoothStep::half + ago);
    }
    std::array<float, SmoothStep::taps> late {}, fix {};
    size_t at = 0; Biquad ring; double slope = 0.998, last = 0, tilt = 0;
};

/** One circuit of the keying unit, from Fig. 8 of the monograph. A push-pull valve passes the signal while its bias is
    near the working point. Pressing the key charges a capacitor towards it; letting go drains the capacitor slowly, and
    the note ends when the valve cuts off. So a note fades almost in a straight line and then stops, growing a little rough
    at the very end. The valve's cut-off is chosen so that the shortest decay is the 0.2 s stated. */
class Keyer
{
public:
    static constexpr double top = 37.9, cutOff = 32.7, span = top - cutOff;    // volts, from the resistor values
    static constexpr double swing = 0.12;                                      // signal at the grids, as a share of the span

    void press()  { down = true; volts = std::max (volts, cutOff - swing * span); }     // without the real unit's dead time of two time constants
    void release() { down = false; }
    void silence() { down = false; volts = 0; }
    bool sounding() const { return down || volts > cutOff - swing * span; }
    bool isDown() const { return down; }
    void set (double sr, const Settings::Circuit& c)
    {
        rise = 1 - std::exp (-1 / (sr * (c.attack < 0 ? 0.0002 : attackSeconds[(size_t) std::min (2, c.attack)])));
        fall = c.decay < 0 ? 1.0 : std::exp (-std::log (top / cutOff) / (c.decay * sr));
    }
    float process (float x)
    {
        if (down) volts += rise * (top - volts); else volts *= fall;
        const double w = (volts - cutOff) / span, s = swing * x, a = std::abs (s);
        if (w <= -a) return 0;
        const double y = a <= w ? 4 * a * w : (w + a) * (w + a);
        return (float) std::copysign (y / (4 * swing), s);
    }
private:
    double volts = 0, rise = 1, fall = 0; bool down = false;
};

class Sources
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        SmoothStep::get();                                                     // built here, not on the audio thread
        for (auto& o : osc) o.wave.prepare (sr);
        for (auto& c : key) { c.wave.prepare (sr); c.before.prepare (sr); }
        ricochet.prepare (sr); beat.prepare (sr);
        edge = edgeSet = 13000;
        begin (0);
    }

    /** Puts everything into a known, silent state, as if switched on at this time in the song. */
    void begin (double seconds)
    {
        start = seconds; clock = 0; snap = true; edgeSet = 0;
        for (size_t i = 0; i < osc.size(); ++i) { osc[i].phase = ((uint64_t) i * 0x9E3779B97F4A7C15ull) >> 8; osc[i].wave.clear(); osc[i].on = false; }
        for (auto& c : key) { c.keyer.silence(); c.wave.clear(); c.on = false; c.note = -1; c.over = 1; }
        hiss.seed = 0x1958u + (uint32_t) (int64_t) std::llround (seconds * 1000) * 2654435761u; if (hiss.seed == 0) hiss.seed = 1;
        powder.seed = hiss.seed ^ 0x5bd1e995u; if (powder.seed == 0) powder.seed = 1;
        carrier = wobble = scan = 0; beat.reset();
        trigger = false; shot = 0; again = 0; ricochetIn = -1; ricochetLevel = 0; for (auto& f : barrel) f.s1 = f.s2 = 0;
    }

    void press (int circuit, int octave, int note)
    {
        auto& c = key[(size_t) circuit];
        if (! c.on) { c.wave.clear(); c.on = true; }
        // The same circuit still ringing in another octave: a quick change-over, as a sudden one would click.
        else if (c.octave != octave && c.keyer.sounding()) { c.before = c.wave; c.octaveBefore = c.octave; c.over = 0; c.wave.clear(); }
        c.octave = octave; c.note = note; c.keyer.press();
    }
    void release (int note) { for (auto& c : key) if (c.note == note) c.keyer.release(); }
    void releaseAll() { for (auto& c : key) c.keyer.release(); trigger = false; }
    /** Ends notes held by the infinity position, quickly but without a click. */
    void letGo() { for (auto& c : key) { c.keyer.release(); c.hurry = c.on; } trigger = false; }
    bool sounding (int circuit) const { return key[(size_t) circuit].keyer.sounding(); }
    void fire (bool down) { if (down) { shoot(); again = 0; } trigger = down; }

    void process (const Settings& s, const Outputs& out, int n)
    {
        for (int i = 0; i < n; ++i)
        {
            if (clock % tick == 0) update (s);
            else if (i == 0) for (size_t c = 0; c < key.size(); ++c) key[c].keyer.set (sr, circuitNow (s, c));     // a key may just have gone down
            ++clock;

            float steady = 0, keyed = 0;
            for (auto& o : osc)
            {
                o.phase += o.step;
                if (! o.on) { if (out.single != nullptr) out.single[&o - osc.data()][i] = 0; continue; }
                o.gate += towards (o.wanted - o.gate, ramp);
                const auto which = (size_t) (&o - osc.data());
                const float x = o.level * tone (o, o.wave, 0, s.oscillator[which]);
                steady += o.gate * x;
                if (out.single != nullptr) out.single[which][i] = o.tapped ? 0.5f * x : 0.0f;
            }
            for (size_t c = 0; c < key.size(); ++c)
            {
                auto& k = key[c];
                if (! k.on) continue;
                const auto feed = (size_t) s.circuit[c].feed;
                const auto& o = osc[feed];
                float x = tone (o, k.wave, k.octave, s.oscillator[feed]);
                if (k.over < 1) { x = k.over * x + (1 - k.over) * tone (o, k.before, k.octaveBefore, s.oscillator[feed]); k.over += (float) (1 / (0.005 * sr)); }
                keyed += k.keyer.process (o.level * x);
            }
            out.steady[i] = 0.5f * steady; out.keyed[i] = 0.5f * keyLevel * keyed;

            if (s.wobbulator.shape > 0) out.wobbulator[i] = s.wobbulator.on || ! beat.silent() ? (float) beat.next (beatNow, 0, 0) : 0.0f;
            else
            {
            wobGate += towards ((s.wobbulator.on ? 1.0f : 0.0f) - wobGate, ramp);
            if (wobGate > 0)
            {
                double hz = wobHz;
                wobble += wobRate / sr; wobble -= std::floor (wobble);
                hz += s.wobbulator.depth * (wobRate > 0 ? std::sin (2 * pi * wobble) : 0.0);
                carrier += std::clamp (hz, 1.0, 0.45 * sr) / sr; carrier -= std::floor (carrier);
                out.wobbulator[i] = wobGate * wobLevel * (float) std::sin (2 * pi * carrier);
            }
            else out.wobbulator[i] = 0;
            }

            hissGate += towards ((s.noise.on ? 1.0f : 0.0f) - hissGate, ramp);
            const float h = hiss.next();
            out.noise[i] = hissGate * hissLevel * h;

            out.gun[i] = gunLevel * bang (s);
        }
    }

private:
    static constexpr int tick = 32;
    struct Osc { uint64_t phase = 0, step = 0; double pitch = 0; float level = 0, gate = 0, wanted = 0; bool on = false, tapped = false; Wave wave; };
    struct Key { Keyer keyer; Wave wave, before; int octave = 0, octaveBefore = 0, note = -1; float over = 1; bool on = false, hurry = false; };

    static float towards (float want, float most) { return std::clamp (want, -most, most); }      // move by at most this much

    Settings::Circuit circuitNow (const Settings& s, size_t c) const
    {
        auto k = s.circuit[c];
        if (key[c].hurry) k.decay = 0.08;
        return k;
    }

    /** Phases keep 56 bits for a cycle and 8 for counting cycles, so that notes octaves below can be read from them too. */
    float tone (const Osc& o, Wave& w, int octave, const Settings::Oscillator& s) const
    {
        const int shift = 8 + octave;
        if (o.pitch * std::exp2 ((double) octave) > 0.45 * sr) return 0;
        const auto p = o.phase << shift, d = o.step << shift;
        return s.square ? w.square (p, d, s.mark) : Wave::sine (p);
    }

    void update (const Settings& s)
    {
        const double t = start + (double) clock / sr;
        const double glide = snap ? 1 : 1 - std::exp (-tick / (0.012 * sr));
        const auto fade = (float) glide;
        ramp = (float) (1 / (0.005 * sr));
        if (snap) edge = s.edge; else edge += glide * (s.edge - edge);
        if (std::abs (edge - edgeSet) > 0.5)
        {
            edgeSet = edge;
            for (auto& o : osc) o.wave.soften (sr, edge);
            for (auto& k : key) k.wave.soften (sr, edge);
        }
        for (size_t i = 0; i < osc.size(); ++i)
        {
            // Each drifts in its own slow way. How much the real ones drifted is not known.
            auto& o = osc[i]; const auto& w = s.oscillator[i]; const double k = 1 + 0.137 * (double) i;
            o.pitch = snap ? w.hz : o.pitch * std::exp (glide * std::log (w.hz / o.pitch));
            const double cents = s.drift * (0.6 * std::sin (2 * pi * t * 0.031 * k + 2.4 * (double) i) + 0.4 * std::sin (2 * pi * t * 0.107 * k + 5.1 * (double) i));
            o.step = (uint64_t) (std::min (0.5, o.pitch * std::exp2 (cents / 1200) / sr) * 72057594037927936.0);
            const double breath = 1 + 0.004 * std::sin (2 * pi * t * 0.61 * k + (double) i) + 0.002 * std::sin (2 * pi * t * 2.3 * k);
            o.level += fade * (w.level * (float) breath - o.level);
            o.wanted = w.steady ? 1.0f : 0.0f; if (snap) o.gate = o.wanted;
            o.tapped = (s.tapped >> i) & 1;
            const bool on = w.steady || o.gate > 0 || o.tapped;
            if (on && ! o.on) o.wave.clear();
            o.on = on;
        }
        for (size_t c = 0; c < key.size(); ++c)
        {
            auto& k = key[c];
            if (k.on && ! k.keyer.sounding()) { k.on = false; k.hurry = false; k.keyer.silence(); }
            if (k.keyer.isDown()) k.hurry = false;
            k.keyer.set (sr, circuitNow (s, c));
        }
        keyLevel += fade * (s.keyLevel - keyLevel);

        const auto& w = s.wobbulator;
        wobLevel += fade * (w.level - wobLevel); wobRate = w.rate;
        if (w.scan > 0)
        {
            // Automatic scanning turns the dial steadily through 20 to 20,000 c/s, over and over.
            const double x = std::log10 (std::max (20.0, w.hz) / 20) / 3 + scan;
            wobHz = 20 * std::pow (1000.0, x - std::floor (x));
            if (w.on) scan += tick / (w.scan * sr);
        }
        else { scan = 0; wobHz = snap ? w.hz : wobHz + glide * (w.hz - wobHz); }
        hissLevel += fade * (s.noise.level - hissLevel);
        if (w.shape > 0)
        {
            beatNow.dial = w.scan > 0 ? wobHz : w.hz; beatNow.increment = w.increment; beatNow.level = w.level; beatNow.attenuator = 1; beatNow.stop = ! w.on;
            beatNow.source = w.rate > 0 ? bfo::Source::internal : bfo::Source::off; if (w.rate > 0) beatNow.rate = w.rate; beatNow.deviation = w.depth;
            beatNow.shape = wobbleShapes[(size_t) std::min (3, w.shape - 1)];
        }
        if (snap) { wobGate = w.on ? 1.0f : 0.0f; hissGate = s.noise.on ? 1.0f : 0.0f; }

        gunLevel += fade * (s.gun.level - gunLevel);
        barrel[0].lowPass (sr, s.gun.cutoff, 0.541); barrel[1].lowPass (sr, s.gun.cutoff, 1.307);
        loud = (float) std::min (6.0, std::sqrt (5000 / std::max (50.0, s.gun.cutoff)));       // so that distant shots can still be heard
        // Rapid fire needs a shorter decay, or the shots blur together.
        const double decay = s.gun.rate > 0 ? std::min (s.gun.decay, 0.8 / s.gun.rate) : s.gun.decay;
        shotFall = std::exp (-6.9 / (decay * sr));
        snap = false;
    }

    void shoot()
    {
        shot = 1;
        ricochetHz = 2600 * (1 + 0.3 * powder.next());
        ricochetIn = (int64_t) (0.07 * sr);
    }

    /** Monograph section 4.7: gated white noise, dying away exponentially, through a low-pass filter; then, for a
        ricochet, a pulsed oscillator rich in harmonics whose pitch falls, gated off before it gets too low. */
    float bang (const Settings& s)
    {
        if (trigger && s.gun.rate > 0 && ++again >= (int64_t) (sr / s.gun.rate)) { again = 0; shoot(); }
        const float n = powder.next();
        double y = 0;
        if (shot > 1e-6) { y = shot * n; shot *= shotFall; } else shot = 0;
        y = loud * barrel[1].process (barrel[0].process (y));
        if (std::abs (barrel[1].s1) + std::abs (barrel[0].s1) < 1e-15) for (auto& f : barrel) f.s1 = f.s2 = 0;
        if (ricochetIn >= 0 && --ricochetIn < 0 && s.gun.ricochet) { ricochetLevel = 1; ricochetPhase = 0; ricochet.clear(); }
        if (ricochetLevel > 0)
        {
            const auto step = (uint64_t) (ricochetHz / sr * 18446744073709551616.0);
            ricochetPhase += step;
            ricochetHz *= std::exp (-1 / (0.42 * sr));
            if (ricochetHz < 650) ricochetLevel -= 1 / (0.03 * sr);
            y += 0.3 * std::max (0.0, ricochetLevel) * ricochetHz / 2600 * ricochet.square (ricochetPhase, step, 0.3);
        }
        return (float) y;
    }

    double sr = 48000, start = 0; int64_t clock = 0; bool snap = true;
    std::array<Osc, oscillators> osc; std::array<Key, circuits> key;
    float ramp = 0.01f, keyLevel = 1; double edge = 13000, edgeSet = 13000;
    double carrier = 0, wobble = 0, scan = 0, wobHz = 440, wobRate = 0; float wobGate = 0, wobLevel = 0;
    bfo::Engine beat; bfo::Params beatNow;       // the 1022, as in its own plugin
    tape::Noise hiss, powder; float hissGate = 0, hissLevel = 0;
    bool trigger = false; double shot = 0, shotFall = 0.999; int64_t again = 0, ricochetIn = -1; float gunLevel = 0, loud = 1;
    std::array<Biquad, 2> barrel; Wave ricochet; double ricochetHz = 2600, ricochetLevel = 0; uint64_t ricochetPhase = 0;
};
}
