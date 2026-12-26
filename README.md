# Levia Digital Compressor

**Digital Compressor** by **Levia** is a production-ready, analog-modeled **variable-mu (vari-mu) tube compressor** plugin built with **C++17 & JUCE 8**, inspired by the classic British variable-mu tube studio lineage (EMI RS124, Altec 436B, Fairchild 6386).

Engineered for musical bus glue, mastering cohesion, and lush tube character — transparent below 2 dB GR, warm and "expensive" at 3–6 dB GR, and richly saturated when pushed past 8 dB GR.

![Levia Digital Compressor Hardware Faceplate](Docs/levia_ui_faceplate.png)

*Expanded Studio Calibration Bay (Presets with tags, A/B, Undo/Redo, Extended Vari-Mu Controls, Stereo I/O/GR Metering):*

![Levia Digital Compressor Expanded Calibration Bay](Docs/levia_ui_expanded.png)

---

## Key Features

### Vari-Mu DSP Engine (44.1 kHz – 192 kHz)
- **Separated Real-Time DSP Architecture**: Clean, modular `Detector`, `GainComputer`, `TubeStage`, `Oversampler`, and `OutputStage` classes with zero audio-thread heap allocations and full denormal / NaN / Inf protection.
- **Hybrid RMS + Peak Detector & Dual-Stage Program-Dependent Release (`Source/DSP/Detector`)**:
  - Model-voiced hybrid RMS/Peak sensing (`68%` RMS on Model A Mastering → `34%` RMS on Model C Modern Hot).
  - Authentic two-capacitor RC release network (fast recovery on brief transients, silky slow tail on sustained passages).
  - Abbey Road RS124-style **`HOLD`** mode freezing gain reduction (`~30 s` bleed) to eliminate pumping between phrases.
  - Stereo-linked `20–500 Hz` 2nd-order Butterworth Sidechain HPF + optional **External Sidechain** input.
- **Progressive Vari-Mu Transfer Curve (`Source/DSP/GainComputer`)**:
  - $C^2$-smooth soft knee with drive-dependent ratio that increases smoothly with overdrive rather than snapping to a fixed ratio.
  - Switchable **Feedback** (authentic vari-mu) and **Feed-Forward** topologies.
- **6386 / 6BA6 Variable-Mu Tube & Iron-Core Transformer Stage (`Source/DSP/TubeStage`)**:
  - Gain-reduction-coupled dynamic bias shift: asymmetric even (`H2`) + soft odd (`H3`) harmonics bloom organically as compression deepens.
  - Three selectable circuit voicings (**Model A**: 6386 Smooth Mastering, **Model B**: RS124 Classic Bus Glue, **Model C**: Modern Hot Vari-Mu).
  - Switchable vintage iron-core transformer coloration (LF `< 115 Hz` magnetic core saturation + gentle `15.5 kHz` HF winding capacitance rolloff) and automatic loudness compensation.
- **Zero-Allocation Oversampling (`Source/DSP/Oversampler`)**:
  - Pre-allocated **Off (1x) / 2x / 4x** half-band polyphase IIR oversampling (`-98.9 dBc` alias floor at 2x, `-109.4 dBc` at 4x).
- **Precision Output Stage (`Source/DSP/OutputStage`)**:
  - True loudness-stabilized **AutoGain** (compensating both Input Drive and GR via static + slow adaptive tracking).
  - Latency-aligned **Dry / Wet** parallel compression blend (comb-filter-free at 2x/4x oversampling).
  - Optional transparent `-0.3 dBFS` Output Safety Limiter and `10 ms` clickless exact unity-gain Power Bypass.

### Hardware-Faithful Vector UI & Studio Workflow
- **100% Vector JUCE Rendering** with HiDPI-cached 3-layer directional soft shadows, soft overhead ceiling-light background gradient on both main and expanded faceplates, anisotropic conical brushed metal knobs, self-shadowed vintage Bakelite bar-pointer knobs, recessed backlit analog VU meter with 2nd-order spring-damper needle ballistics, and ruby-crimson power status LED.
- **Embedded Cross-Platform Geometric Typography (SIL OFL 1.1)**: Embeds `Outfit-SemiBold.ttf` (headers & `LEVIA` wordmark) and `Outfit-Light.ttf` (subtitles, scale numerals, & toolbar text) directly into the plugin binary via `juce_add_binary_data` so every machine renders the exact same refined geometric typography with zero external or commercial font dependencies.
- **Aspect-Locked Resizable Window** maintaining razor-sharp vector clarity at any scale.
- **Collapsible Studio Calibration Bay**: Factory Preset Browser with tag filtering (`Vocal`, `Drum Bus`, `Mix Bus`, `Mastering`, `Bass`, `Parallel Crush`), **A/B Comparison**, **Parameter Undo/Redo**, extended controls, and stereo Input / GR / Output LED bar meters.

---

## Project Layout

```text
LeviaDigitalCompressor/
├── .github/workflows/build.yml          # GitHub Actions CI: Windows (.vst3/.dll), macOS Universal (.vst3/.component), Linux (.vst3)
├── CMakeLists.txt                       # VST3, AU, AAX (optional SDK), VST2 (optional SDK), Standalone + Tests
├── README.md
├── Docs/
│   ├── PARAMETER_MAPPING.md             # Complete controls -> DSP math reference
│   ├── BUILD_INSTRUCTIONS.md            # Windows x64, macOS Universal, AAX, Linux & pluginval
│   ├── DESIGN_NOTES.md                  # Transfer curve & harmonic spectrum comparison
│   ├── UI_IMPLEMENTATION_NOTES.md       # Vector materials, 3-layer shadows & HiDPI caching
│   ├── levia_ui_faceplate.png           # Rendered JUCE default hardware faceplate
│   └── levia_ui_expanded.png            # Rendered JUCE expanded Calibration Bay
├── Presets/                             # XML factory presets (Vocal, Drum Bus, Mix Bus, Mastering, Bass, Parallel Crush)
├── Resources/Fonts/                     # Embedded SIL OFL 1.1 geometric SemiBold & Light fonts (Outfit)
├── Source/
│   ├── PluginProcessor.h/.cpp
│   ├── Parameters/
│   │   ├── ParameterIDs.h
│   │   └── PresetManager.h/.cpp
│   ├── DSP/
│   │   ├── DSPUtils.h
│   │   ├── Detector.h/.cpp
│   │   ├── GainComputer.h/.cpp
│   │   ├── TubeStage.h/.cpp
│   │   ├── Oversampler.h/.cpp
│   │   └── OutputStage.h/.cpp
│   └── UI/
│       ├── LeviaLookAndFeel.h/.cpp
│       ├── VUMeterComponent.h/.cpp
│       ├── LevelMeterComponent.h/.cpp
│       ├── ExtendedPanelComponent.h/.cpp
│       └── PluginEditor.h/.cpp
└── Tests/
    ├── DSPVerificationTests.cpp         # Curves, dual-stage release, harmonics, anti-aliasing, unity bypass
    ├── PluginValidationTests.cpp        # Strictness-10 validation, zero-alloc trap, CPU benchmark
    └── RenderUIPreview.cpp              # Software-renders real JUCE PluginEditor to PNG
```

---

## Quick Start (Build & Verify)

```bash
# Configure (automatically fetches JUCE 8.0.9, or pass -DJUCE_SOURCE_DIR=/path/to/JUCE)
cmake -B build -DCMAKE_BUILD_TYPE=Release -DLEVIA_BUILD_TESTS=ON

# Build VST3 (+ AU on macOS Universal, + Standalone)
cmake --build build --config Release --parallel

# Run DSP Verification & Pluginval Strictness-10 Test Suites
ctest --test-dir build -C Release --output-on-failure
```

See [Docs/BUILD_INSTRUCTIONS.md](Docs/BUILD_INSTRUCTIONS.md) for platform-specific Windows x64, macOS Universal (`arm64;x86_64`), AAX SDK, and `pluginval --strictness-level 10` instructions.

---

## Verified Quality Metrics

| Criterion | Target | Verified Measurement |
| :--- | :--- | :--- |
| **CPU Load (48 kHz / 2x OS / Stereo)** | `< 5.0%` | **`0.80%`** (`-O1`, no LTO; `< 0.5%` w/ `-O3`+LTO) |
| **4-Instance DAW-Close Teardown** | `< 250 ms` | **`0.55 ms`** (`SharedResourcePointer` clean release) |
| **Audio-Thread Allocations** | `0` | **`0`** (verified via global `operator new` trap) |
| **Bypass Unity Gain Accuracy** | Exact unity | **`0.000000`** sample error after `10 ms` ramp |
| **2x / 4x Anti-Aliasing (13 kHz tone)** | Clean HF | **`-98.9 dBc` (2x) / `-109.4 dBc` (4x)** vs `-18.9 dBc` (1x) |
| **Harmonic Growth (<2 / 5 / 10 dB GR)** | Transparent → Warm → Lush | **0.30% → 1.21% → 5.96% THD** (even H2 + odd H3) |
| **Sample Rates & Block Sizes** | `44.1–192 kHz`, arbitrary blocks | All passed (`0, 1, 13, 64, 512, 1024, 2048`) |
| **NaN / Inf / Denormal Resilience** | 100% finite | Verified under injection (`ScopedNoDenormals` + flush) |
