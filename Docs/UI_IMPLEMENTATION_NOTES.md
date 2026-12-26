# UI Implementation Notes — Vector Hardware Rendering & Physically Plausible Shadows

This document explains how **Levia Digital Compressor** recreates the reference vintage hardware visual aesthetic in pure JUCE vector graphics with cached HiDPI shadow layers, consistent top-left directional lighting, and aspect-locked resizing.

---

## 1. Visual Architecture & Layout Proportions

- **Exact Reference Aspect Ratio**: `1344 × 468` (`2.871795 : 1`), locked via JUCE `ComponentBoundsConstrainer` across resize sizes from `660 px` to `1860 px` wide.
- **Zero Raster Source Dependencies**: Every faceplate grain line, bevel, screw, scale tick, typography mark, conical metal reflection, cream Bakelite bar knob, VU meter housing, and glass jewel facet is drawn procedurally using JUCE vector paths, gradients, and transforms.
- **Two-Zone Hardware Layout**:
  1. **Main Vintage Cream Faceplate** (`PluginEditor`): Exact hardware control layout (`TRIM`, `INPUT CONTROL`, `MODEL A/B/C`, `RECOVERY 1–6 / HOLD`, center `-dB COMPRESSION` fan VU meter, `AUTOGAIN OFF/ON`, `SATURATION 0–100`, `OUTPUT ATTENUATOR (dB)`, `DRY/WET`, `POWER` + ruby-crimson LED, clean brushed cream margins, and right-side silkscreen branding with bold **`LEVIA`** company mark above regular-weight **`DIGITAL COMPRESSOR`** product text).
  2. **Collapsible Dark-Matched Studio Calibration Bay** (`ExtendedPanelComponent`): Toggled via a discreet engraved bottom-center pull-tab (`CALIBRATION & PRESETS v`) nestled beneath the VU meter bezel. Designed as a darkened visual twin of the main hardware faceplate — smoked-pewter brushed anodized aluminum with matching ceiling-light falloff gradient, horizontal micro-grain, vignettes, specular bevels, 4-corner hex socket screws, a chamfered dark crimson outline frame around the 5 Dynamics knobs (`THRESHOLD`, `RATIO`, `ATTACK`, `RELEASE`, `KNEE`), a solid dark beveled crimson plate behind `SC HPF` and `MAKEUP`, crisp radial hardware scale ticks, darkened beveled hardware toolbar buttons/combo selectors, and a recessed stereo `IN / GR / OUT` LED meter bay.

---

## 2. Consistent Top-Left Directional Lighting & Multi-Layer Shadows

Every shadow, specular rim, and inner recess obeys a single virtual overhead studio light positioned at **top-left (`~10:30` / `-128°`)**:

### Three-Tier Cached Gaussian Drop Shadows (`LeviaLookAndFeel::getOrCreateShadowStamp`)
Instead of a single flat shadow circle, every elevated knob, switch, push-button, meter bezel, and jewel lamp casts a physically plausible **3-layer soft shadow** pre-blurred via 3-pass separable box blur (converging closely to a true Gaussian kernel) and cached at physical device DPI (`g.getInternalContext().getPhysicalPixelScaleFactor()`):
1. **Contact Ambient Occlusion** (`offset +0.03r, +0.05r`, tight blur `0.045r`, alpha `~0.46`): darkens the tight seam where the skirt meets the faceplate, physically grounding each control.
2. **Directional Umbra** (`offset +0.11r, +0.18r`, medium blur `0.11r`, alpha `~0.35`): conveys tangible physical height of the control shaft and skirt.
3. **Diffused Penumbra** (`offset +0.22r, +0.34r`, wide blur `0.24r`, alpha `~0.21`): simulates soft studio ceiling light wrap.

### Preventing JUCE Child-Component Shadow Clipping
Because JUCE clips child component painting to `getLocalBounds()`, every faceplate knob uses a custom `HardwareKnob` subclass:
- Visual knob radius occupies `0.31 × boundsWidth`, leaving `0.61 × radius` of transparent padding on all four sides so the entire blurred penumbra renders unclipped.
- `HardwareKnob::hitTest()` restricts pointer hits to a clean circular radius (`0.36 × boundsWidth`) so generous shadow padding never steals clicks from neighboring controls.

---

## 3. Material & Surface Rendering Techniques

### Brushed Cream Anodized Aluminum Faceplate & Ceiling-Light Gradient (`PluginEditor::rebuildFaceplateCache`)
- Rendered once into a HiDPI `juce::Image` cache (invalidated only on resize or display scale change).
- Combines a vertical studio falloff gradient (`#EEE9DF` → `#E3DDD1` → `#C8C1B2`), a soft overhead **ceiling down-light radial pool** illuminating the top-center aluminum and falling off gently toward the lower corners, deterministic fine horizontal anodized micro-grain lines, and crisp `1.5 px` top highlight / `2.0 px` bottom shadow edge bevels.
- The darkened Calibration Bay applies a matching smoked-pewter ceiling-light falloff gradient (`#545049` → `#3C3933` → `#282622`) so both panels share cohesive room lighting.

### Embedded Cross-Platform Typography (SIL OFL 1.1)
- `LeviaLookAndFeel::makeHardwareFont()` loads cached static `juce::Typeface::Ptr` instances exclusively from embedded binary font data (`Resources/Fonts/Outfit-Bold.ttf` and `Outfit-Regular.ttf` compiled via `juce_add_binary_data`). No commercial or system-installed fonts are imported or probed, guaranteeing identical rendering on Windows, macOS, and Linux and instant editor startup.
- Bigger headings and company branding (`LEVIA`, `INPUT CONTROL`, `OUTPUT ATTENUATOR (dB)`, `THRESHOLD`..`MAKEUP`) render in Bold; basic/secondary text (`DIGITAL COMPRESSOR`, radial scale numbers, parameter readouts, toolbar controls) render in Regular.

### Conical Anisotropic Brushed Metal Knobs (`drawConicalBrushedMetal` & `drawCalibrationMiniKnob`)
- Models lathed aluminum reflections using 64 angular wedges modulated by $\cos(2(\theta - \theta_{\text{light}}))$ plus a directional top-left cosine bias — creating authentic bright metallic "bowtie" wedges at `~10:30` and `~4:30` with deeper steel troughs at `~1:30` and `~7:30`.
- Overlaid with subtle radial dome curvature shading, fine concentric lathe micro-grooves, chamfered rim specular bevels, and a recessed crimson pointer groove (`#7C2A28`) with micro-highlight edge.
- **Main Faceplate**: `INPUT CONTROL` rests inside a beveled deep-crimson outer skirt collar; `OUTPUT ATTENUATOR` sits on a dark gunmetal collar against its beveled solid crimson plate.
- **Expanded Calibration Bay (`CalibrationMini` / `DarkHardwareKnob`)**: Uses the identical machined hardware geometry (`0.31 × boundsWidth` visual radius, circular hit-testing, 3-layer cached soft shadows, radial tick scales) in darkened smoked-gunmetal brushed aluminum (`darkMetal = true`) with a dark crimson beveled skirt collar inside the Dynamics outline frame and a dark charcoal collar on the solid dark crimson `SC HPF / MAKEUP` plate.

### Vintage Cream Bakelite Pointer Knobs (`drawCreamPointerKnob`)
- Used on `MODEL`, `RECOVERY`, and `SATURATION`.
- Cylindrical ivory base (`#E7E0D1` → `#AEA696`) with chamfered top step + rotated rounded-rectangle bar pointer.
- The bar casts a **two-layer directional self-shadow** onto the cylinder face in global top-left-lit coordinates (even as the bar rotates!) and carries an upper beveled facet + recessed crimson tip stripe.

### Recessed Analog Fan-Shaped VU Meter (`VUMeterComponent`)
- **Static HiDPI Cache**: Outer crimson pinstripe, soft directional ring shadow, beveled bold crimson ring (`#7C2A28`), two lower Allen socket screws, vintage British Ernst Turner / Sifam fan-shaped matte black Bakelite housing (with cast shadow onto the crimson ring), lower slotted zero-adjust screw, recessed bevel window sill, parchment dial face, incandescent bottom-center golden filament glow, multi-pass deep inner brow & top-left window shadows, curved scale (`0`, calibration block, `1`, `3`, `6`, `10`, `5`), and `-dB COMPRESSION` silkscreen.
- **60 FPS Dynamic Layer**: Only the tapered black pointer needle (driven by 2nd-order spring-mass-damper mechanical ballistics), its soft offset dial shadow, and the curved upper glass specular reflection repaint each frame.

### Power Push-Button & Dirty-Checked UI Timer
- `drawPowerButton` & `drawPowerLed`: Tactile metallic circular push-button paired with a recessed ruby-crimson indicator LED (zero orange glow).
- `PluginEditor::timerCallback()`, `VUMeterComponent::tickBallistics()`, and `LevelMeterComponent::updateLevels()` perform dirty-checking and integer-tenths string caching so idle UI CPU overhead and message-thread allocations remain near zero.

---

## 4. Visual Verification Renders

Both views below were generated directly by compiling and running the actual JUCE C++ `LeviaCompressorAudioProcessorEditor` through `Tests/RenderUIPreview.cpp`:

- **Default Hardware Faceplate (`1344 × 468`)**: `levia_ui_faceplate.png`
- **Expanded Studio Calibration Bay (`1120 × 591`, 4.5 dB active GR)**: `levia_ui_expanded.png`
