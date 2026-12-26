#pragma once

#include "DSPUtils.h"
#include <array>

namespace LeviaDSP
{
    /**
     * Output Stage:
     *  - True loudness-stabilized Auto Makeup Gain (compensates input drive + GR smoothly)
     *  - Manual Output Attenuator (-10..0 dB) + Extended Makeup Gain (-12..+24 dB)
     *  - Latency-aligned Dry / Wet parallel blend (comb-filter-free at 2x / 4x oversampling)
     *  - Optional transparent Output Safety Limiter (-0.3 dBFS ceiling)
     *  - Clickless 10 ms exact unity-gain Power Bypass crossfade
     *  - Zero audio-thread allocations
     */
    class OutputStage
    {
    public:
        static constexpr int kMaxChannels    = 2;
        static constexpr int kMaxDelayBuffer = 128;

        void prepare(double sampleRate) noexcept;
        void reset() noexcept;

        void setParameters(double outputAttenDb,
                           double manualMakeupDb,
                           bool autoGainEnabled,
                           double inputDriveTotalDb,
                           double staticEstimatedGrDb,
                           double dryWetPct,
                           bool safetyLimiterEnabled,
                           bool powerEnabled,
                           double dryDelaySamples) noexcept;

        void processStereoSample(double dryL, double dryR,
                                 double wetL, double wetR,
                                 double currentGrDb,
                                 double& outL, double& outR) noexcept;

        /** Batched block processor: hoists wet/power/limiter states and writes float outputs directly. */
        void processStereoBlock(const double* dryL, const double* dryR,
                                const double* wetL, const double* wetR,
                                const double* grDb,
                                float* mainL, float* mainR,
                                bool isMono,
                                int numSamples,
                                double& outPeakL, double& outPeakR) noexcept;

        double getCurrentAutoGainDb() const noexcept { return autoGainDbState; }
        bool   isFullyBypassed()      const noexcept { return (powerRampTarget <= 0.0 && powerRampCurrent <= 0.0); }

    private:
        double readDelayedDry(int ch) const noexcept;
        void   applySafetyLimiter(double& L, double& R) noexcept;

        double sr = 48000.0;

        OnePoleSmoother manualGainDbSmoother;
        OnePoleSmoother autoGainDbSmoother;
        OnePoleSmoother wetMixSmoother;

        // 10 ms clickless linear ramp for exact 0.000 dB bit-accurate unity bypass
        double powerRampCurrent  = 1.0;
        double powerRampTarget   = 1.0;
        double powerRampStep     = 1.0 / 480.0;

        bool   autoGainOn        = true;
        bool   limiterOn         = false;
        double driveTotalDb      = 0.0;
        double staticEstGrDb     = 0.0;
        double dryLatency        = 0.0;
        int    dryDelayInt       = 0;
        double dryDelayFrac      = 0.0;

        double slowGrTrackCoeff  = 0.9999;
        double slowGrTrackDb     = 0.0;
        double autoGainDbState   = 0.0;
        double lastTotalGainDb   = -999.0;
        double lastTotalGainLin  = 1.0;

        std::array<std::array<double, kMaxDelayBuffer>, kMaxChannels> dryDelayBuf {};
        int delayWriteIdx = 0;

        double limAttackCoeff  = 0.0;
        double limReleaseCoeff = 0.999;
        double limGainEnv      = 1.0;
    };
} // namespace LeviaDSP
