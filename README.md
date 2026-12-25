# Crimson wavetable synth

## Build
Needs CMake 3.22+, Git, and Visual Studio 2022 (C++) on Windows or Xcode on macOS.

    cmake -B build -DCMAKE_BUILD_TYPE=Release
    cmake --build build --config Release

The plugin is in build/Crimson_artefacts/Release/VST3.
- Windows: copy Crimson.vst3 to C:\Program Files\Common Files\VST3
- macOS: copy it to ~/Library/Audio/Plug-Ins/VST3

No compiler? Upload this folder to a GitHub repository (include .github), open Actions,
and download the finished build.
