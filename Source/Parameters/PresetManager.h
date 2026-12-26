#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "ParameterIDs.h"
#include <vector>
#include <map>

namespace Levia
{
    struct FactoryPreset
    {
        juce::String name;
        juce::String category;
        juce::StringArray tags;
        juce::String description;
        std::map<juce::String, float> values; // raw parameter values
    };

    /**
     * Manages Factory Presets (Vocal, Drum Bus, Mix Bus, Mastering, Bass, Parallel Crush),
     * tag-based filtering, XML preset import/export, and A/B state comparison.
     */
    class PresetManager
    {
    public:
        explicit PresetManager(juce::AudioProcessorValueTreeState& apvtsRef);

        const std::vector<FactoryPreset>& getFactoryPresets() const noexcept { return presets; }
        std::vector<int> getPresetIndicesForTag(const juce::String& tag) const;
        juce::StringArray getAllTags() const;

        void loadPreset(int index);
        int  getCurrentPresetIndex() const noexcept { return currentPresetIndex; }
        juce::String getCurrentPresetName() const;

        // XML Preset file persistence
        bool saveCurrentPresetToXml(const juce::File& file, const juce::String& presetName, const juce::String& tag = "User") const;
        bool loadPresetFromXml(const juce::File& file);

        // A/B Comparison
        void selectSlot(int slotIndex); // 0 = A, 1 = B
        void copyActiveToOtherSlot();
        int  getActiveSlot() const noexcept { return activeSlot; }

    private:
        void buildFactoryPresets();
        void applyValues(const std::map<juce::String, float>& vals);

        juce::AudioProcessorValueTreeState& apvts;
        std::vector<FactoryPreset> presets;
        int currentPresetIndex = 2; // Default to Mix Bus or Init

        // A/B state snapshots
        juce::ValueTree slotStates[2];
        int activeSlot = 0;
    };
} // namespace Levia
