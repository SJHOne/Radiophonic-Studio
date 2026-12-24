#include "Studio.h"
using namespace tape;

Studio::Studio()
{
    for (int i = 0; i < 3; ++i)
    {
        auto& d = decks[(size_t) i];
        const auto id = "machine" + juce::String (i + 1) + ".", label = "Machine " + juce::String (i + 1) + " ";
        controls[id + "speed"] = { &d.semitones, -24, 12, label + "varispeed" };
        controls[id + "input"] = { &d.inputGain, 0, 4, label + "record level" };
        controls[id + "level"] = { &d.level, 0, 1, label + "replay level" };
        controls[id + "echo"]  = { &d.echo, 0, 1.3f, label + "echo feedback" };
    }
    for (int i = 0; i < 3; ++i) controls["plugin" + juce::String (i + 1) + ".level"] = { &rackLevel[(size_t) i], 0, 1, "Plugin " + juce::String (i + 1) + " monitor level" };
    controls["spacing"] = { &spacing, 6, 40, "Distance between machines" };
    controls["master"] = { &master, 0, 1, "Monitor level" };
    controls["hiss"] = { &hiss, -90, -30, "Hiss (fully down is off)" };
    controls["saturation"] = { &saturation, 0, 6, "Tape saturation" };
    controls["wow"] = { &wow, 0, 0.02f, "Wow, slow drift in speed" };
    controls["flutter"] = { &flutter, 0, 0.01f, "Flutter, fast shake in speed" };
    writerThread.startThread();
    reset();
}

void Studio::reset()
{
    stopMaster();
    laced = false;
    shelf.clear();
    lastRemoved.reset();
    for (auto& l : rackLevel) l = 0.8f;
    if (onReset) onReset();
    for (int i = 0; i < 3; ++i)
    {
        auto& d = decks[(size_t) i];
        d.record = false; d.transport = 0; d.semitones = 0; d.nominal = 15; d.inputGain = 1; d.level = 0.8f; d.echo = 0;
        d.erase = true; d.hearInput = false;
        d.source = (int) (i == 0 ? Source::input1 : Source::machine1);
        d.undo.clear(); d.redo.clear();
        d.name = "Blank reel";
        d.markA = d.markB = 0;
        put (d, Strip::blank (reelInches));
        d.goTo = 0.0;
    }
    changedSinceSave = false;
}

// Audio thread ------------------------------------------------------------------------------------

void Studio::prepare (double sampleRate)
{
    rate = sampleRate;
    for (auto& d : decks)
    {
        const double at = d.place;
        d.bench->prepare (sampleRate);
        d.bench->setPosition (at + headGap);
    }
    for (auto& h : heard) h.fill (0);
    masterNow = 0;
}

tape::BenchSettings Studio::soundSettings() const
{
    BenchSettings s;
    s.recordToReplay = headGap;
    s.sound.clean = ! tapeSound;
    s.sound.hissDb = hiss <= controls.at ("hiss").low ? -300.0f : hiss.load();
    s.sound.ceiling /= juce::jmax (1e-5f, saturation.load());
    s.wow = tapeSound ? wow.load() : 0.0f;
    s.flutter = tapeSound ? flutter.load() : 0.0f;
    return s;
}

void Studio::prepareSettings (int deck, BenchSettings& s, bool isLaced, int machines) const
{
    s = soundSettings();
    const auto& driver = decks[(size_t) deck];
    s.machines = machines;
    s.machineSpacing = spacing;
    s.nominalIps = driver.nominal;
    for (int m = 0; m < machines; ++m)
    {
        const auto& d = decks[(size_t) (isLaced ? m : deck)];
        auto& ms = s.machine[(size_t) m];
        ms.record = d.record;
        ms.erase = d.erase;
        ms.recordGain = 1;                 // record level is applied to the source, so echo has its own control
        s.feedback[(size_t) m][0] = d.echo;
    }
}

void Studio::moveDeck (Deck& d, BenchSettings& s, double sr, double pathEnd)
{
    auto& b = *d.bench;
    const double jump = d.goTo.exchange (std::numeric_limits<double>::quiet_NaN());
    if (! std::isnan (jump)) b.setPosition (jump + headGap);

    const double at = b.positionInches() - headGap;
    auto t = (Transport) d.transport.load();
    const bool forward = t == Transport::play || t == Transport::windOn, back = t == Transport::reverse || t == Transport::windBack;
    if (! d.loop && ((forward && at > d.length + pathEnd) || (back && at <= 0)))
    {
        int was = (int) t;                 // the tape ran out; do not override a newer button press
        d.transport.compare_exchange_strong (was, (int) Transport::stop);
        t = Transport::stop;
        if (forward) d.record = false;
    }
    const double wind = juce::jmin (120.0, 1.5 * std::abs (b.speedIps()) + 8.0);
    switch (t)
    {
        case Transport::play:     s.drive = Drive::play;    s.ips = d.ips(); break;
        case Transport::reverse:  s.drive = Drive::reverse; s.ips = d.ips(); break;
        case Transport::windOn:   s.drive = Drive::play;    s.ips = wind; s.startSeconds = 0.5; break;
        case Transport::windBack: s.drive = Drive::reverse; s.ips = d.loop ? wind : juce::jmin (wind, 4 + 3 * at); s.startSeconds = 0.5; break;
        case Transport::hand:
            // The tape is held: chase the hand, as fast as it moves.
            s.drive = Drive::hand;
            s.handIps = juce::jlimit (-60.0, 60.0, (d.handTarget - at) * 25.0);
            break;
        case Transport::stop: break;
    }
    juce::ignoreUnused (sr);
}

void Studio::process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples)
{
    const juce::ScopedNoDenormals noDenormals;
    const bool isLaced = laced;
    const float fade = 1.0f - std::exp (-1.0f / (0.01f * (float) rate));
    std::array<float, 3> inPeak {}, outPeak {}, rackPeak {};
    float masterPeak = 0;

    for (int start = 0; start < numSamples; start += chunk)
    {
        const int n = juce::jmin (chunk, numSamples - start);

        // What each record amplifier is plugged into. Other machines arrive one chunk late (about 1 ms).
        std::array<bool, 3> live {};
        for (size_t m = 0; m < 3; ++m)
        {
            const auto src = (Source) decks[m].source.load();
            const float gain = decks[m].inputGain;
            const float* from = nullptr;
            if (src == Source::input1 && numIn > 0 && in[0] != nullptr) from = in[0] + start;
            else if (src == Source::input2 && numIn > 1 && in[1] != nullptr) from = in[1] + start;
            else if (src >= Source::plugin1) { if (const auto* p = rackAudio[(size_t) src - (size_t) Source::plugin1]) from = p + start; }
            else if (src >= Source::machine1 && (size_t) src - (size_t) Source::machine1 != m) from = heard[(size_t) src - (size_t) Source::machine1].data();
            live[m] = src == Source::input1 || src == Source::input2 || src >= Source::plugin1;
            for (int i = 0; i < n; ++i)
            {
                const float x = from != nullptr ? gain * from[i] : 0.0f;
                feeds[m][(size_t) i] = x;
                inPeak[m] = juce::jmax (inPeak[m], std::abs (x));
            }
        }

        for (int deck = 0; deck < (isLaced ? 1 : 3); ++deck)
        {
            auto& d = decks[(size_t) deck];
            const int machines = isLaced ? 3 : 1;
            BenchSettings s;
            prepareSettings (deck, s, isLaced, machines);
            moveDeck (d, s, rate, isLaced ? 2.0 * s.machineSpacing + 1 : 0.5);
            const float* ip[maxMachines] = {}; float* op[maxMachines] = {};
            for (int m = 0; m < machines; ++m)
            {
                ip[m] = feeds[(size_t) (deck + m)].data();
                op[m] = heard[(size_t) (deck + m)].data();
            }
            d.bench->process (ip, op, n, s);
            for (int m = 0; m < machines; ++m)
            {
                auto& x = decks[(size_t) (deck + m)];
                x.place = d.bench->positionInches() - headGap - m * s.machineSpacing;
                x.speed = d.bench->speedIps();
                x.busy = d.bench->recording();
            }
        }

        for (size_t m = 0; m < 3; ++m) if (replayOut[m] != nullptr) std::copy_n (heard[m].data(), n, replayOut[m] + start);

        // Monitor. While recording from a microphone the replay is kept off the loudspeakers, to avoid howl;
        // from a plugin, because the plugin itself is already heard.
        std::array<float, 3> target {};
        for (size_t m = 0; m < 3; ++m)
        {
            const auto t = (Transport) decks[isLaced ? 0 : m].transport.load();
            const bool winding = t == Transport::windBack || t == Transport::windOn;
            const bool howl = decks[m].record && live[m] && ! decks[m].hearInput;
            target[m] = howl ? 0.0f : decks[m].level * (winding ? 0.1f : 1.0f);
        }
        std::array<float, chunk> mix {};
        for (int i = 0; i < n; ++i)
        {
            float sum = 0;
            for (size_t m = 0; m < 3; ++m)
            {
                hearing[m] += fade * (target[m] - hearing[m]);
                const float x = hearing[m] * heard[m][(size_t) i];
                outPeak[m] = juce::jmax (outPeak[m], std::abs (x));
                sum += x;
            }
            for (size_t k = 0; k < 3; ++k)
            {
                rackHearing[k] += fade * (rackLevel[k] - rackHearing[k]);
                if (rackAudio[k] == nullptr) continue;
                const float x = rackHearing[k] * rackAudio[k][start + i];
                rackPeak[k] = juce::jmax (rackPeak[k], std::abs (x));
                sum += x;
            }
            masterNow += fade * (master - masterNow);
            mix[(size_t) i] = overload (sum * masterNow, 0.98f);
            masterPeak = juce::jmax (masterPeak, std::abs (mix[(size_t) i]));
        }
        for (int c = 0; c < numOut; ++c)
            if (out[c] != nullptr) std::copy_n (mix.data(), n, out[c] + start);

        const juce::SpinLock::ScopedTryLockType lock (masterLock);
        if (lock.isLocked() && activeWriter != nullptr)
        {
            const float* channels[] = { mix.data() };
            activeWriter->write (channels, n);
        }
    }

    const auto hold = [&] (std::atomic<float>& meter, float peak)
    { meter = juce::jmax (peak, meter.load() * std::exp (-(float) numSamples / (0.35f * (float) rate))); };
    for (size_t m = 0; m < 3; ++m) { hold (decks[m].inputMeter, inPeak[m]); hold (decks[m].outputMeter, outPeak[m]); hold (rackMeter[m], rackPeak[m]); }
    hold (masterMeter, masterPeak);
}

// Message thread ----------------------------------------------------------------------------------

void Studio::put (Deck& d, const Strip& s)
{
    d.strip = s;
    d.length = s.lengthInches();
    d.loop = s.isLoop();
    d.needsLoad = true;
    ++d.generation;
    d.markA = juce::jlimit (0.0, s.lengthInches(), d.markA);
    d.markB = juce::jlimit (0.0, s.lengthInches(), d.markB);
    if (d.bench->load (s)) d.needsLoad = false;
}

void Studio::tick()
{
    for (size_t i = 0; i < 3; ++i)
    {
        auto& d = decks[i];
        d.bench->service();
        if (d.needsLoad && d.bench->load (d.strip)) d.needsLoad = false;

        // Fetch what has been recorded: a few times a second while running, then once at the end.
        if (auto s = d.bench->takeSnapshot())
        {
            d.strip = *s;
            ++d.generation;
            d.asked = false;
            if (d.askedFinal) d.recorded = d.askedFinal = false;
        }
        bool wanted = d.record;
        if (laced && i == 0) wanted = wanted || decks[1].record || decks[2].record;
        if (wanted) d.recorded = true;
        ++d.sinceAsked;
        const bool finished = ! wanted && ! d.busy;
        if (d.recorded && ! d.asked && ! d.needsLoad && (finished || d.sinceAsked > 8) && d.bench->requestSnapshot())
        {
            d.asked = true; d.askedFinal = finished; d.sinceAsked = 0;
        }
    }
}

bool Studio::canEdit (int deck) const
{
    if (laced && deck != 0) return false;
    const auto& d = decks[(size_t) deck];
    return ! d.recorded && ! d.record && ! d.needsLoad;
}

bool Studio::canRecord (int deck, juce::String& why) const
{
    const auto& d = decks[laced ? 0 : (size_t) deck];
    if (d.needsLoad) { why = "The tape is still being laced up."; return false; }
    if (d.strip.isLoop() && d.strip.lengthInches() < shortestRecordableLoop)
    {
        why = "This loop is too short to record on: it must be at least 4 inches to clear the heads.";
        return false;
    }
    return true;
}

bool Studio::setRecord (int deck, bool on, juce::String& why)
{
    auto& d = decks[(size_t) deck];
    if (on == d.record) return true;
    if (on)
    {
        if (! canRecord (deck, why)) return false;
        auto& holder = decks[laced ? 0 : (size_t) deck];
        if (! holder.recorded) remember (holder, "Record");
        holder.recorded = true; holder.askedFinal = false;
        changedSinceSave = true;
    }
    d.record = on;
    return true;
}

bool Studio::setLaced (bool on, juce::String& why)
{
    if (on == laced) return true;
    for (auto& d : decks)
        if (d.record || d.recorded) { why = "Stop recording first."; return false; }
    const auto& s = decks[0].strip;
    if (on && s.isLoop() && s.lengthInches() < 2.0 * spacing + shortestRecordableLoop)
    {
        why = "The loop on machine 1 is too short to reach round all three machines. Use a longer loop, or move the machines closer.";
        return false;
    }
    for (auto& d : decks) d.transport = 0;
    laced = on;
    if (! on) for (size_t i = 1; i < 3; ++i) decks[i].goTo = 0.0;
    return true;
}

void Studio::remember (Deck& d, const juce::String& what)
{
    d.undo.push_back ({ d.strip, what });
    if ((int) d.undo.size() > undoLimit) d.undo.erase (d.undo.begin());
    d.redo.clear();
    changedSinceSave = true;
}

void Studio::change (int deck, const Strip& s, const juce::String& what)
{
    auto& d = decks[(size_t) deck];
    remember (d, what);
    put (d, s);
}

void Studio::load (int deck, const Strip& s, const juce::String& name, const juce::String& what)
{
    change (deck, s, what);
    auto& d = decks[(size_t) deck];
    d.name = name;
    d.markA = 0; d.markB = s.lengthInches() < reelInches ? s.lengthInches() : 0;
    d.transport = 0;
    d.goTo = 0.0;
}

bool Studio::undo (int deck)
{
    auto& d = decks[(size_t) deck];
    if (! canEdit (deck) || d.undo.empty()) return false;
    auto s = d.undo.back(); d.undo.pop_back();
    d.redo.push_back ({ d.strip, s.what });
    put (d, s.strip);
    changedSinceSave = true;
    return true;
}
bool Studio::redo (int deck)
{
    auto& d = decks[(size_t) deck];
    if (! canEdit (deck) || d.redo.empty()) return false;
    auto s = d.redo.back(); d.redo.pop_back();
    d.undo.push_back ({ d.strip, s.what });
    put (d, s.strip);
    changedSinceSave = true;
    return true;
}

juce::String Studio::freshName (const juce::String& stem) const
{
    for (int n = 1;; ++n)
    {
        const auto name = stem + " " + juce::String (n);
        if (std::none_of (shelf.begin(), shelf.end(), [&] (auto& t) { return t.name == name; })) return name;
    }
}
int Studio::putOnShelf (const Strip& s, const juce::String& name, const juce::String& notes)
{
    shelf.push_back ({ name, notes, s });
    changedSinceSave = true;
    return (int) shelf.size() - 1;
}
void Studio::takeOffShelf (int index)
{
    if (! juce::isPositiveAndBelow (index, (int) shelf.size())) return;
    lastRemoved = std::make_unique<ShelfTape> (shelf[(size_t) index]);
    shelf.erase (shelf.begin() + index);
    changedSinceSave = true;
}
bool Studio::restoreToShelf()
{
    if (lastRemoved == nullptr) return false;
    shelf.push_back (*lastRemoved);
    lastRemoved.reset();
    changedSinceSave = true;
    return true;
}

std::pair<double, double> Studio::selection (const Deck& d) const
{
    return { juce::jmin (d.markA, d.markB), juce::jmax (d.markA, d.markB) };
}

static juce::String describe (const Deck& d, double a, double b)
{
    return "From \"" + d.name + "\", " + juce::String (a, 2) + " to " + juce::String (b, 2) + " in";
}

bool Studio::copyOut (int deck, double angle)
{
    auto& d = decks[(size_t) deck];
    const auto [a, b] = selection (d);
    if (! canEdit (deck) || b - a < 0.01) return false;
    putOnShelf (edits::copy (d.strip, a, b, angle), freshName ("Piece"), describe (d, a, b));
    return true;
}
bool Studio::cutOut (int deck, double angle)
{
    auto& d = decks[(size_t) deck];
    const auto [a, b] = selection (d);
    if (! canEdit (deck) || b - a < 0.01 || d.strip.lengthInches() - (b - a) < (d.strip.isLoop() ? shortestLoop : 0.1)) return false;
    copyOut (deck, angle);
    change (deck, edits::without (d.strip, a, b, angle), "Cut out");
    d.markA = d.markB = a;
    d.goTo = a;
    return true;
}
bool Studio::keepOnly (int deck, double angle)
{
    auto& d = decks[(size_t) deck];
    const auto [a, b] = selection (d);
    if (! canEdit (deck) || b - a < 0.1) return false;
    change (deck, edits::copy (d.strip, a, b, angle), "Trim");
    d.markA = 0; d.markB = b - a;
    d.goTo = 0.0;
    return true;
}
bool Studio::loopOut (int deck, double angle, juce::String& why)
{
    auto& d = decks[(size_t) deck];
    const auto [a, b] = selection (d);
    if (! canEdit (deck)) return false;
    if (b - a < shortestLoop) { why = "Mark at least 1 inch for a loop."; return false; }
    if (laced && b - a < 2.0 * spacing + shortestRecordableLoop) { why = "That loop is too short to reach round all three machines."; return false; }
    const auto name = freshName ("Loop"), notes = describe (d, a, b);
    const auto loop = edits::copy (d.strip, a, b, angle).looped();
    putOnShelf (loop, name, notes);
    load (deck, loop, name, "Make loop");
    return true;
}
bool Studio::turnOver (int deck)
{
    if (! canEdit (deck)) return false;
    auto& d = decks[(size_t) deck];
    const double len = d.strip.lengthInches(), a = d.markA, b = d.markB;
    change (deck, d.strip.turnedOver(), "Turn over");
    d.markA = len - b; d.markB = len - a;
    d.goTo = juce::jlimit (0.0, len, len - d.place.load());
    return true;
}
bool Studio::insertShelf (int deck, int index, bool atEnd, double angle)
{
    if (! canEdit (deck) || ! juce::isPositiveAndBelow (index, (int) shelf.size())) return false;
    auto& d = decks[(size_t) deck];
    const auto& piece = shelf[(size_t) index].strip;
    // "The end" means after the last recording, not after the blank tape that follows it.
    const double end = (double) d.strip.usedLength() / density;
    if (atEnd && ! d.strip.isLoop() && end < d.strip.lengthInches())
    {
        const auto used = inches (end);
        change (deck, Strip::join (Strip::join (d.strip.piece (0, used, 90, 90), edits::opened (piece)),
                                   d.strip.piece (used, d.strip.length(), 90, 90)), "Join on");
        d.markA = end;
    }
    else
    {
        const double at = atEnd ? d.strip.lengthInches() : d.markA;
        change (deck, edits::insert (d.strip, at, piece, angle), atEnd ? "Join on" : "Insert");
        d.markA = at;
    }
    d.markB = d.markA + piece.lengthInches();
    return true;
}
bool Studio::insertLeader (int deck, double length, double angle)
{
    if (! canEdit (deck) || length <= 0) return false;
    auto& d = decks[(size_t) deck];
    change (deck, edits::insert (d.strip, d.markA, Strip::blank (length), angle), "Insert leader");
    d.markB = d.markA + length;
    return true;
}

void Studio::playFrom (int deck, double at)
{
    auto& d = decks[laced ? 0 : (size_t) deck];
    d.goTo = at;
    d.transport = (int) Transport::play;
}

// Files -------------------------------------------------------------------------------------------

bool Studio::readAudio (const juce::File& file, Strip& strip, juce::String& error)
{
    juce::AudioFormatManager formats;
    formats.registerBasicFormats();
    const std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) { error = "This file could not be read as audio."; return false; }
    if (reader->lengthInSamples <= 0 || reader->sampleRate <= 0) { error = "This file has no sound in it."; return false; }
    if ((double) reader->lengthInSamples / reader->sampleRate > 30 * 60) { error = "Files longer than 30 minutes will not fit on a reel."; return false; }

    std::vector<float> mono ((size_t) reader->lengthInSamples, 0.0f);
    const int channels = juce::jlimit (1, 2, (int) reader->numChannels);
    juce::AudioBuffer<float> block (channels, 65536);
    for (juce::int64 at = 0; at < reader->lengthInSamples; at += block.getNumSamples())
    {
        const int n = (int) juce::jmin ((juce::int64) block.getNumSamples(), reader->lengthInSamples - at);
        block.clear();
        if (! reader->read (&block, 0, n, at, true, channels > 1)) { error = "This file could not be read to the end."; return false; }
        for (int c = 0; c < channels; ++c)
            for (int i = 0; i < n; ++i) mono[(size_t) (at + i)] += block.getSample (c, i) / (float) channels;
    }
    strip = fromAudio (mono, reader->sampleRate, 15);
    return true;
}

static std::unique_ptr<juce::AudioFormatWriter> wavWriter (const juce::File& file, double rate, int bits, juce::String& error)
{
    std::unique_ptr<juce::OutputStream> stream = std::make_unique<juce::FileOutputStream> (file);
    auto* f = static_cast<juce::FileOutputStream*> (stream.get());
    if (! f->openedOk()) { error = "Could not write to " + file.getFullPathName(); return nullptr; }
    f->setPosition (0); f->truncate();
    juce::WavAudioFormat wav;
    auto options = juce::AudioFormatWriterOptions{}.withSampleRate (rate).withNumChannels (1).withBitsPerSample (bits);
    if (bits == 32) options = options.withSampleFormat (juce::AudioFormatWriterOptions::SampleFormat::floatingPoint);
    auto writer = wav.createWriterFor (stream, options);
    if (writer == nullptr) error = "Could not create the WAV file.";
    return writer;
}

static bool writeAll (juce::AudioFormatWriter& w, const std::vector<float>& x, juce::String& error)
{
    for (size_t at = 0; at < x.size(); at += 65536)
    {
        const float* p[] = { x.data() + at };
        if (! w.writeFromFloatArrays (p, 1, (int) std::min<size_t> (65536, x.size() - at))) { error = "Writing the file failed. Is the disk full?"; return false; }
    }
    return true;
}

bool Studio::writeTape (const juce::File& file, const Strip& s, double ips, juce::String& error)
{
    const auto used = s.isLoop() ? s.length() : s.usedLength();
    if (used == 0) { error = "This tape is blank."; return false; }
    auto x = toAudio (used == s.length() ? s : s.piece (0, used, 90, 90), 48000, ips);
    float peak = 0;
    for (auto v : x) peak = std::max (peak, std::abs (v));
    if (peak > 0.99f) for (auto& v : x) v *= 0.99f / peak;        // tape can hold more than a WAV can
    const juce::TemporaryFile temp (file);
    {
        const auto w = wavWriter (temp.getFile(), 48000, 24, error);
        if (w == nullptr || ! writeAll (*w, x, error)) return false;
    }
    if (! temp.overwriteTargetFileWithTemporary()) { error = "Could not replace " + file.getFullPathName(); return false; }
    return true;
}

bool Studio::startMaster (const juce::File& file, juce::String& error)
{
    stopMaster();
    auto w = wavWriter (file, rate, 24, error);
    if (w == nullptr) return false;
    masterWriter = std::make_unique<juce::AudioFormatWriter::ThreadedWriter> (w.release(), writerThread, 1 << 17);
    const juce::SpinLock::ScopedLockType lock (masterLock);
    activeWriter = masterWriter.get();
    return true;
}
void Studio::stopMaster()
{
    { const juce::SpinLock::ScopedLockType lock (masterLock); activeWriter = nullptr; }
    masterWriter.reset();
}

// Projects: a folder holding project.xml and one 32-bit WAV per tape, at 96 kHz (= 15 ips).

static bool writeStrip (const juce::File& folder, juce::XmlElement& xml, const juce::String& fileName, const Strip& s, juce::String& error)
{
    const auto used = s.usedLength();
    xml.setAttribute ("length", juce::String (s.length()));
    xml.setAttribute ("loop", s.isLoop());
    if (used == 0) return true;
    xml.setAttribute ("file", fileName);
    const auto w = wavWriter (folder.getChildFile (fileName), 96000, 32, error);
    return w != nullptr && writeAll (*w, (used == s.length() ? s : s.piece (0, used, 90, 90)).samples(), error);
}
static bool readStrip (const juce::File& folder, const juce::XmlElement& xml, Strip& s, juce::String& error)
{
    const auto length = xml.getStringAttribute ("length").getLargeIntValue();
    if (length <= 0) { error = "The project file is damaged."; return false; }
    const auto name = xml.getStringAttribute ("file");
    if (name.isEmpty()) s = Strip::blank ((double) length / density);
    else
    {
        const auto file = folder.getChildFile (name);
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::AudioFormatReader> reader;
        if (auto in = file.createInputStream()) reader.reset (wav.createReaderFor (in.release(), true));
        if (reader == nullptr) { error = "A tape is missing or unreadable: " + file.getFullPathName(); return false; }
        std::vector<float> x ((size_t) reader->lengthInSamples);
        float* p[] = { x.data() };
        if (! reader->read (p, 1, 0, (int) x.size())) { error = "A tape could not be read: " + file.getFullPathName(); return false; }
        s = Strip::fromSamples (x);
        if (s.length() < length) s = Strip::join (s, Strip::blank ((double) (length - s.length()) / density));
    }
    if (xml.getBoolAttribute ("loop")) s = s.looped();
    return true;
}

bool Studio::save (const juce::File& folder, juce::String& error)
{
    for (auto& d : decks) if (d.record || d.recorded) { error = "Stop recording before saving."; return false; }
    if (! folder.createDirectory()) { error = "Could not create " + folder.getFullPathName(); return false; }

    // New names each time, so a failed save never damages the last good one.
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S-") + juce::String (juce::Time::getMillisecondCounter() % 1000);
    juce::XmlElement xml ("radiophonicStudio");
    xml.setAttribute ("version", 1);
    xml.setAttribute ("laced", laced.load());
    xml.setAttribute ("tapeSound", tapeSound.load());
    for (auto& [id, c] : controls)
    {
        auto* e = xml.createNewChildElement ("control");
        e->setAttribute ("id", id); e->setAttribute ("value", c.value->load());
    }
    for (int i = 0; i < 3; ++i)
    {
        auto& d = decks[(size_t) i];
        auto* e = xml.createNewChildElement ("machine");
        e->setAttribute ("name", d.name); e->setAttribute ("nominal", d.nominal.load()); e->setAttribute ("source", d.source.load());
        e->setAttribute ("erase", d.erase.load()); e->setAttribute ("hearInput", d.hearInput.load());
        e->setAttribute ("markA", d.markA); e->setAttribute ("markB", d.markB);
        if (! writeStrip (folder, *e, "machine" + juce::String (i + 1) + "-" + stamp + ".wav", d.strip, error)) return false;
    }
    int n = 0;
    for (auto& t : shelf)
    {
        auto* e = xml.createNewChildElement ("shelf");
        e->setAttribute ("name", t.name); e->setAttribute ("notes", t.notes);
        if (! writeStrip (folder, *e, "shelf" + juce::String (++n) + "-" + stamp + ".wav", t.strip, error)) return false;
    }
    if (onSave) onSave (xml);
    if (! xml.writeTo (folder.getChildFile ("project.xml"))) { error = "Could not write the project file."; return false; }

    // Only now remove tapes left by earlier saves of this project, recognised by our own naming.
    for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "*.wav"))
    {
        const auto name = f.getFileName();
        const auto ours = name.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-.") && (name.startsWith ("machine") || name.startsWith ("shelf"))
                       && name.fromFirstOccurrenceOf ("-", false, false).length() >= 21;
        if (ours && ! name.contains (stamp)) f.deleteFile();
    }
    changedSinceSave = false;
    return true;
}

bool Studio::open (const juce::File& folder, juce::String& error)
{
    const auto xml = juce::parseXML (folder.getChildFile ("project.xml"));
    if (xml == nullptr || ! xml->hasTagName ("radiophonicStudio")) { error = "There is no Radiophonic Studio project in that folder."; return false; }

    // Read everything before touching the current session.
    std::vector<Strip> machines;
    std::deque<ShelfTape> newShelf;
    for (auto* e : xml->getChildWithTagNameIterator ("machine")) { machines.emplace_back(); if (! readStrip (folder, *e, machines.back(), error)) return false; }
    for (auto* e : xml->getChildWithTagNameIterator ("shelf"))
    {
        newShelf.push_back ({ e->getStringAttribute ("name"), e->getStringAttribute ("notes"), {} });
        if (! readStrip (folder, *e, newShelf.back().strip, error)) return false;
    }
    if (machines.size() != 3) { error = "The project file is damaged."; return false; }

    reset();
    shelf = std::move (newShelf);
    saturation = 1; flutter = 0.0004f;                   // for projects saved before these could be set
    for (auto* e : xml->getChildWithTagNameIterator ("control"))
        if (const auto c = controls.find (e->getStringAttribute ("id")); c != controls.end())
            *c->second.value = juce::jlimit (c->second.low, c->second.high, (float) e->getDoubleAttribute ("value"));
    size_t i = 0;
    for (auto* e : xml->getChildWithTagNameIterator ("machine"))
    {
        auto& d = decks[i];
        d.name = e->getStringAttribute ("name"); d.nominal = e->getDoubleAttribute ("nominal", 15) < 11 ? 7.5f : 15.0f;
        d.source = juce::jlimit (0, (int) Source::plugin3, e->getIntAttribute ("source"));
        d.erase = e->getBoolAttribute ("erase", true); d.hearInput = e->getBoolAttribute ("hearInput");
        put (d, machines[i]);
        d.markA = juce::jlimit (0.0, d.strip.lengthInches(), e->getDoubleAttribute ("markA"));
        d.markB = juce::jlimit (0.0, d.strip.lengthInches(), e->getDoubleAttribute ("markB"));
        ++i;
    }
    tapeSound = xml->getBoolAttribute ("tapeSound", true);
    laced = xml->getBoolAttribute ("laced");
    if (onOpen) onOpen (*xml);
    changedSinceSave = false;
    return true;
}
