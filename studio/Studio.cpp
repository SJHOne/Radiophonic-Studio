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
    s.wobbulator.on = wobOn >= 0.5f; s.wobbulator.hz = wobHz(); s.wobbulator.rate = pick (sources::wobbleRates, wobRate);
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
    wobOn = 0; wobDial = 0.45f; wobFine = 0; wobRate = 4; wobDepth = 4; wobScan = 0; wobLevel = 0.4f; noiseOn = 0; noiseLevel = 0.2f;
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
    monitor = 0.8f; untreated = 0; hearInputs = 0;
}

juce::String Studio::jackName (Source s, bool plugin)
{
    static const char* names[] = { "Nothing", "Input 1", "Input 2", "Machine 1", "Machine 2", "Machine 3", "Plugin 1", "Plugin 2", "Plugin 3", "Inputs 1+2", "Keying unit", "Oscillators", "Wobbulator",
                                   "White noise", "Gunfire", "All sources", "Filter 1", "Filter 2", "Octave filter", "Response", "Ring mod 1", "Ring mod 2", "Shaper", "Limiter", "Crystal Palace", "Mixer" };
    if (plugin && s == Source::input1) return "Track left";
    if (plugin && s == Source::input2) return "Track right";
    if (plugin && s == Source::inputs) return "Track";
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
        controls[id + "echo"]  = { &d.echo, 0, 1.3f, label + "echo feedback" };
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
    controls["treat.monitor"] = { &treat.monitor, 0, 1, "Treatments monitor level" };
    controls["treat.untreated"] = { &treat.untreated, 0, 1, "Untreated sound" };
    controls["treat.hearInputs"] = { &treat.hearInputs, 0, 1, "Hear treated inputs" };
    for (int i = 0; i < sockets; ++i) controls["cord" + juce::String (i + 1)] = { &treat.cord[(size_t) i], 0, (float) (jacks - 1), "Cord " + juce::String (i + 1) };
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
    releaseKeys (true);
    bench.reset(); treat.reset(); cordsBefore.clear();
    { size_t i = 0; for (double hz : scale (equal, bench.unitNow())) bench.oscillator[i++].tune (hz); }
    tuningBefore.clear();
    for (int i = 0; i < 3; ++i)
    {
        auto& d = decks[(size_t) i];
        d.record = false; d.transport = 0; d.semitones = 0; d.nominal = 15; d.inputGain = 1; d.level = 0.8f; d.echo = 0;
        d.erase = true; d.hearInput = false;
        d.source = (int) (i == 0 ? (inPlugin ? Source::inputs : Source::input1) : Source::machine1);
        d.follow = false; d.cueTime = d.cuePlace = 0; d.lost = {};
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
    instruments.prepare (sampleRate);
    units.prepare (sampleRate);
    for (auto& t : treatedBefore) t.fill (0);
    for (auto& h : heard) h.fill (0);
    for (auto& p : passed) p.fill (0);
    masterNow = 0;
}

// Following a host --------------------------------------------------------------------------------

void Studio::startSounds (double seconds)
{
    instruments.begin (seconds);
    units.begin();
    for (auto& t : treatedBefore) t.fill (0);
}

void Studio::beginRender()
{
    if (isRendering) endRender();
    for (auto& d : decks)
    {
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
    isRendering = true;
}
void Studio::endRender()
{
    if (! isRendering) return;
    isRendering = false;
    for (auto& d : decks)
    {
        d.renderBench.reset();
        d.transport = d.before.transport; d.semitones = d.before.semitones; d.record = d.before.record;
        d.place = d.before.place; d.busy = d.bench->recording();
        d.bench->setPosition (d.before.place + headGap);
        d.followed = false; d.startIn = -1;
    }
    startSounds (0);
    wasPlaying = false; snap = true;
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
    if (playing && ! wasPlaying) startSounds (seconds);
    for (size_t i = 0; i < 3; ++i)
    {
        auto& d = decks[i];
        const bool follow = d.follow && ! (laced && i > 0);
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
    wasPlaying = playing;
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

    // Follow the cords once a block: which jacks are in use, and in what order the treatments run.
    std::array<Source, sockets> cords;
    std::array<unsigned, treatments::units> into {};
    uint64_t used = 0;                                     // plugged into a treatment, as bits
    for (int k = 0; k < sockets; ++k)
    {
        const auto c = cords[(size_t) k] = treat.plugged (k);
        if (c == Source::none) continue;
        used |= uint64_t (1) << (int) c;
        if (isTreatment (c)) into[(size_t) TreatmentControls::unitOf (k)] |= 1u << ((int) c - (int) Source::filter1);
    }
    const treatments::Order order (into);
    uint64_t wanted = used | rackUses;
    for (auto& d : decks) wanted |= uint64_t (1) << d.source.load();
    sounds.tapped = (unsigned) (wanted >> (int) Source::oscillator1) & 0xfffu;
    // A treatment that feeds another is not heard as well, unless its cord only closes a loop. Treated microphones are
    // kept off the loudspeakers in the app until asked for.
    std::array<bool, treatments::units> passedOn {}, microphone {};
    for (int u : order.sequence)
        for (int k = 0; k < sockets; ++k)
        {
            if (TreatmentControls::unitOf (k) != u) continue;
            const auto c = cords[(size_t) k];
            if (c == Source::input1 || c == Source::input2 || c == Source::inputs) microphone[(size_t) u] = true;
            if (! isTreatment (c)) continue;
            const int from = (int) c - (int) Source::filter1;
            microphone[(size_t) u] = microphone[(size_t) u] || microphone[(size_t) from];
            if (! order.isLate (from, u)) passedOn[(size_t) from] = true;
        }
    const auto isUsed = [&] (Source x) { return ((used >> (int) x) & 1) != 0; };
    const float untreated = treat.untreated;
    const bool trackTreated = isUsed (Source::input1) || isUsed (Source::input2) || isUsed (Source::inputs);

    for (int start = 0, n = 0; start < numSamples; start += n)
    {
        n = juce::jmin (chunk, numSamples - start);
        for (auto& d : decks)                              // machines waiting for their moment in the song
            if (d.startIn == 0) { d.startIn = -1; startWithHost (d, 0); }
            else if (d.startIn > 0) n = (int) juce::jmin ((int64_t) n, d.startIn);
        for (auto& d : decks) if (d.startIn > 0) d.startIn -= n;
        nowSeconds += n / rate;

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
        std::array<std::array<float, chunk>, 3> machine; std::array<std::array<float, chunk>, treatments::units> earlier; std::array<float, chunk> both {};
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
            if (x <= Source::mixer) { const auto u = at (Source::filter1); return intoUnit >= 0 && order.isLate ((int) u, intoUnit) ? earlier[u].data() : treated[u].data(); }
            return single[at (Source::oscillator1)].data();
        };
        treating.transport = beat; treating.transport.ppq += start * beat.bpm / (60 * rate);
        for (int u : order.sequence)
        {
            std::array<const float*, 16> ends {};
            size_t e = 0;
            for (int k = 0; k < sockets; ++k) if (TreatmentControls::unitOf (k) == u) ends[e++] = jack (cords[(size_t) k], u);
            units.run (u, treating, ends.data(), treated[(size_t) u].data(), n);
        }
        for (size_t u = 0; u < treated.size(); ++u) for (int i = 0; i < n; ++i) treatedBefore[u][(size_t) (now + i) % treatedBefore[u].size()] = treated[u][(size_t) i];
        for (int j = (int) Source::keying; j < jacks; ++j) if (jackOut[(size_t) j] != nullptr) if (const auto* p = jack ((Source) j, -1)) std::copy_n (p, n, jackOut[(size_t) j] + start);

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
        const auto dryTarget = [&] (Source x) { return isUsed (x) || (x >= Source::keying && x <= Source::gunfire && isUsed (Source::allSources)) ? untreated : 1.0f; };
        std::array<float, treatments::units> unitTarget {};
        for (size_t u = 0; u < unitTarget.size(); ++u) unitTarget[u] = passedOn[u] || (microphone[u] && ! inPlugin && treat.hearInputs < 0.5f) ? 0.0f : treat.monitor.load();
        if (snap)
        {
            hearing = target; masterNow = master; directNow = direct; sourcesHearing = bench.monitor; unitHearing = unitTarget;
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
            sourcesHearing += fade * (bench.monitor - sourcesHearing);
            for (int j = (int) Source::keying; j <= (int) Source::gunfire; ++j)
            {
                auto& h = dryHearing[(size_t) j]; h += fade * (dryTarget ((Source) j) - h);
                sum += sourcesHearing * h * made[(size_t) (j - (int) Source::keying)][(size_t) i];
            }
            for (size_t u = 0; u < treated.size(); ++u) { unitHearing[u] += fade * (unitTarget[u] - unitHearing[u]); sum += unitHearing[u] * treated[u][(size_t) i]; }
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
        for (int c = 0; c < numOut; ++c)
            if (out[c] != nullptr)
                for (int i = 0; i < n; ++i) out[c][start + i] = mix[(size_t) i] + (inPlugin && c < 2 ? dry[(size_t) c][(size_t) i] : 0.0f);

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
    hold (masterMeter, masterPeak); hold (sourceMeter, sourcePeak);
    int lit = 0;
    for (int c = 0; c < sources::circuits; ++c) if (instruments.sounding (c)) lit |= 1 << c;
    soundingNow = lit;
    palaceAngle = units.palaceAngle(); palaceSpeed = units.palaceSpeed();
}

// Message thread ----------------------------------------------------------------------------------

void Studio::put (Deck& d, const Strip& s)
{
    { const juce::ScopedLock lock (stripLock); d.strip = s; }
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
        d.keyPlace = juce::jmin (d.markA, d.markB);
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
    for (auto& d : decks) if (d.record || d.recorded) { error = "Stop recording before saving."; return false; }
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
    if (xml == nullptr) { error = "There is no Radiophonic Studio project in that folder."; return false; }

    // Every tape must be there: check before touching the current session.
    std::vector<Strip> tapes;
    for (auto* e : xml->getChildIterator())
        if (e->hasTagName ("machine") || e->hasTagName ("shelf")) { tapes.emplace_back(); if (! readStrip (folder, *e, tapes.back(), error)) return false; }
    size_t n = 0;
    return fromXml (*xml, [&] (const juce::XmlElement&, Strip& s) { s = tapes[n++]; return true; }, error);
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
        e->setAttribute ("name", d.name); e->setAttribute ("nominal", d.nominal.load()); e->setAttribute ("source", d.source.load());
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
    std::vector<std::pair<Strip, juce::String>> machines;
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
        else if (e->hasTagName ("shelf"))
        {
            newShelf.push_back ({ e->getStringAttribute ("name"), e->getStringAttribute ("notes"), {}, {} });
            if (! fetch (*e, newShelf.back().strip, newShelf.back().lost)) return false;
        }
    if (machines.size() != 3) { error = "The project is damaged."; return false; }

    reset();
    shelf = std::move (newShelf);
    saturation = 1; flutter = 0.0004f;                   // for projects saved before these could be set
    for (auto* e : xml.getChildWithTagNameIterator ("control"))
        if (const auto c = controls.find (e->getStringAttribute ("id")); c != controls.end())
            *c->second.value = juce::jlimit (c->second.low, c->second.high, (float) e->getDoubleAttribute ("value"));
    size_t i = 0;
    for (auto* e : xml.getChildWithTagNameIterator ("oscillator")) if (i < bench.oscillator.size()) bench.oscillator[i++].label = e->getStringAttribute ("label").substring (0, 40);
    i = 0;
    for (auto* e : xml.getChildWithTagNameIterator ("machine"))
    {
        auto& d = decks[i];
        d.name = e->getStringAttribute ("name"); d.nominal = e->getDoubleAttribute ("nominal", 15) < 11 ? 7.5f : 15.0f;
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
    for (auto& d : decks)
        if (Strip s; d.lost.isNotEmpty() && d.generation == d.lostGeneration && look (d.strip, d.lost, s)) { d.lost = {}; put (d, s); ++found; }
    for (auto& t : shelf)
        if (Strip s; t.lost.isNotEmpty() && look (t.strip, t.lost, s)) { t.lost = {}; t.strip = s; ++found; }
    if (found > 0) changedSinceSave = true;
    return found;
}
