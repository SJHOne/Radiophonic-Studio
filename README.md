# Radiophonic Studio

A software version of the BBC Radiophonic Workshop's 1963-68 tape rooms.
Research, design and phases: `E:\Claude\Ideas\radiophonic-workshop-studio.md`

**State:** phases 0 and 1. The tape engine works and is tested. The app only chooses an audio device
and the plugin only passes audio through; neither uses the engine yet.

- `dsp/` tape engine, plain C++17, no JUCE
  - `Pages.h`, `Strip.h`: tape as a length in inches; cutting, joining, looping, turning over
  - `Resample.h`: moving between time and distance at any speed; wavelength-dependent head losses
  - `Sound.h`: equalisation, saturation, hiss
  - `Bench.h`: up to three machines sharing one tape, with recording and feedback
- `app/`, `plugin/` JUCE 9 shells
- `tests/` engine tests, audio demo, device list

## Build and test (PowerShell)
    $bin = "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin"
    & "$bin\cmake.exe" -S . -B build/full -G "Visual Studio 17 2022" -A x64
    & "$bin\cmake.exe" --build build/full --config Release --parallel
    & "$bin\ctest.exe" --test-dir build/full -C Release -j8

Add `-DRS_BUILD_JUCE=OFF` and use `build/dsp` for the engine alone, which builds in seconds.

## Hear it
    New-Item -ItemType Directory -Force demo | Out-Null
    .\build\full\Release\tape_demo.exe demo

## Rules for using the engine
- One control thread loads tapes, takes snapshots and calls `Bench::service()` about every 50 ms.
- The audio thread only calls `process()` and `setPosition()`.
- A loaded tape waits until recording stops before it is swapped in.
