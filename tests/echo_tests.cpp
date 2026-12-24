#include "Echo.h"
#include <chrono>
#include <iostream>
#include <map>
#include <string>
using namespace echo;
static int failures = 0;
static void check (bool ok, const std::string& what, double got = 0, double want = 0) { std::cout << (ok ? "ok    " : "FAIL  ") << what << "  (got " << got << ", want " << want << ")\n"; if (! ok) ++failures; }
using Audio = std::vector<float>;
static double rms (const Audio& x, size_t a = 0, size_t b = (size_t) -1) { b = std::min (b, x.size()); double s = 0; for (auto i = a; i < b; ++i) s += (double) x[i] * x[i]; return std::sqrt (s / (double) std::max<size_t> (1, b - a)); }
static Audio through (const Settings& s, const Audio& in, double sr = 48000, int block = 64, int chain = 0)
{
    Echoes e; e.prepare (sr); Audio out (in.size()), none (in.size(), 0.0f), spare (in.size());
    for (size_t at = 0; at < in.size();) { const int n = (int) std::min<size_t> (in.size() - at, (size_t) (block > 0 ? block : 1 + std::rand() % 300)); e.run (0, s, chain == 0 ? &in[at] : &none[at], chain == 0 ? &out[at] : &spare[at], n); e.run (1, s, chain == 1 ? &in[at] : &none[at], chain == 1 ? &out[at] : &spare[at], n); at += (size_t) n; }
    return out;
}
static Audio noise (double seconds, double total, double sr = 48000) { uint32_t r = 1; Audio x ((size_t) (total * sr), 0.0f); for (size_t i = 0; i < (size_t) (seconds * sr); ++i) { r = r * 1664525u + 1013904223u; x[i] = 0.3f * ((float) r / 2147483648.0f - 1); } return x; }
static Audio band (const Audio& x, double hz, double sr) { const double w = 2 * pi * hz / sr, a = std::sin (w) / 3, n = 1 / (1 + a); Audio y = x; for (int p = 0; p < 2; ++p) { double s1 = 0, s2 = 0; for (auto& v : y) { const double o = a * n * v + s1; s1 = 2 * std::cos (w) * n * o + s2; s2 = -a * n * v - (1 - a) * n * o; v = (float) o; } } return y; }
/** Seconds to fall 60 dB, from the slope between 5 and 35 dB down after the sound stops. */
static double decay (const Audio& x, double hz, double sr, double from)
{
    const auto y = band (x, hz, sr); std::vector<double> left (y.size() + 1, 0.0); for (size_t i = y.size(); i-- > 0;) left[i] = left[i + 1] + (double) y[i] * y[i];
    const auto a = (size_t) (from * sr); double t5 = 0, t35 = 0; for (size_t i = a; i < y.size(); ++i) { const double d = 10 * std::log10 (left[i] / left[a] + 1e-30); if (t5 == 0 && d < -5) t5 = (double) i; if (d < -35) { t35 = (double) i; break; } } return 2 * (t35 - t5) / sr;
}

static void plates()
{
    for (double t : { 1.0, 2.5, 5.0 }) { Settings s; s.plateSeconds = t; s.plateBass = 20; const auto y = through (s, noise (0.5, 0.6 + t * 1.3)); const double mid = decay (y, 500, 48000, 0.52), top = decay (y, 6000, 48000, 0.52); check (std::abs (mid / t - 1) < 0.15, "plate: seconds at 500 c/s", mid, t); check (top < 0.8 * mid, "   shorter at the top", top, mid); }
    Settings s; for (double sr : { 44100.0, 96000.0 }) { const auto y = through (s, noise (0.5, 3.6, sr), sr); const double t = decay (y, 500, sr, 0.52); check (std::abs (t / 2.5 - 1) < 0.15, "   the same at other sample rates", t, 2.5); }
    // A click must become a dense wash, not separate repeats: the energy in 5 ms steps varies little.
    Audio click (48000, 0.0f); click[0] = 1; s.plateBass = 20; const auto y = through (s, click); double lo = 1e9, hi = 0; for (int i = 8; i < 60; ++i) { const double v = rms (y, (size_t) i * 240, (size_t) (i + 1) * 240); lo = std::min (lo, v); hi = std::max (hi, v); } check (hi / lo < 4, "a click becomes a smooth wash from 40 ms on, highest to lowest", hi / lo, 4);
    const auto low = band (y, 200, 48000), high = band (y, 6000, 48000); const auto first = [] (const Audio& x) { double most = 0; for (size_t i = 0; i < 4800; ++i) most = std::max (most, std::abs ((double) x[i])); for (size_t i = 0;; ++i) if (std::abs (x[i]) > 0.25 * most) return (double) i / 48; }; check (first (high) < first (low), "the top arrives before the bass, ms", first (high), first (low));
    s.plateBass = 300; const auto cut = through (s, noise (1, 1)); s.plateBass = 20; const auto full = through (s, noise (1, 1)); check (rms (band (cut, 60, 48000)) < 0.15 * rms (band (full, 60, 48000)), "bass cut", rms (band (cut, 60, 48000)) / rms (band (full, 60, 48000)));
}
static void drums()
{
    Settings s; s.device = { drum, plate }; s.drumRepeats = 0; Audio click (96000, 0.0f); for (int i = 0; i < 24; ++i) click[(size_t) i] = 0.5f * (float) std::sin (pi * i / 24); auto y = through (s, click);
    int found = 0; for (double p : headPlaces) { const auto at = (size_t) (0.24 * 48000 * p); found += rms (y, at - 20, at + 60) > 8 * rms (y, at + 500, at + 700) + 1e-3; } check (found == heads, "one click comes back from each of the seven heads", found, heads); check (rms (y, 13000) < 1e-5, "   once, with no repeats", rms (y, 13000));
    s.drumRepeats = 0.5; y = through (s, click); const auto at = (size_t) (0.24 * 48000 * 0.263); const double a = rms (y, at - 20, at + 60), b = rms (y, at + 11520 - 20, at + 11520 + 80); check (b > 0.25 * a && b < 0.6 * a, "with repeats the pattern goes round again, quieter", b / a, 0.5);
    s.drumRepeats = 1.1; const auto wild = through (s, noise (0.2, 20)); double most = 0; for (float v : wild) most = std::max (most, (double) std::abs (v)); check (rms (wild, 48000 * 18) > 0.05 && most <= 4, "too much repeats for ever, but stays bounded", rms (wild, 48000 * 18), most);
}
static void rooms()
{
    for (double t : { 0.6, 1.4, 3.0 }) { Settings s; s.device = { room, plate }; s.roomSeconds = t; s.roomDistance = 1; const auto y = through (s, noise (0.5, 0.6 + t * 1.3)); const double got = decay (y, 500, 48000, 0.52); check (std::abs (got / t - 1) < 0.2, "room: seconds at 500 c/s", got, t); }
    Settings s; s.device = { room, plate }; Audio click (24000, 0.0f); click[0] = 1; s.roomDistance = 0; const auto near = through (s, click); s.roomDistance = 1; const auto far = through (s, click); const auto share = [] (const Audio& x) { return rms (x, 0, 1400) / rms (x, 4800, 9600); }; check (share (near) > 2 * share (far), "a close microphone hears more of the first reflections", share (near), share (far)); check (rms (near, 0, 480) < 1e-6, "sound takes time to cross the room (4 m, 11 ms)", rms (near, 0, 480));
}
static void both()
{
    Settings s; for (int d = 0; d < devices; ++d) { s.device = { d, (d + 1) % devices }; const auto x = noise (2, 3); const auto a = through (s, x), b = through (s, x, 48000, 0), c = through (s, x, 48000, 1); check (a == b && a == c, "device " + std::to_string (d) + " is identical at any block size"); const double l = rms (a, 48000, 96000) / rms (x, 48000, 96000); check (l > 0.5 && l < 1.6, "   about as loud as what goes in", l, 1); s.device = { (d + 1) % devices, d }; check (through (s, x, 48000, 64, 1) == a, "   and the same on either chain"); }
    s.device = { drum, drum }; check (s.deviceFor (0) == drum && s.deviceFor (1) != drum, "two chains cannot share one device");
    // Rests when the sound has died away.
    Echoes e; e.prepare (48000); s = {}; s.plateSeconds = 1; Audio x = noise (0.2, 8), y (x.size()), none (x.size(), 0.0f); for (size_t i = 0; i < x.size(); i += 480) { e.run (0, s, &x[i], &y[i], 480); e.run (1, s, &none[i], &none[i], 480); } check (! e.isAwake (plate) && ! e.isAwake (drum) && y.back() == 0, "at rest once it has died away");
    // Changing device leaves no old tail to come back later.
    s.plateSeconds = 5; e.run (0, s, x.data(), y.data(), 9600); e.run (1, s, none.data(), none.data(), 9600); s.device = { room, drum }; e.run (0, s, none.data(), y.data(), 9600); e.run (1, s, none.data(), none.data(), 9600); s.device = { plate, drum }; e.run (0, s, none.data(), y.data(), 9600); check (rms (y, 0, 9600) == 0, "a device that was unplugged comes back silent");
    const auto start = std::chrono::steady_clock::now(); s.device = { plate, room }; e.begin(); x = noise (10, 10); y.resize (x.size()); none.assign (x.size(), 0.0f); Audio z (x.size()); for (size_t i = 0; i < x.size(); i += 480) { e.run (0, s, &x[i], &y[i], 480); e.run (1, s, &x[i], &z[i], 480); } const double load = std::chrono::duration<double> (std::chrono::steady_clock::now() - start).count() * 10; check (load < 15, "plate and room together, percent of one core", load, 15);
}
int main (int argc, char** argv)
{
    const std::map<std::string, void (*)()> groups { { "plate", plates }, { "drum", drums }, { "room", rooms }, { "both", both } };
    for (auto& [name, f] : groups) if (argc < 2 || name == argv[1]) { std::cout << "-- " << name << "\n"; f(); } std::cout << failures << " failure(s)\n"; return failures != 0;
}
