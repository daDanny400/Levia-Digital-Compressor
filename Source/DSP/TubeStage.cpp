#include "TubeStage.h"
#include <cmath>
#include <algorithm>

namespace LeviaDSP
{
    void TubeStage::prepare(double oversampledRate) noexcept
    {
        osSampleRate = std::max(1000.0, oversampledRate);
        for (int ch = 0; ch < kMaxChannels; ++ch)
        {
            const auto idx = static_cast<size_t>(ch);
            satSmoothers[idx].prepare(osSampleRate, 8.0, satNorm);
            dcBlockers[idx].prepare(osSampleRate, 10.0);
        }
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

        const double u      = x * drive;
        const double tanhB  = std::tanh(bias);
        const double sech2B = std::max(0.15, 1.0 - tanhB * tanhB);
        double shaped       = (std::tanh(u + bias) - tanhB) / sech2B;

        // Push-pull tube pair asymmetry (even-order H2 warmth)
        const double asymScale = evenHarmAmt * activity;
        shaped += asymScale * (u * u) / (1.0 + std::abs(u));

        double y = shaped / drive;

        // Analytical loudness-matched auto gain compensation for soft-clipping compression
        const double compDb = clamp(0.45 * sat * (0.4 + 0.6 * grNorm), 0.0, 1.4);
        y *= dbToGain(compDb);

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
                const double lfSat   = std::tanh(lfState * coreDrive) / coreDrive;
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
} // namespace LeviaDSP
