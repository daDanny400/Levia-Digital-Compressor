#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <array>

namespace LeviaParams
{
    // --- Front-Panel Hardware Controls (matching reference hardware unit) ---
    inline constexpr const char* power           = "power";           // Bool: On / Clickless Unity Bypass
    inline constexpr const char* trimDb          = "trim_db";         // Float: -12 .. +12 dB (headroom / calibration)
    inline constexpr const char* inputControl    = "input_control";   // Float: 0 .. 10 (input drive: 0 .. +24 dB)
    inline constexpr const char* model           = "model";           // Choice: A (6386 Smooth), B (RS124 Classic), C (Modern Vari-Mu)
    inline constexpr const char* recovery        = "recovery";        // Choice: 0=HOLD, 1..11 (1, 1.5, 2, 2.5, 3, 3.5, 4, 4.5, 5, 5.5, 6)
    inline constexpr const char* autoGain        = "autogain";        // Bool: Auto Makeup Off / On
    inline constexpr const char* saturation      = "saturation";      // Float: 0 .. 100 %
    inline constexpr const char* outputAttenDb   = "output_atten_db"; // Float: -10 .. 0 dB
    inline constexpr const char* dryWet          = "dry_wet";         // Float: 0 .. 100 % (0 = DRY, 100 = WET)

    // --- Extended Studio Calibration Bay Controls ---
    inline constexpr const char* thresholdDb     = "threshold_db";    // Float: -30 .. 0 dB
    inline constexpr const char* ratio           = "ratio";           // Float: 1.5 .. 10.0 (progressive vari-mu max ratio)
    inline constexpr const char* attackMs        = "attack_ms";       // Float: 0.1 .. 100.0 ms
    inline constexpr const char* releaseMs       = "release_ms";      // Float: 50.0 .. 2000.0 ms (base release time)
    inline constexpr const char* kneeDb          = "knee_db";         // Float: 0.0 .. 24.0 dB
    inline constexpr const char* makeupGainDb    = "makeup_gain_db";  // Float: -12.0 .. +24.0 dB
    inline constexpr const char* scHpfHz         = "sc_hpf_hz";       // Float: 20.0 .. 500.0 Hz
    inline constexpr const char* oversampling    = "oversampling";    // Choice: 0=Off (1x), 1=2x, 2=4x
    inline constexpr const char* topology        = "topology";        // Choice: 0=Feedback, 1=Feed-Forward
    inline constexpr const char* extSidechain    = "ext_sidechain";   // Bool: Internal / External Sidechain
    inline constexpr const char* transformer     = "transformer";     // Bool: Iron-Core Transformer Coloration Off / On
    inline constexpr const char* safetyLimiter   = "safety_limiter";  // Bool: Output Safety Limiter Off / On
    inline constexpr const char* holdMode        = "hold_mode";       // Bool: Abbey Road RS124 Release HOLD Freeze

    // Release times (ms) mapped to the 11 physical RECOVERY dots on the faceplate
    // Index 0 = HOLD (top red dot), indices 1..10 = Fast (1, 1.5, 2, 2.5, 3, 4, 4.5, 5, 5.5, 6 Slow)
    inline constexpr std::array<float, 11> recoveryPresetMs = {
        280.0f,  // 0: HOLD (uses RS124 freeze logic)
        50.0f,   // 1: 1 (FAST)
        80.0f,   // 2: 1.5 (red dot)
        130.0f,  // 3: 2
        200.0f,  // 4: 2.5 (red dot)
        300.0f,  // 5: 3
        500.0f,  // 6: 4
        780.0f,  // 7: 4.5 (red dot)
        1150.0f, // 8: 5
        1550.0f, // 9: 5.5 (red dot)
        2000.0f  // 10: 6 (SLOW)
    };

    enum class TubeModel : int
    {
        ModelA_Mastering6386 = 0, // Smooth 6386 mastering vari-mu, silky H2, wide progressive curve
        ModelB_ClassicRS124  = 1, // Authentic British 6BA6/RS124 bus glue, rich tube warmth
        ModelC_ModernVariMu  = 2  // Hot-biased punchy vari-mu, assertive harmonics & firmer grab
    };

    enum class DetectorTopology : int
    {
        Feedback    = 0,
        FeedForward = 1
    };

    enum class OversamplingMode : int
    {
        Off_1x = 0,
        OS_2x  = 1,
        OS_4x  = 2
    };

    inline juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout()
    {
        using APF = juce::AudioParameterFloat;
        using APB = juce::AudioParameterBool;
        using APC = juce::AudioParameterChoice;
        using NR  = juce::NormalisableRange<float>;

        std::vector<std::unique_ptr<juce::RangedAudioParameter>> params;

        // --- Front-Panel Controls ---
        params.push_back(std::make_unique<APB>(
            juce::ParameterID{ power, 1 }, "Power", true));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ trimDb, 1 }, "Trim",
            NR(-12.0f, 12.0f, 0.05f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ inputControl, 1 }, "Input Control",
            NR(0.0f, 10.0f, 0.01f), 3.5f));

        params.push_back(std::make_unique<APC>(
            juce::ParameterID{ model, 1 }, "Model",
            juce::StringArray{ "A - 6386 Smooth", "B - RS124 Classic", "C - Modern Hot" }, 0));

        params.push_back(std::make_unique<APC>(
            juce::ParameterID{ recovery, 1 }, "Recovery",
            juce::StringArray{ "HOLD", "1 (Fast)", "1.5", "2", "2.5", "3", "4", "4.5", "5", "5.5", "6 (Slow)" }, 5));

        params.push_back(std::make_unique<APB>(
            juce::ParameterID{ autoGain, 1 }, "Auto Gain", true));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ saturation, 1 }, "Saturation",
            NR(0.0f, 100.0f, 0.1f), 25.0f,
            juce::AudioParameterFloatAttributes().withLabel("%")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ outputAttenDb, 1 }, "Output Attenuator",
            NR(-10.0f, 0.0f, 0.05f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ dryWet, 1 }, "Dry / Wet Mix",
            NR(0.0f, 100.0f, 0.1f), 100.0f,
            juce::AudioParameterFloatAttributes().withLabel("%")));

        // --- Extended Calibration Controls ---
        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ thresholdDb, 1 }, "Threshold",
            NR(-30.0f, 0.0f, 0.05f), -14.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ ratio, 1 }, "Ratio",
            NR(1.5f, 10.0f, 0.05f, 0.55f), 4.0f,
            juce::AudioParameterFloatAttributes().withLabel(":1")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ attackMs, 1 }, "Attack",
            NR(0.1f, 100.0f, 0.05f, 0.35f), 12.0f,
            juce::AudioParameterFloatAttributes().withLabel("ms")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ releaseMs, 1 }, "Release",
            NR(50.0f, 2000.0f, 1.0f, 0.38f), 280.0f,
            juce::AudioParameterFloatAttributes().withLabel("ms")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ kneeDb, 1 }, "Knee",
            NR(0.0f, 24.0f, 0.1f), 12.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ makeupGainDb, 1 }, "Makeup Gain",
            NR(-12.0f, 24.0f, 0.05f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel("dB")));

        params.push_back(std::make_unique<APF>(
            juce::ParameterID{ scHpfHz, 1 }, "Sidechain HPF",
            NR(20.0f, 500.0f, 0.5f, 0.42f), 20.0f,
            juce::AudioParameterFloatAttributes().withLabel("Hz")));

        params.push_back(std::make_unique<APC>(
            juce::ParameterID{ oversampling, 1 }, "Oversampling",
            juce::StringArray{ "Off (1x)", "2x", "4x" }, 1));

        params.push_back(std::make_unique<APC>(
            juce::ParameterID{ topology, 1 }, "Topology",
            juce::StringArray{ "Feedback", "Feed-Forward" }, 0));

        params.push_back(std::make_unique<APB>(
            juce::ParameterID{ extSidechain, 1 }, "External Sidechain", false));

        params.push_back(std::make_unique<APB>(
            juce::ParameterID{ transformer, 1 }, "Transformer", true));

        params.push_back(std::make_unique<APB>(
            juce::ParameterID{ safetyLimiter, 1 }, "Safety Limiter", false));

        params.push_back(std::make_unique<APB>(
            juce::ParameterID{ holdMode, 1 }, "Hold Mode", false));

        return { params.begin(), params.end() };
    }
} // namespace LeviaParams
