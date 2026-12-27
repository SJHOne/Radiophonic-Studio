# Radiophonic Studio

<img width="1652" height="1114" alt="image" src="https://github.com/user-attachments/assets/2fb3545e-8f73-489c-9fe9-d3057c851721" />

A software version of the BBC Radiophonic Workshop's 1963-68 tape rooms.
Research, design and phases: `E:\Claude\Ideas\radiophonic-workshop-studio.md`

**State:** all nine phases are built: tape bench with five kinds of tape machine, sound sources, treatments, jackfield, console, echo and eight-track.
They work as an app, which can use VST3 plugins, and as two plugins for Cubase.

- **Manual:** `manual/Radiophonic Studio Manual.pdf`, or press **Help** or F1 in the app or plugins.
- **Building it yourself:** see [Building](#building).
- **Installer:** `installer/Make installer.bat` builds everything and puts the installer in `build/full/installer`.
- **App:** double-click `Radiophonic Studio.bat`.
- **Cubase:** close it and double-click `Install plugins for Cubase.bat`. Do this again after every build. If Cubase is still open, it copies nothing and waits.

There are five pages, **TAPE**, **SOUNDS**, **TREAT**, **CONSOLE** and **8-TRACK**; the buttons are at the top right, and Tab steps through them.

## Licence
Copyright (C) 2026 Stephen Hobley. Free software, with no warranty, under the GNU Affero General Public License, version 3: see `LICENSE`, and `NOTICE` for the attribution to keep and the parts made by others.
Music you make with it is entirely yours. An independent tribute, not made or endorsed by the BBC.

## Starter pieces
Press **New** and choose one. It takes the place of the project you have open, after offering to save it, and says at the bottom of the window what to press.
- **Three loops:** bass, tune and bubbles on three machines. The bubbles are twelve beats long and the others eight and sixteen, so the pattern keeps changing.
- **Eight-track piece:** 36 seconds in eight parts, mixed on the console with plate and drum echo.
- **Echo on one tape:** one tape through all three machines, ready to record the keying unit.
- **Keys through the plate:** slow attacks, long decays and pure fifths.
- **Night wind** and **Chord round the Crystal Palace:** these sound all the time, with nothing to start. The **Main** fader opens by itself over four seconds.
- **Sutekh's time tunnel:** an eleven-second effect in the manner of *Pyramids of Mars*, calculated afresh: a dense, wobbling chord with one note on each of seven tracks.
- **TARDIS take-off:** 84 seconds after Brian Hodgson's effect of 1963, with a layer on each of seven tracks: power up, groans, falling, climbing, rush, murmur and whistle. Each layer is a session in a real `Studio`, worked by a script that touches only controls on the panels (`studio/TakeOff.cpp`); the manual gives the same steps. Its raw sounds are real public domain recordings (`sources/SOURCES.md`): bowed cymbal, scraped gong, guiro, sirens, ratchet and bowed brake drum. Four struck sounds are on the shelf too, for you to use. The opening thump and the six groans are piano strings swept and scraped with a coin, calculated by our Piano Scrape plugin. Only its low hum and climbing tone are oscillators.
  To use a real scrape, record one, press **WIPE** on **Groans** and lay your tape there with **Lay at A**.
- **Dalek computer** and **the Krotons' ship:** two rooms after Brian Hodgson, played live on the panels from synthesized WAV files in `sources`: an electric buzzer chopped by the Crystal Palace into one tape's echo, and loops of a bowed steel rod taken round it (`studio/Ambiences.cpp`).

Each also puts fourteen starter tapes on the shelf: five loops, and single sounds to dub, cut and turn over. To add only those to your own project,
use **More**, **Add the starter tapes**. All of it is made by the program when you ask for it, in the Workshop's way: one sound dubbed at a speed for each note, cut and joined.
The struck lampshade, string and bottle are calculated, not recordings, and the tunes are our own.

## First session
1. Machine 1 is set to **Input 1**. Press **REC**, make a sound, press **STOP**. Its replay is muted
   while recording from an input, so loudspeakers do not howl; tick **Hear rec** if you use headphones.
2. Drag the tape in the editing block, or a reel, to rock the sound past the green replay head (P).
3. Press **A** at the sound, then **Q** to move the mark to the silence just before it. Move **B** past the end.
4. **C** copies A to B to the shelf. Set **Varispeed** and press **D** to dub it to the shelf at a new pitch.
5. Build a tune: select machine 2, make a blank reel with **More**, then pick each dub and press **J** to join it on.
   Mark the whole tune and press **L** for a loop.
6. Echo: lace a tape on machine 1, tick **One tape through all three**, and turn up **Feedback** on any machine.
   Each Feedback knob feeds that machine's replay head back to machine 1's record head, so machine 1 must be recording.
   Above 100% it runs away.
   With three separate tapes, each Feedback knob feeds that machine's replay head to its own record head instead: feedback on one machine.
   Tick **Hear rec** to hear it build. Any Feedback knob can be tied to a MIDI knob with a right-click.
7. **REC MASTER** records everything you hear to a WAV file.

## Hearing a tape on the shelf
Choose it and press **Preview**, or P, on any page. Press again to stop; a loop goes round until you do. It plays at 15 inches a second whatever the machines are set to,
over the loudspeaker only: it is not in **REC MASTER**, the master tape or a Cubase export faster than real time. Lacing a tape up stops the preview.

## Kinds of tape machine
The left-hand menu under each machine's buttons chooses what kind it is, and its speed in inches a second. The tape stays on.
- **Philips**, 7.5 or 15: the standard, quick to start. Every machine is one until you change it.
- **Motosacoche**, 15 only: takes fifteen seconds to get up to speed, so everything played or recorded meanwhile swoops. **Varispeed** glides just as slowly.
  For a clean recording, let it run up first and then press **REC**.
- **Reflectograph**, 3 to 8: any speed between, set with **Varispeed**, which shows inches a second. It goes no lower or higher, from the MIDI keyboard either.
- **Ferrograph**, 7.5 or 15: a small machine, with more hiss, wow and flutter, and a little duller.
- **BTR/2**, 7.5 or 15: a big studio machine, quieter, steadier and slower to start.

The knobs along the top still set the sound of them all; each kind adds its own share. **Dub at speed** uses the kind of machine the tape is on.
With **One tape through all three**, machine 1's kind counts for all. In Cubase, a machine that starts with the song starts at full speed, whichever it is.
The speeds, and the Motosacoche's fifteen seconds, come from written sources (for the Ferrograph and BTR/2, only from our plan); the differences in sound are guesses.

## Keys
Tab next page, F1 manual. The rest work on the **TAPE** page; on **SOUNDS**, **TREAT** and **CONSOLE** only Space, R, P, 1-3 and the Ctrl keys do.
On **8-TRACK**: Space play/stop, 1-8 choose track, R ready to record, A and B mark, Enter play from A, Ctrl+Z / Ctrl+Y undo and redo a track. In Cubase, Space and Enter stay with Cubase.

Space play/stop, R record, 1-3 choose machine, A and B mark, Q A to silence, N set B one note after A,
Enter play from A, C copy, X cut out, L loop, D dub at speed, J join on, P preview the chosen tape on the shelf (on every page), Ctrl+Z / Ctrl+Y undo and redo, Ctrl+S save.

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
  - It has the engine of our 1022 Oscillator plugin: the saw-tooth wobble of the real one, or a sine or triangle, and a trace of its distortion. A wobble wider than the pitch goes down through zero and up again.
  - Projects saved with 0.9.2 or before keep *Earlier sine*, and sound as they did. The menu beside its switch changes it.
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
- **Set-ups** has ready-made patches: Dalek voice, oscillators round the Crystal Palace, two bands of noise, tape repeats through a filter, and tape repeats that climb.

The units: two filters with nine cut-offs each way, response control, octave (or third-octave) filter, two ring modulators,
square-wave shaper, limiter, mixer, and the Crystal Palace, which steps round sixteen inputs. An empty Crystal Palace input carries
on the sound before it. **Lock** turns it in time with the song in Cubase, or with the tempo box in the app.

**PA stabiliser:** moves every frequency by the same number of c/s, from 2000 down to 2000 up. Around 5 it stops a public address system howling, its proper job; far from it, harmonics stop
belonging together. Between a machine's replay and its record head the sound climbs or falls at every pass. **Direct** mixes in the original: with **Shift** at nothing and a fraction of a cycle on **Fine**, it phases.
**Trim** is best left alone, as the label says. We know that the Workshop misused such a device, but have found no circuit: this one is a guess (`dsp/Stabiliser.h`).

## Console and echo
Press **CONSOLE**. Nothing is plugged in at first, and everything is heard as before. **PLUGGING > Normal plugging** connects
the machines, inputs and sound sources; or press a name strip above a fader to choose. What is plugged into the console is then
heard only through it.
- **Channels:** 1 to 8, for the eight-track, go by group 1, 9 to 19 by group 2 or 3, and 20 straight to
  the main fader. The switch above each fader changes this. The white line on a fader is the line-up mark: no change in level.
- **Echo:** the small knob is the ten-position mixture switch, from all direct (0) to all echo (9). **E1/E2** chooses the echo.
  Two of the three devices can be used at once: a **plate**, a **drum** with seven heads, and an echo **room**.
- **Groups through a treatment:** in normal plugging, group 2 passes through Filter 1 and group 3 through Filter 2. To use something else, plug
  **Group 2** (console out) into a treatment and the treatment into **Group 2** (back into groups) on the jackfield. If a group goes silent, look there.
- **Remote start:** **CUE** winds the machines marked **WITH ALL** to their mark A, and **START ALL** starts them at exactly the same moment. The fourth start is the eight-track's.
- **Master tape:** **REC** records the main output on to a fourth machine, for up to ten minutes. Press **STOP** and it is on the tape shelf.
  (**REC MASTER** at the top is different: it records everything you hear to a WAV file.) Autosave covers a master once it is on the shelf.
  Stop the master tape before saving the project.
- **Microphones** (app only): opening a microphone's fader mutes the loudspeaker, as it might howl. With headphones on, press **MICS MUTED**.
- **Tone and dim:** **TONE** sends 1,000 c/s through the main fader. **DIM** (app only) turns the loudspeaker down 20 dB; recordings are not changed.
- **Meter:** a VU meter, which shows the average level: line-up tone reads 0. Click it for the peak programme meter the Workshop used, on which the tone reads 4; aim for peaks of 6. Every fader can be tied to a MIDI fader with a right-click.

## Eight-track
Press **8-TRACK**. Eight tracks lie side by side on one tape, so whatever you record while listening to one track stays in step with it.
The Workshop's way of building up a piece, for which the tracks start ready plugged:
1. Put a rhythm loop on machine 1. On the eight-track press **REC** on track 1. On the console press **START ALL**, then **STOP** when it is long enough.
   (**START ALL** starts every machine marked **WITH ALL**, so switch that off for machines 2 and 3.) Turn machine 1's level down.
2. Choose what track 8 records, press its **REC**, then **|<** and **PLAY**. You hear track 1 while you record the part on 8.
3. When it is right, copy it: press **REC** on track 2, which records track 8, then **|<** and **PLAY**.
4. **WIPE** track 8 and do the next part, copying to 3, and so on.
5. To mix, use **Normal plugging** on the console: tracks 1 to 8 come up on channels 1 to 8. Record it with the master tape.

- **One head per track:** a track is silent while it records, as on the real machine, so there is no tape echo here.
- **REC** only gets a track ready; it records while the tape plays. Press it during play to drop in and out. Stopping takes every track out of record.
- **Erasing:** only track 8 had an erase head. Recording again on tracks 1 to 7 leaves a ghost of the old sound, so **WIPE** first,
  or tick **Erase head on every track**.
- **Playing along** (app only): sound from the inputs, keys and plugins is moved back by the delay that the audio interface reports, so it lies where you played it.
- **Copying through** a treatment or the console keeps step too. Choose it as the track's source, or use the jacks at the right of the jackfield.
- **Tape shelf:** **TO SHELF** copies the chosen track, from A to B if marked. **Lay at A** puts a tape from the shelf on the chosen track.
- **Speed** runs from 0 to 40 inches a second, and changes every track's pitch together. The tape holds ten minutes at 15.
- In Cubase, tick **Eight-track starts with the song**.

## In Cubase
Close Cubase and double-click `Install plugins for Cubase.bat`. There are two plugins:
- **Radiophonic Studio**, an insert effect: records the track it is on, and makes tape echo.
- **Radiophonic Studio Instrument**: plays tapes from MIDI, with a separate output for each machine. It has no audio input.

**In time with the song:** at the lower right, tick **Machine 1 starts with the song**. To line a sound up, put mark A on it,
put Cubase's cursor where it belongs, and press **A at cursor**. The tape finds its place wherever you start.

**Recording a track:** set the machine's source to **Track**, press **REC**, tick **starts with the song**, and play.
Press **STOP** on the machine before editing. **Direct** is the track's own sound; turn it down to hear only tape.

**Echo:** as above, tick **One tape through all three** and turn up **Feedback**. A reel lasts five minutes at 15 ips. For a
longer song, put a loop on machine 1, longer than twice the spacing plus 4 inches.

**Rendering:** an export uses copies of the tapes, always starting the same way. Repeated exports are identical and
never change your tapes. Playing in real time with **REC** on does record.

**Where tapes are kept:** `Documents\Radiophonic Studio\Cubase tapes`. The song holds only their names, so **back this folder up**,
or press **Tapes** to keep them in the song's own folder. If tapes go missing, **Tapes** can look for them.
Nothing is deleted from the folder automatically, because older versions of a song may still need it.

Knobs and faders can be automated; cords, switches, what is plugged into the console and **Lock** cannot. **Save** and **Open** in the plugin exchange projects with the app.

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
  `Sound.h` (equalisation, saturation, hiss), `Bench.h` (up to three machines on one tape), `Machines.h` (the kinds of machine)
- `dsp/Sources.h` oscillators, keying units, wobbulator, noise and gunfire. `dsp/bfo` is the wobbulator's engine, copied whole from the 1022 Oscillator: change it there first
- `app/Splash.cpp` the loading window, on a thread of its own; its pictures come from `art/render.py` (splash) and `art/splash.py`, its typeface is Cabin (SIL Open Font License, `art/splash/OFL.txt`)
- `dsp/Echo.h` plate, drum and room; the console itself is in `Studio::process`, with `Wiring` working out what feeds what
- `dsp/Treatments.h` the treatments, and the order to run them in; `dsp/crystal/` the Crystal Palace, copied unchanged from its own project
- `studio/` three machines, eight-track, shelf, edits, undo and files, with no interface; shared by the app and the plugins (`Edits.h` cutting and joining, `TapeStore.h` the plugins' tape files)
- The loop stand on the TAPE page: `Bench::moveArm` takes up tape and gives it all back, so loops stay in step. It may only play with what is heard: `Studio::canFiddle` says when, and it is never saved, recorded or rendered
- `studio/Autosave.h` the app's safety copies; they reuse the plugin's tape files named after their contents
- `host/` the plugin rack, app only
- `art/` the artwork: `render.py` models and renders it in Blender, `pack.py` gathers it into `art/images`, which is built into the app (`ui/Art.h`). `ui/Look.h` uses it for every key, knob and fader.
  Blender is needed only to change it: `blender -b --factory-startup -P art/render.py -- folder`, then `python art/pack.py folder` (needs Pillow). `cover.py` makes the manual's cover, a lampshade half enamel and half polygons
- `art/icon.png` the lampshade icon: `render.py` makes it with `-- folder icon`, and `pack.py` crops it
- `manual/` the manual: `manual.html`, and `build.py`, which makes the PDF with Chrome or Edge. For new pictures, run `ui_snapshot --manual folder` and then `build.py folder`. Build again afterwards, so that the PDF goes with the programs
- `installer/` the installer, for the current user only. It needs Inno Setup 6, installed or unpacked in `tools/inno` (not in git). It refuses to run while Cubase or the app is using a file. `/VST3DIR=folder` puts the plugins elsewhere, for tests
- `assistant/` the MCP server, app only: `Tools.h` what an assistant may do, `Protocol.h` the messages (2026-07-28 and the older handshake), `Server.h` the connection (this computer only, port 47163, with a key), `Assistant.h` the switch, `Listen.h` measuring
- `.github/workflows/build.yml` builds, tests and makes the installer on GitHub when you press **Run workflow** in the Actions tab, as a check on a clean machine. It takes most of an hour. The installer is under Artifacts on the run's page, for 30 days
- `ui/` the five pages; `app/` audio, MIDI and window; `plugin/` the VST3 effect and instrument
- `tests/` engine, workflow and interface tests, window snapshots, audio demo

## Building
### What you need
- **Windows 10 or later, 64-bit.**
- **Visual Studio 2026 or 2022** (Community or Build Tools), with **Desktop development with C++** and **C++ CMake tools for Windows** ticked in Visual Studio Installer. Releases are made with 2022.
- **An internet connection for the first build,** which downloads JUCE 9.0.7.
- **Inno Setup 6,** only for the installer: installed, or unpacked in `tools/inno`.
- **GitHub CLI,** only for releases: `winget install GitHub.cli`, then `gh auth login`.

The artwork, manual and sounds are in the repository already made, so Blender and Python are not needed.

### In Visual Studio 2026
1. **File > Open > Folder**, and choose this folder. If it asks for a configuration, choose **Visual Studio, 64-bit**.
2. Wait for "CMake generation finished" in the Output window.
3. Choose **Radiophonic Studio.exe** beside the green arrow and press **F5**.

Use Debug to find faults and Release to listen: the debug app is slower, and may crackle. The settings are in `CMakePresets.json`. It builds in `build/visual-studio`, apart from the releases.

### From the command line
In **Developer PowerShell for VS 2022**, from this folder:

    cmake -S . -B build/full -G "Visual Studio 17 2022" -A x64
    cmake --build build/full --config Release --parallel

For Visual Studio 2026, use its own Developer PowerShell and `"Visual Studio 18 2026"`, with another folder in place of `build/full` if that was made with 2022.
To build only the app, add `--target RadiophonicStudioApp` to the second command.

Close the app before building, or its file is locked. What you get, in `build/full`:
- **App:** `RadiophonicStudioApp_artefacts/Release/Radiophonic Studio.exe`. `Radiophonic Studio.bat` starts it.
- **Plugins:** `RadiophonicStudio_artefacts/Release/VST3` and `RadiophonicStudioInstrument_artefacts/Release/VST3`. `Install plugins for Cubase.bat` copies both to your own VST3 folder.

### Testing
    ctest --test-dir build/full -C Release -j8

There are 74 test groups. Add `-R console`, for example, to run only those with that word in their name.
Both plugins should also pass pluginval at strictness 10; there is a copy in `E:\Claude\CrystalPalace\tools\pluginval`.

`profile` measures how much of the processor each starter piece needs. On 2026-12-24, at 48 kHz and 256 samples: 2% with nothing playing, 3 to 10% for the starter pieces, 11% with everything at once;
at 96 kHz and 128 samples, everything at once took 16%, and 44% in its slowest block.

To check the audio interface, playing only silence and keeping nothing:
`"Radiophonic Studio.exe" --check-audio C:\full\path\report.txt`

### Installer
Run `installer/Make installer.bat`. It builds the app and plugins, and puts the installer in `build/full/installer`.

### Making a release
1. Give `CMakeLists.txt` a new version, commit it and push.
2. Run `installer/Make release.bat`. It builds in `build/full`, runs every test, makes the installer and puts it on GitHub as a draft, which only the owners can see.
3. Look the draft over on GitHub, under Releases, and press **Publish**.

With `-NoUpload` it stops once the installer is made. It needs Visual Studio 2022's compiler.

### On GitHub
In the Actions tab, choose **Build** and press **Run workflow**. It builds, tests and makes the installer on a clean machine, and takes most of an hour.

## Rules for using the engine
- One control thread loads tapes, takes snapshots and calls `Bench::service()` about every 50 ms.
- The sound sources advance on a clock counted from `begin()`, so renders do not depend on block size.
- Treatments restart whenever the song starts, and rest when nothing is plugged in. `Studio::process` runs them in cord order; only a cord that closes a loop is late, by one 64-sample chunk.
- New jacks (`Source`) and sockets (`Socket`) also go at the end of their lists, because projects save them as numbers. New features must start
  "not in use", so that older projects sound the same.
- New automatable knobs go at the end of the list in `plugin/Processor.h`.
- The assistant's tools do only what a person could do at the panels: no sound made in code, no microphones, no Monitor knob, no file replaced, and every change can be taken back. They run on the message thread; only dubbing and measuring work elsewhere, on copies. `assistant_tests serve 60` keeps a silent studio on port 47290 for a client to try (key `test-key`).
- The eight-track is eight tapes following one transport: `Bench` writes the path it took to `trace`, and the tracks follow it as `path`. Tracks that play run before
  the treatments and console, and tracks that record run after them, so copies are exactly in step.
- The audio thread only calls `process()`, `setPosition()` and `begin()`.
- In the app, `Rack` runs the plugins and then `Studio`; it holds a slot's lock while its plugin runs.
- A loaded tape waits until recording stops before it is swapped in.
