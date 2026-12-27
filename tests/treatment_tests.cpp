#include "Treatments.h"
#include <chrono>
#include <functional>
#include <iostream>
#include <map>
#include <string>
using namespace treatments;
static int failures = 0;
static void check (bool ok, const std::string& what, double got = 0, double want = 0) { std::cout << (ok ? "ok    " : "FAIL  ") << what << "  (got " << got << ", want " << want << ")\n"; if (! ok) ++failures; }
static void near (double got, double want, double tol, const std::string& what) { check (std::abs (got - want) <= tol, what, got, want); }
using Audio = std::vector<float>; constexpr double sr = 48000;
static double level (const Audio& x, double hz, size_t a = 24000, size_t n = 48000)
{ double c = 0, s = 0; for (size_t i = 0; i < n; ++i) { const double k = 2 * pi * (double) i / (double) n, w = 2 * pi * hz * (double) i / sr, v = x[a + i] * (0.42 - 0.5 * std::cos (k) + 0.08 * std::cos (2 * k)); c += v * std::cos (w); s += v * std::sin (w); } return 2 * std::sqrt (c * c + s * s) / (0.42 * (double) n); }
static double db (double x) { return 20 * std::log10 (std::max (x, 1e-12)); }
static Audio sine (double hz, double a = 0.5, size_t n = 72000) { Audio x (n); for (size_t i = 0; i < n; ++i) x[i] = (float) (a * std::sin (2 * pi * hz * (double) i / sr)); return x; }
static Audio pass (int unit, const Settings& s, const std::vector<const Audio*>& in, int block = 64)
{
    Treatments t; t.prepare (sr); const size_t n = in[0]->size(); Audio out (n);
    for (size_t at = 0; at < n;) { const auto m = std::min (n - at, (size_t) (block > 0 ? block : 1 + std::rand() % 200)); std::array<const float*, 16> p {}; for (size_t i = 0; i < in.size(); ++i) p[i] = in[i] != nullptr ? in[i]->data() + at : nullptr; t.run (unit, s, p.data(), &out[at], (int) m); at += m; }
    return out;
}
static double gain (int unit, const Settings& s, double hz) { const auto x = sine (hz); return db (level (pass (unit, s, { &x }), hz) / 0.5); }

static void filters()
{
    Settings s; near (gain (filter1, s, 1000), 0, 0.001, "out of circuit: untouched, dB");
    for (int i : { 1, 5, 9 }) { s = {}; s.filter[0].low = i; const double f = lowPass[(size_t) i]; near (gain (filter1, s, f), -3, 0.2, "low-pass at its cut-off " + std::to_string ((int) f)); near (gain (filter1, s, f / 4), 0, 0.1, "   two octaves below"); if (f < 5000) check (gain (filter1, s, f * 4) < -45, "   two octaves above", gain (filter1, s, f * 4), -48); }
    for (int i : { 1, 5, 9 }) { s = {}; s.filter[1].high = i; const double f = highPass[(size_t) i]; near (gain (filter2, s, f), -3, 0.2, "high-pass at its cut-off " + std::to_string ((int) f)); if (f * 3 < 20000) near (gain (filter2, s, f * 3), 0, 0.2, "   above"); near (gain (filter2, s, f / 2), -24, 2, "   an octave below"); }
    s = {}; s.band.fill (1); double lo = 99, hi = -99; for (double f = 80; f < 7000; f *= 1.13) { const double g = gain (bands, s, f); lo = std::min (lo, g); hi = std::max (hi, g); } check (hi - lo < 3.5, "octave filter, all up: nearly flat, dB from lowest to highest", lo, hi);
    s.band.fill (0); s.band[4] = 1; near (gain (bands, s, 1000), 0, 0.2, "one band up"); check (gain (bands, s, 250) < -25, "   others well down, dB", gain (bands, s, 250)); s.narrow = true; check (gain (bands, s, 700) < -20, "third-octave width is narrower, dB", gain (bands, s, 700));
    s = {}; s.responseHz = 2000; s.responseDb = 12; near (gain (response, s, 2000), 12, 0.05, "response lifted"); near (gain (response, s, 100), 0, 0.3, "   elsewhere left alone");
}

static void rings()
{
    Settings s; s.ring[0].diodes = 0; s.ring[0].hz = 300; const auto x = sine (1000); auto y = pass (ring1, s, { &x });
    near (level (y, 700), 0.25, 0.005, "difference tone"); near (level (y, 1300), 0.25, 0.005, "sum tone"); check (db (level (y, 1000)) < -70 && db (level (y, 300)) < -70, "neither original gets through, dB", db (level (y, 1000)), db (level (y, 300)));
    const auto c = sine (440, 1); y = pass (ring1, s, { &x, &c }); near (level (y, 560), 0.25, 0.005, "carrier from another jack"); 
    s.ring[1].diodes = 1; s.ring[1].hz = 30; y = pass (ring2, s, { &x }); check (level (y, 970) > 0.1 && level (y, 1090) > 0.01 && db (level (y, 1000)) < -60, "diodes at 30 c/s: many sidebands, but still no original", level (y, 970), level (y, 1090));
    const auto quiet = pass (ring2, s, { &x, nullptr }); Audio none (72000, 0.0f); y = pass (ring2, s, { &none }); check (db (level (y, 30)) < -100, "no signal: the carrier does not leak, dB", db (level (y, 30)));
    // False tones: 9 kHz against 8.3 kHz makes 700 and 17300, and with diodes odd multiples that must not fold down loudly.
    const auto h = sine (9000), k = sine (8300, 1); s.ring[0].diodes = 0; y = pass (ring1, s, { &h, &k }); check (db (level (y, 48000 - 2 * 17300)) < -60, "clean when both are high, dB", db (level (y, 48000 - 2 * 17300)));
}

static void levels()
{
    Settings s; s.shaperDb = 50; s.shaperLevel = 0.5f; const auto x = sine (300, 0.3); auto y = pass (shaper, s, { &x }); near (level (y, 300), 0.5 * 4 / pi, 0.02, "a sine comes out square"); near (db (level (y, 900) / level (y, 300)), -9.54, 0.4, "   third harmonic, dB");
    const auto high = sine (3100, 0.3); y = pass (shaper, s, { &high }); double worst = 0; for (double g = 200; g < 12000; g += 97) if (std::abs (std::remainder (g, 3100)) > 20) worst = std::max (worst, level (y, g)); check (db (worst) < -50, "   few false tones, dB", db (worst), -50);
    const auto hiss = sine (2000, 0.0008); y = pass (shaper, s, { &hiss }); check (level (y, 2000) < 0.02, "   hiss does not set it off", level (y, 2000));
    s.limiterDb = 20; for (double a : { 0.1, 0.4, 0.9 }) { const auto l = sine (500, a); y = pass (limiter, s, { &l }); near (level (y, 500), 0.5, 0.05, "limited to the same level from " + std::to_string (a)); }
    const auto soft = sine (500, 0.01); near (level (pass (limiter, s, { &soft }), 500), 0.1, 0.001, "quiet sound is only amplified");
}

static void crystalPalace()
{
    Settings s; s.palace.patched.fill (true); s.palace.motor.speed = 1; s.palace.motor.wobble = 0; std::vector<Audio> tones; std::vector<const Audio*> in; for (int i = 0; i < 16; ++i) tones.push_back (sine (400 + 150 * i, 0.5, 96000)); for (auto& t : tones) in.push_back (&t);
    const auto y = pass (palace, s, in); int right = 0; for (int i = 0; i < 16; ++i) { const auto at = (size_t) (48000 * (1 + (i % 16) / 16.0)); if (at < 1200 || at + 1200 > y.size()) continue; int best = 0; for (int k = 0; k < 16; ++k) if (level (y, 400 + 150 * k, at - 1200, 2400) > level (y, 400 + 150 * best, at - 1200, 2400)) best = k; right += best == i; } check (right >= 15, "one turn a second visits all sixteen inputs in order", right, 16);
}

static void stabilising()
{
    Settings s; for (double hz : { 60.0, 200.0, 1000.0, 5000.0, 9000.0 }) for (double by : { 100.0, -37.0 })
    {
        s.shift.hz = by; const auto x = sine (hz); const auto y = pass (stabiliser, s, { &x }); const double right = level (y, hz + by), wrong = level (y, hz - by), same = level (y, hz);
        const auto what = std::to_string ((int) hz) + " c/s moved by " + std::to_string ((int) by); near (db (right / 0.5), hz > 8000 ? -0.2 : hz + by < 30 ? -1 /* the output keeps out standing voltages */ : 0, 0.3, what + ", dB"); check (db (wrong / right) < -40 && db (same / right) < -40, "   and not the other way, nor left behind, dB", db (wrong / right), db (same / right));
    }
    // Harmonics no longer belong together: 200, 400 and 600 become 250, 450 and 650.
    Audio chord (72000); for (int h = 1; h <= 3; ++h) { const auto x = sine (200.0 * h, 0.2); for (size_t i = 0; i < x.size(); ++i) chord[i] += x[i]; } s.shift.hz = 50; auto y = pass (stabiliser, s, { &chord }); check (level (y, 250) > 0.19 && level (y, 450) > 0.19 && level (y, 650) > 0.19 && level (y, 500) < 0.003, "every harmonic moves by the same amount", level (y, 450));
    // Phasing: half a cycle a second against the direct sound comes and goes every two seconds.
    const auto x = sine (1000, 0.5, 48000 * 6); s.shift.hz = 0.5; s.shift.direct = 1; y = pass (stabiliser, s, { &x }); double most = 0, least = 9; for (size_t a = 24000; a + 4800 < y.size(); a += 2400) { const double v = level (y, 1000, a, 4800); most = std::max (most, v); least = std::min (least, v); } check (most > 0.47 && least < 0.05, "against the direct sound it phases, loudest and softest", most, least);
    // The trim.
    const auto z = sine (1000); s = {}; s.shift.hz = 800; y = pass (stabiliser, s, { &z }); check (db (level (y, 800)) < -80, "in balance the carrier is silent, dB", db (level (y, 800))); s.shift.trim = 1; y = pass (stabiliser, s, { &z }); check (level (y, 800) > 0.05 && level (y, 200) > 0.15, "fiddled with, it whistles and the other sideband gets through", level (y, 800), level (y, 200));
    // False tones: 15 kc/s moved up by 2000 stays where it belongs.
    s = {}; s.shift.hz = 2000; const auto h = sine (23500); y = pass (stabiliser, s, { &h }); check (db (level (y, 48000 - 25500)) < -20, "the very highest sounds do not come back down, dB", db (level (y, 48000 - 25500)));
}

static void repeatable()
{
    Settings s; s.filter[0] = { 3, 4 }; s.band.fill (0.7f); s.responseDb = 9; s.ring[0].diodes = 0.7f; s.palace.motor.speed = 3; s.palace.motor.wobble = 0.3f; s.palace.vibrato.depth = 2; s.palace.patched[5] = true; s.shift = { -71, 0.2f, 0.1f, 0.9f };
    const auto a = sine (333, 0.4), b = sine (71, 0.8); for (int u = 0; u < units; ++u) { const auto x = pass (u, s, { &a, &b }), y = pass (u, s, { &a, &b }, 0), z = pass (u, s, { &a, &b }, 1); check (x == y && x == z && level (x, 333) + level (x, 262) > 0.01, "unit " + std::to_string (u) + " is identical at any block size"); }
    // The order of a chain, and of a loop.
    std::array<unsigned, units> from {}; from[filter1] = 1u << limiter; from[limiter] = 1u << ring1; Order o (from); check (! o.isLate (limiter, filter1) && ! o.isLate (ring1, limiter), "a chain runs in the order it is plugged"); from[ring1] = 1u << filter1; Order p (from); check ((int) p.isLate (limiter, filter1) + (int) p.isLate (ring1, limiter) + (int) p.isLate (filter1, ring1) == 1, "a loop is late in one place only"); from = {}; from[bands] = 1u << bands; check (Order (from).isLate (bands, bands), "a unit plugged into itself is late");
    // Runaway: twelve decibels round and round.
    Treatments t; t.prepare (sr); s.responseDb = 15; s.responseHz = 1000; float back[64] {}, out[64]; float most = 0; for (int i = 0; i < 4000; ++i) { float in[64]; for (int k = 0; k < 64; ++k) in[k] = back[k] + (i == 0 && k == 0 ? 0.5f : 0.0f); const float* q[] = { in }; t.run (response, s, q, out, 64); for (int k = 0; k < 64; ++k) { most = std::max (most, std::abs (out[k])); back[k] = out[k]; } } check (std::isfinite (most) && most <= 4 && most > 1, "a loop above unity gain howls but stays bounded", most, 4);
    Audio z (64); const float* q[16]; for (auto& i : q) i = a.data(); const auto start = std::chrono::steady_clock::now(); for (int i = 0; i < 7500; ++i) for (int u = 0; u < units; ++u) t.run (u, s, q, z.data(), 64); const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() * 10; check (load < 25, "every unit at once, percent of one core", load, 25);
}
int main (int argc, char** argv)
{
    const std::map<std::string, void (*)()> groups { { "filters", filters }, { "rings", rings }, { "levels", levels }, { "palace", crystalPalace }, { "stabiliser", stabilising }, { "repeatable", repeatable } };
    for (auto& [name, f] : groups) if (argc < 2 || name == argv[1]) { std::cout << "-- " << name << "\n"; f(); } std::cout << failures << " failure(s)\n"; return failures != 0;
}
