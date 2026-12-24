#pragma once
#include "Bench.h"

/** Razor-blade work, in inches, on whole tapes. No interface and no JUCE. */
namespace edits
{
using tape::Strip; using tape::inches;

inline Strip opened (const Strip& s) { return s.isLoop() ? s.piece (0, s.length(), 90, 90) : s; }

inline Strip copy (const Strip& s, double a, double b, double angle) { return s.piece (inches (a), inches (b), angle, angle); }

/** What is left when a..b is taken out and the ends joined. */
inline Strip without (const Strip& s, double a, double b, double angle)
{
    const auto from = inches (a), to = inches (b), len = s.length();
    if (s.isLoop())
        return Strip::join (s.piece (to, len, angle, 90), s.piece (0, from, 90, angle)).looped();
    return Strip::join (s.piece (0, from, angle, angle), s.piece (to, len, angle, angle));
}

inline Strip insert (const Strip& s, double at, const Strip& piece, double angle)
{
    const auto x = std::clamp<int64_t> (inches (at), 0, s.length());
    const auto all = Strip::join (Strip::join (s.piece (0, x, 90, angle), opened (piece)), s.piece (x, s.length(), angle, 90));
    return s.isLoop() ? all.looped() : all;
}

/** Loudest sample in each 1/100 inch from a to b. */
inline std::vector<float> envelope (const Strip& s, double a, double b)
{
    constexpr int step = 64;
    std::vector<float> e;
    size_t hint = 0;
    for (auto x = inches (a); x < inches (b); x += step)
    {
        float hi = 0;
        for (int i = 0; i < step; ++i) hi = std::max (hi, std::abs (s.read (x + i, hint)));
        e.push_back (hi);
    }
    return e;
}

/** The place nearest x for a clean cut: just before a sound begins, far enough ahead that a slanted
    cut has finished, or failing that the quietest spot. */
inline double beforeSound (const Strip& s, double x, double angle, double reach = 3.0)
{
    const double from = std::max (0.0, x - reach), to = std::min (s.lengthInches(), x + reach);
    const auto e = envelope (s, from, to);
    if (e.size() < 8) return x;
    const float peak = *std::max_element (e.begin(), e.end());
    if (peak <= 0) return x;
    const double slant = (double) tape::halfCut (angle) / tape::density;
    const size_t quiet = 5 + (size_t) (slant * 100);
    double best = -1;
    for (size_t i = 1; i < e.size(); ++i)
    {
        // A rise out of a quiet stretch at least as long as the cut.
        if (e[i] < 0.05f * peak || e[i - 1] >= 0.05f * peak) continue;
        size_t run = 0;
        while (run < quiet && run < i && e[i - 1 - run] < 0.05f * peak) ++run;
        if (run < quiet && run < i) continue;
        const double at = std::max (0.0, from + (double) i / 100 - slant - 0.02);
        if (best < 0 || std::abs (at - x) < std::abs (best - x)) best = at;
    }
    if (best >= 0) return best;
    const size_t w = std::max<size_t> (2, std::min (quiet, e.size() / 2));
    double least = 1e9;
    for (size_t i = 0; i + w <= e.size(); ++i)
    {
        double sum = 0;
        for (size_t k = 0; k < w; ++k) sum += e[i + k];
        if (sum < least) { least = sum; best = from + ((double) i + 0.5 * (double) w) / 100; }
    }
    return best;
}

/** Plays a piece on one machine at any speed while another records it at 15 ips: one real generation,
    done faster than real time. */
inline Strip dub (const Strip& piece, double ips, double nominalIps, const tape::BenchSettings& like)
{
    constexpr double sr = 48000, leader = 40, start = 5, runIn = 0.2;
    auto player = std::make_unique<tape::Bench>(), recorder = std::make_unique<tape::Bench>();
    player->prepare (sr); recorder->prepare (sr);
    player->load (Strip::join (Strip::join (Strip::blank (leader), opened (piece)), Strip::blank (leader)));
    const double seconds = piece.lengthInches() / ips, made = seconds * 15;
    recorder->load (Strip::blank (start + made + 20));

    auto p = like, r = like;
    for (auto* s : { &p, &r })
    {
        s->machines = 1; s->drive = tape::Drive::play; s->startSeconds = 1e-4;
        s->feedback = {}; s->machine = {};
    }
    p.ips = ips; p.nominalIps = nominalIps;
    r.ips = 15;  r.nominalIps = 15; r.machine[0].record = true;
    player->setPosition (leader - runIn * ips + p.recordToReplay);
    recorder->setPosition (start);

    std::array<float, 256> audio {};
    const float* none[tape::maxMachines] = {}; const float* in[tape::maxMachines] = { audio.data() };
    float* out[tape::maxMachines] = { audio.data() }; float* nowhere[tape::maxMachines] = {};
    for (auto left = (int64_t) ((runIn + seconds + 0.1) * sr); left > 0; left -= 256)
    {
        player->process (none, out, 256, p);
        recorder->process (in, nowhere, 256, r);
        recorder->service();
    }
    r.machine[0].record = false;
    for (int i = 0; i < 40; ++i) recorder->process (none, nowhere, 256, r);
    recorder->requestSnapshot();
    recorder->process (none, nowhere, 1, r);
    const auto s = recorder->takeSnapshot();
    const double at = start + runIn * 15;
    return s->piece (inches (at), inches (at + made), 45, 45);
}
}
