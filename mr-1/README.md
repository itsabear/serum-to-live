# MR-1 · desk meter (software)

studiobehr MR-1: a hardware loudness meter in the spirit of Bettermaker's Meterbox.
A plugin measures; the box only draws. Until the box exists, the plugin window **is** the box:
a working simulator of the B Slab front, drawn by the same renderer the ESP32-P4 will run.

| Folder | What it is |
|---|---|
| `shared/` | `mr/frame.h`: one frame of meter values. The contract between plugin and device. |
| `dsp/` | The measuring core (C++17): BS.1770 loudness with gating, LRA, 4× true peak, peak, RMS, VU, PPM, correlation, goniometer, 31-band RTA. |
| `render/` | The screen renderer and UI logic (plain C99, no allocation): every screen, keys, knob, LEDs, the 5 × 7 dot-matrix font. Builds unchanged into the firmware later. |
| `plugin/` | JUCE 8 plugin: VST3 (Live), AU (Logic, Mac only), Standalone. Its window is the simulator. |
| `tests/` | Measuring-core tests on EBU Tech 3341 / 3342 style signals. |
| `tools/` | `mr_render_demo`: renders every screen to images from a test mix, no GUI needed. |

## Build on the Mac

One-time setup:

```sh
xcode-select --install          # compilers
brew install cmake ninja        # build tools (https://brew.sh if you don't have Homebrew)
```

Build (the first run downloads JUCE, about a minute):

```sh
cd mr-1
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build          # the measuring tests, all should pass
```

The Mac build copies the plugins into place automatically:

- `~/Library/Audio/Plug-Ins/VST3/MR-1.vst3`
- `~/Library/Audio/Plug-Ins/Components/MR-1.component` (AU)
- the standalone app: `build/plugin/MR1_artefacts/Release/Standalone/MR-1.app`

**Live:** Settings › Plug-Ins › turn on *Use VST3 Plug-In System Folders*, then *Rescan*.
Put **MR-1** last on the Master track and open its window.

**Logic:** Logic › Settings › Plug-in Manager › *Reset & Rescan Selection* if MR-1 doesn't appear.
To check the AU on its own: `auval -v aufx Mr1M Sbhr`.

**Demo without any audio:** start the standalone from Terminal with the test mix switched on:

```sh
MR1_DEMO=1 build/plugin/MR1_artefacts/Release/Standalone/MR-1.app/Contents/MacOS/MR-1
```

## Driving the simulator

| Control | Mouse | Keyboard |
|---|---|---|
| A / B: pick a window | click | `A` / `B` |
| WIDE: one window, full width | click | `W` |
| HOLD: freeze (LED blinks) | click | `H` |
| RESET integrated, LRA, peak hold | hold ½ s | hold `R` |
| Knob turn: mode of the selected window | drag up/down or scroll | `←` `→` |
| Knob push: delivery target (−14, −16, −8, −23) | click | `Enter` |

The settings (modes, A/B, WIDE, target) are saved with the project.

## Status

- Measuring core: done and tested (28 checks, see `tests/`).
- Screens: LOUD, RTA, PHASE, PEAK, VU, NODES (placeholder until MR Node exists), NO SIGNAL, HOLD.
- Next: MR Node (per-track) and MR Link (shared memory + USB), then the ESP32-P4 firmware,
  which links `render/` and `shared/` unchanged.
