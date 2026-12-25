#include "Session.h"
#include <future>
using namespace tape;

/** Two rooms after Brian Hodgson: the Daleks' computer and the Krotons' ship. The raw sounds are tapes from the shelf. They are dubbed here to
    the speeds wanted; the rest happens live, on the panels, when the piece is played. Pitches and rhythm were measured from the effects. */
namespace starters
{
using namespace session;
namespace
{
/** The bowed rod at several speeds, played together from two machines into the third, with the faders ridden and the speeds never quite steady. */
Strip chord (const Strip& one, double levelOne, const Strip& two, double levelTwo, double seconds, double sway, const std::vector<Point>& ride)
{
    Session room; room.s.decks[0].inputGain = 2; room.lace (1, one); room.lace (2, two); room.play (1); room.play (2);
    return room.record (Source::console, seconds, [&] (double t)
    {
        if (t == 0) { room.plug (9, Source::machine2, -90); room.plug (10, Source::machine3, -90); }
        const double hand = along (ride, t); room.ride (9, hand + levelOne); room.ride (10, hand + levelTwo);
        room.s.decks[1].semitones = (float) (sway * std::sin (2 * pi * t / seconds)); room.s.decks[2].semitones = (float) (sway * std::sin (4 * pi * t / seconds + 1));
    });
}
}

/** The buzzer, an octave down, filtered and taken round the Crystal Palace: the rotor passes three live inputs in sixteen, once a second. Five turns are
    cut out as a loop. In the original one burst in five starts late but stops on time, as if the join had bitten into it; so does this one. */
std::vector<Tape> computerTracks (const std::vector<Tape>& shelf)
{
    constexpr double turn = 0.9975;
    Session room; auto& t = room.s.treat; const auto cord = [&] (int socket, Source x) { t.cord[(size_t) socket] = (float) (int) x; };
    cord (intoFilter1, Source::machine2); cord (intoFilter2, Source::filter1); cord (intoBands, Source::filter2); t.low[0] = 7; t.low[1] = 7; t.high[1] = 1;
    const float band[] = { 0.9f, 0.6f, 1, 0.25f, 1, 0.4f, 0, 0 }; for (size_t i = 0; i < 8; ++i) t.band[i] = band[i];
    cord (intoPalace, Source::bands); cord (intoPalace + 3, Source::gunfire); t.speed = (float) (std::log (1 / turn / 0.02) / std::log (1000.0)); t.gap = 0.5f; t.vane = 1.1f;
    room.lace (1, dubbed (find (shelf, "Buzzer, electric"), -12)); room.play (1);
    const auto chopped = room.record (Source::palace, 7);

    // Find where a burst begins, as one would by rocking the tape over the head.
    const auto x = toAudio (chopped, sr, 15); float most = 0; for (float v : x) most = std::max (most, std::abs (v));
    const auto quiet = [&] (size_t from) { for (size_t i = from; i < from + 4800; ++i) if (std::abs (x[i]) > 0.05f * most) return false; return true; };
    size_t at = 0; while (at + 9600 < x.size() && ! quiet (at)) at += 48; at += 4800; while (at < x.size() && std::abs (x[at]) < 0.3f * most) ++at;
    const double start = (double) at / sr - 0.06, late = 0.06 + 0.035;
    const auto five = Strip::join (leader (late), chopped.piece (inches ((start + late) * 15), inches ((start + 5 * turn) * 15), 30, 90));                 // a long slant, so that the late burst fades in like the others and does not click
    auto all = leader (0.5); for (int i = 0; i < 15; ++i) all = Strip::join (all, five);
    return { { "Computer", "Buzzer, electric, an octave down, chopped by the Crystal Palace, five beats to a loop", all } };
}

/** Loops for the three machines. Their lengths have nothing in common, so the swells never fall in the same place twice. */
std::vector<Tape> krotonReels (const std::vector<Tape>& shelf)
{
    const auto& rod = find (shelf, "Steel rod, bowed");
    const auto at = [&] (double hz) { return std::async (std::launch::async, [&rod, hz] { return dubbed (rod, 12 * std::log2 (hz / 146.83)).looped(); }); };
    // Pairs of notes about two cycles a second apart, which beat together.
    auto g = at (98.7), g2 = at (97), f = at (86.2), f2 = at (88.2), c = at (256.7), a = at (110); const Strip G = g.get(), G2 = g2.get(), F = f.get(), F2 = f2.get(), C = c.get(), A = a.get();
    const auto go = [] (auto job) { return std::async (std::launch::async, job); };
    const std::vector<Point> steady { { 0, -40 }, { 0.3, 0 }, { 6, -3 }, { 10, 0 }, { 16.7, 0 }, { 17, -40 } }, other { { 0, -40 }, { 0.3, -2 }, { 5, 0 }, { 9, -4 }, { 12.7, -2 }, { 13, -40 } },
                             swell { { 0, -60 }, { 3, -30 }, { 5.5, -4 }, { 7, 0 }, { 12, 0 }, { 14, -8 }, { 17, -30 }, { 20.9, -60 } };
    auto low = go ([&] { return chord (F, 0, F2, 0, 17, 0.12, steady); }), top = go ([&] { return chord (C, 0, A, -10, 13, 0.15, other); }), deep = go ([&] { return chord (G, 6, G2, 5, 20.9, 0.25, swell); });
    return { { "Rod, two low Fs", "Steel rod, bowed, slowed to two speeds almost alike", low.get().looped() }, { "Rod, C and A", "The same, higher", top.get().looped() }, { "Rod, two low Gs, swelling", "The same, a little higher", deep.get().looped() } };
}
}
