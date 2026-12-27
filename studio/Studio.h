#pragma once
#include "Edits.h"
#include "Sources.h"
#include "Treatments.h"
#include "Echo.h"
#include "Machines.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <deque>
#include <functional>
#include <limits>
#include <map>

enum class Transport { stop, play, reverse, windBack, windOn, hand };
enum class Source { none, input1, input2, machine1, machine2, machine3, plugin1, plugin2, plugin3, inputs,      // inputs: 1 and 2 together
                    keying, oscillators, wobbulator, noise, gunfire, allSources,
                    filter1, filter2, bands, response, ring1, ring2, shaper, limiter, palace, mixer,      // as treatments::Unit
                    oscillator1, oscillator12 = oscillator1 + 11,
                    group1, group2, group3, echo1, echo2, console,                // groups: before their faders; console: the main output
                    track1, track8 = track1 + 7,                      // the eight-track's
                    stabiliser, count };                          // a treatment, but saved projects know the others by number: new jacks go at the end
static_assert ((int) Source::mixer == 25 && (int) Source::oscillator1 == 26 && (int) Source::group1 == 38 && (int) Source::track1 == 44 && (int) Source::stabiliser == 52, "projects are saved with these numbers");
constexpr int jacks = (int) Source::count;
inline bool isTreatment (Source s) { return (s >= Source::filter1 && s <= Source::mixer) || s == Source::stabiliser; }

/** Places a cord can be plugged into, apart from the tape machines and plugins, which keep their own. */
enum Socket { intoFilter1, intoFilter2, intoBands, intoResponse, intoRing1, intoCarrier1, intoRing2, intoCarrier2, intoShaper, intoLimiter, intoPalace, intoMixer = intoPalace + 16, intoGroup1 = intoMixer + 4, intoStabiliser = intoGroup1 + 3, sockets };      // intoGroup: back into the group's fader, after a treatment

/** One tape machine: controls, what the audio thread reports back, and the tape on it. */
struct Deck
{
    /** pages, seed: see tape::Bench. */
    explicit Deck (size_t pages = 256, uint32_t seed = 0) : bench (std::make_unique<tape::Bench> (pages, seed)) {}

    // Controls: set from any thread.
    std::atomic<int> transport { 0 };
    std::atomic<bool> record { false }, erase { true }, hearInput { false };
    std::atomic<float> nominal { 15 }, semitones { 0 }, inputGain { 1 }, level { 0.8f }, echo { 0 };
    std::atomic<int> source { 1 };
    std::atomic<int> kind { tape::philips };               // see tape::KindOfMachine; change it with Studio::setKind
    std::atomic<double> handTarget { 0 };                  // inches at the replay head
    std::atomic<double> goTo { std::numeric_limits<double>::quiet_NaN() };

    // Starting with the host's transport, in the plugin: tape at cuePlace inches meets the head at cueTime seconds.
    std::atomic<bool> follow { false };
    std::atomic<double> cueTime { 0 }, cuePlace { 0 };

    // The loop stand, which is best left alone. Never saved: it is always mended when a project opens.
    std::atomic<float> standPull { 0 };                    // 0 let go, 1 as far as it goes
    std::atomic<bool> standBroken { false };
    int standWear = 0;                                     // message thread only: how often it has been fiddled with

    // Reported by the audio thread.
    std::atomic<double> place { 0 }, speed { 0 };          // inches at the replay head; ips
    std::atomic<bool> busy { false };                      // still laying down a recording
    std::atomic<float> inputMeter { 0 }, outputMeter { 0 };

    const tape::KindOfMachine& machine() const { return tape::KindOfMachine::of (kind); }
    double ips() const { return ipsAt (semitones); }
    double ipsAt (double varispeed) const { return machine().ips (nominal, varispeed); }

    // Message thread only.
    struct State { tape::Strip strip; juce::String what; };
    tape::Strip strip;
    juce::String name;
    std::vector<State> undo, redo;
    double markA = 0, markB = 0;
    int generation = 0;                                    // goes up when the tape changes
    juce::String lost;                                     // file of a tape that could not be found
    int lostGeneration = 0;                                // the blank standing in for it

private:
    friend class Studio;
    std::unique_ptr<tape::Bench> bench, renderBench;
    std::atomic<double> keyPlace { 0 };                    // the earlier mark, for the audio thread
    bool followed = false;                                 // audio thread
    int64_t startIn = -1;                                  // samples until it starts, or -1
    struct Before { double place; int transport; float semitones; bool record; } before {};
    std::atomic<double> length { 0 };
    std::atomic<bool> loop { false }, hasSound { false };
    bool needsLoad = false, recorded = false, asked = false, askedFinal = false;
    int sinceAsked = 0;
};

/** The Leevers-Rich eight-track (BBC Monograph 51, section 4.5): one-inch tape, 0 to 40 inches a second. Each track has a single
    head for both recording and replay, all in line across the tape. So whatever is recorded while listening to another track
    lies exactly beside it, a copy from track to track stays in step, and a track is silent while it records. Only track 8 has an erase head. */
struct EightTrack
{
    static constexpr int tracks = 8;
    static constexpr double inches = 15 * 60 * 10;         // ten minutes at 15 ips
    struct Reel : Deck { Reel() : Deck (2) {} } reel;      // moves the tape and keeps the marks; its own strip is not used
    struct Track : Deck { explicit Track (int n) : Deck (96, 104729u * (uint32_t) (n + 1)) {} };
    std::array<Track, (size_t) tracks> track { Track (0), Track (1), Track (2), Track (3), Track (4), Track (5), Track (6), Track (7) };
    std::atomic<float> speed { 15 };
    std::atomic<bool> eraseAll { false };                  // not so on the real machine, where new sound on tracks 1 to 7 joined the old
    std::atomic<int> inputDelay { 0 }, outputDelay { 0 };  // of the audio interface, in samples: the app sets them
    bool hasEraseHead (int t) const { return t == tracks - 1 || eraseAll; }
    static Source jack (int t) { return (Source) ((int) Source::track1 + t); }

private:
    friend class Studio;
    std::array<std::atomic<bool>, (size_t) tracks> took {};           // set when a take begins, so that not even the shortest is overlooked
    // Audio thread.
    std::array<std::array<float, 64>, (size_t) tracks> out {};
    std::array<double, 65> path {};
    std::array<bool, (size_t) tracks> recording {};        // from when the head changes over until all of the take is on the tape
    std::array<int, (size_t) tracks> fading {}, late {};   // samples until it changes over, or -1
    std::array<float, (size_t) tracks> hearing {};
    int still = 1 << 30;                                   // samples since the tape last moved
    // Message thread.
    std::vector<int> undo, redo;                           // which track each change was made to
    bool wasPlaying = false;
};

/** The controls of the sound sources. All are plain numbers so that each can be tied to a MIDI knob and saved. */
struct SourceControls
{
    enum Unit { first, second, extended };                 // twelve keys, decay only; eight white keys; the second with all keys
    struct Oscillator
    {
        std::atomic<float> dial, range, square, mark, level, steady;                // dial 0 to 1 is 1 to 10 on the scale
        double hz() const { return std::pow (10.0, 1 + std::round (range.load()) + dial); }
        void tune (double hz)
        {
            const double x = std::log10 (juce::jlimit (10.0, 100000.0, hz)) - 1, r = juce::jlimit (0.0, 3.0, std::floor (x + 1e-9));
            range = (float) r; dial = (float) (x - r);
        }
        juce::String label;                                // message thread only
    };
    std::array<Oscillator, sources::oscillators> oscillator;
    std::array<std::atomic<float>, sources::circuits> attack, decay, feed;
    std::atomic<float> unit, octaves, keyLevel, drift, edge, monitor;
    std::atomic<float> wobOn, wobDial, wobFine, wobRate, wobDepth, wobScan, wobLevel, wobShape, noiseOn, noiseLevel;
    std::atomic<float> gunDecay, gunCutoff, gunRate, gunRicochet, gunLevel;

    Unit unitNow() const { return (Unit) juce::jlimit (0, 2, juce::roundToInt (unit.load())); }
    int keysInUse() const { return unitNow() == second ? 8 : 12; }
    /** 0 is the engine of version 0.9, kept for projects made with it. */
    int wobKind() const { return juce::jlimit (0, 4, juce::roundToInt (wobShape.load())); }
    double wobHz() const { if (wobKind() > 0) return std::abs (20 * std::pow (1000.0, (double) wobDial) + wobFine); return juce::jlimit (1.0, 20050.0, 20 * std::pow (1000.0, (double) wobDial) + wobFine); }
    double cutoffHz() const { return 60 * std::pow (200.0, (double) gunCutoff); }
    /** Which circuit a MIDI note plays, and how many octaves from the oscillator's own pitch; -1 for none. */
    std::pair<int, int> circuitFor (int note) const;
    sources::Settings settings() const;
    void reset();
};

/** Treatments and the cords between them. */
struct TreatmentControls
{
    std::array<std::atomic<float>, sockets> cord;          // a Source; 0 is unplugged
    std::array<std::atomic<float>, 2> high, low, ringPitch, diodes, ringLevel;
    std::array<std::atomic<float>, 8> band;
    std::array<std::atomic<float>, 4> mix;
    std::atomic<float> narrow, responsePitch, responseGain, shaperDrive, shaperLevel, limiterGain, recovery;
    std::atomic<float> speed, reverse, running, inertia, vane, gap, tremolo, vibrato, palaceLevel, beats;
    std::atomic<float> shift, shiftFine, shiftDirect, shiftTrim, shiftLevel;                    // the PA stabiliser
    std::atomic<float> monitor, untreated, hearInputs;

    Source plugged (int socket) const { return (Source) juce::jlimit (0, jacks - 1, juce::roundToInt (cord[(size_t) socket].load())); }
    static double ringHz (float x) { return std::pow (5000.0, (double) x); }
    /** Shift from -1 to 1 is 2000 c/s down to 2000 up, with the fine part of the travel in the middle. */
    static double shiftHz (float x) { return 2000.0 * x * x * x; }
    static double responseHz (float x) { return 60 * std::pow (200.0, (double) x); }
    static double turns (float x) { return 0.02 * std::pow (1000.0, (double) x); }       // a second
    static int beatsFor (float x) { return treatments::beatsPerTurn[(size_t) juce::jlimit (0, 6, juce::roundToInt (x))]; }
    static int unitOf (int socket) { if (socket == intoStabiliser) return (int) treatments::stabiliser; constexpr int u[] = { 0, 1, 2, 3, 4, 4, 5, 5, 6, 7 }; return socket >= intoGroup1 ? -1 : socket >= intoMixer ? (int) treatments::mixer : socket >= intoPalace ? (int) treatments::palace : u[socket]; }
    treatments::Settings settings() const;
    void reset();
};

/** The twenty-channel mixing console (BBC Monograph 51, section 4.6): eight channels to group 1, eleven to group 2 or 3,
    and one straight to the main fader, where any other can be switched too. All positions 0 to 1. */
struct ConsoleControls
{
    static constexpr int channels = 20, high = 8, independent = 19;                     // high: how many belong to group 1
    std::array<std::atomic<float>, channels> source, fader, echo, chain, route;
    std::array<std::atomic<float>, 3> group;
    std::array<std::atomic<float>, 2> echoReturn, echoDevice;
    std::atomic<float> group1To, main, tone, dim;                                       // group1To: main, group 2 or group 3
    std::atomic<float> plateTime, plateBass, drumTime, drumRepeats, roomTime, roomDistance;

    Source plugged (int c) const { return (Source) juce::jlimit (0, jacks - 1, juce::roundToInt (source[(size_t) c].load())); }
    /** 0 to 2, or -1 for straight to the main fader. */
    int groupOf (int c) const { const int r = juce::roundToInt (route[(size_t) c].load()); return c == independent ? -1 : c < high ? (r == 0 ? 0 : -1) : r < 2 ? 1 + juce::jmax (0, r) : -1; }
    int group1Goes() const { return juce::jlimit (0, 2, juce::roundToInt (group1To.load())); }
    int echoStep (int c) const { return juce::jlimit (0, 9, juce::roundToInt (echo[(size_t) c].load())); }
    int chainOf (int c) const { return chain[(size_t) c] >= 0.5f ? 1 : 0; }
    static constexpr float unity = 0.75f;
    /** Even steps in decibels over most of the travel, 10 dB in hand above the line-up mark, and nothing at the bottom. */
    static float decibels (float x) { return x <= 0.002f ? -200.0f : x >= 0.25f ? (x - unity) * (x > unity ? 40.0f : 60.0f) : -30 - (0.25f - x) * 160; }
    static float gain (float x) { return x <= 0.002f ? 0.0f : std::pow (10.0f, decibels (x) / 20); }
    /** The ten-position mixture switch: from all direct (0) to all echo (9). */
    static std::pair<float, float> mixture (int step) { const float a = (float) step / 9 * juce::MathConstants<float>::halfPi; return { step == 9 ? 0.0f : std::cos (a), std::sin (a) }; }
    echo::Settings settings() const;
    void reset();
};

/** What feeds what, through cords and console together, and the order to run it in. */
struct Wiring
{
    enum Node { firstBus = treatments::units, firstGroup = firstBus + 3, firstEcho = firstGroup + 3, mainOut = firstEcho + 2, nodes };      // bus: a group's sum; group: after its fader
    std::array<Source, sockets> cords {};
    std::array<Source, ConsoleControls::channels> channel {};
    std::array<int, ConsoleControls::channels> group {}, chain {}, step {};
    int group1Goes = 0;
    std::array<unsigned, nodes> into {};
    uint64_t used = 0;                                     // jacks plugged into anything here, as bits

    Wiring (const TreatmentControls&, const ConsoleControls&);
    static int nodeOf (Source s)
    {
        return s == Source::stabiliser ? (int) treatments::stabiliser : isTreatment (s) ? (int) s - (int) Source::filter1 : s >= Source::group1 && s <= Source::group3 ? firstBus + (int) s - (int) Source::group1
             : s == Source::echo1 || s == Source::echo2 ? firstEcho + (int) s - (int) Source::echo1 : s == Source::console ? (int) mainOut : -1;
    }
    bool isUsed (Source s) const { return ((used >> (int) s) & 1) != 0; }
    treatments::OrderOf<nodes> order { into };
    /** Does this cord close a loop, so that its sound comes one chunk late? */
    bool isLate (int socket) const
    {
        const int from = socket < sockets ? nodeOf (cords[(size_t) socket]) : -1, unit = TreatmentControls::unitOf (socket);
        return from >= 0 && order.isLate (from, unit >= 0 ? unit : firstGroup + socket - intoGroup1);
    }
};

struct ShelfTape
{
    juce::String name, notes; tape::Strip strip; juce::String lost;
    int id = fresh();                                      // to know it by, wherever it is on the shelf
    static int fresh() { static std::atomic<int> n { 0 }; return ++n; }
};

/** Everything behind the tape bench except its interface, so the app and the plugin can share it.
    process() belongs to the audio thread; everything else, unless noted, to the message thread. */
class Studio
{
public:
    static constexpr double headGap = 1.5;                 // record to replay head, inches; guess
    static constexpr double reelInches = 15 * 60 * 5;      // five minutes at 15 ips
    static constexpr double shortestRecordableLoop = 4;    // must clear the erase, record and replay heads
    static constexpr double shortestLoop = 1;
    static constexpr int undoLimit = 50;

    /** inPlugin: sound comes from a host, so nothing can howl, and the host's sound can be passed through. */
    explicit Studio (bool inPlugin = false);
    const bool inPlugin;

    std::array<Deck, 3> decks;
    EightTrack eight;
    std::deque<ShelfTape> shelf;

    // Shared controls, any thread.
    std::atomic<bool> laced { false };                     // one tape, on machine 1, through all three
    std::atomic<float> spacing { 12 }, master { 0.8f }, hiss { -62 }, wow { 0.0008f }, flutter { 0.0004f };
    std::atomic<float> saturation { 1 };                 // 0 none, 1 the standard tape, more overloads sooner
    std::atomic<float> direct { 1 };                       // plugin only: the incoming sound, passed through
    std::atomic<bool> tapeSound { true };
    std::atomic<float> masterMeter { 0 };
    std::array<std::atomic<float>, 3> rackLevel { 0.8f, 0.8f, 0.8f }, rackMeter {};   // plugins heard directly

    // Audio thread --------------------------------------------------------------------------------
    void prepare (double sampleRate);                      // with audio stopped
    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples);

    /** Set before each process(): plugin sound to use as sources, and where to leave the machines' replay. */
    std::array<const float*, 3> rackAudio {};
    std::array<float*, 3> replayOut {};
    /** Outputs of single machines, which are then left out of the mix; may be null. */
    std::array<float*, 3> separateOut {};

    /** In a plugin, before each process(): where the host is, and whether it is rendering faster than real time.
        A render uses copies of the tapes, so it always starts the same way and changes nothing. */
    void hostTime (bool playing, double seconds, int numSamples, bool rendering);
    /** A key pressed or released on a machine, from any thread. */
    void key (int deck, int note, bool down);
    std::atomic<double> hostSeconds { 0 };

    // Sound sources ---------------------------------------------------------------------------------
    SourceControls bench;
    /** Any thread. Notes sound at the next process(). */
    void playKey (int note, bool down);
    void fire (bool down);
    void releaseKeys (bool quickly = false);               // quickly: also ends notes held at infinity
    bool isCircuitSounding (int circuit) const { return (soundingNow >> circuit) & 1; }
    std::atomic<float> sourceMeter { 0 };

    // Treatments ------------------------------------------------------------------------------------
    TreatmentControls treat;
    std::atomic<double> palaceAngle { 0 }, palaceSpeed { 0 };                      // turns, and turns a second
    std::atomic<uint64_t> rackUses { 0 };                  // jacks that plugins listen to, as bits
    std::array<float*, (size_t) jacks> jackOut {};         // where to leave each jack's sound for them; may be null
    /** Before process(): tempo, and in a host where the song is in quarter notes. */
    void setTempo (double bpm, double ppq = 0, bool running = false) { beat.bpm = bpm; beat.ppq = ppq; beat.playing = running; }
    double sampleRate() const { return rate; }
    static juce::String jackName (Source, bool inPlugin);
    bool isLate (int socket) const { return Wiring (treat, desk).isLate (socket); }

    // Console ---------------------------------------------------------------------------------------
    ConsoleControls desk;
    std::array<std::atomic<float>, ConsoleControls::channels> channelMeter {};          // after the fader
    std::atomic<float> deskMeter { 0 };                    // main output, whatever the loudspeaker is doing
    std::atomic<float> deskVu { 0 };                       // its average, as a VU meter takes it: a steady tone reads its peak
    float deskAverage = 0;                                 // audio thread
    std::atomic<bool> speakerMuted { false };              // a microphone is open on the console, and would howl
    /** Message thread. */
    void normalPlugging();
    void unplugConsole();
    void swapConsole();                                    // back to the plugging before
    /** Starts machines together, at the same sample; bits 0 to 2, and 3 for the eight-track. */
    void remoteStart (int which) { starting |= which; }
    void remoteStop (int which);
    void cue (int which);                                  // each to its own mark A

    // Eight-track -----------------------------------------------------------------------------------
    /** Message thread. */
    void moveEight (Transport);                            // anything but playing puts every track out of record
    bool armTrack (int track, bool on, juce::String& why); // records whenever the tape plays
    bool isTrackFree (int track) const { return isFree (eight.track[(size_t) track]); }
    bool wipeTrack (int track);
    bool trackToShelf (int track);                         // A to B, or everything on it
    bool shelfToTrack (int shelfIndex, int track);         // laid down from mark A
    bool undoEight(), redoEight();
    size_t eightChanges() const { return eight.undo.size(); }                // that can be undone

    /** The master tape: records the console's main output, and goes on the shelf when stopped. Message thread. */
    static constexpr double masterInches = 15 * 60 * 10;   // ten minutes
    bool startMasterTape (juce::String& why);
    void stopMasterTape();
    bool isMasterTapeRunning() const { const int m = masterState; return m >= wanted && m <= taken; }
    std::atomic<double> masterSeconds { 0 };
    std::function<void (juce::String)> onMasterTape;       // told its name when it reaches the shelf

    /** Message thread. Each replaces the cords and can be taken back with swapCords(). */
    enum Patch { unplugged, dalek, bankThroughPalace, noiseBands, tapeLoop, spiral };
    void plug (int socket, Source);
    void patch (Patch);
    void swapCords();

    /** Message thread. */
    enum Tuning { equal, pythagorean, just, own };
    void tune (Tuning);
    Tuning tuning() const;                                 // own: tuned by hand
    void untune();                                         // back to the tuning before
    void setUnit (SourceControls::Unit);

    // Message thread ------------------------------------------------------------------------------
    std::array<juce::String, 3> rackNames;                 // empty where there is no plugin
    std::function<void (juce::XmlElement&)> onSave;        // let the plugin rack share the project file
    std::function<void (const juce::XmlElement&)> onOpen;
    std::function<void()> onReset;
    void tick();                                           // about 30 times a second

    bool canEdit (int deck) const;
    /** An edited tape is on its way to its machine. When laced, only machine 1's tape counts. */
    bool isLacingUp() const { for (size_t i = 0; i < (laced ? 1u : 3u); ++i) if (decks[i].needsLoad) return true; for (auto& t : eight.track) if (t.needsLoad) return true; return false; }
    bool canRecord (int deck, juce::String& why) const;
    bool setRecord (int deck, bool on, juce::String& why);
    bool setLaced (bool on, juce::String& why);
    /** Puts another kind of machine in a deck's place, with its tape. nominal: the speed wanted, if it has that. */
    bool setKind (int deck, int kind, double nominal, juce::String& why);

    void load (int deck, const tape::Strip&, const juce::String& name, const juce::String& what);
    void change (int deck, const tape::Strip&, const juce::String& what);
    /** Puts a tape on a machine or track that was reset, as if it had always been there: nothing to undo. */
    void lace (Deck&, const tape::Strip&, const juce::String& name);
    bool undo (int deck), redo (int deck);

    int putOnShelf (const tape::Strip&, const juce::String& name, const juce::String& notes);
    void takeOffShelf (int index);
    bool restoreToShelf();
    juce::String freshName (const juce::String& stem) const;

    /** Plays a tape straight from the shelf, at 15 ips, over the loudspeaker only: it is in no recording and no render,
        and leaves the machines alone. A loop goes round until stopped. */
    bool audition (int shelfIndex, juce::String& why);
    void stopAudition();
    int auditioning() const { return previewId; }          // the tape's id, or 0

    bool cutOut (int deck, double angle);
    bool keepOnly (int deck, double angle);
    bool copyOut (int deck, double angle);
    bool loopOut (int deck, double angle, juce::String& why);
    bool turnOver (int deck);
    bool insertShelf (int deck, int shelfIndex, bool atEnd, double angle);
    bool insertLeader (int deck, double inches, double angle);
    tape::BenchSettings soundSettings() const;             // of the standard machine
    tape::BenchSettings soundSettings (int deck) const;    // of the kind of machine that this deck is

    void playFrom (int deck, double inches);

    // The loop stand. It only plays with what is heard: it does nothing while anything records, or while a host's song runs.
    bool hasStand (int deck) const { return ! laced && decks[(size_t) deck].loop; }
    bool canFiddle() const;                                // any thread
    void breakStand (int deck);                            // with a twang, for the ear only
    void mendStand (int deck);

    // Files ---------------------------------------------------------------------------------------
    static bool readAudio (const juce::File&, tape::Strip&, juce::String& error);      // any thread
    static bool writeTape (const juce::File&, const tape::Strip&, double ips, juce::String& error);
    bool startMaster (const juce::File&, juce::String& error);
    void stopMaster();
    bool isMasterRunning() const { return masterWriter != nullptr; }
    bool save (const juce::File& folder, juce::String& error);
    bool open (const juce::File& folder, juce::String& error);
    void reset();
    /** After setting many controls at once: go straight to them, instead of gliding there from the old ones. */
    void settle() { atOnce = true; }

    /** The session as XML. The function writes one tape and describes it in the element. */
    using WriteTape = std::function<bool (juce::XmlElement&, const juce::String& role, const tape::Strip&, juce::String& error)>;
    bool toXml (juce::XmlElement&, const WriteTape&, juce::String& error) const;
    /** Tapes that cannot be read become blank ones that remember which file they stand for. */
    using ReadTape = std::function<bool (const juce::XmlElement&, tape::Strip&)>;
    bool fromXml (const juce::XmlElement&, const ReadTape&, juce::String& error);
    juce::StringArray lostTapes() const;
    int findLost (const juce::File& folder);               // how many were found
    static std::vector<float> soundOn (const tape::Strip&);                             // up to the last recording
    static bool writeRaw (const juce::File&, const std::vector<float>&, juce::String& error);
    static bool isTape (const juce::XmlElement& e) { return e.hasTagName ("machine") || e.hasTagName ("shelf") || e.hasTagName ("track"); }
    static bool readStrip (const juce::File& folder, const juce::XmlElement&, tape::Strip&, juce::String& error);
    bool changedSinceSave = false;

    /** Named controls, for MIDI learn and project files. */
    struct Control
    {
        std::atomic<float>* value; float low, high; juce::String label;
        std::function<void (float)> onTurn;                // told when a person turns the knob, or
        std::function<void (bool)> onHold;                 // takes hold of it and lets go: for the host
        std::function<juce::String (float)> show;          // in words, where the number alone means little
    };
    std::map<juce::String, Control> controls;

private:
    void remember (Deck&, const juce::String& what);
    void put (Deck&, const tape::Strip&);
    std::pair<double, double> selection (const Deck&) const;
    Deck preview { 2 };                                    // plays tapes on the shelf
    std::unique_ptr<tape::Strip> previewNext;              // waits for the last one to fade out
    int previewId = 0; bool previewReady = false;          // message thread
    std::atomic<bool> previewSilent { true };
    float previewHearing = 0;                              // audio thread
    void startAudition();
    void prepareSettings (int deck, tape::BenchSettings&, bool isLaced, int machines) const;
    void moveDeck (Deck&, tape::BenchSettings&, double sr, double pathEnd);

    tape::Bench& engine (Deck& d) { return isRendering ? *d.renderBench : *d.bench; }
    void beginRender(), endRender();
    void startWithHost (Deck&, double secondsPastCue);
    std::array<Deck*, 4> movers() { return { &decks[0], &decks[1], &decks[2], &eight.reel }; }      // everything with a transport
    std::vector<Deck*> tapes();                            // everything with a tape on it
    static bool isFree (const Deck& d) { return ! d.recorded && ! d.record && ! d.busy && ! d.needsLoad; }
    void fetch (Deck&, bool wanted);
    bool stepBack (Deck&), stepForward (Deck&);
    void changeTrack (int, const tape::Strip&, const juce::String& what);
    void noteTrack (int);
    void runEight (int numSamples);                        // moves the tape and plays every track that is not recording

    struct KeyEvent { enum Kind { key, gun, releaseAll, letGo } kind; int circuit, octave, note; bool down; };
    void post (KeyEvent);
    void playEvents();
    void runMasterTape (int numSamples);
    void startSounds (double seconds);                     // sources, treatments and console into a known state
    std::vector<std::atomic<float>*> pluggingControls();
    static std::vector<double> scale (Tuning, SourceControls::Unit);
    sources::Sources instruments;
    juce::SpinLock postLock;                               // between those who press keys; never taken to read them
    juce::AbstractFifo eventFifo { 256 }; std::array<KeyEvent, 256> events {};
    std::atomic<int> soundingNow { 0 };
    std::array<std::array<float, 64>, 5> made {};          // keying unit, steady oscillators, wobbulator, noise, gunfire
    float sourcesHearing = 0;
    std::vector<double> tuningBefore;
    treatments::Treatments units;
    crystal::Transport beat;                               // audio thread
    std::array<std::array<float, 64>, Wiring::nodes> treated {};                     // what each node of the wiring puts out
    std::array<std::array<float, 4 * 64>, Wiring::nodes> treatedBefore {};           // for cords that close a loop
    std::array<std::array<float, 64>, sources::oscillators> single {};
    std::array<float, treatments::units> unitHearing {};
    std::array<float, jacks> dryHearing {};                // turned down where a jack is plugged into a treatment
    std::vector<float> cordsBefore;
    echo::Echoes echoes;
    std::array<float, ConsoleControls::channels> directGain {}, echoGain {};
    std::array<float, 3> groupGain {}; std::array<float, 2> returnGain {};
    float mainGain = 0, deskHearing = 0, dimNow = 1; double tonePhase = 0; bool deskSnap = true;
    std::vector<float> consoleBefore;
    std::atomic<int> starting { 0 };
    std::atomic<bool> atOnce { false };
    enum MasterState { idle, wanted, running, stopping, stopped, taken };
    std::atomic<int> masterState { idle };
    std::unique_ptr<tape::Bench> masterBench = std::make_unique<tape::Bench>(); bool masterUnwanted = false;

    double rate = 48000;
    bool isRendering = false, wasPlaying = false, snap = false;         // audio thread
    std::atomic<int> twangs { 0 }; int64_t twangAge = -1; double twangPhase = 0;      // the last two: audio thread
    std::atomic<bool> songRunning { false }, writingMaster { false };
    std::atomic<bool> renderingNow { false };              // the same, for others
    double nextSeconds = 0, nowSeconds = 0;
    juce::CriticalSection stripLock;                       // a render copies tapes that the message thread owns
    static constexpr int chunk = 64;
    std::array<std::array<float, chunk>, 3> heard {}, feeds {};
    std::array<std::array<float, 4 * chunk>, 3> passed {}; // machine to machine: always one chunk late
    int64_t now = 0;
    std::array<float, 3> hearing {}, rackHearing {};
    float masterNow = 0, directNow = 0;
    std::unique_ptr<ShelfTape> lastRemoved;

    juce::TimeSliceThread writerThread { "Master recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> masterWriter;
    juce::SpinLock masterLock;                             // held only to swap the pointer below
    juce::AudioFormatWriter::ThreadedWriter* activeWriter = nullptr;
};
