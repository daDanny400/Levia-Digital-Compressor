# Build Instructions — Levia Digital Compressor

Complete cross-platform CMake build guide for **Windows x64**, **macOS Universal (Intel x86_64 + Apple Silicon arm64)**, **AAX**, **Linux**, and **pluginval strictness-10 validation**.

---

## Prerequisites

- **CMake** `3.22+`
- **C++17 compiler**:
  - **Windows**: Visual Studio 2022 (MSVC v143+) with *"Desktop development with C++"*
  - **macOS**: Xcode 15+ (`xcode-select --install`)
  - **Linux**: GCC 12+ or Clang 15+, `pkg-config`, `libfreetype-dev`, `libfontconfig1-dev`, `libx11-dev`, `libxext-dev`, `libasound2-dev` (for Standalone)
- **Git** (used automatically by CMake `FetchContent` to retrieve JUCE `8.0.9`, or supply a local JUCE copy via `-DJUCE_SOURCE_DIR=/path/to/JUCE`)
- **Optional AAX**: Avid AAX SDK (`-DAAX_SDK_PATH=/path/to/AAX_SDK`)

---

## 1. Windows x64 (VST3 + Standalone + Optional AAX)

Open a **Developer PowerShell for VS 2022** or standard terminal:

```powershell
cd LeviaDigitalCompressor

# Configure (fetches JUCE 8.0.9 automatically)
cmake -B build -G "Visual Studio 17 2022" -A x64 `
  -DLEVIA_BUILD_TESTS=ON `
  -DLEVIA_BUILD_STANDALONE=ON

# Build Release targets
cmake --build build --config Release --parallel

# Run automated DSP & Strictness-10 validation tests
ctest --test-dir build -C Release --output-on-failure
```

### Output Artifacts (Windows)
- **VST3**: `build\LeviaDigitalCompressor_artefacts\Release\VST3\Levia Digital Compressor.vst3`
  - Install path: `C:\Program Files\Common Files\VST3\`
- **Standalone**: `build\LeviaDigitalCompressor_artefacts\Release\Standalone\Levia Digital Compressor.exe`
- **AAX** (when `-DAAX_SDK_PATH=...` is configured): `build\LeviaDigitalCompressor_artefacts\Release\AAX\Levia Digital Compressor.aaxplugin`
  - Install path: `C:\Program Files\Common Files\Avid\Audio\Plug-Ins\` (requires Avid PACE Eden signing for commercial Pro Tools)

---

## 2. macOS Universal Binary (Apple Silicon arm64 + Intel x86_64)

`CMakeLists.txt` automatically configures `CMAKE_OSX_ARCHITECTURES="arm64;x86_64"` on macOS.

```bash
cd LeviaDigitalCompressor

# Configure using Xcode or Ninja/Unix Makefiles
cmake -B build -G Xcode \
  -DCMAKE_OSX_DEPLOYMENT_TARGET=11.0 \
  -DLEVIA_BUILD_TESTS=ON \
  -DLEVIA_BUILD_STANDALONE=ON

# Build Release Universal binaries (VST3, AU, Standalone)
cmake --build build --config Release --parallel

# Verify Universal architectures (arm64 + x86_64)
lipo -info "build/LeviaDigitalCompressor_artefacts/Release/VST3/Levia Digital Compressor.vst3/Contents/MacOS/Levia Digital Compressor"
lipo -info "build/LeviaDigitalCompressor_artefacts/Release/AU/Levia Digital Compressor.component/Contents/MacOS/Levia Digital Compressor"

# Run automated tests
ctest --test-dir build -C Release --output-on-failure
```

### Output Artifacts & Install Paths (macOS)
- **VST3**: `build/LeviaDigitalCompressor_artefacts/Release/VST3/Levia Digital Compressor.vst3`
  - Install: `~/Library/Audio/Plug-Ins/VST3/` or `/Library/Audio/Plug-Ins/VST3/`
- **AU**: `build/LeviaDigitalCompressor_artefacts/Release/AU/Levia Digital Compressor.component`
  - Install: `~/Library/Audio/Plug-Ins/Components/` or `/Library/Audio/Plug-Ins/Components/`
- **AU Validation (`auval`)**:
  ```bash
  auval -v aufx LvDc Lvia
  ```
- **Code Signing & Notarization (Distribution)**:
  ```bash
  codesign --force --deep --options runtime --timestamp \
    --sign "Developer ID Application: YOUR NAME (TEAMID)" \
    "build/LeviaDigitalCompressor_artefacts/Release/VST3/Levia Digital Compressor.vst3"
  ```

---

## 3. Enabling Optional AAX & Legacy VST2 (`.dll` / `.vst`) Formats

Pass the path to your licensed Avid AAX SDK or Steinberg legacy VST2 SDK during CMake configuration:

```bash
# AAX (Pro Tools)
cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DAAX_SDK_PATH="/path/to/AAX_SDK_2p6p0"
cmake --build build --config Release --target LeviaDigitalCompressor_AAX --parallel

# Legacy VST2 (.dll on Windows, .vst on macOS) — requires your own Steinberg VST2 SDK
cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DVST2_SDK_PATH="/path/to/VST2_SDK"
cmake --build build --config Release --target LeviaDigitalCompressor_VST --parallel
```

> **Note on Windows `.vst3` vs `.dll`**: Modern VST3 plugins on Windows are compiled PE DLL binaries packaged inside a `.vst3` bundle (`Levia Digital Compressor.vst3/Contents/x86_64-win/Levia Digital Compressor.vst3`). All modern DAWs (FL Studio, Ableton Live, Cubase, Studio One, Reaper, Bitwig, Cakewalk) load `.vst3` natively without any proprietary VST2 SDK.

---

## 3b. Automated GitHub Actions Builds (`.github/workflows/build.yml`)

Push this project to GitHub and `.github/workflows/build.yml` automatically builds and tests release binaries on every push, pull request, manual trigger (`Actions -> Build Levia Digital Compressor -> Run workflow`), or version tag (`git tag v1.0.0 && git push --tags`):

- **Windows x64**: `Levia Digital Compressor.vst3` (and Standalone `.exe`, plus legacy VST2 `.dll` if `VST2_SDK_PATH` is configured)
- **macOS Universal (`arm64` + `x86_64`)**: `Levia Digital Compressor.vst3`, `Levia Digital Compressor.component` (AU), and Standalone `.app`
- **Linux x64**: `Levia Digital Compressor.vst3`

Download compiled plugin archives directly from the **Actions -> Artifacts** tab or from the **Releases** page on version tags.

---

## 4. Linux (VST3 + Headless Tests + UI Preview Renderer)

```bash
cd LeviaDigitalCompressor

cmake -B build -DCMAKE_BUILD_TYPE=Release \
  -DLEVIA_BUILD_STANDALONE=OFF \
  -DLEVIA_BUILD_TESTS=ON

cmake --build build --parallel
ctest --test-dir build --output-on-failure

# Optional: render PNG UI previews of the actual JUCE PluginEditor
./build/LeviaRenderUIPreview ./docs
```

---

## 5. Offline Builds with Local JUCE

If building without internet access, point CMake to an existing JUCE 8 checkout:

```bash
cmake -B build -DCMAKE_BUILD_TYPE=Release -DJUCE_SOURCE_DIR="/path/to/JUCE"
```

---

## 6. Running `pluginval` at Strictness Level 10

Download [pluginval](https://github.com/Tracktion/pluginval) and validate the compiled VST3 / AU directly:

```bash
# macOS
pluginval --strictness-level 10 --validate-in-process \
  --validate "build/LeviaDigitalCompressor_artefacts/Release/VST3/Levia Digital Compressor.vst3"

pluginval --strictness-level 10 --validate-in-process \
  --validate "build/LeviaDigitalCompressor_artefacts/Release/AU/Levia Digital Compressor.component"

# Windows
pluginval.exe --strictness-level 10 --validate-in-process ^
  --validate "build\LeviaDigitalCompressor_artefacts\Release\VST3\Levia Digital Compressor.vst3"
```

The bundled `LeviaPluginValidation` binary additionally runs strictness-10 stress tests in CI (0/1/13/2048 sample blocks, 44.1–192 kHz sample rates, NaN/Inf/denormal injection, real-time `operator new` audio-thread zero-allocation trap, state round-trip, and 48 kHz / 2x oversampling CPU benchmark).
