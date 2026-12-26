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

        double computeGainReductionDb(double detectorLevelDb) const noexcept;
        double getEffectiveRatioAtExcess(double excessDb) const noexcept;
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
