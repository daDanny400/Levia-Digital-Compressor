#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include "Parameters/ParameterIDs.h"
#include "Parameters/PresetManager.h"
#include "DSP/DSPUtils.h"
#include "DSP/Detector.h"
#include "DSP/GainComputer.h"
#include "DSP/TubeStage.h"
#include "DSP/Oversampler.h"
#include "DSP/OutputStage.h"
#include <atomic>
#include <array>
#include <vector>

class LeviaCompressorAudioProcessor : public juce::AudioProcessor,
                                      private juce::AsyncUpdater
{
public:
    LeviaCompressorAudioProcessor();
    ~LeviaCompressorAudioProcessor() override;

    // --- JUCE AudioProcessor Overrides ---
    void prepareToPlay(double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

    bool isBusesLayoutSupported(const BusesLayout& layouts) const override;

    using juce::AudioProcessor::processBlock;
    using juce::AudioProcessor::processBlockBypassed;
    void processBlock(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    void processBlockBypassed(juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Levia Digital Compressor"; }

    bool acceptsMidi() const override  { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.05; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram(int index) override;
    const juce::String getProgramName(int index) override;
    void changeProgramName(int index, const juce::String& newName) override;

    void getStateInformation(juce::MemoryBlock& destData) override;
    void setStateInformation(const void* data, int sizeInBytes) override;

    // --- Public Accessors for Editor & Tests ---
    juce::AudioProcessorValueTreeState& getAPVTS() noexcept { return apvts; }
    juce::UndoManager& getUndoManager() noexcept            { return undoManager; }
    Levia::PresetManager& getPresetManager() noexcept       { return presetManager; }

    // Lock-free atomic metering telemetry (read on UI thread)
    float getMeterGrDb()       const noexcept { return meterGrDb.load(std::memory_order_relaxed); }
    float getMeterInPeakL()    const noexcept { return meterInPeakL.load(std::memory_order_relaxed); }
    float getMeterInPeakR()    const noexcept { return meterInPeakR.load(std::memory_order_relaxed); }
    float getMeterOutPeakL()   const noexcept { return meterOutPeakL.load(std::memory_order_relaxed); }
    float getMeterOutPeakR()   const noexcept { return meterOutPeakR.load(std::memory_order_relaxed); }
    float getMeterAutoGainDb() const noexcept { return meterAutoGainDb.load(std::memory_order_relaxed); }

    // Persisted UI drawer open/closed state
    bool isExtendedPanelOpen() const noexcept { return extendedPanelOpen.load(std::memory_order_relaxed); }
    void setExtendedPanelOpen(bool open) noexcept { extendedPanelOpen.store(open, std::memory_order_relaxed); }

private:
    void processSubBlock(juce::AudioBuffer<float>& mainBus,
                         const juce::AudioBuffer<float>* scBus,
                         int startSample,
                         int numSamples) noexcept;

    void cacheParameterPointers();
    void handleAsyncUpdate() override;

    juce::UndoManager undoManager { 10000, 15 };
    juce::AudioProcessorValueTreeState apvts;
    Levia::PresetManager presetManager;

    // Cached atomic parameter pointers (zero string lookup on audio thread)
    std::atomic<float>* pPower          = nullptr;
    std::atomic<float>* pTrimDb         = nullptr;
    std::atomic<float>* pInputControl   = nullptr;
    std::atomic<float>* pModel          = nullptr;
    std::atomic<float>* pRecovery       = nullptr;
    std::atomic<float>* pAutoGain       = nullptr;
    std::atomic<float>* pSaturation     = nullptr;
    std::atomic<float>* pOutputAttenDb  = nullptr;
    std::atomic<float>* pDryWet         = nullptr;

    std::atomic<float>* pThresholdDb    = nullptr;
    std::atomic<float>* pRatio          = nullptr;
    std::atomic<float>* pAttackMs       = nullptr;
    std::atomic<float>* pReleaseMs      = nullptr;
    std::atomic<float>* pKneeDb         = nullptr;
    std::atomic<float>* pMakeupGainDb   = nullptr;
    std::atomic<float>* pScHpfHz        = nullptr;
    std::atomic<float>* pOversampling   = nullptr;
    std::atomic<float>* pTopology       = nullptr;
    std::atomic<float>* pExtSidechain   = nullptr;
    std::atomic<float>* pTransformer    = nullptr;
    std::atomic<float>* pSafetyLimiter  = nullptr;
    std::atomic<float>* pHoldMode       = nullptr;

    // Separated Vari-Mu DSP Modules
    LeviaDSP::Detector     detector;
    LeviaDSP::GainComputer gainComputer;
    LeviaDSP::Oversampler  oversampler;
    LeviaDSP::OutputStage  outputStage;

    // Pre-prepared TubeStages for 1x, 2x, 4x so switching oversampling requires zero allocations
    std::array<LeviaDSP::TubeStage, 3> tubeStages;

    // Input drive smoother (zipper-free input drive + trim) + cached linear gain
    LeviaDSP::OnePoleSmoother inputGainDbSmoother;
    double lastDriveDb   = -999.0;
    double lastDriveGain = 1.0;

    // Pre-allocated real-time scratch buffers
    juce::AudioBuffer<double> workBuffer;
    juce::AudioBuffer<double> dryBuffer;
    std::vector<double>       grScratch;
    int                       maxPreparedBlockSize = 512;
    double                    currentSampleRate    = 48000.0;
    int                       lastReportedLatency  = -1;
    std::atomic<int>          pendingLatencySamples { 0 };

    // Feedback state (previous sample stereo compressed output)
    double feedbackPrevL = 0.0;
    double feedbackPrevR = 0.0;

    // Lock-free atomic metering
    std::atomic<float> meterGrDb       { 0.0f };
    std::atomic<float> meterInPeakL    { -100.0f };
    std::atomic<float> meterInPeakR    { -100.0f };
    std::atomic<float> meterOutPeakL   { -100.0f };
    std::atomic<float> meterOutPeakR   { -100.0f };
    std::atomic<float> meterAutoGainDb { 0.0f };
    std::atomic<bool>  extendedPanelOpen { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LeviaCompressorAudioProcessor)
};
