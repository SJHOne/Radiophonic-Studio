#pragma once
#include "Compressor.h"
#include "Scan.h"
#include "Tone.h"
#include "Wobble.h"
#include <vector>

namespace bfo
{
enum class Source { off, external, internal };
enum class Keys { off, play, tune };        // tune: a key turns the dial, but the tone does not stop

struct Params
{
    double dial = 1000, increment = 0;
    Source source = Source::off;
    double rate = 4, deviation = 0;         // cycles a second, either way
    Shape shape = Shape::sawUp;
    bool follow = false, restartWithKey = false;
    bool scan = false; ScanMode scanMode = ScanMode::thereAndBack; double scanTo = highest, scanSeconds = 4;
    double compressorSpeed = 0, compressorVoltage = 1;
    Keys keys = Keys::off;
    double glide = 0, gate = 0.005;         // seconds
    bool stop = false, reference = false, hum = false;
    double level = 0.8, attenuator = 0.1;   // gains
};

class Engine
{
public:
    void prepare (double rate)
    {
        sr = rate; quick = towards (0.005, sr); averaging = towards (0.02, sr); needle = towards (0.1, sr);
        held.reserve (128); reset();
    }

    void reset()
    {
        held.clear(); bend = 0; tone = {}; wobble.restart(); scan.restart(); compressor.reset();
        gate = 0; meter = 0; noise = 0x1022; mains = 0; note = -1; fresh = true; gliding = false;
    }

    /** So that the same place in a song always sounds the same. */
    void restart() { tone.phase = 0; wobble.restart(); scan.restart(); }

    void noteOn (int n, const Params& p)
    {
        noteGone (n); if (held.size() < 128) held.push_back (n);
        take (n, p);
        if (p.restartWithKey) { wobble.restart(); scan.restart(); }
    }
    void noteOff (int n, const Params& p)
    {
        const bool sounding = ! held.empty() && held.back() == n;
        noteGone (n);
        if (sounding && ! held.empty()) take (held.back(), p);
    }
    void allNotesOff() { held.clear(); }
    void pitchBend (double semitones) { bend = semitones; }

    /** One sample. `external` and `control` are the Ext. Mod. and Compressor sockets. */
    double next (const Params& p, double external, double control)
    {
        // Where the dial stands.
        // Whichever moved last has the dial: a key, or a hand.
        if (p.keys == Keys::tune && ! fresh && p.dial != handAt) { note = -1; gliding = false; }
        handAt = p.dial;
        const bool played = p.keys != Keys::off && note >= 0;
        const double wanted = played ? keyDial (note + bend) : toDial (p.dial);
        if (fresh) { dial = wanted; level = p.level; attenuator = p.attenuator; increment = p.increment; deviation = p.deviation; far = toDial (p.scanTo); }
        if (gliding && played)
        {
            travelled = std::min (1.0, travelled + 1 / (std::max (1e-4, p.glide) * sr));
            const double eased = travelled * travelled * (3 - 2 * travelled);       // a hand speeds up, then slows down
            dial = from + eased * (wanted - from);
            if (travelled >= 1) gliding = false;
        }
        else { gliding = false; settle (dial, wanted); }

        settle (increment, p.increment); settle (deviation, p.deviation); settle (far, toDial (p.scanTo));
        const double turned = scan.next (p.scan, p.scanMode, p.scanSeconds, sr);
        double hz = fromDial (dial + turned * (far - dial));

        const double inside = wobble.next (p.shape, p.rate, sr);
        if (p.reference) hz = 1000;
        else
        {
            const double w = p.source == Source::internal ? inside : p.source == Source::external ? std::clamp (external, -1.0, 1.0) : 0.0;
            // The original swings by the same number of cycles whatever the note. Following it, the marking is true at 1000 c/s.
            hz += w * deviation * (p.follow ? hz / 1000 : 1.0) + increment;
        }
        hz = std::clamp (hz, -0.47 * sr, 0.47 * sr);
        frequency = hz;

        const bool open = ! p.stop && (p.keys != Keys::play || ! held.empty());
        const double step = 1 / (std::max (0.001, p.gate) * sr);
        gate = fresh && p.keys != Keys::play ? (open ? 1.0 : 0.0) : std::clamp (gate + (open ? step : -step), 0.0, 1.0);
        fresh = false;

        double y = tone.next (hz, sr) * gate * gate * (3 - 2 * gate);
        y *= compressor.next (control, p.compressorVoltage, p.compressorSpeed, sr, averaging);
        settle (level, p.level); settle (attenuator, p.attenuator);
        y *= level;
        if (p.hum) y += humAndNoise();
        meter += needle * (std::abs (y) * 1.5708 - meter);          // reads the peak of a sine from its average
        return y * attenuator;
    }

    double shownFrequency() const { return frequency; }
    double shownDial() const { return dial; }
    double shownMeter() const { return meter; }
    double shownReduction() const { return compressor.reduction; }
    bool silent() const { return gate <= 0; }

private:
    static double keyDial (double n) { return toDial (440 * std::pow (2.0, (n - 69) / 12)); }
    void noteGone (int n) { held.erase (std::remove (held.begin(), held.end(), n), held.end()); }
    void take (int n, const Params& p)
    {
        const bool first = note < 0;
        note = n;
        if (p.glide > 0.0005 && ! first) { from = dial; travelled = 0; gliding = true; }
        else { gliding = false; if (p.keys != Keys::off) dial = keyDial (n + bend); }
    }
    void settle (double& x, double target) const { x += quick * (target - x); if (std::abs (target - x) < 1e-9) x = target; }

    /** 70 dB below full output (p. 54). How it divides between hum and hiss is a guess. */
    double humAndNoise()
    {
        noise ^= noise << 13; noise ^= noise >> 17; noise ^= noise << 5;
        mains += 50 / sr; mains -= std::floor (mains);
        return 2.2e-4 * std::sin (2 * pi * mains) + 2.8e-4 * ((double) noise / 2147483648.0 - 1);
    }

    double sr = 48000, quick = 1, averaging = 1, needle = 1;
    Tone tone; Wobble wobble; Scan scan; Compressor compressor;
    std::vector<int> held;
    int note = -1;
    bool fresh = true, gliding = false;
    double bend = 0, handAt = 0, dial = 0, from = 0, travelled = 0, far = 1, increment = 0, deviation = 0, level = 0, attenuator = 0;
    double gate = 0, meter = 0, frequency = 0, mains = 0;
    uint32_t noise = 0x1022;
};
}
