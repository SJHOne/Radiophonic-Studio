#include "Sources.h"
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <iostream>
#include <map>
#include <new>
#include <string>
using namespace sources;

static bool counting = false; static int allocations = 0;
void* operator new (size_t n) { if (counting) ++allocations; if (auto* p = std::malloc (n)) return p; throw std::bad_alloc(); }
void operator delete (void* p) noexcept { std::free (p); }
void operator delete (void* p, size_t) noexcept { std::free (p); }

static int failures = 0;
static void check (bool ok, const std::string& what, double got = 0, double want = 0)
{ std::cout << (ok ? "ok    " : "FAIL  ") << what << "  (got " << got << ", want " << want << ")\n"; if (! ok) ++failures; }
static void near (double got, double want, double tol, const std::string& what) { check (std::abs (got - want) <= tol, what, got, want); }

using Audio = std::vector<float>;
struct Sound { Audio steady, keyed, wobbulator, noise, gun; };
static double sr = 48000;
static void run (Sources& s, const Settings& set, Sound& o, size_t n, int block = 64)
{
    for (size_t done = 0; done < n;)
    {
        const auto m = (size_t) std::min<size_t> (n - done, block > 0 ? (size_t) block : (size_t) (1 + std::rand() % 300)); const auto at = o.steady.size();
        for (auto* a : { &o.steady, &o.keyed, &o.wobbulator, &o.noise, &o.gun }) a->resize (at + m);
        s.process (set, { &o.steady[at], &o.keyed[at], &o.wobbulator[at], &o.noise[at], &o.gun[at] }, (int) m); done += m;
    }
}
static double rms (const Audio& x, size_t a = 0, size_t b = (size_t) -1) { b = std::min (b, x.size()); double s = 0; for (auto i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, b - a)); }
static double level (const Audio& x, double hz, size_t a, size_t n)
{
    double c = 0, s = 0;
    for (size_t i = 0; i < n; ++i) { const double k = 2 * pi * (double) i / (double) n, w = 2 * pi * hz * (double) i / sr, v = x[a + i] * (0.42 - 0.5 * std::cos (k) + 0.08 * std::cos (2 * k)); c += v * std::cos (w); s += v * std::sin (w); }
    return 2 * std::sqrt (c * c + s * s) / (0.42 * (double) n);
}
static double db (double x) { return 20 * std::log10 (std::max (x, 1e-12)); }
static double pitch (const Audio& x, size_t a, size_t b)
{ double first = -1, last = 0; int n = 0; for (auto i = a + 1; i < b; ++i) if (x[i - 1] < 0 && x[i] >= 0) { const double t = (double) i - x[i] / (x[i] - x[i - 1]); if (first < 0) first = t; else ++n; last = t; } return n * sr / (last - first); }
static Settings quiet() { Settings s; s.drift = 0; for (auto& o : s.oscillator) o.level = 1; return s; }

static void oscillator()
{
    for (double rate : { 44100.0, 48000.0, 96000.0 })
    {
        sr = rate; Sources s; s.prepare (sr); auto set = quiet(); set.oscillator[0].hz = 261.6256; set.oscillator[0].steady = true;
        Sound o; run (s, set, o, (size_t) sr * 2);
        near (pitch (o.steady, 1000, o.steady.size()), 261.6256, 0.002, "sine pitch at " + std::to_string ((int) rate));
        const double f = level (o.steady, 261.6256, 0, 32768); near (db (level (o.steady, 3 * 261.6256, 0, 32768) / f), -45, 1, "   third harmonic, dB");
    }
    sr = 48000;
    // Square waves: harmonics in the right place and strength, and nothing in between.
    for (double hz : { 220.0, 1234.5, 5000.0 })
    {
        Sources s; s.prepare (sr); auto set = quiet(); set.oscillator[0] = { hz, true, 0.5f, 1, true }; Sound o; run (s, set, o, 96000);
        const double f = level (o.steady, hz, 20000, 65536); near (f, 0.5 * 0.7 * 4 / pi, 0.03, "square wave strength at " + std::to_string ((int) hz));
        if (hz < 1000) near (db (level (o.steady, 3 * hz, 20000, 65536) / f), -9.54, 0.3, "   third harmonic, dB");
        double worst = 0; for (double g = 60; g < 20000; g += 41.3) { const double away = std::abs (g / hz - std::round (g / hz)) * hz; if (away > 8) worst = std::max (worst, level (o.steady, g, 20000, 65536)); }
        check (db (worst / f) < -60, "   nothing between the harmonics, dB", db (worst / f), -60);
    }
    // Softer edges: the note keeps its strength, the top goes, and a chord makes no false tones.
    { const auto take = [] (double edge) { Sources s; s.prepare (sr); auto set = quiet(); set.edge = edge; set.oscillator[0] = { 261.63, true, 0.5f, 1, true }; Sound o; run (s, set, o, 96000); return o.steady; };
      const auto open = take (13000), soft = take (3500); const auto lost = [&] (int h) { return db (level (soft, 261.63 * h, 20000, 65536) / level (open, 261.63 * h, 20000, 65536)); };
      near (lost (1), 0, 0.5, "softened: the note itself, dB"); check (lost (25) < -10 && lost (41) < -18, "   upper harmonics, dB", lost (25), lost (41)); }
    // Mark-space ratio brings in even harmonics.
    { Sources s; s.prepare (sr); auto set = quiet(); set.oscillator[0] = { 300, true, 0.25f, 1, true }; Sound o; run (s, set, o, 96000);
      near (db (level (o.steady, 600, 20000, 65536) / level (o.steady, 300, 20000, 65536)), db (0.5 / std::sin (pi * 0.25)), 0.4, "a quarter mark: second harmonic, dB"); }
    // Drift stays within what is set, and twelve oscillators do not drift together.
    { Sources s; s.prepare (sr); auto set = quiet(); set.drift = 10; set.oscillator[0] = { 1000, false, 0.5f, 1, true }; Sound o; run (s, set, o, 48000 * 40);
      double lo = 1e9, hi = 0; for (size_t i = 0; i + 24000 < o.steady.size(); i += 24000) { const double p = pitch (o.steady, i, i + 24000); lo = std::min (lo, p); hi = std::max (hi, p); }
      const double cents = 1200 * std::log2 (hi / lo); check (cents > 8 && cents < 20.5, "drift, cents between extremes", cents, 15); }
}

/** The plan's test: attack and decay as the monograph states, and each key tuned freely. */
static void keying()
{
    const auto envelope = [] (int attack, double decay, bool square = false)
    {
        Sources s; s.prepare (sr); auto set = quiet(); set.oscillator[0].hz = 2000; set.oscillator[0].square = square; for (auto& c : set.circuit) c = { attack, decay, 0 };
        Sound o; run (s, set, o, 480); s.press (0, 0, 60); run (s, set, o, 48000); s.release (60); run (s, set, o, (size_t) ((decay < 0 ? 5 : decay) * 1.3 * sr));
        Audio e; for (size_t i = 0; i + 24 <= o.keyed.size(); i += 24) { float p = 0; for (size_t k = i; k < i + 24; ++k) p = std::max (p, std::abs (o.keyed[k])); e.push_back (p); } return e;    // two values a millisecond
    };
    for (int a = 0; a < 3; ++a)
    {
        const auto e = envelope (a, 0.2); const float full = e[2000]; size_t i = 20; while (e[i] < full * (1 - std::exp (-1.0f))) ++i;
        near ((double) (i - 20) / 2000, attackSeconds[(size_t) a], 0.15 * attackSeconds[(size_t) a] + 0.001, "attack time constant, seconds");
    }
    near (decaySeconds (0), 0.2, 1e-9, "shortest decay"); near (decaySeconds (10), 5, 1e-9, "longest decay after ten steps"); check (decaySeconds (11) < 0, "then infinity");
    for (int d : { 0, 4, 10 })
    {
        const auto e = envelope (0, decaySeconds (d)); const float full = e[2000]; size_t end = e.size() - 1; while (e[end] < 0.02f * full) --end;
        near ((double) (end - 2020) / 2000, decaySeconds (d), 0.1 * decaySeconds (d) + 0.01, "decay, seconds");
        const auto half = (size_t) (2020 + 1000 * decaySeconds (d)); near (e[half] / full, 0.5, 0.05, "   half way down at half time");
        check (e.back() == 0, "   and then silent", e.back());
    }
    const auto held = envelope (1, -1); near (held.back() / held[2000], 1, 0.02, "infinity holds the note after the key is up");
    const auto sharp = envelope (-1, 0.2); check (sharp[21] > 0.9f * sharp[2000], "the first unit simply switches on", sharp[21] / sharp[2000], 1);

    // The octave above on a circuit that is still ringing.
    {
        Sources s; s.prepare (sr); auto set = quiet(); set.oscillator[0].hz = 200; for (auto& c : set.circuit) c = { 0, 5, 0 };
        Sound o; s.press (0, 0, 60); run (s, set, o, 24000); s.release (60); run (s, set, o, 4801); s.press (0, 1, 72); run (s, set, o, 24000);
        double worst = 0; for (size_t i = 28000; i < 32000; ++i) worst = std::max (worst, std::abs ((double) o.keyed[i + 1] - 2 * o.keyed[i] + o.keyed[i - 1]));
        check (worst < 0.01, "changing octave on one circuit does not click", worst);
    }

    // Any key any pitch, chords, octaves, and any oscillator to any circuit.
    Sources s; s.prepare (sr); auto set = quiet(); const double tune[] = { 100, 173.21, 311.7, 505.05 };
    for (size_t i = 0; i < 4; ++i) { set.oscillator[i].hz = tune[i]; set.circuit[i].feed = (int) i; set.circuit[i].decay = 0.3; }
    Sound o; for (int i = 0; i < 4; ++i) s.press (i, 0, 60 + i); run (s, set, o, 90000); for (double f : tune) near (level (o.keyed, f, 20000, 65536), 0.5, 0.01, "chord note at " + std::to_string (f));
    for (int i = 0; i < 4; ++i) s.release (60 + i); run (s, set, o, 48000); check (! s.sounding (0) && rms (o.keyed, o.keyed.size() - 1000) == 0, "all quiet afterwards");
    for (int oct : { -2, -1, 1, 2 }) { Sound x; s.press (3, oct, 70); run (s, set, x, 48000); near (pitch (x.keyed, 10000, 48000), 505.05 * std::exp2 (oct), 0.05, "octave " + std::to_string (oct)); s.release (70); run (s, set, x, 24000); }
    set.circuit[5].feed = 1; Sound x; s.press (5, 0, 65); run (s, set, x, 48000); near (pitch (x.keyed, 10000, 48000), 173.21, 0.01, "circuit 6 fed from oscillator 2");
    s.press (5, 1, 77); s.release (65); run (s, set, x, 4800); check (s.sounding (5), "letting go of an earlier key does not end a newer note"); s.letGo(); run (s, set, x, 9600); check (! s.sounding (5), "let go ends it");
    // No click when a sharp key goes down: compare the first milliseconds above the note's own pitch.
    for (auto& c : set.circuit) c = { 0, 0.2, 0 }; set.oscillator[0].hz = 300; Sound soft, hard; run (s, set, soft, 480); s.press (0, 0, 60); run (s, set, soft, 9600); s.letGo(); run (s, set, soft, 9600);
    set.circuit[0].attack = -1; run (s, set, hard, 480); s.press (0, 0, 60);     // the click falls in the middle of the window
    run (s, set, hard, 9600); const double a = level (soft.keyed, 6000, 0, 960), b = level (hard.keyed, 6000, 0, 960);
    std::cout << "      key click at 6 kc/s: second unit " << db (a) << " dB, first unit " << db (b) << " dB\n"; check (db (a) < -70 && db (b) > db (a) + 10, "only the first unit clicks, dB", db (a), db (b));
}

static void wobbulator()
{
    Sources s; s.prepare (sr); auto set = quiet(); auto& w = set.wobbulator; w.on = true; w.level = 1; w.hz = 1000; Sound o; run (s, set, o, 48000);
    near (pitch (o.wobbulator, 2000, 48000), 1000, 0.01, "steady pitch");
    w.rate = 4; w.depth = 100; Sound m; run (s, set, m, 96000); double lo = 1e9, hi = 0;
    for (size_t i = 4800; i + 960 < m.wobbulator.size(); i += 240) { const double p = pitch (m.wobbulator, i, i + 960); lo = std::min (lo, p); hi = std::max (hi, p); }
    near (hi, 1100, 5, "wobbles up by the depth set"); near (lo, 900, 5, "and down"); int turns = 0; bool above = true;
    for (size_t i = 0; i + 480 < m.wobbulator.size(); i += 240) { const bool now = pitch (m.wobbulator, i, i + 480) > 1000; if (now && ! above) ++turns; above = now; } near (turns, 8, 1, "eight times in two seconds");
    w.rate = w.depth = 0; w.hz = 20; w.scan = 3; Sound x; s.begin (0); run (s, set, x, 48000 * 3 - 4800);
    near (std::log10 (pitch (x.wobbulator, 47000, 49000)), std::log10 (200.0), 0.03, "scanning passes 200 c/s after a third of the time"); near (std::log10 (pitch (x.wobbulator, 95500, 96500)), std::log10 (2000.0), 0.03, "and 2000 after two thirds");
    w.on = false; run (s, set, x, 48000); check (rms (x.wobbulator, x.wobbulator.size() - 1000) == 0, "off is silent");

    // The 1022 engine.
    const auto fresh = [&] (int shape, double hz, double rate, double depth, size_t n) { Sources q; q.prepare (sr); w.on = true; w.shape = shape; w.hz = hz; w.rate = rate; w.depth = depth; w.scan = 0; Sound o2; run (q, set, o2, n); return o2.wobbulator; };
    near (pitch (fresh (1, 1000, 0, 0, 48000), 2000, 48000), 1000, 0.01, "1022: steady pitch");
    { const auto y = fresh (1, 1000, 1, 100, 96000); near (pitch (y, 47000, 47900), 1098, 3, "1022: a saw-tooth climbs"); near (pitch (y, 48500, 49400), 902, 3, "and drops back"); }
    { const auto y = fresh (2, 1000, 1, 100, 96000); near (pitch (y, 47000, 47900), 902, 3, "1022: or falls"); }
    // Dial at 100, 250 either way: through nothing and up again on the other side, as two real oscillators do.
    { const auto y = fresh (2, 100, 1, 250, 96000); near (pitch (y, 46000, 47990), 140, 4, "1022: it passes through zero and rises again"); }
    w.increment = -50; near (pitch (fresh (1, 20, 0, 0, 96000), 9600, 96000), 30, 0.1, "1022: so does the increment"); w.increment = 0;
    { Sources q; q.prepare (sr); w.shape = 1; w.hz = 20; w.rate = w.depth = 0; w.scan = 3; Sound y; run (q, set, y, 48000 * 3 - 4800); near (std::log10 (pitch (y.wobbulator, 95500, 96500)), std::log10 (2000.0), 0.03, "1022: scanning"); w.on = false; run (q, set, y, 48000); check (rms (y.wobbulator, y.wobbulator.size() - 1000) == 0, "1022: off is silent"); }
}

static void gunfire()
{
    Sources s; s.prepare (sr); auto set = quiet(); auto& g = set.gun; g.level = 1; g.decay = 0.5; Sound o; run (s, set, o, 4800); check (rms (o.gun) == 0, "silent until fired");
    s.fire (true); run (s, set, o, 48000); s.fire (false); const auto at = [&] (const Sound& x, double t) { const auto i = (size_t) (4800 + t * sr); return rms (x.gun, i, i + 960); };
    check (at (o, 0) > 0.1, "a steep front", at (o, 0)); near (db (at (o, 0.25) / at (o, 0)), -30, 5, "dying away, dB at half the decay"); check (at (o, 0.9) < 1e-4, "single shot only");
    const auto high = [&] (double cutoff) { g.cutoff = cutoff; Sound x; s.begin (0); s.fire (true); s.fire (false); run (s, set, x, 9600); double a = 0, b = 0; for (double f = 60; f < 200; f += 10) a += level (x.gun, f, 0, 9600); for (double f = 8000; f < 12000; f += 300) b += level (x.gun, f, 0, 9600); return db (b / a); };
    const double close = high (5000), distant = high (150); check (distant < close - 40, "distant gunfire keeps only the lowest sounds, dB", distant, close);
    g.cutoff = 5000; g.rate = 10; g.decay = 2; Sound r; s.begin (0); s.fire (true); run (s, set, r, 48000); s.fire (false); run (s, set, r, 48000); int shots = 0; bool loud = false;
    for (size_t i = 0; i + 240 < r.gun.size(); i += 240) { const double e = rms (r.gun, i, i + 240); if (e > 0.15 && ! loud) { ++shots; loud = true; } if (e < 0.03) loud = false; } near (shots, 10, 1, "ten shots a second while held, still separate"); check (rms (r.gun, 72000) < 1e-4, "stops when let go");
    g.rate = 0; g.decay = 0.1; g.ricochet = true; Sound c; s.begin (0); s.fire (true); s.fire (false); run (s, set, c, 96000); const double p1 = pitch (c.gun, 7200, 8200), p2 = pitch (c.gun, 19200, 20200);
    check (p1 > 1500 && p2 < 0.7 * p1 && p2 > 500, "a ricochet follows, falling in pitch", p1, p2); check (rms (c.gun, 60000) < 1e-5, "and is cut off before it gets too low");
}

/** Renders must repeat exactly at any block size, and the audio thread must never allocate. */
static void repeatable (int shape)
{
    auto set = quiet(); set.wobbulator.shape = shape; set.drift = 3; for (size_t i = 0; i < 12; ++i) { set.oscillator[i] = { 200 + 37.7 * (double) i, i % 2 == 1, 0.4f, 0.6f, i > 9 }; set.circuit[i] = { (int) i % 3, i % 4 == 0 ? -1 : 0.3, (int) (i * 5) % 12 }; }
    set.wobbulator.on = true; set.wobbulator.rate = 2.5; set.wobbulator.depth = 63; set.wobbulator.scan = 7; set.noise.on = true; set.gun.rate = 7; set.gun.ricochet = true;
    const auto take = [&] (int block, bool dirty) { Sources s; s.prepare (sr); Sound o; if (dirty) { s.press (3, 1, 9); s.fire (true); run (s, set, o, 12345, block); o = {}; } s.begin (12.5);
        for (int i = 0; i < 40; ++i) { s.press ((i * 7) % 12, i % 3 - 1, i); if (i % 6 == 0) s.fire (i % 12 == 0); if (i > 4) s.release (i - 4); run (s, set, o, (size_t) (2000 + 77 * i), block); } return o; };
    const auto a = take (64, false); const auto same = [&] (const Sound& b) { return a.steady == b.steady && a.keyed == b.keyed && a.wobbulator == b.wobbulator && a.noise == b.noise && a.gun == b.gun; };
    check (rms (a.keyed) > 0.05 && rms (a.steady) > 0.05 && rms (a.gun) > 0.01, "there is sound in it"); check (same (take (64, true)), "begin() clears everything left over"); for (int b : { 1, 31, 512, 0 }) check (same (take (b, false)), "identical with blocks of " + std::to_string (b));
    bool finite = true; for (auto* x : { &a.steady, &a.keyed, &a.wobbulator, &a.noise, &a.gun }) for (auto v : *x) finite = finite && std::isfinite (v) && std::abs (v) < 12; check (finite, "nothing out of bounds");

    Sources s; s.prepare (sr); for (int i = 0; i < 12; ++i) { s.press (i, 0, i); set.oscillator[(size_t) i].steady = true; set.oscillator[(size_t) i].square = true; } Audio b[5]; for (auto& x : b) x.resize (64);
    const auto t = std::chrono::steady_clock::now(); counting = true; for (int i = 0; i < 7500; ++i) s.process (set, { b[0].data(), b[1].data(), b[2].data(), b[3].data(), b[4].data() }, 64); counting = false;
    const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - t).count() / 10 * 100; check (allocations == 0, "no memory allocated while running", allocations); check (load < 25, "everything on at once, percent of one core", load, 25);
}

int main (int argc, char** argv)
{
    const std::map<std::string, void (*)()> groups { { "oscillator", oscillator }, { "keying", keying }, { "wobbulator", wobbulator }, { "gunfire", gunfire }, { "repeatable", [] { repeatable (0); repeatable (1); } } };
    for (auto& [name, f] : groups) if (argc < 2 || name == argv[1]) { std::cout << "-- " << name << "\n"; f(); }
    std::cout << failures << " failure(s)\n"; return failures != 0;
}
