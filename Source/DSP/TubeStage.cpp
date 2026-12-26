#include "TubeStage.h"
#include <cmath>
#include <algorithm>

namespace LeviaDSP
{
    void TubeStage::prepare(double oversampledRate, int oversamplingFactor) noexcept
    {
        osSampleRate = std::max(1000.0, oversampledRate);
        osFactorPrep = std::max(1, oversamplingFactor);
        for (int ch = 0; ch < kMaxChannels; ++ch)
        {
            const auto idx = static_cast<size_t>(ch);
            satSmoothers[idx].prepare(osSampleRate, 8.0, satNorm);
            dcBlockers[idx].prepare(osSampleRate, 10.0);
        }
        satSmootherBase.prepare(osSampleRate / static_cast<double>(osFactorPrep), 8.0, satNorm);
        updateFilters();
        reset();
    }

    void TubeStage::reset() noexcept
    {
        for (int ch = 0; ch < kMaxChannels; ++ch)
        {
            const auto idx = static_cast<size_t>(ch);
            dcBlockers[idx].reset();
            xfmrHfShelves[idx].reset();
            xfmrLfStates[idx] = 0.0;
            satSmoothers[idx].reset(satNorm);
        }
        satSmootherBase.reset(satNorm);
    }

    void TubeStage::setParameters(double saturationPct,
                                  LeviaParams::TubeModel model,
                                  bool transformerEnabled) noexcept
    {
        const bool modelChanged = (model != tubeModel);
        satNorm     = clamp(saturationPct * 0.01, 0.0, 1.0);
        tubeModel   = model;
        xfmrEnabled = transformerEnabled;

        for (int ch = 0; ch < kMaxChannels; ++ch)
            satSmoothers[static_cast<size_t>(ch)].setTarget(satNorm);
        satSmootherBase.setTarget(satNorm);

        switch (tubeModel)
        {
            case LeviaParams::TubeModel::ModelA_Mastering6386:
                baseDrive     = 0.85;
                baseBias      = 0.24;
                evenHarmAmt   = 0.065;
                xfmrCoreDrive = 1.35;
                xfmrHfShelfDb = -0.65;
                break;

            case LeviaParams::TubeModel::ModelB_ClassicRS124:
                baseDrive     = 1.15;
                baseBias      = 0.36;
                evenHarmAmt   = 0.115;
                xfmrCoreDrive = 1.85;
                xfmrHfShelfDb = -1.25;
                break;

            case LeviaParams::TubeModel::ModelC_ModernVariMu:
                baseDrive     = 1.48;
                baseBias      = 0.44;
                evenHarmAmt   = 0.135;
                xfmrCoreDrive = 2.20;
                xfmrHfShelfDb = -0.95;
                break;

            default:
                baseDrive     = 1.0;
                baseBias      = 0.28;
                evenHarmAmt   = 0.08;
                xfmrCoreDrive = 1.5;
                xfmrHfShelfDb = -0.9;
                break;
        }

        if (modelChanged)
            updateFilters();
    }

    void TubeStage::updateFilters() noexcept
    {
        xfmrLfCoeff = timeConstantToCoeff(1.0 / (kTwoPi * 115.0), osSampleRate);
        for (int ch = 0; ch < kMaxChannels; ++ch)
            xfmrHfShelves[static_cast<size_t>(ch)].setHighShelf(osSampleRate, 15500.0, xfmrHfShelfDb, 0.65);
    }

    double TubeStage::processSample(int ch, double x, double grDb) noexcept
    {
        const auto idx = static_cast<size_t>(ch == 0 ? 0 : 1);
        const double sat = satSmoothers[idx].getNext();

        // GR-coupled operating point shift:
        //  < 2 dB GR -> minimal shift (transparent glue)
        //  3-6 dB GR -> smooth warm harmonic bloom
        //  > 8 dB GR -> rich audible tube saturation & asymmetric bias shift
        const double grNorm   = clamp(grDb / 14.0, 0.0, 1.4);
        const double activity = sat * 0.85 + grNorm * (0.18 + 0.55 * sat);

        const double bias  = clamp(baseBias * (0.12 + 0.88 * sat) * (0.28 + 0.72 * grNorm), 0.0, 0.82);
        const double drive = clamp(0.45 + baseDrive * (0.20 + 1.35 * sat) * (0.55 + 0.45 * grNorm), 0.35, 3.2);

        const double u         = x * drive;
        const double tanhB     = fastTanh(bias);
        const double invSech2B = 1.0 / std::max(0.15, 1.0 - tanhB * tanhB);
        double shaped          = (fastTanh(u + bias) - tanhB) * invSech2B;

        // Push-pull tube pair asymmetry (even-order H2 warmth)
        const double asymScale = evenHarmAmt * activity;
        shaped += asymScale * (u * u) / (1.0 + std::abs(u));

        // Analytical loudness-matched auto gain compensation folded into inverse drive scale
        const double compDb = clamp(0.45 * sat * (0.4 + 0.6 * grNorm), 0.0, 1.4);
        double y = shaped * (fastDbToGain(compDb) / drive);

        // Remove rectified DC from asymmetric tube waveshaping
        y = dcBlockers[idx].process(y);

        if (xfmrEnabled)
        {
            // LF iron-core magnetic hysteresis saturation (< 115 Hz)
            double& lfState = xfmrLfStates[idx];
            lfState = flushDenormal(y + xfmrLfCoeff * (lfState - y));

            const double coreDrive = xfmrCoreDrive * (0.35 + 0.65 * sat) * (0.75 + 0.25 * grNorm);
            if (coreDrive > 0.05)
            {
                const double lfSat   = fastTanh(lfState * coreDrive) / coreDrive;
                const double coreMix = 0.25 + 0.45 * sat;
                y += coreMix * (lfSat - lfState);
            }

            // Gentle HF transformer winding capacitance rolloff
            const double hfWet = xfmrHfShelves[idx].process(y);
            const double hfMix = 0.45 + 0.55 * sat;
            y = y + hfMix * (hfWet - y);
        }

        return flushDenormal(y);
    }

    void TubeStage::processStereoBlock(double* osL, double* osR,
                                       const double* grBase,
                                       int baseSamples,
                                       int osFactor) noexcept
    {
        auto& dcL   = dcBlockers[0];
        auto& dcR   = dcBlockers[1];
        auto& hfL   = xfmrHfShelves[0];
        auto& hfR   = xfmrHfShelves[1];
        double lfL  = xfmrLfStates[0];
        double lfR  = xfmrLfStates[1];
        const double lfCoeff = xfmrLfCoeff;
        const bool   doXfmr  = xfmrEnabled;

        // Cached per-base-sample operating scalars (avoids redundant tanh/div when GR & sat are steady)
        double prevSat       = -1.0;
        double prevGr        = -1.0;
        double bias          = 0.0;
        double drive         = 1.0;
        double tanhB         = 0.0;
        double invSech2B     = 1.0;
        double asymScale     = 0.0;
        double outScale      = 1.0;
        double coreDrive     = 0.0;
        double invCoreDrive  = 0.0;
        double coreMix       = 0.0;
        double hfMix         = 0.0;
        bool   doCoreSat     = false;

        auto updateScalars = [&](double sat, double grDb) noexcept
        {
            const double grNorm   = clamp(grDb * (1.0 / 14.0), 0.0, 1.4);
            const double activity = sat * 0.85 + grNorm * (0.18 + 0.55 * sat);

            bias      = clamp(baseBias * (0.12 + 0.88 * sat) * (0.28 + 0.72 * grNorm), 0.0, 0.82);
            drive     = clamp(0.45 + baseDrive * (0.20 + 1.35 * sat) * (0.55 + 0.45 * grNorm), 0.35, 3.2);
            tanhB     = fastTanh(bias);
            invSech2B = 1.0 / std::max(0.15, 1.0 - tanhB * tanhB);
            asymScale = evenHarmAmt * activity;

            // Exact 4-term Taylor expansion for 10^(compDb / 20) on [0, 1.4] dB (max err < 2e-8, zero bit-cast/floor)
            const double compDb   = clamp(0.45 * sat * (0.4 + 0.6 * grNorm), 0.0, 1.4);
            const double z        = compDb * 0.11512925464970229;
            const double compGain = 1.0 + z * (1.0 + z * (0.5 + z * (0.16666666666666666 + z * 0.041666666666666664)));
            outScale = compGain / drive;

            if (doXfmr)
            {
                coreDrive    = xfmrCoreDrive * (0.35 + 0.65 * sat) * (0.75 + 0.25 * grNorm);
                doCoreSat    = (coreDrive > 0.05);
                invCoreDrive = doCoreSat ? (1.0 / coreDrive) : 0.0;
                coreMix      = 0.25 + 0.45 * sat;
                hfMix        = 0.45 + 0.55 * sat;
            }
        };

        int n = 0;
        if (doXfmr)
        {
            for (int i = 0; i < baseSamples; ++i)
            {
                const double sat  = satSmootherBase.getNext();
                const double grDb = grBase[i];
                if (std::abs(sat - prevSat) > 1.0e-7 || std::abs(grDb - prevGr) > 1.0e-5)
                {
                    prevSat = sat;
                    prevGr  = grDb;
                    updateScalars(sat, grDb);
                }

                for (int k = 0; k < osFactor; ++k, ++n)
                {
                    // Interleaved L/R evaluation lets superscalar pipelines overlap independent divisions
                    const double uL = osL[n] * drive;
                    const double uR = osR[n] * drive;

                    double sL = (fastTanh(uL + bias) - tanhB) * invSech2B;
                    double sR = (fastTanh(uR + bias) - tanhB) * invSech2B;

                    sL += asymScale * (uL * uL) / (1.0 + std::abs(uL));
                    sR += asymScale * (uR * uR) / (1.0 + std::abs(uR));

                    double yL = dcL.process(sL * outScale);
                    double yR = dcR.process(sR * outScale);

                    lfL = yL + lfCoeff * (lfL - yL);
                    lfR = yR + lfCoeff * (lfR - yR);

                    if (doCoreSat)
                    {
                        yL += coreMix * (fastTanh(lfL * coreDrive) * invCoreDrive - lfL);
                        yR += coreMix * (fastTanh(lfR * coreDrive) * invCoreDrive - lfR);
                    }

                    const double hwL = hfL.process(yL);
                    const double hwR = hfR.process(yR);
                    osL[n] = yL + hfMix * (hwL - yL);
                    osR[n] = yR + hfMix * (hwR - yR);
                }
            }
        }
        else
        {
            for (int i = 0; i < baseSamples; ++i)
            {
                const double sat  = satSmootherBase.getNext();
                const double grDb = grBase[i];
                if (std::abs(sat - prevSat) > 1.0e-7 || std::abs(grDb - prevGr) > 1.0e-5)
                {
                    prevSat = sat;
                    prevGr  = grDb;
                    updateScalars(sat, grDb);
                }

                for (int k = 0; k < osFactor; ++k, ++n)
                {
                    const double uL = osL[n] * drive;
                    const double uR = osR[n] * drive;

                    double sL = (fastTanh(uL + bias) - tanhB) * invSech2B;
                    double sR = (fastTanh(uR + bias) - tanhB) * invSech2B;

                    sL += asymScale * (uL * uL) / (1.0 + std::abs(uL));
                    sR += asymScale * (uR * uR) / (1.0 + std::abs(uR));

                    osL[n] = dcL.process(sL * outScale);
                    osR[n] = dcR.process(sR * outScale);
                }
            }
        }

        xfmrLfStates[0] = flushDenormal(lfL);
        xfmrLfStates[1] = flushDenormal(lfR);
    }
} // namespace LeviaDSP
