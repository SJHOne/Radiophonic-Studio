// Two tunes for the web page, made on the Studio's own eight-track and console from its starter sounds. Written for this. Usage: web_tunes folder [jingle|tide]
#include "../studio/Starters.cpp"
#include <iostream>
using namespace starters;

struct Track { const char* name; Strip strip; float db; int echo, chain; };
static std::vector<Note> join (std::initializer_list<std::vector<Note>> all) { std::vector<Note> x; for (auto& a : all) x.insert (x.end(), a.begin(), a.end()); return x; }
static std::vector<Note> later (std::vector<Note> x, double beats, double up = 0) { for (auto& n : x) { n.at += beats; n.semitones += up; } return x; }
/** tempo: the length of a beat, where 1 is 120 a minute. swing: how late the second half of each beat comes. Every note is cut off a little before the next. */
static std::vector<Note> timed (std::vector<Note> x, double tempo, double swing)
{
    const auto when = [&] (double t) { const double whole = std::floor (t + 1e-6), part = t - whole; return tempo * (whole + (part < .5 ? part / .5 * (.5 + swing) : .5 + swing + (part - .5) / .5 * (.5 - swing))); };
    for (auto& n : x) { const double end = when (n.at + n.beats); n.at = when (n.at); n.beats = end - n.at; } std::sort (x.begin(), x.end(), [] (auto& a, auto& b) { return a.at < b.at; }); return x;
}

static void play (const juce::File& to, const std::vector<Track>& tracks, double seconds, float mainDb, std::function<void (Studio&)> set, std::function<float (double)> hand)
{
    Studio s; s.prepare (sr); s.reset(); for (size_t i = 0; i < tracks.size(); ++i) s.lace (s.eight.track[i], tracks[i].strip, tracks[i].name); s.normalPlugging(); auto& c = s.desk; const auto down = [] (float db) { return ConsoleControls::unity + db / 60; };
    for (size_t i = 0; i < tracks.size(); ++i) { c.fader[i] = down (tracks[i].db); c.echo[i] = (float) tracks[i].echo; c.chain[i] = (float) tracks[i].chain; } set (s); c.main = down (mainDb); s.settle();
    Audio l (480), r (480), all; float* op[] = { l.data(), r.data() }; const auto run = [&] (double t, bool keep) { for (int i = 0; i < (int) (t * 100 + .5); ++i) { if (keep) c.main = down (mainDb) * hand (i * .01); s.process (nullptr, 0, op, 2, 480); if (keep) all.insert (all.end(), l.begin(), l.end()); if (i % 3 == 0) s.tick(); } };
    run (.4, false); s.moveEight (Transport::play); run (seconds, true);
    to.deleteFile(); std::unique_ptr<juce::OutputStream> out = to.createOutputStream(); juce::WavAudioFormat wav; const float* p[] = { all.data() }; if (auto w = wav.createWriterFor (out, juce::AudioFormatWriterOptions{}.withSampleRate (sr).withNumChannels (1).withBitsPerSample (24))) w->writeFromFloatArrays (p, 1, (int) all.size());
    float hi = 0; for (float v : all) hi = std::max (hi, std::abs (v)); std::cout << to.getFileName() << "  " << seconds << " s, peak " << hi << "\n";
    for (double t = 0; t + 2 <= seconds; t += 2) { double e = 0; for (auto i = (size_t) (t * sr); i < (size_t) ((t + 2) * sr); ++i) e += (double) all[i] * all[i]; std::cout << (int) std::lround (10 * std::log10 (e / (2 * sr) + 1e-12)) << " "; } std::cout << "dB\n";
}

/** Bright and brisk: something for a schools programme at nine in the morning. D major, 150 a minute, swung. A pip is an octave above the other sounds, and the string an octave below. */
static void jingle (const juce::File& dir)
{
    const BenchSettings like; const double tempo = .8, swing = .1; const auto cut = [&] (const Audio& a, const std::vector<Note>& n) { return splice (a, timed (n, tempo, swing), 76 * tempo, like); };
    const std::vector<Note> a { { 0, 0, .5 }, { .5, 4, .5 }, { 1, 7, 1 }, { 2, 7, .5 }, { 2.5, 9, .5 }, { 3, 7, 1 }, { 4, 4, 1 }, { 5, 0, .5 }, { 5.5, 2, .5 }, { 6, 4, 2 }, { 8, 5, .5 }, { 8.5, 9, .5 }, { 9, 12, 1 }, { 10, 9, .5 }, { 10.5, 5, .5 }, { 11, 9, 1 } },
        open { { 12, 7, 1 }, { 13, 5, .5 }, { 13.5, 4, .5 }, { 14, 2, 2 } }, close { { 12, 12, 1 }, { 13, 7, .5 }, { 13.5, 4, .5 }, { 14, 0, 2 } };
    auto a2 = a; a2.resize (13); a2.insert (a2.end(), { { 10, 11, .5 }, { 10.5, 9, .5 }, { 11, 7, 1 } });
    const std::vector<Note> b { { 0, 9, 1 }, { 1, 12, 1 }, { 2, 16, 1 }, { 3, 12, 1 }, { 4, 14, 1.5 }, { 5.5, 9, .5 }, { 6, 5, 2 }, { 8, 7, 1 }, { 9, 11, 1 }, { 10, 14, 1 }, { 11, 17, 1 }, { 12, 16, 1.5 }, { 13.5, 14, .5 }, { 14, 12, 2 } };
    // Each bar's chord: two bass notes for the string, and two notes above for the oscillator.
    struct Chord { double low, fifth, one, two; }; const Chord D { -12, -5, -8, -5 }, G { -7, -12, -7, -3 }, A { -5, -10, -10, -1 }, Bm { -3, -8, -8, -3 }, Em { -10, -3, -7, -3 };
    const Chord first[] { D, D, G, A }, second[] { D, D, G, D }, middle[] { Bm, Em, A, D }; std::vector<Note> bass, one, two, thumped, ticked; int bar = 0;
    const auto add = [&] (const Chord& c, bool last = false) { const double t = 4 * bar++; bass.push_back ({ t, c.low, 1 }); if (last) { one.push_back ({ t, c.one, 1 }); two.push_back ({ t, c.two, 1 }); thumped.push_back ({ t, 0, 1 }); return; } bass.push_back ({ t + 2, c.fifth, 1 }); for (double q : { 1., 3. }) { one.push_back ({ t + q, c.one, .5 }); two.push_back ({ t + q, c.two, .5 }); } thumped.push_back ({ t, 0, 1 }); thumped.push_back ({ t + 2, 3, 1 }); for (double q : { .5, 1., 2.5, 3. }) ticked.push_back ({ t + q, q == 1 || q == 3 ? 0. : 7., .5 }); };
    add (D); add (D); for (auto* part : { first, second, middle, second }) for (int i = 0; i < 4; ++i) add (part[i]); add (D, true);
    const auto A1 = join ({ a, open }), A2 = join ({ a2, close }); const std::vector<Note> run { { 0, 0, .5 }, { .5, 4, .5 }, { 1, 7, .5 }, { 1.5, 12, .5 } };
    // The lampshade has the tune, the bottle takes the middle, and the oscillator doubles the end and fills the gaps.
    const auto shade = join ({ later (A1, 8), later (A2, 24), later (A2, 56), { { 72, 12, 4 } } }), blown = join ({ { { 24, 4, 4 }, { 28, 7, 4 }, { 32, 9, 4 }, { 36, 7, 1.8 }, { 38, 4, 1.8 } }, later (b, 40), { { 56, 7, 4 }, { 60, 4, 4 }, { 64, 5, 4 }, { 68, 7, 1.8 }, { 70, 4, 1.8 } } });
    const auto pips = join ({ later (run, 4), later (run, 14, 0), later (run, 22, -3), later (run, 38), later (run, 46, 5), later (run, 54), later (A2, 56), { { 72, 0, .5 }, { 72.5, 7, .5 }, { 73, 12, 1 } } });
    const std::vector<Track> t { { "Thumps", cut (thump(), thumped), -3, 0, 0 }, { "Ticks", cut (tick(), ticked), -12, 1, 0 }, { "Bass", cut (pluckedString(), bass), -3, 0, 0 }, { "Chords, low", cut (pip(), one), -15, 2, 0 }, { "Chords, high", cut (pip(), two), -15, 2, 0 }, { "Lampshade", cut (lampshade(), shade), -3, 2, 0 }, { "Bottle", cut (bottle(), blown), -5, 3, 0 }, { "Pips", cut (pip(), pips), -15, 3, 1 } };
    play (dir.getChildFile ("jingle.wav"), t, 34, -3, [] (Studio& s) { s.desk.plateTime = 1.6f; s.desk.drumTime = .2f; }, [] (double) { return 1.f; });
}

/** Slow and empty: wind, clouds of oscillators on changing chords, a bell, and something signalling a long way off. D minor, more or less. */
static void tide (const juce::File& dir)
{
    const BenchSettings like; constexpr double whole = 80; const auto cut = [&] (const Audio& a, const std::vector<Note>& n) { return splice (a, n, whole, like); }; const auto shade = lampshade(); Audio turned (shade.rbegin(), shade.rend()); turned = level (turned, .5f); for (size_t i = 0; i < 480; ++i) turned[i] *= (float) i / 480;
    Strip air; { const auto once = onTape (wind()).piece (inches (1), inches (179)); while (air.length() < inches (whole * beat)) air = Strip::join (air, once); }
    // Each of these swells into the beat given, being a strike turned over.
    std::vector<Note> into; for (auto [at, up] : { std::pair (8., 0.), { 24., -4. }, { 40., -2. }, { 56., -5. }, { 64., 0. } }) { const double length = 7 / std::pow (2., up / 12); into.push_back ({ std::max (0., at - length), up, std::min (length, at) }); }
    const std::vector<Note> bell { { 8, 0, 4 }, { 12, 7, 4 }, { 16, 3, 4 }, { 20, 5, 4 }, { 24, 8, 6 }, { 30, 3, 6 }, { 36, 8, 4 }, { 40, 10, 4 }, { 44, 5, 4 }, { 48, 1, 8 }, { 56, 7, 4 }, { 60, 3, 4 }, { 64, 0, 14 } };
    std::vector<Note> call; for (auto [at, up] : { std::pair (18., 0.), { 34., 1. }, { 50., -2. }, { 68., 0. } }) for (auto [q, n] : { std::pair (0., 7.), { .5, 7. }, { 1.5, 12. }, { 2., 10. } }) call.push_back ({ at + q, n + up, .5 });
    const std::vector<Track> t { { "Wind", air, -13, 3, 0 }, { "Clouds", cut (cloud(), { { 1, -12, 23 }, { 39, -14, 24 } }), -5, 4, 0 }, { "Clouds, between", cut (cloud(), { { 20, -16, 24 }, { 55, -12, 23 } }), -5, 4, 0 }, { "Lampshade", cut (shade, bell), -3, 5, 0 }, { "Lampshade, backwards", cut (turned, into), -10, 5, 0 },
        { "Signals", cut (pip(), call), -20, 6, 1 }, { "Swoop", cut (swoop(), { { 28, -19, 22 } }), -23, 6, 0 }, { "Thump", cut (thump(), { { 8, -7, 2 }, { 24, -7, 2 }, { 40, -7, 2 }, { 56, -7, 2 }, { 64, -7, 2 } }), -3, 3, 0 } };
    play (dir.getChildFile ("tide.wav"), t, 45, 0, [] (Studio& s) { s.desk.plateTime = 5; s.desk.drumTime = .45f; }, [] (double x) { return (float) (std::min (1., .5 + x / 6) * (x < 36 ? 1 : std::max (0., 1 - (x - 36) / 18))); });
}

int main (int argc, char** argv)
{
    if (argc < 2) return 2; const juce::File dir (juce::File::getCurrentWorkingDirectory().getChildFile (argv[1])); dir.createDirectory(); const std::string only = argc > 2 ? argv[2] : ""; if (only != "tide") jingle (dir); if (only != "jingle") tide (dir); return 0;
}
