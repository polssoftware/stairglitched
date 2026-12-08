# Stairglitched 1.0.0

Rhythmic Chop, Stutter and Reverse for Windows x64 VST3. Developed by polS Software.

## Install

1. Extract the Windows VST3 ZIP.
2. Copy the entire Stairglitched.vst3 bundle folder to the VST3 folder, normally C:\Program Files\Common Files\VST3.
3. Rescan VST3 plug-ins in your DAW and insert Stairglitched on an audio track, mixer channel or bus.

## Controls

- **Chop** gates the signal on the selected grid. Depth controls attenuation.
- **Stutter** replays the latest slice of audio. In Auto and Manual, a triggered slice can repeat on the following step. Random mode chooses a fresh slice on each successful trigger.
- **Reverse** plays the latest slice backward. Amount controls trigger probability in Auto and Random.
- **Manual** triggers on press and keeps processing while held. For recorded automation, use the module's Trigger parameter along with Manual mode and an enabled module.
- **Chaos** varies grid divisions and event timing. **Mix** blends the original signal with the three-module chain. **Out** adjusts the mixed signal's level.
- **Init** starts with all modules off. Presets can be edited after loading. DAW projects retain the edited settings.
- Rhythmic divisions follow the host clock. For live input while stopped, effects can run against a local grid at the supplied host tempo or 120 BPM if no tempo is supplied.
- Buffered effects replay audio already captured, so they need enough input history after a transport seek, loop or restart. The live path has zero reported latency. Capture length is capped at 12 seconds per slice.

## Build

Install Visual Studio 2022 with Desktop development with C++, Windows SDK, CMake 3.22 or later, and Git if fetching JUCE. Open PowerShell in the extracted source folder and run:

    cmake -S . -B build -G "Visual Studio 17 2022" -A x64
    cmake --build build --config Release --target Stairglitched_VST3

CMake fetches JUCE 8.0.12. Pass -DJUCE_DIR=C:/path/to/JUCE on the configure command to use a local checkout instead. JUCE is a separately licensed dependency.

Ninja is also supported from a Visual Studio Developer PowerShell. Use -G Ninja -DCMAKE_BUILD_TYPE=Release instead of the Visual Studio generator and architecture arguments.

The built bundle for the Visual Studio generator is under build/Stairglitched_artefacts/Release/VST3/Stairglitched.vst3.

To run the processor smoke tests, configure with -DSTAIRGLITCHED_TESTS=ON, build the StairglitchedTest target, and run:

    ctest --test-dir build -C Release --output-on-failure



