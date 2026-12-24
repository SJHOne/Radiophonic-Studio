// Renders a few minutes' worth of Workshop techniques to WAV files, using only the tape engine.
#include "Bench.h"
#include <cstdio>
#include <string>
using namespace tape;
using Audio = std::vector<float>;
constexpr double sr = 48000;

static void save (const std::string& path, const Audio& x)
{
    double peak = 1e-9;
    for (auto v : x) peak = std::max (peak, (double) std::abs (v));
    const double g = 0.8 / peak;
    auto* f = std::fopen (path.c_str(), "wb");
    if (f == nullptr) { std::printf ("cannot write %s\n", path.c_str()); std::exit (1); }
    const uint32_t bytes = (uint32_t) x.size() * 2, rate = (uint32_t) sr;
    auto u32 = [f] (uint32_t v) { std::fwrite (&v, 4, 1, f); };
    auto u16 = [f] (uint16_t v) { std::fwrite (&v, 2, 1, f); };
    std::fwrite ("RIFF", 1, 4, f); u32 (36 + bytes); std::fwrite ("WAVEfmt ", 1, 8, f); u32 (16);
    u16 (1); u16 (1); u32 (rate); u32 (rate * 2); u16 (2); u16 (16); std::fwrite ("data", 1, 4, f); u32 (bytes);
    for (auto v : x) u16 ((uint16_t) (int16_t) std::lround (v * g * 32767));
    std::fclose (f);
    std::printf ("%s  %.1f s\n", path.c_str(), (double) x.size() / sr);
}

/** Something like a struck lampshade: a few inharmonic partials. */
static Audio strike()
{
    Audio x ((size_t) (sr * 3), 0.0f);
    const double hz[] = { 220, 607, 1189, 1967, 2935 }, level[] = { 0.3, 0.22, 0.16, 0.1, 0.06 };
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr;
        for (int p = 0; p < 5; ++p) x[i] += (float) (level[p] * std::min (1.0, t / 0.002) * std::exp (-t * (1.3 + 0.9 * p)) * std::sin (2 * pi * hz[p] * t));
    }
    return x;
}

struct Session
{
    Bench bench; BenchSettings s;
    Session() { bench.prepare (sr); s.drive = Drive::play; s.wow = 0.0008f; s.flutter = 0.0004f; }
    Audio run (double seconds, const Audio* in = nullptr, int machine = 0)
    {
        Audio y;
        size_t at = 0;
        for (auto left = (int64_t) (seconds * sr); left > 0; left -= 256)
        {
            Audio a (256, 0.0f), o (256);
            if (in != nullptr) for (size_t i = 0; i < 256 && at + i < in->size(); ++i) a[i] = (*in)[at + i];
            at += 256;
            const float* ip[maxMachines] = { a.data() };
            float* op[maxMachines] = {};
            op[machine] = o.data();
            bench.process (ip, op, 256, s);
            bench.service();
            y.insert (y.end(), o.begin(), o.end());
        }
        return y;
    }
};
static Audio play (const Strip& t, double ips, double seconds)
{
    Session x; x.bench.load (t); x.s.ips = ips; x.bench.setPosition (1.5);
    return x.run (seconds);
}

int main (int argc, char** argv)
{
    const std::string dir = argc > 1 ? std::string (argv[1]) + "/" : "";
    const auto note = strike();
    const auto tape = fromAudio (note, sr, 15);

    // One strike: as recorded, half speed, double speed, then backwards.
    Audio x = play (tape, 15, 3);
    for (auto& y : { play (tape, 7.5, 5), play (tape, 30, 1.5), play (tape.turnedOver(), 15, 3.2) }) x.insert (x.end(), y.begin(), y.end());
    save (dir + "1 one strike - speeds and reverse.wav", x);

    // A tune made as the Workshop did: dub the strike at a speed for each note, cut to length, join, loop.
    // Blank leader lets the machine reach speed first. Each cut falls in the silence just before the
    // strike, so the slanted join has finished before the note begins and nothing starts mid-wave.
    const auto withLeader = Strip::join (Strip::blank (20), tape);
    Strip tune;
    const int semitones[] = { 0, 3, 7, 12, 10, 7, 3, 5 };
    for (int n : semitones)
    {
        const double ips = 15 * std::pow (2.0, n / 12.0);
        const auto dub = play (withLeader, ips, 20 / ips + 1);
        size_t onset = 0;
        while (onset < dub.size() && std::abs (dub[onset]) < 0.02f) ++onset;
        const auto cut = (int64_t) ((double) onset / sr * 15 * density) - inches (0.16);
        tune = Strip::join (tune, fromAudio (dub, sr, 15).piece (cut, cut + inches (3.75)));   // 3.75 in = a quarter second
    }
    save (dir + "2 eight cut notes on a loop.wav", play (tune.looped(), 15, 8));

    // Three machines, one tape, feedback from each, then pushed over unity and back.
    Session e; e.bench.load (Strip::blank (900));
    e.s.machines = 3; e.s.machineSpacing = 9; e.s.machine[0].record = true;
    e.s.feedback[0][0] = 0.25f; e.s.feedback[1][0] = 0.3f; e.s.feedback[2][0] = 0.3f;
    x = e.run (7, &note);
    e.s.feedback[2][0] = 0.75f; auto y = e.run (10); x.insert (x.end(), y.begin(), y.end());
    e.s.feedback[2][0] = 0.2f; y = e.run (6); x.insert (x.end(), y.begin(), y.end());
    save (dir + "3 three-machine echo running away.wav", x);

    // Slowing the loop to a stop.
    Session v; v.bench.load (tune.looped()); v.s.ips = 15;
    x = v.run (3); v.s.drive = Drive::stop; v.s.stopSeconds = 6; y = v.run (6); x.insert (x.end(), y.begin(), y.end());
    save (dir + "4 loop winding down.wav", x);
}
