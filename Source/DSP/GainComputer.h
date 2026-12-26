#pragma once

#include "DSPUtils.h"
#include "../Parameters/ParameterIDs.h"

namespace LeviaDSP
{
    /**
     * Vari-Mu Progressive Gain Computer (6386 / 6BA6 Variable Transconductance Model)
     *
     *  - C2-smooth soft-knee transfer curve
     *  - Drive-dependent ratio: starts gentle (~1.15:1) near threshold and rises smoothly
     *    toward ratioMax via tanh(excess / curveScale)
     *  - Supports Feedback (authentic vari-mu) and Feed-Forward topologies
     *  - Model A / B / C circuit voicing
     */
    class GainComputer
    {
    public:
        void setParameters(double thresholdDb,
                           double maxRatio,
                           double kneeDb,
                           LeviaParams::TubeModel model,
                           LeviaParams::DetectorTopology topology) noexcept;

        inline double getEffectiveRatioAtExcess(double excessDb) const noexcept
        {
            if (excessDb <= 0.0)
                return 1.0;

            const double progress = fastTanh(excessDb * invCurveScale);
            const double rEff = 1.0 + (ratioMax - 1.0) * (0.12 + 0.88 * progress);
            return clamp(rEff, 1.0, 20.0);
        }

        inline double computeGainReductionDb(double detectorLevelDb) const noexcept
        {
            const double diff = detectorLevelDb - threshold;

            double excess = 0.0;
            if (effKnee > 0.05)
            {
                if (diff <= -halfKnee)
                    return 0.0;
                if (diff < halfKnee)
                {
                    const double t = diff + halfKnee;
                    excess = (t * t) * invTwoEffKnee;
                }
                else
                {
                    excess = diff;
                }
            }
            else
            {
                if (diff <= 0.0)
                    return 0.0;
                excess = diff;
            }

            const double effRatio = getEffectiveRatioAtExcess(excess);
            const double slope    = 1.0 - (1.0 / effRatio);
            return clamp(excess * slope * feedbackBoost, 0.0, 30.0);
        }

        double estimateStaticGrDb(double inputDriveDb, double trimDb) const noexcept;

    private:
        double threshold      = -14.0;
        double ratioMax       = 4.0;
        double knee           = 12.0;
        double curveScaleDb   = 9.5;
        double invCurveScale  = 1.0 / 9.5;
        double effKnee        = 14.0;
        double halfKnee       = 7.0;
        double invTwoEffKnee  = 1.0 / 28.0;
        double feedbackBoost  = 1.0;
        LeviaParams::TubeModel tubeModel = LeviaParams::TubeModel::ModelA_Mastering6386;
        LeviaParams::DetectorTopology detTopology = LeviaParams::DetectorTopology::Feedback;
    };
} // namespace LeviaDSP
