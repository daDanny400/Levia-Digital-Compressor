#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "LeviaLookAndFeel.h"

namespace LeviaUI
{
    /**
     * Compact Precision Stereo Input / GR / Output LED Bar Meter for the Studio Calibration Bay.
     * Supports smooth falloff and peak-hold indicators.
     */
    class LevelMeterComponent : public juce::Component
    {
    public:
        LevelMeterComponent() { setInterceptsMouseClicks(false, false); }

        void updateLevels(float inDbL, float inDbR, float grDb, float outDbL, float outDbR, float dtSec) noexcept;
        void paint(juce::Graphics& g) override;

    private:
        void drawBar(juce::Graphics& g, juce::Rectangle<float> area, float dbVal, float peakVal,
                     bool isGainReduction) const;

        float curInL  = -60.0f, curInR  = -60.0f;
        float curOutL = -60.0f, curOutR = -60.0f;
        float curGr   = 0.0f;

        float peakInL  = -60.0f, peakInR  = -60.0f;
        float peakOutL = -60.0f, peakOutR = -60.0f;
        float peakGr   = 0.0f;
    };
} // namespace LeviaUI
