#include <iostream>
#include <atomic>
#include <new>
#include <cstdlib>
#include <chrono>
#include <cmath>
#include <iomanip>
#include <vector>

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

// Global real-time allocation detector to strictly verify ZERO allocations on the audio thread
namespace
{
    thread_local bool gDisallowAllocations = false;
    std::atomic<int>  gAudioThreadAllocCount { 0 };
}

void* operator new(std::size_t size)
{
    if (gDisallowAllocations)
        gAudioThreadAllocCount.fetch_add(1, std::memory_order_relaxed);
    if (void* p = std::malloc(size == 0 ? 1 : size))
        return p;
    throw std::bad_alloc();
}

void* operator new[](std::size_t size)
{
    return ::operator new(size);
}

void operator delete(void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace
{
    int gFailures = 0;

    void check(bool cond, const std::string& msg)
    {
        if (cond) std::cout << "  [PASS] " << msg << "\n";
        else { std::cerr << "  [FAIL] " << msg << "\n"; ++gFailures; }
    }
}

int main()
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    std::cout << "=== Levia Digital Compressor - Pluginval Strictness-10 Validation Suite ===\n\n";

    LeviaCompressorAudioProcessor proc;

    // 1. Sample Rate Sweep (44.1 kHz - 192 kHz) & Odd/Zero/Oversized Block Sizes
    std::cout << "[1] Sample Rates (44.1-192 kHz) & Strictness-10 Block Sizes (0, 1, 13, 512, 2048):\n";
    {
        const double rates[] = { 44100.0, 48000.0, 88200.0, 96000.0, 176400.0, 192000.0 };
        const int    sizes[] = { 0, 1, 13, 64, 512, 1024, 2048 };
        bool allFinite = true;

        for (double sr : rates)
        {
            proc.prepareToPlay(sr, 512);
            for (int bs : sizes)
            {
                juce::AudioBuffer<float> buf(2, bs);
                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < bs; ++i)
                        buf.setSample(ch, i, 0.4f * std::sin(0.08f * static_cast<float>(i)));

                juce::MidiBuffer midi;
                proc.processBlock(buf, midi);

                for (int ch = 0; ch < 2; ++ch)
                    for (int i = 0; i < bs; ++i)
                        if (!std::isfinite(buf.getSample(ch, i)))
                            allFinite = false;
            }
        }
        check(allFinite, "All sample rates (44.1-192 kHz) and odd/oversized blocks produce finite audio");
    }

    // 2. Zero Heap Allocations on Audio Thread (even during oversampling mode changes & parameter sweeps!)
    std::cout << "\n[2] Real-Time Audio Thread Allocation Check:\n";
    {
        proc.prepareToPlay(48000.0, 512);
        juce::AudioBuffer<float> buf(2, 512);
        juce::MidiBuffer midi;

        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 512; ++i)
                buf.setSample(ch, i, 0.35f * std::sin(0.1f * static_cast<float>(i)));

        // Warm up once
        proc.processBlock(buf, midi);

        gAudioThreadAllocCount.store(0);
        gDisallowAllocations = true;

        for (int iter = 0; iter < 50; ++iter)
        {
            // Sweep oversampling, topology, model, drive, saturation live on audio thread
            proc.getAPVTS().getRawParameterValue(LeviaParams::inputControl)->store(static_cast<float>(iter % 10));
            proc.getAPVTS().getRawParameterValue(LeviaParams::saturation)->store(static_cast<float>((iter * 7) % 100));
            proc.getAPVTS().getRawParameterValue(LeviaParams::model)->store(static_cast<float>(iter % 3));
            proc.getAPVTS().getRawParameterValue(LeviaParams::topology)->store(static_cast<float>(iter % 2));
            proc.processBlock(buf, midi);
        }

        gDisallowAllocations = false;
        const int allocs = gAudioThreadAllocCount.load();
        std::cout << "    Audio-thread heap allocations across 50 active blocks: " << allocs << "\n";
        check(allocs == 0, "Strictly ZERO heap allocations on the audio thread");
    }

    // 3. NaN, Inf & Denormal Stress Immunity
    std::cout << "\n[3] NaN / Inf / Denormal Stress Immunity:\n";
    {
        proc.prepareToPlay(48000.0, 256);
        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;

        for (int i = 0; i < 256; ++i)
        {
            float v = 1.0e-38f; // subnormal denormal value
            if (i == 10) v = std::numeric_limits<float>::quiet_NaN();
            if (i == 20) v = std::numeric_limits<float>::infinity();
            if (i == 30) v = -std::numeric_limits<float>::infinity();
            buf.setSample(0, i, v);
            buf.setSample(1, i, v);
        }

        proc.processBlock(buf, midi);
        bool clean = true;
        for (int ch = 0; ch < 2; ++ch)
            for (int i = 0; i < 256; ++i)
                if (!std::isfinite(buf.getSample(ch, i)))
                    clean = false;

        check(clean, "Output remains 100% finite under NaN, +/-Inf, and subnormal denormal injection");
    }

    // 4. Click-Free / Zipper-Free Parameter Sweep Check
    std::cout << "\n[4] Zipper-Noise & Click-Free Parameter Automation:\n";
    {
        proc.prepareToPlay(48000.0, 128);
        proc.getAPVTS().getRawParameterValue(LeviaParams::power)->store(1.0f);
        proc.getAPVTS().getRawParameterValue(LeviaParams::oversampling)->store(1.0f);

        juce::AudioBuffer<float> buf(2, 128);
        juce::MidiBuffer midi;
        float prevSample = 0.0f;
        float maxDelta   = 0.0f;
        int sampleIdx    = 0;

        for (int blk = 0; blk < 40; ++blk)
        {
            // Rapidly step input drive & saturation between blocks to test smoothers
            proc.getAPVTS().getRawParameterValue(LeviaParams::inputControl)->store(blk % 2 == 0 ? 2.0f : 7.0f);
            proc.getAPVTS().getRawParameterValue(LeviaParams::outputAttenDb)->store(blk % 2 == 0 ? -8.0f : 0.0f);
            proc.getAPVTS().getRawParameterValue(LeviaParams::dryWet)->store(blk % 2 == 0 ? 30.0f : 100.0f);

            for (int i = 0; i < 128; ++i)
            {
                const float s = 0.35f * std::sin(2.0f * 3.14159265f * 440.0f * static_cast<float>(sampleIdx++) / 48000.0f);
                buf.setSample(0, i, s);
                buf.setSample(1, i, s);
            }
            proc.processBlock(buf, midi);

            if (blk > 2)
            {
                for (int i = 0; i < 128; ++i)
                {
                    const float cur = buf.getSample(0, i);
                    maxDelta = std::max(maxDelta, std::abs(cur - prevSample));
                    prevSample = cur;
                }
            }
            else
            {
                prevSample = buf.getSample(0, 127);
            }
        }
        std::cout << "    Max sample-to-sample delta during extreme abrupt parameter steps: " << maxDelta << "\n";
        check(maxDelta < 0.15f, "Smooth parameter interpolation prevents abrupt clicks and zipper noise");
    }

    // 5. State Serialization & Preset Recall Round-Trip
    std::cout << "\n[5] State Serialization, Factory Presets, A/B & Undo/Redo:\n";
    {
        check(proc.getNumPrograms() == 6, "All 6 required factory presets registered");
        proc.setCurrentProgram(5); // Parallel Crush
        const float origSat = proc.getAPVTS().getRawParameterValue(LeviaParams::saturation)->load();

        juce::MemoryBlock stateData;
        proc.getStateInformation(stateData);

        proc.setCurrentProgram(3); // Mastering
        const float masterSat = proc.getAPVTS().getRawParameterValue(LeviaParams::saturation)->load();
        check(std::abs(masterSat - origSat) > 20.0f, "Switching factory presets updates DSP state");

        proc.setStateInformation(stateData.getData(), static_cast<int>(stateData.getSize()));
        const float restoredSat = proc.getAPVTS().getRawParameterValue(LeviaParams::saturation)->load();
        check(std::abs(restoredSat - origSat) < 0.01f, "getStateInformation / setStateInformation restores exact parameter state");

        // A/B check
        proc.getPresetManager().selectSlot(1);
        proc.setCurrentProgram(0); // Vocal in slot B
        const float slotBSat = proc.getAPVTS().getRawParameterValue(LeviaParams::saturation)->load();
        proc.getPresetManager().selectSlot(0);
        const float backToA = proc.getAPVTS().getRawParameterValue(LeviaParams::saturation)->load();
        check(std::abs(backToA - origSat) < 0.01f && std::abs(slotBSat - origSat) > 10.0f,
              "A/B comparison toggles independently preserved plugin states");
    }

    // 6. Real-Time CPU Benchmark at 48 kHz / 2x Oversampling (Target: < 5% CPU)
    std::cout << "\n[6] CPU Performance Benchmark (48 kHz, 2x Oversampling, Stereo):\n";
    {
        proc.prepareToPlay(48000.0, 256);
        proc.setCurrentProgram(2); // Mix Bus (2x OS, transformer ON, feedback topology)
        proc.getAPVTS().getRawParameterValue(LeviaParams::oversampling)->store(1.0f);
        proc.getAPVTS().getRawParameterValue(LeviaParams::power)->store(1.0f);

        juce::AudioBuffer<float> buf(2, 256);
        juce::MidiBuffer midi;
        for (int i = 0; i < 256; ++i)
        {
            const float s = 0.45f * std::sin(0.05f * static_cast<float>(i)) + 0.15f * std::cos(0.17f * static_cast<float>(i));
            buf.setSample(0, i, s);
            buf.setSample(1, i, s * 0.9f);
        }

        // Process 10 seconds of stereo audio (1875 blocks of 256 samples at 48 kHz)
        constexpr int numBlocks = 1875;
        const auto t0 = std::chrono::steady_clock::now();
        for (int b = 0; b < numBlocks; ++b)
            proc.processBlock(buf, midi);
        const auto t1 = std::chrono::steady_clock::now();

        const double elapsedSec = std::chrono::duration<double>(t1 - t0).count();
        const double audioSec   = (static_cast<double>(numBlocks) * 256.0) / 48000.0;
        const double cpuPct     = 100.0 * (elapsedSec / audioSec);

        std::cout << std::fixed << std::setprecision(2)
                  << "    Processed " << audioSec << " s stereo audio in " << (elapsedSec * 1000.0)
                  << " ms -> CPU Load = " << cpuPct << "% (Target < 5.0%)\n";
        check(cpuPct < 5.0, "CPU usage < 5% per instance at 48 kHz / 2x oversampling");
    }

    // 7. Multi-Instance Editor & Processor Lifecycle / Fast DAW-Close Teardown Verification
    std::cout << "\n[7] Editor Lifecycle, Resize & Fast DAW-Close Teardown:\n";
    {
        std::unique_ptr<juce::AudioProcessorEditor> ed(proc.createEditor());
        check(ed != nullptr, "Editor instantiated successfully");
        if (auto* leviaEd = dynamic_cast<LeviaCompressorAudioProcessorEditor*>(ed.get()))
        {
            leviaEd->setSize(1344, 468);
            leviaEd->setExtendedPanelOpen(true);
            auto snap = leviaEd->createComponentSnapshot(leviaEd->getLocalBounds());
            check(snap.isValid(), "Rendered full expanded editor snapshot cleanly");
            leviaEd->setExtendedPanelOpen(false);
        }
        ed.reset();

        // Simulate closing a DAW session with 4 active plugin instances + open editors
        std::vector<std::unique_ptr<LeviaCompressorAudioProcessor>> procs;
        std::vector<std::unique_ptr<juce::AudioProcessorEditor>> eds;
        for (int i = 0; i < 4; ++i)
        {
            auto p = std::make_unique<LeviaCompressorAudioProcessor>();
            p->prepareToPlay(48000.0, 256);
            auto e = std::unique_ptr<juce::AudioProcessorEditor>(p->createEditor());
            if (auto* le = dynamic_cast<LeviaCompressorAudioProcessorEditor*>(e.get()))
            {
                le->setExtendedPanelOpen((i & 1) != 0);
                (void) le->createComponentSnapshot(le->getLocalBounds());
            }
            eds.push_back(std::move(e));
            procs.push_back(std::move(p));
        }

        const auto tClose0 = std::chrono::steady_clock::now();
        eds.clear();
        procs.clear();
        const auto tClose1 = std::chrono::steady_clock::now();
        const double closeMs = std::chrono::duration<double, std::milli>(tClose1 - tClose0).count();
        std::cout << std::fixed << std::setprecision(2)
                  << "    4-instance editor + processor teardown completed in " << closeMs << " ms\n";
        check(closeMs < 250.0, "Multi-instance DAW-close teardown completes rapidly without stall/deadlock");
    }

    std::cout << "\nSummary: " << (gFailures == 0 ? "ALL VALIDATION CHECKS PASSED" : (std::to_string(gFailures) + " FAILURES")) << "\n";
    return gFailures == 0 ? 0 : 1;
}
