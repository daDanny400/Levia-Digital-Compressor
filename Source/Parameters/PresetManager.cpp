#include "PresetManager.h"

namespace Levia
{
    PresetManager::PresetManager(juce::AudioProcessorValueTreeState& apvtsRef)
        : apvts(apvtsRef)
    {
        buildFactoryPresets();
        slotStates[0] = apvts.copyState();
        slotStates[1] = apvts.copyState();
    }

    void PresetManager::buildFactoryPresets()
    {
        using namespace LeviaParams;
        presets.clear();

        // 1. Vocal — Silky 6386 presence, 3-5 dB smooth leveling, gentle H2 sheen
        presets.push_back({
            "Vocal",
            "Vocals",
            { "Vocal", "Smooth", "Lead", "Warm" },
            "Silky 6386 vari-mu leveling for lead and backing vocals. Transparent below 2 dB GR, warm vocal intimacy at 4-6 dB.",
            {
                { power, 1.0f }, { trimDb, 0.0f }, { inputControl, 4.8f },
                { model, 0.0f }, { recovery, 4.0f }, { autoGain, 1.0f },
                { saturation, 28.0f }, { outputAttenDb, 0.0f }, { dryWet, 100.0f },
                { thresholdDb, -15.0f }, { ratio, 3.8f }, { attackMs, 8.0f },
                { releaseMs, 190.0f }, { kneeDb, 14.0f }, { makeupGainDb, 0.0f },
                { scHpfHz, 95.0f }, { oversampling, 1.0f }, { topology, 0.0f },
                { extSidechain, 0.0f }, { transformer, 1.0f }, { safetyLimiter, 0.0f },
                { holdMode, 0.0f }
            }
        });

        // 2. Drum Bus — Classic RS124 punch & shell snap, SC HPF protects sub-kick
        presets.push_back({
            "Drum Bus",
            "Drums",
            { "Drums", "Bus", "Punch", "Glue" },
            "Classic British RS124 drum bus glue. Slow enough attack to let kick and snare crack through, fast dual-stage recovery for groove.",
            {
                { power, 1.0f }, { trimDb, 0.5f }, { inputControl, 6.2f },
                { model, 1.0f }, { recovery, 3.0f }, { autoGain, 1.0f },
                { saturation, 46.0f }, { outputAttenDb, -1.0f }, { dryWet, 85.0f },
                { thresholdDb, -14.0f }, { ratio, 5.2f }, { attackMs, 26.0f },
                { releaseMs, 125.0f }, { kneeDb, 10.0f }, { makeupGainDb, 0.0f },
                { scHpfHz, 120.0f }, { oversampling, 1.0f }, { topology, 0.0f },
                { extSidechain, 0.0f }, { transformer, 1.0f }, { safetyLimiter, 1.0f },
                { holdMode, 0.0f }
            }
        });

        // 3. Mix Bus — Expensive 2-4 dB analog bus glue with gentle iron warmth
        presets.push_back({
            "Mix Bus",
            "Bus",
            { "Bus", "Glue", "Warm", "Mix" },
            "Signature vari-mu 2-bus glue. Preserves stereo punch while binding drums, bass, and vocals into one cohesive analog soundstage.",
            {
                { power, 1.0f }, { trimDb, 0.0f }, { inputControl, 4.2f },
                { model, 1.0f }, { recovery, 5.0f }, { autoGain, 1.0f },
                { saturation, 30.0f }, { outputAttenDb, 0.0f }, { dryWet, 100.0f },
                { thresholdDb, -14.0f }, { ratio, 3.5f }, { attackMs, 22.0f },
                { releaseMs, 280.0f }, { kneeDb, 15.0f }, { makeupGainDb, 0.0f },
                { scHpfHz, 75.0f }, { oversampling, 1.0f }, { topology, 0.0f },
                { extSidechain, 0.0f }, { transformer, 1.0f }, { safetyLimiter, 0.0f },
                { holdMode, 0.0f }
            }
        });

        // 4. Mastering — Ultra-clean 6386 1-2 dB cohesion with 4x oversampling
        presets.push_back({
            "Mastering",
            "Mastering",
            { "Mastering", "Clean", "Smooth", "Glue" },
            "Transparent 6386 mastering finish targeting 1-2.5 dB GR with 4x oversampling, wide soft knee, and ultra-gentle harmonic polish.",
            {
                { power, 1.0f }, { trimDb, -1.0f }, { inputControl, 2.8f },
                { model, 0.0f }, { recovery, 7.0f }, { autoGain, 1.0f },
                { saturation, 14.0f }, { outputAttenDb, 0.0f }, { dryWet, 100.0f },
                { thresholdDb, -12.0f }, { ratio, 2.4f }, { attackMs, 35.0f },
                { releaseMs, 620.0f }, { kneeDb, 20.0f }, { makeupGainDb, 0.0f },
                { scHpfHz, 60.0f }, { oversampling, 2.0f }, { topology, 0.0f },
                { extSidechain, 0.0f }, { transformer, 1.0f }, { safetyLimiter, 1.0f },
                { holdMode, 0.0f }
            }
        });

        // 5. Bass — Solid iron-core weight & tight even note sustain
        presets.push_back({
            "Bass",
            "Bass",
            { "Bass", "Warm", "Thick", "Low-End" },
            "Thick vari-mu tube and transformer low-end anchor. Evens out bass guitar and synth notes while enriching low-mid harmonics.",
            {
                { power, 1.0f }, { trimDb, 0.0f }, { inputControl, 5.6f },
                { model, 1.0f }, { recovery, 5.0f }, { autoGain, 1.0f },
                { saturation, 52.0f }, { outputAttenDb, 0.0f }, { dryWet, 100.0f },
                { thresholdDb, -16.0f }, { ratio, 4.8f }, { attackMs, 16.0f },
                { releaseMs, 280.0f }, { kneeDb, 12.0f }, { makeupGainDb, 0.0f },
                { scHpfHz, 40.0f }, { oversampling, 1.0f }, { topology, 0.0f },
                { extSidechain, 0.0f }, { transformer, 1.0f }, { safetyLimiter, 0.0f },
                { holdMode, 0.0f }
            }
        });

        // 6. Parallel Crush — Hot-biased Model C heavy >10 dB squash blended at 45% wet
        presets.push_back({
            "Parallel Crush",
            "Parallel",
            { "Parallel", "Drums", "Aggressive", "Saturation" },
            "Aggressive hot-biased Model C vari-mu smash with heavy tube harmonic bloom blended in parallel (45% wet) for explosive weight.",
            {
                { power, 1.0f }, { trimDb, 2.0f }, { inputControl, 8.6f },
                { model, 2.0f }, { recovery, 1.0f }, { autoGain, 1.0f },
                { saturation, 82.0f }, { outputAttenDb, -1.5f }, { dryWet, 45.0f },
                { thresholdDb, -22.0f }, { ratio, 8.5f }, { attackMs, 2.5f },
                { releaseMs, 50.0f }, { kneeDb, 6.0f }, { makeupGainDb, 2.0f },
                { scHpfHz, 85.0f }, { oversampling, 2.0f }, { topology, 1.0f },
                { extSidechain, 0.0f }, { transformer, 1.0f }, { safetyLimiter, 1.0f },
                { holdMode, 0.0f }
            }
        });
    }

    std::vector<int> PresetManager::getPresetIndicesForTag(const juce::String& tag) const
    {
        std::vector<int> result;
        const bool all = tag.isEmpty() || tag.equalsIgnoreCase("All");
        for (int i = 0; i < static_cast<int>(presets.size()); ++i)
        {
            if (all || presets[static_cast<size_t>(i)].tags.contains(tag, true))
                result.push_back(i);
        }
        return result;
    }

    juce::StringArray PresetManager::getAllTags() const
    {
        juce::StringArray tags { "All" };
        for (const auto& p : presets)
        {
            for (const auto& t : p.tags)
                tags.addIfNotAlreadyThere(t);
        }
        return tags;
    }

    void PresetManager::applyValues(const std::map<juce::String, float>& vals)
    {
        if (auto* um = apvts.undoManager)
            um->beginNewTransaction("Load Preset");

        for (const auto& kv : vals)
        {
            if (auto* param = apvts.getParameter(kv.first))
            {
                const float norm = param->convertTo0to1(kv.second);
                param->setValueNotifyingHost(norm);
            }
        }
    }

    void PresetManager::loadPreset(int index)
    {
        if (index < 0 || index >= static_cast<int>(presets.size()))
            return;

        currentPresetIndex = index;
        applyValues(presets[static_cast<size_t>(index)].values);
        slotStates[activeSlot] = apvts.copyState();
    }

    juce::String PresetManager::getCurrentPresetName() const
    {
        if (currentPresetIndex >= 0 && currentPresetIndex < static_cast<int>(presets.size()))
            return presets[static_cast<size_t>(currentPresetIndex)].name;
        return "Custom";
    }

    bool PresetManager::saveCurrentPresetToXml(const juce::File& file,
                                               const juce::String& presetName,
                                               const juce::String& tag) const
    {
        auto state = apvts.copyState();
        std::unique_ptr<juce::XmlElement> xml(state.createXml());
        if (!xml)
            return false;

        xml->setAttribute("presetName", presetName);
        xml->setAttribute("tag", tag);
        xml->setAttribute("plugin", "Levia Digital Compressor");
        xml->setAttribute("version", "1.0.0");
        return xml->writeTo(file);
    }

    bool PresetManager::loadPresetFromXml(const juce::File& file)
    {
        std::unique_ptr<juce::XmlElement> xml = juce::XmlDocument::parse(file);
        if (!xml || !xml->hasTagName(apvts.state.getType()))
            return false;

        if (auto* um = apvts.undoManager)
            um->beginNewTransaction("Load XML Preset");

        apvts.replaceState(juce::ValueTree::fromXml(*xml));
        currentPresetIndex = -1;
        slotStates[activeSlot] = apvts.copyState();
        return true;
    }

    void PresetManager::selectSlot(int slotIndex)
    {
        const int target = (slotIndex == 0) ? 0 : 1;
        if (target == activeSlot)
            return;

        // Snapshot current slot before switching
        slotStates[activeSlot] = apvts.copyState();
        activeSlot = target;

        if (slotStates[activeSlot].isValid())
        {
            if (auto* um = apvts.undoManager)
                um->beginNewTransaction(activeSlot == 0 ? "Switch to Slot A" : "Switch to Slot B");
            apvts.replaceState(slotStates[activeSlot].createCopy());
        }
    }

    void PresetManager::copyActiveToOtherSlot()
    {
        const int other = 1 - activeSlot;
        slotStates[activeSlot] = apvts.copyState();
        slotStates[other]      = slotStates[activeSlot].createCopy();
    }
} // namespace Levia
