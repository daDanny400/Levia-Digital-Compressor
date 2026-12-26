#include "OutputStage.h"
#include <cmath>
#include <algorithm>

namespace LeviaDSP
{
    void OutputStage::prepare(double sampleRate) noexcept
    {
        sr = std::max(1000.0, sampleRate);

        manualGainDbSmoother.prepare(sr, 10.0, 0.0);
        autoGainDbSmoother.prepare(sr, 18.0, 0.0);
        wetMixSmoother.prepare(sr, 10.0, 1.0);

        powerRampStep    = 1.0 / std::max(1.0, 0.010 * sr); // Exact 10 ms clickless crossfade
        powerRampCurrent = 1.0;
        powerRampTarget  = 1.0;

        // Slow GR tracker (~280 ms) for smooth, non-pumping adaptive auto-makeup
        slowGrTrackCoeff = timeConstantToCoeff(0.280, sr);

        // Fast transparent safety limiter (-0.3 dBFS ceiling)
        limAttackCoeff  = timeConstantToCoeff(0.00005, sr); // 50 us fast peak grab
        limReleaseCoeff = timeConstantToCoeff(0.045, sr);   // 45 ms clean release

        reset();
    }

    void OutputStage::reset() noexcept
    {
        for (auto& buf : dryDelayBuf)
            buf.fill(0.0);
        delayWriteIdx   = 0;
        slowGrTrackDb   = 0.0;
        autoGainDbState = 0.0;
        limGainEnv      = 1.0;
    }

    void OutputStage::setParameters(double outputAttenDb,
                                    double manualMakeupDb,
                                    bool autoGainEnabled,
                                    double inputDriveTotalDb,
                                    double staticEstimatedGrDb,
                                    double dryWetPct,
                                    bool safetyLimiterEnabled,
                                    bool powerEnabled,
                                    double dryDelaySamples) noexcept
    {
        autoGainOn    = autoGainEnabled;
        limiterOn     = safetyLimiterEnabled;
        driveTotalDb  = clamp(inputDriveTotalDb, -24.0, 36.0);
        staticEstGrDb = clamp(staticEstimatedGrDb, 0.0, 24.0);
        dryLatency    = clamp(dryDelaySamples, 0.0, static_cast<double>(kMaxDelayBuffer - 3));
        dryDelayInt   = static_cast<int>(std::floor(dryLatency));
        dryDelayFrac  = dryLatency - static_cast<double>(dryDelayInt);

        manualGainDbSmoother.setTarget(clamp(outputAttenDb + manualMakeupDb, -24.0, 30.0));
        wetMixSmoother.setTarget(clamp(dryWetPct * 0.01, 0.0, 1.0));
        powerRampTarget = powerEnabled ? 1.0 : 0.0;
    }

    double OutputStage::readDelayedDry(int ch) const noexcept
    {
        const auto idx = static_cast<size_t>(ch == 0 ? 0 : 1);
        const int  idx0 = (delayWriteIdx - dryDelayInt) & (kMaxDelayBuffer - 1);
        if (dryDelayFrac <= 1.0e-5)
            return dryDelayBuf[idx][static_cast<size_t>(idx0)];

        const int    idx1 = (idx0 - 1) & (kMaxDelayBuffer - 1);
        const double s0   = dryDelayBuf[idx][static_cast<size_t>(idx0)];
        const double s1   = dryDelayBuf[idx][static_cast<size_t>(idx1)];
        return s0 + dryDelayFrac * (s1 - s0);
    }

    void OutputStage::applySafetyLimiter(double& L, double& R) noexcept
    {
        // -0.3 dBFS ceiling (~0.96605)
        constexpr double kCeiling = 0.9660508789898134;
        const double peak = std::max(std::abs(L), std::abs(R));

        double targetGain = 1.0;
        if (peak > kCeiling)
            targetGain = kCeiling / peak;

        if (targetGain < limGainEnv)
            limGainEnv = targetGain + limAttackCoeff * (limGainEnv - targetGain);
        else
            limGainEnv = targetGain + limReleaseCoeff * (limGainEnv - targetGain);

        limGainEnv = flushDenormal(clamp(limGainEnv, 0.01, 1.0));

        L *= limGainEnv;
        R *= limGainEnv;

        // Soft hyperbolic safety backstop only above ceiling (exact unity below kCeiling)
        auto softCatch = [kCeiling](double v) noexcept -> double
        {
            const double av = std::abs(v);
            if (av <= kCeiling)
                return v;
            const double headroom = 1.0 - kCeiling; // ~0.03395
            const double excess = (av - kCeiling) / headroom;
            const double outMag = kCeiling + headroom * fastTanh(excess);
            return (v >= 0.0) ? outMag : -outMag;
        };

        L = softCatch(L);
        R = softCatch(R);
    }

    void OutputStage::processStereoSample(double dryL, double dryR,
                                          double wetL, double wetR,
                                          double currentGrDb,
                                          double& outL, double& outR) noexcept
    {
        // Store dry samples in fixed ring buffer for latency-aligned parallel compression
        dryDelayBuf[0][static_cast<size_t>(delayWriteIdx)] = dryL;
        dryDelayBuf[1][static_cast<size_t>(delayWriteIdx)] = dryR;

        const double wetAmt = wetMixSmoother.getNext();
        double alignedDryL = dryL;
        double alignedDryR = dryR;
        if (wetAmt < 0.999999 && dryLatency > 1.0e-4)
        {
            alignedDryL = readDelayedDry(0);
            alignedDryR = readDelayedDry(1);
        }

        delayWriteIdx = (delayWriteIdx + 1) & (kMaxDelayBuffer - 1);

        // Smooth adaptive GR tracking for Auto Makeup
        slowGrTrackDb = flushDenormal(currentGrDb + slowGrTrackCoeff * (slowGrTrackDb - currentGrDb));

        // Hybrid Auto Makeup: balances input drive + actual/predicted compression cleanly
        double targetAutoDb = 0.0;
        if (autoGainOn)
        {
            const double effectiveGrComp = 0.35 * staticEstGrDb + 0.65 * slowGrTrackDb;
            targetAutoDb = clamp(-driveTotalDb + effectiveGrComp, -24.0, 24.0);
        }

        autoGainDbSmoother.setTarget(targetAutoDb);
        autoGainDbState = autoGainDbSmoother.getNext();

        const double manualDb   = manualGainDbSmoother.getNext();
        const double totalDb    = manualDb + autoGainDbState;
        if (std::abs(totalDb - lastTotalGainDb) > 1.0e-7)
        {
            lastTotalGainDb  = totalDb;
            lastTotalGainLin = fastDbToGain(totalDb);
        }
        const double totalGain = lastTotalGainLin;

        double procL = wetL * totalGain;
        double procR = wetR * totalGain;

        // Latency-aligned parallel Dry / Wet mix
        if (wetAmt < 0.999999)
        {
            const double dryAmt = 1.0 - wetAmt;
            procL = dryAmt * alignedDryL + wetAmt * procL;
            procR = dryAmt * alignedDryR + wetAmt * procR;
        }

        if (limiterOn)
            applySafetyLimiter(procL, procR);

        // Clickless 10 ms linear ramp to exact bit-accurate unity bypass
        if (powerRampCurrent < powerRampTarget)
            powerRampCurrent = std::min(powerRampTarget, powerRampCurrent + powerRampStep);
        else if (powerRampCurrent > powerRampTarget)
            powerRampCurrent = std::max(powerRampTarget, powerRampCurrent - powerRampStep);

        const double active = powerRampCurrent;
        if (active <= 0.0)
        {
            outL = dryL;
            outR = dryR;
        }
        else if (active >= 1.0)
        {
            outL = procL;
            outR = procR;
        }
        else
        {
            outL = (1.0 - active) * dryL + active * procL;
            outR = (1.0 - active) * dryR + active * procR;
        }
    }

    void OutputStage::processStereoBlock(const double* dryL, const double* dryR,
                                         const double* wetL, const double* wetR,
                                         const double* grDb,
                                         float* mainL, float* mainR,
                                         bool isMono,
                                         int numSamples,
                                         double& outPeakL, double& outPeakR) noexcept
    {
        double pkL = 0.0;
        double pkR = 0.0;

        // Fast specialized path when Power is settled ON and Dry/Wet is settled at 100% Wet
        const bool fastFullWet = (powerRampTarget >= 1.0 && powerRampCurrent >= 1.0)
                              && (wetMixSmoother.isSettled() && wetMixSmoother.getCurrent() >= 0.999999);

        if (fastFullWet)
        {
            int wIdx = delayWriteIdx;
            double slowGr = slowGrTrackDb;
            const double slowCoeff = slowGrTrackCoeff;
            const bool doAuto = autoGainOn;
            const bool doLim  = limiterOn;

            for (int i = 0; i < numSamples; ++i)
            {
                // Keep dry delay ring warm for instant click-free Dry/Wet automation
                dryDelayBuf[0][static_cast<size_t>(wIdx)] = dryL[i];
                dryDelayBuf[1][static_cast<size_t>(wIdx)] = dryR[i];
                wIdx = (wIdx + 1) & (kMaxDelayBuffer - 1);

                slowGr = grDb[i] + slowCoeff * (slowGr - grDb[i]);

                double targetAutoDb = 0.0;
                if (doAuto)
                {
                    const double effectiveGrComp = 0.35 * staticEstGrDb + 0.65 * slowGr;
                    targetAutoDb = clamp(-driveTotalDb + effectiveGrComp, -24.0, 24.0);
                }

                autoGainDbSmoother.setTarget(targetAutoDb);
                autoGainDbState = autoGainDbSmoother.getNext();

                const double totalDb = manualGainDbSmoother.getNext() + autoGainDbState;
                if (std::abs(totalDb - lastTotalGainDb) > 1.0e-7)
                {
                    lastTotalGainDb  = totalDb;
                    lastTotalGainLin = fastDbToGain(totalDb);
                }

                double oL = wetL[i] * lastTotalGainLin;
                double oR = wetR[i] * lastTotalGainLin;

                if (doLim)
                    applySafetyLimiter(oL, oR);

                if (!std::isfinite(oL)) oL = 0.0;
                if (!std::isfinite(oR)) oR = 0.0;

                pkL = std::max(pkL, std::abs(oL));
                pkR = std::max(pkR, std::abs(oR));

                mainL[i] = static_cast<float>(oL);
                if (!isMono)
                    mainR[i] = static_cast<float>(oR);
            }

            delayWriteIdx = wIdx;
            slowGrTrackDb = flushDenormal(slowGr);
            outPeakL = pkL;
            outPeakR = pkR;
            return;
        }

        // General path: handles parallel Dry/Wet delay interpolation and 10 ms Power crossfade
        for (int i = 0; i < numSamples; ++i)
        {
            double oL = 0.0;
            double oR = 0.0;
            processStereoSample(dryL[i], dryR[i], wetL[i], wetR[i], grDb[i], oL, oR);

            if (!std::isfinite(oL)) oL = 0.0;
            if (!std::isfinite(oR)) oR = 0.0;

            pkL = std::max(pkL, std::abs(oL));
            pkR = std::max(pkR, std::abs(oR));

            mainL[i] = static_cast<float>(oL);
            if (!isMono)
                mainR[i] = static_cast<float>(oR);
        }

        outPeakL = pkL;
        outPeakR = pkR;
    }
} // namespace LeviaDSP
