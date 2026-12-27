#include "Studio.h"
using namespace tape;

// Sound sources -----------------------------------------------------------------------------------

std::pair<int, int> SourceControls::circuitFor (int note) const
{
    const int from = note - 60, octave = (int) std::floor (from / 12.0), step = from - 12 * octave;
    const bool any = octaves >= 0.5f;
    if (octave < -2 || octave > 3) return { -1, 0 };
    if (unitNow() != second) return octave == 0 || any || (octave == 1 && step == 0) ? std::pair (step, octave) : std::pair (-1, 0);
    // Eight circuits, on the white keys from middle C to the C above.
    constexpr int white[] = { 0, -1, 1, -1, 2, 3, -1, 4, -1, 5, -1, 6 };
    if (octave == 1 && step == 0) return { 7, 0 };
    if (white[step] < 0 || (octave != 0 && ! any)) return { -1, 0 };
    return { white[step], octave };
}

sources::Settings SourceControls::settings() const
{
    sources::Settings s;
    for (size_t i = 0; i < oscillator.size(); ++i)
    {
        const auto& o = oscillator[i];
        s.oscillator[i] = { o.hz(), o.square >= 0.5f, juce::jlimit (0.05f, 0.95f, o.mark.load()), o.level, o.steady >= 0.5f };
        s.circuit[i] = { unitNow() == first ? -1 : juce::jlimit (0, 2, juce::roundToInt (attack[i].load())),
                         sources::decaySeconds (juce::roundToInt (decay[i].load())), juce::jlimit (0, sources::oscillators - 1, juce::roundToInt (feed[i].load())) };
    }
    s.keyLevel = keyLevel; s.drift = drift; s.edge = edge;
    const auto pick = [] (const auto& list, float at) { return list[(size_t) juce::jlimit (0, (int) list.size() - 1, juce::roundToInt (at))]; };
    s.wobbulator.on = wobOn >= 0.5f; s.wobbulator.shape = wobKind(); s.wobbulator.hz = s.wobbulator.shape > 0 ? 20 * std::pow (1000.0, (double) wobDial) : wobHz(); s.wobbulator.increment = wobFine; s.wobbulator.rate = pick (sources::wobbleRates, wobRate);
    s.wobbulator.depth = pick (sources::wobbleDepths, wobDepth); s.wobbulator.scan = wobScan < 0.5f ? 0.0 : wobScan.load(); s.wobbulator.level = wobLevel;
    s.noise.on = noiseOn >= 0.5f; s.noise.level = noiseLevel;
    s.gun.decay = gunDecay; s.gun.cutoff = cutoffHz(); s.gun.rate = gunRate < 1 ? 0.0 : gunRate.load(); s.gun.ricochet = gunRicochet >= 0.5f; s.gun.level = gunLevel;
    return s;
}

void SourceControls::reset()
{
    for (size_t i = 0; i < oscillator.size(); ++i)
    {
        auto& o = oscillator[i];
        o.square = 0; o.mark = 0.5f; o.level = 0.7f; o.steady = 0; o.label = {};
        attack[i] = 0; decay[i] = 4; feed[i] = (float) i;
    }
    unit = (float) extended; octaves = 1; keyLevel = 1; drift = 1.5f; edge = 3500; monitor = 0.8f;
    wobOn = 0; wobDial = 0.45f; wobFine = 0; wobRate = 4; wobDepth = 4; wobScan = 0; wobLevel = 0.4f; wobShape = 1; noiseOn = 0; noiseLevel = 0.2f;
    gunDecay = 0.8f; gunCutoff = (float) (std::log (5000.0 / 60) / std::log (200.0)); gunRate = 0; gunRicochet = 0; gunLevel = 0.8f;
}

/** Pitches for the circuits in use, from middle C with A at 440. Oscillators the unit does not use carry the scale on. */
std::vector<double> Studio::scale (Tuning t, SourceControls::Unit unit)
{
    constexpr double pure[] = { 1, 16.0 / 15, 9.0 / 8, 6.0 / 5, 5.0 / 4, 4.0 / 3, 45.0 / 32, 3.0 / 2, 8.0 / 5, 5.0 / 3, 9.0 / 5, 15.0 / 8 };
    constexpr double fifths[] = { 1, 2187.0 / 2048, 9.0 / 8, 32.0 / 27, 81.0 / 64, 4.0 / 3, 729.0 / 512, 3.0 / 2, 128.0 / 81, 27.0 / 16, 16.0 / 9, 243.0 / 128 };
    constexpr int major[] = { 0, 2, 4, 5, 7, 9, 11 };
    const auto ratio = [&] (int n) { return t == just ? pure[n] : t == pythagorean ? fifths[n] : std::pow (2.0, n / 12.0); };
    std::vector<double> hz;
    for (int i = 0; i < sources::oscillators; ++i)
    {
        const int n = unit == SourceControls::second ? major[i % 7] : i, octave = unit == SourceControls::second ? i / 7 : 0;
        hz.push_back (440 / ratio (9) * ratio (n) * (1 << octave));
    }
    return hz;
}
void Studio::tune (Tuning t)
{
    if (t == own) return;
    tuningBefore.clear();
    for (auto& o : bench.oscillator) tuningBefore.push_back (o.hz());
    size_t i = 0;
    for (double hz : scale (t, bench.unitNow())) bench.oscillator[i++].tune (hz);
    changedSinceSave = true;
}
Studio::Tuning Studio::tuning() const
{
    for (auto t : { equal, pythagorean, just })
    {
        const auto want = scale (t, bench.unitNow());
        bool same = true;
        for (size_t i = 0; i < want.size(); ++i) same = same && std::abs (std::log2 (bench.oscillator[i].hz() / want[i])) < 0.1 / 1200;
        if (same) return t;
    }
    return own;
}
void Studio::untune()
{
    if (tuningBefore.size() != bench.oscillator.size()) return;
    std::vector<double> present;
    for (size_t i = 0; i < tuningBefore.size(); ++i) { present.push_back (bench.oscillator[i].hz()); bench.oscillator[i].tune (tuningBefore[i]); }
    tuningBefore = present;
    changedSinceSave = true;
}
void Studio::setUnit (SourceControls::Unit u)
{
    if (u == bench.unitNow()) return;
    const auto t = tuning();
    releaseKeys();
    bench.unit = (float) u;
    if (t != own) tune (t);                                // the same scale on the new keys, but never over a tuning made by hand
    changedSinceSave = true;
}

void Studio::post (KeyEvent e)
{
    const juce::SpinLock::ScopedLockType lock (postLock);
    int a, na, b, nb;
    eventFifo.prepareToWrite (1, a, na, b, nb);
    if (na > 0) events[(size_t) a] = e;
    eventFifo.finishedWrite (na);
}
void Studio::playKey (int note, bool down)
{
    if (! down) { post ({ KeyEvent::key, -1, 0, note, false }); return; }      // whichever circuit it was playing
    if (const auto [circuit, octave] = bench.circuitFor (note); circuit >= 0) post ({ KeyEvent::key, circuit, octave, note, true });
}
void Studio::fire (bool down) { post ({ KeyEvent::gun, 0, 0, 0, down }); }
void Studio::releaseKeys (bool quickly) { post ({ quickly ? KeyEvent::letGo : KeyEvent::releaseAll, 0, 0, 0, false }); }
void Studio::playEvents()
{
    int a, na, b, nb;
    const int waiting = eventFifo.getNumReady();
    eventFifo.prepareToRead (waiting, a, na, b, nb);
    for (int i = 0; i < na + nb; ++i)
    {
        const auto& e = events[(size_t) (i < na ? a + i : b + i - na)];
        if (e.kind == KeyEvent::gun) instruments.fire (e.down);
        else if (e.kind == KeyEvent::releaseAll) instruments.releaseAll();
        else if (e.kind == KeyEvent::letGo) instruments.letGo();
        else if (e.down) instruments.press (e.circuit, e.octave, e.note);
        else instruments.release (e.note);
    }
    eventFifo.finishedRead (na + nb);
}

// Treatments --------------------------------------------------------------------------------------

treatments::Settings TreatmentControls::settings() const
{
    const auto step = [] (float v, int top) { return juce::jlimit (0, top, juce::roundToInt (v)); };
    treatments::Settings s;
    for (size_t i = 0; i < 2; ++i)
    {
        s.filter[i].high = step (high[i], 9); s.filter[i].low = step (low[i], 9);
        s.ring[i].hz = ringHz (ringPitch[i]); s.ring[i].diodes = diodes[i]; s.ring[i].level = ringLevel[i];
    }
    for (size_t b = 0; b < band.size(); ++b) s.band[b] = band[b];
    for (size_t i = 0; i < 4; ++i) s.mix[i] = mix[i];
    s.narrow = narrow >= 0.5f; s.responseHz = responseHz (responsePitch); s.responseDb = responseGain;
    s.shaperDb = shaperDrive; s.shaperLevel = shaperLevel; s.limiterDb = limiterGain; s.recovery = juce::jmax (0.02f, recovery.load());
    auto& p = s.palace;
    for (size_t i = 0; i < 16; ++i) p.patched[i] = plugged (intoPalace + (int) i) != Source::none;
    p.motor.speed = (float) (turns (speed) * (reverse >= 0.5f ? -1 : 1)); p.motor.run = running >= 0.5f; p.motor.brake = ! p.motor.run; p.motor.inertia = juce::jmax (0.05f, inertia.load());
    p.beatsPerRev = (float) beatsFor (beats); p.vaneWidth = vane; p.gap = gap; p.output = palaceLevel;
    p.tremolo.depth = tremolo; p.vibrato.depth = vibrato;
    s.shift.hz = shiftHz (shift) + shiftFine; s.shift.direct = shiftDirect; s.shift.trim = shiftTrim; s.shift.level = shiftLevel;
    return s;
}
void TreatmentControls::reset()
{
    for (auto& c : cord) c = 0;
    for (size_t i = 0; i < 2; ++i) { high[i] = 0; low[i] = 0; ringPitch[i] = (float) (std::log (30.0) / std::log (5000.0)); diodes[i] = 0.6f; ringLevel[i] = 1; }
    for (auto& b : band) b = 1;
    for (auto& m : mix) m = 1;
    narrow = 0; responsePitch = 0.6f; responseGain = 0; shaperDrive = 30; shaperLevel = 0.3f; limiterGain = 12; recovery = 0.4f;
    speed = (float) (std::log (25.0) / std::log (1000.0)); reverse = 0; running = 1; inertia = 1; vane = 1; gap = 0.1f; tremolo = 0; vibrato = 0; palaceLevel = 1; beats = 0;
    shift = (float) std::cbrt (5.0 / 2000); shiftFine = 0; shiftDirect = 0; shiftTrim = 0; shiftLevel = 1;      // 5 c/s: its proper job
    monitor = 0.8f; untreated = 0; hearInputs = 0;
}

// Console -----------------------------------------------------------------------------------------

echo::Settings ConsoleControls::settings() const
{
    echo::Settings s;
    for (size_t i = 0; i < 2; ++i) s.device[i] = juce::jlimit (0, 2, juce::roundToInt (echoDevice[i].load()));
    s.plateSeconds = plateTime; s.plateBass = plateBass; s.drumSeconds = drumTime; s.drumRepeats = drumRepeats; s.roomSeconds = roomTime; s.roomDistance = roomDistance;
    return s;
}
void ConsoleControls::reset()
{
    for (auto* a : { &source, &fader, &echo, &chain, &route }) for (auto& x : *a) x = 0;
    for (auto& g : group) g = unity;
    for (auto& e : echoReturn) e = unity;
    echoDevice[0] = echo::plate; echoDevice[1] = echo::drum; group1To = 0; main = unity; tone = 0; dim = 0;
    const echo::Settings s; plateTime = (float) s.plateSeconds; plateBass = (float) s.plateBass; drumTime = (float) s.drumSeconds; drumRepeats = (float) s.drumRepeats; roomTime = (float) s.roomSeconds; roomDistance = (float) s.roomDistance;
}

Wiring::Wiring (const TreatmentControls& treat, const ConsoleControls& desk)
{
    const auto feed = [this] (Source s, int node) { used |= uint64_t (1) << (int) s; if (const int from = nodeOf (s); from >= 0) into[(size_t) node] |= 1u << from; };
    for (int k = 0; k < sockets; ++k)
    {
        const auto c = cords[(size_t) k] = treat.plugged (k); const int unit = TreatmentControls::unitOf (k);
        if (c != Source::none) feed (c, unit >= 0 ? unit : firstGroup + k - intoGroup1);
    }
    group1Goes = desk.group1Goes();
    for (int c = 0; c < ConsoleControls::channels; ++c)
    {
        const auto i = (size_t) c; channel[i] = desk.plugged (c); group[i] = desk.groupOf (c); chain[i] = desk.chainOf (c); step[i] = desk.echoStep (c);
        if (channel[i] == Source::none) continue;
        feed (channel[i], group[i] >= 0 ? firstBus + group[i] : (int) mainOut);
        if (step[i] > 0) feed (channel[i], firstEcho + chain[i]);
    }
    for (int g = 0; g < 3; ++g)
    {
        if (cords[(size_t) (intoGroup1 + g)] == Source::none) into[(size_t) (firstGroup + g)] |= 1u << (firstBus + g);
        into[(size_t) (g == 0 && group1Goes > 0 ? firstBus + group1Goes : (int) mainOut)] |= 1u << (firstGroup + g);
    }
    into[mainOut] |= 3u << firstEcho;
    used &= ~uint64_t (1);
    order = treatments::OrderOf<nodes> (into);
}

std::vector<std::atomic<float>*> Studio::pluggingControls()
{
    std::vector<std::atomic<float>*> all;
    for (auto* a : { &desk.source, &desk.fader, &desk.route }) for (auto& x : *a) all.push_back (&x);
    for (int g = 0; g < 3; ++g) all.push_back (&treat.cord[(size_t) (intoGroup1 + g)]);
    for (int f = 0; f < 2; ++f) all.push_back (&treat.cord[(size_t) (intoFilter1 + f)]);
    return all;
}
void Studio::swapConsole()
{
    std::vector<float> present; const auto all = pluggingControls(); for (auto* x : all) present.push_back (*x);
    if (consoleBefore.size() == present.size()) for (size_t i = 0; i < all.size(); ++i) *all[i] = consoleBefore[i];
    consoleBefore = present; changedSinceSave = true;
}
void Studio::unplugConsole()
{
    consoleBefore.clear(); for (auto* x : pluggingControls()) consoleBefore.push_back (*x);
    for (auto& x : desk.source) x = 0;
    changedSinceSave = true;
}
void Studio::normalPlugging()
{
    unplugConsole();
    const auto put = [this] (int channel, Source s, bool open, int route) { const auto i = (size_t) channel - 1; desk.source[i] = (float) s; desk.fader[i] = open ? ConsoleControls::unity : 0.0f; desk.route[i] = (float) route; };
    for (int t = 0; t < EightTrack::tracks; ++t) put (1 + t, EightTrack::jack (t), true, 0);
    // Microphones start closed.
    for (int m = 0; m < 3; ++m) put (9 + m, (Source) ((int) Source::machine1 + m), true, 0);
    if (inPlugin) put (12, Source::inputs, true, 0); else { put (12, Source::input1, false, 0); put (13, Source::input2, false, 0); }
    put (14, Source::keying, true, 1); put (15, Source::oscillators, true, 1); put (16, Source::wobbulator, true, 1); put (17, Source::noise, true, 1); put (18, Source::gunfire, true, 1);
    if (! inPlugin) put (19, Source::plugin1, true, 1);
    // Groups 2 and 3 normally ran through filters. Ours start out of circuit, and are left alone if they are in use.
    for (int g = 1; g < 3; ++g)
    {
        const auto filter = (Source) ((int) Source::filter1 + g - 1); auto& in = treat.cord[(size_t) (intoFilter1 + g - 1)]; auto& back = treat.cord[(size_t) (intoGroup1 + g)];
        if (in == 0 && back == 0 && ! Wiring (treat, desk).isUsed (filter)) { in = (float) ((int) Source::group1 + g); back = (float) filter; }
    }
}

void Studio::remoteStop (int which) { for (size_t m = 0; m < 3; ++m) if ((which >> m) & 1) { auto& d = decks[laced ? 0 : m]; d.record = false; d.transport = (int) Transport::stop; } if ((which >> 3) & 1) moveEight (Transport::stop); }
void Studio::cue (int which)
{
    if ((which >> 3) & 1) { moveEight (Transport::stop); eight.reel.goTo = juce::jmin (eight.reel.markA, eight.reel.markB); }
    for (size_t m = 0; m < 3; ++m)
    {
        auto& d = decks[m];
        if (((which >> m) & 1) == 0 || d.record || d.busy || (laced && m > 0)) continue;
        d.transport = (int) Transport::stop; d.goTo = juce::jmin (d.markA, d.markB);
    }
}

bool Studio::startMasterTape (juce::String& why)
{
    if (masterState != idle) { why = "The last master tape is still being taken off the machine."; return false; }
    if (! masterBench->load (Strip::blank (masterInches))) { why = "The master machine is still being laced up."; return false; }
    masterUnwanted = false; masterSeconds = 0; masterState = wanted;
    return true;
}
void Studio::stopMasterTape() { for (int s : { (int) wanted, (int) running }) masterState.compare_exchange_strong (s, stopping); }

juce::String Studio::jackName (Source s, bool plugin)
{
    static const char* names[] = { "Nothing", "Input 1", "Input 2", "Machine 1", "Machine 2", "Machine 3", "Plugin 1", "Plugin 2", "Plugin 3", "Inputs 1+2", "Keying unit", "Oscillators", "Wobbulator",
                                   "White noise", "Gunfire", "All sources", "Filter 1", "Filter 2", "Octave filter", "Response", "Ring mod 1", "Ring mod 2", "Shaper", "Limiter", "Crystal Palace", "Mixer" };
    if (plugin && s == Source::input1) return "Track left";
    if (plugin && s == Source::input2) return "Track right";
    if (plugin && s == Source::inputs) return "Track";
    if (s >= Source::group1 && s <= Source::group3) return "Group " + juce::String ((int) s - (int) Source::group1 + 1);
    if (s == Source::echo1 || s == Source::echo2) return s == Source::echo1 ? "Echo 1" : "Echo 2";
    if (s == Source::console) return "Console";
    if (s == Source::stabiliser) return "PA stabiliser";
    if (s >= Source::track1) return "8-track " + juce::String ((int) s - (int) Source::track1 + 1);
    if (s >= Source::oscillator1) return "Osc " + juce::String ((int) s - (int) Source::oscillator1 + 1);
    return names[(size_t) s];
}
void Studio::plug (int socket, Source s)
{
    cordsBefore.clear(); for (auto& c : treat.cord) cordsBefore.push_back (c);
    treat.cord[(size_t) socket] = (float) s; changedSinceSave = true;
}
void Studio::swapCords()
{
    std::vector<float> present; for (auto& c : treat.cord) present.push_back (c);
    if (cordsBefore.size() == present.size()) for (size_t i = 0; i < present.size(); ++i) treat.cord[i] = cordsBefore[i];
    cordsBefore = present; changedSinceSave = true;
}
void Studio::patch (Patch p)
{
    cordsBefore.clear(); for (auto& c : treat.cord) { cordsBefore.push_back (c); c = 0; }
    const auto plug = [this] (int socket, Source x) { treat.cord[(size_t) socket] = (float) x; };                    // one change, to be taken back as one
    if (p == dalek)
    {
        // A voice, ring modulated at 30 c/s, then limited to an even shout.
        plug (intoRing1, inPlugin ? Source::inputs : Source::input1); plug (intoLimiter, Source::ring1);
        treat.ringPitch[0] = (float) (std::log (30.0) / std::log (5000.0)); treat.diodes[0] = 0.9f; treat.limiterGain = 18;
    }
    else if (p == bankThroughPalace) for (int i = 0; i < 16; ++i) plug (intoPalace + i, (Source) ((int) Source::oscillator1 + (i < 12 ? i : 22 - i)));      // up the bank and part of the way down
    else if (p == noiseBands) { plug (intoBands, Source::noise); bench.noiseOn = 1; treat.narrow = 1; for (size_t b = 0; b < 8; ++b) treat.band[b] = b == 3 || b == 5 ? 1.0f : 0.0f; }
    else if (p == tapeLoop) 
    {
        // Sound goes in at the mixer, on to tape, and what the tape plays comes back filtered. Machine 1 records the mixer.
        plug (intoFilter1, Source::machine1); plug (intoMixer, inPlugin ? Source::inputs : Source::allSources); plug (intoMixer + 1, Source::filter1);
        treat.low[0] = 4; treat.high[0] = 3; treat.mix[0] = 1; treat.mix[1] = 0.7f;
    }
    else if (p == spiral)
    {
        // The same, but at every pass the tape's sound is moved up a little, so it climbs. Machine 1 records the mixer.
        plug (intoStabiliser, Source::machine1); plug (intoMixer, inPlugin ? Source::inputs : Source::allSources); plug (intoMixer + 1, Source::stabiliser);
        treat.shift = (float) std::cbrt (40.0 / 2000); treat.shiftFine = 0; treat.shiftDirect = 0; treat.shiftTrim = 0; treat.shiftLevel = 1; treat.mix[0] = 1; treat.mix[1] = 0.9f;
    }
    changedSinceSave = true;
}

Studio::Studio (bool plugin) : inPlugin (plugin)
{
    for (int i = 0; i < 3; ++i)
    {
        auto& d = decks[(size_t) i];
        const auto id = "machine" + juce::String (i + 1) + ".", label = "Machine " + juce::String (i + 1) + " ";
        controls[id + "speed"] = { &d.semitones, -24, 12, label + "varispeed" };
        controls[id + "input"] = { &d.inputGain, 0, 4, label + "record level" };
        controls[id + "level"] = { &d.level, 0, 1, label + "replay level" };
        controls[id + "echo"]  = { &d.echo, 0, 1.3f, label + "feedback" };
    }
    for (int i = 0; i < 3; ++i) controls["plugin" + juce::String (i + 1) + ".level"] = { &rackLevel[(size_t) i], 0, 1, "Plugin " + juce::String (i + 1) + " monitor level" };
    if (inPlugin) controls["direct"] = { &direct, 0, 1, "Direct sound" };
    controls["spacing"] = { &spacing, 6, 40, "Distance between machines" };
    controls["master"] = { &master, 0, 1, "Monitor level" };
    controls["hiss"] = { &hiss, -90, -30, "Hiss (fully down is off)" };
    controls["saturation"] = { &saturation, 0, 6, "Tape saturation" };
    controls["wow"] = { &wow, 0, 0.02f, "Wow, slow drift in speed" };
    controls["flutter"] = { &flutter, 0, 0.01f, "Flutter, fast shake in speed" };
    // Sound sources.
    const auto fixed = [] (int places, const char* unit) { return [places, unit] (float v) { return juce::String (v, places) + unit; }; };
    for (int i = 0; i < sources::oscillators; ++i)
    {
        auto& o = bench.oscillator[(size_t) i]; const auto n = juce::String (i + 1), id = "osc" + n + ".", label = "Oscillator " + n + " ";
        controls[id + "dial"] = { &o.dial, 0, 1, label + "frequency", {}, {}, [&o] (float v) { return juce::String (std::pow (10.0, 1 + std::round (o.range.load()) + v), 1) + " c/s"; } };
        controls[id + "range"] = { &o.range, 0, 3, label + "range" };
        controls[id + "square"] = { &o.square, 0, 1, label + "square wave" };
        controls[id + "mark"] = { &o.mark, 0.05f, 0.95f, label + "mark-space ratio" };
        controls[id + "level"] = { &o.level, 0, 1, label + "output" };
        controls[id + "steady"] = { &o.steady, 0, 1, label + "steady sound" };
        const auto k = "key" + n + "."; const auto key = "Keying circuit " + n + " ";
        controls[k + "attack"] = { &bench.attack[(size_t) i], 0, 2, key + "attack" };
        controls[k + "decay"] = { &bench.decay[(size_t) i], 0, (float) sources::holdPosition, key + "decay" };
        controls[k + "feed"] = { &bench.feed[(size_t) i], 0, sources::oscillators - 1, key + "oscillator" };
    }
    controls["keying.unit"] = { &bench.unit, 0, 2, "Keying unit" };
    controls["keying.octaves"] = { &bench.octaves, 0, 1, "Keys in every octave" };
    controls["keying.level"] = { &bench.keyLevel, 0, 1, "Keying unit output" };
    controls["osc.drift"] = { &bench.drift, 0, 20, "Oscillator drift", {}, {}, fixed (1, " cents") };
    controls["osc.edge"] = { &bench.edge, 800, 13000, "Edge of the square waves", {}, {}, [] (float v) { return juce::String (juce::roundToInt (v)) + " c/s"; } };
    controls["sources.monitor"] = { &bench.monitor, 0, 1, "Sound sources monitor level" };
    controls["wob.on"] = { &bench.wobOn, 0, 1, "Wobbulator on" };
    controls["wob.dial"] = { &bench.wobDial, 0, 1, "Wobbulator frequency", {}, {}, [] (float v) { return juce::String (juce::roundToInt (20 * std::pow (1000.0, (double) v))) + " c/s"; } };
    controls["wob.fine"] = { &bench.wobFine, -50, 50, "Wobbulator frequency increment", {}, {}, fixed (1, " c/s") };
    controls["wob.rate"] = { &bench.wobRate, 0, 8, "Wobbulator modulation frequency" };
    controls["wob.depth"] = { &bench.wobDepth, 0, 8, "Wobbulator frequency deviation" };
    controls["wob.scan"] = { &bench.wobScan, 0, 60, "Wobbulator automatic scanning", {}, {}, fixed (1, " s") };
    controls["wob.shape"] = { &bench.wobShape, 0, 4, "Wobbulator modulation shape", {}, {}, [] (float v) { const char* n[] = { "earlier sine", "saw up", "saw down", "sine", "triangle" }; return juce::String (n[juce::jlimit (0, 4, juce::roundToInt (v))]); } };
    controls["wob.level"] = { &bench.wobLevel, 0, 1, "Wobbulator output" };
    controls["noise.on"] = { &bench.noiseOn, 0, 1, "White noise on" };
    controls["noise.level"] = { &bench.noiseLevel, 0, 1, "White noise output" };
    controls["gun.decay"] = { &bench.gunDecay, 0.05f, 4, "Gunfire decay", {}, {}, fixed (2, " s") };
    controls["gun.cutoff"] = { &bench.gunCutoff, 0, 1, "Gunfire distance (low-pass filter)", {}, {}, [] (float v) { return juce::String (juce::roundToInt (60 * std::pow (200.0, (double) v))) + " c/s"; } };
    controls["gun.rate"] = { &bench.gunRate, 0, 20, "Gunfire shots a second (0 is single)", {}, {}, fixed (1, "") };
    controls["gun.ricochet"] = { &bench.gunRicochet, 0, 1, "Gunfire ricochet" };
    controls["gun.level"] = { &bench.gunLevel, 0, 1, "Gunfire output" };
    // Treatments.
    const auto stepped = [] (auto list) { return [list] (float v) { const auto x = list[(size_t) juce::jlimit (0, (int) list.size() - 1, juce::roundToInt (v))]; return x > 0 ? juce::String (juce::roundToInt ((double) x)) + " c/s" : juce::String ("out"); }; };
    for (int i = 0; i < 2; ++i)
    {
        const auto n = juce::String (i + 1); const auto k = (size_t) i;
        controls["filter" + n + ".high"] = { &treat.high[k], 0, 9, "Filter " + n + " high-pass", {}, {}, stepped (treatments::highPass) };
        controls["filter" + n + ".low"] = { &treat.low[k], 0, 9, "Filter " + n + " low-pass", {}, {}, stepped (treatments::lowPass) };
        controls["ring" + n + ".pitch"] = { &treat.ringPitch[k], 0, 1, "Ring modulator " + n + " oscillator", {}, {}, [] (float v) { return juce::String (TreatmentControls::ringHz (v), 1) + " c/s"; } };
        controls["ring" + n + ".diodes"] = { &treat.diodes[k], 0, 1, "Ring modulator " + n + " diodes" };
        controls["ring" + n + ".level"] = { &treat.ringLevel[k], 0, 2, "Ring modulator " + n + " output" };
    }
    for (int b = 0; b < 8; ++b) controls["band" + juce::String (b + 1)] = { &treat.band[(size_t) b], 0, 1, "Octave filter " + juce::String (treatments::bandCentres[(size_t) b]) + " c/s" };
    for (int i = 0; i < 4; ++i) controls["mixer" + juce::String (i + 1)] = { &treat.mix[(size_t) i], 0, 1.5f, "Mixer " + juce::String (i + 1) };
    controls["bands.narrow"] = { &treat.narrow, 0, 1, "Octave filter: third-octave width" };
    controls["response.pitch"] = { &treat.responsePitch, 0, 1, "Response control frequency", {}, {}, [] (float v) { return juce::String (juce::roundToInt (TreatmentControls::responseHz (v))) + " c/s"; } };
    controls["response.gain"] = { &treat.responseGain, -18, 18, "Response control lift", {}, {}, fixed (1, " dB") };
    controls["shaper.drive"] = { &treat.shaperDrive, 0, 60, "Shaper drive", {}, {}, fixed (0, " dB") };
    controls["shaper.level"] = { &treat.shaperLevel, 0, 1, "Shaper output" };
    controls["limiter.gain"] = { &treat.limiterGain, 0, 36, "Limiter gain", {}, {}, fixed (0, " dB") };
    controls["limiter.recovery"] = { &treat.recovery, 0.02f, 3, "Limiter recovery", {}, {}, fixed (2, " s") };
    controls["palace.speed"] = { &treat.speed, 0, 1, "Crystal Palace speed", {}, {}, [] (float v) { return juce::String (TreatmentControls::turns (v), 2) + " turns/s"; } };
    controls["palace.reverse"] = { &treat.reverse, 0, 1, "Crystal Palace reverse" };
    controls["palace.run"] = { &treat.running, 0, 1, "Crystal Palace motor" };
    controls["palace.inertia"] = { &treat.inertia, 0.05f, 10, "Crystal Palace inertia", {}, {}, fixed (1, " s") };
    controls["palace.vane"] = { &treat.vane, 0.2f, 2, "Crystal Palace vane width" };
    controls["palace.gap"] = { &treat.gap, 0, 0.8f, "Crystal Palace gap between vanes" };
    controls["palace.tremolo"] = { &treat.tremolo, 0, 1, "Crystal Palace tremolo" };
    controls["palace.vibrato"] = { &treat.vibrato, 0, 10, "Crystal Palace vibrato", {}, {}, fixed (1, " ms") };
    controls["palace.level"] = { &treat.palaceLevel, 0, 1, "Crystal Palace output" };
    controls["palace.beats"] = { &treat.beats, 0, 6, "Crystal Palace beats per turn" };
    controls["stabiliser.shift"] = { &treat.shift, -1, 1, "PA stabiliser shift", {}, {}, [] (float v) { const double hz = TreatmentControls::shiftHz (v); return (hz > 0 ? "+" : "") + juce::String (hz, std::abs (hz) < 10 ? 2 : std::abs (hz) < 100 ? 1 : 0) + " c/s"; } };
    controls["stabiliser.fine"] = { &treat.shiftFine, -5, 5, "PA stabiliser fine shift", {}, {}, [] (float v) { return (v > 0 ? "+" : "") + juce::String (v, 2) + " c/s"; } };
    controls["stabiliser.direct"] = { &treat.shiftDirect, 0, 1, "PA stabiliser direct sound" };
    controls["stabiliser.trim"] = { &treat.shiftTrim, 0, 1, "PA stabiliser carrier trim" };
    controls["stabiliser.level"] = { &treat.shiftLevel, 0, 1, "PA stabiliser output" };
    controls["treat.monitor"] = { &treat.monitor, 0, 1, "Treatments monitor level" };
    controls["treat.untreated"] = { &treat.untreated, 0, 1, "Untreated sound" };
    controls["treat.hearInputs"] = { &treat.hearInputs, 0, 1, "Hear treated inputs" };
    for (int i = 0; i < sockets; ++i) controls["cord" + juce::String (i + 1)] = { &treat.cord[(size_t) i], 0, (float) (jacks - 1), "Cord " + juce::String (i + 1) };
    // Console.
    const auto faderText = [] (float v) { return v <= 0.002f ? juce::String ("off") : juce::String (ConsoleControls::decibels (v), 1) + " dB"; };
    for (int c = 0; c < ConsoleControls::channels; ++c)
    {
        const auto i = (size_t) c; const auto id = "channel" + juce::String (c + 1) + ".", name = "Channel " + juce::String (c + 1) + " ";
        controls[id + "source"] = { &desk.source[i], 0, (float) (jacks - 1), name + "source" };
        controls[id + "fader"] = { &desk.fader[i], 0, 1, name + "fader", {}, {}, faderText };
        controls[id + "echo"] = { &desk.echo[i], 0, 9, name + "echo mixture", {}, {}, fixed (0, "") };
        controls[id + "chain"] = { &desk.chain[i], 0, 1, name + "echo chain" };
        controls[id + "route"] = { &desk.route[i], 0, c < ConsoleControls::high ? 1.0f : 2.0f, name + "group" };
    }
    for (int g = 0; g < 3; ++g) controls["group" + juce::String (g + 1) + ".fader"] = { &desk.group[(size_t) g], 0, 1, "Group " + juce::String (g + 1) + " fader", {}, {}, faderText };
    for (int e = 0; e < 2; ++e)
    {
        controls["echo" + juce::String (e + 1) + ".fader"] = { &desk.echoReturn[(size_t) e], 0, 1, "Echo " + juce::String (e + 1) + " fader", {}, {}, faderText };
        controls["echo" + juce::String (e + 1) + ".device"] = { &desk.echoDevice[(size_t) e], 0, 2, "Echo " + juce::String (e + 1) + " device" };
    }
    controls["group1.to"] = { &desk.group1To, 0, 2, "Group 1 goes to" }; controls["main.fader"] = { &desk.main, 0, 1, "Main fader", {}, {}, faderText };
    controls["desk.tone"] = { &desk.tone, 0, 1, "Line-up tone" }; controls["desk.dim"] = { &desk.dim, 0, 1, "Loudspeaker dim" };
    controls["plate.time"] = { &desk.plateTime, 1, 5, "Plate reverberation time", {}, {}, fixed (1, " s") }; controls["plate.bass"] = { &desk.plateBass, 20, 500, "Plate bass cut", {}, {}, fixed (0, " c/s") };
    controls["drum.time"] = { &desk.drumTime, 0.06f, 0.6f, "Drum time to the last head", {}, {}, [] (float v) { return juce::String (juce::roundToInt (1000 * v)) + " ms"; } }; controls["drum.repeats"] = { &desk.drumRepeats, 0, 1.1f, "Drum repeats" };
    controls["room.time"] = { &desk.roomTime, 0.4f, 4, "Echo room reverberation time", {}, {}, fixed (1, " s") }; controls["room.distance"] = { &desk.roomDistance, 0, 1, "Echo room microphone distance" };
    // Eight-track.
    controls["eight.speed"] = { &eight.speed, 0, 40, "Eight-track speed", {}, {}, fixed (1, " ips") };
    for (int t = 0; t < EightTrack::tracks; ++t)
    {
        auto& d = eight.track[(size_t) t]; const auto id = "track" + juce::String (t + 1) + ".", name = "Eight-track, track " + juce::String (t + 1) + " ";
        controls[id + "input"] = { &d.inputGain, 0, 4, name + "record level" };
        controls[id + "level"] = { &d.level, 0, 1, name + "replay level" };
    }
    writerThread.startThread();
    reset();
}

void Studio::reset()
{
    stopMaster();
    laced = false;
    stopAudition();
    shelf.clear();
    lastRemoved.reset();
    for (auto& l : rackLevel) l = 0.8f;
    if (onReset) onReset();
    releaseKeys (true);
    bench.reset(); treat.reset(); cordsBefore.clear(); desk.reset(); consoleBefore.clear(); starting = 0;
    if (masterState != idle) { masterUnwanted = true; stopMasterTape(); }
    { size_t i = 0; for (double hz : scale (equal, bench.unitNow())) bench.oscillator[i++].tune (hz); }
    tuningBefore.clear();
    for (int i = 0; i < 3; ++i)
    {
        auto& d = decks[(size_t) i];
        d.record = false; d.transport = 0; d.semitones = 0; d.kind = philips; d.nominal = 15; d.inputGain = 1; d.level = 0.8f; d.echo = 0;
        d.erase = true; d.hearInput = false;
        d.source = (int) (i == 0 ? (inPlugin ? Source::inputs : Source::input1) : Source::machine1);
        d.follow = false; d.cueTime = d.cuePlace = 0; d.lost = {}; mendStand (i);
        d.undo.clear(); d.redo.clear();
        d.name = "Blank reel";
        d.markA = d.markB = 0;
        put (d, Strip::blank (reelInches));
        d.goTo = 0.0;
    }
    {
        // Ready for the monograph's method: a rhythm from machine 1 on track 1, each new part on 8, and 8 copied to the rest.
        auto& e = eight; auto& r = e.reel;
        e.speed = 15; e.eraseAll = false; e.undo.clear(); e.redo.clear(); e.wasPlaying = false;
        r.transport = 0; r.semitones = 0; r.nominal = 15; r.follow = false; r.cueTime = r.cuePlace = 0; r.markA = r.markB = 0; r.length = EightTrack::inches; r.goTo = 0.0;
        for (int t = 0; t < EightTrack::tracks; ++t)
        {
            auto& d = e.track[(size_t) t];
            d.record = false; d.inputGain = 1; d.level = 0.8f; d.lost = {}; d.undo.clear(); d.redo.clear(); d.name = {};
            d.source = (int) (t == 0 ? Source::machine1 : t < 7 ? Source::track8 : inPlugin ? Source::inputs : Source::input1);
            put (d, Strip::blank (EightTrack::inches));
        }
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
    {
        auto& e = eight; const double at = e.reel.place;
        e.reel.bench->prepare (sampleRate); e.reel.bench->setPosition (at + headGap);
        for (auto& t : e.track) t.bench->prepare (sampleRate);
        e.recording.fill (false); e.fading.fill (-1); e.still = 1 << 30;
        for (auto& o : e.out) o.fill (0);
    }
    preview.bench->prepare (sampleRate); preview.transport = (int) Transport::stop; previewHearing = 0; previewSilent = true;
    instruments.prepare (sampleRate);
    units.prepare (sampleRate); echoes.prepare (sampleRate); deskSnap = true; tonePhase = 0;
    masterBench->prepare (sampleRate); for (int m : { (int) wanted, (int) running, (int) stopping }) masterState.compare_exchange_strong (m, stopped);      // what is on it is kept
    for (auto& t : treatedBefore) t.fill (0);
    for (auto& h : heard) h.fill (0);
    for (auto& p : passed) p.fill (0);
    masterNow = 0;
}

// Following a host --------------------------------------------------------------------------------

void Studio::startSounds (double seconds)
{
    instruments.begin (seconds);
    units.begin(); echoes.begin(); deskSnap = true; tonePhase = 0;
    for (auto& t : treatedBefore) t.fill (0);
}

void Studio::beginRender()
{
    if (isRendering) endRender();
    for (auto& t : eight.track)
    {
        t.before.record = t.record;
        t.renderBench = std::make_unique<Bench> (size_t (96), 104729u * (uint32_t) (&t - eight.track.data() + 1));
        t.renderBench->prepare (rate);
        const juce::ScopedLock lock (stripLock);
        t.renderBench->load (t.strip);
    }
    eight.recording.fill (false); eight.fading.fill (-1); eight.still = 1 << 30;
    for (auto& o : eight.out) o.fill (0);
    for (auto* m : movers())
    {
        auto& d = *m;
        d.before = { d.place, d.transport, d.semitones, d.record };
        d.renderBench = std::make_unique<Bench>();
        d.renderBench->prepare (rate);
        {
            const juce::ScopedLock lock (stripLock);
            d.renderBench->load (d.strip);
        }
        d.renderBench->setPosition (d.before.place + headGap);
        d.followed = false; d.startIn = -1;
    }
    for (auto& h : heard) h.fill (0);
    for (auto& p : passed) p.fill (0);
    now = 0; snap = true; wasPlaying = false;
    startSounds (0);
    isRendering = renderingNow = true;
}
void Studio::endRender()
{
    if (! isRendering) return;
    isRendering = false;
    for (auto& t : eight.track) { t.renderBench.reset(); t.record = t.before.record; t.busy = t.bench->recording(); }
    eight.recording.fill (false); eight.fading.fill (-1); eight.still = 1 << 30;
    for (auto* m : movers())
    {
        auto& d = *m;
        d.renderBench.reset();
        d.transport = d.before.transport; d.semitones = d.before.semitones; d.record = d.before.record;
        d.place = d.before.place; d.busy = d.bench->recording();
        d.bench->setPosition (d.before.place + headGap);
        d.followed = false; d.startIn = -1;
    }
    startSounds (0);
    renderingNow = false; wasPlaying = false; snap = true;
}

void Studio::hostTime (bool playing, double seconds, int numSamples, bool rendering)
{
    const bool jumped = playing && wasPlaying && std::abs (seconds - nextSeconds) > 0.0005;
    // A second render may follow the first without a pause between them.
    if (rendering && (! isRendering || (playing && (! wasPlaying || jumped)))) beginRender();
    else if (! rendering) endRender();

    nowSeconds = seconds; hostSeconds = seconds;
    const bool started = playing && (! wasPlaying || jumped);
    // Known state at the start of the song, so that a render matches it. A loop in the song lets ringing notes ring on.
    if (playing && ! wasPlaying) { startSounds (seconds); snap = true; }
    for (size_t i = 0; i < 4; ++i)
    {
        auto& d = *movers()[i];
        const bool follow = d.follow && ! (laced && (i == 1 || i == 2));
        if (playing && follow && (started || ! d.followed))
        {
            const double past = seconds - d.cueTime;
            d.startIn = -1;
            if (past >= -0.5 / rate) startWithHost (d, juce::jmax (0.0, past));
            else { d.transport = (int) Transport::stop; d.startIn = (int64_t) std::llround (-past * rate); }
        }
        else if (d.followed && ! (playing && follow)) { d.transport = (int) Transport::stop; d.startIn = -1; }
        d.followed = playing && follow;
    }
    wasPlaying = playing; songRunning = playing;
    nextSeconds = seconds + (playing ? numSamples / rate : 0.0);
}

void Studio::startWithHost (Deck& d, double past)
{
    double at = d.cuePlace + past * d.ips();
    if (d.loop) at = std::fmod (at, juce::jmax (0.01, d.length.load()));
    else if (at >= d.length) { d.transport = (int) Transport::stop; return; }
    d.goTo.exchange (std::numeric_limits<double>::quiet_NaN());
    engine (d).begin (at + headGap, d.ips(), nowSeconds);
    d.transport = (int) Transport::play;
    if (&d == &eight.reel)
    {
        auto& e = eight;
        for (size_t t = 0; t < e.track.size(); ++t)
        {
            auto& x = e.track[t]; engine (x).begin (at, d.ips(), nowSeconds);
            e.recording[t] = x.record; if (x.record && ! isRendering) e.took[t] = true;
            e.fading[t] = -1; e.late[t] = 0; e.out[t].fill (0);
        }
        e.still = 0; snap = true;
        return;
    }
    const auto first = (size_t) (&d - decks.data());
    for (size_t m = first; m < (laced ? 3 : first + 1); ++m) { heard[m].fill (0); passed[m].fill (0); }
    snap = true;
}

void Studio::key (int deck, int note, bool down)
{
    auto& d = decks[laced ? 0 : (size_t) deck];
    if (d.record) return;
    if (! down) { d.transport = (int) Transport::stop; return; }
    const int n = note - 60;                             // middle C is the speed it was recorded at
    if (n < -24 || n > 12) return;
    d.semitones = (float) n;
    playFrom (deck, d.keyPlace);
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

BenchSettings Studio::soundSettings (int deck) const
{
    auto s = soundSettings();
    decks[(size_t) deck].machine().apply (s);
    return s;
}

bool Studio::setKind (int deck, int kind, double nominal, juce::String& why)
{
    auto& d = decks[(size_t) deck];
    if (d.record || d.busy || (laced && (decks[0].busy || decks[1].record || decks[2].record))) { why = "Stop recording before changing the machine"; return false; }
    kind = juce::jlimit (0, (int) kinds - 1, kind);
    d.nominal = (float) KindOfMachine::of (kind).nearestSpeed (nominal);
    d.kind = kind;
    changedSinceSave = true;
    return true;
}

void Studio::prepareSettings (int deck, BenchSettings& s, bool isLaced, int machines) const
{
    s = soundSettings (deck);               // one tape through all three goes by machine 1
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
    auto& b = engine (d);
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

/** Moves the tape and plays the tracks. This comes before anything they feed, so that a copy from track to track, even by way
    of a filter or the console, lies exactly beside the original. */
void Studio::runEight (int n)
{
    auto& e = eight; auto& reel = e.reel; auto& b = engine (reel);
    bool any = false; for (bool r : e.recording) any = any || r;
    // The tape cannot be wound elsewhere until a take is all on it.
    const double waits = any ? reel.goTo.exchange (std::numeric_limits<double>::quiet_NaN()) : std::numeric_limits<double>::quiet_NaN();
    reel.nominal = e.speed.load();
    auto s = soundSettings();
    s.trace = e.path.data();
    moveDeck (reel, s, rate, 0.5);
    if (double none = reel.goTo; ! std::isnan (waits) && std::isnan (none)) reel.goTo = waits;
    const float* silence[maxMachines] = {}; float* nowhere[maxMachines] = {};
    b.process (silence, nowhere, n, s);
    for (int i = 0; i <= n; ++i) e.path[(size_t) i] -= headGap * density;
    reel.place = b.positionInches() - headGap; reel.speed = b.speedIps();

    const bool rolling = e.path[0] != e.path[(size_t) n], playing = reel.transport == (int) Transport::play;
    e.still = rolling ? 0 : juce::jmin (1 << 30, e.still + n);
    const bool awake = e.still < (int) (0.5 * rate);       // until the amplifiers have settled
    s.trace = nullptr; s.path = e.path.data(); s.recordToReplay = 0; s.nominalIps = 15; s.wow = s.flutter = 0;
    for (size_t t = 0; t < e.track.size(); ++t)
    {
        auto& d = e.track[t]; auto& x = engine (d); auto& fading = e.fading[t];
        const bool wanted = d.record && playing;
        if (e.recording[t] && ! wanted && ! x.recording()) e.recording[t] = false;
        if (! wanted) fading = -1;
        else if (! e.recording[t])
        {
            // The head is about to change over from replay: fade the track first, so that it cannot click.
            if (fading < 0) fading = awake && d.hasSound ? (int) (0.006 * rate) : 0;
            if (fading == 0) { fading = -1; e.recording[t] = true; e.late[t] = -1; if (! isRendering) e.took[t] = true; }
        }
        d.busy = e.recording[t];
        if (e.recording[t]) { d.hasSound = true; e.out[t].fill (0); continue; }
        s.machine[0].replayGain = fading >= 0 ? 0.0f : 1.0f;
        float* to[maxMachines] = { e.out[t].data() };
        const bool plays = awake && d.hasSound;            // the others only take delivery of their tapes
        x.process (silence, to, plays ? n : 0, s);
        if (! plays) e.out[t].fill (0);
        if (isRendering) x.service();
        if (fading > 0) fading = juce::jmax (0, fading - n);
    }
}

void Studio::process (const float* const* in, int numIn, float* const* out, int numOut, int numSamples)
{
    const juce::ScopedNoDenormals noDenormals;
    const bool isLaced = laced;
    const float fade = 1.0f - std::exp (-1.0f / (0.01f * (float) rate));
    std::array<float, 3> inPeak {}, outPeak {}, rackPeak {};
    float masterPeak = 0, sourcePeak = 0;
    playEvents();
    auto sounds = bench.settings();
    auto treating = treat.settings();
    if (atOnce.exchange (false) && ! isRendering) snap = deskSnap = true;

    if (const int go = starting.exchange (0); go != 0 && ! isRendering)
    {
        if ((go >> 3) & 1) eight.reel.transport = (int) Transport::play;
        for (int m = 0; m < 3; ++m) if ((go >> m) & 1 && (m == 0 || ! isLaced)) decks[(size_t) m].transport = (int) Transport::play;
    }

    // Follow the cords and the console's switches once a block: which jacks are in use, and in what order things run.
    using W = Wiring; constexpr int channels = ConsoleControls::channels;
    const W wiring (treat, desk);
    const auto& order = wiring.order; const auto& cords = wiring.cords;
    uint64_t heardElsewhere = wiring.used | rackUses;
    for (auto& d : decks) heardElsewhere |= uint64_t (1) << d.source.load();
    for (auto& d : eight.track) heardElsewhere |= uint64_t (1) << d.source.load();
    sounds.tapped = (unsigned) (heardElsewhere >> (int) Source::oscillator1) & 0xfffu;
    const auto isUsed = [&] (Source x) { return wiring.isUsed (x); };

    // Faders. An echo follows its channel's group fader too, so that fading a group out takes its echo with it.
    const auto echoSettings = desk.settings();
    std::array<float, 3> groupTarget; for (size_t g = 0; g < 3; ++g) groupTarget[g] = ConsoleControls::gain (desk.group[g]);
    std::array<float, channels> directTarget {}, echoTarget {};
    for (size_t c = 0; c < (size_t) channels; ++c)
    {
        if (wiring.channel[c] == Source::none) continue;
        const float g = ConsoleControls::gain (desk.fader[c]); const auto [dryPart, echoPart] = ConsoleControls::mixture (wiring.step[c]); const int group = wiring.group[c];
        directTarget[c] = g * dryPart; echoTarget[c] = g * echoPart * (group >= 0 ? groupTarget[(size_t) group] : 1.0f) * (group == 0 && wiring.group1Goes > 0 ? groupTarget[(size_t) wiring.group1Goes] : 1.0f);
    }
    const float mainTarget = ConsoleControls::gain (desk.main), toneTarget = desk.tone >= 0.5f ? 0.398f : 0.0f;       // tone at 4 on the meter
    const std::array<float, 2> returnTarget { ConsoleControls::gain (desk.echoReturn[0]), ConsoleControls::gain (desk.echoReturn[1]) };

    // What feeds something else is not heard as well, unless its cord only closes a loop. Microphones are kept off the
    // loudspeakers in the app until asked for, wherever they have been.
    // Sounds played by hand are followed in the same way: they and microphones arrive late, as the player hears the tape late.
    enum { fromMicrophone = 1, byHand = 2 };
    std::array<bool, W::nodes> passedOn {}, microphone {}; std::array<int, W::nodes> carried {}; std::array<bool, 3> micOnTape {};
    for (int to = 0; to < W::nodes; ++to) for (int from = 0; from < W::nodes; ++from) if (((wiring.into[(size_t) to] >> from) & 1) && ! order.isLate (from, to)) passedOn[(size_t) from] = true;
    const auto carries = [&] (Source x) -> int
    {
        if (x == Source::input1 || x == Source::input2 || x == Source::inputs) return fromMicrophone;
        if (x >= Source::machine1 && x <= Source::machine3) return micOnTape[(size_t) x - (size_t) Source::machine1] ? fromMicrophone : 0;
        if (x == Source::keying || x == Source::gunfire || x == Source::allSources || (x >= Source::plugin1 && x <= Source::plugin3)) return byHand;
        const int node = W::nodeOf (x); return node >= 0 ? carried[(size_t) node] : 0;
    };
    for (int pass = 0; pass < 3; ++pass)                   // enough to follow it round through tape and back
    {
        for (int u : order.sequence)
        {
            int m = 0; const auto i = (size_t) u;
            for (int k = 0; k < sockets; ++k) if (const int unit = TreatmentControls::unitOf (k); u == (unit >= 0 ? unit : W::firstGroup + k - intoGroup1)) m |= carries (cords[(size_t) k]);
            for (size_t c = 0; c < (size_t) channels && u >= W::firstBus; ++c)
                if ((directTarget[c] > 0 && u == (wiring.group[c] >= 0 ? W::firstBus + wiring.group[c] : (int) W::mainOut)) || (echoTarget[c] > 0 && u == W::firstEcho + wiring.chain[c])) m |= carries (wiring.channel[c]);
            for (int from = W::firstBus; from < W::mainOut; ++from) if (u >= W::firstBus && ((wiring.into[i] >> from) & 1) && (from < W::firstGroup || from >= W::firstEcho || groupTarget[(size_t) (from - W::firstGroup)] > 0)) m |= carried[(size_t) from];
            carried[i] = m; microphone[i] = (m & fromMicrophone) != 0;
        }
        for (size_t m = 0; m < 3; ++m) micOnTape[m] = decks[m].record && ! decks[m].hearInput && (carries ((Source) decks[m].source.load()) & fromMicrophone) != 0;
    }
    const float untreated = treat.untreated;
    const bool trackTreated = isUsed (Source::input1) || isUsed (Source::input2) || isUsed (Source::inputs), mayHowl = ! inPlugin && treat.hearInputs < 0.5f;
    const bool muted = mayHowl && microphone[W::mainOut];
    speakerMuted = muted;
    std::array<float, channels> channelPeak {}; float deskPeak = 0;
    const float vuSpeed = 1 - std::exp (-1 / (0.065f * (float) rate)); int vuDone = 0;       // 99% of the way in 0.3 seconds
    std::array<float, (size_t) EightTrack::tracks> trackIn {}, trackOut {};

    for (int start = 0, n = 0; start < numSamples; start += n)
    {
        n = juce::jmin (chunk, numSamples - start);
        for (auto* d : movers())                           // machines waiting for their moment in the song
            if (d->startIn == 0) { d->startIn = -1; startWithHost (*d, 0); }
            else if (d->startIn > 0) n = (int) juce::jmin ((int64_t) n, d->startIn);
        for (auto* d : movers()) if (d->startIn > 0) d->startIn -= n;
        nowSeconds += n / rate;
        runEight (n);

        // The host may give the same memory for input and output, so keep what comes in.
        std::array<std::array<float, chunk>, 2> dry {};
        if (inPlugin)
            for (int c = 0; c < 2; ++c)
                if (const int from = juce::jmin (c, numIn - 1); from >= 0 && in[from] != nullptr) std::copy_n (in[from] + start, n, dry[(size_t) c].data());

        std::array<float*, sources::oscillators> singles; for (size_t i = 0; i < singles.size(); ++i) singles[i] = single[i].data();
        instruments.process (sounds, { made[1].data(), made[0].data(), made[2].data(), made[3].data(), made[4].data(), singles.data() }, n);
        std::array<float, chunk> together {};
        for (auto& x : made) for (int i = 0; i < n; ++i) together[(size_t) i] += x[(size_t) i];

        // The jackfield. Other machines arrive one chunk late (about 1 ms), as do treatments whose cord closes a loop.
        std::array<std::array<float, chunk>, 3> machine; std::array<std::array<float, chunk>, W::nodes> earlier; std::array<float, chunk> both {};
        for (int i = 0; i < n; ++i)
        {
            const auto then = (size_t) (now + i + 3 * chunk) % passed[0].size();
            for (size_t m = 0; m < 3; ++m) machine[m][(size_t) i] = passed[m][then];
            for (size_t u = 0; u < earlier.size(); ++u) earlier[u][(size_t) i] = treatedBefore[u][then];
        }
        const float* left = numIn > 0 && in[0] != nullptr ? in[0] + start : nullptr;
        const float* right = numIn > 1 ? (in[1] != nullptr ? in[1] + start : nullptr) : left;
        const bool pair = left != nullptr && right != nullptr;
        for (int i = 0; pair && i < n; ++i) both[(size_t) i] = 0.5f * (left[i] + right[i]);
        const auto jack = [&] (Source x, int intoUnit) -> const float*
        {
            switch (x)
            {
                case Source::none: case Source::count: return nullptr;
                case Source::input1: return left;
                case Source::input2: return numIn > 1 ? right : nullptr;
                case Source::inputs: return pair ? both.data() : nullptr;
                case Source::allSources: return together.data();
                default: break;
            }
            const auto at = [x] (Source first) { return (size_t) x - (size_t) first; };
            if (x <= Source::machine3) return machine[at (Source::machine1)].data();
            if (x <= Source::plugin3) { const auto* p = rackAudio[at (Source::plugin1)]; return p != nullptr ? p + start : nullptr; }
            if (x < Source::allSources) return made[at (Source::keying)].data();
            if (x >= Source::track1 && x <= Source::track8) return eight.out[at (Source::track1)].data();
            if (const int u = W::nodeOf (x); u >= 0) return intoUnit >= 0 && order.isLate (u, intoUnit) ? earlier[(size_t) u].data() : treated[(size_t) u].data();
            return single[at (Source::oscillator1)].data();
        };
        treating.transport = beat; treating.transport.ppq += start * beat.bpm / (60 * rate);
        for (int u : order.sequence)
        {
            auto& result = treated[(size_t) u];
            if (u >= treatments::units)
            {
                // The console. Every fader glides, so that none can click.
                std::array<float, chunk> sum {};
                const auto add = [&] (const float* from, float& gain, float target, float* peak = nullptr)
                {
                    if (deskSnap) gain = target;
                    if (from == nullptr || (gain == 0 && target == 0)) { gain = target; return; }
                    for (int i = 0; i < n; ++i) { gain += fade * (target - gain); if (std::abs (target - gain) < 1e-6f) gain = target; const float x = gain * from[i]; sum[(size_t) i] += x; if (peak != nullptr) *peak = juce::jmax (*peak, std::abs (x)); }
                };
                const auto node = [&] (int from) { return order.isLate (from, u) ? earlier[(size_t) from].data() : treated[(size_t) from].data(); };
                float one = 1;
                for (size_t c = 0; c < (size_t) channels; ++c)
                {
                    if (u == (wiring.group[c] >= 0 ? W::firstBus + wiring.group[c] : (int) W::mainOut)) add (jack (wiring.channel[c], u), directGain[c], directTarget[c], &channelPeak[c]);
                    if (u == W::firstEcho + wiring.chain[c]) add (jack (wiring.channel[c], u), echoGain[c], echoTarget[c], &channelPeak[c]);
                }
                if (u < W::firstGroup) { if (wiring.group1Goes > 0 && u == W::firstBus + wiring.group1Goes) add (node (W::firstGroup), one, 1); }
                else if (u < W::firstEcho) { const auto g = (size_t) (u - W::firstGroup); const auto back = cords[(size_t) intoGroup1 + g]; add (back == Source::none ? node (W::firstBus + (int) g) : jack (back, u), groupGain[g], groupTarget[g]); }
                else if (u < W::mainOut) { echoes.run (u - W::firstEcho, echoSettings, sum.data(), result.data(), n); continue; }
                else
                {
                    for (int g = wiring.group1Goes > 0 ? 1 : 0; g < 3; ++g) add (node (W::firstGroup + g), one, 1);
                    for (int e = 0; e < 2; ++e) add (node (W::firstEcho + e), returnGain[(size_t) e], returnTarget[(size_t) e]);
                    if (toneTarget > 0) for (int i = 0; i < n; ++i) { tonePhase += 1000 / rate; tonePhase -= std::floor (tonePhase); sum[(size_t) i] += toneTarget * (float) std::sin (2 * tape::pi * tonePhase); }
                    const auto before = sum; sum.fill (0); add (before.data(), mainGain, mainTarget);
                    for (int i = 0; i < n; ++i) { const float a = std::abs (sum[(size_t) i]); deskPeak = juce::jmax (deskPeak, a); deskAverage += vuSpeed * (a - deskAverage); }
                    vuDone += n;
                }
                for (int i = 0; i < n; ++i) result[(size_t) i] = overload (sum[(size_t) i], 4.0f);
                continue;
            }
            std::array<const float*, 16> ends {};
            size_t e = 0;
            for (int k = 0; k < sockets; ++k) if (TreatmentControls::unitOf (k) == u) ends[e++] = jack (cords[(size_t) k], u);
            units.run (u, treating, ends.data(), treated[(size_t) u].data(), n);
        }
        for (size_t u = 0; u < treated.size(); ++u) for (int i = 0; i < n; ++i) treatedBefore[u][(size_t) (now + i) % treatedBefore[u].size()] = treated[u][(size_t) i];
        deskSnap = false;
        runMasterTape (n);
        for (int j = (int) Source::keying; j < jacks; ++j) if (jackOut[(size_t) j] != nullptr) if (const auto* p = jack ((Source) j, -1)) std::copy_n (p, n, jackOut[(size_t) j] + start);

        // The eight-track's recording heads, now that everything which could feed them has run.
        for (size_t t = 0; t < eight.track.size(); ++t)
        {
            auto& d = eight.track[t]; const auto src = (Source) d.source.load(); const float gain = d.inputGain;
            const float* from = src == EightTrack::jack ((int) t) ? nullptr : jack (src, -1);
            std::array<float, chunk> feed {};
            for (int i = 0; from != nullptr && i < n; ++i) { feed[(size_t) i] = gain * from[i]; trackIn[t] = juce::jmax (trackIn[t], std::abs (feed[(size_t) i])); }
            if (! eight.recording[t]) continue;
            if (eight.late[t] < 0)
            {
                const int what = inPlugin ? 0 : carries (src);
                eight.late[t] = juce::jlimit (0, Bench::longestLate, (what != 0 ? eight.outputDelay.load() : 0) + ((what & fromMicrophone) != 0 ? eight.inputDelay.load() : 0));
            }
            auto s = soundSettings();
            s.path = eight.path.data(); s.recordToReplay = 0; s.nominalIps = 15; s.wow = s.flutter = 0; s.lateBy = eight.late[t];
            s.sound.hissDb += 3;                           // each track is as wide as half of a quarter-inch tape
            auto& ms = s.machine[0]; ms.record = d.record && eight.reel.transport == (int) Transport::play; ms.erase = eight.hasEraseHead ((int) t); ms.replayGain = 0;
            const float* ip[maxMachines] = { feed.data() }; float* op[maxMachines] = {};
            auto& b = engine (d); b.process (ip, op, n, s);
            if (isRendering) b.service();
        }

        // What each record amplifier is plugged into.
        std::array<bool, 3> live {};
        for (size_t m = 0; m < 3; ++m)
        {
            const auto src = (Source) decks[m].source.load();
            const float gain = decks[m].inputGain;
            const float* from = src == (Source) ((int) Source::machine1 + (int) m) ? nullptr : jack (src, -1);
            live[m] = src == Source::input1 || src == Source::input2 || src >= Source::plugin1;                // includes both inputs together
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
            { const auto t = (Transport) d.transport.load(); s.stand = ! isRendering && hasStand (deck) && (t == Transport::play || t == Transport::reverse) && canFiddle(); s.standPull = d.standPull; s.standBroken = d.standBroken; }
            moveDeck (d, s, rate, isLaced ? 2.0 * s.machineSpacing + 1 : 0.5);
            const float* ip[maxMachines] = {}; float* op[maxMachines] = {};
            for (int m = 0; m < machines; ++m)
            {
                ip[m] = feeds[(size_t) (deck + m)].data();
                op[m] = heard[(size_t) (deck + m)].data();
            }
            auto& b = engine (d);
            b.process (ip, op, n, s);
            if (isRendering) b.service();                // no other thread can keep up with a render
            for (int m = 0; m < machines; ++m)
            {
                auto& x = decks[(size_t) (deck + m)];
                x.place = b.positionInches() - headGap - m * s.machineSpacing;
                x.speed = b.speedIps();
                x.busy = b.recording();
            }
        }

        for (size_t m = 0; m < 3; ++m) for (int i = 0; i < n; ++i) passed[m][(size_t) (now + i) % passed[m].size()] = heard[m][(size_t) i];
        now += n;
        for (size_t m = 0; m < 3; ++m) if (replayOut[m] != nullptr) std::copy_n (heard[m].data(), n, replayOut[m] + start);

        // Monitor. While recording from a microphone the replay is kept off the loudspeakers, to avoid howl;
        // from a plugin, because the plugin itself is already heard.
        std::array<float, 3> target {};
        for (size_t m = 0; m < 3; ++m)
        {
            const auto t = (Transport) decks[isLaced ? 0 : m].transport.load();
            const bool winding = t == Transport::windBack || t == Transport::windOn;
            const bool howl = ! inPlugin && decks[m].record && live[m] && ! decks[m].hearInput;
            target[m] = howl ? 0.0f : decks[m].level * (winding ? 0.1f : 1.0f) * (isUsed ((Source) ((int) Source::machine1 + (int) m)) ? untreated : 1.0f);
        }
        std::array<float, (size_t) EightTrack::tracks> trackTarget;
        {
            const auto t = (Transport) eight.reel.transport.load(); const bool winding = t == Transport::windBack || t == Transport::windOn;
            for (size_t k = 0; k < trackTarget.size(); ++k) trackTarget[k] = eight.track[k].level * (winding ? 0.1f : 1.0f) * (isUsed (EightTrack::jack ((int) k)) ? untreated : 1.0f);
        }
        const auto dryTarget = [&] (Source x) { return isUsed (x) || (x >= Source::keying && x <= Source::gunfire && isUsed (Source::allSources)) ? untreated : 1.0f; };
        std::array<float, treatments::units> unitTarget {};
        for (size_t u = 0; u < unitTarget.size(); ++u) unitTarget[u] = passedOn[u] || (microphone[u] && mayHowl) ? 0.0f : treat.monitor.load();
        const float deskTarget = passedOn[W::mainOut] || muted ? 0.0f : 1.0f, dimTarget = desk.dim >= 0.5f && ! inPlugin ? 0.1f : 1.0f;
        if (snap)
        {
            hearing = target; eight.hearing = trackTarget; masterNow = master; directNow = direct; sourcesHearing = bench.monitor; unitHearing = unitTarget; deskHearing = deskTarget; dimNow = dimTarget;
            for (int j = 0; j < jacks; ++j) dryHearing[(size_t) j] = dryTarget ((Source) j);
            dryHearing[(size_t) Source::inputs] = trackTreated ? untreated : 1.0f;
            snap = false;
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
                if (separateOut[m] != nullptr) separateOut[m][start + i] = overload (x * masterNow, 0.98f);
                else sum += x;
            }
            for (size_t t = 0; t < trackTarget.size(); ++t)
            {
                auto& h = eight.hearing[t]; h += fade * (trackTarget[t] - h);
                const float y = eight.out[t][(size_t) i]; trackOut[t] = juce::jmax (trackOut[t], std::abs (y)); sum += h * y;
            }
            sourcesHearing += fade * (bench.monitor - sourcesHearing);
            for (int j = (int) Source::keying; j <= (int) Source::gunfire; ++j)
            {
                auto& h = dryHearing[(size_t) j]; h += fade * (dryTarget ((Source) j) - h);
                sum += sourcesHearing * h * made[(size_t) (j - (int) Source::keying)][(size_t) i];
            }
            deskHearing += fade * (deskTarget - deskHearing); sum += deskHearing * treated[W::mainOut][(size_t) i];
            for (size_t u = 0; u < unitHearing.size(); ++u) { unitHearing[u] += fade * (unitTarget[u] - unitHearing[u]); sum += unitHearing[u] * treated[u][(size_t) i]; }
            sourcePeak = juce::jmax (sourcePeak, std::abs (together[(size_t) i]));
            for (size_t k = 0; k < 3; ++k)
            {
                rackHearing[k] += fade * (rackLevel[k] - rackHearing[k]);
                if (rackAudio[k] == nullptr) continue;
                auto& h = dryHearing[(size_t) Source::plugin1 + k]; h += fade * (dryTarget ((Source) ((int) Source::plugin1 + (int) k)) - h);
                const float x = rackHearing[k] * h * rackAudio[k][start + i];
                rackPeak[k] = juce::jmax (rackPeak[k], std::abs (x));
                sum += x;
            }
            masterNow += fade * (master - masterNow);
            mix[(size_t) i] = overload (sum * masterNow, 0.98f);
            masterPeak = juce::jmax (masterPeak, std::abs (mix[(size_t) i]));
        }
        for (int i = 0; inPlugin && i < n; ++i)
        {
            directNow += fade * (direct - directNow);
            auto& h = dryHearing[(size_t) Source::inputs]; h += fade * ((trackTreated ? untreated : 1.0f) - h);
            for (auto& x : dry) x[(size_t) i] *= directNow * h;
        }
        std::array<float, chunk> speaker; for (int i = 0; i < n; ++i) { dimNow += fade * (dimTarget - dimNow); if (std::abs (dimTarget - dimNow) < 1e-6f) dimNow = dimTarget; speaker[(size_t) i] = mix[(size_t) i] * dimNow; }      // recordings are not dimmed
        if (isRendering) { preview.transport = (int) Transport::stop; previewHearing = 0; previewSilent = true; twangs = 0; twangAge = -1; }
        else
        {
            // A tape played from the shelf: for the ear only, so it joins after everything that can be recorded.
            const bool sounding = preview.transport == (int) Transport::play || previewHearing > 0;
            auto s = soundSettings(); moveDeck (preview, s, rate, 0.5);
            s.startSeconds = 1e-4;                         // no swoop, which would hide how a short sound begins
            std::array<float, chunk> played {}; const float* silence[maxMachines] = {}; float* to[maxMachines] = { played.data() };
            preview.bench->process (silence, to, sounding ? n : 0, s);
            const float quick = 1.0f - std::exp (-1.0f / (0.003f * (float) rate)), aim = preview.transport == (int) Transport::play ? 1.0f : 0.0f;
            for (int i = 0; sounding && i < n; ++i)
            {
                previewHearing += quick * (aim - previewHearing);
                speaker[(size_t) i] = overload (speaker[(size_t) i] + previewHearing * masterNow * dimNow * played[(size_t) i], 0.98f);
            }
            if (aim == 0 && previewHearing < 1e-3f) { previewHearing = 0; previewSilent = true; }

            // The spring of a loop stand giving way: in the room, and so on no tape.
            if (twangs.exchange (0) > 0) { twangAge = 0; twangPhase = 0; }
            if (songRunning) twangAge = -1;
            for (int i = 0; twangAge >= 0 && i < n; ++i)
            {
                const double t = (double) twangAge++ / rate;
                twangPhase += 2 * pi * (175 + 340 * std::exp (-11 * t) + 14 * std::exp (-3 * t) * std::sin (2 * pi * 21 * t)) / rate;
                const double y = std::exp (-4.5 * t) * std::sin (twangPhase) + 0.5 * std::exp (-7 * t) * std::sin (2.76 * twangPhase) + 0.3 * std::exp (-12 * t) * std::sin (5.4 * twangPhase);
                speaker[(size_t) i] = overload (speaker[(size_t) i] + (float) (0.22 * (1 - std::exp (-900 * t)) * y) * masterNow * dimNow, 0.98f);
                if (t > 2) twangAge = -1;
            }
        }
        for (int c = 0; c < numOut; ++c)
            if (out[c] != nullptr)
                for (int i = 0; i < n; ++i) out[c][start + i] = speaker[(size_t) i] + (inPlugin && c < 2 ? dry[(size_t) c][(size_t) i] : 0.0f);

        const juce::SpinLock::ScopedTryLockType lock (masterLock);
        if (lock.isLocked() && activeWriter != nullptr)
        {
            const float* only[] = { mix.data() };
            activeWriter->write (only, n);
        }
    }

    const auto hold = [&] (std::atomic<float>& meter, float peak)
    { meter = juce::jmax (peak, meter.load() * std::exp (-(float) numSamples / (0.35f * (float) rate))); };
    for (size_t m = 0; m < 3; ++m) { hold (decks[m].inputMeter, inPeak[m]); hold (decks[m].outputMeter, outPeak[m]); hold (rackMeter[m], rackPeak[m]); }
    for (size_t t = 0; t < trackIn.size(); ++t) { hold (eight.track[t].inputMeter, trackIn[t]); hold (eight.track[t].outputMeter, trackOut[t]); }
    for (size_t c = 0; c < (size_t) channels; ++c) hold (channelMeter[c], channelPeak[c]);
    hold (deskMeter, deskPeak);
    if (vuDone < numSamples) deskAverage *= std::exp (-(float) (numSamples - vuDone) / (0.065f * (float) rate));
    if (deskAverage < 1e-6f) deskAverage = 0;
    deskVu = deskAverage * juce::MathConstants<float>::halfPi;
    hold (masterMeter, masterPeak); hold (sourceMeter, sourcePeak);
    int lit = 0;
    for (int c = 0; c < sources::circuits; ++c) if (instruments.sounding (c)) lit |= 1 << c;
    soundingNow = lit;
    palaceAngle = units.palaceAngle(); palaceSpeed = units.palaceSpeed();
}

/** The fourth machine: always records the console, at 15 ips. */
void Studio::runMasterTape (int n)
{
    int state = masterState;
    if (state == idle || isRendering) return;
    auto& b = *masterBench; auto s = soundSettings();
    if (state == wanted) { b.begin (0, 15, 0); if (! masterState.compare_exchange_strong (state, running)) return; state = running; }
    s.machine[0].record = state == running; s.drive = state == running || state == stopping ? Drive::play : Drive::stop;
    const float* in[] = { treated[Wiring::mainOut].data(), nullptr, nullptr }; float* out[] = { nullptr, nullptr, nullptr };
    b.process (in, out, n, s);
    if (state == running) masterSeconds = b.positionInches() / 15;
    if (state == running && b.positionInches() > masterInches - 15) masterState.compare_exchange_strong (state, stopping);
    if (state == stopping && ! b.recording()) masterState.compare_exchange_strong (state, stopped);
}

// Message thread ----------------------------------------------------------------------------------

void Studio::put (Deck& d, const Strip& s)
{
    { const juce::ScopedLock lock (stripLock); d.strip = s; }
    d.length = s.lengthInches();
    d.loop = s.isLoop();
    d.hasSound = s.usedLength() > 0;
    d.needsLoad = true;
    ++d.generation;
    d.markA = juce::jlimit (0.0, s.lengthInches(), d.markA);
    d.markB = juce::jlimit (0.0, s.lengthInches(), d.markB);
    if (d.bench->load (s)) d.needsLoad = false;
}

std::vector<Deck*> Studio::tapes()
{
    std::vector<Deck*> all; for (auto& d : decks) all.push_back (&d); for (auto& t : eight.track) all.push_back (&t);
    return all;
}

/** Housekeeping for one tape. wanted: it is being recorded on. */
void Studio::fetch (Deck& d, bool wanted)
{
    d.bench->service();
    if (d.needsLoad && d.bench->load (d.strip)) d.needsLoad = false;

    // Fetch what has been recorded: a few times a second while running, then once at the end.
    if (auto s = d.bench->takeSnapshot())
    {
        { const juce::ScopedLock lock (stripLock); d.strip = *s; }
        ++d.generation;
        d.asked = false;
        if (d.askedFinal) d.recorded = d.askedFinal = false;
    }
    if (wanted) d.recorded = true;
    ++d.sinceAsked;
    const bool finished = ! wanted && ! d.busy;
    if (d.recorded && ! d.asked && ! d.needsLoad && (finished || d.sinceAsked > 8) && d.bench->requestSnapshot())
    {
        d.asked = true; d.askedFinal = finished; d.sinceAsked = 0;
    }
}

void Studio::tick()
{
    if (masterState != idle) masterBench->service();
    if (masterState == stopped && masterBench->requestSnapshot()) masterState = taken;
    if (masterState == taken)
        if (const auto t = masterBench->takeSnapshot())
        {
            const auto used = juce::jmin (t->length(), (int64_t) (masterSeconds * 15 * density));        // silence at the end was recorded too
            if (! masterUnwanted && used > 0)
            {
                const auto name = freshName ("Master"); putOnShelf (t->piece (0, used, 90, 90), name, "Recorded from the console");
                if (onMasterTape) onMasterTape (name);
            }
            masterState = idle;
        }
    for (size_t i = 0; i < 3; ++i)
    {
        auto& d = decks[i];
        d.keyPlace = juce::jmin (d.markA, d.markB);
        bool wanted = d.record;
        if (laced && i == 0) wanted = wanted || decks[1].record || decks[2].record;
        fetch (d, wanted);
    }
    preview.bench->service();
    if (renderingNow) return;
    startAudition();
    // However the tape came to stop, nothing may be left ready to record over the take when it is played back.
    const bool playing = eight.reel.transport == (int) Transport::play;
    if (eight.wasPlaying && ! playing) for (auto& t : eight.track) t.record = false;
    eight.wasPlaying = playing;
    for (int t = 0; t < EightTrack::tracks; ++t)
    {
        auto& d = eight.track[(size_t) t];
        const bool taking = eight.took[(size_t) t].exchange (false) || d.busy;
        if (taking)
        {
            if (! d.recorded) { remember (d, "Record"); noteTrack (t); d.lost = {}; }
            d.askedFinal = false;                          // a new take began before the last was fetched
        }
        fetch (d, taking);
    }
}

// Eight-track -------------------------------------------------------------------------------------

void Studio::moveEight (Transport t)
{
    if (t != Transport::play) for (auto& d : eight.track) d.record = false;
    eight.reel.transport = (int) t;
}
bool Studio::armTrack (int t, bool on, juce::String& why)
{
    auto& d = eight.track[(size_t) t];
    if (on && d.needsLoad) { why = "The tape is still being laced up."; return false; }
    if (on && d.source == 0) { why = "Choose what track " + juce::String (t + 1) + " records first."; return false; }
    d.record = on;
    return true;
}
void Studio::noteTrack (int t)
{
    eight.redo.clear(); eight.undo.push_back (t);
    if (eight.undo.size() > (size_t) (undoLimit * EightTrack::tracks)) eight.undo.erase (eight.undo.begin());
}
void Studio::changeTrack (int t, const Strip& s, const juce::String& what)
{
    auto& d = eight.track[(size_t) t];
    remember (d, what); noteTrack (t); d.lost = {}; put (d, s);
}
bool Studio::wipeTrack (int t)
{
    if (! isTrackFree (t)) return false;
    changeTrack (t, Strip::blank (EightTrack::inches), "Wipe");
    return true;
}
bool Studio::trackToShelf (int t)
{
    const auto& d = eight.track[(size_t) t]; const auto [a, b] = selection (eight.reel); const auto used = d.strip.usedLength();
    if (! isTrackFree (t) || used == 0) return false;
    const bool marked = b - a >= 0.01; const double from = marked ? a : 0, to = marked ? b : (double) used / density;
    putOnShelf (d.strip.piece (inches (from), inches (to), 90, 90), freshName ("Track " + juce::String (t + 1) + " copy"), "From the eight-track, track " + juce::String (t + 1) + ", " + juce::String (from, 2) + " to " + juce::String (to, 2) + " in");
    return true;
}
bool Studio::shelfToTrack (int index, int t)
{
    if (! isTrackFree (t) || ! juce::isPositiveAndBelow (index, (int) shelf.size()) || shelf[(size_t) index].lost.isNotEmpty()) return false;
    const auto& d = eight.track[(size_t) t]; const auto total = inches (EightTrack::inches), at = inches (selection (eight.reel).first);
    auto piece = edits::opened (shelf[(size_t) index].strip);
    if (at + piece.length() > total) piece = piece.piece (0, total - at, 90, 90);
    if (piece.length() == 0) return false;
    changeTrack (t, Strip::join (Strip::join (d.strip.piece (0, at, 90, 90), piece), d.strip.piece (at + piece.length(), total, 90, 90)), "Lay down");
    return true;
}
bool Studio::undoEight()
{
    while (! eight.undo.empty())
    {
        const int t = eight.undo.back(); auto& d = eight.track[(size_t) t];
        if (! isFree (d)) return false;
        eight.undo.pop_back();
        if (stepBack (d)) { eight.redo.push_back (t); return true; }
    }
    return false;
}
bool Studio::redoEight()
{
    while (! eight.redo.empty())
    {
        const int t = eight.redo.back(); auto& d = eight.track[(size_t) t];
        if (! isFree (d)) return false;
        eight.redo.pop_back();
        if (stepForward (d)) { eight.undo.push_back (t); return true; }
    }
    return false;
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

void Studio::lace (Deck& d, const Strip& s, const juce::String& name)
{
    const bool track = std::any_of (eight.track.begin(), eight.track.end(), [&d] (const Deck& t) { return &t == &d; }); const auto total = inches (EightTrack::inches);
    put (d, ! track ? s : s.length() < total ? Strip::join (s, Strip::blank ((double) (total - s.length()) / density)).piece (0, total, 90, 90) : s.piece (0, total, 90, 90));
    d.name = name; d.undo.clear(); d.redo.clear(); d.lost = {}; d.markA = d.markB = 0;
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

bool Studio::undo (int deck) { return canEdit (deck) && stepBack (decks[(size_t) deck]); }
bool Studio::redo (int deck) { return canEdit (deck) && stepForward (decks[(size_t) deck]); }
bool Studio::stepBack (Deck& d)
{
    if (d.undo.empty()) return false;
    auto s = d.undo.back(); d.undo.pop_back();
    d.redo.push_back ({ d.strip, s.what });
    put (d, s.strip);
    changedSinceSave = true;
    return true;
}
bool Studio::stepForward (Deck& d)
{
    if (d.redo.empty()) return false;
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
    if (shelf[(size_t) index].id == previewId) stopAudition();
    lastRemoved = std::make_unique<ShelfTape> (shelf[(size_t) index]);
    shelf.erase (shelf.begin() + index);
    changedSinceSave = true;
}
bool Studio::audition (int index, juce::String& why)
{
    if (! juce::isPositiveAndBelow (index, (int) shelf.size())) { why = "Choose a tape on the shelf first"; return false; }
    const auto& t = shelf[(size_t) index];
    if (t.lost.isNotEmpty()) { why = t.name + " is missing"; return false; }
    if (t.strip.usedLength() == 0) { why = t.name + " is blank"; return false; }
    if (renderingNow) { why = "Wait for the export to finish"; return false; }
    stopAudition();
    previewNext = std::make_unique<Strip> (t.strip); previewId = t.id;
    startAudition();
    return true;
}
void Studio::stopAudition()
{
    preview.transport = (int) Transport::stop;
    previewNext.reset(); previewId = 0; previewReady = false;
}
/** Each step waits for the audio thread, so tick() carries on with it. */
void Studio::startAudition()
{
    if (previewNext != nullptr && previewSilent)
    {
        put (preview, *previewNext); previewNext.reset(); previewReady = true;
        if (! preview.strip.isLoop()) preview.length = (double) preview.strip.usedLength() / density;       // not the blank tape after it
    }
    if (preview.needsLoad && preview.bench->load (preview.strip)) preview.needsLoad = false;
    if (previewReady && ! preview.needsLoad)
    {
        previewReady = false; previewSilent = false;
        preview.goTo = -0.3;                               // 20 ms early, to fade in before the sound
        preview.transport = (int) Transport::play;
    }
    else if (previewId != 0 && previewNext == nullptr && ! previewReady && preview.transport == (int) Transport::stop) previewId = 0;      // it ran out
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
    activeWriter = masterWriter.get(); writingMaster = true;
    return true;
}
void Studio::stopMaster()
{
    { const juce::SpinLock::ScopedLockType lock (masterLock); activeWriter = nullptr; }
    masterWriter.reset(); writingMaster = false;
}

bool Studio::canFiddle() const
{
    if (renderingNow || songRunning || writingMaster || isMasterTapeRunning()) return false;
    for (auto& d : decks) if (d.record || d.busy) return false;
    for (auto& t : eight.track) if (t.record || t.busy) return false;
    return true;
}
void Studio::breakStand (int deck) { auto& d = decks[(size_t) deck]; if (! d.standBroken.exchange (true)) ++twangs; d.standPull = 0; }
void Studio::mendStand (int deck) { auto& d = decks[(size_t) deck]; d.standBroken = false; d.standPull = 0; d.standWear = 0; }

// Projects: a folder holding project.xml and one 32-bit WAV per tape, at 96 kHz (= 15 ips).

std::vector<float> Studio::soundOn (const Strip& s)
{
    const auto used = s.usedLength();
    return used == 0 ? std::vector<float>() : (used == s.length() ? s : s.piece (0, used, 90, 90)).samples();
}
bool Studio::writeRaw (const juce::File& file, const std::vector<float>& x, juce::String& error)
{
    const auto w = wavWriter (file, 96000, 32, error);
    return w != nullptr && writeAll (*w, x, error);
}
bool Studio::readStrip (const juce::File& folder, const juce::XmlElement& xml, Strip& s, juce::String& error)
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
    for (auto* d : tapes()) if (d->record || d->recorded) { error = "Stop recording before saving."; return false; }
    if (masterState != idle) { error = "Stop the master tape before saving."; return false; }
    if (! folder.createDirectory()) { error = "Could not create " + folder.getFullPathName(); return false; }

    if (! lostTapes().isEmpty()) { error = "Some tapes are missing. Find them, or replace them, before saving."; return false; }

    // New names each time, so a failed save never damages the last good one.
    const auto stamp = juce::Time::getCurrentTime().formatted ("%Y%m%d-%H%M%S-") + juce::String (juce::Time::getMillisecondCounter() % 1000);
    juce::XmlElement xml ("radiophonicStudio");
    const auto write = [&] (juce::XmlElement& e, const juce::String& role, const Strip& s, juce::String& why)
    {
        const auto x = soundOn (s);
        e.setAttribute ("length", juce::String (s.length()));
        e.setAttribute ("loop", s.isLoop());
        if (x.empty()) return true;
        const auto name = role + "-" + stamp + ".wav";
        e.setAttribute ("file", name);
        return writeRaw (folder.getChildFile (name), x, why);
    };
    if (! toXml (xml, write, error)) return false;
    if (! xml.writeTo (folder.getChildFile ("project.xml"))) { error = "Could not write the project file."; return false; }

    // Only now remove tapes left by earlier saves of this project, recognised by our own naming.
    for (auto& f : folder.findChildFiles (juce::File::findFiles, false, "*.wav"))
    {
        const auto name = f.getFileName();
        const auto ours = name.containsOnly ("abcdefghijklmnopqrstuvwxyz0123456789-.") && (name.startsWith ("machine") || name.startsWith ("shelf") || name.startsWith ("track"))
                       && name.fromFirstOccurrenceOf ("-", false, false).length() >= 21;
        if (ours && ! name.contains (stamp)) f.deleteFile();
    }
    changedSinceSave = false;
    return true;
}

bool Studio::open (const juce::File& folder, juce::String& error)
{
    const auto xml = juce::parseXML (folder.getChildFile ("project.xml"));
    if (xml == nullptr) { error = "There is no Radiophonic Studio project in that folder."; return false; }

    // Every tape must be there: check before touching the current session.
    std::vector<Strip> found;
    for (auto* e : xml->getChildIterator())
        if (isTape (*e)) { found.emplace_back(); if (! readStrip (folder, *e, found.back(), error)) return false; }
    size_t n = 0;
    return fromXml (*xml, [&] (const juce::XmlElement&, Strip& s) { s = found[n++]; return true; }, error);
}

bool Studio::toXml (juce::XmlElement& xml, const WriteTape& write, juce::String& error) const
{
    xml.setAttribute ("version", 1);
    xml.setAttribute ("laced", laced.load());
    xml.setAttribute ("tapeSound", tapeSound.load());
    for (auto& [id, c] : controls)
    {
        auto* e = xml.createNewChildElement ("control");
        e->setAttribute ("id", id); e->setAttribute ("value", c.value->load());
    }
    const auto add = [&] (juce::XmlElement& e, const juce::String& role, const Strip& s, const juce::String& lost)
    {
        if (lost.isEmpty()) return write (e, role, s, error);
        e.setAttribute ("length", juce::String (s.length())); e.setAttribute ("loop", s.isLoop()); e.setAttribute ("file", lost);
        return true;
    };
    for (int i = 0; i < 3; ++i)
    {
        auto& d = decks[(size_t) i];
        auto* e = xml.createNewChildElement ("machine");
        e->setAttribute ("name", d.name); e->setAttribute ("nominal", d.nominal.load()); e->setAttribute ("kind", d.kind.load()); e->setAttribute ("source", d.source.load());
        e->setAttribute ("erase", d.erase.load()); e->setAttribute ("hearInput", d.hearInput.load());
        e->setAttribute ("markA", d.markA); e->setAttribute ("markB", d.markB);
        e->setAttribute ("follow", d.follow.load()); e->setAttribute ("cueTime", d.cueTime.load()); e->setAttribute ("cuePlace", d.cuePlace.load());
        if (! add (*e, "machine" + juce::String (i + 1), d.strip, d.generation == d.lostGeneration ? d.lost : juce::String())) return false;
    }
    int n = 0;
    for (auto& s : shelf)
    {
        auto* e = xml.createNewChildElement ("shelf");
        e->setAttribute ("name", s.name); e->setAttribute ("notes", s.notes);
        if (! add (*e, "shelf" + juce::String (++n), s.strip, s.lost)) return false;
    }
    {
        auto* e = xml.createNewChildElement ("eight"); const auto& r = eight.reel;
        e->setAttribute ("eraseAll", eight.eraseAll.load()); e->setAttribute ("markA", r.markA); e->setAttribute ("markB", r.markB);
        e->setAttribute ("follow", r.follow.load()); e->setAttribute ("cueTime", r.cueTime.load()); e->setAttribute ("cuePlace", r.cuePlace.load());
    }
    n = 0;
    for (auto& d : eight.track)
    {
        auto* e = xml.createNewChildElement ("track");
        e->setAttribute ("name", d.name); e->setAttribute ("source", d.source.load());
        if (! add (*e, "track" + juce::String (++n), d.strip, d.generation == d.lostGeneration ? d.lost : juce::String())) return false;
    }
    for (auto& o : bench.oscillator)
    {
        auto* e = xml.createNewChildElement ("oscillator");
        e->setAttribute ("label", o.label);
    }
    if (onSave) onSave (xml);
    return true;
}

bool Studio::fromXml (const juce::XmlElement& xml, const ReadTape& read, juce::String& error)
{
    if (! xml.hasTagName ("radiophonicStudio")) { error = "This is not a Radiophonic Studio project."; return false; }
    std::vector<std::pair<Strip, juce::String>> machines, tracks;
    std::deque<ShelfTape> newShelf;
    const auto fetch = [&] (const juce::XmlElement& e, Strip& s, juce::String& lost)
    {
        if (read (e, s)) return true;
        const auto length = e.getStringAttribute ("length").getLargeIntValue();
        lost = e.getStringAttribute ("file");
        if (length <= 0 || length > (int64_t) (density * 200000) || lost.isEmpty()) { error = "The project is damaged."; return false; }
        s = Strip::blank ((double) length / density);
        if (e.getBoolAttribute ("loop")) s = s.looped();
        return true;
    };
    for (auto* e : xml.getChildIterator())
        if (e->hasTagName ("machine")) { machines.emplace_back(); if (! fetch (*e, machines.back().first, machines.back().second)) return false; }
        else if (e->hasTagName ("track")) { tracks.emplace_back(); if (! fetch (*e, tracks.back().first, tracks.back().second)) return false; }
        else if (e->hasTagName ("shelf"))
        {
            newShelf.push_back ({ e->getStringAttribute ("name"), e->getStringAttribute ("notes"), {}, {} });
            if (! fetch (*e, newShelf.back().strip, newShelf.back().lost)) return false;
        }
    if (machines.size() != 3 || tracks.size() > (size_t) EightTrack::tracks) { error = "The project is damaged."; return false; }

    reset();
    stopAudition();
    shelf = std::move (newShelf);
    saturation = 1; flutter = 0.0004f; bench.wobShape = 0;       // for projects saved before these could be set
    for (auto* e : xml.getChildWithTagNameIterator ("control"))
        if (const auto c = controls.find (e->getStringAttribute ("id")); c != controls.end())
            *c->second.value = juce::jlimit (c->second.low, c->second.high, (float) e->getDoubleAttribute ("value"));
    size_t i = 0;
    for (auto* e : xml.getChildWithTagNameIterator ("oscillator")) if (i < bench.oscillator.size()) bench.oscillator[i++].label = e->getStringAttribute ("label").substring (0, 40);
    i = 0;
    for (auto* e : xml.getChildWithTagNameIterator ("machine"))
    {
        auto& d = decks[i];
        d.name = e->getStringAttribute ("name"); d.kind = juce::jlimit (0, (int) kinds - 1, e->getIntAttribute ("kind", philips));      // not in older projects
        d.nominal = (float) d.machine().nearestSpeed (e->getDoubleAttribute ("nominal", 15));
        d.source = juce::jlimit (0, jacks - 1, e->getIntAttribute ("source"));
        d.erase = e->getBoolAttribute ("erase", true); d.hearInput = e->getBoolAttribute ("hearInput");
        d.follow = e->getBoolAttribute ("follow"); d.cueTime = e->getDoubleAttribute ("cueTime"); d.cuePlace = juce::jmax (0.0, e->getDoubleAttribute ("cuePlace"));
        put (d, machines[i].first);
        d.lost = machines[i].second; d.lostGeneration = d.generation;
        d.markA = juce::jlimit (0.0, d.strip.lengthInches(), e->getDoubleAttribute ("markA"));
        d.markB = juce::jlimit (0.0, d.strip.lengthInches(), e->getDoubleAttribute ("markB"));
        d.keyPlace = juce::jmin (d.markA, d.markB);
        ++i;
    }
    if (const auto* e = xml.getChildByName ("eight"))      // not in older projects
    {
        auto& r = eight.reel; const auto place = [e] (const char* id) { return juce::jlimit (0.0, EightTrack::inches, e->getDoubleAttribute (id)); };
        eight.eraseAll = e->getBoolAttribute ("eraseAll"); r.markA = place ("markA"); r.markB = place ("markB");
        r.follow = e->getBoolAttribute ("follow"); r.cueTime = e->getDoubleAttribute ("cueTime"); r.cuePlace = place ("cuePlace");
    }
    i = 0;
    for (auto* e : xml.getChildWithTagNameIterator ("track"))
    {
        auto& d = eight.track[i]; auto s = tracks[i].first; const auto total = inches (EightTrack::inches);
        d.name = e->getStringAttribute ("name").substring (0, 40); d.source = juce::jlimit (0, jacks - 1, e->getIntAttribute ("source"));
        if (s.isLoop()) s = edits::opened (s);
        if (s.length() < total) s = Strip::join (s, Strip::blank ((double) (total - s.length()) / density)); else if (s.length() > total) s = s.piece (0, total, 90, 90);
        put (d, s); d.lost = tracks[i].second; d.lostGeneration = d.generation;
        ++i;
    }
    tapeSound = xml.getBoolAttribute ("tapeSound", true);
    laced = xml.getBoolAttribute ("laced");
    if (onOpen) onOpen (xml);
    changedSinceSave = false;
    return true;
}

juce::StringArray Studio::lostTapes() const
{
    juce::StringArray names;
    for (auto& d : decks) if (d.lost.isNotEmpty() && d.generation == d.lostGeneration) names.add (d.name);
    for (auto& d : eight.track) if (d.lost.isNotEmpty() && d.generation == d.lostGeneration) names.add ("8-track " + juce::String ((int) (&d - eight.track.data()) + 1));
    for (auto& s : shelf) if (s.lost.isNotEmpty()) names.add (s.name);
    return names;
}
int Studio::findLost (const juce::File& folder)
{
    int found = 0;
    const auto look = [&] (const Strip& blank, const juce::String& lost, Strip& s)
    {
        juce::XmlElement e ("tape"); juce::String why;
        e.setAttribute ("length", juce::String (blank.length())); e.setAttribute ("loop", blank.isLoop()); e.setAttribute ("file", lost);
        return readStrip (folder, e, s, why);
    };
    for (auto* d : tapes())
        if (Strip s; d->lost.isNotEmpty() && d->generation == d->lostGeneration && look (d->strip, d->lost, s)) { d->lost = {}; put (*d, s); ++found; }
    for (auto& t : shelf)
        if (Strip s; t.lost.isNotEmpty() && look (t.strip, t.lost, s)) { t.lost = {}; t.strip = s; ++found; }
    if (found > 0) changedSinceSave = true;
    return found;
}
