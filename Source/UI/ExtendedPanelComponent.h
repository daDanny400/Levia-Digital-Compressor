#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"
#include "LeviaLookAndFeel.h"
#include "LevelMeterComponent.h"

namespace LeviaUI
{
    /**
     * Collapsible Dark-Matched Vintage Studio Calibration Bay
     *
     * Replicates the exact hardware design language of the main cream faceplate in a
     * darker smoked-pewter brushed anodized finish:
     *  - Brushed metal surface, edge vignette, horizontal micro-grain, top-left lighting & bevels
     *  - Corner dark hex socket mounting screws & bottom rack-mount slots
     *  - Matching dark crimson outline frame & solid dark crimson backing plate
     *  - Radial hardware scale tick rings around all 7 dark machined-aluminum calibration knobs
     *  - Preset browser with tag filtering, A/B comparison, Undo/Redo, DSP selectors & stereo LED meters
     */
    class ExtendedPanelComponent : public juce::Component
    {
    public:
        explicit ExtendedPanelComponent(LeviaCompressorAudioProcessor& proc);
        ~ExtendedPanelComponent() override = default;

        void paint(juce::Graphics& g) override;
        void resized() override;

        bool tickMeters(float dtSec);
        void refreshPresetControls();
        void detachAndClear();

    private:
        /** Circular hit-tested knob slider giving unclipped room for 3-layer soft drop shadows. */
        class DarkHardwareKnob : public juce::Slider
        {
        public:
            bool hitTest(int x, int y) override
            {
                const float cx = static_cast<float>(getWidth()) * 0.5f;
                const float cy = static_cast<float>(getHeight()) * 0.5f;
                const float r  = std::min(static_cast<float>(getWidth()), static_cast<float>(getHeight())) * 0.36f;
                const float dx = static_cast<float>(x) - cx;
                const float dy = static_cast<float>(y) - cy;
                return (dx * dx + dy * dy) <= (r * r);
            }
        };

        struct MiniKnobControl
        {
            DarkHardwareKnob slider;
            juce::Label      titleLabel;
            juce::Label      valueLabel;
            std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        };

        void initMiniKnob(MiniKnobControl& ctrl, const juce::String& paramId,
                          const juce::String& title, const juce::String& suffix, int decimals);
        void populatePresetsForSelectedTag();
        void updateABButtonStates();
        void updateMiniReadouts();
        void rebuildDarkFaceplateCache(int w, int h, float scale);

        LeviaCompressorAudioProcessor& processor;

        // --- Row 1: Presets, Tag Filter, A/B, Undo/Redo, Mode Toggles ---
        juce::ComboBox   tagCombo;
        juce::ComboBox   presetCombo;
        juce::TextButton prevPresetBtn { "<" };
        juce::TextButton nextPresetBtn { ">" };

        juce::TextButton slotABtn    { "A" };
        juce::TextButton slotBBtn    { "B" };
        juce::TextButton copyABBtn   { "A>B" };
        juce::TextButton undoBtn     { "UNDO" };
        juce::TextButton redoBtn     { "REDO" };

        juce::ComboBox   oversamplingCombo;
        juce::ComboBox   topologyCombo;
        juce::TextButton extScBtn    { "EXT SC" };
        juce::TextButton xfmrBtn     { "XFMR" };
        juce::TextButton limiterBtn  { "LIMIT" };

        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> osAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> topoAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   extScAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   xfmrAttachment;
        std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment>   limiterAttachment;

        // --- Row 2: 7 Dark Hardware Knobs + Stereo Precision LED Meters ---
        MiniKnobControl threshCtrl;
        MiniKnobControl ratioCtrl;
        MiniKnobControl attackCtrl;
        MiniKnobControl releaseCtrl;
        MiniKnobControl kneeCtrl;
        MiniKnobControl scHpfCtrl;
        MiniKnobControl makeupCtrl;

        LevelMeterComponent levelMeter;
        juce::Label         autoGainReadout;

        // Layout regions shared between resized() and cached hardware panel paint
        juce::Rectangle<float> dynamicsFrameBounds;
        juce::Rectangle<float> tonePlateBounds;

        // Cached HiDPI dark brushed faceplate + crimson frames + radial hardware ticks
        juce::Image cachedBg;
        int         cachedW     = 0;
        int         cachedH     = 0;
        float       cachedScale = 0.0f;

        std::vector<int> filteredPresetIndices;
        bool suppressPresetCallback = false;
        int  lastAutoGainTenths     = -9999;
    };
} // namespace LeviaUI
