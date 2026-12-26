# Design Notes — Vari-Mu Modeling & Harmonic Performance

This document details the analog modeling architecture of **Levia Digital Compressor** and quantitatively analyzes its transfer curve, release ballistics, bias shift, and harmonic distortion spectrum across classic British variable-mu tube operating zones (EMI RS124, Altec 436B, Fairchild 670 / 6386).

---

## 1. Why Variable-Mu Feels Different from VCA / Optical / FET Compressors

In classic remote-cutoff tubes (`6386` dual-triode used in Fairchild 660/670 and Manley Vari-Mu; `6BA6` pentode used in Altec 436B and EMI RS124), the grid-wire pitch is wound non-uniformly so transconductance $g_m$ decays smoothly and approximately exponentially as negative control-grid bias $V_g$ increases:

$$g_m(V_g) \approx g_{m0}\,\exp\!\left(-\frac{|V_g|}{V_0}\right)$$

This physical law produces three iconic musical behaviors modeled explicitly in Levia Digital Compressor:

1. **Drive-Dependent Progressive Ratio (`GainComputer`)**:
   - Rather than snapping to a fixed ratio above threshold, effective ratio begins ultra-gently (`~1.15:1 – 2.2:1`) just past the knee and progressively stiffens as overdrive increases:
     $$R_{\text{eff}}(e) = 1 + (R_{\max} - 1)\cdot\left(0.12 + 0.88\,\tanh\!\left(\frac{e}{S_{\text{curve}}}\right)\right)$$
   - Verified measured curve (Model B, `Ratio = 5.0`, `Threshold = -14 dB`, `Knee = 12 dB`):
     - At `+2 dB` excess: **$R_{\text{eff}} = 2.25:1$** (transparent mastering glue)
     - At `+8 dB` excess: **$R_{\text{eff}} = 3.98:1$** (rich bus cohesion)
     - At `+20 dB` excess: **$R_{\text{eff}} = 4.92:1$** (firm tube limiting)
   - Combined with **Feedback Topology** (default, matching classic RS124 / 6386 vari-mu hardware), the closed-loop detector reads the *compressed* signal (`x - GR`), naturally rounding transients and preventing hard over-compression artifacts.

2. **Dual-Stage Program-Dependent Release + RS124 `HOLD` (`Detector`)**:
   - Real British vari-mu units use a two-capacitor sidechain RC network. Short snare or vocal plosive peaks only charge the fast capacitor (`0.28 × T_release`) and recover quickly, whereas sustained loud passages charge the slow tail capacitor (`75 ms` charge lag, `2.35 × T_release` discharge) so the mix glides out smoothly without pumping.
   - Measured release verification (`Release = 280 ms`, measured `150 ms` after signal drops):
     - After a **15 ms transient burst**: `38.07%` GR remaining (fast snappy recovery)
     - After a **450 ms sustained note**: `77.22%` GR remaining (silky slow tail)
     - In **`HOLD` mode**: `99.50%` GR retained (`~30 s` bleed freeze — authentic Abbey Road RS124 behavior for zero noise-floor breathing between phrases!)

3. **Gain-Reduction-Coupled Dynamic Bias Shift (`TubeStage`)**:
   - As negative control-grid voltage pushes the tube deeper into gain reduction, the operating Q-point slides into the lower curved region of the plate characteristic ($I_p$ vs $V_g$). Consequently, **harmonic warmth grows organically with compression depth**, not just static input level.
   - Our core shifted asymmetric transfer function:
     $$f(u, b) = \frac{\tanh(u + b) - \tanh(b)}{1 - \tanh^2(b)} + \alpha_{\text{even}}\,\frac{u^2}{1 + |u|}$$
     has exact quiescent zero ($f(0,b) = 0$) and exact unity small-signal derivative ($f'(0,b) = 1$), while its 2nd derivative ($-2\tanh b$) produces smooth **2nd harmonic (`H2`)** directly proportional to the GR-coupled bias shift $b$, and its 3rd derivative produces warm push-pull **3rd harmonic (`H3`)** soft compression.

---

## 2. Quantitative Harmonic Profile Across Operating Zones

The table below reports **actual DFT measurements** from `LeviaDSPTests` (`1 kHz` sine test tone, Model B `RS124 Classic`, `2x` oversampling at `48 kHz` base rate) across the three core musical operating zones of vintage vari-mu tube compression:

| Operating Zone | Levia Settings | Measured THD | Measured H2 (Even) | Measured H3 (Odd) | Sonic Character |
| :--- | :--- | :---: | :---: | :---: | :--- |
| **< 2 dB GR (Glue)** | `1.0 dB GR`, `15% Sat` | **0.30%** | `-57.21 dBc` | `-51.49 dBc` | Ultra-clean, open mastering sheen with transparent low-drive glue. |
| **3–6 dB GR (Sweet Spot)** | `5.0 dB GR`, `35% Sat` | **1.21%** | `-42.87 dBc` | `-40.27 dBc` | Warm, expensive bus cohesion with balanced H2+H3 tube bloom. |
| **> 8 dB GR (Pushed)** | `10.0 dB GR`, `75% Sat` | **5.96%** | `-27.96 dBc` | `-27.15 dBc` | Audible, lush asymmetric tube saturation & iron weight without harsh digital clipping. |

### Mastering-Grade Studio Calibration Extensions
While the main hardware faceplate provides an immediate, one-glance vintage vari-mu workflow (`INPUT CONTROL`, `MODEL A/B/C`, `RECOVERY 1-6/HOLD`, `AUTOGAIN`, `SATURATION`, `OUTPUT ATTENUATOR`, `DRY/WET`, `TRIM`), the collapsible **Studio Calibration Bay** adds precision mastering controls:
- Continuous `Threshold`, `Ratio`, `Attack (0.1–100 ms)`, `Release (50–2000 ms)`, and `Knee (0–24 dB)`
- `20–500 Hz` 12 dB/oct Sidechain High-Pass Filter (`23.85 dB` measured rejection of `60 Hz` at `250 Hz` HPF)
- Switchable **Feedback / Feed-Forward** detector topology & **External Sidechain** input
- Switchable **Off / 2x / 4x** zero-allocation polyphase IIR oversampling (verified **`-98.90 dBc`** alias floor at 2x and **`-109.38 dBc`** at 4x vs `-18.86 dBc` at 1x on a `13 kHz` hot tone!)
- Latency-aligned Dry/Wet parallel mixing (prevents comb filtering at 2x/4x oversampling)
- Optional transparent `-0.3 dBFS` Output Safety Limiter & switchable Iron-Core Transformer stage

---

## 3. Real-Time Efficiency & Verification Benchmarks

Measured via `LeviaPluginValidation` (compiled C++17 Release, stereo `48 kHz`, `2x` oversampling, Model B, Transformer ON, Feedback topology):
- **CPU Usage**: **`0.80%`** per stereo instance at `-O1` without LTO (nearly 4× faster after Padé `[9/8]` `fastTanh`, IEEE-754 `fastDbToGain`/`fastGainToDb`, inline `GainComputer`, cached base-rate & interleaved stereo `TubeStage::processStereoBlock`, batched `OutputStage::processStereoBlock`, and bypass fast-path — well below the `< 5%` target; typically `< 0.5%` under `-O3` + LTO on desktop x64 / Apple Silicon)
- **Instant DAW-Close Teardown**: **`0.55 ms`** across 4 simultaneous open instances (`SharedResourcePointer<SharedRenderResources>` releases all embedded fonts & software image caches on the UI thread before `DLL_PROCESS_DETACH`; lock-free atomic parameter flags + async latency updates + adaptive UI timer throttling prevent shutdown hangs/deadlocks)
- **Audio-Thread Heap Allocations**: **`0`** across continuous live parameter sweeps (`operator new` global guard)
- **Bypass Accuracy**: **`0.000000000`** sample error (`< 1e-15`) after `10 ms` clickless linear crossfade
- **Zipper Noise Check**: Maximum sample-to-sample delta `0.0172` under extreme abrupt block-to-block parameter jumps
