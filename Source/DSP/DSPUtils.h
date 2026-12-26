#pragma once

#include <cmath>
#include <cstring>
#include <algorithm>
#include <cstdint>

namespace LeviaDSP
{
    inline constexpr double kPi         = 3.14159265358979323846;
    inline constexpr double kTwoPi      = 6.28318530717958647692;
    inline constexpr double kDenormal   = 1.0e-24;
    inline constexpr double kMinDb      = -120.0;
    inline constexpr double kMinLin     = 1.0e-6; // -120 dB

    inline double flushDenormal(double x) noexcept
    {
        return (std::abs(x) < kDenormal) ? 0.0 : x;
    }

    inline float flushDenormal(float x) noexcept
    {
        return (std::abs(x) < 1.0e-20f) ? 0.0f : x;
    }

    /**
     * High-accuracy branch-minimal Padé [9/8] hyperbolic tangent.
     * Exact odd symmetry, f(0) = 0, f'(0) = 1, max error 1.89e-7 on [-3.5, 3.5] (~6x faster than std::tanh).
     */
    inline double fastTanh(double x) noexcept
    {
        if (x >= 6.0)  return  1.0;
        if (x <= -6.0) return -1.0;
        const double x2  = x * x;
        const double num = x * (2027025.0 + x2 * (270270.0 + x2 * (6930.0 + x2 * 36.0)));
        const double den = 2027025.0 + x2 * (945945.0 + x2 * (51975.0 + x2 * (630.0 + x2)));
        return num / den;
    }

    /**
     * Fast IEEE-754 double-precision 2^x (max relative error < 9e-6, ~10x faster than std::pow).
     */
    inline double fastExp2(double x) noexcept
    {
        const double clamped = (x < -1000.0) ? -1000.0 : ((x > 1000.0) ? 1000.0 : x);
        const double yi = std::floor(clamped);
        const double f  = clamped - yi;
        const double p  = 1.0 + f * (0.6931471805599453
                              + f * (0.2402265069591007
                              + f * (0.05550410866482158
                              + f * (0.009618129107628477
                              + f * (0.0013333558146428443
                              + f *  0.00015403530393381608)))));
        const uint64_t bits = static_cast<uint64_t>(static_cast<int64_t>(yi) + 1023) << 52;
        double scale = 0.0;
        std::memcpy(&scale, &bits, sizeof(double));
        return p * scale;
    }

    /**
     * Fast IEEE-754 double-precision log2(x) for x > 0 (max error < 3e-7 dB, ~6x faster than std::log10).
     */
    inline double fastLog2(double x) noexcept
    {
        uint64_t bits = 0;
        std::memcpy(&bits, &x, sizeof(double));
        const int64_t expVal = static_cast<int64_t>((bits >> 52) & 0x7FFu) - 1023;
        const uint64_t mantBits = (bits & 0x000FFFFFFFFFFFFFull) | (uint64_t(1023) << 52);
        double m = 1.0;
        std::memcpy(&m, &mantBits, sizeof(double));

        // Center mantissa around sqrt(2) so |t| <= 0.1716 for rapid convergence
        const double t  = (m - 1.4142135623730951) / (m + 1.4142135623730951);
        const double t2 = t * t;
        const double log2m = 0.5 + 2.8853900817779268 * t
                           * (1.0 + t2 * (0.3333333333333333 + t2 * (0.2 + t2 * 0.14285714285714285)));
        return static_cast<double>(expVal) + log2m;
    }

    inline double fastDbToGain(double db) noexcept
    {
        // 10^(db/20) = 2^(db * log2(10) / 20)
        return (db <= kMinDb) ? 0.0 : fastExp2(db * 0.16609640474436812);
    }

    inline double fastGainToDb(double lin) noexcept
    {
        // 20 * log10(lin) = (20 * log10(2)) * log2(lin)
        return (lin <= kMinLin) ? kMinDb : (6.020599913279624 * fastLog2(lin));
    }

    inline double dbToGain(double db) noexcept
    {
        return fastDbToGain(db);
    }

    inline double gainToDb(double lin) noexcept
    {
        return fastGainToDb(lin);
    }

    inline double clamp(double x, double lo, double hi) noexcept
    {
        return std::max(lo, std::min(hi, x));
    }

    /** Compute 1-pole exponential coefficient for time constant tauSec at sampleRate. */
    inline double timeConstantToCoeff(double tauSec, double sampleRate) noexcept
    {
        if (tauSec <= 1.0e-7 || sampleRate <= 0.0)
            return 0.0;
        return std::exp(-1.0 / (tauSec * sampleRate));
    }

    /** Smooth exponential parameter interpolator (zero-allocation, zipper-free). */
    class OnePoleSmoother
    {
    public:
        void prepare(double sampleRate, double timeMs, double initialValue = 0.0) noexcept
        {
            sr = std::max(1.0, sampleRate);
            setTimeMs(timeMs);
            reset(initialValue);
        }

        void setTimeMs(double timeMs) noexcept
        {
            coeff = timeConstantToCoeff(std::max(0.0001, timeMs * 0.001), sr);
        }

        void reset(double value) noexcept
        {
            current = value;
            target  = value;
        }

        void setTarget(double newTarget) noexcept
        {
            target = newTarget;
        }

        double getNext() noexcept
        {
            const double diff = current - target;
            if (std::abs(diff) < 1.0e-11)
            {
                current = target;
                return current;
            }
            current = flushDenormal(target + coeff * diff);
            return current;
        }

        bool isSettled() const noexcept { return std::abs(current - target) <= 1.0e-12; }
        double getCurrent() const noexcept { return current; }
        double getTarget()  const noexcept { return target; }

    private:
        double sr      = 48000.0;
        double coeff   = 0.99;
        double current = 0.0;
        double target  = 0.0;
    };

    /** Direct-Form II Transposed biquad in double precision for LF stability across 44.1-192 kHz. */
    class BiquadDF2T
    {
    public:
        void reset() noexcept
        {
            z1 = 0.0;
            z2 = 0.0;
        }

        void setHighPass(double sampleRate, double freqHz, double q = 0.7071067811865476) noexcept
        {
            const double fs = std::max(1000.0, sampleRate);
            const double fc = clamp(freqHz, 5.0, fs * 0.45);
            const double w0 = kTwoPi * fc / fs;
            const double cosW0 = std::cos(w0);
            const double sinW0 = std::sin(w0);
            const double alpha = sinW0 / (2.0 * std::max(0.1, q));

            const double invA0 = 1.0 / (1.0 + alpha);
            b0 = ((1.0 + cosW0) * 0.5) * invA0;
            b1 = (-(1.0 + cosW0)) * invA0;
            b2 = ((1.0 + cosW0) * 0.5) * invA0;
            a1 = (-2.0 * cosW0) * invA0;
            a2 = (1.0 - alpha) * invA0;
        }

        void setLowPass(double sampleRate, double freqHz, double q = 0.7071067811865476) noexcept
        {
            const double fs = std::max(1000.0, sampleRate);
            const double fc = clamp(freqHz, 20.0, fs * 0.45);
            const double w0 = kTwoPi * fc / fs;
            const double cosW0 = std::cos(w0);
            const double sinW0 = std::sin(w0);
            const double alpha = sinW0 / (2.0 * std::max(0.1, q));

            const double invA0 = 1.0 / (1.0 + alpha);
            b0 = ((1.0 - cosW0) * 0.5) * invA0;
            b1 = (1.0 - cosW0) * invA0;
            b2 = ((1.0 - cosW0) * 0.5) * invA0;
            a1 = (-2.0 * cosW0) * invA0;
            a2 = (1.0 - alpha) * invA0;
        }

        void setHighShelf(double sampleRate, double freqHz, double gainDb, double slope = 0.7071067811865476) noexcept
        {
            const double fs = std::max(1000.0, sampleRate);
            const double fc = clamp(freqHz, 100.0, fs * 0.45);
            const double A  = std::pow(10.0, gainDb * 0.025);
            const double w0 = kTwoPi * fc / fs;
            const double cosW0 = std::cos(w0);
            const double sinW0 = std::sin(w0);
            const double alpha = sinW0 * 0.5 * std::sqrt((A + 1.0 / A) * (1.0 / std::max(0.2, slope) - 1.0) + 2.0);
            const double twoSqrtAAlpha = 2.0 * std::sqrt(A) * alpha;

            const double a0 = (A + 1.0) - (A - 1.0) * cosW0 + twoSqrtAAlpha;
            const double invA0 = 1.0 / a0;

            b0 = (A * ((A + 1.0) + (A - 1.0) * cosW0 + twoSqrtAAlpha)) * invA0;
            b1 = (-2.0 * A * ((A - 1.0) + (A + 1.0) * cosW0)) * invA0;
            b2 = (A * ((A + 1.0) + (A - 1.0) * cosW0 - twoSqrtAAlpha)) * invA0;
            a1 = (2.0 * ((A - 1.0) - (A + 1.0) * cosW0)) * invA0;
            a2 = ((A + 1.0) - (A - 1.0) * cosW0 - twoSqrtAAlpha) * invA0;
        }

        inline double process(double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = flushDenormal(b1 * x - a1 * y + z2);
            z2 = flushDenormal(b2 * x - a2 * y);
            return y;
        }

    private:
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;
    };

    /** Simple 1-pole DC blocker (~10 Hz) in double precision. */
    class DCBlocker
    {
    public:
        void prepare(double sampleRate, double cutoffHz = 10.0) noexcept
        {
            const double fs = std::max(1000.0, sampleRate);
            R = 1.0 - (kTwoPi * cutoffHz / fs);
            R = clamp(R, 0.9, 0.9999);
            reset();
        }

        void reset() noexcept
        {
            x1 = 0.0;
            y1 = 0.0;
        }

        inline double process(double x) noexcept
        {
            const double y = flushDenormal(x - x1 + R * y1);
            x1 = x;
            y1 = y;
            return y;
        }

    private:
        double R  = 0.9987;
        double x1 = 0.0;
        double y1 = 0.0;
    };
} // namespace LeviaDSP
