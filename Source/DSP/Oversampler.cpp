#include "Oversampler.h"
#include <algorithm>

namespace LeviaDSP
{
    void Oversampler::prepare(double sampleRate, int maxBlockSize, int numChannels)
    {
        baseSampleRate = std::max(1000.0, sampleRate);
        maxSamples     = std::max(1, maxBlockSize);
        channels       = std::max(1, numChannels);

        using OS = juce::dsp::Oversampling<double>;
        constexpr auto filterType = OS::filterHalfBandPolyphaseIIR;

        os2x = std::make_unique<OS>(static_cast<size_t>(channels), 1u, filterType, true, false);
        os4x = std::make_unique<OS>(static_cast<size_t>(channels), 2u, filterType, true, false);

        os2x->initProcessing(static_cast<size_t>(maxSamples));
        os4x->initProcessing(static_cast<size_t>(maxSamples));

        reset();
    }

    void Oversampler::reset() noexcept
    {
        if (os2x) os2x->reset();
        if (os4x) os4x->reset();
    }

    void Oversampler::setMode(LeviaParams::OversamplingMode newMode) noexcept
    {
        if (newMode != currentMode)
        {
            currentMode = newMode;
            if (currentMode == LeviaParams::OversamplingMode::OS_2x && os2x)
                os2x->reset();
            else if (currentMode == LeviaParams::OversamplingMode::OS_4x && os4x)
                os4x->reset();
        }
    }

    int Oversampler::getFactor() const noexcept
    {
        switch (currentMode)
        {
            case LeviaParams::OversamplingMode::OS_2x:  return 2;
            case LeviaParams::OversamplingMode::OS_4x:  return 4;
            case LeviaParams::OversamplingMode::Off_1x:
            default:                                    return 1;
        }
    }

    double Oversampler::getLatencySamples() const noexcept
    {
        switch (currentMode)
        {
            case LeviaParams::OversamplingMode::OS_2x:
                return os2x ? static_cast<double>(os2x->getLatencyInSamples()) : 0.0;
            case LeviaParams::OversamplingMode::OS_4x:
                return os4x ? static_cast<double>(os4x->getLatencyInSamples()) : 0.0;
            case LeviaParams::OversamplingMode::Off_1x:
            default:
                return 0.0;
        }
    }

    juce::dsp::AudioBlock<double> Oversampler::processSamplesUp(juce::dsp::AudioBlock<double> inputBlock) noexcept
    {
        if (currentMode == LeviaParams::OversamplingMode::OS_2x && os2x)
            return os2x->processSamplesUp(inputBlock);

        if (currentMode == LeviaParams::OversamplingMode::OS_4x && os4x)
            return os4x->processSamplesUp(inputBlock);

        return inputBlock;
    }

    void Oversampler::processSamplesDown(juce::dsp::AudioBlock<double> outputBlock) noexcept
    {
        if (currentMode == LeviaParams::OversamplingMode::OS_2x && os2x)
            os2x->processSamplesDown(outputBlock);
        else if (currentMode == LeviaParams::OversamplingMode::OS_4x && os4x)
            os4x->processSamplesDown(outputBlock);
    }
} // namespace LeviaDSP
