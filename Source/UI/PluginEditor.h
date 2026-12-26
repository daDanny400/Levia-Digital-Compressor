#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <juce_audio_processors/juce_audio_processors.h>
#include "../PluginProcessor.h"
#include "LeviaLookAndFeel.h"
#include "VUMeterComponent.h"
#include "ExtendedPanelComponent.h"
#include <functional>

class LeviaCompressorAudioProcessorEditor : public juce::AudioProcessorEditor,
                                            private juce::Timer,
                                            private juce::AudioProcessorValueTreeState::Listener
{
public:
    static constexpr double kReferenceAspect = 1344.0 / 468.0; // Exact 2.871795:1 ratio of reference hardware
    static constexpr int    kDefaultWidth    = 980;
    static constexpr int    kDefaultFaceH    = 341;            // 980 / 2.871795 = 341.25
    static constexpr int    kExtendedBayH    = 176;            // Proportional Studio Calibration Bay height

    explicit LeviaCompressorAudioProcessorEditor(LeviaCompressorAudioProcessor& proc);
    ~LeviaCompressorAudioProcessorEditor() override;

    void paint(juce::Graphics& g) override;
    void resized() override;

    /** Expose faceplate-only or expanded toggle for UI testing / preview rendering. */
    void setExtendedPanelOpen(bool open);
    void setPreviewGainReductionDb(float grDb);

private:
    /** Circular hit-tested slider allowing generous transparent padding for unclipped soft shadows. */
    class HardwareKnob : public juce::Slider
    {
    public:
        std::function<void(bool hovered, const juce::String& text)> onHoverOrDrag;
        std::function<juce::String(double)> valueFormatter;

        bool hitTest(int x, int y) override
        {
            const float cx = static_cast<float>(getWidth()) * 0.5f;
            const float cy = static_cast<float>(getHeight()) * 0.5f;
            const float r  = std::min(static_cast<float>(getWidth()), static_cast<float>(getHeight())) * 0.36f;
            const float dx = static_cast<float>(x) - cx;
            const float dy = static_cast<float>(y) - cy;
            return (dx * dx + dy * dy) <= (r * r);
        }

        void mouseEnter(const juce::MouseEvent& e) override
        {
            juce::Slider::mouseEnter(e);
            if (onHoverOrDrag && valueFormatter)
                onHoverOrDrag(true, valueFormatter(getValue()));
        }

        void mouseExit(const juce::MouseEvent& e) override
        {
            juce::Slider::mouseExit(e);
            if (!isMouseButtonDown() && onHoverOrDrag)
                onHoverOrDrag(false, {});
        }

        void mouseDrag(const juce::MouseEvent& e) override
        {
            juce::Slider::mouseDrag(e);
            if (onHoverOrDrag && valueFormatter)
                onHoverOrDrag(true, valueFormatter(getValue()));
        }

        void mouseUp(const juce::MouseEvent& e) override
        {
            juce::Slider::mouseUp(e);
            if (!isMouseOver() && onHoverOrDrag)
                onHoverOrDrag(false, {});
        }
    };

    /** Interactive vintage metal POWER push-button + adjacent amber LED. */
    class PowerButtonComponent : public juce::ToggleButton
    {
    public:
        void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
    };

    /** Interactive AUTOGAIN toggle rendered as the authentic small brushed aluminum rotary switch. */
    class AutoGainSwitchComponent : public juce::ToggleButton
    {
    public:
        explicit AutoGainSwitchComponent(LeviaUI::LeviaLookAndFeel& lf) : lookAndFeelRef(lf) {}
        void paintButton(juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown) override;
        bool hitTest(int x, int y) override
        {
            const float cx = static_cast<float>(getWidth()) * 0.5f;
            const float cy = static_cast<float>(getHeight()) * 0.5f;
            const float r  = std::min(static_cast<float>(getWidth()), static_cast<float>(getHeight())) * 0.36f;
            const float dx = static_cast<float>(x) - cx;
            const float dy = static_cast<float>(y) - cy;
            return (dx * dx + dy * dy) <= (r * r);
        }
    private:
        LeviaUI::LeviaLookAndFeel& lookAndFeelRef;
    };

    /** Glowing amber glass jewel pilot lamp with chrome bezel (dims smoothly when bypassed). */
    class JewelLampComponent : public juce::Component
    {
    public:
        JewelLampComponent() { setInterceptsMouseClicks(false, false); }
        void setPowerOn(bool on) noexcept
        {
            if (powerOn != on)
            {
                powerOn = on;
                repaint();
            }
        }
        void paint(juce::Graphics& g) override;
    private:
        bool powerOn = true;
    };

    /** Discreet hardware-matched pull tab at the bottom-center rim of the cream faceplate. */
    class DrawerToggleTab : public juce::Button
    {
    public:
        DrawerToggleTab() : juce::Button("CalibrationDrawer") {}
        void paintButton(juce::Graphics& g, bool isHover, bool isDown) override;
    };

    void timerCallback() override;
    void parameterChanged(const juce::String& parameterID, float newValue) override;

    void rebuildFaceplateCache(float faceW, float faceH, float scale);
    void configureHardwareKnob(HardwareKnob& knob, LeviaUI::KnobStyle style,
                               float startDeg, float endDeg, double defaultVal);
    void updateRecoveryVisualAngle();
    void syncReleaseFromRecovery(int recIdx);
    void syncRecoveryFromRelease();
    void updateAspectRatioConstraint();
    void showReadout(bool show, const juce::String& text);

    LeviaCompressorAudioProcessor& processor;
    LeviaUI::LeviaLookAndFeel      lookAndFeel;

    // --- Front-Panel Hardware Controls ---
    HardwareKnob trimKnob;
    HardwareKnob inputKnob;
    HardwareKnob modelKnob;
    HardwareKnob recoveryKnob;
    HardwareKnob saturationKnob;
    HardwareKnob outputKnob;
    HardwareKnob dryWetKnob;

    PowerButtonComponent    powerButton;
    AutoGainSwitchComponent autoGainSwitch;
    LeviaUI::VUMeterComponent vuMeter;
    JewelLampComponent      jewelLamp;
    DrawerToggleTab         drawerTab;

    // APVTS Attachments
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> trimAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> inputAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> modelAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> recoveryAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> saturationAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> outputAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> dryWetAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> powerAtt;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> autoGainAtt;

    // Collapsible Dark Studio Calibration Bay
    LeviaUI::ExtendedPanelComponent extendedPanel;
    bool extendedOpen = false;
    bool syncingRecovery = false;

    // Cached HiDPI static cream hardware faceplate (silkscreen, panels, ticks, screws, brushed texture)
    juce::Image cachedFaceplate;
    int         cachedFaceW     = 0;
    int         cachedFaceH     = 0;
    float       cachedFaceScale = 0.0f;

    // Floating value readout badge when hovering/dragging front-panel knobs
    juce::String activeReadoutText;
    bool         readoutVisible = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR(LeviaCompressorAudioProcessorEditor)
};
