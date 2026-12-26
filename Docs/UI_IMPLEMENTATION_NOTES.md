# UI Implementation Notes — Vector Hardware Rendering & Physically Plausible Shadows

This document explains how **Levia Digital Compressor** recreates the vintage hardware visual aesthetic in pure JUCE vector graphics with cached HiDPI Gaussian shadow layers, unified overhead studio softbox lighting, and aspect-locked resizing.

---

## 1. Visual Architecture & Layout Proportions

- **Exact Reference Aspect Ratio**: `1344 × 468` (`2.871795 : 1`), locked via JUCE `ComponentBoundsConstrainer` across resize sizes from `660 px` to `1860 px` wide.
- **Zero Raster Source Dependencies**: Every faceplate brushed grain streak, bevel, screw, scale tick, typography mark, conical metal reflection, circular satin-ivory Bakelite knob, crimson escutcheon plate, and VU meter housing is drawn procedurally using JUCE vector paths, smooth gradients, and per-pixel cached lighting.
- **Two-Zone Hardware Layout**:
  1. **Main Vintage Cream Faceplate** (`PluginEditor`): Full hardware control layout (`TRIM`, `INPUT CONTROL`, `MODEL A/B/C`, `RECOVERY 1–6 / HOLD`, center `-dB COMPRESSION` fan VU meter, `AUTOGAIN OFF/ON`, `SATURATION 0–100`, `OUTPUT ATTENUATOR (dB)`, `DRY/WET`, `POWER` + ruby-crimson LED, clean brushed cream margins, and right-side silkscreen branding with bold **`LEVIA`** company mark above regular-weight **`DIGITAL COMPRESSOR`** product text).
  2. **Collapsible Dark-Matched Studio Calibration Bay** (`ExtendedPanelComponent`): Toggled via a discreet translucent recessed bottom-center pull-tab (`CALIBRATION & PRESETS v`) blending smoothly into the shadowed lower faceplate. Designed as a darkened visual twin of the main hardware faceplate — smoked-pewter brushed anodized aluminum with matched overhead softbox falloff, 4-corner hex socket screws, a chamfered dark crimson outline frame around the 5 Dynamics knobs (`THRESHOLD`, `RATIO`, `ATTACK`, `RELEASE`, `KNEE`), a solid dark crimson plate behind `SC HPF` and `MAKEUP`, crisp radial hardware scale ticks, darkened beveled hardware toolbar buttons/combo selectors, and a recessed stereo `IN / GR / OUT` LED meter bay.

---

## 2. Unified Overhead Studio Softbox Lighting & Unclipped Gaussian Shadows

Every surface gradient, cast shadow, specular rim, and inner recess obeys a single unified overhead studio ceiling softbox mounted above center:

### Three-Tier Cached Quintic-Feathered Circular Shadows (`LeviaLookAndFeel::getOrCreateShadowStamp`)
Every elevated knob, switch, push-button, and meter bezel casts a physically plausible **3-layer soft shadow** pre-blurred via 3-pass separable box blur (converging tightly to a true Gaussian kernel) and cached at physical device DPI (`g.getInternalContext().getPhysicalPixelScaleFactor()`):
1. **Contact Ambient Occlusion** (alpha `~0.57`): deep dark grounding contact shadow directly beneath each knob skirt.
2. **Directional Umbra** (alpha `~0.41`): rich overhead-cast shadow beneath the lower rim conveying physical height.
3. **Diffused Penumbra** (alpha `~0.25`): smooth wrap-around studio softbox falloff.
4. **Quintic Circular Radial Window (`maxExtentFactor`)**: Every shadow stamp is sized strictly inside its component bounds (`1.54 × r` for rotary knobs, `1.24 × R` for the VU meter) and smoothly tapered via a $C^2$ quintic radial window to exact `0.00` alpha before the stamp edge — completely eliminating any square component bounding-box shadow clipping.

### True Gaussian Escutcheon & Housing Shadows (`drawSoftRoundedRectShadow` & `drawSoftPathShadow`)
- The `OUTPUT ATTENUATOR` crimson plate, the darkened `SC HPF / MAKEUP` crimson plate, and the VU meter's matte black Bakelite fan housing all cast two-tier (wide penumbra + tight contact AO) 3-pass Gaussian shadows directly into their HiDPI static caches (**0.00 ms per frame** during playback).

### Preventing JUCE Child-Component Hit-Test Overlap
- Visual knob radius occupies `0.31 × boundsWidth` (`HardwareKnob` / `DarkHardwareKnob`), leaving generous transparent padding for unclipped soft shadows while `hitTest()` restricts pointer hits to a crisp circular radius (`0.36 × boundsWidth`).

---

## 3. Material & Surface Rendering Techniques

### Physically-Based $C^\infty$ Studio Softbox Lighting & Brushed Anodized Metal (`LeviaLookAndFeel::renderBrushedMetalLighting`)
- Computed directly into the HiDPI-cached `juce::Image` (`cachedFaceplate` & `cachedBg`) once on startup/resize (**0.00 ms per frame** during playback).
- Completely eliminates cuboidal lighting facets, edge creases, flat horizontal shadow bands, and 8-bit color banding via:
  1. **True Physical Aspect-Ratio Coordinate Space**: Both main faceplate and lower Calibration Bay evaluate lighting in isotropic pixel units referenced to main faceplate height (`H_ref = W / 2.8718`), producing sweeping, natural elliptical overhead ceiling contours from top-center all the way into the dark corners with zero vertical side-edge seams or rectangular perimeter bevels.
  2. **Unified Overhead Dome + Smooth Elliptical Radial Vignette**: Continuous $(1 + k r^2)^{-1.38}$ softbox falloff paired with a broad overhead specular bloom and $C^\infty$ elliptical radial vignette deepens the outer/lower dark spots cleanly (`~124..241` luminance on vintage brushed cream; `~19..71` luminance on dark smoked-pewter bay) with seamless midtone blending.
  3. **Non-Harmonic Fine Brushed Grain & Triangular-PDF Dithering**: Ultra-fine horizontal anodized grain modulated by non-harmonic frequencies plus `±0.85 LSB` triangular-PDF dithering guarantees silky, band-free tonal gradients at every zoom level.
  4. **Feathery Overhang Cast AO**: The lower Calibration Bay receives a gentle exponential ambient-occlusion shadow directly beneath the upper chassis lip.

### Embedded Cross-Platform Typography (SIL OFL 1.1)
- `LeviaLookAndFeel::makeHardwareFont()` loads `juce::Typeface::Ptr` instances exclusively from embedded binary font data (`Resources/Fonts/Outfit-SemiBold.ttf` and `Outfit-Light.ttf` compiled via `juce_add_binary_data` and managed inside `SharedResourcePointer<SharedRenderResources>`). No commercial or system-installed fonts are imported or probed, guaranteeing identical refined rendering on Windows, macOS, and Linux and clean teardown on DAW exit.
- Bigger headings and company branding (`LEVIA`, `INPUT CONTROL`, `OUTPUT ATTENUATOR (dB)`, `THRESHOLD`..`MAKEUP`) render in Bold; basic/secondary text (`DIGITAL COMPRESSOR`, radial scale numbers, parameter readouts, toolbar controls) render in Regular.

### Conical Anisotropic Brushed Metal Knobs (`drawConicalBrushedMetal` & `getOrCreateBrushedMetalDisc`)
- Models lathed aluminum reflections using 72 angular wedges aligned with the overhead studio softbox (`kLightAngle = -1.80 rad`), overlaid with smooth overhead radial dome shading, fine concentric lathe micro-grooves, chamfered rim specular bevels, a crisp upper-rim studio reflection arc, and a recessed crimson pointer groove (`#7C2A28`).
- Pre-rendered once per `(radiusPx, addLatheGrooves, darkMetal)` into software-backed HiDPI discs inside `SharedResourcePointer<SharedRenderResources>`, reducing per-frame knob painting to a single fast image blit + pointer line while freeing all cached images and Typefaces cleanly when the last editor closes (zero global/static JUCE graphics objects alive at `DLL_PROCESS_DETACH`).
- **Main Faceplate**: `INPUT CONTROL` rests inside an overhead-lit deep-crimson outer skirt collar; `OUTPUT ATTENUATOR` sits on a dark gunmetal collar against its radially overhead-lit satin crimson plate.
- **Expanded Calibration Bay (`CalibrationMini` / `DarkHardwareKnob`)**: Uses identical machined hardware geometry in darkened smoked-gunmetal brushed aluminum (`darkMetal = true`) with a dark crimson beveled skirt collar inside the Dynamics outline frame and a dark charcoal collar on the solid dark crimson `SC HPF / MAKEUP` plate.

### Sculpted Circular Satin-Ivory Knobs (`drawCreamPointerKnob`)
- Used on `MODEL`, `RECOVERY`, and `SATURATION`.
- Smoothly tapered circular ivory Bakelite base skirt with deep shaded warm-taupe underside, softly blended recessed collar groove, sculpted circular satin cap bathed in continuous overhead radial ceiling lighting with subtle underside self-shadowing, crisp upper-left porcelain specular glint arc, delicate turned micro-grooves, unclipped 3-layer soft shadow, and a recessed precision-milled crimson pointer inlay.

### Recessed Analog Fan-Shaped VU Meter (`VUMeterComponent`)
- **Static HiDPI Cache** (`juce::SoftwareImageType`): Outer crimson pinstripe, unclipped overhead ring shadow (`maxExtentFactor = 1.24`), radially overhead-lit crimson bezel ring with upper-arc studio light glint, two lower Allen socket screws, matte black Bakelite fan housing with true Gaussian cast shadow (`drawSoftPathShadow`) and satin upper-shoulder reflections, lower slotted zero-adjust screw, recessed bevel window sill, parchment dial face, incandescent bottom-center golden filament glow, multi-pass deep inner brow shadows, curved scale (`0`, calibration block, `1`, `3`, `6`, `10`, `5`), and `-dB COMPRESSION` silkscreen.
- **Dynamic Layer**: Only the tapered black pointer needle (driven by 2nd-order spring-mass-damper mechanical ballistics), its soft offset dial shadow, and the curved upper-left protective glass corner reflection repaint when the needle moves.

### High-Corner Specular Reflections (`drawHighCornerReflection`)
- Subtle, tightly chamfer-hugging warm-white studio softbox glints highlight the high rounded corners of toolbar buttons, ComboBox bezels, crimson escutcheon plates (`OUTPUT ATTENUATOR`, `SC HPF / MAKEUP`, `AUTOGAIN` badge), shield/frame outlines, the `IN / GR / OUT` LED meter frame, corner rack slots, hex socket screws, the `POWER` push-button & ruby LED dome, the VU crimson ring / Bakelite shoulders / curved glass, and all rotary knobs.

### Power Push-Button, Adaptive Timer & Lock-Free Parameter Sync
- `drawPowerButton` & `drawPowerLed`: Tactile metallic circular push-button with upper-left bevel glint paired with a recessed ruby-crimson indicator LED with glass dome highlight (zero orange glow).
- `PluginEditor::parameterChanged()` sets lock-free atomic dirty flags (zero `MessageManager::callAsync` on audio/teardown threads), while `PluginEditor::timerCallback()` adapts automatically between `60 Hz` (active metering), `15 Hz` (settled idle > 0.4 s), and `10 Hz` (hidden window) for minimal multi-instance DAW overhead and instant shutdown.

---

## 4. Visual Verification Renders

Both views below were generated directly by compiling and running the actual JUCE C++ `LeviaCompressorAudioProcessorEditor` through `Tests/RenderUIPreview.cpp`:

- **Default Hardware Faceplate (`1344 × 468`)**: `Docs/levia_ui_faceplate.png`
- **Expanded Studio Calibration Bay (`1120 × 591`, 4.5 dB active GR)**: `Docs/levia_ui_expanded.png`
