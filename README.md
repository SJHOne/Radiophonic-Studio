# Radiophonic Studio

A software version of the BBC Radiophonic Workshop's 1963-68 tape rooms.
Research, design and phases: `E:\Claude\Ideas\radiophonic-workshop-studio.md`

**State:** phases 0 to 7 are built: tape bench, sound sources, treatments, jackfield, console and echo. They work as an app, which
can use VST3 plugins, and as two plugins for Cubase. The eight-track (phase 8), and artwork, manual and installer (phase 9), are still to come.

- **App:** double-click `Radiophonic Studio.bat`.
- **Cubase:** close it and double-click `Install plugins for Cubase.bat`. Do this again after every build. If Cubase is still open, it copies nothing and waits.

There are four pages, **TAPE**, **SOUNDS**, **TREAT** and **CONSOLE**; the buttons are at the top right, and Tab steps through them.

## First session
1. Machine 1 is set to **Input 1**. Press **REC**, make a sound, press **STOP**. Its replay is muted
   while recording from an input, so loudspeakers do not howl; tick **Hear rec** if you use headphones.
2. Drag the tape in the editing block, or a reel, to rock the sound past the green replay head (P).
3. Press **A** at the sound, then **Q** to move the mark to the silence just before it. Move **B** past the end.
4. **C** copies A to B to the shelf. Set **Varispeed** and press **D** to dub it to the shelf at a new pitch.
5. Build a tune: select machine 2, make a blank reel with **More**, then pick each dub and press **J** to join it on.
   Mark the whole tune and press **L** for a loop.
6. Echo: lace a tape on machine 1, tick **One tape through all three**, and turn up **Echo** on any machine.
   Each Echo knob feeds that machine's replay head back to machine 1's record head, so machine 1 must be recording.
   Above 100% it runs away.
7. **REC MASTER** records everything you hear to a WAV file.

## Keys
Tab next page. The rest work on the **TAPE** page; on the others only Space, R, 1-3 and the Ctrl keys do. In Cubase, Space and Enter stay with Cubase.

Space play/stop, R record, 1-3 choose machine, A and B mark, Q A to silence, N set B one note after A,
Enter play from A, C copy, X cut out, L loop, D dub at speed, J join on, Ctrl+Z / Ctrl+Y undo and redo, Ctrl+S save.

## Plugins
Three slots at the lower right hold VST3 instruments or effects.
1. Press **Load a plugin** and choose one. The first time, it is tried in a separate process, so a faulty plugin
   cannot take the app down. Loading an instrument also points the MIDI keyboard at it, if the keyboard was off.
2. To record it, choose it in a tape machine's source menu and press **REC**. You hear the plugin itself through its
   **Level** knob; the tape is muted while recording unless **Hear rec** is ticked.
3. For an effect, choose what goes into it: an input, a tape machine, a sound source, a treatment or another plugin. Then record the effect on
   another machine. A machine reaches an effect one audio block late (about 5 ms at 256 samples).

Plugins and their settings are saved with the project. If one is missing when a project opens, its settings are
kept. Plugins are heard and recorded in mono. MIDI knobs not tied to the bench go to the plugin being played.

## Sound sources
Press **SOUNDS**. The MIDI keyboard then plays the keying unit, unless it was already playing something else.

- **Twelve oscillators**, laid out like a Jason AG-10. The dial runs backwards, as on the original. Hold Ctrl while dragging for
  fine tuning, or click the reading and type `440` or `C#4+20`. **KEYED** sounds only through the keying unit; **STEADY** sounds all the time.
  **MARK** changes the width of a square wave, and **Edge**, at the foot of the page, makes all of them softer or sharper. Double-click the white strip to write a label.
- **Keying unit.** Lever: attack. Knob: decay, from 0.2 to 5 seconds, then hold. **Let go** ends held notes.
  - It starts as the second unit with all twelve keys. *As built*: only eight circuits, on the white keys. *First unit*: twelve keys, decay only, with a click.
  - The tuning menu sets a piano, Pythagorean or just scale, and can go back to the tuning before.
  - **Every octave** lets keys in other octaves play the same oscillators. The real unit had one octave.
- **Wobbulator**: one turn of the dial covers 20 to 20,000 c/s. **Scan** sweeps the whole range by itself.
- **Gunfire**: hold **FIRE** with **Rapid** turned up for a machine gun. A low **Distance** setting sounds far away.

To record, press **REC** beside a machine at the foot of the page. The source menu on the tape bench can choose one source alone.
While recording in the app you hear the source itself; tick **Hear rec** on the machine to hear the tape too, for echo.
In Cubase you hear both, so turn **Monitor** at the foot of the page down to hear only tape.

## Treatments and jackfield
Press **TREAT**. Outputs are the upper rows of jacks and inputs the lower ones.
- **Plugging:** drag from one jack to another, or click one and then the other. Click a plugged input to take the cord out.
  Right-click a jack for a list. Point at a jack to pick out its own cords. **CORDS BACK** undoes the last change of cord.
  An output can feed any number of inputs; an input takes one cord, so use the **Mixer** to join sounds.
- **To tape:** plug a treatment into **Rec 1**, **2** or **3**, then press **REC** at the foot of the page.
- **Hearing:** a sound plugged into a treatment is no longer heard directly; **Untreated** brings the original back.
  In the app, treated inputs are silent until you press **MICS MUTED**, because a microphone may howl. Use headphones.
- **Loops:** cords may go round in a circle, best through the Mixer. The cord marked LOOP carries its sound about 1 ms late.
  Above unity a loop howls, but it cannot grow without limit.
- **Set-ups** has ready-made patches: Dalek voice, oscillators round the Crystal Palace, two bands of noise, and tape repeats.

The units: two filters with nine cut-offs each way, response control, octave (or third-octave) filter, two ring modulators,
square-wave shaper, limiter, mixer, and the Crystal Palace, which steps round sixteen inputs. An empty Crystal Palace input carries
on the sound before it. **Locked to** turns it in time with the song in Cubase, or with the tempo box in the app.

## Console and echo
Press **CONSOLE**. Nothing is plugged in at first, and everything is heard as before. **PLUGGING > Normal plugging** connects
the machines, inputs and sound sources; or press a name strip above a fader to choose. What is plugged into the console is then
heard only through it.
- **Channels:** 1 to 8 go by group 1 (they are meant for the eight-track, but take anything), 9 to 19 by group 2 or 3, and 20 straight to
  the main fader. The switch above each fader changes this. The white line on a fader is the line-up mark: no change in level.
- **Echo:** the small knob is the ten-position mixture switch, from all direct (0) to all echo (9). **E1/E2** chooses the echo.
  Two of the three devices can be used at once: a **plate**, a **drum** with seven heads, and an echo **room**.
- **Groups through a treatment:** in normal plugging, group 2 passes through Filter 1 and group 3 through Filter 2. To use something else, plug
  **Group 2** (console out) into a treatment and the treatment into **Group 2** (back into groups) on the jackfield. If a group goes silent, look there.
- **Remote start:** **CUE** winds the machines marked **WITH ALL** to their mark A, and **START ALL** starts them at exactly the same moment.
- **Master tape:** **REC** records the main output on to a fourth machine, for up to ten minutes. Press **STOP** and it is on the tape shelf.
  (**REC MASTER** at the top is different: it records everything you hear to a WAV file.) Autosave covers a master once it is on the shelf.
  Stop the master tape before saving the project.
- **Microphones** (app only): opening a microphone's fader mutes the loudspeaker, as it might howl. With headphones on, press **MICS MUTED**.
- **Tone and dim:** **TONE** sends 1,000 c/s through the main fader. **DIM** (app only) turns the loudspeaker down 20 dB; recordings are not changed.
- **Meter:** line-up tone reads 4; aim for peaks of 6. Every fader can be tied to a MIDI fader with a right-click.

## In Cubase
Close Cubase and double-click `Install plugins for Cubase.bat`. There are two plugins:
- **Radiophonic Studio**, an insert effect: records the track it is on, and makes tape echo.
- **Radiophonic Studio Instrument**: plays tapes from MIDI, with a separate output for each machine. It has no audio input.

**In time with the song:** at the lower right, tick **Machine 1 starts with the song**. To line a sound up, put mark A on it,
put Cubase's cursor where it belongs, and press **A at cursor**. The tape finds its place wherever you start.

**Recording a track:** set the machine's source to **Track**, press **REC**, tick **starts with the song**, and play.
Press **STOP** on the machine before editing. **Direct** is the track's own sound; turn it down to hear only tape.

**Echo:** as above, tick **One tape through all three** and turn up **Echo**. A reel lasts five minutes at 15 ips. For a
longer song, put a loop on machine 1, longer than twice the spacing plus 4 inches.

**Rendering:** an export uses copies of the tapes, always starting the same way. Repeated exports are identical and
never change your tapes. Playing in real time with **REC** on does record.

**Where tapes are kept:** `Documents\Radiophonic Studio\Cubase tapes`. The song holds only their names, so **back this folder up**,
or press **Tapes** to keep them in the song's own folder. If tapes go missing, **Tapes** can look for them.
Nothing is deleted from the folder automatically, because older versions of a song may still need it.

Knobs and faders can be automated; cords, switches, what is plugged into the console and **Locked to** cannot. **Save** and **Open** in the plugin exchange projects with the app.

## Tape sound
The knobs along the top set the character of every machine. Double-click one for its standard setting.
- **Hiss:** laid on the tape as it is recorded, so it builds up with each dub. Fully down is off.
- **Saturation:** 0% is none and 100% is the standard tape. Higher settings squash and distort loud sounds sooner,
  and make them quieter; quiet sounds keep their level. Also laid on in recording.
- **Wow** (slow drift) and **Flutter** (fast shake): heard whenever a tape moves, in recording and playing.
- **Tape sound** turns all of these off at once, and the tape's dullness too.

**MIDI:** right-click any knob to tie it to a MIDI knob. "Keys play 1" makes the keyboard set machine 1's speed
and play from A; middle C is the original pitch, two octaves down to one octave up.

## Projects in the app
A project is a folder with `project.xml` and one WAV per tape. Undo history is not saved, and splices become
part of the recording.

**Autosave:** while there is unsaved work, the app keeps a safety copy, renewed every minute, even during a take. It never
changes your own project. If the app or the computer stops unexpectedly, the next start offers to bring the work back;
press **Save** to keep it. Saving, or choosing **Discard**, removes the copy. The **REC MASTER** recording is a separate file
and is not part of it. Copies are kept in `%LOCALAPPDATA%\Radiophonic Studio\Autosave`. In Cubase there is no autosave of our own:
Cubase's auto save includes the plugin.

## Code
- `dsp/` tape engine, plain C++17, no JUCE: `Pages.h`, `Strip.h` (tape and splicing), `Resample.h` (speed, head losses),
  `Sound.h` (equalisation, saturation, hiss), `Bench.h` (up to three machines on one tape)
- `dsp/Sources.h` oscillators, keying units, wobbulator, noise and gunfire
- `dsp/Echo.h` plate, drum and room; the console itself is in `Studio::process`, with `Wiring` working out what feeds what
- `dsp/Treatments.h` the treatments, and the order to run them in; `dsp/crystal/` the Crystal Palace, copied unchanged from its own project
- `studio/` three machines, shelf, edits, undo and files, with no interface; shared by the app and the plugins (`Edits.h` cutting and joining, `TapeStore.h` the plugins' tape files)
- `studio/Autosave.h` the app's safety copies; they reuse the plugin's tape files named after their contents
- `host/` the plugin rack, app only
- `ui/` the four pages; `app/` audio, MIDI and window; `plugin/` the VST3 effect and instrument
- `tests/` engine, workflow and interface tests, window snapshots, audio demo

## Build and test (PowerShell)
    $bin = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
    & "$bin\cmake.exe" -S . -B build/full -G "Visual Studio 17 2022" -A x64
    & "$bin\cmake.exe" --build build/full --config Release --parallel
    & "$bin\ctest.exe" --test-dir build/full -C Release -j8

Close the app before building, or its file is locked. The first build downloads JUCE 9.0.7. There are 46 test groups; add `-R console`, for example,
to run only those with that word in their name. Both plugins should also pass pluginval at strictness 10; there is a copy in
`E:\Claude\CrystalPalace\tools\pluginval`.

To check the audio interface, playing only silence and keeping nothing:
`"Radiophonic Studio.exe" --check-audio C:\full\path\report.txt`

## Rules for using the engine
- One control thread loads tapes, takes snapshots and calls `Bench::service()` about every 50 ms.
- The sound sources advance on a clock counted from `begin()`, so renders do not depend on block size.
- Treatments restart whenever the song starts, and rest when nothing is plugged in. `Studio::process` runs them in cord order; only a cord that closes a loop is late, by one 64-sample chunk.
- New jacks (`Source`) and sockets (`Socket`) also go at the end of their lists, because projects save them as numbers. New features must start
  "not in use", so that older projects sound the same.
- New automatable knobs go at the end of the list in `plugin/Processor.h`.
- The audio thread only calls `process()`, `setPosition()` and `begin()`.
- In the app, `Rack` runs the plugins and then `Studio`; it holds a slot's lock while its plugin runs.
- A loaded tape waits until recording stops before it is swapped in.
