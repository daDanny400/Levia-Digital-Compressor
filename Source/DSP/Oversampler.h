#pragma once

#include <juce_dsp/juce_dsp.h>
#include "../Parameters/ParameterIDs.h"
#include <memory>

namespace LeviaDSP
{
    /**
     * Real-Time Safe Oversampler (Off / 2x / 4x)
     *
     * Pre-allocates both 2x and 4x half-band polyphase IIR stages during prepare()
     * so runtime oversampling changes incur ZERO audio-thread allocations.
     */
    class Oversampler
    {
    public:
        void prepare(double sampleRate, int maxBlockSize, int numChannels);
        void reset() noexcept;

        void setMode(LeviaParams::OversamplingMode newMode) noexcept;
        LeviaParams::OversamplingMode getMode() const noexcept { return currentMode; }

        int getFactor() const noexcept;
        double getOversampledRate() const noexcept { return baseSampleRate * static_cast<double>(getFactor()); }
        double getLatencySamples() const noexcept;

        juce::dsp::AudioBlock<double> processSamplesUp(juce::dsp::AudioBlock<double> inputBlock) noexcept;
        void processSamplesDown(juce::dsp::AudioBlock<double> outputBlock) noexcept;

    private:
        double baseSampleRate = 48000.0;
        int    channels       = 2;
        int    maxSamples     = 512;

        LeviaParams::OversamplingMode currentMode = LeviaParams::OversamplingMode::OS_2x;

        std::unique_ptr<juce::dsp::Oversampling<double>> os2x;
        std::unique_ptr<juce::dsp::Oversampling<double>> os4x;
    };
} // namespace LeviaDSP
