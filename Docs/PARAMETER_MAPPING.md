# Levia Digital Compressor — Parameter Mapping Specification

This document defines the exact mapping between every front-panel hardware control, Extended Studio Calibration Bay control, APVTS parameter ID, range/skew, smoother time constant, and underlying DSP behavior.

---

## 1. Front-Panel Hardware Controls

| UI Control | APVTS ID | Range & Default | Smoother | DSP Target & Exact Mathematical Mapping |
| :--- | :--- | :--- | :--- | :--- |
| **POWER** | `power` | `Off (false)` / `On (true)` · Default: `On` | `10 ms` linear crossfade (`OutputStage`) | Clickless bypass. At `0.0` (after 10 ms), outputs exact bit-accurate input (`out = dry`, 0.000 dB error). Smoothly dims the amber jewel lamp, power LED, and VU backlight. |
| **TRIM** | `trim_db` | `-12.0 .. +12.0 dB` (step `0.05`) · Default: `0.0 dB` | `10 ms` 1-pole (`inputGainDbSmoother`) | Input calibration & headroom reference added directly to `inputDriveDb`. Shifts how hard nominal studio audio (`-18 dBFS`) strikes the vari-mu transfer knee; compensated automatically when `AUTOGAIN` is ON. |
| **INPUT CONTROL** | `input_control` | `0.00 .. 10.00` (step `0.01`) · Default: `3.50` | `10 ms` 1-pole (`inputGainDbSmoother`) | Vari-mu input drive stage: $\text{inputDriveDb} = 2.4 \times \text{inputControl}$ (`0.0 .. +24.0 dB`). Increasing drive pushes the signal further into the progressive remote-cutoff vari-mu curve and tube saturation stage. |
| **MODEL (A / B / C)** | `model` | Choice: `0 = A`, `1 = B`, `2 = C` · Default: `A` | Instant circuit switch + smoothed sat/filters | Voicing matrix across `Detector`, `GainComputer`, and `TubeStage` (see Section 3 below). |
| **RECOVERY** | `recovery` | 11-position stepped switch: `HOLD`, `1`, `1.5`, `2`, `2.5`, `3`, `4`, `4.5`, `5`, `5.5`, `6` · Default: `3` | Synced to `release_ms` & `hold_mode` | Maps the 11 physical faceplate dots to authentic RS124-style release times (`50, 80, 130, 200, 300, 500, 780, 1150, 1550, 2000 ms`). Index `0` engages Abbey Road **HOLD** mode (`~30 s` control-grid bleed freeze). |
| **AUTOGAIN** | `autogain` | `OFF (false)` / `ON (true)` · Default: `ON` | `18 ms` 1-pole (`autoGainDbSmoother`) | Hybrid loudness-stabilized makeup gain: $\text{autoGainDb} = \text{clamp}\big(-(\text{inputDriveDb} + \text{trimDb}) + (0.35\,\widehat{GR}_{\text{static}} + 0.65\,GR_{\text{slow}}),\,-24,\,+24\big)$ where $GR_{\text{slow}}$ uses a `280 ms` non-pumping tracker. Keeps perceived loudness steady as `INPUT CONTROL` is pushed. |
| **SATURATION** | `saturation` | `0.0 .. 100.0%` (step `0.1`) · Default: `25.0%` | `8 ms` 1-pole at OS rate (`TubeStage`) | Scales tube plate drive, asymmetric dynamic bias shift $b$, push-pull even-order mismatch, and iron-core transformer LF hysteresis depth. Includes analytical loudness compensation (`0 .. +1.4 dB`) to neutralize soft-clipping level drop. |
| **OUTPUT ATTENUATOR (dB)** | `output_atten_db` | `-10.0 .. 0.0 dB` (step `0.05`) · Default: `0.0 dB` | `10 ms` 1-pole (`manualGainDbSmoother`) | Authentic hardware output attenuator summed with `makeup_gain_db` before the Dry/Wet blend stage. |
| **DRY / WET** | `dry_wet` | `0.0 .. 100.0%` (step `0.1`) · Default: `100.0%` | `10 ms` 1-pole (`wetMixSmoother`) | Latency-aligned parallel compression blend: $y = (1 - w)\,x_{\text{dry}}[n - D_{\text{OS}}] + w\,x_{\text{wet}}[n]$. The dry path passes through a pre-allocated fractional ring-buffer delay matching `Oversampler::getLatencySamples()` so 2x/4x parallel mixing has zero comb filtering. |

---

## 2. Extended Studio Calibration Bay Controls

| UI Control | APVTS ID | Range, Skew & Default | DSP Module & Exact Behavior |
| :--- | :--- | :--- | :--- |
| **THRESHOLD** | `threshold_db` | `-30.0 .. 0.0 dB` (linear) · Default: `-14.0 dB` | `GainComputer`: Center point $T$ of the $C^2$-smooth soft-knee transition. |
| **RATIO** | `ratio` | `1.5 .. 10.0 :1` (skew `0.55`) · Default: `4.0:1` | `GainComputer`: Asymptotic upper vari-mu ratio $R_{\max}$ approached progressively via $R_{\text{eff}}(e) = 1 + (R_{\max} - 1)[0.12 + 0.88\tanh(e / S_{\text{curve}})]$. |
| **ATTACK** | `attack_ms` | `0.1 .. 100.0 ms` (skew `0.35`) · Default: `12.0 ms` | `Detector`: Control-grid charging RC time constant $\tau_{\text{atk}} = 0.45 \times \text{attackMs} \times 10^{-3}$. |
| **RELEASE** | `release_ms` | `50.0 .. 2000.0 ms` (skew `0.38`) · Default: `280.0 ms` | `Detector`: Base release $T_{\text{rel}}$ feeding the dual-stage network: Fast Stage $= \text{clamp}(0.28\,T_{\text{rel}}, 25, 650\text{ ms})$; Slow Tail $= \text{clamp}(2.35\,T_{\text{rel}}, 140, 3800\text{ ms})$ (charged via `75 ms` lag). |
| **KNEE** | `knee_db` | `0.0 .. 24.0 dB` (linear) · Default: `12.0 dB` | `GainComputer`: Quadratic soft-knee width $W$ around threshold (`+2 dB` bonus width in Model A). |
| **MAKEUP GAIN** | `makeup_gain_db` | `-12.0 .. +24.0 dB` (linear) · Default: `0.0 dB` | `OutputStage`: Extended manual makeup gain summed additively with `output_atten_db` (clamped `[-24, +30] dB`). |
| **SC HPF** | `sc_hpf_hz` | `20.0 .. 500.0 Hz` (skew `0.42`) · Default: `20.0 Hz` | `Detector`: Stereo 2nd-order Butterworth (`12 dB/oct`, $Q = 0.7071$) high-pass filter in double precision. Bypassed cleanly at `<= 20.5 Hz`. |
| **OVERSAMPLING** | `oversampling` | `0 = Off (1x)`, `1 = 2x`, `2 = 4x` · Default: `2x` | `Oversampler`: Switches between pre-allocated 1x, 2x, and 4x polyphase IIR half-band oversamplers and matching pre-prepared `TubeStage` instances (0 audio-thread allocations). |
| **TOPOLOGY** | `topology` | `0 = Feedback`, `1 = Feed-Forward` · Default: `Feedback` | `PluginProcessor` + `GainComputer`: Feedback feeds previous compressed sample (`compL/R`) into `Detector` for self-regulating analog softness; Feed-Forward senses pre-compression driven input for tighter transient limiting. |
| **EXT SC** | `ext_sidechain` | `Off / On` · Default: `Off` | `PluginProcessor`: Routes optional JUCE stereo/mono Sidechain bus (`input bus 1`) through the drive/HPF detector when connected by the host; gracefully falls back to internal sensing if disconnected. |
| **XFMR** | `transformer` | `Off / On` · Default: `On` | `TubeStage`: Enables vintage iron-core transformer modeling (LF `< 115 Hz` hyperbolic magnetic hysteresis saturation + gentle `15.5 kHz` HF winding capacitance rolloff). |
| **LIMIT** | `safety_limiter` | `Off / On` · Default: `Off` | `OutputStage`: Transparent fast-attack (`50 µs` / `45 ms`) peak limiter + smooth hyperbolic ceiling catch at `-0.3 dBFS` (exact unity below ceiling). |
| **HOLD MODE** | `hold_mode` | `Off / On` · Default: `Off` | `Detector`: Engages `30 s` ultra-slow control-grid discharge bleed so gain reduction holds steady across silence/pauses without pumping room tone. |

---

## 3. Circuit Model Voicing Matrix (`MODEL A / B / C`)

| Parameter | Model A (`6386 Smooth Mastering`) | Model B (`RS124 / 6BA6 Classic Bus`) | Model C (`Modern Hot Vari-Mu`) |
| :--- | :--- | :--- | :--- |
| **Hybrid Detector RMS / Peak Blend** | `68% RMS / 32% Peak` | `52% RMS / 48% Peak` | `34% RMS / 66% Peak` |
| **Vari-Mu Curve Scale ($S_{\text{curve}}$)** | `12.5 dB` (widest, gentlest ramp) | `9.0 dB` (classic British bus glue) | `6.2 dB` (firmest ratio progression) |
| **Knee Bonus** | `+2.0 dB` | `0.0 dB` | `0.0 dB` |
| **Tube Base Plate Drive** | `0.85` | `1.15` | `1.48` |
| **Tube Base Bias Shift ($b_0$)** | `0.24` (subtle sweet H2) | `0.36` (rich RS124 warmth) | `0.44` (dense H2 + H3 bloom) |
| **Push-Pull Asymmetry Mismatch** | `0.065` | `0.115` | `0.135` |
| **Transformer LF Core Drive** | `1.35` | `1.85` | `2.20` |
| **Transformer HF Shelf @ 15.5 kHz** | `-0.65 dB` | `-1.25 dB` | `-0.95 dB` |

---

## 4. Gain Staging & Signal Flow Summary

```
Input (L/R) ──┬──────────────────────────────────────────────────────────► [Dry Delay Line (OS Latency)] ──┐
              │                                                                                             │
              ▼                                                                                             │
    [Input Drive + Trim] ──► [Vari-Mu Gain Reduction] ──► [Oversampler Up (1x/2x/4x)]                       │
              │                        ▲                            │                                       │
              │ (FF)                   │                            ▼                                       │
              └───► [Sidechain Select] │                 [TubeStage (6386/6BA6)]                            │
     Ext SC ──────►   + SC HPF (20-500)│                 (Bias Shift + Xfmr + DC)                           │
              ┌───►   + Hybrid RMS/Pk  │                            │                                       │
              │ (FB)        │          │                            ▼                                       │
              │             ▼          │                 [Oversampler Down]                                 │
              └───── [GainComputer] ───┘                            │                                       │
                     + Dual-Stage                                   ▼                                       │
                       Release/HOLD                    [AutoGain + Output Atten                             │
                                                        + Manual Makeup Gain]                               │
                                                                    │                                       │
                                                                    ▼                                       │
                                                          [Dry / Wet Blend] ◄───────────────────────────────┘
                                                                    │
                                                                    ▼
                                                       [Optional Safety Limiter]
                                                                    │
                                                                    ▼
                                                     [10 ms Clickless Power Bypass] ──► Output (L/R)
```
