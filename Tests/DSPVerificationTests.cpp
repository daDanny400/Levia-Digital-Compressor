#include <iostream>
#include <vector>
#include <cmath>
#include <chrono>
#include <iomanip>
#include <cassert>

#include "DSP/DSPUtils.h"
#include "DSP/Detector.h"
#include "DSP/GainComputer.h"
#include "DSP/TubeStage.h"
#include "DSP/Oversampler.h"
#include "DSP/OutputStage.h"

namespace
{
    int gFailures = 0;

    void check(bool cond, const std::string& msg)
    {
        if (cond)
        {
            std::cout << "  [PASS] " << msg << "\n";
        }
        else
        {
            std::cerr << "  [FAIL] " << msg << "\n";
            ++gFailures;
        }
    }

    // Measure harmonic amplitudes (H1..H5) and THD% of a steady-state sine signal via exact DFT
    struct HarmonicReport
    {
        double h1Db = -120.0;
        double h2Db = -120.0;
        double h3Db = -120.0;
        double thdPct = 0.0;
        double rmsDb = -120.0;
    };

    HarmonicReport analyzeSineHarmonics(const std::vector<double>& sig, double sampleRate, double freqHz)
    {
        const size_t N = sig.size();
        auto magAt = [&](double f) -> double
        {
            double re = 0.0, im = 0.0;
            for (size_t n = 0; n < N; ++n)
            {
                // Hann window for clean spectral estimation
                const double w = 0.5 * (1.0 - std::cos(LeviaDSP::kTwoPi * static_cast<double>(n) / static_cast<double>(N)));
                const double phase = LeviaDSP::kTwoPi * f * static_cast<double>(n) / sampleRate;
                re += sig[n] * w * std::cos(phase);
                im -= sig[n] * w * std::sin(phase);
            }
            return (2.0 / (static_cast<double>(N) * 0.5)) * std::sqrt(re * re + im * im);
        };

        const double a1 = magAt(freqHz);
        const double a2 = magAt(freqHz * 2.0);
        const double a3 = magAt(freqHz * 3.0);
        const double a4 = magAt(freqHz * 4.0);
        const double a5 = magAt(freqHz * 5.0);

        double sumSq = 0.0;
        for (double v : sig) sumSq += v * v;
        const double rms = std::sqrt(sumSq / static_cast<double>(N));

        HarmonicReport r;
        r.h1Db   = LeviaDSP::gainToDb(a1);
        r.h2Db   = LeviaDSP::gainToDb(a2) - r.h1Db; // dBc relative to fundamental
        r.h3Db   = LeviaDSP::gainToDb(a3) - r.h1Db;
        r.thdPct = (a1 > 1e-9) ? (100.0 * std::sqrt(a2*a2 + a3*a3 + a4*a4 + a5*a5) / a1) : 0.0;
        r.rmsDb  = LeviaDSP::gainToDb(rms);
        return r;
    }
} // namespace

int main()
{
    std::cout << "=== Levia Digital Compressor - DSP Verification Suite ===\n\n";

    // 1. Progressive Vari-Mu Transfer Curve Test
    std::cout << "[1] Progressive Vari-Mu Transfer Curve:\n";
    {
        LeviaDSP::GainComputer gc;
        gc.setParameters(-14.0, 5.0, 12.0,
                         LeviaParams::TubeModel::ModelB_ClassicRS124,
                         LeviaParams::DetectorTopology::FeedForward);

        const double rLow  = gc.getEffectiveRatioAtExcess(2.0);
        const double rMid  = gc.getEffectiveRatioAtExcess(8.0);
        const double rHigh = gc.getEffectiveRatioAtExcess(20.0);

        std::cout << std::fixed << std::setprecision(2)
                  << "    Effective Ratio: @+2dB=" << rLow << ":1, @+8dB=" << rMid << ":1, @+20dB=" << rHigh << ":1\n";

        check(rLow > 1.1 && rLow < 2.5, "Gentle low-drive vari-mu ratio (< 2.5:1 at +2 dB excess)");
        check(rMid > rLow && rHigh > rMid, "Ratio increases monotonically with drive (authentic vari-mu)");
        check(gc.computeGainReductionDb(-30.0) <= 1.0e-9, "Zero GR well below threshold");
        check(gc.computeGainReductionDb(-14.0) > 0.0, "Soft knee begins smoothly at threshold");
    }

    // 2. Dual-Stage Program-Dependent Release & HOLD Mode Test
    std::cout << "\n[2] Dual-Stage Program-Dependent Release & RS124 HOLD:\n";
    {
        constexpr double fs = 48000.0;
        LeviaDSP::Detector detShort, detLong, detHold;
        detShort.prepare(fs);
        detLong.prepare(fs);
        detHold.prepare(fs);

        detShort.setParameters(2.0, 280.0, 20.0, LeviaParams::TubeModel::ModelB_ClassicRS124, false);
        detLong.setParameters (2.0, 280.0, 20.0, LeviaParams::TubeModel::ModelB_ClassicRS124, false);
        detHold.setParameters (2.0, 280.0, 20.0, LeviaParams::TubeModel::ModelB_ClassicRS124, true);

        // Short 15 ms transient burst vs sustained 450 ms compression
        for (int i = 0; i < static_cast<int>(0.015 * fs); ++i) detShort.processEnvelope(10.0);
        for (int i = 0; i < static_cast<int>(0.450 * fs); ++i) detLong.processEnvelope(10.0);
        for (int i = 0; i < static_cast<int>(0.150 * fs); ++i) detHold.processEnvelope(8.0);

        const double shortStart = detShort.getCurrentGrDb();
        const double longStart  = detLong.getCurrentGrDb();
        const double holdStart  = detHold.getCurrentGrDb();

        // Release for 150 ms with 0 dB target
        for (int i = 0; i < static_cast<int>(0.150 * fs); ++i)
        {
            detShort.processEnvelope(0.0);
            detLong.processEnvelope(0.0);
            detHold.processEnvelope(0.0);
        }

        const double shortRemainFrac = detShort.getCurrentGrDb() / std::max(0.001, shortStart);
        const double longRemainFrac  = detLong.getCurrentGrDb()  / std::max(0.001, longStart);
        const double holdRemainFrac  = detHold.getCurrentGrDb()  / std::max(0.001, holdStart);

        std::cout << "    Remaining GR after 150 ms release: shortBurst=" << (shortRemainFrac * 100.0)
                  << "%, sustained=" << (longRemainFrac * 100.0)
                  << "%, HOLD=" << (holdRemainFrac * 100.0) << "%\n";

        check(longRemainFrac > shortRemainFrac + 0.15, "Sustained signal exhibits significantly slower tail than brief transient");
        check(holdRemainFrac > 0.96, "HOLD mode freezes gain reduction (>96% retained after 150 ms)");
    }

    // 3. Sidechain HPF Attenuation Test (20-500 Hz)
    std::cout << "\n[3] Sidechain High-Pass Filter (20-500 Hz):\n";
    {
        constexpr double fs = 48000.0;
        LeviaDSP::Detector detFlat, detHpf;
        detFlat.prepare(fs);
        detHpf.prepare(fs);
        detFlat.setParameters(5.0, 200.0, 20.0,  LeviaParams::TubeModel::ModelA_Mastering6386, false);
        detHpf.setParameters (5.0, 200.0, 250.0, LeviaParams::TubeModel::ModelA_Mastering6386, false);

        double lvlFlat = -120.0, lvlHpf = -120.0;
        for (int i = 0; i < 12000; ++i)
        {
            const double x = 0.5 * std::sin(LeviaDSP::kTwoPi * 60.0 * static_cast<double>(i) / fs);
            lvlFlat = detFlat.detectLevelDb(x, x);
            lvlHpf  = detHpf.detectLevelDb(x, x);
        }
        const double attenDb = lvlFlat - lvlHpf;
        std::cout << "    60 Hz sidechain attenuation @ 250 Hz HPF: " << attenDb << " dB\n";
        check(attenDb > 20.0, "2nd-order Butterworth SC HPF strongly attenuates 60 Hz sub-bass (>20 dB at 250 Hz)");
    }

    // 4. Tube Stage Sound Targets & Harmonic Growth (Even + Odd + Bias Shift)
    std::cout << "\n[4] Tube Stage Harmonic Profile & Sound Targets:\n";
    {
        constexpr double fs = 96000.0; // 2x of 48 kHz
        constexpr double f0 = 1000.0;
        constexpr int    warmup = 9600;
        constexpr int    N = 19200;

        auto runCase = [&](double satPct, double grDb, double amp) -> HarmonicReport
        {
            LeviaDSP::TubeStage ts;
            ts.prepare(fs);
            ts.setParameters(satPct, LeviaParams::TubeModel::ModelB_ClassicRS124, true);

            for (int i = 0; i < warmup; ++i)
                ts.processSample(0, amp * std::sin(LeviaDSP::kTwoPi * f0 * i / fs), grDb);

            std::vector<double> out(N);
            for (int i = 0; i < N; ++i)
                out[static_cast<size_t>(i)] = ts.processSample(0, amp * std::sin(LeviaDSP::kTwoPi * f0 * (warmup + i) / fs), grDb);

            return analyzeSineHarmonics(out, fs, f0);
        };

        const auto repClean = runCase(15.0,  1.0, 0.25); // < 2 dB GR: transparent glue
        const auto repWarm  = runCase(35.0,  5.0, 0.35); // 3-6 dB GR: warm expensive compression
        const auto repPush  = runCase(75.0, 10.0, 0.50); // > 8 dB GR: audible tube saturation

        std::cout << "    <2 dB GR (15% sat):  THD=" << repClean.thdPct << "%  H2=" << repClean.h2Db << " dBc  H3=" << repClean.h3Db << " dBc\n";
        std::cout << "    5 dB GR  (35% sat):  THD=" << repWarm.thdPct  << "%  H2=" << repWarm.h2Db  << " dBc  H3=" << repWarm.h3Db  << " dBc\n";
        std::cout << "    10 dB GR (75% sat):  THD=" << repPush.thdPct  << "%  H2=" << repPush.h2Db  << " dBc  H3=" << repPush.h3Db  << " dBc\n";

        check(repClean.thdPct < 0.6, "Transparent low THD at < 2 dB GR");
        check(repWarm.thdPct > repClean.thdPct && repPush.thdPct > repWarm.thdPct,
              "Harmonic distortion grows organically with GR bias shift and saturation");
        check(repPush.h2Db > -52.0 && repPush.h3Db > -58.0,
              "Asymmetric vari-mu tube produces musical even (H2) AND odd (H3) harmonics");
        check(repPush.thdPct > 1.0 && repPush.thdPct < 12.0,
              "Audible yet smooth tube saturation (>1% THD, never harsh hard clipping)");
    }

    // 5. Oversampling Anti-Aliasing Rejection (1x vs 2x vs 4x at 13 kHz high-freq tone)
    std::cout << "\n[5] Oversampling Anti-Aliasing Verification (1x vs 2x vs 4x):\n";
    {
        constexpr double fs = 48000.0;
        constexpr double fTone = 13000.0; // 3rd harmonic 39 kHz folds to 9 kHz if un-oversampled!
        constexpr int blockSize = 512;
        constexpr int totalBlocks = 24;

        auto measureAliasAt9kHz = [&](LeviaParams::OversamplingMode mode) -> double
        {
            LeviaDSP::Oversampler os;
            os.prepare(fs, blockSize, 2);
            os.setMode(mode);

            LeviaDSP::TubeStage ts;
            ts.prepare(os.getOversampledRate());
            ts.setParameters(90.0, LeviaParams::TubeModel::ModelC_ModernVariMu, false);

            std::vector<double> captured;
            captured.reserve(blockSize * totalBlocks);

            std::vector<double> bufL(blockSize), bufR(blockSize);
            int sampleCounter = 0;
            for (int b = 0; b < totalBlocks; ++b)
            {
                for (int i = 0; i < blockSize; ++i)
                {
                    const double s = 0.7 * std::sin(LeviaDSP::kTwoPi * fTone * (sampleCounter++) / fs);
                    bufL[static_cast<size_t>(i)] = s;
                    bufR[static_cast<size_t>(i)] = s;
                }

                double* ptrs[2] = { bufL.data(), bufR.data() };
                juce::dsp::AudioBlock<double> blk(ptrs, 2, blockSize);
                auto osBlk = os.processSamplesUp(blk);
                const int osN = static_cast<int>(osBlk.getNumSamples());
                double* oL = osBlk.getChannelPointer(0);
                double* oR = osBlk.getChannelPointer(1);
                for (int n = 0; n < osN; ++n)
                {
                    oL[n] = ts.processSample(0, oL[n], 10.0);
                    oR[n] = ts.processSample(1, oR[n], 10.0);
                }
                os.processSamplesDown(blk);

                if (b >= 6) // skip warmup
                    captured.insert(captured.end(), bufL.begin(), bufL.end());
            }

            // Compute aliased component at 9000 Hz (48k - 3*13k) relative to 13 kHz fundamental
            auto binMag = [&](double f)
            {
                double re = 0.0, im = 0.0;
                const size_t N = captured.size();
                for (size_t n = 0; n < N; ++n)
                {
                    const double w = 0.5 * (1.0 - std::cos(LeviaDSP::kTwoPi * n / N));
                    const double p = LeviaDSP::kTwoPi * f * n / fs;
                    re += captured[n] * w * std::cos(p);
                    im -= captured[n] * w * std::sin(p);
                }
                return std::sqrt(re * re + im * im);
            };
            const double fund  = binMag(13000.0);
            const double alias = binMag(9000.0);
            return LeviaDSP::gainToDb(alias / std::max(1e-12, fund));
        };

        const double alias1x = measureAliasAt9kHz(LeviaParams::OversamplingMode::Off_1x);
        const double alias2x = measureAliasAt9kHz(LeviaParams::OversamplingMode::OS_2x);
        const double alias4x = measureAliasAt9kHz(LeviaParams::OversamplingMode::OS_4x);

        std::cout << "    Folded 9 kHz alias level: 1x=" << alias1x << " dBc, 2x=" << alias2x
                  << " dBc, 4x=" << alias4x << " dBc\n";

        check(alias2x < alias1x - 18.0, "2x oversampling suppresses high-frequency aliasing by > 18 dB");
        check(alias4x < alias2x - 10.0 || alias4x < -75.0, "4x oversampling further crushes aliasing (< -75 dBc or >10 dB better than 2x)");
    }

    // 6. Output Stage Exact Unity Bypass & Safety Limiter Test
    std::cout << "\n[6] Output Stage Unity Bypass & Safety Limiter:\n";
    {
        constexpr double fs = 48000.0;
        LeviaDSP::OutputStage out;
        out.prepare(fs);
        out.setParameters(-6.0, 12.0, true, 12.0, 4.0, 100.0, true, false, 2.0); // power OFF!

        // Let 10ms crossfade settle (~3000 samples = 62 ms)
        double oL = 0.0, oR = 0.0;
        double maxErr = 0.0;
        for (int i = 0; i < 4000; ++i)
        {
            const double x = 0.65 * std::sin(LeviaDSP::kTwoPi * 440.0 * i / fs);
            out.processStereoSample(x, -x, x * 2.5, -x * 2.5, 6.0, oL, oR);
            if (i > 3500)
                maxErr = std::max(maxErr, std::max(std::abs(oL - x), std::abs(oR + x)));
        }
        std::cout << "    Bypass max sample error: " << maxErr << "\n";
        check(maxErr < 1.0e-9, "Exact unity gain pass-through when bypassed (error < 1e-9)");

        // Safety limiter catches +12 dBFS blast cleanly below 0 dBFS
        out.setParameters(0.0, 12.0, false, 0.0, 0.0, 100.0, true, true, 0.0);
        double maxPeak = 0.0;
        for (int i = 0; i < 4000; ++i)
        {
            const double x = 0.9 * std::sin(LeviaDSP::kTwoPi * 1000.0 * i / fs);
            out.processStereoSample(x, x, x, x, 0.0, oL, oR);
            if (i > 1000)
                maxPeak = std::max(maxPeak, std::abs(oL));
        }
        std::cout << "    Safety limiter peak under +12 dB drive: " << LeviaDSP::gainToDb(maxPeak) << " dBFS\n";
        check(maxPeak <= 0.9999, "Output safety limiter prevents digital clipping (< 0 dBFS)");
    }

    std::cout << "\nSummary: " << (gFailures == 0 ? "ALL DSP TESTS PASSED" : (std::to_string(gFailures) + " FAILURES")) << "\n";
    return gFailures == 0 ? 0 : 1;
}
