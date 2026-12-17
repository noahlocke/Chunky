# Chunky

An open-source sampler/looper/multi-FX plugin **inspired by** the hardware sampler pedal class that
combines a 7-voice sampler, a tape-style looper and a three-part multi-FX. Original code, name and
look; no third-party branding. Built with JUCE 8 (AGPLv3 / open-source licence applies).

Status: **Milestone 3 (sampling)** – everything from milestone 2, plus REC (records the plugin input, up to 30 s), Re-Sample (records the plugin output) and Pad mode (one-shot at fixed pitch). All controls are MIDI-mappable.

## MIDI mapping
Every knob is MIDI-mappable.
1. Click **MIDI Learn** (or right-click any knob → *MIDI learn this knob*).
2. Click the knob you want to map – it pulses orange.
3. Move a knob/fader on your controller. The CC number appears under the knob.
4. Right-click a knob → *Clear MIDI mapping*, or use **Clear all maps**.

Mappings are stored in the plugin/project state. Any controller sending CCs works natively; no extra setup.

## Build
Needs CMake ≥ 3.22 and a C++20 compiler (Xcode CLT on macOS).
```
cmake -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --parallel
ctest --test-dir build
```
Outputs: VST3, AU (macOS) and Standalone under `build/Chunky_artefacts/Release/`.
