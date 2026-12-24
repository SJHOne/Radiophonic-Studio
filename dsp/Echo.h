#pragma once
#include "Sources.h"

/** The Workshop's three kinds of echo (BBC Monograph 51, section 4.6), of which two could be used at once.
    Drum: BBC Monograph 40 describes seven playback heads at irregular intervals, the last one feeding the recording head
    through an attenuator, and a flutter on sharp sounds. Plate: a steel sheet 3 by 6 feet, one to five seconds.
    Room: a loudspeaker and a microphone in a reverberant room, with low resonances. Other figures are guesses.
    Plain C++; nothing depends on block size. */
namespace echo
{
using tape::pi;
enum Device { plate, drum, room, devices };
constexpr int heads = 7;
constexpr std::array<double, heads> headPlaces { 0.137, 0.263, 0.359, 0.514, 0.633, 0.811, 1.0 };       // of the way round; irregular, but not the BBC's own

struct Settings
{
    std::array<int, 2> device { plate, drum };
    double plateSeconds = 2.5, plateBass = 80;            // reverberation time at 500 c/s; bass cut, c/s
    double drumSeconds = 0.24, drumRepeats = 0.5;         // to the last head; how much goes round again
    double roomSeconds = 1.4, roomDistance = 0.5;         // time; microphone from close (0) to the far corner (1)
    /** The two chains cannot share a device: the second gives way. */
    int deviceFor (int chain) const { return chain == 1 && device[1] == device[0] ? (device[0] + 1) % devices : device[(size_t) chain]; }
};

class Line
{
public:
    void prepare (int longest) { size_t n = 1; while (n < (size_t) longest + 4) n *= 2; x.assign (n, 0.0f); at = 0; }
    void clear() { std::fill (x.begin(), x.end(), 0.0f); }
    void write (double v) { at = (at + 1) & (x.size() - 1); x[at] = (float) v; }
    /** 0 is the sample just written. */
    double read (int ago) const { return x[(at - (size_t) ago) & (x.size() - 1)]; }
    double readBetween (double ago) const
    {
        const int i = (int) ago; const double f = ago - i, a = read (i > 0 ? i - 1 : 0), b = read (i), c = read (i + 1), d = read (i + 2);
        return b + 0.5 * f * (c - a + f * (2 * a - 5 * b + 4 * c - d + f * (3 * (b - c) + d - a)));
    }
private:
    std::vector<float> x; size_t at = 0;
};

/** Sixteen delay lines feeding one another without loss, but for a filter in each that sets how fast it dies away. */
class Reverberator
{
public:
    static constexpr int lines = 16;
    void prepare (double sampleRate, double shortest, double longest)
    {
        sr = sampleRate;
        for (int i = 0; i < lines; ++i)
        {
            length[(size_t) i] = prime ((int) (sr * shortest * std::pow (longest / shortest, (i + 0.31 * std::sin (i * 2.4)) / (lines - 1.0))));
            delay[(size_t) i].prepare (length[(size_t) i]);
        }
        int k = 0; for (double s : { 0.0047, 0.0071, 0.0113, 0.0031 }) { spreadLength[(size_t) k] = prime ((int) (s * sr)); spread[(size_t) k++].prepare ((int) (s * sr) + 200); }
        clear();
    }
    void clear() { for (auto& d : delay) d.clear(); for (auto& s : spread) s.clear(); state.fill (0); }
    /** Seconds to fall 60 dB in the bass and middle, and at the very top. */
    void set (double low, double high)
    {
        for (size_t i = 0; i < lines; ++i)
        {
            const double a = std::pow (10.0, -3.0 * length[i] / (sr * low)), r = std::pow (10.0, -3.0 * length[i] / (sr * high)) / a;
            b[i] = (1 - r) / (1 + r); g[i] = a * (1 - b[i]);
        }
        level = 0.5 / std::sqrt (low);                     // about as loud, however long it lasts
    }
    /** direct: how much of the sound is heard as soon as it has been spread out. */
    double process (double x, double direct = 0)
    {
        for (size_t k = 0; k < spread.size(); ++k) { const double d = spread[k].read (spreadLength[k] - 1), v = x + 0.65 * d; spread[k].write (v); x = d - 0.65 * v; }
        std::array<double, lines> v; double y = 0; const double spreadOut = x;
        for (size_t i = 0; i < lines; ++i) { state[i] = g[i] * delay[i].read (length[i] - 1) + b[i] * state[i]; v[i] = state[i]; y += (i * 5 % 7 < 3 ? -1 : 1) * v[i]; }
        for (size_t s = 1; s < lines; s *= 2) for (size_t i = 0; i < lines; i += 2 * s) for (size_t j = i; j < i + s; ++j) { const double p = v[j], q = v[j + s]; v[j] = p + q; v[j + s] = p - q; }
        for (size_t i = 0; i < lines; ++i) delay[i].write (0.25 * v[i] + (i % 3 == 1 ? -x : x));
        return level * y + direct * spreadOut;
    }
private:
    static int prime (int n) { for (n |= 1;; n += 2) { bool ok = true; for (int k = 3; ok && k * k <= n; k += 2) ok = n % k != 0; if (ok) return n; } }
    double sr = 48000, level = 1;
    std::array<Line, lines> delay; std::array<int, lines> length {}; std::array<double, lines> state {}, g {}, b {};
    std::array<Line, 4> spread; std::array<int, 4> spreadLength {};
};

class Echoes
{
public:
    void prepare (double sampleRate)
    {
        sr = sampleRate;
        sheet.prepare (sr, 0.019, 0.083); walls.prepare (sr, 0.0067, 0.031);      // the room's few, short paths give it its hollow bass
        ring.prepare ((int) (0.7 * sr)); air.prepare ((int) (0.12 * sr));
        // First reflections in a tiled room 4.6 by 3.4 by 2.7 metres, by the method of images.
        const double size[] = { 4.6, 3.4, 2.7 }, from[] = { 0.6, 0.7, 1.1 }, to[] = { 3.9, 2.6, 1.7 }; std::vector<std::pair<double, double>> all;
        for (int x = -2; x <= 2; ++x) for (int y = -2; y <= 2; ++y) for (int z = -2; z <= 2; ++z)
        {
            const int n[] = { x, y, z }; double d = 0; int hits = 0;
            for (int k = 0; k < 3; ++k) { const double image = n[k] % 2 == 0 ? n[k] * size[k] + from[k] : (n[k] + 1) * size[k] - from[k]; d += (image - to[k]) * (image - to[k]); hits += std::abs (n[k]); }
            d = std::sqrt (d); all.push_back ({ d / 343, 2.5 * std::pow (0.9, hits) / d });
        }
        std::sort (all.begin(), all.end());
        for (size_t i = 0; i < early.size(); ++i) early[i] = { std::max (1, (int) (all[i].first * sr)), all[i].second };
        begin();
    }
    void begin() { for (int d = 0; d < devices; ++d) rest (d); last = { -1, -1 }; }

    /** Runs one chain. Both must be run each time, the first one first. */
    void run (int chain, const Settings& s, const float* in, float* out, int n)
    {
        const int d = s.deviceFor (chain);
        if (chain == 0)                                    // anything unplugged since last time goes quiet
        {
            const int other = s.deviceFor (1);
            for (int old : last) if (old >= 0 && old != d && old != other) rest (old);
            last = { d, other };
        }
        auto& u = unit[(size_t) d];
        for (int i = 0; i < n; ++i)
        {
            const double x = in[i];
            if (! u.awake) { if (x == 0) { out[i] = 0; continue; } u.awake = true; u.count = 0; u.fresh = true; u.quiet = 0; }
            if (u.count++ % 32 == 0) { update (d, s, u.fresh); u.fresh = false; }
            const double y = d == plate ? playPlate (x) : d == drum ? playDrum (x) : playRoom (x);
            out[i] = tape::overload (std::isfinite (y) ? (float) y : 0.0f, 4.0f);
            if (! std::isfinite (y)) { rest (d); continue; }
            u.quiet = x == 0 && std::abs (y) < 1e-7 ? u.quiet + 1 : 0;
            if (u.quiet > (int) sr) rest (d);              // died away: costs nothing until the next sound
        }
    }
    bool isAwake (int device) const { return unit[(size_t) device].awake; }

private:
    struct OnePole { double a = 0, s = 0; void set (double sr, double hz) { a = 1 - std::exp (-2 * pi * hz / sr); } double low (double x) { return s += a * (x - s); } double high (double x) { return x - low (x); } };
    struct Glide { double value = 0; double to (double target, bool now, double k) { value = now ? target : value + k * (target - value); if (std::abs (target - value) < 1e-9 * (1 + std::abs (target))) value = target; return value; } };
    struct Unit { bool awake = false, fresh = true; int64_t count = 0; int quiet = 0; };

    double playPlate (double x)
    {
        // Bending waves: the top arrives first, and the bass trails after it.
        x = driver.low (x);
        for (auto& s : bend) { const double y = s + bendBy * x; s = x - bendBy * y; x = y; }
        return plateGain * cut[1].high (cut[0].high (sheet.process (x, 0.3)));
    }
    double playDrum (double x)
    {
        turn += 3.1 / sr; turn -= std::floor (turn);
        drumDelay += slow * (drumTarget - drumDelay);      // the motor takes a moment to change speed, and the pitch bends
        const double d = drumDelay * (1 + 0.0006 * std::sin (2 * pi * turn));
        double sum = 0, tail = 0;
        for (double p : headPlaces) { tail = ring.readBetween (d * p - 1); sum += tail; }
        const double again = backLow.low (backHigh.high (tail));
        ring.write (tape::overload ((float) (x + drumBack.value * again), 1.5f));
        return 0.42 * playLow.low (sum);
    }
    double playRoom (double x)
    {
        x = coneLow.low (coneLow2.low (coneHigh.high (x))); air.write (x);
        double near = 0; for (auto& [ago, gain] : early) near += gain * air.read (ago);
        return (0.62 - 0.42 * distance.value) * near + roomGain * (0.45 + 0.55 * distance.value) * walls.process (air.read (early[0].first));
    }

    void update (int d, const Settings& s, bool now)
    {
        const double k = 1 - std::exp (-32 / (0.03 * sr));
        if (d == plate)
        {
            const double t = plateTime.to (std::clamp (s.plateSeconds, 0.5, 6.0), now, k);
            sheet.set (t * 1.04, std::min (0.35 * t, 0.9)); driver.set (sr, 9000); bendBy = -0.75;
            const double c = plateCut.to (s.plateBass, now, k); for (auto& f : cut) f.set (sr, c);
        }
        else if (d == drum)
        {
            drumTarget = std::clamp (s.drumSeconds, 0.05, 0.6) * sr; if (now) drumDelay = drumTarget; slow = 1 - std::exp (-1 / (0.15 * sr));
            drumBack.to (s.drumRepeats, now, k); backLow.set (sr, 6500); backHigh.set (sr, 70); playLow.set (sr, 9000);
        }
        else
        {
            const double t = roomTime.to (std::clamp (s.roomSeconds, 0.2, 5.0), now, k); walls.set (t, 0.42 * t); distance.to (s.roomDistance, now, k);
            coneLow.set (sr, 7000); coneLow2.set (sr, 9000); coneHigh.set (sr, 90);
        }
    }
    void rest (int d)
    {
        unit[(size_t) d] = {};
        if (d == plate) { sheet.clear(); bend.fill (0); driver.s = 0; for (auto& f : cut) f.s = 0; }
        else if (d == drum) { ring.clear(); turn = 0; backLow.s = backHigh.s = playLow.s = 0; }
        else { walls.clear(); air.clear(); coneLow.s = coneLow2.s = coneHigh.s = 0; }
    }

    static constexpr double plateGain = 1, roomGain = 1;
    double sr = 48000; std::array<Unit, devices> unit; std::array<int, 2> last { -1, -1 };
    Reverberator sheet, walls; std::array<double, 60> bend {}; double bendBy = 0; OnePole driver, cut[2]; Glide plateTime, plateCut;
    Line ring; double turn = 0, drumDelay = 0, drumTarget = 0, slow = 0; Glide drumBack; OnePole backLow, backHigh, playLow;
    Line air; std::array<std::pair<int, double>, 24> early {}; OnePole coneLow, coneLow2, coneHigh; Glide roomTime, distance;
};
}
