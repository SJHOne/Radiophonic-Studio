#include "SoundData.h"
#include "Starters.h"
#include <future>
#include <map>
using namespace tape;

namespace starters
{
namespace
{
constexpr double sr = 48000;
using Audio = std::vector<float>;

Audio blank (double seconds) { return Audio ((size_t) (seconds * sr), 0.0f); }
Audio level (Audio x, float peak)
{
    float hi = 1e-9f; for (float v : x) hi = std::max (hi, std::abs (v));
    for (auto& v : x) v *= peak / hi;
    const size_t end = std::min<size_t> (x.size(), 480); for (size_t i = 0; i < end; ++i) x[x.size() - 1 - i] *= (float) i / (float) end;      // never ends with a click
    return x;
}
struct Hiss { uint32_t s; float next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return (float) ((double) s / 2147483648.0 - 1.0); } };
/** Two-pole resonator: noise through it has a pitch. */
struct Resonator
{
    double a = 0, b = 0, y1 = 0, y2 = 0;
    void set (double hz, double width) { const double r = std::exp (-pi * width / sr); a = 2 * r * std::cos (2 * pi * hz / sr); b = -r * r; }
    double run (double x) { const double y = x + a * y1 + b * y2; y2 = y1; y1 = y; return y; }
};

// The sounds. Those with a pitch are D: 293.7 c/s, or an octave or two away.
constexpr double d4 = 293.665;

Audio lampshade()
{
    auto x = blank (3.5); Hiss n { 0x1963 };
    const double ratio[] = { 1, 1.004, 2.756, 2.768, 5.404, 8.933, 13.34 }, loud[] = { 0.5, 0.28, 0.3, 0.14, 0.16, 0.08, 0.04 }, fade[] = { 1.1, 1.3, 2.0, 2.3, 3.6, 5.5, 9 };
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr; double v = 0.25 * n.next() * std::exp (-t * 500);
        for (int p = 0; p < 7; ++p) v += loud[p] * std::exp (-t * fade[p]) * std::sin (2 * pi * d4 * ratio[p] * t);
        x[i] = (float) (v * std::min (1.0, t / 0.0008));
    }
    return level (x, 0.5f);
}
Audio pluckedString()
{
    auto x = blank (3.5); Hiss n { 0x1957 };
    const double period = sr / (d4 / 2) - 0.5; const auto whole = (size_t) period; const double part = period - (double) whole;
    std::vector<double> line (whole + 2); for (size_t i = 0; i < line.size(); ++i) line[i] = n.next();
    for (int pass = 0; pass < 3; ++pass) for (size_t i = 1; i < line.size(); ++i) line[i] = 0.5 * (line[i] + line[i - 1]);         // plucked with a finger
    size_t at = 0; double last = 0;
    const auto read = [&] (size_t back) { return line[(at + line.size() - back) % line.size()]; };
    for (auto& v : x)
    {
        const double y = (1 - part) * read (whole) + part * read (whole + 1), next = 0.9975 * 0.5 * (y + last);
        last = y; line[at] = next; at = (at + 1) % line.size(); v = (float) next;
    }
    double low = 0; for (auto& v : x) { low += 0.002 * (v - low); v -= (float) low; }
    return level (x, 0.5f);
}
Audio bottle()
{
    auto x = blank (3); Hiss n { 0x1960 }; Resonator narrow, wide; narrow.set (d4, 7); wide.set (d4 * 2.9, 500); double phase = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr, breath = std::min (1.0, t / 0.12) * std::clamp ((2.95 - t) / 0.5, 0.0, 1.0), w = n.next();
        phase += d4 * (1 + 0.004 * std::sin (2 * pi * 4.6 * t) * std::min (1.0, t)) / sr;
        x[i] = (float) (breath * (std::sin (2 * pi * phase) + 0.12 * std::sin (4 * pi * phase) + 0.004 * narrow.run (w) + 0.006 * wide.run (w)));
    }
    return level (x, 0.45f);
}
/** An oscillator through the keying unit. */
Audio pip()
{
    auto x = blank (1); sources::Keyer k; k.set (sr, { 0, 0.32, 0 }); k.press(); const auto step = (uint64_t) (2 * d4 / sr * 18446744073709551616.0); uint64_t phase = 0;
    for (size_t i = 0; i < x.size(); ++i) { if (i == (size_t) (0.06 * sr)) k.release(); phase += step; x[i] = k.process (sources::Wave::sine (phase)); }
    return level (x, 0.45f);
}
/** Four pairs of oscillators, brought up and down slowly by hand. */
Audio cloud()
{
    auto x = blank (6); const double semis[] = { -12, -5, -2, 3 }; uint64_t phase[8] {};
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr / 6, s = std::sin (pi * t); double v = 0;
        for (int p = 0; p < 8; ++p)
        {
            phase[p] += (uint64_t) (d4 * std::pow (2.0, semis[p / 2] / 12) * (p % 2 ? 1.0035 : 0.9975) / sr * 18446744073709551616.0);
            v += sources::Wave::sine (phase[p]) * (p < 4 ? 1.0 : 0.6);
        }
        x[i] = (float) (v * s * s);
    }
    return level (x, 0.45f);
}
Audio swoop()
{
    auto x = blank (4); double phase = 0;
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr, rise = 0.5 - 0.5 * std::cos (2 * pi * t / 4), hz = 180 * std::pow (9.0, rise) + 40 * rise * std::sin (2 * pi * 6.3 * t);
        phase += hz / sr; x[i] = (float) (std::sin (2 * pi * phase) * std::min (1.0, t / 0.3) * std::min (1.0, (4 - t) / 0.6));
    }
    return level (x, 0.4f);
}
Audio wind()
{
    auto x = blank (12); Hiss n { 0x1966 }; Resonator r[3];
    for (size_t i = 0; i < x.size(); ++i)
    {
        const double t = (double) i / sr;                  // everything comes round again after 12 seconds, for a loop
        if (i % 32 == 0) for (int k = 0; k < 3; ++k) r[k].set ((260 + 230 * k) * std::pow (2.0, 0.6 * std::sin (2 * pi * (k + 1) * t / 12 + k)), 45 + 30 * k);
        const double w = n.next(); double v = 0; for (int k = 0; k < 3; ++k) v += r[k].run (w) * (0.6 + 0.4 * std::sin (2 * pi * (k + 1) * t / 12 + 2 * k)) / (1 + k);
        x[i] = (float) v;
    }
    return level (x, 0.4f);
}
Audio thump()
{
    auto x = blank (0.6); double phase = 0;
    for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / sr; phase += (52 + 95 * std::exp (-t * 38)) / sr; x[i] = (float) (std::sin (2 * pi * phase) * std::exp (-t * 11) * std::min (1.0, t / 0.001)); }
    return level (x, 0.55f);
}
Audio tick()
{
    auto x = blank (0.3); Hiss n { 0x1968 }; double last = 0;
    for (size_t i = 0; i < x.size(); ++i) { const double t = (double) i / sr, w = n.next(); x[i] = (float) ((w - last) * std::exp (-t * 55) * std::min (1.0, t / 0.0005)); last = w; }
    return level (x, 0.4f);
}

/** The time tunnel: one note of a dense chord for each track, in the manner of the effect in Pyramids of Mars. Begun by measuring that
    effect's spectrum, throb and length, then made darker and less regular by ear; nothing of the recording is here. Each note is an
    organ-like tone, once steady and twice from a machine whose speed wobbles. No two wobble quite alike, and the depth, loudness and
    tone of each wander slowly. */
struct TunnelNote { const char* name; double semitones, loud, slope; };
const TunnelNote tunnelChord[] = { { "E", 0, 1, 0.6 }, { "D below", -2, 0.7, 0.6 }, { "G sharp", 4, 0.4, 0.75 }, { "B below", -5, 0.4, 0.8 }, { "A", 5, 0.33, 0.85 }, { "B above", 7, 0.28, 0.75 }, { "Low E", -12, 0.5, 0.9 } };
constexpr double tunnelSeconds = 11;
Audio tunnel (const TunnelNote& note, int which)
{
    auto out = blank (tunnelSeconds); const double hz = 335.2 * std::pow (2.0, note.semitones / 12);        // E, a third of a semitone sharp, as measured
    constexpr size_t size = 4096; constexpr double most = 2.2;
    for (int layer = 0; layer < 3; ++layer)
    {
        Hiss n { 0x1975u + 977u * (uint32_t) (which * 3 + layer) }; for (int i = 0; i < 20; ++i) n.next();
        const auto chance = [&n] { return 0.5 + 0.5 * n.next(); };
        // Slow noise with a size of 1, never far beyond: how an unsteady hand or motor wanders.
        const auto wander = [&] (double speed)
        {
            Audio w (out.size()); double a = 0, b = 0, sum = 0; const double k = 1 - std::exp (-2 * pi * speed / sr);
            for (int i = 0; i < (int) (sr / speed); ++i) { a += k * (n.next() - a); b += k * (a - b); }
            for (auto& v : w) { a += k * (n.next() - a); b += k * (a - b); v = (float) b; sum += b * b; }
            const double scale = 1 / std::sqrt (sum / (double) w.size()); for (auto& v : w) v = (float) std::clamp (v * scale, -most, most);
            return w;
        };
        // One cycle of the tone, muffled and more open.
        std::vector<double> dark (size + 1), open (size + 1);
        for (int h = 1; h < 41 && hz * h < 6000; ++h)
        {
            const double f = hz * h, loud = (h == 1 ? 0.7 : std::pow (h, -note.slope)) / std::sqrt (1 + std::pow (110 / f, 2)), at = 2 * pi * chance();
            const double d = loud / std::sqrt (1 + std::pow (f / 750, 4)), o = loud / std::sqrt (1 + std::pow (f / 2000, 5));
            for (size_t i = 0; i <= size; ++i) { const double s = std::sin (2 * pi * h * (double) i / size + at); dark[i] += d * s; open[i] += o * s; }
        }
        const bool steady = layer == 2; const double wobble = steady ? 0.05 : 1, rate = (layer == 1 ? 12.25 : 8.47) * (1 + 0.05 * n.next());
        const auto shake = wander (14), drift = wander (0.35), depth = wander (0.5), swell = wander (0.45), tone = wander (0.3); double turn = 2 * pi * chance(), slip = 0;
        for (size_t i = 0; i < out.size(); ++i)
        {
            turn += 2 * pi * rate * (1 + 0.06 * depth[i]) / sr; slip += 0.0018 * drift[i] / sr;
            const double t = (double) i / sr, deep = 1 + 0.3 * depth[i], late = wobble * deep * (0.018 / (2 * pi * rate) * std::sin (turn) + 0.0002 * shake[i]) + slip;
            double p = hz * (t + late); p = (p - std::floor (p)) * size; const auto j = std::min (size - 1, (size_t) p); const double part = p - (double) j;
            const double low = dark[j] + part * (dark[j + 1] - dark[j]), high = open[j] + part * (open[j + 1] - open[j]), mix = std::clamp (0.5 + 0.3 * tone[i], 0.0, 1.0);
            out[i] += (float) ((layer == 0 ? 1.0 : 0.7) * note.loud * (low + mix * (high - low)) * (1 + 0.35 * deep * std::sin (turn + 0.8)) * (1 + 0.42 * swell[i]));
        }
    }
    for (size_t i = 0; i < out.size(); ++i) { const double t = (double) i / sr; out[i] *= (float) (std::pow (std::min (1.0, t / 2), 1.3) * std::min (1.0, (tunnelSeconds - t) / 0.7)); }
    return out;
}

/** A key drawn once along the longest wound string of a piano. It catches on every winding, so its speed gives a pitch; the string sounds on either
    side of it, one part growing shorter as the other grows longer; and the frame and the other strings answer. */
Audio scrape()
{
    auto x = blank (2.4); Hiss n { 0x1963 }; constexpr double stroke = 0.82, f0 = 43;
    Resonator frame[34]; double loud[34]; for (int k = 0; k < 34; ++k) { const double hz = 330 * std::pow (24.0, (k + 0.45 * n.next()) / 34); frame[k].set (hz, 5 + 0.005 * hz); loud[k] = std::sin (2 * pi * hz / sr) * std::sqrt ((5 + 0.005 * hz) / sr) * (0.6 + 0.4 * n.next()) * std::pow (hz / 330, -0.45); }
    std::vector<double> line[2] { std::vector<double> (4096), std::vector<double> (4096) }; double last[2] {}; size_t at = 0;
    double phase = 0, hit = 0, strength = 0, unsteady = 0, grip = 0, low = 0, before = 0;
    for (size_t i = 0; i < x.size(); ++i, ++at)
    {
        const double t = (double) i / sr, part = std::min (1.0, t / stroke), moving = part < 1 ? std::sin (pi * std::pow (part, 0.85)) : 0;
        if (i % 24 == 0) { unsteady += 0.12 * (n.next() - unsteady); grip += 0.05 * (n.next() - grip); }
        phase += (780 + 560 * moving) * (1 + 0.4 * unsteady) / sr;
        if (part < 1 && phase >= 1) { phase -= 1; hit = 1; strength = std::max (0.0, 0.55 + 0.6 * n.next() + 1.8 * grip); }        // some windings catch, some are skated over
        const double w = n.next(), touch = (hit * strength * (0.4 + w) + 0.10 * w) * std::pow (moving, 1.2); hit *= 0.90;
        low += 0.45 * (touch - low); const double click = low - before; before += 0.05 * (low - before);
        const double where = 0.10 + 0.32 * (part - std::sin (2 * pi * part) / (2 * pi)); double y = 0;
        for (int k = 0; k < 2; ++k)
        {
            const double ago = sr / f0 * (k == 0 ? where : 1 - where), f = ago - std::floor (ago); auto& l = line[k];
            const double back = (1 - f) * l[(at - (size_t) ago) & 4095] + f * l[(at - (size_t) ago - 1) & 4095], turned = 0.985 * (0.72 * back + 0.28 * last[k]); last[k] = back;
            l[at & 4095] = click - turned; y += turned;                     // both ends are fixed
        }
        double v = 0.32 * y + 0.5 * click; for (int k = 0; k < 34; ++k) v += 26 * loud[k] * frame[k].run (click) * 0.05;
        x[i] = (float) (v * std::min (1.0, t / 0.01) * std::min (1.0, (2.4 - t) / 0.8));
    }
    return level (x, 0.5f);
}

Strip onTape (const Audio& x) { return fromAudio (x, sr, 15); }

struct Note { double at, semitones, beats; };              // when, how far from the sound's own pitch, how long until it is cut off

/** A tune from one sound: a dub at a speed for each pitch, then a piece of it for each note, with leader between. */
Strip splice (const Audio& sound, const std::vector<Note>& notes, double beats, const BenchSettings& like)
{
    constexpr double lead = 3, early = 0.16;               // the cut falls just before the sound, so that the slanted join has finished
    const auto played = Strip::join (Strip::join (Strip::blank (lead), onTape (sound)), Strip::blank (4));
    std::map<double, double> longest; for (auto& n : notes) longest[n.semitones] = std::max (longest[n.semitones], n.beats);
    std::map<double, Strip> dubs;
    for (auto [semitones, length] : longest)
    {
        const double ratio = std::pow (2.0, semitones / 12), wanted = lead + (length * beat + 1) * ratio;
        dubs[semitones] = edits::dub (played.piece (0, std::min (played.length(), inches (wanted)), 90, 90), 15 * ratio, 15, like);
    }
    Strip all; const auto fill = [&all] (int64_t to) { if (const auto gap = to - all.length(); gap > 0) all = Strip::join (all, Strip::blank ((double) gap / density).piece (0, gap)); };
    for (auto& n : notes)
    {
        fill (inches (n.at * beat));
        const auto& d = dubs[n.semitones]; const auto from = inches (lead / std::pow (2.0, n.semitones / 12) - early), length = inches ((n.at + n.beats) * beat) - all.length(), there = std::min (length, d.length() - from);
        all = Strip::join (all, d.piece (from, from + there));
        fill (all.length() + length - there);
    }
    fill (inches (beats * beat));
    return all.piece (0, inches (beats * beat));
}
std::vector<Note> repeated (const std::vector<Note>& once, double every, std::initializer_list<double> starts)
{
    std::vector<Note> all; for (double s : starts) for (auto n : once) { n.at += s * every; all.push_back (n); }
    return all;
}

const std::vector<Note> bassLine { { 0, -12, 1.5 }, { 1.5, -12, 0.5 }, { 2, -5, 1 }, { 3, -7, 1 }, { 4, -14, 1.5 }, { 5.5, -14, 0.5 }, { 6, -9, 1 }, { 7, -7, 1 } };
const std::vector<Note> tune { { 0, 0, 1.5 }, { 1.5, 7, 0.5 }, { 2, 5, 1 }, { 3, 3, 1 }, { 4, 10, 2 }, { 6, 9, 1 }, { 7, 5, 1 }, { 8, 3, 1.5 }, { 9.5, 5, 0.5 }, { 10, 7, 1 }, { 11, 12, 1 }, { 12, 7, 2 }, { 14, 5, 2 } };
const std::vector<Note> bubbles { { 0, 0, 0.5 }, { 0.5, 7, 0.5 }, { 1.5, 12, 0.5 }, { 2, 10, 0.5 }, { 3, 15, 0.5 }, { 3.5, 7, 0.5 }, { 4.5, 5, 0.5 }, { 5, 12, 0.5 }, { 6, 0, 0.5 }, { 7, 10, 0.5 }, { 7.5, 7, 0.5 }, { 8.5, 15, 0.5 }, { 9.5, 5, 0.5 }, { 10, 7, 0.5 }, { 11, 12, 0.5 } };
const std::vector<Note> thumps { { 0, 0, 1 }, { 1.5, 0, 0.5 }, { 4, 0, 1 }, { 5.5, 3, 0.5 }, { 6, 0, 1 } };
const std::vector<Note> ticks { { 1, 0, 0.5 }, { 2.5, 5, 0.5 }, { 3, 0, 0.5 }, { 5, 0, 0.5 }, { 6.5, 5, 0.5 }, { 7, 0, 0.25 }, { 7.25, 7, 0.25 }, { 7.5, 5, 0.5 } };

Strip bassLoop (const BenchSettings& like)   { return splice (pluckedString(), bassLine, 8, like).looped(); }
Strip tuneLoop (const BenchSettings& like)   { return splice (lampshade(), tune, 16, like).looped(); }
Strip bubbleLoop (const BenchSettings& like) { return splice (pip(), bubbles, 12, like).looped(); }
Strip rhythmLoop (const BenchSettings& like)
{
    // Two tapes played together and recorded on a third.
    const auto a = splice (thump(), thumps, 8, like), b = splice (tick(), ticks, 8, like); auto x = toAudio (a, 96000, 15), y = toAudio (b, 96000, 15);
    for (size_t i = 0; i < x.size() && i < y.size(); ++i) x[i] += 0.6f * y[i];
    return Strip::fromSamples (x).piece (0, a.length(), 90, 90).looped();
}
Strip windLoop() { const auto s = onTape (wind()); return s.piece (inches (1), s.length() - inches (1)).looped(); }
Strip backwards (const Audio& x) { return onTape (x).turnedOver(); }

const char* const spliced = "Dubbed at a speed for each note, cut and joined. 120 beats a minute at 15 ips";
}

const About& about (int piece)
{
    static const About all[] = {
        { "Three loops", "Press PLAY on machines 1, 2 and 3. Machine 3's loop is twelve beats long, against eight and sixteen, so the pattern keeps changing. Try Varispeed, REV, or another loop from the shelf.", 0, false },
        { "Eight-track piece", "Press PLAY. Then try the tracks' Replay knobs here, or the faders and echo on the CONSOLE page.", 4, false },
        { "Echo on one tape", "Press REC on machine 1 below, then click a few keys. The Feedback knobs on the TAPE page set how much comes round; above 100% it runs away.", 1, true },
        { "Keys through the plate", "Click the keys, or play a MIDI keyboard. Slow attacks and long decays, tuned in pure fifths, through the echo plate on the CONSOLE page.", 1, true },
        { "Night wind", "Sounding already: the Main fader opens by itself. Change the octave filter on TREAT, or press START 1 for a lower wind underneath.", 3, false },
        { "Chord round the Crystal Palace", "Sounding already, with no tape: the Main fader opens by itself. Turn Speed, Vane and Gap on the TREAT page.", 3, false },
        { "Sutekh's time tunnel", "Press PLAY: eleven seconds. Each track is one note of the chord. Try the Speed knob, or more echo on the CONSOLE page.", 4, false },
        { "TARDIS take-off", "Press PLAY: 84 seconds, a layer to a track. The manual tells how to make each one yourself, with the machines here.", 4, false },
        { "Dalek computer", "Press REC on machine 1, then PLAY on the 8-TRACK page. Try Spacing, machine 2's Feedback, or the eight-track's Speed.", 0, false },
        { "The Krotons' ship", "Press START ALL. Then try the Crystal Palace's Speed, Vane and cords on the TREAT page, or slow a machine with Varispeed.", 3, false } };
    return all[juce::jlimit (0, (int) pieces - 1, piece)];
}

Strip fromFile (const char* name)
{
    int size = 0; const char* data = sounddata::getNamedResource (name, size); jassert (data != nullptr);
    juce::WavAudioFormat wav; const std::unique_ptr<juce::AudioFormatReader> reader (wav.createReaderFor (new juce::MemoryInputStream (data, (size_t) size, false), true));
    if (reader == nullptr) return Strip::blank (1);
    juce::AudioBuffer<float> x (1, (int) reader->lengthInSamples); reader->read (&x, 0, x.getNumSamples(), 0, true, false);
    return fromAudio (std::vector<float> (x.getReadPointer (0), x.getReadPointer (0) + x.getNumSamples()), reader->sampleRate, 15);
}

std::vector<Tape> realTapes()
{
    const char* from = "A real recording, from the Versilian Community Sample Library, public domain"; std::vector<Tape> all;
    for (auto [name, file] : { std::pair ("Bass drum, struck", "bass_drum_wav"), { "Brake drum, hammered", "brake_drum_hammer_wav" }, { "Piano, lowest C", "piano_low_c_wav" }, { "Gong, struck", "gong_wav" }, { "Gong, scraped", "gong_scraped_wav" },
                               { "Siren, slow turn", "siren_long_wav" }, { "Siren, quick turn", "siren_short_wav" }, { "Cymbal, bowed", "cymbal_bowed_1_wav" }, { "Cymbal, bowed twice", "cymbal_bowed_2_wav" }, { "Guiro, scraped", "guiro_wav" },
                               { "Ratchet", "ratchet_wav" }, { "Brake drum, bowed", "brake_drum_bowed_wav" } }) all.push_back ({ name, from, fromFile (file) });
    all.push_back ({ "Piano strings, scraped", "Six strokes with a coin along a bass string, slowed an octave, with echo and plate. Calculated by Piano Scrape, not a recording", fromFile ("piano_scraped_wav") });
    all.push_back ({ "Piano strings, swept", "A coin flicked down over all the bass strings, slowed two octaves. Calculated by Piano Scrape, not a recording", fromFile ("piano_swept_wav") });
    return all;
}

std::vector<Tape> makeTapes (const BenchSettings& like)
{
    const char* one = "One sound, to dub, cut and turn over. Calculated, not recorded from a real one. Its pitch is D";
    // The slower ones at the same time.
    const auto go = [] (auto f) { return std::async (std::launch::async, f); };
    auto rhythm = go ([&] { return rhythmLoop (like); }), bass = go ([&] { return bassLoop (like); }), tunes = go ([&] { return tuneLoop (like); }), bubble = go ([&] { return bubbleLoop (like); }), wind = go ([] { return windLoop(); });
    auto shade = go ([] { return onTape (lampshade()); }), string = go ([] { return onTape (pluckedString()); }), clouds = go ([] { return onTape (cloud()); }), scraped = go ([] { return onTape (scrape()); }), buzz = go ([] { return fromFile ("buzzer_wav"); }), rod = go ([] { return fromFile ("steel_rod_wav"); });
    return { { "Rhythm loop", spliced, rhythm.get() }, { "Bass loop, plucked string", spliced, bass.get() }, { "Tune loop, lampshade", spliced, tunes.get() }, { "Bubbles loop, oscillator", spliced, bubble.get() },
             { "Wind loop", "Noise through three moving filters", wind.get() },
             { "Lampshade, struck", one, shade.get() }, { "String, plucked", one, string.get() }, { "Bottle, blown", one, onTape (bottle()) },
             { "Lampshade, backwards", "The struck lampshade turned over", backwards (lampshade()) }, { "Cloud, four oscillators", "D, A, C and F, each a pair slightly apart, faded up and down", clouds.get() },
             { "Swoop", "An oscillator swept up and down with a deepening wobble", onTape (swoop()) },
             { "Key scrape, wound string", "One stroke along a bass string. Slow it by an octave or so. Calculated: record a real one if you can", scraped.get() },
             { "Buzzer, electric", "A door buzzer, 135 times a second. Calculated, not recorded from a real one", buzz.get() },
             { "Steel rod, bowed", "Harsh and a little uneven. Its pitch is D. Calculated, not recorded from a real one", rod.get() } };
}

Kit make (int piece, const BenchSettings& like)
{
    Kit k; k.piece = juce::jlimit (0, (int) pieces - 1, piece); k.shelf = makeTapes (like);
    if (k.piece == loops) k.reels = { k.shelf[1], k.shelf[2], k.shelf[3] };
    else if (k.piece == nightWind) k.reels = { k.shelf[4] };
    else if (k.piece == multitrack)
    {
        constexpr double whole = 72; const auto add = [&] (const char* name, const Strip& s) { k.tracks.push_back ({ name, {}, s }); };
        // Eight beats each of rhythm, then bass; the tune from beat 16 to 48; a thinner end.
        add ("Thumps", splice (thump(), repeated (thumps, 8, { 0, 1, 2, 3, 4, 5, 6 }), whole, like));
        add ("Ticks", splice (tick(), repeated (ticks, 8, { 1, 2, 3, 4, 5, 6, 7 }), whole, like));
        add ("Bass", splice (pluckedString(), repeated (bassLine, 8, { 1, 2, 3, 4, 5, 6, 7 }), whole, like));
        auto melody = repeated (tune, 16, { 1, 2 }); melody.push_back ({ 64, 0, 7 }); add ("Tune", splice (lampshade(), melody, whole, like));
        add ("Bubbles", splice (pip(), repeated (bubbles, 12, { 2, 3, 4 }), whole, like));
        add ("Answer", splice (bottle(), { { 32, 0, 3 }, { 35, 3, 1 }, { 36, -2, 4 }, { 40, 7, 3 }, { 43, 5, 1 }, { 44, 2, 4 }, { 48, 0, 4 }, { 52, -2, 4 }, { 56, 0, 6 } }, whole, like));
        const auto c = onTape (cloud()); const auto place = [&] (const Strip& s, std::initializer_list<double> beats)
        {
            Strip all; for (double b : beats) { const auto gap = inches (b * beat) - all.length(); if (gap > 0) all = Strip::join (all, Strip::blank ((double) gap / density).piece (0, gap)); all = Strip::join (all, s); }
            return all;
        };
        add ("Clouds", place (c, { 14, 30, 46, 60 }));
        const auto back = backwards (lampshade()); const double run = back.lengthInches() / beat;
        add ("Swoops", place (back, { 16 - run, 32 - run, 48 - run, 64 - run }));
    }
    else if (k.piece == timeTunnel)
    {
        std::vector<Audio> notes; float hi = 1e-9f; int which = 0;
        for (auto& n : tunnelChord) { notes.push_back (tunnel (n, which++)); for (float v : notes.back()) hi = std::max (hi, std::abs (v)); }
        for (size_t i = 0; i < notes.size(); ++i)
        {
            for (auto& v : notes[i]) v *= 0.6f / hi;       // all alike, to keep the balance between them
            k.tracks.push_back ({ tunnelChord[i].name, {}, Strip::join (Strip::blank (7.5), onTape (notes[i])) });          // leader, for the machine to get up to speed
        }
    }
    else if (k.piece == takeOff) { k.shelf = realTapes(); k.tracks = takeOffLayers (k.shelf); }
    else if (k.piece == dalekComputer) k.tracks = computerTracks (k.shelf);
    else if (k.piece == krotons) k.reels = krotonReels (k.shelf);
    return k;
}

void lay (Studio& s, const Kit& k)
{
    s.reset(); s.spacing = 12;
    for (auto& t : k.shelf) s.putOnShelf (t.strip, t.name, t.notes);
    for (size_t i = 0; i < k.reels.size(); ++i) s.lace (s.decks[i], k.reels[i].strip, k.reels[i].name);
    for (size_t i = 0; i < k.tracks.size(); ++i) s.lace (s.eight.track[i], k.tracks[i].strip, k.tracks[i].name);
    auto& c = s.desk; auto& b = s.bench; auto& t = s.treat; juce::String why;
    const auto down = [] (float db) { return ConsoleControls::unity + db / 60; };
    if (k.piece == loops) { s.decks[0].level = 0.6f; s.decks[1].level = 0.5f; s.decks[2].level = 0.3f; }
    else if (k.piece == multitrack)
    {
        s.normalPlugging();
        const float fader[] = { 0, -9, -3, -4, -14, -10, -9, -11 }, echo[] = { 0, 1, 0, 3, 4, 4, 3, 4 };
        for (size_t i = 0; i < 8; ++i) { c.fader[i] = down (fader[i]); c.echo[i] = echo[i]; c.chain[i] = i == 4 ? 1.0f : 0.0f; }
        c.drumTime = 0.25f; c.main = down (-4);
    }
    else if (k.piece == timeTunnel)
    {
        s.normalPlugging(); c.plateTime = 3;
        for (size_t i = 0; i < k.tracks.size(); ++i) { c.fader[i] = down (-3); c.echo[i] = 3; }
    }
    else if (k.piece == takeOff)
    {
        s.normalPlugging(); for (size_t i = 0; i < k.tracks.size(); ++i) c.fader[i] = down (0);
    }
    else if (k.piece == dalekComputer)
    {
        // Echo from machine 2 comes three fifths of a second later, and again, and again. Only machine 1 is heard.
        s.spacing = 7.5f; s.setLaced (true, why); s.decks[0].source = (int) EightTrack::jack (0); s.decks[1].echo = 0.375f; s.decks[1].level = 0; s.decks[2].level = 0; c.source[0] = (float) (int) EightTrack::jack (0); c.fader[0] = 0;
        c.source[8] = (float) (int) Source::machine1; c.fader[8] = down (0);
    }
    else if (k.piece == krotons)
    {
        const auto cord = [&] (int socket, Source x) { t.cord[(size_t) socket] = (float) (int) x; };
        cord (intoMixer, Source::machine1); cord (intoMixer + 1, Source::machine2); t.mix[0] = 1; t.mix[1] = 0.45f; cord (intoFilter2, Source::machine3); t.high[1] = 1;
        // Three beats in a turn, with the swelling loop between them.
        cord (intoPalace, Source::mixer); cord (intoPalace + 2, Source::filter2); cord (intoPalace + 3, Source::gunfire); cord (intoPalace + 5, Source::mixer); cord (intoPalace + 7, Source::filter2); cord (intoPalace + 8, Source::gunfire);
        cord (intoPalace + 10, Source::mixer); cord (intoPalace + 12, Source::filter2); cord (intoPalace + 13, Source::gunfire);
        t.speed = (float) (std::log (1.205 / 0.02) / std::log (1000.0)); t.gap = 0.1f; t.vane = 1;
        cord (intoFilter1, Source::palace); t.high[0] = 3; t.low[0] = 5; cord (intoResponse, Source::filter1); t.responsePitch = (float) (std::log (1300.0 / 60) / std::log (200.0)); t.responseGain = 6;
        c.source[8] = (float) (int) Source::response; c.fader[8] = down (-3); c.echo[8] = 3; c.source[9] = (float) (int) Source::response; c.fader[9] = down (-9); c.echo[9] = 5; c.chain[9] = 1; c.drumTime = 0.28f; c.plateTime = 2;
    }
    else if (k.piece == tapeEcho)
    {
        s.setLaced (true, why); s.decks[0].source = (int) Source::keying;
        s.decks[0].echo = 0.2f; s.decks[1].echo = 0.3f; s.decks[2].echo = 0.35f;
        for (auto& d : b.decay) d = 1; b.keyLevel = 0.7f;
    }
    else if (k.piece == platedKeys)
    {
        s.normalPlugging(); s.tune (Studio::pythagorean); for (auto& a : b.attack) a = 2; for (auto& d : b.decay) d = 8;
        c.echo[13] = 4; c.plateTime = 4; b.keyLevel = 0.45f;
    }
    else if (k.piece == nightWind)
    {
        s.normalPlugging(); c.main = 0;
        t.cord[intoBands] = (float) (int) Source::noise; t.narrow = 1; const float band[] = { 0, 0.3f, 0.9f, 0.5f, 0.7f, 0.2f, 0.1f, 0 }; for (size_t i = 0; i < 8; ++i) t.band[i] = band[i];
        b.noiseLevel = 1; c.source[16] = (float) (int) Source::bands; c.echo[16] = 5;
        b.wobDial = (float) (std::log (146.8 / 20) / std::log (1000.0)); b.wobRate = 1; b.wobDepth = 1; b.wobLevel = 0.3f; c.fader[15] = down (-19); c.echo[15] = 5; c.chain[15] = 1;
        s.decks[0].semitones = -12; c.fader[8] = down (-6); c.echo[8] = 4; c.drumTime = 0.4f;
        s.settle(); b.noiseOn = 1; b.wobOn = 1;            // only when the faders are down
    }
    else
    {
        s.normalPlugging(); c.main = 0;
        const int semis[] = { -24, -17, -12, -9, -5, -2, 0, 3, 7, 10, 12, 15 }; for (size_t i = 0; i < 12; ++i) { b.oscillator[i].tune (d4 * std::pow (2.0, semis[i] / 12.0)); b.oscillator[i].level = i < 6 ? 0.7f : 0.45f; }
        c.source[14] = (float) (int) Source::palace; c.echo[14] = 4; c.fader[14] = down (-3);
        s.settle(); for (int i = 0; i < 16; ++i) t.cord[(size_t) (intoPalace + i)] = (float) ((int) Source::oscillator1 + (i < 12 ? i : 22 - i));
    }
    s.settle(); s.changedSinceSave = false;
}
}
