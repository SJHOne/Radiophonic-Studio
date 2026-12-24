#pragma once
#include "Edits.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <deque>
#include <functional>
#include <limits>
#include <map>

enum class Transport { stop, play, reverse, windBack, windOn, hand };
enum class Source { none, input1, input2, machine1, machine2, machine3, plugin1, plugin2, plugin3 };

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

private:
    friend class Studio;
    std::unique_ptr<tape::Bench> bench = std::make_unique<tape::Bench>();
    std::atomic<double> length { 0 };
    std::atomic<bool> loop { false };
    bool needsLoad = false, recorded = false, asked = false, askedFinal = false;
    int sinceAsked = 0;
};

struct ShelfTape { juce::String name, notes; tape::Strip strip; };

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

    Studio();

    std::array<Deck, 3> decks;
    std::deque<ShelfTape> shelf;

    // Shared controls, any thread.
    std::atomic<bool> laced { false };                     // one tape, on machine 1, through all three
    std::atomic<float> spacing { 12 }, master { 0.8f }, hiss { -62 }, wow { 0.0008f }, flutter { 0.0004f };
    std::atomic<float> saturation { 1 };                 // 0 none, 1 the standard tape, more overloads sooner
    std::atomic<bool> tapeSound { true };
    std::atomic<float> masterMeter { 0 };
    std::array<std::atomic<float>, 3> rackLevel { 0.8f, 0.8f, 0.8f }, rackMeter {};   // plugins heard directly

    // Audio thread --------------------------------------------------------------------------------
    void prepare (double sampleRate);                      // with audio stopped
    void process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples);

    /** Set before each process(): plugin sound to use as sources, and where to leave the machines' replay. */
    std::array<const float*, 3> rackAudio {};
    std::array<float*, 3> replayOut {};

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
    bool changedSinceSave = false;

    /** Named controls, for MIDI learn and project files. */
    struct Control { std::atomic<float>* value; float low, high; juce::String label; };
    std::map<juce::String, Control> controls;

private:
    void remember (Deck&, const juce::String& what);
    void put (Deck&, const tape::Strip&);
    std::pair<double, double> selection (const Deck&) const;
    void prepareSettings (int deck, tape::BenchSettings&, bool isLaced, int machines) const;
    void moveDeck (Deck&, tape::BenchSettings&, double sr, double pathEnd);

    double rate = 48000;
    static constexpr int chunk = 64;
    std::array<std::array<float, chunk>, 3> heard {}, feeds {};
    std::array<float, 3> hearing {}, rackHearing {};
    float masterNow = 0;
    std::unique_ptr<ShelfTape> lastRemoved;

    juce::TimeSliceThread writerThread { "Master recorder" };
    std::unique_ptr<juce::AudioFormatWriter::ThreadedWriter> masterWriter;
    juce::SpinLock masterLock;                             // held only to swap the pointer below
    juce::AudioFormatWriter::ThreadedWriter* activeWriter = nullptr;
};
