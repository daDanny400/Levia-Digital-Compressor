#pragma once

#include "DSPUtils.h"
#include "../Parameters/ParameterIDs.h"

namespace LeviaDSP
{
    /**
     * Vari-Mu Sidechain & Program-Dependent Envelope Detector
     *
     * Features:
     *  - Stereo-linked 2nd-order Butterworth sidechain HPF (20-500 Hz)
     *  - Hybrid RMS + Peak instantaneous level sensing (model-voiced blend)
     *  - Smooth analog RC attack (0.1 - 100 ms)
     *  - Dual-stage program-dependent release (fast transient recovery + slow sustained tail)
     *  - Abbey Road RS124-style HOLD freeze mode
     *  - Zero allocations on the audio thread; denormal-safe throughout
     */
    class Detector
    {
    public:
        void prepare(double sampleRate) noexcept;
        void reset() noexcept;

        void setParameters(double attackMs,
                           double releaseMs,
                           double scHpfHz,
                           LeviaParams::TubeModel model,
                           bool holdEnabled) noexcept;

        /**
         * Process stereo sidechain samples through HPF and hybrid RMS+Peak detector.
         * Returns detected level in dBFS.
         */
        double detectLevelDb(double sidechainL, double sidechainR) noexcept;

        /**
         * Apply vari-mu control-grid ballistics (attack + dual-stage program-dependent release + HOLD)
         * to target gain reduction (in positive dB, where 0 = no compression, 6 = 6 dB GR).
         * Returns smoothed gain reduction in positive dB.
         */
        double processEnvelope(double targetGrDb) noexcept;

        double getCurrentGrDb() const noexcept { return currentGrDb; }

    private:
        void updateCoefficients() noexcept;

        double sr = 48000.0;

        double attackMsParam  = 12.0;
        double releaseMsParam = 280.0;
        double scHpfHzParam   = 20.0;
        bool   hpfActive      = false;
        bool   holdActive     = false;
        double rmsBlend       = 0.55;

        BiquadDF2T hpfL;
        BiquadDF2T hpfR;

        double rmsCoeff       = 0.999;
        double peakDecayCoeff = 0.99;
        double rmsSqState     = 0.0;
        double peakState      = 0.0;

        double attackCoeff      = 0.99;
        double fastReleaseCoeff = 0.999;
        double slowChargeCoeff  = 0.999;
        double slowReleaseCoeff = 0.9999;
        double holdBleedCoeff   = 0.99999;
        double finalSmoothCoeff = 0.95;

        double fastEnvDb   = 0.0;
        double slowEnvDb   = 0.0;
        double currentGrDb = 0.0;
    };
} // namespace LeviaDSP
