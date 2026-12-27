#pragma once
#include "Sound.h"

namespace tape
{
constexpr int maxMachines = 3;

struct MachineSettings
{
    bool record = false, erase = true;     // erase: whether the erase head is on while recording
    float recordGain = 1, replayGain = 1;
};

enum class Drive { stop, play, reverse, hand };

struct BenchSettings
{
    Drive drive = Drive::stop;
    double ips = 15;                       // capstan speed
    double handIps = 0;                    // reel rocking, either direction
    double nominalIps = 15;                // which speed the equalisation is switched to
    double startSeconds = 0.3;             // to reach 99% of speed; a Motosacoche took about 15
    double stopSeconds = 0.15;
    float wow = 0, flutter = 0;            // peak speed deviation, as a fraction

    int machines = 1;                      // laced along one tape
    double recordToReplay = 1.5;           // inches; guess
    double eraseToRecord = 1.5;            // inches; guess
    double machineSpacing = 30.0;          // inches; guess
    std::array<MachineSettings, maxMachines> machine;
    // feedback[from][to]: replay head to record amplifier (Monograph 51, Fig. 4)
    std::array<std::array<float, maxMachines>, maxMachines> feedback {};
    TapeSound sound;

    // A loop runs out round a drum on a sprung arm. Pulling the arm takes up tape, and all of it comes back when the arm does,
    // so the loop is never left out of step. While stand is false the arm is held still.
    bool stand = false, standBroken = false;
    float standPull = 0;                   // 0 let go, 1 as far as it goes

    // Several tapes on one capstan, such as the tracks of a multitrack machine: one bench moves and the others follow.
    double* trace = nullptr;               // if set, where to note the tape's place, in tape samples: numSamples + 1 of them
    const double* path = nullptr;          // if set, places to follow instead of the bench's own capstan: numSamples + 1 of them
    int lateBy = 0;                        // samples by which the sound to be recorded arrives late; it is laid where the tape was then
};

/** One tape threaded past the heads of up to three machines, driven by one capstan.

    Everything runs sample by sample, so echoes and feedback are exactly the head distance divided
    by tape speed. Recording is laid down a few milliseconds after it passes the head, but in the
    place it belongs, so no delay is added. */
class Bench
{
public:
    /** Audio not yet written, in samples. Echo paths must be longer than this in time. */
    static constexpr int writeLag = 272;
    static constexpr int longestLate = 16000;

    /** pages: tape kept ready for recording, 1.28 inches each. seed: tapes that are heard together should not share their hiss. */
    explicit Bench (size_t pages = 256, uint32_t seed = 0) : pool (pages), hissSeed (0x1963u + seed) {}
    ~Bench() { collect(); delete incoming.load(); }

    void prepare (double rate)
    {
        Kernel::get();               // build the table now, not on the audio thread
        sampleRate = rate;
        smoothing = (float) (1.0 - std::exp (-1.0 / (0.004 * rate)));
        for (auto& m : state) m = {};
        for (auto& m : state) m.dc.prepare (rate);
        for (size_t n = 0; n < state.size(); ++n) { state[n].hiss = Noise (hissSeed + 7919u * (uint32_t) n); }
        wander = Noise (0x1957u);
        velocity = 0; time = 0; drift = driftTarget = 0; flop = 0;
        gap = spacing = -1; nominal = -1;
        settled = false;
        recordTail = 0;
        setPosition (0);
    }

    // Control thread ----------------------------------------------------------------------------

    /** Hands over a tape. It is picked up at the next process call when nothing is being recorded.
        False while an earlier one is still waiting. */
    bool load (Strip s)
    {
        collect();
        Strip* expected = nullptr;
        auto* p = new Strip (std::move (s));
        if (incoming.compare_exchange_strong (expected, p)) return true;
        delete p;
        return false;
    }

    /** Asks for a copy of the tape as it stands; fetch it with takeSnapshot() after processing.
        False if there is no tape, or a new one has not been picked up yet.
        Only one control thread may load, snapshot and collect. */
    bool requestSnapshot()
    {
        if (snapshotState.load() != idle || incoming.load (std::memory_order_acquire) != nullptr) return false;
        const auto* t = current.load();
        if (t == nullptr) return false;
        snapshot = t->emptyCopy();
        snapshotState.store (wanted, std::memory_order_release);
        return true;
    }
    std::unique_ptr<Strip> takeSnapshot()
    {
        if (snapshotState.load (std::memory_order_acquire) != ready) return nullptr;
        auto s = std::move (snapshot);
        snapshotState.store (idle, std::memory_order_release);
        return s;
    }

    /** Frees a replaced tape and tops up blank pages. Call regularly, e.g. every 50 ms. */
    void service() { collect(); pool.service(); }

    int missedWrites() const { return pool.missed.load(); }

    // Audio thread ------------------------------------------------------------------------------

    /** Winds to a place at once. Ignored while recording. */
    void setPosition (double tapeInches)
    {
        if (recordTail > 0) return;
        freshOnly = false;
        position = tapeInches * density;
        arm = armSpeed = slack = 0;
        std::fill (positions.begin(), positions.end(), position);
        for (auto& m : state) { m.head.reset(); m.dc.jumped = true; }
    }
    /** Starts at full speed from a known state, so that the same start always gives the same sound. seconds sets
        the phase of wow and flutter. Until newly recorded tape arrives, heads past a recording machine are
        silent rather than playing what was there before. Drops the last few ms of any recording under way. */
    void begin (double tapeInches, double ips, double seconds)
    {
        recordTail = 0;
        for (size_t n = 0; n < state.size(); ++n)
        {
            auto& m = state[n];
            m.audio.fill (0); m.gates.fill (0); m.gate = 0;
            m.recordEq.s = m.replayEq.s = 0;
            m.dc.prepare (sampleRate); m.dc.y = m.dc.last = 0;
            m.hiss = Noise (hissSeed + 7919u * (uint32_t) n);
        }
        wander = Noise (0x1957u);
        drift = driftTarget = 0;
        velocity = ips; time = seconds; clock = placesSize;
        settled = false;
        setPosition (tapeInches);
        begun = position; freshOnly = true;
    }

    double positionInches() const { return position / density; }
    double speedIps() const { return velocity; }
    /** True until everything heard by a record head is on the tape. */
    bool recording() const { return recordTail > 0; }

    /** in: one mono input per machine, any may be null. out: each machine's replay head, any may be null. */
    void process (const float* const* in, float* const* out, int numSamples, const BenchSettings& s)
    {
        exchange();
        update (s);
        auto* tape = current.load (std::memory_order_relaxed);
        const int count = std::clamp (s.machines, 1, maxMachines);
        int recorder = 0;
        while (recorder < count && ! s.machine[(size_t) recorder].record) ++recorder;

        if (s.path != nullptr && numSamples > 0 && std::abs (position - s.path[0]) > 1e-3)
        {
            // The leader has been wound to a new place, or this tape has been resting.
            position = s.path[0]; std::fill (positions.begin(), positions.end(), position); freshOnly = false;
            for (auto& m : state) { m.head.reset(); m.dc.jumped = true; }
        }
        if (s.trace != nullptr) s.trace[0] = position;
        const auto late = (uint64_t) std::clamp (s.lateBy, 0, longestLate);

        for (int i = 0; i < numSamples; ++i)
        {
            const double before = position;
            if (s.path != nullptr) position = s.path[i + 1]; else move (s);
            if (s.trace != nullptr) s.trace[i + 1] = position;
            const double ratio = std::abs (position - before);
            ++clock;
            positions[clock & placesMask] = position;

            // 1. Every replay head.
            std::array<float, maxMachines> heard {};
            for (int m = 0; m < count; ++m)
            {
                auto& st = state[(size_t) m];
                float x = 0;
                if (tape != nullptr)
                    x = st.head.read (*tape, position - offset (s, m) - s.recordToReplay * density, ratio);
                if (freshOnly && m >= recorder && position - begun < offset (s, m - recorder) + s.recordToReplay * density) x = 0;
                x = st.dc.process (x);
                if (! s.sound.clean) x = st.replayEq.process (x);
                heard[(size_t) m] = x * smooth (st.replayGain, s.machine[(size_t) m].replayGain);
                if (out[m] != nullptr) out[m][i] = heard[(size_t) m];
            }

            // 2. Every record amplifier and head.
            bool active = false;
            for (int m = 0; m < count; ++m)
            {
                auto& st = state[(size_t) m];
                const auto& ms = s.machine[(size_t) m];
                float x = in[m] != nullptr ? in[m][i] : 0.0f;
                for (int from = 0; from < count; ++from)
                    x += smooth (st.feedback[(size_t) from], s.feedback[(size_t) from][(size_t) m]) * heard[(size_t) from];
                x *= smooth (st.recordGain, ms.recordGain);
                x = overload (x, amplifierCeiling);
                if (! s.sound.clean) x = st.recordEq.process (x);

                const float gate = smooth (st.gate, ms.record ? 1.0f : 0.0f);
                st.audio[clock & historyMask] = x;
                st.gates[clock & historyMask] = gate;
                if (gate > 0) active = true;
                if (tape != nullptr)
                {
                    if (gate > 0 && ms.erase) eraseTape (*tape, st, before - offset (s, m) + s.eraseToRecord * density,
                                                         position - offset (s, m) + s.eraseToRecord * density, gate);
                    // The stretch between record and erase heads at the start has not passed the erase head.
                    const double fresh = freshOnly && ms.erase ? begun - offset (s, m) + s.eraseToRecord * density : -1e18;
                    recordTape (*tape, st, offset (s, m), s.sound, fresh, late);
                }
            }
            recordTail = active ? writeLag + 2 : std::max (0, recordTail - 1);
            settled = true;
        }
    }

private:
    static constexpr size_t historySize = 1024, historyMask = historySize - 1;
    static constexpr size_t placesSize = 16384, placesMask = placesSize - 1;       // longer, for sound that arrives late
    static constexpr double lowestCutoff = 1.0 / 16;      // limits the kernel's length at very low speeds
    static constexpr float amplifierCeiling = 4.0f;       // 12 dB over full scale

    struct Machine
    {
        ReplayHead head;
        DcBlock dc;
        Equaliser recordEq, replayEq;
        Noise hiss;
        std::array<float, historySize> audio {}, gates {};
        std::array<float, maxMachines> feedback {};
        float gate = 0, recordGain = 1, replayGain = 1;
        size_t eraseHint = 0, recordHint = 0;
    };

    static double offset (const BenchSettings& s, int m) { return m * s.machineSpacing * density; }

    float smooth (float& value, float target) const
    {
        if (! settled) return value = target;
        value += smoothing * (target - value);
        if (std::abs (target - value) < 1e-5f) value = target;
        return value;
    }

    void update (const BenchSettings& s)
    {
        if (s.sound.clean != wasClean || s.sound.gapUm != gap || s.sound.spacingUm != spacing)
        {
            wasClean = s.sound.clean; gap = s.sound.gapUm; spacing = s.sound.spacingUm;
            const auto taps = wasClean ? HeadLoss::design (0, 0) : HeadLoss::design (gap, spacing);
            for (auto& m : state) m.head.setLoss (taps);
        }
        if (s.nominalIps != nominal)
        {
            nominal = s.nominalIps;
            for (auto& m : state) { m.recordEq.set (sampleRate, nominal, false); m.replayEq.set (sampleRate, nominal, true); }
        }
        // Uniform noise has an rms of 1/sqrt(3).
        hissLevel = s.sound.clean ? 0.0f : (float) (std::sqrt (3.0) * std::pow (10.0, s.sound.hissDb / 20.0));
    }

    void move (const BenchSettings& s)
    {
        double target = 0, seconds = s.stopSeconds;
        if (s.drive == Drive::play)         { target = s.ips;     seconds = s.startSeconds; }
        else if (s.drive == Drive::reverse) { target = -s.ips;    seconds = s.startSeconds; }
        else if (s.drive == Drive::hand)    { target = s.handIps; seconds = 0.03; }
        velocity += (target - velocity) * (1.0 - std::exp (-4.605 / (std::max (1e-4, seconds) * sampleRate)));
        if (std::abs (target - velocity) < 1e-6 * std::max (1.0, std::abs (target))) velocity = target;

        double v = velocity;
        time += 1.0 / sampleRate;
        if (s.wow > 0 || s.flutter > 0)
        {
            if (clock % 1024 == 0) driftTarget = wander.next();
            drift += (driftTarget - drift) * 2.0 / sampleRate;
            v *= 1.0 + s.wow * (0.6 * std::sin (2 * pi * 0.7 * time) + 0.4 * drift)
                     + s.flutter * std::sin (2 * pi * 9.3 * time);
        }
        position += v * density / sampleRate;
        moveArm (s);
    }

    void moveArm (const BenchSettings& s)
    {
        if (! s.stand) { armSpeed = 0; return; }
        if (! s.standBroken && s.standPull <= 0 && armSpeed == 0 && arm == 0) return;
        constexpr double reach = 0.04;                            // tape taken up, in seconds of playing
        const double dt = 1 / sampleRate;
        double to = std::clamp ((double) s.standPull, 0.0, 1.0), rate = 2 * pi * 3, damping = 1;          // a hand: firm, and no overshoot
        if (s.standBroken) { flop += dt; to = 0.05 * std::sin (2 * pi * 1.3 * flop); }                    // nothing to steady it
        else if (to <= 0) { rate = 2 * pi * 2.2; damping = 0.16; }                                       // the spring alone
        armSpeed += (rate * rate * (to - arm) - 2 * damping * rate * armSpeed) * dt;
        arm += armSpeed * dt;
        if (to == 0 && std::abs (arm) < 1e-5 && std::abs (armSpeed) < 1e-4) arm = armSpeed = 0;
        const double taken = arm * reach * s.ips * density;
        position -= taken - slack; slack = taken;
    }

    /** Calls f(x, how far through the step) for each tape sample passed in moving from a to b. */
    template <typename F>
    static void passed (double a, double b, F&& f)
    {
        if (a == b) return;
        const double span = b - a;
        if (span > 0)
            for (auto x = (int64_t) std::floor (a) + 1; (double) x <= b; ++x) f (x, ((double) x - a) / span);
        else
            for (auto x = (int64_t) std::ceil (a) - 1; (double) x >= b; --x) f (x, ((double) x - a) / span);
    }

    void eraseTape (Strip& tape, Machine& m, double from, double to, float gate)
    {
        passed (from, to, [&] (int64_t x, double) { tape.write (x, m.eraseHint, pool, [=] (float old) { return old * (1 - gate); }); });
    }

    void recordTape (Strip& tape, Machine& m, double headOffset, const TapeSound& sound, double freshBelow, uint64_t late)
    {
        const auto then = clock - writeLag;
        const float g0 = m.gates[(then - 1) & historyMask], g1 = m.gates[then & historyMask];
        if (g0 <= 0 && g1 <= 0) return;
        const double a = positions[(then - 1 - late) & placesMask] - headOffset, b = positions[(then - late) & placesMask] - headOffset;
        const double c = std::clamp (std::abs (b - a), lowestCutoff, 1.0);
        const auto& k = Kernel::get();

        passed (a, b, [&] (int64_t x, double part)
        {
            const double w = Kernel::half / c;
            double sum = 0;
            // Time of passing is then - 1 + part; n counts samples from then - 1.
            for (auto n = (int) std::ceil (part - w); n <= (int) std::floor (part + w); ++n)
                sum += m.audio[(then - 1 + (uint64_t) (int64_t) n) & historyMask] * k ((part - n) * c);
            const float signal = (float) (sum * c);
            const float gate = g0 + (float) part * (g1 - g0);
            const float noise = hissLevel * m.hiss.next();
            const float ceiling = sound.clean ? 1e6f : sound.ceiling;
            tape.write (x, m.recordHint, pool, [&] (float old)
            {
                if ((double) x <= freshBelow) old = 0;
                const float laid = sound.clean ? signal + sound.leftover * old
                                               : saturate (signal + sound.leftover * old, ceiling) + noise;
                return old + gate * (laid - old);
            });
        });
    }

    void exchange()
    {
        if (snapshotState.load (std::memory_order_acquire) == wanted)
        {
            current.load()->sharePagesWith (*snapshot);
            snapshotState.store (ready, std::memory_order_release);
        }
        if (recordTail == 0 && outgoing.load (std::memory_order_acquire) == nullptr)
            if (auto* next = incoming.load (std::memory_order_acquire))
            {
                outgoing.store (current.exchange (next), std::memory_order_release);
                incoming.store (nullptr, std::memory_order_release);   // last: tells control the swap is complete
                for (auto& m : state) { m.head.reset(); m.dc.jumped = true; m.eraseHint = m.recordHint = 0; }
            }
    }
    void collect() { delete outgoing.exchange (nullptr); }

    enum { idle, wanted, ready };
    PagePool pool;
    uint32_t hissSeed;
    struct Owned : std::atomic<Strip*> { Owned() : std::atomic<Strip*> (nullptr) {} ~Owned() { delete load(); } } current;
    std::atomic<Strip*> incoming { nullptr }, outgoing { nullptr };
    std::unique_ptr<Strip> snapshot;
    std::atomic<int> snapshotState { idle };

    double sampleRate = 48000, position = 0, velocity = 0, time = 0, drift = 0, driftTarget = 0;
    double arm = 0, armSpeed = 0, slack = 0, flop = 0;     // the loop stand; slack: what it holds, in tape samples
    double gap = -1, spacing = -1, nominal = -1;
    float smoothing = 1, hissLevel = 0;
    double begun = 0;
    bool wasClean = false, settled = false, freshOnly = false;
    int recordTail = 0;
    uint64_t clock = placesSize;
    std::vector<double> positions = std::vector<double> (placesSize);      // too big for a stack
    std::array<Machine, maxMachines> state;
    Noise wander;
};
}
