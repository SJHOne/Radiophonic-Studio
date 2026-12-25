// The starter tapes and pieces. Usage: starter_tests [group [folder]]. With a folder, it writes what is heard there.
#include "Starters.h"
#include <iostream>
using namespace tape;
using Audio = std::vector<float>;
constexpr double sr = 48000;
static int failures = 0;
static juce::File folder;
static void check (bool ok, const juce::String& what, double got = 0) { std::cout << (ok ? "ok    " : "FAIL  ") << what << "  (" << got << ")\n"; if (! ok) ++failures; }

static void write (const juce::String& name, const Audio& x)
{
    if (folder == juce::File()) return;
    folder.createDirectory(); const auto f = folder.getChildFile (name + ".wav"); f.deleteFile();
    std::unique_ptr<juce::OutputStream> out = f.createOutputStream(); juce::WavAudioFormat wav; const float* p[] = { x.data() };
    const auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (24));
    if (w != nullptr) w->writeFromFloatArrays (p, 1, (int) x.size());
}
static float peak (const Audio& x) { float p = 0; for (float v : x) p = std::max (p, std::abs (v)); return p; }
static double rms (const Audio& x, double from, double to)
{
    const auto a = (size_t) (from * sr), b = std::min (x.size(), (size_t) (to * sr)); double s = 0; for (auto i = a; i < b; ++i) s += (double) x[i] * x[i];
    return std::sqrt (s / (double) std::max<size_t> (1, b - a));
}
static double levelAt (const Audio& x, double hz, double from, double seconds)
{
    const auto a = (size_t) (from * sr), n = std::min ((size_t) (seconds * sr), x.size() - a); double c = 0, s = 0;
    for (size_t i = 0; i < n; ++i) { const double w = 2 * pi * hz * (double) i / sr, v = x[a + i] * (0.5 - 0.5 * std::cos (2 * pi * (double) i / (double) n)); c += v * std::cos (w); s += v * std::sin (w); }
    return 4 * std::sqrt (c * c + s * s) / (double) n;
}
/** Is this pitch louder than a quarter-tone either side? */
static bool sings (const Audio& x, double hz, double from, double seconds) { const double l = levelAt (x, hz, from, seconds); return l > 0.004 && l > 2 * levelAt (x, hz * 1.03, from, seconds) && l > 2 * levelAt (x, hz / 1.03, from, seconds); }
constexpr double d4 = 293.665;
static double semis (double n) { return d4 * std::pow (2.0, n / 12); }

struct Room
{
    Studio s; Audio heard; int blocks = 0;
    explicit Room (int piece)
    {
        s.prepare (sr); run (0.05); const auto t = juce::Time::getMillisecondCounterHiRes(); const auto kit = starters::make (piece, s.soundSettings()); const double took = juce::Time::getMillisecondCounterHiRes() - t;
        check (took < 8000, "made in good time, ms", took); starters::lay (s, kit); run (0.3);
        check (peak (heard) < 0.01f, "silent until something is pressed", peak (heard)); check (s.shelf.size() == 11 && ! s.changedSinceSave, "starter tapes on the shelf, and nothing to save yet", (double) s.shelf.size()); heard.clear();
    }
    void run (double seconds)
    {
        Audio l (480), r (480); float* op[] = { l.data(), r.data() };
        for (int i = 0; i < (int) (seconds * 100 + 0.5); ++i) { s.process (nullptr, 0, op, 2, 480); heard.insert (heard.end(), l.begin(), l.end()); if (++blocks % 3 == 0) s.tick(); }
    }
    void finish (const juce::String& name)
    {
        write (name, heard); check (peak (heard) < 0.9f, "with room to spare", peak (heard)); check (peak (heard) > 0.1f, "and loud enough", peak (heard));
    }
};

static void tapes()
{
    Studio s; const auto all = starters::makeTapes (s.soundSettings()); check (all.size() == 11, "eleven tapes", (double) all.size());
    for (auto& t : all)
    {
        const auto x = toAudio (t.strip, sr, 15); auto y = x; if (t.strip.isLoop()) y.insert (y.end(), x.begin(), x.end());
        write ("tape - " + t.name, y); float jump = 0; for (size_t i = 1; i < y.size(); ++i) jump = std::max (jump, std::abs (y[i] - y[i - 1]));
        check (peak (x) > 0.2f && peak (x) < 0.8f, t.name + ": level", peak (x)); if (! t.name.startsWith ("Rhythm")) check (jump < 0.3f, "   no clicks", jump);
    }
    const auto len = [&] (int i) { return all[(size_t) i].strip.length(); };
    check (len (0) == inches (60) && len (1) == inches (60) && len (2) == inches (120) && len (3) == inches (90), "loops are whole numbers of beats");
    const auto x = toAudio (all[2].strip, sr, 15); check (sings (x, d4, 0.1, 0.6) && sings (x, semis (10), 2.1, 0.8) && sings (x, semis (12), 5.55, 0.4), "the tune is in tune");
    const auto b = toAudio (all[1].strip, sr, 15); check (sings (b, d4 / 4, 0.1, 0.6) && sings (b, d4 / 2 * std::pow (2.0, -14 / 12.0), 2.1, 0.6), "so is the bass");
}
static void loops()
{
    Room r (starters::loops); for (auto& d : r.s.decks) d.transport = (int) Transport::play;
    r.run (24); r.finish ("1 three loops"); check (rms (r.heard, 16, 24) > 0.5 * rms (r.heard, 0, 8), "they go round and round", rms (r.heard, 16, 24));
}
static void eight()
{
    Room r (starters::multitrack); r.s.moveEight (Transport::play); r.run (40); r.finish ("2 eight-track piece");
    for (int i = 0; i < 40; i += 4) std::cout << "   " << i << " s: " << juce::Decibels::gainToDecibels (rms (r.heard, i, i + 4)) << " dB\n";
    check (sings (r.heard, d4, 8.2, 0.6), "the tune comes in at beat 16"); check (rms (r.heard, 38, 40) < 0.02, "and it dies away", rms (r.heard, 38, 40));
}
static void tapeEcho()
{
    Room r (starters::tapeEcho); juce::String why; check (r.s.setRecord (0, true, why), "ready to record " + why); r.s.decks[0].transport = (int) Transport::play; r.run (0.6);
    for (int n : { 62, 69, 74 }) { r.s.playKey (n, true); r.run (0.12); r.s.playKey (n, false); r.run (0.2); }
    r.run (9); r.finish ("3 echo on one tape"); const double t = 1.56; check (rms (r.heard, t + 1, t + 2) > 0.004, "echoes follow", rms (r.heard, t + 1, t + 2)); check (rms (r.heard, 9, 10) < rms (r.heard, t + 1, t + 2) * 0.6, "and fade", rms (r.heard, 9, 10));
}
static void keys()
{
    Room r (starters::platedKeys); for (int n : { 50, 57, 62, 65, 69 }) { r.s.playKey (n, true); r.run (0.7); r.s.playKey (n, false); }
    r.run (6); r.finish ("4 keys through the plate"); check (r.s.tuning() == Studio::pythagorean, "pure fifths");
}
static void slow (int piece, const juce::String& name, bool tape)
{
    Room r (piece); for (int i = 0; i <= 50; ++i) { r.s.desk.main = ConsoleControls::unity * (float) i / 50; r.run (0.08); }
    r.run (6); if (tape) r.s.decks[0].transport = (int) Transport::play; r.run (10); r.finish (name); check (rms (r.heard, 14, 20) > 0.02, "it goes on", rms (r.heard, 14, 20));
}
static void wind() { slow (starters::nightWind, "5 night wind", true); }
static void palace() { slow (starters::palaceChord, "6 chord round the Crystal Palace", false); }

static void tunnel()
{
    Room r (starters::timeTunnel); check (r.s.eight.track[0].name == "E" && r.s.eight.track[5].name == "B above" && ! r.s.eight.track[7].strip.usedLength(), "seven notes on seven tracks");
    r.s.moveEight (Transport::play); r.run (15); r.finish ("7 time tunnel"); auto& x = r.heard;
    for (int i = 0; i < 14; ++i) std::cout << "   " << i << " s: " << juce::Decibels::gainToDecibels (rms (x, i, i + 1)) << " dB\n";
    check (rms (x, 0.5, 1) < 0.35 * rms (x, 3, 10), "it fades up"); check (rms (x, 10.5, 11) > 0.4 * rms (x, 3, 10), "holds for eleven seconds"); check (rms (x, 14, 15) < 0.03 * rms (x, 3, 10), "and is gone", rms (x, 14, 15));
    // The wobble moves sound out of a partial into the gaps beside it, so listen to bands.
    const auto band = [&] (double from, double to) { double s = 0; for (double f = from; f < to; f += 2) { const double l = levelAt (x, f, 3, 1); s += l * l; } return s; };
    check (band (650, 690) > 4 * band (700, 740), "the E stands out", band (650, 690) / band (700, 740)); const double low = band (100, 400), mid = band (400, 1200), high = band (2000, 5000); check (mid > 0.3 * low && high < 0.2 * mid, "dark, but not only deep", high / mid);
}

int main (int argc, char** argv)
{
    if (argc > 2) folder = juce::File (juce::String (argv[2]));
    const std::pair<std::string, void (*)()> groups[] = { { "tapes", tapes }, { "loops", loops }, { "eight", eight }, { "echo", tapeEcho }, { "keys", keys }, { "wind", wind }, { "palace", palace }, { "tunnel", tunnel } };
    for (auto& [name, run] : groups) if (argc < 2 || name == argv[1]) { std::cout << "-- " << name << "\n"; run(); }
    std::cout << failures << " failure(s)\n"; return failures != 0;
}
