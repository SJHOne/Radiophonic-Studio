#pragma once
#include "Edits.h"
#include "Sources.h"
#include "Treatments.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <deque>
#include <functional>
#include <limits>
#include <map>

enum class Transport { stop, play, reverse, windBack, windOn, hand };
enum class Source { none, input1, input2, machine1, machine2, machine3, plugin1, plugin2, plugin3, inputs,      // inputs: 1 and 2 together
                    keying, oscillators, wobbulator, noise, gunfire, allSources,
                    filter1, filter2, bands, response, ring1, ring2, shaper, limiter, palace, mixer,      // as treatments::Unit
                    oscillator1, oscillator12 = oscillator1 + 11, count };
constexpr int jacks = (int) Source::count;
inline bool isTreatment (Source s) { return s >= Source::filter1 && s <= Source::mixer; }

/** Places a cord can be plugged into, apart from the tape machines and plugins, which keep their own. */
enum Socket { intoFilter1, intoFilter2, intoBands, intoResponse, intoRing1, intoCarrier1, intoRing2, intoCarrier2, intoShaper, intoLimiter, intoPalace, intoMixer = intoPalace + 16, sockets = intoMixer + 4 };

/** One tape machine: controls, what the audio thread reports back, and the tape on it. */
struct Deck
{
    // Controls: set from any thread.
    std::atomic<int> transport { 0 };
    std::atomic<bool> record { false }, erase { true }, hearInput { false };
    std::atomic<float> nominal { 15 }, semitones { 0 }, inputGain { 1 }, level { 0.8f }, echo { 0 };
    std::atomic<int> source { 1 };
    std::atomic<double> handTarget { 0 };                  // inches at the replay head
    std::atomic<double> goTo { std::numeric_limits<double>::quiet_NaN() };

    // Starting with the host's transport, in the plugin: tape at cuePlace inches meets the head at cueTime seconds.
    std::atomic<bool> follow { false };
    std::atomic<double> cueTime { 0 }, cuePlace { 0 };

    // Reported by the audio thread.
    std::atomic<double> place { 0 }, speed { 0 };          // inches at the replay head; ips
    std::atomic<bool> busy { false };                      // still laying down a recording
    std::atomic<float> inputMeter { 0 }, outputMeter { 0 };

    double ips() const { return nominal.load() * std::pow (2.0, semitones.load() / 12.0); }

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
    std::unique_ptr<tape::Bench> bench = std::make_unique<tape::Bench>(), renderBench;
    std::atomic<double> keyPlace { 0 };                    // the earlier mark, for the audio thread
    bool followed = false;                                 // audio thread
    int64_t startIn = -1;                                  // samples until it starts, or -1
    struct Before { double place; int transport; float semitones; bool record; } before {};
    std::atomic<double> length { 0 };
    std::atomic<bool> loop { false };
    bool needsLoad = false, recorded = false, asked = false, askedFinal = false;
    int sinceAsked = 0;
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
    std::atomic<float> wobOn, wobDial, wobFine, wobRate, wobDepth, wobScan, wobLevel, noiseOn, noiseLevel;
    std::atomic<float> gunDecay, gunCutoff, gunRate, gunRicochet, gunLevel;

    Unit unitNow() const { return (Unit) juce::jlimit (0, 2, juce::roundToInt (unit.load())); }
    int keysInUse() const { return unitNow() == second ? 8 : 12; }
    double wobHz() const { return juce::jlimit (1.0, 20050.0, 20 * std::pow (1000.0, (double) wobDial) + wobFine); }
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
    std::atomic<float> monitor, untreated, hearInputs;

    Source plugged (int socket) const { return (Source) juce::jlimit (0, jacks - 1, juce::roundToInt (cord[(size_t) socket].load())); }
    static double ringHz (float x) { return std::pow (5000.0, (double) x); }
    static double responseHz (float x) { return 60 * std::pow (200.0, (double) x); }
    static double turns (float x) { return 0.02 * std::pow (1000.0, (double) x); }       // a second
    static int beatsFor (float x) { return treatments::beatsPerTurn[(size_t) juce::jlimit (0, 6, juce::roundToInt (x))]; }
    static int unitOf (int socket) { constexpr int u[] = { 0, 1, 2, 3, 4, 4, 5, 5, 6, 7 }; return socket >= intoMixer ? (int) treatments::mixer : socket >= intoPalace ? (int) treatments::palace : u[socket]; }
    /** Does this cord close a loop, so that its sound comes one chunk late? */
    bool isLate (int socket) const
    {
        std::array<unsigned, treatments::units> into {};
        for (int k = 0; k < sockets; ++k) if (const auto c = plugged (k); isTreatment (c)) into[(size_t) unitOf (k)] |= 1u << ((int) c - (int) Source::filter1);
        return socket < sockets && isTreatment (plugged (socket)) && treatments::Order (into).isLate ((int) plugged (socket) - (int) Source::filter1, unitOf (socket));
    }
    treatments::Settings settings() const;
    void reset();
};

struct ShelfTape { juce::String name, notes; tape::Strip strip; juce::String lost; };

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

    /** Message thread. Each replaces the cords and can be taken back with swapCords(). */
    enum Patch { unplugged, dalek, bankThroughPalace, noiseBands, tapeLoop };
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
    bool canRecord (int deck, juce::String& why) const;
    bool setRecord (int deck, bool on, juce::String& why);
    bool setLaced (bool on, juce::String& why);

    void load (int deck, const tape::Strip&, const juce::String& name, const juce::String& what);
    void change (int deck, const tape::Strip&, const juce::String& what);
    bool undo (int deck), redo (int deck);

    int putOnShelf (const tape::Strip&, const juce::String& name, const juce::String& notes);
    void takeOffShelf (int index);
    bool restoreToShelf();
    juce::String freshName (const juce::String& stem) const;

    bool cutOut (int deck, double angle);
    bool keepOnly (int deck, double angle);
    bool copyOut (int deck, double angle);
    bool loopOut (int deck, double angle, juce::String& why);
    bool turnOver (int deck);
    bool insertShelf (int deck, int shelfIndex, bool atEnd, double angle);
    bool insertLeader (int deck, double inches, double angle);
    tape::BenchSettings soundSettings() const;

    void playFrom (int deck, double inches);

    // Files ---------------------------------------------------------------------------------------
    static bool readAudio (const juce::File&, tape::Strip&, juce::String& error);      // any thread
    static bool writeTape (const juce::File&, const tape::Strip&, double ips, juce::String& error);
    bool startMaster (const juce::File&, juce::String& error);
    void stopMaster();
    bool isMasterRunning() const { return masterWriter != nullptr; }
    bool save (const juce::File& folder, juce::String& error);
    bool open (const juce::File& folder, juce::String& error);
    void reset();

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
    void prepareSettings (int deck, tape::BenchSettings&, bool isLaced, int machines) const;
    void moveDeck (Deck&, tape::BenchSettings&, double sr, double pathEnd);

    tape::Bench& engine (Deck& d) { return isRendering ? *d.renderBench : *d.bench; }
    void beginRender(), endRender();
    void startWithHost (Deck&, double secondsPastCue);

    struct KeyEvent { enum Kind { key, gun, releaseAll, letGo } kind; int circuit, octave, note; bool down; };
    void post (KeyEvent);
    void playEvents();
    void startSounds (double seconds);                     // sources and treatments into a known state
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
    std::array<std::array<float, 64>, treatments::units> treated {};
    std::array<std::array<float, 4 * 64>, treatments::units> treatedBefore {};     // for cords that close a loop
    std::array<std::array<float, 64>, sources::oscillators> single {};
    std::array<float, treatments::units> unitHearing {};
    std::array<float, jacks> dryHearing {};                // turned down where a jack is plugged into a treatment
    std::vector<float> cordsBefore;

    double rate = 48000;
    bool isRendering = false, wasPlaying = false, snap = false;         // audio thread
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
