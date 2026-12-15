# Kiln: multiband saturation (VST3 / AU / Standalone)

Kiln splits your audio into up to 5 bands and saturates each one separately.

![Kiln](docs/screenshot.png)

The big display shows the live spectrum, the bands, and a drive curve you shape directly.

## Using it
- **Drag a node** up/down to set that band's drive (hold Shift for fine control). Double-click a node to reset it.
- **Drag a crossover handle** left/right to move the split point.
- **Double-click empty space** to split a band there (up to 5 bands).
- **Scroll** over a band to change its mix.
- **Right-click** a band for type, solo, mute, bypass, split, remove, reset.
- The panel below edits the selected band: 6 saturation types (Tube, Tape, Soft, Hard, Fuzz, Fold), Drive, Mix, Level, plus a transfer-curve preview.
- Global: Input, Mix, Output, Oversampling (Off/2x/4x/8x, default 4x), Auto gain.

## Build on a Mac
Needs Xcode (from the App Store, opened once) and CMake (`brew install cmake`).

```bash
cd Kiln
cmake -B build -G Xcode
cmake --build build --config Release
```

The first configure downloads JUCE 8.0.15 (a few minutes). After the build, the plugins are copied to:
- `~/Library/Audio/Plug-Ins/VST3/Kiln.vst3`
- `~/Library/Audio/Plug-Ins/Components/Kiln.component` (AU, for Logic / GarageBand)

The standalone app is in `build/Kiln_artefacts/Release/Standalone/Kiln.app`. Rescan plugins in your DAW.

For Logic, check the AU passes validation: `auval -v aufx Kiln Nlan`.

## Tests
```bash
cmake -B build-tests -DKILN_BUILD_TESTS=ON -DCMAKE_BUILD_TYPE=Release
cmake --build build-tests --target KilnTests
./build-tests/KilnTests_artefacts/Release/KilnTests
```
They check that the crossovers sum flat at every band count and oversampling setting, that the global mix doesn't comb-filter, and that every saturation type stays stable at full drive.

## Layout
- `Source/DSP/Crossover.h` – Linkwitz-Riley 4th-order band splitter with allpass phase compensation
- `Source/DSP/Saturation.h` – the waveshaping curves and auto-gain table
- `Source/PluginProcessor.*` – parameters and audio processing (oversampled, smoothed)
- `Source/UI/` – spectrum display, band panel, look and feel
