#pragma once

#include "DSPUtils.h"
#include "../Parameters/ParameterIDs.h"
#include <array>

namespace LeviaDSP
{
    /**
     * Variable-Mu Tube & Transformer Saturation Stage (6386 / 6BA6 Character)
     *
     * Runs inside the Oversampler (1x / 2x / 4x) for alias-free harmonic generation.
     *
     * Modeling stages:
     *  1. GR-coupled dynamic bias shift: increasing gain reduction shifts the tube operating
     *     point along the remote-cutoff plate curvature, growing even+odd harmonics organically.
     *  2. Unity-derivative asymmetric tube waveshaper:
     *       f(u, b) = (tanh(u + b) - tanh(b)) / (1 - tanh(b)^2) + asymMismatch(u)
     *  3. 10 Hz double-precision DC blocker eliminating asymmetric rectification offset.
     *  4. Optional vintage iron-core transformer coloration (LF core saturation + gentle HF rolloff).
     *  5. Automatic loudness compensation across 0-100% Saturation.
     */
    class TubeStage
    {
    public:
        static constexpr int kMaxChannels = 2;

        void prepare(double oversampledRate, int oversamplingFactor = 1) noexcept;
        void reset() noexcept;

        void setParameters(double saturationPct,
                           LeviaParams::TubeModel model,
                           bool transformerEnabled) noexcept;

        double processSample(int ch, double x, double grDb) noexcept;

        /**
         * High-throughput stereo oversampled block processor.
         * Hoists GR-coupled bias, drive, compensation, and transformer parameters to base rate
         * (4x less control work at 2x OS, 8x less at 4x OS) with zero libm calls in the inner loop.
         */
        void processStereoBlock(double* osL, double* osR,
                                const double* grBase,
                                int baseSamples,
                                int osFactor) noexcept;

    private:
        void updateFilters() noexcept;

        double osSampleRate = 96000.0;
        int    osFactorPrep = 1;

        double satNorm     = 0.25;
        bool   xfmrEnabled = true;
        LeviaParams::TubeModel tubeModel = LeviaParams::TubeModel::ModelA_Mastering6386;

        double baseDrive     = 0.85;
        double baseBias      = 0.24;
        double evenHarmAmt   = 0.065;
        double xfmrCoreDrive = 1.35;
        double xfmrHfShelfDb = -0.65;

        std::array<DCBlocker,  kMaxChannels> dcBlockers;
        std::array<BiquadDF2T, kMaxChannels> xfmrHfShelves;
        std::array<double,     kMaxChannels> xfmrLfStates { 0.0, 0.0 };
        double xfmrLfCoeff = 0.99;

        // Per-channel smoothers for single-sample API + base-rate smoother for stereo block API
        std::array<OnePoleSmoother, kMaxChannels> satSmoothers;
        OnePoleSmoother satSmootherBase;
    };
} // namespace LeviaDSP
