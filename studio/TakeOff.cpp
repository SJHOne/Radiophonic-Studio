#include "Session.h"
#include <future>
using namespace tape;

/** The TARDIS taking off, after Brian Hodgson's effect of 1963, made the way a person would make it here. Each
    layer is a session in a studio of its own, with a script for hands. Only controls on the panels are touched, everything is recorded on
    machine 1, and the raw sounds are real recordings, but for the piano strings, which Piano Scrape calculated: see sources/SOURCES.md. The manual gives the same steps. Times, pitches and balance were measured
    from the effect. */
namespace starters
{
namespace
{
using namespace session;

/** Pieces of tape, each to begin at its own time in seconds, joined up with leader between them. */
struct Piece { double at; Strip tape; };
Strip joined (const std::vector<Piece>& pieces)
{
    Strip all; for (auto& p : pieces) { if (const double gap = p.at - all.lengthInches() / 15; gap > 0) all = Strip::join (all, leader (gap)); all = Strip::join (all, p.tape); }
    return all;
}
/** From one time to another, in seconds, cut at a slant. */
Strip cut (const Strip& t, double from, double seconds) { return edits::copy (t, from * 15, juce::jmin (from + seconds, t.lengthInches() / 15) * 15, 45); }

/** The thump, then a big machine getting up to speed: all the bass strings of a piano swept with a coin, with a long tail from the plate; a siren
    turned by hand, two octaves down; and a hum on the Motosacoche, which takes fifteen seconds to reach its speed. */
Strip powerUp (const std::vector<Tape>& shelf)
{
    const auto thump = find (shelf, "Piano strings, swept"); auto siren = std::async (std::launch::async, [&shelf] { return dubbed (find (shelf, "Siren, slow turn"), -24); });
    // The plate goes on ringing long after the thump. Its tail has a tape of its own, without the top, to be held up with a fader as it dies.
    auto tail = std::async (std::launch::async, [&thump]
    {
        Session room; room.lace (1, Strip::join (thump, leader (12))); room.plug (9, Source::machine2, 2, 9); room.s.desk.plateTime = 5; room.s.treat.cord[intoFilter1] = (float) Source::console; room.s.treat.high[0] = 1; room.s.treat.low[0] = 8;
        return room.record (Source::filter1, 9, [&] (double t) { if (t == 0) room.play (1); });
    });
    auto grit = std::async (std::launch::async, [&shelf] { return dubbed (cut (find (shelf, "Ratchet"), 0.5, 2.6), -24); });

    Session one; auto& b = one.s.bench; b.drift = 20; b.edge = 800;
    const double hz[] = { 48.5, 70, 97, 109.5, 165 }, loud[] = { 0.9, 0.7, 0.9, 0.6, 0.35 };
    for (size_t i = 0; i < 5; ++i) { auto& o = b.oscillator[i]; o.tune (hz[i]); o.level = (float) loud[i]; o.square = i == 0 || i == 2 ? 1.0f : 0.0f; o.steady = 1; }
    // Grit in the bearings: the ratchet, two octaves down.
    one.lace (1, grit.get()); one.play (1); one.s.treat.cord[intoFilter1] = (float) Source::machine2; one.s.treat.low[0] = 8; one.s.treat.high[0] = 1;
    one.plug (9, Source::oscillators, -13); one.plug (10, Source::filter1, 4);
    const auto hum = one.record (Source::console, 9).looped();

    Session two; juce::String why; two.s.setKind (1, motosacoche, 15, why); two.lace (1, hum);
    const std::pair<Strip, const char*> tracks[] = { { thump, "Thump" }, { tail.get(), "Its tail" }, { siren.get(), "Siren" } };
    for (int i = 0; i < 3; ++i) { two.s.lace (two.s.eight.track[(size_t) i], Strip::join (leader (0.5), tracks[i].first), tracks[i].second); }
    two.plug (1, EightTrack::jack (0), 2); two.plug (2, EightTrack::jack (1), -90);
    two.s.treat.cord[intoFilter1] = (float) EightTrack::jack (2); two.s.treat.high[0] = 1; two.plug (5, Source::filter1, -90, 2);        // the siren's room rumbles
    two.plug (10, Source::machine2, 0); two.run (0.2);
    return two.record (Source::console, 43.5, [&] (double t)
    {
        if (t == 0) { two.s.moveEight (Transport::play); two.play (1); }
        two.ride (2, along ({ { 0.5, -12 }, { 1, -7 }, { 1.5, -2 }, { 2.5, 5 }, { 3.5, 10 }, { 5, 10 }, { 8.5, -60 } }, t));
        two.ride (5, along ({ { 0.4, -40 }, { 1.2, -10 }, { 6, -8 }, { 10, -16 }, { 15, -40 }, { 16, -90 } }, t));
        two.ride (10, along ({ { 0, -90 }, { 0.5, -14 }, { 1.5, -6 }, { 4, -3 }, { 7, -5 }, { 16, -8 }, { 30, -9 }, { 37, -16 }, { 42, -34 }, { 43, -90 } }, t));
    });
}

/** Six groans and two moans. Each is a bowed cymbal, a scraped gong, a guiro and a siren, all slowed down, on four tracks; the faders make it swell and die. */
Strip groaning (const std::vector<Tape>& shelf)
{
    struct Groan { double at, bow, gong, siren, guiro; int cymbal; bool over; double lasts; };
    const Groan all[] = { { 0, -10, -12, -16.3, -14, 1, false, 1.5 }, { 1.65, -11, -10, -16, -15, 1, false, 1.5 }, { 3.45, -13, -13, -18.6, -16, 1, true, 1.5 }, { 5.2, -12, -12, -18.8, -14, 1, false, 1.55 }, { 7.05, -13, -14, -19, -17, 1, false, 1.6 }, { 8.8, -14, -13, -18.8, -15, 1, true, 1.9 },
                          { 11.1, -4, -3, 0, 0, 2, false, 1.7 }, { 12.95, -5, -4, 0, 0, 1, false, 2.6 } };
    struct Four { std::future<Strip> bow, gong, siren, guiro; }; std::vector<Four> dubs;
    // Cut a little more than is needed, then slow it down.
    const auto dub = [&] (const char* name, double semitones, double from, double lasts) { return std::async (std::launch::async, [&shelf, name, semitones, from, lasts] { return dubbed (cut (find (shelf, name), from, lasts * std::pow (2.0, semitones / 12)), semitones); }); };
    for (auto& g : all) { Four f; f.bow = dub (g.cymbal == 1 ? "Cymbal, bowed" : "Cymbal, bowed twice", g.bow, 0.2, g.lasts); f.gong = dub ("Gong, scraped", g.gong, 0.05, g.lasts); if (g.siren < 0) { f.siren = dub ("Siren, quick turn", g.siren, 0.12, g.lasts); f.guiro = dub ("Guiro, scraped", g.guiro, 0, g.lasts); } dubs.push_back (std::move (f)); }
    std::vector<Piece> track[4];
    for (size_t i = 0; i < dubs.size(); ++i)
    {
        auto& g = all[i]; const double at = g.at + 0.5; auto bow = dubs[i].bow.get(); if (g.over) bow = bow.turnedOver();
        track[0].push_back ({ at, bow }); track[1].push_back ({ at, dubs[i].gong.get() });
        if (g.siren < 0) { track[2].push_back ({ at, dubs[i].siren.get() }); track[3].push_back ({ at, dubs[i].guiro.get() }); }
    }
    Session room; const double level[] = { 0, 1, -5, -4 };
    for (int i = 0; i < 4; ++i) room.s.lace (room.s.eight.track[(size_t) i], Strip::join (joined (track[i]), leader (3)), "Groans");
    std::vector<Point> hand; for (auto& g : all) { const double o = g.at + 0.35; hand.push_back ({ o - 0.08, -30 }); hand.push_back ({ o + 0.35, 0 }); hand.push_back ({ o + g.lasts - 0.45, 0 }); hand.push_back ({ o + g.lasts - 0.09, -14 }); }
    return room.record (Source::console, 17, [&] (double t)
    {
        if (t == 0) { room.s.moveEight (Transport::play); for (int i = 0; i < 4; ++i) room.plug (1 + i, EightTrack::jack (i), -90); }
        for (int i = 0; i < 4; ++i) room.ride (1 + i, along (hand, t) + level[i]);
    });
}
/** With a little echo. The two moans at the end are heard on their own; the six groans only in the murmur. */
Strip groans (const Strip& dry)
{
    Session one; one.lace (1, Strip::join (dry, leader (6))); one.s.treat.cord[intoFilter1] = (float) Source::machine2; one.s.treat.low[0] = 3; one.plug (9, Source::filter1, 0, 3); one.plug (10, Source::filter1, -7, 8, true); one.s.desk.drumTime = 0.43f; one.s.desk.drumRepeats = 0.3f; one.s.desk.plateTime = 1.5f;
    return one.record (Source::console, 19, [&] (double t) { if (t == 0) one.play (1); const double d = along ({ { 0, 4 }, { 10.8, 4 }, { 11.4, -5 }, { 15, -6 }, { 19, -40 } }, t); one.ride (9, d); one.ride (10, d - 7); });
}

/** A siren running down, dubbed two and a half octaves up and one and a half, by turns; the drum makes a crowd of it. */
Strip falling (const std::vector<Tape>& shelf)
{
    const auto once = dubbed (dubbed (cut (find (shelf, "Siren, quick turn"), 0.36, 2.2), 12), 6); const auto twice = dubbed (once, 12);
    std::vector<Piece> all; for (int i = 0; i < 26; ++i) all.push_back ({ i * 0.99 + 0.12 * std::sin (i * 2.4), i % 2 == 0 ? twice : once });
    Session two; two.lace (1, joined (all)); two.plug (9, Source::machine2, 0, 6, true); two.s.desk.drumTime = 0.432f; two.s.desk.drumRepeats = 0.72f; two.s.treat.cord[intoFilter1] = (float) Source::console; two.s.treat.high[0] = 5; two.s.treat.low[0] = 1;
    return two.record (Source::filter1, 28, [&] (double t) { if (t == 0) two.play (1); two.ride (9, along ({ { 0, -14 }, { 3, -7 }, { 9, -3 }, { 16, 0 }, { 23, -4 }, { 27.5, -90 } }, t)); });
}

/** The wobbulator, its dial turned slowly by hand from a hum to out of hearing, with the drum behind it. */
Strip climbing()
{
    const std::vector<Point> pitch { { 0, 95 }, { 3, 100 }, { 6.5, 108 }, { 9.5, 116 }, { 12.5, 129 }, { 16.5, 149 }, { 19.5, 160 }, { 22.5, 174 }, { 25.5, 195 }, { 28.5, 213 }, { 31.5, 254 }, { 34.5, 300 }, { 37.5, 369 }, { 40.5, 439 }, { 42.5, 522 }, { 44.5, 615 }, { 46.5, 709 }, { 48.5, 824 }, { 50.5, 960 }, { 52.5, 1109 }, { 54.5, 1253 }, { 56.5, 1418 }, { 58.5, 1800 }, { 60.5, 2400 }, { 62, 3100 }, { 64, 4740 }, { 65.5, 6400 }, { 67, 9000 }, { 69, 14000 } };
    std::vector<Point> dial; for (auto& p : pitch) dial.push_back ({ p.at, std::log (p.value / 20) / std::log (1000.0) });
    Session one; auto& b = one.s.bench; b.wobDial = (float) dial[0].value; b.wobShape = 0; b.wobRate = 0; b.wobDepth = 0; b.wobLevel = 0.6f; b.wobOn = 1; one.plug (9, Source::wobbulator, -40, 4, true); one.s.desk.drumTime = 0.432f; one.s.desk.drumRepeats = 0.6f;
    return one.record (Source::console, 70, [&] (double t) { b.wobDial = (float) along (dial, t); one.ride (9, along ({ { 0, -50 }, { 4, -13 }, { 9, -11 }, { 22, -9 }, { 40, -11 }, { 50, -14 }, { 55, -17 }, { 60, -25 }, { 66, -27 }, { 69.5, -90 } }, t)); });
}

/** A ratchet, slowed a little and looped, through the octave filter and the response control, on the plate, swelled with a fader. */
Strip rush (const std::vector<Tape>& shelf)
{
    Session one; auto& t = one.s.treat; one.lace (1, cut (dubbed (find (shelf, "Ratchet"), -5), 0.2, 6.2).looped()); one.play (1); t.cord[intoBands] = (float) Source::machine2; t.cord[intoResponse] = (float) Source::bands; t.narrow = 0;
    const float band[] = { 0, 0, 0, 0.05f, 0.4f, 1, 0.05f, 0 }; for (size_t i = 0; i < 8; ++i) t.band[i] = band[i];
    t.responsePitch = (float) (std::log (2150.0 / 60) / std::log (200.0)); t.responseGain = 15; one.s.decks[0].inputGain = 4; one.plug (9, Source::response, -40, 5); one.s.desk.plateTime = 3;
    return one.record (Source::console, 67, [&] (double x) { one.ride (9, along ({ { 0, -45 }, { 3, -28 }, { 11, -23 }, { 17, -16 }, { 23, -11 }, { 29, -10.5 }, { 41, -10.5 }, { 48, -12 }, { 53, -17 }, { 57, -22 }, { 61, -24 }, { 64, -37 }, { 66.5, -90 } }, x)); });
}

/** The groans once more, as a loop, slower, almost all plate. */
Strip murmur (const Strip& scrapes)
{
    Session one; one.lace (1, scrapes.piece (inches (5), inches (160), 45, 45).looped()); one.s.decks[1].semitones = -5; one.s.treat.cord[intoFilter1] = (float) Source::machine2; one.s.treat.low[0] = 7; one.s.treat.high[0] = 3;
    one.plug (9, Source::filter1, -40, 8); one.s.desk.plateTime = 5; one.play (1);
    return one.record (Source::console, 50, [&] (double t) { one.ride (9, along ({ { 0, -40 }, { 3, -4 }, { 26, -3 }, { 34, -6 }, { 41, -14 }, { 49, -90 } }, t)); });
}

/** The brake drum, bowed, slowed until it sings at 880 c/s. */
Strip whistle (const std::vector<Tape>& shelf)
{
    Session one; one.lace (1, cut (dubbed (find (shelf, "Brake drum, bowed"), 12 * std::log2 (880 / 1047.9)), 0.3, 5).looped()); one.play (1); one.plug (9, Source::machine2, -90, 3, true); one.s.desk.drumTime = 0.432f;
    return one.record (Source::console, 20, [&] (double t) { one.ride (9, along ({ { 0, -80 }, { 2.5, -26 }, { 13, -26 }, { 19, -60 }, { 19.8, -90 } }, t)); });
}
}

std::vector<Tape> takeOffLayers (const std::vector<Tape>& shelf)
{
    // The six groans are piano strings scraped with a coin, cut in front of the moans. Their first stroke begins at 6.95 s in the effect.
    const auto spliced = [&] (const Strip& moans) { constexpr double starts = 7.02, lasts = 10.68; return Strip::join (Strip::join (leader (starts), cut (find (shelf, "Piano strings, scraped"), 0, lasts)), cut (moans, starts + lasts, 30)); };
    // Seven studios at once, as each takes a second or two.
    const auto go = [] (auto f) { return std::async (std::launch::async, [f] { return f(); }); };
    auto power = go ([&] { return powerUp (shelf); }), fall = go ([&] { return falling (shelf); }), climb = go ([] { return climbing(); }), breath = go ([&] { return rush (shelf); }), high = go ([&] { return whistle (shelf); });
    const auto scrapes = groaning (shelf); auto groan = go ([&] { return groans (scrapes); }), low = go ([&] { return murmur (scrapes); });
    const auto at = [] (double seconds, const Strip& t) { return Strip::join (leader (0.5 + seconds), t); };       // half a second for the eight-track to run up
    return { { "Power up", "All the strings of a piano swept, with its long tail; a siren slowed down; and a hum run up on the Motosacoche", power.get() }, { "Groans", "Piano strings scraped with a coin, then two moans of bowed cymbal and scraped gong", spliced (at (6.15, groan.get())) }, { "Falling", "A siren running down, speeded up, through the drum", at (17.4, fall.get()) },
             { "Climbing", "The wobbulator's dial turned by hand", at (8, climb.get()) }, { "Rush", "A ratchet, slowed, through the octave filter and plate", at (17, breath.get()) }, { "Murmur", "Bowed cymbals, scraped gong, guiro and siren as a slow loop, through the plate", at (17, low.get()) }, { "Whistle", "A bowed brake drum, slowed to 880", at (41, high.get()) } };
}
}
