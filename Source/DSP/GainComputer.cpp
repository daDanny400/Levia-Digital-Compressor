#include "GainComputer.h"
#include <cmath>
#include <algorithm>

namespace LeviaDSP
{
    void GainComputer::setParameters(double thresholdDb,
                                     double maxRatio,
                                     double kneeDb,
                                     LeviaParams::TubeModel model,
                                     LeviaParams::DetectorTopology topology) noexcept
    {
        threshold   = clamp(thresholdDb, -42.0, 6.0);
        ratioMax    = clamp(maxRatio, 1.1, 12.0);
        knee        = clamp(kneeDb, 0.0, 24.0);
        tubeModel   = model;
        detTopology = topology;

        switch (tubeModel)
        {
            case LeviaParams::TubeModel::ModelA_Mastering6386:
                curveScaleDb = 12.5;
                break;
            case LeviaParams::TubeModel::ModelB_ClassicRS124:
                curveScaleDb = 9.0;
                break;
            case LeviaParams::TubeModel::ModelC_ModernVariMu:
                curveScaleDb = 6.2;
                break;
            default:
                curveScaleDb = 9.0;
                break;
        }

        invCurveScale = 1.0 / curveScaleDb;
        const double modelKneeAdd = (tubeModel == LeviaParams::TubeModel::ModelA_Mastering6386) ? 2.0 : 0.0;
        effKnee       = clamp(knee + modelKneeAdd, 0.0, 28.0);
        halfKnee      = 0.5 * effKnee;
        invTwoEffKnee = (effKnee > 0.05) ? (0.5 / effKnee) : 0.0;
        feedbackBoost = (detTopology == LeviaParams::DetectorTopology::Feedback) ? 1.45 : 1.0;
    }

    double GainComputer::estimateStaticGrDb(double inputDriveDb, double trimDb) const noexcept
    {
        const double nominalIn = -18.0 + inputDriveDb + trimDb;

        if (detTopology == LeviaParams::DetectorTopology::FeedForward)
            return computeGainReductionDb(nominalIn);

        double gr = 0.0;
        for (int i = 0; i < 6; ++i)
        {
            const double nextGr = computeGainReductionDb(nominalIn - gr);
            gr = 0.5 * gr + 0.5 * nextGr;
        }
        return clamp(gr, 0.0, 24.0);
    }
} // namespace LeviaDSP
