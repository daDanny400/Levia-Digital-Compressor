#include "Detector.h"
#include <cmath>
#include <algorithm>

namespace LeviaDSP
{
    void Detector::prepare(double sampleRate) noexcept
    {
        sr = std::max(1000.0, sampleRate);
        reset();
        updateCoefficients();
    }

    void Detector::reset() noexcept
    {
        hpfL.reset();
        hpfR.reset();
        rmsSqState  = 0.0;
        peakState   = 0.0;
        fastEnvDb   = 0.0;
        slowEnvDb   = 0.0;
        currentGrDb = 0.0;
    }

    void Detector::setParameters(double attackMs,
                                 double releaseMs,
                                 double scHpfHz,
                                 LeviaParams::TubeModel model,
                                 bool holdEnabled) noexcept
    {
        const bool timingChanged = (std::abs(attackMs - attackMsParam) > 1.0e-5)
                                || (std::abs(releaseMs - releaseMsParam) > 1.0e-4);
        const bool hpfChanged    = (std::abs(scHpfHz - scHpfHzParam) > 1.0e-4);

        attackMsParam  = clamp(attackMs, 0.1, 100.0);
        releaseMsParam = clamp(releaseMs, 50.0, 2000.0);
        scHpfHzParam   = clamp(scHpfHz, 20.0, 500.0);
        holdActive     = holdEnabled;

        switch (model)
        {
            case LeviaParams::TubeModel::ModelA_Mastering6386:
                rmsBlend = 0.68;
                break;
            case LeviaParams::TubeModel::ModelB_ClassicRS124:
                rmsBlend = 0.52;
                break;
            case LeviaParams::TubeModel::ModelC_ModernVariMu:
                rmsBlend = 0.34;
                break;
            default:
                rmsBlend = 0.55;
                break;
        }

        if (timingChanged)
            updateCoefficients();

        if (hpfChanged)
        {
            hpfActive = (scHpfHzParam > 20.5);
            if (hpfActive)
            {
                hpfL.setHighPass(sr, scHpfHzParam, 0.7071067811865476);
                hpfR.setHighPass(sr, scHpfHzParam, 0.7071067811865476);
            }
        }
    }

    void Detector::updateCoefficients() noexcept
    {
        rmsCoeff       = timeConstantToCoeff(0.016, sr);
        peakDecayCoeff = timeConstantToCoeff(0.0015, sr);

        const double attackSec = std::max(0.0001, attackMsParam * 0.001 * 0.45);
        attackCoeff = timeConstantToCoeff(attackSec, sr);

        const double baseRelSec = std::max(0.050, releaseMsParam * 0.001);
        const double fastRelSec = clamp(baseRelSec * 0.28, 0.025, 0.65);
        const double slowRelSec = clamp(baseRelSec * 2.35, 0.140, 3.80);

        fastReleaseCoeff = timeConstantToCoeff(fastRelSec, sr);
        slowChargeCoeff  = timeConstantToCoeff(0.075, sr);
        slowReleaseCoeff = timeConstantToCoeff(slowRelSec, sr);

        holdBleedCoeff   = timeConstantToCoeff(30.0, sr);
        finalSmoothCoeff = timeConstantToCoeff(0.0004, sr);

        hpfActive = (scHpfHzParam > 20.5);
        if (hpfActive)
        {
            hpfL.setHighPass(sr, scHpfHzParam, 0.7071067811865476);
            hpfR.setHighPass(sr, scHpfHzParam, 0.7071067811865476);
        }
    }

    double Detector::detectLevelDb(double sidechainL, double sidechainR) noexcept
    {
        double sL = sidechainL;
        double sR = sidechainR;

        if (hpfActive)
        {
            sL = hpfL.process(sL);
            sR = hpfR.process(sR);
        }

        const double instPower = 0.5 * (sL * sL + sR * sR);
        rmsSqState = flushDenormal(instPower + rmsCoeff * (rmsSqState - instPower));
        const double rmsLevel = std::sqrt(std::max(0.0, rmsSqState));

        const double instPeak = std::max(std::abs(sL), std::abs(sR));
        if (instPeak >= peakState)
            peakState = instPeak;
        else
            peakState = flushDenormal(instPeak + peakDecayCoeff * (peakState - instPeak));

        const double hybridLevel = rmsBlend * (rmsLevel * 1.4142135623730951)
                                 + (1.0 - rmsBlend) * peakState;

        return gainToDb(hybridLevel);
    }

    double Detector::processEnvelope(double targetGrDb) noexcept
    {
        const double target = std::max(0.0, targetGrDb);

        if (target > fastEnvDb)
        {
            fastEnvDb = target + attackCoeff * (fastEnvDb - target);
        }
        else
        {
            const double relCoeff = holdActive ? holdBleedCoeff : fastReleaseCoeff;
            fastEnvDb = target + relCoeff * (fastEnvDb - target);
        }
        fastEnvDb = flushDenormal(fastEnvDb);

        if (fastEnvDb > slowEnvDb)
        {
            slowEnvDb = fastEnvDb + slowChargeCoeff * (slowEnvDb - fastEnvDb);
        }
        else
        {
            const double relCoeff = holdActive ? holdBleedCoeff : slowReleaseCoeff;
            slowEnvDb = fastEnvDb + relCoeff * (slowEnvDb - fastEnvDb);
        }
        slowEnvDb = flushDenormal(slowEnvDb);

        const double combinedDb = (slowEnvDb > fastEnvDb)
            ? (fastEnvDb + 0.85 * (slowEnvDb - fastEnvDb))
            : fastEnvDb;

        currentGrDb = flushDenormal(combinedDb + finalSmoothCoeff * (currentGrDb - combinedDb));
        return currentGrDb;
    }
} // namespace LeviaDSP
