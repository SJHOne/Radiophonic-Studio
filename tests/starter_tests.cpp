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
        static const bool shared = juce::SystemStats::getEnvironmentVariable ("CI", {}).isNotEmpty();      // GitHub's machines are small and busy, and nobody is waiting there
        check (took < (shared ? 120000 : 8000), "made in good time, ms", took); starters::lay (s, kit); run (0.3);
        check (peak (heard) < 0.01f, "silent until something is pressed", peak (heard)); check (s.shelf.size() == (piece == starters::takeOff ? 14u : 14u) && ! s.changedSinceSave, "starter tapes on the shelf, and nothing to save yet", (double) s.shelf.size()); heard.clear();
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
    Studio s; const auto all = starters::makeTapes (s.soundSettings()); check (all.size() == 14, "fourteen tapes", (double) all.size());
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

static void takingOff()
{
    Room r (starters::takeOff); check (r.s.eight.track[1].name == "Groans" && r.s.eight.track[6].name == "Whistle", "seven layers");
    r.s.moveEight (Transport::play); r.run (87); r.finish ("8 TARDIS take-off"); auto& x = r.heard; constexpr double lead = 0.5;
    // Six groans, with quieter gaps between them.
    const double groan[] = { 7.5, 9.2, 11.0, 12.8, 14.6, 16.5 }, gap[] = { 8.35, 10.1, 11.9, 13.7, 15.5 }; double least = 1, most = 0;
    Audio thin (x.size()); for (size_t i = 1; i < x.size(); ++i) thin[i] = x[i] - x[i - 1];             // without the hum
    for (double t : groan) least = std::min (least, rms (thin, t + lead - 0.15, t + lead + 0.15)); for (double t : gap) most = std::max (most, rms (thin, t + lead - 0.06, t + lead + 0.06));
    check (peak (Audio (x.begin() + (ptrdiff_t) (0.5 * sr), x.begin() + (ptrdiff_t) (0.7 * sr))) > 1.6f * peak (Audio (x.begin() + (ptrdiff_t) (1.2 * sr), x.begin() + (ptrdiff_t) (2 * sr))), "it starts with a thump");
    check (least > 1.25 * most, "six groans", least / most);
    const auto loudest = [&] (double from, double to, double at) { double l = 0; for (double f = from; f < to; f += 2) l = std::max (l, levelAt (x, f, at + lead, 0.4)); return l; };
    check (loudest (285, 312, 42.3) > 2 * loudest (330, 360, 42.3) && loudest (590, 640, 52.3) > 2 * loudest (670, 720, 52.3), "the note is climbing at 42 and 52 s"); check (rms (x, 85.5, 86.5) < 0.002, "gone at the end", rms (x, 85.5, 86.5));
}

static void computer()
{
    Room r (starters::dalekComputer); juce::String why; check (r.s.laced && r.s.setRecord (0, true, why), "one tape through all three, recording"); r.s.decks[0].transport = (int) Transport::play; r.s.moveEight (Transport::play); r.run (20); r.finish ("9 Dalek computer"); auto& x = r.heard;
    // One loud step in five, and each echo of it three steps later and about 8 dB down.
    constexpr double turn = 1 / 1.0025; const auto step = [&] (double t) { return rms (x, t, t + 0.1); }; double at = 8, most = 0; for (double t = 8; t < 9; t += 0.02) if (const double v = step (t); v > most) { most = v; at = t; }
    const double second = step (at + 0.6), third = step (at + 1.2), fourth = step (at + 1.8 - turn); check (second < 0.5 * most && second > 0.3 * most, "the first echo", second / most); check (third < 0.6 * second && third > 0.05 * most, "the second", third / most); check (fourth < 0.7 * third, "the third", fourth / most);
    check (std::abs (step (at + 5 * turn) / most - 1) < 0.15, "it goes round once a second", step (at + 5 * turn) / most); // Where bursts begin and end: the echo waits for three fifths of a second, and one burst in five begins late.
    std::vector<double> on, off; bool loud = false; for (double t = 3; t < 19; t += 0.002) { const bool now = rms (x, t, t + 0.015) > (loud ? 0.45 : 0.55) * most; if (now != loud) (now ? on : off).push_back (t); loud = now; }
    int late = 0; for (size_t i = 0; i + 1 < on.size() && i < off.size(); ++i) if (off[i] - on[i] < 0.18) ++late; check (on.size() >= 15 && late >= 2 && late <= 4, "one burst in five begins late", late);
    if (off.size() > 5) for (int i = 1; i < 3; ++i) { check (rms (x, off[(size_t) i] + 0.27, off[(size_t) i] + 0.36) < 0.06 * most, "nothing comes before the echo is due", rms (x, off[(size_t) i] + 0.27, off[(size_t) i] + 0.36) / most); }
    // A click is sudden, so it shows in how sharply the sound bends from one sample to the next.
    const auto sharpest = [&] (double from, double to) { double m = 0; for (auto i = (size_t) (from * sr); i < (size_t) (to * sr); ++i) m = std::max (m, (double) std::abs (x[i + 1] - 2 * x[i] + x[i - 1])); return m; };
    double calm = 1, worst = 0; for (double t : on) { const double v = sharpest (t - 0.05, t + 0.05); calm = std::min (calm, v); worst = std::max (worst, v); } check (worst < 1.5 * calm, "every burst begins smoothly", worst / calm);
    check (sings (x, 202.05, at - 0.02, 0.18) || levelAt (x, 202.05, at, 0.15) > 4 * levelAt (x, 168, at, 0.15), "a low buzz");
}
static void krotons()
{
    Room r (starters::krotons); for (auto& d : r.s.decks) d.transport = (int) Transport::play;
    r.run (45); r.finish ("10 the Krotons' ship"); auto& x = r.heard;
    // The beat, from how loud it is every hundredth of a second.
    Audio loud; for (double t = 14; t < 26; t += 0.01) loud.push_back ((float) rms (x, t, t + 0.01)); float mean = 0; for (float v : loud) mean += v / (float) loud.size();
    const auto beats = [&] (double hz) { double c = 0, s = 0; for (size_t i = 0; i < loud.size(); ++i) { const double w = 2 * pi * hz * 0.01 * (double) i; c += (loud[i] - mean) * std::cos (w); s += (loud[i] - mean) * std::sin (w); } return std::sqrt (c * c + s * s) / (mean * (float) loud.size()); };
    check (beats (3.615) > 0.08 && beats (3.615) > 3 * beats (3.1), "three beats in a turn", beats (3.615)); check (rms (x, 27, 33) > 1.2 * rms (x, 19, 25), "it swells", rms (x, 27, 33) / rms (x, 19, 25)); check (rms (x, 40, 44) > 0.02, "and goes on");
}

int main (int argc, char** argv)
{
    if (argc > 2) folder = juce::File (juce::String (argv[2]));
    const std::pair<std::string, void (*)()> groups[] = { { "tapes", tapes }, { "loops", loops }, { "eight", eight }, { "echo", tapeEcho }, { "keys", keys }, { "wind", wind }, { "palace", palace }, { "tunnel", tunnel }, { "takeoff", takingOff }, { "computer", computer }, { "krotons", krotons } };
    for (auto& [name, run] : groups) if (argc < 2 || name == argv[1]) { std::cout << "-- " << name << "\n"; run(); }
    std::cout << failures << " failure(s)\n"; return failures != 0;
}
