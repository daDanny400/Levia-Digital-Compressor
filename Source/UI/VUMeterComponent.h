#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "LeviaLookAndFeel.h"

namespace LeviaUI
{
    /**
     * Analog-Modeled Fan-Shaped VU Gain Reduction Meter ("-dB COMPRESSION")
     *
     * Faithfully replicates the vintage British Ernst Turner / Sifam meter inside its
     * concentric crimson bezel ring from the reference hardware:
     *  - Outer crimson pinstripe + beveled bold crimson housing ring + 2 lower socket screws
     *  - Fan-shaped matte black Bakelite casing with lower zero-adjust slotted screw
     *  - Deep recessed glass window with top-left inner bezel shadows
     *  - Warm backlit parchment dial with glowing incandescent filament illumination
     *  - Authentic non-linear scale (0, 1, 3, 6, 10 dB)
     *  - 2nd-order damped mechanical spring-mass needle ballistics + dial shadow + glass reflection
     */
    class VUMeterComponent : public juce::Component
    {
    public:
        VUMeterComponent();
        ~VUMeterComponent() override = default;

        void setTargetGrDb(float grDb) noexcept { targetGrDb = std::clamp(grDb, 0.0f, 20.0f); }
        void setPowerOn(bool isOn) noexcept     { powerOn = isOn; }

        /** Advance 2nd-order analog needle physics by dtSec; returns true if visual state changed. */
        bool tickBallistics(float dtSec) noexcept;

        /** Immediately snap needle to a value (useful for offline rendering / tests). */
        void snapNeedleToGrDb(float grDb) noexcept;

        void paint(juce::Graphics& g) override;
        void resized() override;
        void clearCache() noexcept { cachedStaticLayer = {}; }

    private:
        void rebuildStaticCache(float scale);
        float grDbToAngleRad(float grDb) const noexcept;
        juce::Path buildBakeliteHousingPath(float cx, float cy, float R) const;
        juce::Path buildMeterWindowPath(float cx, float cy, float R) const;

        float targetGrDb  = 0.0f;
        float needleGrDb  = 0.0f;
        float needleVel   = 0.0f;
        bool  powerOn     = true;
        float lampGlow    = 1.0f; // smoothly dims when bypassed

        // Cached static HiDPI meter housing & dial face (only needle & glow animate at 60 FPS)
        juce::Image cachedStaticLayer;
        float       cachedScale = 0.0f;
        bool        cachedPower = true;
    };
} // namespace LeviaUI
