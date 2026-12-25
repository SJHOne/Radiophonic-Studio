#include "Bench.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <functional>
#include <map>
#include <new>
#include <string>
#include <thread>
using namespace tape;

// Counts heap use on any thread that asks to be watched.
static thread_local bool watching = false;
static std::atomic<int> heapCalls { 0 };
static void* grab (size_t n) { if (watching) ++heapCalls; if (auto* p = std::malloc (n ? n : 1)) return p; throw std::bad_alloc(); }
void* operator new (size_t n) { return grab (n); }
void* operator new[] (size_t n) { return grab (n); }
void operator delete (void* p) noexcept { if (watching) ++heapCalls; std::free (p); }
void operator delete[] (void* p) noexcept { if (watching) ++heapCalls; std::free (p); }
void operator delete (void* p, size_t) noexcept { if (watching) ++heapCalls; std::free (p); }
void operator delete[] (void* p, size_t) noexcept { if (watching) ++heapCalls; std::free (p); }

static int failures = 0;
static void check (bool ok, const char* what, double got = 0, double want = 0)
{
    std::printf ("%s  %s  (got %.6g, want %.6g)\n", ok ? "ok  " : "FAIL", what, got, want);
    if (! ok) ++failures;
}
static void near (double got, double want, double tol, const char* what) { check (std::abs (got - want) <= tol, what, got, want); }

using Audio = std::vector<float>;
using Source = std::function<float (int64_t)>;

static Audio sine (double hz, double sr, double seconds, double level = 0.5)
{
    Audio x ((size_t) (sr * seconds));
    for (size_t i = 0; i < x.size(); ++i) x[i] = (float) (level * std::sin (2 * pi * hz * (double) i / sr));
    return x;
}
static double rms (const Audio& x, size_t a = 0, size_t b = (size_t) -1)
{
    b = std::min (b, x.size());
    double s = 0;
    for (auto i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) std::max<size_t> (1, b - a));
}
static double dB (double r) { return 20 * std::log10 (r + 1e-20); }

/** Removes the best-fitting sine at hz; returns its amplitude and leaves the residual in x. */
static double takeSine (Audio& x, double hz, double sr)
{
    double cc = 0, ss = 0, cs = 0, xc = 0, xs = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double w = 2 * pi * hz * (double) i / sr, c = std::cos (w), s = std::sin (w);
        cc += c * c; ss += s * s; cs += c * s; xc += x[i] * c; xs += x[i] * s;
    }
    const double det = cc * ss - cs * cs, a = (xc * ss - xs * cs) / det, b = (xs * cc - xc * cs) / det;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double w = 2 * pi * hz * (double) i / sr;
        x[i] -= (float) (a * std::cos (w) + b * std::sin (w));
    }
    return std::sqrt (a * a + b * b);
}
/** Frequency from interpolated rising zero crossings. */
static double pitch (const Audio& x, double sr, size_t a, size_t b)
{
    double first = -1, last = -1; int n = 0;
    for (auto i = a + 1; i < b; ++i)
        if (x[i - 1] < 0 && x[i] >= 0)
        {
            last = (double) i - x[i] / (x[i] - x[i - 1]);
            if (first < 0) first = last; else ++n;
        }
    return n * sr / (last - first);
}
static Audio part (const Audio& x, size_t a, size_t n) { return Audio (x.begin() + (ptrdiff_t) a, x.begin() + (ptrdiff_t) std::min (x.size(), a + n)); }

struct Rig
{
    Bench bench; BenchSettings s; double sr; int block; int64_t clock = 0;
    std::array<Audio, maxMachines> out;
    std::array<Source, maxMachines> source;

    explicit Rig (double rate = 48000, int blockSize = 256) : sr (rate), block (blockSize)
    {
        bench.prepare (rate);
        s.sound.clean = true;
        s.startSeconds = s.stopSeconds = 0.0001;     // at speed at once, unless a test says otherwise
    }
    void run (double seconds)
    {
        std::array<Audio, maxMachines> in, o;
        for (auto& x : in) x.resize ((size_t) block);
        for (auto& x : o) x.resize ((size_t) block);
        for (auto left = (int64_t) std::llround (seconds * sr); left > 0;)
        {
            const auto n = (int) std::min<int64_t> (block, left);
            const float* ip[maxMachines]; float* op[maxMachines];
            for (size_t m = 0; m < maxMachines; ++m)
            {
                ip[m] = source[m] ? in[m].data() : nullptr; op[m] = o[m].data();
                if (source[m]) for (int i = 0; i < n; ++i) in[m][(size_t) i] = source[m] (clock + i);
            }
            watching = true;
            bench.process (ip, op, n, s);
            watching = false;
            for (size_t m = 0; m < maxMachines; ++m) out[m].insert (out[m].end(), o[m].begin(), o[m].begin() + n);
            bench.service();
            clock += n; left -= n;
        }
    }
    void play (const Audio& x) { source[0] = [&x] (int64_t i) { return i < (int64_t) x.size() ? x[(size_t) i] : 0.0f; }; }
    Strip tapeNow()
    {
        run (1.0 / sr);              // picks up any tape still waiting
        if (! bench.requestSnapshot()) { check (false, "snapshot accepted"); return {}; }
        run (1.0 / sr);
        out = {};
        return *bench.takeSnapshot();
    }
};

static double worst (const Audio& a, const Audio& b, size_t from = 0, size_t to = (size_t) -1)
{
    double w = 0;
    for (auto i = from; i < std::min ({ a.size(), b.size(), to }); ++i) w = std::max (w, (double) std::abs (a[i] - b[i]));
    return w;
}
static Audio noise (size_t n, float level = 0.5f) { Noise r (99); Audio x (n); for (auto& v : x) v = level * r.next(); return x; }

// ---------------------------------------------------------------------------------------------

static void strip()
{
    const auto x = noise (60000);
    const auto s = Strip::fromSamples (x);
    check (worst (s.samples(), x) == 0, "tape returns exactly what was put on it");
    check (worst (s.turnedOver().turnedOver().samples(), x) == 0, "turning over twice changes nothing");
    auto rev = x; std::reverse (rev.begin(), rev.end());
    check (worst (s.turnedOver().samples(), rev) == 0, "turned over plays backwards");
    near (Strip::blank (12).lengthInches(), 12, 1e-6, "blank tape length in inches");
    near (0.0667 * 15, 1.0, 0.001, "ruler: 66.7 ms is one inch at 15 ips");

    // Many random cuts, always rejoined, must never alter the tape.
    Noise r (5);
    auto t = s;
    double w = 0;
    for (int i = 0; i < 40; ++i)
    {
        const auto at = (int64_t) ((r.next() * 0.5 + 0.5) * (double) (t.length() - 1));
        const double angle = i % 3 == 0 ? 90 : i % 3 == 1 ? 45 : 60;
        t = Strip::join (t.piece (0, at, 45, angle), t.piece (at, t.length(), angle, 45));
        w = std::max (w, worst (t.samples(), x));
    }
    check (t.length() == s.length() && w < 1e-4, "40 random cuts, each rejoined, leave the sound intact", w, 0);
    check (worst (s.samples(), x) == 0, "the original is untouched, so undo is just keeping it");

    // Moving pieces around, including turned-over ones.
    const auto a = s.piece (1000, 9000, 90, 90), b = s.piece (20000, 25000, 90, 90);
    const auto j = Strip::join (b, a.turnedOver()).samples();
    bool ok = j.size() == 13000;
    for (size_t i = 0; ok && i < 5000; ++i) ok = j[i] == x[20000 + i];
    for (size_t i = 0; ok && i < 8000; ++i) ok = j[5000 + i] == x[8999 - i];
    check (ok, "pieces can be reordered and reversed exactly");
}

static void splice()
{
    // Join a tape of +1 to a tape of -1 and measure how long the join takes to pass.
    const auto up = Strip::fromSamples (Audio (20000, 1.0f)), down = Strip::fromSamples (Audio (20000, -1.0f));
    for (auto want : { std::make_pair (45.0, 0.25), std::make_pair (60.0, 0.1443), std::make_pair (90.0, 0.0) })
    {
        const auto x = Strip::join (up.piece (0, 10000, 45, want.first), down.piece (10000, 20000, want.first, 45)).samples();
        int n = 0;
        double step = 0;
        for (size_t i = 5000; i < 15000; ++i) { if (std::abs (x[i]) < 0.9995f) ++n; step = std::max (step, (double) std::abs (x[i] - x[i - 1])); }
        near (n / density, want.second, 0.002, (std::to_string ((int) want.first) + " degree join length, inches").c_str());
        near (step, want.first == 90 ? 2.0 : 2.0 / (want.second * density), 0.001, "   largest step across the join");
    }
    // A cut made straight through an existing slanted splice.
    const auto joined = Strip::join (up.piece (0, 10000), down.piece (10000, 20000));
    const auto before = joined.samples();
    double w = 0;
    for (int64_t at : { 9000, 9600, 10000, 10300, 10799, 11500 })
        w = std::max (w, worst (Strip::join (joined.piece (0, at), joined.piece (at, 20000)).samples(), before));
    check (w < 1e-3, "cutting through an old splice and rejoining is seamless", w, 0);

    w = worst (Strip::join (joined.piece (0, 10000, 90, 90), joined.piece (10000, 20000, 90, 90)).samples(), before);
    check (w == 0, "parting an existing join keeps its slant, whatever angle is asked for", w, 0);

    // Loops: cut out across the join.
    const auto x = noise (30000);
    const auto loop = Strip::fromSamples (x).looped();
    const auto across = loop.piece (25000, 30000, 90, 90);
    check (across.samples()[10] == x[25010], "piece taken from a loop");
    size_t hint = 0;
    check (loop.read (30000 * 7 + 5, hint) == x[5] && loop.read (-1, hint) == x[29999], "loop repeats in both directions");

    // Playing over a join: 45 degrees must be smoother than 90.
    const auto tone = fromAudio (sine (300, 48000, 1), 48000, 15);
    auto clickiness = [&] (double angle)
    {
        const auto y = toAudio (Strip::join (tone.piece (0, 30080, 45, angle), tone.piece (50000, 90000, angle, 45)), 48000, 15);
        double hi = 0;
        for (size_t i = 14000; i < 16500; ++i) hi = std::max (hi, (double) std::abs (y[i] - 3 * y[i - 1] + 3 * y[i - 2] - y[i - 3]));
        return hi;
    };
    const double c45 = clickiness (45), c90 = clickiness (90);
    check (c90 > 20 * c45, "a 90 degree cut clicks far more than a 45", c90 / c45, 20);
}

static void replay()
{
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (double hz : { 50.0, 1000.0, 10000.0, 18000.0 })
        {
            Rig r (sr);
            r.bench.load (Strip::blank (40));
            r.s.drive = Drive::play; r.s.machine[0].record = true;
            const auto x = sine (hz, sr, 1.5);
            r.play (x);
            r.run (1.4);
            auto y = part (r.out[0], (size_t) (0.6 * sr), (size_t) (0.5 * sr));
            const double level = takeSine (y, hz, sr) / 0.5;
            // The replay amplifier's 12 Hz bass roll-off accounts for 0.24 dB at 50 Hz.
            near (dB (level), -10 * std::log10 (1 + 144 / (hz * hz)), 0.1, (std::to_string ((int) sr) + " Hz rate, " + std::to_string ((int) hz) + " Hz tone: level dB").c_str());
            check (dB (rms (y) / (0.5 / std::sqrt (2))) < -80, "   everything else, dB below tone", dB (rms (y) / (0.5 / std::sqrt (2))), -80);
        }
}

static void speed()
{
    const double sr = 48000;
    const auto tape = fromAudio (sine (1000, sr, 4), sr, 15);
    for (double ips : { 1.875, 3.75, 7.5, 11.3, 15.0, 30.0, 40.0 })
    {
        Rig r; r.bench.load (tape); r.bench.setPosition (1.5);
        r.s.drive = Drive::play; r.s.ips = ips;
        r.run (1.2);
        near (pitch (r.out[0], sr, 24000, 57000), 1000 * ips / 15, 0.02, ("1 kHz made at 15 ips, played at " + std::to_string (ips)).c_str());
    }
    // Too high to hear at double speed: it must vanish, not fold back.
    Rig a; a.bench.load (fromAudio (sine (15000, sr, 3), sr, 15));
    a.s.drive = Drive::play; a.s.ips = 30; a.run (1.0);
    check (dB (rms (a.out[0], 24000) / 0.354) < -70, "15 kHz at double speed leaves no alias, dB", dB (rms (a.out[0], 24000) / 0.354), -70);

    // Record while the speed is sweeping, then repeat the same sweep on replay: pitch must be constant.
    Rig b; b.bench.load (Strip::blank (200));
    auto sweep = [&b] (bool rec)
    {
        b.s.drive = Drive::play; b.s.ips = 5; b.s.machine[0].record = false; b.s.startSeconds = 0.0001; b.run (0.5);
        b.out = {};
        b.s.machine[0].record = rec; b.s.ips = 30; b.s.startSeconds = 2.0; b.run (3.0);
        b.s.machine[0].record = false; b.run (0.1);
    };
    b.source[0] = [&b] (int64_t i) { return (float) (0.5 * std::sin (2 * pi * 500 * (double) i / b.sr)); };
    b.bench.setPosition (10); sweep (true);
    b.s.drive = Drive::stop; b.run (0.1);
    b.bench.setPosition (11.5); sweep (false);       // the replay head is 1.5 inches further on
    auto y = part (b.out[0], 9600, 96000);
    const double level = takeSine (y, 500, sr);
    check (dB (rms (y) / (level * 0.7071)) < -50, "500 Hz recorded and replayed through one sweep stays pure, dB", dB (rms (y) / (level * 0.7071)), -50);

    // Slow starts, and silence when stopped.
    Rig m; m.bench.load (Strip::blank (400)); m.s.startSeconds = 15; m.s.drive = Drive::play;
    m.run (15); near (m.bench.speedIps(), 14.85, 0.01, "Motosacoche-style 15 s start reaches 99%");
    m.s.drive = Drive::stop; m.s.stopSeconds = 0.5; m.run (3); near (m.bench.speedIps(), 0, 1e-9, "stops completely");
    Rig z; z.bench.load (tape); z.s.drive = Drive::play; z.run (0.51); z.s.drive = Drive::stop; z.out = {}; z.run (1.5);
    check (rms (z.out[0], 60000) < 1e-4, "stopped tape is silent", rms (z.out[0], 60000), 0);

    // Rocking the reels by hand.
    Rig h; h.bench.load (tape); h.bench.setPosition (20); h.s.drive = Drive::hand;
    for (int i = 0; i < 40; ++i) { h.s.handIps = 6 * std::sin (2 * pi * i / 20.0); h.run (0.05); }
    near (h.bench.positionInches(), 20, 0.3, "rocking back and forth returns to the same place");
    check (rms (h.out[0]) > 0.05, "rocking makes sound", rms (h.out[0]));
}

static void reverse()
{
    const double sr = 48000;
    // A plucked note: sharp start, long decay, as in the monograph's Fig. 5.
    Audio x ((size_t) (sr * 2), 0.0f);
    for (size_t i = 12000; i < x.size(); ++i) x[i] = (float) (0.6 * std::exp (-3.0 * (double) (i - 12000) / sr) * std::sin (2 * pi * 440 * (double) (i - 12000) / sr));
    const auto tape = fromAudio (x, sr, 15);
    auto back = x; std::reverse (back.begin(), back.end());

    // Best alignment within a few samples, as the end of the tape need not fall on a sample.
    auto compare = [&] (const Audio& y, int64_t shift)
    {
        double xy = 0, xx = 0, yy = 0;
        for (int64_t i = 9600; i < 86400; ++i)
        {
            const auto j = i + shift;
            if (j < 0 || j >= (int64_t) y.size()) continue;
            xy += back[(size_t) i] * y[(size_t) j]; xx += (double) back[(size_t) i] * back[(size_t) i]; yy += (double) y[(size_t) j] * y[(size_t) j];
        }
        return xy / std::sqrt (xx * yy + 1e-30);
    };
    auto best = [&] (const Audio& y) { double b = -1; for (int64_t s = -4; s <= 4; ++s) b = std::max (b, compare (y, s)); return b; };

    Rig r; r.bench.load (tape); r.bench.setPosition (30 + 1.5);
    r.s.drive = Drive::reverse; r.run (2);
    check (best (r.out[0]) > 0.999, "tape run backwards: match to the reversed note", best (r.out[0]), 1);
    Rig t; t.bench.load (tape.turnedOver()); t.bench.setPosition (1.5);
    t.s.drive = Drive::play; t.run (2);
    check (best (t.out[0]) > 0.999, "tape turned over and run forwards: match", best (t.out[0]), 1);
    const double early = rms (t.out[0], 9600, 19200), late = rms (t.out[0], 72000, 81600);
    check (late > 5 * early, "the note builds up and ends abruptly", late / early, 5);
}

static void loop()
{
    const double sr = 48000;
    // A 7.5 inch loop is half a second at 15 ips; one click on it must repeat exactly.
    Audio x (24000, 0.0f);
    for (int i = 0; i < 48; ++i) x[(size_t) (5000 + i)] = (float) (0.5 - 0.5 * std::cos (2 * pi * i / 48));
    const auto once = fromAudio (x, sr, 15);
    for (double ips : { 15.0, 7.5, 22.0 })
    {
        Rig r; r.bench.load (once.looped());
        r.s.drive = Drive::play; r.s.ips = ips; r.run (4);
        std::vector<double> at;
        const auto& y = r.out[0];
        for (size_t i = 1; i + 1 < y.size(); ++i)
            if (y[i] > 0.4f && y[i] >= y[i - 1] && y[i] > y[i + 1])
                at.push_back ((double) i + 0.5 * (y[i - 1] - y[i + 1]) / (y[i - 1] - 2 * y[i] + y[i + 1]));
        check (at.size() >= 3, "loop repeats", (double) at.size(), 3);
        if (at.size() >= 3) near ((at.back() - at.front()) / (double) (at.size() - 1) / sr, 7.5 / ips, 1e-5, ("seconds per turn at " + std::to_string (ips) + " ips").c_str());
    }
    // Whole cycles round the loop: no trace of the join.
    Rig s; s.bench.load (fromAudio (sine (400, sr, 0.5), sr, 15).looped());
    s.s.drive = Drive::play; s.run (3);
    auto y = part (s.out[0], 24000, 96000);
    const double level = takeSine (y, 400, sr);
    check (dB (rms (y) / level) < -45, "a tone cut to whole cycles loops cleanly, dB", dB (rms (y) / level), -45);

    // Building up layers on a loop with the erase head off.
    Rig o; o.bench.load (Strip::blank (15).looped());
    o.s.drive = Drive::play; o.s.machine[0].record = true; o.s.machine[0].erase = false; o.s.sound.leftover = 1;
    o.source[0] = [] (int64_t i) { return i >= 4800 && i < 5280 ? 0.5f * (float) std::sin (2 * pi * 1000 * (double) i / 48000) : i >= 48000 + 24000 && i < 72480 ? 0.5f * (float) std::sin (2 * pi * 1000 * (double) i / 48000) : 0.0f; };
    o.run (2); o.s.machine[0].record = false; o.run (0.2); o.out = {}; o.run (1);
    int bursts = 0; bool on = false;
    for (size_t i = 0; i + 480 <= o.out[0].size(); i += 480) { const bool now = rms (o.out[0], i, i + 480) > 0.05; if (now && ! on) ++bursts; on = now; }
    check (bursts == 2, "sound on sound: both layers are on the loop", bursts, 2);
}

/** A soft click, so its peak can be timed to a fraction of a sample. */
static float click (int64_t i, int64_t at) { const auto n = i - at; return n >= 0 && n < 16 ? (float) (0.4 - 0.4 * std::cos (2 * pi * (double) n / 16)) : 0.0f; }
static double peakNear (const Audio& y, double at, double range, double& value)
{
    auto lo = (size_t) std::max (1.0, at - range), hi = std::min (y.size() - 2, (size_t) (at + range));
    size_t b = lo;
    for (auto i = lo; i <= hi; ++i) if (std::abs (y[i]) > std::abs (y[b])) b = i;
    value = y[b];
    const double d = y[b - 1] - 2.0 * y[b] + y[b + 1];
    return (double) b + (d != 0 ? 0.5 * (y[b - 1] - y[b + 1]) / d : 0);
}

static void echo()
{
    // Three Philips machines in a line, sharing one tape.
    for (double sr : { 44100.0, 48000.0, 96000.0 })
        for (double ips : { 7.5, 15.0, 37.0 })
        {
            Rig r (sr); r.bench.load (Strip::blank (600));
            r.s.drive = Drive::play; r.s.ips = ips; r.s.machines = 3; r.s.machine[0].record = true;
            r.source[0] = [] (int64_t i) { return click (i, 5000); };
            r.run (61.5 / ips + 0.3);
            double err = 0, v = 0;
            for (int m = 0; m < 3; ++m)
            {
                const double want = 5008 + (1.5 + 30.0 * m) / ips * sr;
                err = std::max (err, std::abs (peakNear (r.out[(size_t) m], want, 200, v) - want));
            }
            check (err < 0.1, (std::to_string ((int) sr) + " Hz, " + std::to_string (ips) + " ips: three echoes at distance / speed, error in samples").c_str(), err, 0);
        }
    // Any of the machines can be the one recording.
    Rig r; r.bench.load (Strip::blank (100)); r.bench.setPosition (40);     // machine 2 is 30 inches along
    r.s.drive = Drive::play; r.s.machines = 3; r.s.machine[1].record = true;
    r.source[1] = [] (int64_t i) { return click (i, 5000); };
    r.run (2.5);
    double v = 0;
    near (peakNear (r.out[2], 5008 + 31.5 / 15 * 48000, 200, v), 5008 + 31.5 / 15 * 48000, 0.1, "recorded on machine 2, heard on machine 3");
    check (rms (r.out[0]) < 1e-6, "machine 1, upstream, hears nothing", rms (r.out[0]));
}

static void feedback()
{
    const double sr = 48000, step = 1.5 / 15 * sr;
    Rig r; r.bench.load (Strip::blank (100));
    r.s.drive = Drive::play; r.s.machine[0].record = true; r.s.feedback[0][0] = 0.7f;
    r.source[0] = [] (int64_t i) { return click (i, 5000); };
    r.run (1.5);
    double worstTime = 0, worstLevel = 0, first = 0, v = 0;
    for (int n = 1; n <= 6; ++n)
    {
        worstTime = std::max (worstTime, std::abs (peakNear (r.out[0], 5008 + n * step, 200, v) - (5008 + n * step)));
        if (n == 1) first = v; else worstLevel = std::max (worstLevel, std::abs (v / first - std::pow (0.7, n - 1)));
    }
    check (worstTime < 0.5, "six repeats fall on time, error in samples", worstTime, 0);
    check (worstLevel < 0.02, "each repeat is 0.7 of the last", worstLevel, 0);

    // The monograph's "distorted maximum": over unity gain, with and without tape character.
    for (bool clean : { false, true })
    {
        Rig f; f.bench.load (Strip::blank (400)); f.s.sound.clean = clean;
        f.s.drive = Drive::play; f.s.machines = 2; f.s.machine[0].record = true;
        f.s.feedback[0][0] = 1.3f; f.s.feedback[1][0] = 0.6f;
        f.source[0] = [] (int64_t i) { return click (i, 5000); };
        f.run (20);
        bool finite = true; double peak = 0;
        for (auto x : f.out[0]) { finite &= std::isfinite (x); peak = std::max (peak, (double) std::abs (x)); }
        const double a = rms (f.out[0], 12 * 48000, 14 * 48000), b = rms (f.out[0], 18 * 48000);
        check (finite && peak < 12 && a > 0.2, clean ? "over unity, clean: builds up but stays bounded, peak" : "over unity, tape: builds up but stays bounded, peak", peak, 12);
        near (dB (b / a), 0, 1.5, "   and holds a steady level, dB change");
        f.s.feedback = {}; f.run (4);
        check (rms (f.out[0], 23 * 48000) < 0.01, "   and dies away when turned down", rms (f.out[0], 23 * 48000));
    }
}

static void record()
{
    const double sr = 48000;
    // Record over the middle of an existing tone.
    Rig r; r.bench.load (fromAudio (sine (1000, sr, 6), sr, 15));
    r.s.drive = Drive::play;
    r.source[0] = [] (int64_t i) { return (float) (0.5 * std::sin (2 * pi * 3000 * (double) i / 48000)); };
    r.run (2); r.s.machine[0].record = true; r.run (1); r.s.machine[0].record = false; r.run (1);
    const auto tape = r.tapeNow();
    const auto x = toAudio (tape, sr, 15);
    auto level = [&] (double at, double hz) { auto y = part (x, (size_t) (at * sr), 4800); return takeSine (y, hz, sr); };
    near (level (1.5, 1000), 0.5, 0.005, "before the recording: old sound intact");
    near (level (2.5, 1000), 0, 0.002, "during it: old sound erased");
    near (level (2.5, 3000), 0.5, 0.005, "during it: new sound present");
    near (level (3.5, 1000), 0.5, 0.005, "after it: old sound intact");
    check (r.bench.missedWrites() == 0, "no writes were lost", r.bench.missedWrites(), 0);

    // Undo: a snapshot from before a recording is unaffected by it.
    Rig u; u.bench.load (fromAudio (sine (1000, sr, 3), sr, 15));
    u.s.drive = Drive::play;
    const auto before = u.tapeNow(); const auto was = before.samples();
    u.s.machine[0].record = true; u.run (2); u.s.machine[0].record = false; u.run (0.1);
    check (worst (before.samples(), was) == 0, "a snapshot is unaffected by later recording");
    check (worst (u.tapeNow().samples(), was) > 0.1, "   although the tape itself has changed");

    // Off the end of the tape, and with no tape at all.
    Rig e; e.s.drive = Drive::play; e.s.machine[0].record = true; e.source[0] = [] (int64_t) { return 0.5f; }; e.run (0.2);
    check (rms (e.out[0]) == 0, "no tape loaded: silence");
    e.bench.load (Strip::blank (1)); e.s.machine[0].record = false; e.run (0.2); e.s.machine[0].record = true; e.run (2);
    check (std::isfinite (rms (e.out[0])), "recording past the end of the tape is harmless");
}

static void realtime()
{
    // Same result whatever the block size, and every time.
    auto render = [] (int block)
    {
        Rig r (48000, block); r.s.sound.clean = false; r.s.wow = 0.002f; r.s.flutter = 0.001f;
        r.bench.load (Strip::blank (300)); r.s.drive = Drive::play; r.s.machines = 3; r.s.startSeconds = 0.5;
        r.s.machine[0].record = true; r.s.feedback[0][0] = 0.6f; r.s.feedback[2][0] = 0.4f;
        r.source[0] = [] (int64_t i) { return i % 24000 < 2400 ? 0.5f * (float) std::sin (2 * pi * 440 * (double) i / 48000) : 0.0f; };
        r.run (6);
        return r.out[0];
    };
    const auto a = render (512);
    check (a == render (512), "repeated renders are identical");
    check (a == render (64) && a == render (333), "block size makes no difference at all");

    heapCalls = 0;
    Rig r; r.s.sound.clean = false;
    r.bench.load (Strip::blank (400)); r.s.drive = Drive::play; r.s.machines = 3; r.s.ips = 40;
    for (auto& m : r.s.machine) m.record = true;
    r.source[0] = [] (int64_t i) { return 0.5f * (float) std::sin (2 * pi * 440 * (double) i / 48000); };
    r.run (2);
    r.bench.requestSnapshot(); r.run (0.5); auto snap = r.bench.takeSnapshot();
    for (auto& m : r.s.machine) m.record = false;
    r.run (0.2); r.bench.load (snap->turnedOver()); r.run (0.5); r.s.sound.gapUm = 8; r.run (0.1);
    check (snap != nullptr && heapCalls == 0, "the audio thread never allocates or frees", heapCalls, 0);
    check (r.bench.missedWrites() == 0, "three heads recording at 40 ips lose nothing", r.bench.missedWrites(), 0);

    // Speed of the engine itself.
    Bench b; b.prepare (48000); b.load (Strip::blank (900));
    BenchSettings s; s.drive = Drive::play; s.machines = 3; s.machine[0].record = true; s.feedback[2][0] = 0.4f;
    Audio in (256, 0.1f), out (256);
    const float* ip[] = { in.data(), nullptr, nullptr }; float* op[] = { out.data(), out.data(), out.data() };
    double total = 0; Audio times;
    for (int i = 0; i < 48000 * 20 / 256; ++i)
    {
        const auto t0 = std::chrono::steady_clock::now();
        b.process (ip, op, 256, s);
        const double t = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        total += t; times.push_back ((float) t * 1000);
        if (i % 8 == 0) b.service();
    }
    check (total / 20 < 0.25, "share of one core: three machines at 15 ips, full tape sound", total / 20, 0.25);
    // The odd slow block is Windows interrupting, so judge by the 99.9th percentile.
    const float first = times[0];
    std::sort (times.begin(), times.end());
    const float typical = times[times.size() / 2], high = times[times.size() * 999 / 1000];
    std::printf ("      256-sample block, ms of 5.33 available: first %.3f, median %.3f, 99.9%% %.3f, slowest %.3f\n", first, typical, high, times.back());
    check (first < 4 * typical, "the first block is no special burden, ms", first, typical);
    check (high < 2.0, "99.9% of blocks finish within, ms", high, 2.0);
    const auto t0 = std::chrono::steady_clock::now();
    float keep = 0;
    for (int i = 0; i < 100; ++i) keep += HeadLoss::design (5 + i * 0.01, 1)[20];
    const double us = std::chrono::duration<double, std::micro> (std::chrono::steady_clock::now() - t0).count() / 100;
    check (us < 100 && keep != 0, "changing the head gap costs, microseconds", us, 100);
}

static void threads()
{
    // An audio thread records and plays while this thread keeps snapshotting, cutting and reloading.
    Bench b; b.prepare (48000);
    b.load (fromAudio (sine (300, 48000, 4), 48000, 15).looped());
    std::atomic<bool> quit { false }; std::atomic<bool> bad { false }; std::atomic<int> heap { 0 };
    std::thread audio ([&]
    {
        Audio in (64, 0.2f), out (64);
        const float* ip[] = { in.data(), in.data(), nullptr }; float* op[] = { out.data(), nullptr, nullptr };
        BenchSettings s; s.drive = Drive::play; s.machines = 2;
        heapCalls = 0;
        for (int n = 0; ! quit; ++n)
        {
            s.machine[0].record = (n / 40) % 2 == 0;
            s.drive = (n / 700) % 5 == 4 ? Drive::reverse : Drive::play;
            watching = true; b.process (ip, op, 64, s); watching = false;
            for (auto x : out) if (! std::isfinite (x) || std::abs (x) > 20) bad = true;
            if (n % 8 == 0) std::this_thread::yield();
        }
        heap = heapCalls.load();
    });
    int edits = 0, loads = 0;
    std::vector<Strip> undo;
    // Six seconds, or on a slow or busy machine as long as it takes to make enough edits.
    const auto begin = std::chrono::steady_clock::now(); const auto after = [&] (int s) { return std::chrono::steady_clock::now() - begin >= std::chrono::seconds (s); };
    while (! after (6) || ((edits <= 50 || loads <= 20) && ! after (120)))
    {
        b.service();
        b.requestSnapshot();
        if (auto s = b.takeSnapshot())
        {
            const auto len = s->length(), at = (len / 7) * (edits % 6 + 1);
            auto cut = Strip::join (s->piece (at, len), s->piece (0, at)).looped();
            if (edits % 5 == 0) cut = cut.turnedOver();
            if (b.load (cut)) ++loads;
            undo.push_back (std::move (*s));
            if (undo.size() > 20) undo.erase (undo.begin());
            ++edits;
        }
    }
    quit = true; audio.join();
    check (edits > 50 && loads > 20, "edits made while the tape was running", edits, 50);
    check (! bad, "output stayed finite and sane throughout");
    check (heap == 0, "no heap use on the audio thread", heap, 0);
    std::printf ("      %d snapshots, %d tapes reloaded, %d lost writes (this test runs far faster than real time)\n", edits, loads, b.missedWrites());
}

static void sound()
{
    const double sr = 48000;
    // One pass at the right speed: near-flat, noisy and gently distorted.
    auto pass = [&] (const Audio& x, double ips, double nominal, double playIps, double playNominal)
    {
        Rig r; r.s.sound.clean = false; r.bench.load (Strip::blank (80));
        r.s.drive = Drive::play; r.s.ips = ips; r.s.nominalIps = nominal; r.s.machine[0].record = true;
        r.play (x); r.run ((double) x.size() / sr);
        r.s.machine[0].record = false; r.run (0.05); r.s.drive = Drive::stop; r.run (0.1);
        r.bench.setPosition (1.5); r.s.drive = Drive::play; r.s.ips = playIps; r.s.nominalIps = playNominal;
        r.out = {}; r.run ((double) x.size() / sr * ips / playIps);
        return r.out[0];
    };
    auto response = [&] (double hz, double ips, double nominal, double playIps, double playNominal)
    {
        const auto y = pass (sine (hz, sr, 1, 0.05), ips, nominal, playIps, playNominal);
        auto z = part (y, y.size() / 4, y.size() / 2);
        return dB (takeSine (z, hz * playIps / ips, sr) / 0.05);
    };
    near (response (1000, 15, 15, 15, 15), 0, 0.3, "15 ips, 1 kHz, dB");
    const double hf15 = response (12000, 15, 15, 15, 15), hf7 = response (12000, 7.5, 7.5, 7.5, 7.5);
    check (hf15 < -0.5 && hf15 > -6, "15 ips, 12 kHz is slightly dull, dB", hf15, -2);
    check (hf7 < hf15 - 1, "7.5 ips is duller, dB", hf7, hf15);
    near (response (8000, 15, 15, 7.5, 7.5) - response (1000, 15, 15, 7.5, 7.5), response (8000, 15, 15, 15, 15) - response (1000, 15, 15, 15, 15), 0.7,
          "half speed on the matching setting keeps the tone balance, dB");
    const double wrong = response (8000, 15, 15, 7.5, 15) - response (1000, 15, 15, 7.5, 15);
    check (wrong < -2, "half speed on the wrong setting sounds dull, dB", wrong, -4);

    auto quiet = pass (Audio (48000, 0.0f), 15, 15, 15, 15);
    const double hiss = dB (rms (quiet, 12000, 36000));
    check (hiss > -75 && hiss < -50, "hiss level, dBFS", hiss, -62);
    auto third = [&] (double level) { auto y = part (pass (sine (400, sr, 1, level), 15, 15, 15, 15), 12000, 24000); const double f = takeSine (y, 400, sr); return 100 * takeSine (y, 1200, sr) / f; };
    const double loud = third (1.0), soft = third (0.1);
    check (loud > 1.5 && loud < 5, "third harmonic at full scale, %", loud, 3);
    check (soft < 0.1, "third harmonic at -20 dB, %", soft, 0.03);

    // Dubbing: every generation adds hiss and loses top.
    auto x = sine (10000, sr, 1, 0.05);
    std::vector<double> top, floor;
    for (int g = 0; g < 4; ++g)
    {
        x = pass (x, 15, 15, 15, 15);
        auto y = part (x, 12000, 24000);
        top.push_back (dB (takeSine (y, 10000, sr) / 0.05)); floor.push_back (dB (rms (y)));
    }
    check (top[3] < top[0] - 1.5, "fourth dub is duller than the first, dB", top[3] - top[0]);
    check (floor[3] > floor[0] + 2, "fourth dub is noisier than the first, dB", floor[3] - floor[0]);

    // Wow moves pitch by about the amount asked for.
    Rig w; w.s.wow = 0.02f; w.bench.load (fromAudio (sine (1000, sr, 9), sr, 15)); w.s.drive = Drive::play; w.run (8);
    double lo = 1e9, hi = 0;
    for (size_t i = 24000; i + 2400 < w.out[0].size(); i += 2400) { const double p = pitch (w.out[0], sr, i, i + 2400); lo = std::min (lo, p); hi = std::max (hi, p); }
    check (hi - lo > 18 && hi - lo < 45, "2% wow: pitch range in Hz around 1 kHz", hi - lo, 30);
}

int main (int argc, char** argv)
{
    const std::map<std::string, void (*)()> groups {
        { "strip", strip }, { "splice", splice }, { "replay", replay }, { "speed", speed }, { "reverse", reverse }, { "loop", loop },
        { "echo", echo }, { "feedback", feedback }, { "record", record }, { "realtime", realtime }, { "threads", threads }, { "sound", sound } };
    for (auto& [name, run] : groups)
        if (argc < 2 || name == argv[1]) { std::printf ("-- %s\n", name.c_str()); run(); }
    std::printf ("%d failure(s)\n", failures);
    return failures != 0;
}
