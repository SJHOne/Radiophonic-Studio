#pragma once
#include "Studio.h"

/** Tapes and set-ups to begin with. Every sound is made here, by calculation or with the studio's own oscillators and keyer;
    tunes are then made as the Workshop did, from one sound dubbed at a speed for each note, cut to length and joined.
    The tunes were written for this. */
namespace starters
{
struct Tape { juce::String name, notes; tape::Strip strip; };

enum Piece { loops, multitrack, tapeEcho, platedKeys, nightWind, palaceChord, timeTunnel, takeOff, dalekComputer, krotons, pieces };
struct About { const char* name; const char* help; int page; bool keys; };      // page: as MainView's; keys: the MIDI keyboard plays the keying unit
const About& about (int piece);

struct Kit { int piece = loops; std::vector<Tape> shelf, reels, tracks; };

constexpr double beat = 7.5;                               // inches: 120 a minute at 15 ips

/** Slow: a second or so. Any thread. like: how the tape machines used for dubbing sound. */
std::vector<Tape> makeTapes (const tape::BenchSettings& like);
/** A sound from the sources folder, built into the program. */
tape::Strip fromFile (const char* name);
/** The real recordings among them, and two calculated piano scrapes. Only the TARDIS take-off uses these. */
std::vector<Tape> realTapes();
/** The layers of the TARDIS take-off, made from the tapes on the shelf with the studio's own equipment. */
std::vector<Tape> takeOffLayers (const std::vector<Tape>& shelf);
std::vector<Tape> computerTracks (const std::vector<Tape>& shelf);
std::vector<Tape> krotonReels (const std::vector<Tape>& shelf);
Kit make (int piece, const tape::BenchSettings& like);
/** Message thread. Clears the studio and sets everything up. */
void lay (Studio&, const Kit&);
}
