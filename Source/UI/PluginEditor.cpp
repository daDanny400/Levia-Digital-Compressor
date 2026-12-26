#include "PluginEditor.h"
#include <cmath>
#include <algorithm>

namespace
{
    // Exact angular map for the 11 physical dots around RECOVERY (skipping blank 6:00 space above label)
    // Index 0 = HOLD (0 deg / 12:00)
    // 1..5 = +30, +60, +90, +120, +150 deg (1, 1.5, 2, 2.5, 3)
    // 6..10 = +210, +240, +270, +300, +330 deg (4, 4.5, 5, 5.5, 6)
    constexpr std::array<float, 11> kRecoveryDotDeg = {
          0.0f,  // 0: HOLD (red)
         30.0f,  // 1: 1 (FAST)
         60.0f,  // 2: 1.5 (red)
         90.0f,  // 3: 2
        120.0f,  // 4: 2.5 (red)
        150.0f,  // 5: 3
        210.0f,  // 6: 4 (-150)
        240.0f,  // 7: 4.5 (red, -120)
        270.0f,  // 8: 5 (-90)
        300.0f,  // 9: 5.5 (red, -60)
        330.0f   // 10: 6 (SLOW, -30)
    };

    void drawTrackedText(juce::Graphics& g, const juce::String& text,
                         float cx, float cy, const juce::Font& font,
                         float trackingPx, juce::Colour colour)
    {
        g.setFont(font);
        g.setColour(colour);

        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText(font, text, 0.0f, 0.0f);

        // Apply uniform letter tracking
        const int n = glyphs.getNumGlyphs();
        if (n <= 0) return;

        float totalW = 0.0f;
        std::vector<float> charW(static_cast<size_t>(n), 0.0f);
        for (int i = 0; i < n; ++i)
        {
            const juce::String ch = text.substring(i, i + 1);
            charW[static_cast<size_t>(i)] = juce::GlyphArrangement::getStringWidth(font, ch);
            totalW += charW[static_cast<size_t>(i)] + (i + 1 < n ? trackingPx : 0.0f);
        }

        float curX = cx - totalW * 0.5f;
        const float h = font.getHeight();
        for (int i = 0; i < n; ++i)
        {
            const juce::String ch = text.substring(i, i + 1);
            g.drawText(ch,
                       juce::Rectangle<float>(curX - 1.0f, cy - h * 0.5f, charW[static_cast<size_t>(i)] + 2.0f, h),
                       juce::Justification::centred, false);
            curX += charW[static_cast<size_t>(i)] + trackingPx;
        }
    }
} // namespace

// ============================================================================
// Sub-Components
// ============================================================================

void LeviaCompressorAudioProcessorEditor::PowerButtonComponent::paintButton(
    juce::Graphics& g, bool shouldDrawButtonAsHighlighted, bool shouldDrawButtonAsDown)
{
    auto b = getLocalBounds().toFloat();
    // Power button occupies left side, warm amber LED sits right next to it
    const float btnCx = b.getX() + b.getHeight() * 0.50f;
    const float btnCy = b.getCentreY();
    const float btnR  = b.getHeight() * 0.30f;

    LeviaUI::LeviaLookAndFeel::drawPowerButton(g, btnCx, btnCy, btnR,
                                               getToggleState(),
                                               shouldDrawButtonAsHighlighted,
                                               shouldDrawButtonAsDown);

    const float ledCx = b.getX() + b.getWidth() * 0.77f;
    const float ledCy = btnCy;
    const float ledR  = btnR * 0.295f;
    LeviaUI::LeviaLookAndFeel::drawPowerLed(g, ledCx, ledCy, ledR, getToggleState());
}

void LeviaCompressorAudioProcessorEditor::AutoGainSwitchComponent::paintButton(
    juce::Graphics& g, bool /*shouldDrawButtonAsHighlighted*/, bool /*shouldDrawButtonAsDown*/)
{
    const float w = static_cast<float>(getWidth());
    const float h = static_cast<float>(getHeight());
    const float angle = getToggleState() ? juce::degreesToRadians(32.0f) : juce::degreesToRadians(-32.0f);

    // Reuse our exact SmallSilver LookAndFeel renderer by creating a lightweight dummy slider state
    juce::Slider dummy;
    dummy.getProperties().set(LeviaUI::kKnobStyleProp, static_cast<int>(LeviaUI::KnobStyle::SmallSilver));
    dummy.getProperties().set("ExplicitAngleRad", angle);
    lookAndFeelRef.drawRotarySlider(g, 0, 0, static_cast<int>(w), static_cast<int>(h),
                                    getToggleState() ? 1.0f : 0.0f,
                                    juce::degreesToRadians(-32.0f),
                                    juce::degreesToRadians(32.0f),
                                    dummy);
}

void LeviaCompressorAudioProcessorEditor::DrawerToggleTab::paintButton(
    juce::Graphics& g, bool isHover, bool isDown)
{
    auto b = getLocalBounds().toFloat().reduced(1.0f);
    const bool open = getToggleState();

    // Ultra-clean recessed warm-taupe engraved pill matching the vintage cream faceplate
    juce::Colour bg = isHover ? juce::Colour(0xFFCBC4B6) : juce::Colour(0xFFD6D0C2);
    if (isDown) bg = juce::Colour(0xFFBFB8A9);

    g.setColour(bg.withAlpha(isHover ? 0.92f : 0.65f));
    g.fillRoundedRectangle(b, b.getHeight() * 0.45f);

    g.setColour(juce::Colour(0xFF9C9587).withAlpha(isHover ? 0.85f : 0.48f));
    g.drawRoundedRectangle(b, b.getHeight() * 0.45f, 0.9f);

    g.setFont(LeviaUI::LeviaLookAndFeel::makeHardwareFont(std::max(8.0f, b.getHeight() * 0.58f), false));
    g.setColour(isHover ? LeviaUI::Palette::crimsonBase : LeviaUI::Palette::inkMuted);
    g.drawText(open ? "HIDE CALIBRATION ^" : "CALIBRATION & PRESETS v",
               b, juce::Justification::centred, false);
}

// ============================================================================
// Main Editor
// ============================================================================

LeviaCompressorAudioProcessorEditor::LeviaCompressorAudioProcessorEditor(LeviaCompressorAudioProcessor& proc)
    : AudioProcessorEditor(&proc),
      processor(proc),
      autoGainSwitch(lookAndFeel),
      extendedPanel(proc)
{
    setLookAndFeel(&lookAndFeel);

    auto& apvts = processor.getAPVTS();

    // --- Configure Front-Panel Hardware Controls ---
    configureHardwareKnob(trimKnob, LeviaUI::KnobStyle::TrimScrew, -180.0f, 90.0f, 0.0);
    trimKnob.valueFormatter = [](double v) {
        return "TRIM: " + juce::String(v >= 0.0 ? "+" : "") + juce::String(v, 1) + " dB";
    };

    configureHardwareKnob(inputKnob, LeviaUI::KnobStyle::BigSilverInput, -144.0f, 144.0f, 3.5);
    inputKnob.valueFormatter = [](double v) {
        return "INPUT CONTROL: " + juce::String(v, 2) + " (+" + juce::String(v * 2.4, 1) + " dB)";
    };

    configureHardwareKnob(modelKnob, LeviaUI::KnobStyle::CreamPointer, -58.0f, 58.0f, 0.0);
    modelKnob.valueFormatter = [](double v) {
        const int m = std::clamp(static_cast<int>(std::lround(v)), 0, 2);
        const char* names[3] = { "MODEL A: 6386 Smooth", "MODEL B: RS124 Classic", "MODEL C: Modern Hot" };
        return juce::String(names[m]);
    };

    configureHardwareKnob(recoveryKnob, LeviaUI::KnobStyle::CreamPointer, 0.0f, 330.0f, 5.0);
    recoveryKnob.valueFormatter = [](double v) {
        const int idx = std::clamp(static_cast<int>(std::lround(v)), 0, 10);
        if (idx == 0)
            return juce::String("RECOVERY: HOLD (Freeze)");
        const float ms = LeviaParams::recoveryPresetMs[static_cast<size_t>(idx)];
        const char* labels[11] = { "HOLD", "1", "1.5", "2", "2.5", "3", "4", "4.5", "5", "5.5", "6" };
        return "RECOVERY: " + juce::String(labels[idx]) + " (" + juce::String(static_cast<int>(ms)) + " ms)";
    };

    configureHardwareKnob(saturationKnob, LeviaUI::KnobStyle::CreamPointer, -150.0f, 150.0f, 25.0);
    saturationKnob.valueFormatter = [](double v) {
        return "SATURATION: " + juce::String(v, 0) + "%";
    };

    configureHardwareKnob(outputKnob, LeviaUI::KnobStyle::BigSilverOutput, -144.0f, 144.0f, 0.0);
    outputKnob.valueFormatter = [](double v) {
        return "OUTPUT ATTEN: " + juce::String(v, 1) + " dB";
    };

    configureHardwareKnob(dryWetKnob, LeviaUI::KnobStyle::SmallSilver, -135.0f, 135.0f, 100.0);
    dryWetKnob.valueFormatter = [](double v) {
        return "MIX: " + juce::String(v, 0) + "% WET";
    };

    // Attachments
    trimAtt       = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, LeviaParams::trimDb, trimKnob);
    inputAtt      = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, LeviaParams::inputControl, inputKnob);
    modelAtt      = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, LeviaParams::model, modelKnob);
    recoveryAtt   = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, LeviaParams::recovery, recoveryKnob);
    saturationAtt = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, LeviaParams::saturation, saturationKnob);
    outputAtt     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, LeviaParams::outputAttenDb, outputKnob);
    dryWetAtt     = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(apvts, LeviaParams::dryWet, dryWetKnob);

    powerButton.setClickingTogglesState(true);
    powerAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, LeviaParams::power, powerButton);

    autoGainSwitch.setClickingTogglesState(true);
    autoGainAtt = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, LeviaParams::autoGain, autoGainSwitch);

    // Sync RECOVERY discrete switch <-> Release (ms) + Hold Mode cleanly
    recoveryKnob.onValueChange = [this]()
    {
        updateRecoveryVisualAngle();
        if (!syncingRecovery)
        {
            const int idx = std::clamp(static_cast<int>(std::lround(recoveryKnob.getValue())), 0, 10);
            syncReleaseFromRecovery(idx);
        }
    };
    updateRecoveryVisualAngle();

    // Listen to Power, Release, and Hold Mode updates (e.g. from host automation or Calibration Bay)
    apvts.addParameterListener(LeviaParams::power, this);
    apvts.addParameterListener(LeviaParams::releaseMs, this);
    apvts.addParameterListener(LeviaParams::holdMode, this);

    addAndMakeVisible(vuMeter);
    addAndMakeVisible(trimKnob);
    addAndMakeVisible(inputKnob);
    addAndMakeVisible(modelKnob);
    addAndMakeVisible(recoveryKnob);
    addAndMakeVisible(autoGainSwitch);
    addAndMakeVisible(saturationKnob);
    addAndMakeVisible(outputKnob);
    addAndMakeVisible(dryWetKnob);
    addAndMakeVisible(powerButton);

    // Collapsible Studio Calibration Bay
    extendedOpen = processor.isExtendedPanelOpen();
    drawerTab.setClickingTogglesState(true);
    drawerTab.setToggleState(extendedOpen, juce::dontSendNotification);
    drawerTab.onClick = [this]()
    {
        setExtendedPanelOpen(drawerTab.getToggleState());
    };
    addAndMakeVisible(drawerTab);
    addChildComponent(extendedPanel);
    extendedPanel.setVisible(extendedOpen);

    // Initial power state reflected on VU backlight
    const bool initPower = apvts.getRawParameterValue(LeviaParams::power)->load() >= 0.5f;
    vuMeter.setPowerOn(initPower);

    // Resizable window with locked proportional hardware geometry
    setResizable(true, true);
    updateAspectRatioConstraint();
    setSize(kDefaultWidth, extendedOpen ? (kDefaultFaceH + kExtendedBayH) : kDefaultFaceH);

    startTimerHz(60);
}

LeviaCompressorAudioProcessorEditor::~LeviaCompressorAudioProcessorEditor()
{
    stopTimer();
    auto& apvts = processor.getAPVTS();
    apvts.removeParameterListener(LeviaParams::power, this);
    apvts.removeParameterListener(LeviaParams::releaseMs, this);
    apvts.removeParameterListener(LeviaParams::holdMode, this);
    setLookAndFeel(nullptr);
}

void LeviaCompressorAudioProcessorEditor::configureHardwareKnob(HardwareKnob& knob,
                                                                LeviaUI::KnobStyle style,
                                                                float startDeg, float endDeg,
                                                                double defaultVal)
{
    knob.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
    knob.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
    knob.setRotaryParameters(juce::degreesToRadians(startDeg), juce::degreesToRadians(endDeg), true);
    knob.getProperties().set(LeviaUI::kKnobStyleProp, static_cast<int>(style));
    knob.setDoubleClickReturnValue(true, defaultVal);
    knob.setVelocityBasedMode(false);
    knob.setMouseDragSensitivity(140);

    knob.onHoverOrDrag = [this](bool visible, const juce::String& text)
    {
        showReadout(visible, text);
    };
}

void LeviaCompressorAudioProcessorEditor::showReadout(bool show, const juce::String& text)
{
    readoutVisible    = show && text.isNotEmpty();
    activeReadoutText = text;
    repaint();
}

void LeviaCompressorAudioProcessorEditor::updateRecoveryVisualAngle()
{
    const int idx = std::clamp(static_cast<int>(std::lround(recoveryKnob.getValue())), 0, 10);
    const float rad = juce::degreesToRadians(kRecoveryDotDeg[static_cast<size_t>(idx)]);
    recoveryKnob.getProperties().set("ExplicitAngleRad", rad);
    recoveryKnob.repaint();
}

void LeviaCompressorAudioProcessorEditor::syncReleaseFromRecovery(int recIdx)
{
    syncingRecovery = true;
    auto& apvts = processor.getAPVTS();

    if (auto* holdParam = apvts.getParameter(LeviaParams::holdMode))
        holdParam->setValueNotifyingHost(recIdx == 0 ? 1.0f : 0.0f);

    if (recIdx > 0 && recIdx < static_cast<int>(LeviaParams::recoveryPresetMs.size()))
    {
        if (auto* relParam = apvts.getParameter(LeviaParams::releaseMs))
        {
            const float targetMs = LeviaParams::recoveryPresetMs[static_cast<size_t>(recIdx)];
            relParam->setValueNotifyingHost(relParam->convertTo0to1(targetMs));
        }
    }
    syncingRecovery = false;
}

void LeviaCompressorAudioProcessorEditor::syncRecoveryFromRelease()
{
    if (syncingRecovery)
        return;

    syncingRecovery = true;
    auto& apvts = processor.getAPVTS();
    const bool isHold = apvts.getRawParameterValue(LeviaParams::holdMode)->load() >= 0.5f;

    int bestIdx = 0;
    if (!isHold)
    {
        const float relMs = apvts.getRawParameterValue(LeviaParams::releaseMs)->load();
        float bestDist = 1.0e9f;
        bestIdx = 1;
        for (int i = 1; i < static_cast<int>(LeviaParams::recoveryPresetMs.size()); ++i)
        {
            const float dist = std::abs(std::log(std::max(1.0f, relMs))
                                        - std::log(LeviaParams::recoveryPresetMs[static_cast<size_t>(i)]));
            if (dist < bestDist)
            {
                bestDist = dist;
                bestIdx  = i;
            }
        }
    }

    if (auto* recParam = apvts.getParameter(LeviaParams::recovery))
    {
        const float norm = recParam->convertTo0to1(static_cast<float>(bestIdx));
        if (std::abs(recParam->getValue() - norm) > 0.01f)
            recParam->setValueNotifyingHost(norm);
    }

    updateRecoveryVisualAngle();
    syncingRecovery = false;
}

void LeviaCompressorAudioProcessorEditor::parameterChanged(const juce::String& parameterID, float newValue)
{
    juce::MessageManager::callAsync([safeThis = juce::Component::SafePointer<LeviaCompressorAudioProcessorEditor>(this),
                                     parameterID, newValue]()
    {
        if (!safeThis) return;

        if (parameterID == LeviaParams::power)
        {
            const bool isOn = (newValue >= 0.5f);
            safeThis->vuMeter.setPowerOn(isOn);
            safeThis->vuMeter.repaint();
        }
        else if (parameterID == LeviaParams::releaseMs || parameterID == LeviaParams::holdMode)
        {
            safeThis->syncRecoveryFromRelease();
        }
    });
}

void LeviaCompressorAudioProcessorEditor::updateAspectRatioConstraint()
{
    const double fullAspect = extendedOpen
        ? (static_cast<double>(kDefaultWidth) / static_cast<double>(kDefaultFaceH + kExtendedBayH))
        : kReferenceAspect;

    if (auto* c = getConstrainer())
    {
        c->setFixedAspectRatio(fullAspect);
        const int minW = 660;
        const int maxW = 1860;
        c->setSizeLimits(minW, static_cast<int>(std::lround(minW / fullAspect)),
                         maxW, static_cast<int>(std::lround(maxW / fullAspect)));
    }
}

void LeviaCompressorAudioProcessorEditor::setExtendedPanelOpen(bool open)
{
    if (extendedOpen == open)
        return;

    extendedOpen = open;
    processor.setExtendedPanelOpen(open);
    drawerTab.setToggleState(open, juce::dontSendNotification);
    extendedPanel.setVisible(open);

    const int curW   = std::max(660, getWidth());
    const int faceH  = static_cast<int>(std::lround(static_cast<double>(curW) / kReferenceAspect));
    const int bayH   = static_cast<int>(std::lround(static_cast<double>(curW) * (static_cast<double>(kExtendedBayH) / static_cast<double>(kDefaultWidth))));

    updateAspectRatioConstraint();
    setSize(curW, open ? (faceH + bayH) : faceH);
    if (open)
        extendedPanel.refreshPresetControls();
}

void LeviaCompressorAudioProcessorEditor::setPreviewGainReductionDb(float grDb)
{
    vuMeter.snapNeedleToGrDb(grDb);
    vuMeter.repaint();
}

void LeviaCompressorAudioProcessorEditor::timerCallback()
{
    constexpr float dt = 1.0f / 60.0f;
    const bool powerOn = processor.getAPVTS().getRawParameterValue(LeviaParams::power)->load() >= 0.5f;
    const float grDb   = powerOn ? processor.getMeterGrDb() : 0.0f;

    vuMeter.setPowerOn(powerOn);
    vuMeter.setTargetGrDb(grDb);
    if (vuMeter.tickBallistics(dt))
        vuMeter.repaint();

    if (extendedOpen)
        extendedPanel.tickMeters(dt);
}

// ============================================================================
// Static Hardware Faceplate Rendering (100% Vector, Cached at Physical DPI)
// ============================================================================

void LeviaCompressorAudioProcessorEditor::rebuildFaceplateCache(float faceW, float faceH, float scale)
{
    const int w = std::max(1, static_cast<int>(std::lround(faceW)));
    const int h = std::max(1, static_cast<int>(std::lround(faceH)));
    const int imgW = std::max(1, static_cast<int>(std::ceil(static_cast<float>(w) * scale)));
    const int imgH = std::max(1, static_cast<int>(std::ceil(static_cast<float>(h) * scale)));

    cachedFaceplate = juce::Image(juce::Image::ARGB, imgW, imgH, true);
    cachedFaceW     = w;
    cachedFaceH     = h;
    cachedFaceScale = scale;

    juce::Graphics g(cachedFaceplate);
    g.addTransform(juce::AffineTransform::scale(scale));

    const float W = static_cast<float>(w);
    const float H = static_cast<float>(h);

    using namespace LeviaUI;

    // --- 1. Warm Cream Vintage Anodized Aluminum Faceplate with Soft Overhead Ceiling-Light Gradient ---
    {
        // Vertical studio light falloff: brighter top illuminated by ceiling light, gently richer shaded lower edge
        juce::ColourGradient baseGrad(juce::Colour(0xFFEEE9DF), W * 0.5f, 0.0f,
                                      juce::Colour(0xFFC8C1B2), W * 0.5f, H, false);
        baseGrad.addColour(0.38, juce::Colour(0xFFE3DDD1));
        baseGrad.addColour(0.72, juce::Colour(0xFFD6D0C2));
        g.setGradientFill(baseGrad);
        g.fillRect(0.0f, 0.0f, W, H);

        // Soft overhead ceiling light cone falling from above top-center down across the faceplate
        juce::ColourGradient ceilingLight(juce::Colour(0xFFFFFDF7).withAlpha(0.30f), W * 0.50f, -H * 0.16f,
                                          juce::Colours::transparentWhite,           W * 0.50f,  H * 0.90f, true);
        ceilingLight.addColour(0.45, juce::Colour(0xFFFFFCF3).withAlpha(0.13f));
        g.setGradientFill(ceilingLight);
        g.fillRect(0.0f, 0.0f, W, H);

        // Gentle lower-corner ambient shadow falloff away from overhead ceiling fixture
        juce::ColourGradient botLeftShade(juce::Colour(0xFF5A5448).withAlpha(0.13f), 0.0f, H,
                                          juce::Colours::transparentBlack,           W * 0.34f, H * 0.45f, true);
        g.setGradientFill(botLeftShade);
        g.fillRect(0.0f, 0.0f, W * 0.45f, H);

        juce::ColourGradient botRightShade(juce::Colour(0xFF5A5448).withAlpha(0.14f), W, H,
                                           juce::Colours::transparentBlack,           W * 0.66f, H * 0.45f, true);
        g.setGradientFill(botRightShade);
        g.fillRect(W * 0.55f, 0.0f, W * 0.45f, H);

        // Subtle side-edge rack-ear vignettes
        juce::ColourGradient leftEdge(juce::Colour(0xFF7B766A).withAlpha(0.18f), 0.0f, H * 0.5f,
                                      juce::Colours::transparentBlack,           W * 0.055f, H * 0.5f, false);
        g.setGradientFill(leftEdge);
        g.fillRect(0.0f, 0.0f, W * 0.07f, H);

        juce::ColourGradient rightEdge(juce::Colours::transparentBlack,           W * 0.945f, H * 0.5f,
                                       juce::Colour(0xFF6B665A).withAlpha(0.20f), W, H * 0.5f, false);
        g.setGradientFill(rightEdge);
        g.fillRect(W * 0.93f, 0.0f, W * 0.07f, H);

        // Ultra-fine horizontal brushed anodized micro-grain
        for (float y = 1.0f; y < H; y += 2.0f)
        {
            const uint32_t hash = static_cast<uint32_t>(y * 2654435761.0f);
            const float a = 0.008f + 0.012f * static_cast<float>((hash >> 16) & 0xFF) / 255.0f;
            g.setColour(((hash & 1u) == 0 ? juce::Colours::white : juce::Colour(0xFF5A5448)).withAlpha(a));
            g.drawHorizontalLine(static_cast<int>(y), 0.0f, W);
        }

        // Tactile hardware top specular bevel & bottom recessed edge lip
        g.setColour(juce::Colours::white.withAlpha(0.65f));
        g.fillRect(0.0f, 0.0f, W, 1.5f);
        g.setColour(juce::Colour(0xFF706B60).withAlpha(0.75f));
        g.fillRect(0.0f, H - 2.0f, W, 2.0f);
        g.setColour(juce::Colours::white.withAlpha(0.32f));
        g.fillRect(0.0f, 0.0f, 1.2f, H);
        g.setColour(juce::Colour(0xFF6B665C).withAlpha(0.50f));
        g.fillRect(W - 1.5f, 0.0f, 1.5f, H);
    }

    // --- 2. Four Corner Rack-Mount Slots & Socket-Head Screws ---
    {
        const float slotW = H * 0.056f;
        const float slotH = H * 0.036f;
        LeviaLookAndFeel::drawCornerRackSlot(g, W * 0.0184f, H * 0.0445f, slotW, slotH);
        LeviaLookAndFeel::drawCornerRackSlot(g, W * 0.9810f, H * 0.0445f, slotW, slotH);
        LeviaLookAndFeel::drawCornerRackSlot(g, W * 0.0184f, H * 0.9569f, slotW, slotH);
        LeviaLookAndFeel::drawCornerRackSlot(g, W * 0.9810f, H * 0.9569f, slotW, slotH);

        const float scrR = H * 0.0255f;
        LeviaLookAndFeel::drawHexSocketScrew(g, W * 0.0623f, H * 0.0690f, scrR);
        LeviaLookAndFeel::drawHexSocketScrew(g, W * 0.9368f, H * 0.0690f, scrR);
        LeviaLookAndFeel::drawHexSocketScrew(g, W * 0.0623f, H * 0.9320f, scrR);
        LeviaLookAndFeel::drawHexSocketScrew(g, W * 0.9368f, H * 0.9320f, scrR);
    }

    // Shared silkscreen typography sizes (embedded geometric Bold for bigger/section labels, Regular for basic/scale labels)
    const juce::Font sectionFont = LeviaLookAndFeel::makeHardwareFont(H * 0.044f, true);
    const juce::Font subFont     = LeviaLookAndFeel::makeHardwareFont(H * 0.037f, true);
    const juce::Font smallFont   = LeviaLookAndFeel::makeHardwareFont(H * 0.035f, false);

    // --- 3. Left Labels (TRIM & POWER — clean brushed cream panel between them) ---
    {
        drawTrackedText(g, "TRIM",  W * 0.108f, H * 0.160f, sectionFont, H * 0.002f, Palette::inkDark);
        drawTrackedText(g, "POWER", W * 0.108f, H * 0.728f, subFont,     H * 0.002f, Palette::inkDark);
    }

    // --- 4. INPUT CONTROL Shield Crimson Frame, Radial Scale (0..10), and Labels ---
    {
        const float cx = W * 0.2195f;
        const float cy = H * 0.500f;

        drawTrackedText(g, "INPUT",   cx, H * 0.205f, sectionFont, H * 0.002f, Palette::inkDark);
        drawTrackedText(g, "CONTROL", cx, H * 0.248f, sectionFont, H * 0.002f, Palette::inkDark);

        // Chamfered-bottom shield outline in signature crimson (#7C2A28)
        const float xL   = W * 0.145f;
        const float xR   = W * 0.294f;
        const float yT   = H * 0.290f;
        const float yMid = H * 0.580f;
        const float yB   = H * 0.704f;
        const float xBL  = W * 0.174f;
        const float xBR  = W * 0.265f;

        juce::Path rawFrame;
        rawFrame.startNewSubPath(xL, yT);
        rawFrame.lineTo(xR, yT);
        rawFrame.lineTo(xR, yMid);
        rawFrame.lineTo(xBR, yB);
        rawFrame.lineTo(xBL, yB);
        rawFrame.lineTo(xL, yMid);
        rawFrame.closeSubPath();

        const juce::Path framePath = rawFrame.createPathWithRoundedCorners(H * 0.032f);
        g.setColour(Palette::crimsonBase);
        g.strokePath(framePath, juce::PathStrokeType(std::max(1.8f, H * 0.0058f)));

        // Radial Scale Ticks (0..10 with 4 fine minor ticks per step, clean breathing room inside frame)
        const float startDeg = -144.0f;
        const float endDeg   =  144.0f;
        const float rIn      = H * 0.132f;
        const float rMinOut  = H * 0.149f;
        const float rMajOut  = H * 0.160f;
        const float rNum     = H * 0.184f;

        g.setFont(LeviaLookAndFeel::makeHardwareFont(H * 0.037f, false));
        for (int i = 0; i <= 50; ++i)
        {
            const float frac = static_cast<float>(i) / 50.0f;
            const float a    = juce::degreesToRadians(startDeg + frac * (endDeg - startDeg));
            const float sx   = std::sin(a);
            const float cd   = -std::cos(a);
            const bool major = (i % 5 == 0);

            const float rOut = major ? rMajOut : rMinOut;
            g.setColour(Palette::inkDark.withAlpha(major ? 0.94f : 0.78f));
            g.drawLine(cx + sx * rIn,  cy + cd * rIn,
                       cx + sx * rOut, cy + cd * rOut,
                       major ? std::max(1.5f, H * 0.0044f) : std::max(1.0f, H * 0.0026f));

            if (major)
            {
                const int val = i / 5;
                const float nx = cx + sx * rNum;
                const float ny = cy + cd * rNum;
                g.setColour(Palette::inkDark);
                g.drawText(juce::String(val),
                           juce::Rectangle<float>(nx - H * 0.045f, ny - H * 0.030f, H * 0.090f, H * 0.060f),
                           juce::Justification::centred, false);
            }
        }
    }

    // --- 5. MODEL (A / B / C) Scale & Label ---
    {
        const float cx = W * 0.344f;
        const float cy = H * 0.258f;
        drawTrackedText(g, "MODEL", cx, H * 0.075f, sectionFont, H * 0.0025f, Palette::inkDark);

        const float angles[3] = { -58.0f, 0.0f, 58.0f };
        const char* labels[3] = { "A", "B", "C" };
        const float dotR = H * 0.0082f;

        g.setFont(subFont);
        for (int i = 0; i < 3; ++i)
        {
            const float a  = juce::degreesToRadians(angles[i]);
            const float sx = std::sin(a);
            const float cd = -std::cos(a);

            const float dx = cx + sx * (H * 0.112f);
            const float dy = cy + cd * (H * 0.112f);
            g.setColour(Palette::inkDark);
            g.fillEllipse(dx - dotR, dy - dotR, dotR * 2.0f, dotR * 2.0f);

            const float lx = cx + sx * (H * 0.146f);
            const float ly = cy + cd * (H * 0.146f);
            g.drawText(labels[i],
                       juce::Rectangle<float>(lx - H * 0.035f, ly - H * 0.025f, H * 0.070f, H * 0.050f),
                       juce::Justification::centred, false);
        }
    }

    // --- 6. RECOVERY (HOLD, 1..6 + intermediate red dots, SLOW / FAST) ---
    {
        const float cx = W * 0.344f;
        const float cy = H * 0.785f;
        drawTrackedText(g, "RECOVERY", cx, H * 0.946f, sectionFont, H * 0.0025f, Palette::inkDark);

        const float rDot = H * 0.106f;
        const float rLbl = H * 0.138f;
        const float dotR = H * 0.0076f;

        const char* numLabels[11] = { "HOLD", "1", "", "2", "", "3", "4", "", "5", "", "6" };
        const bool  isRedDot[11]  = { true, false, true, false, true, false, false, true, false, true, false };

        for (int i = 0; i < 11; ++i)
        {
            const float a  = juce::degreesToRadians(kRecoveryDotDeg[static_cast<size_t>(i)]);
            const float sx = std::sin(a);
            const float cd = -std::cos(a);

            const float dx = cx + sx * rDot;
            const float dy = cy + cd * rDot;
            g.setColour(isRedDot[i] ? Palette::crimsonBase : Palette::inkDark);
            g.fillEllipse(dx - dotR, dy - dotR, dotR * 2.0f, dotR * 2.0f);

            if (numLabels[i][0] != '\0')
            {
                const bool isHold = (i == 0);
                const float lx = cx + sx * (isHold ? (H * 0.140f) : rLbl);
                const float ly = cy + cd * (isHold ? (H * 0.136f) : rLbl);

                g.setFont(isHold ? subFont : smallFont);
                g.setColour(isHold ? Palette::crimsonBase : Palette::inkDark);
                g.drawText(numLabels[i],
                           juce::Rectangle<float>(lx - H * 0.065f, ly - H * 0.025f, H * 0.130f, H * 0.050f),
                           juce::Justification::centred, false);
            }
        }

        // SLOW (upper-left) & FAST (upper-right) markings (basic regular weight)
        const juce::Font sfFont = LeviaLookAndFeel::makeHardwareFont(H * 0.031f, false);
        g.setFont(sfFont);
        g.setColour(Palette::inkDark);
        g.drawText("SLOW", juce::Rectangle<float>(cx - H * 0.195f, cy - H * 0.134f, H * 0.105f, H * 0.042f),
                   juce::Justification::centredRight, false);
        g.drawText("FAST", juce::Rectangle<float>(cx + H * 0.092f, cy - H * 0.134f, H * 0.105f, H * 0.042f),
                   juce::Justification::centredLeft, false);
    }

    // --- 7. AUTOGAIN Crimson Tapered Plate (OFF / ON) ---
    {
        const float cx = W * 0.654f;
        drawTrackedText(g, "AUTOGAIN", cx, H * 0.075f, sectionFont, H * 0.0025f, Palette::inkDark);

        // Tapered crimson badge behind the AUTOGAIN switch
        const float topL = W * 0.608f;
        const float topR = W * 0.699f;
        const float yT   = H * 0.125f;
        const float yMid = H * 0.172f;
        const float yBot = H * 0.258f;

        juce::Path badge;
        badge.startNewSubPath(topL, yT);
        badge.lineTo(topR, yT);
        badge.lineTo(topR, yMid);
        badge.lineTo(cx + W * 0.023f, yMid);
        badge.lineTo(cx + W * 0.014f, yBot);
        badge.lineTo(cx - W * 0.014f, yBot);
        badge.lineTo(cx - W * 0.023f, yMid);
        badge.lineTo(topL, yMid);
        badge.closeSubPath();

        const juce::Path roundedBadge = badge.createPathWithRoundedCorners(H * 0.012f);

        // Subtle recessed plate bevel & fill
        juce::ColourGradient badgeGrad(Palette::crimsonHighlight, cx, yT,
                                       Palette::crimsonDark,      cx, yBot, false);
        g.setGradientFill(badgeGrad);
        g.fillPath(roundedBadge);

        // White OFF / ON text + two small white indicator dots (basic regular weight)
        const juce::Font agFont = LeviaLookAndFeel::makeHardwareFont(H * 0.032f, false);
        g.setFont(agFont);
        g.setColour(Palette::inkLight);
        g.drawText("OFF", juce::Rectangle<float>(topL, yT, W * 0.035f, yMid - yT), juce::Justification::centred, false);
        g.drawText("ON",  juce::Rectangle<float>(topR - W * 0.032f, yT, W * 0.032f, yMid - yT), juce::Justification::centred, false);

        const float dotR = H * 0.0068f;
        const float swCy = H * 0.258f;
        for (float deg : { -32.0f, 32.0f })
        {
            const float a = juce::degreesToRadians(deg);
            const float dx = cx + std::sin(a) * (H * 0.088f);
            const float dy = swCy - std::cos(a) * (H * 0.088f);
            g.setColour(Palette::inkLight);
            g.fillEllipse(dx - dotR, dy - dotR, dotR * 2.0f, dotR * 2.0f);
        }
    }

    // --- 8. SATURATION Dial (0..100, 11 dots) ---
    {
        const float cx = W * 0.654f;
        const float cy = H * 0.785f;
        drawTrackedText(g, "SATURATION", cx, H * 0.946f, sectionFont, H * 0.0025f, Palette::inkDark);

        const float rDot = H * 0.106f;
        const float rLbl = H * 0.142f;
        const float dotR = H * 0.0076f;

        g.setFont(smallFont);
        for (int i = 0; i <= 10; ++i)
        {
            const float deg = -150.0f + static_cast<float>(i) * 30.0f;
            const float a   = juce::degreesToRadians(deg);
            const float sx  = std::sin(a);
            const float cd  = -std::cos(a);

            const float dx = cx + sx * rDot;
            const float dy = cy + cd * rDot;
            g.setColour(Palette::inkDark);
            g.fillEllipse(dx - dotR, dy - dotR, dotR * 2.0f, dotR * 2.0f);

            if ((i % 2) == 0)
            {
                const int val = i * 10;
                const float lx = cx + sx * rLbl;
                const float ly = cy + cd * rLbl;
                g.drawText(juce::String(val),
                           juce::Rectangle<float>(lx - H * 0.055f, ly - H * 0.024f, H * 0.110f, H * 0.048f),
                           juce::Justification::centred, false);
            }
        }
    }

    // --- 9. OUTPUT ATTENUATOR (dB) Solid Crimson Panel & White Radial Scale (-10..0) ---
    {
        const float cx = W * 0.7795f;
        const float cy = H * 0.500f;

        drawTrackedText(g, "OUTPUT",          cx, H * 0.205f, sectionFont, H * 0.002f, Palette::inkDark);
        drawTrackedText(g, "ATTENUATOR (dB)", cx, H * 0.248f, sectionFont, H * 0.0018f, Palette::inkDark);

        const juce::Rectangle<float> plate(W * 0.705f, H * 0.290f, W * 0.149f, H * 0.412f);
        const float cr = H * 0.022f;

        // Subtle recessed plate shadow + solid vintage crimson fill with gentle top-left sheen
        g.setColour(juce::Colour(0xFF1A0908).withAlpha(0.18f));
        g.fillRoundedRectangle(plate.translated(H * 0.005f, H * 0.008f), cr);

        juce::ColourGradient plateGrad(Palette::crimsonHighlight.interpolatedWith(Palette::crimsonBase, 0.45f),
                                       plate.getX(), plate.getY(),
                                       Palette::crimsonDark.interpolatedWith(Palette::crimsonBase, 0.45f),
                                       plate.getRight(), plate.getBottom(), false);
        g.setGradientFill(plateGrad);
        g.fillRoundedRectangle(plate, cr);

        // Subtle bevel highlight around solid crimson plate
        juce::ColourGradient plateRim(juce::Colours::white.withAlpha(0.22f), plate.getX(), plate.getY(),
                                      juce::Colours::black.withAlpha(0.28f), plate.getRight(), plate.getBottom(), false);
        g.setGradientFill(plateRim);
        g.drawRoundedRectangle(plate.reduced(0.6f), cr, 1.1f);

        // White Radial Scale (-10..0, 4 minor sub-ticks per integer, clean margin inside plate)
        const float startDeg = -144.0f;
        const float endDeg   =  144.0f;
        const float rIn      = H * 0.132f;
        const float rMinOut  = H * 0.149f;
        const float rMajOut  = H * 0.160f;
        const float rNum     = H * 0.184f;

        g.setFont(LeviaLookAndFeel::makeHardwareFont(H * 0.035f, false));
        for (int i = 0; i <= 50; ++i)
        {
            const float frac = static_cast<float>(i) / 50.0f;
            const float a    = juce::degreesToRadians(startDeg + frac * (endDeg - startDeg));
            const float sx   = std::sin(a);
            const float cd   = -std::cos(a);
            const bool major = (i % 5 == 0);

            const float rOut = major ? rMajOut : rMinOut;
            g.setColour(Palette::inkLight.withAlpha(major ? 0.96f : 0.78f));
            g.drawLine(cx + sx * rIn,  cy + cd * rIn,
                       cx + sx * rOut, cy + cd * rOut,
                       major ? std::max(1.4f, H * 0.0040f) : std::max(0.95f, H * 0.0024f));

            if (major)
            {
                const int val = -10 + (i / 5);
                const juce::String txt = (val == 0) ? "0" : ("-" + juce::String(std::abs(val)));
                const float nx = cx + sx * rNum;
                const float ny = cy + cd * rNum;
                g.setColour(Palette::inkLight);
                g.drawText(txt,
                           juce::Rectangle<float>(nx - H * 0.055f, ny - H * 0.028f, H * 0.110f, H * 0.056f),
                           juce::Justification::centred, false);
            }
        }
    }

    // --- 10. DRY / WET Dots & Labels + Right Branding (LEVIA / DIGITAL) ---
    {
        const float cx = W * 0.891f;
        const float cy = H * 0.258f;
        const float dotR = H * 0.0068f;

        for (float deg : { -135.0f, 135.0f })
        {
            const float a  = juce::degreesToRadians(deg);
            const float dx = cx + std::sin(a) * (H * 0.072f);
            const float dy = cy - std::cos(a) * (H * 0.072f);
            g.setColour(Palette::inkDark);
            g.fillEllipse(dx - dotR, dy - dotR, dotR * 2.0f, dotR * 2.0f);
        }

        const juce::Font dwFont = LeviaLookAndFeel::makeHardwareFont(H * 0.032f, false);
        drawTrackedText(g, "DRY", W * 0.872f, H * 0.342f, dwFont, H * 0.001f, Palette::inkDark);
        drawTrackedText(g, "WET", W * 0.910f, H * 0.342f, dwFont, H * 0.001f, Palette::inkDark);

        // Right-side branding: LEVIA (embedded geometric Bold company wordmark) over DIGITAL COMPRESSOR (Regular product subtitle)
        const juce::Font companyFont = LeviaLookAndFeel::makeHardwareFont(H * 0.058f, true);
        const juce::Font productFont = LeviaLookAndFeel::makeHardwareFont(H * 0.0265f, false);
        drawTrackedText(g, "LEVIA",              W * 0.9235f, H * 0.515f, companyFont, H * 0.0065f, Palette::inkDark);
        drawTrackedText(g, "DIGITAL COMPRESSOR", W * 0.9235f, H * 0.566f, productFont, H * 0.0012f, Palette::inkDark.withAlpha(0.86f));
    }
}

void LeviaCompressorAudioProcessorEditor::paint(juce::Graphics& g)
{
    const float W     = static_cast<float>(getWidth());
    const float faceH = static_cast<float>(std::lround(static_cast<double>(getWidth()) / kReferenceAspect));
    const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.0f, 3.0f);

    if (!cachedFaceplate.isValid()
        || cachedFaceW != static_cast<int>(std::lround(W))
        || cachedFaceH != static_cast<int>(std::lround(faceH))
        || std::abs(cachedFaceScale - scale) > 0.01f)
    {
        rebuildFaceplateCache(W, faceH, scale);
    }

    // Draw cached HiDPI vintage cream faceplate
    g.drawImage(cachedFaceplate, juce::Rectangle<float>(0.0f, 0.0f, W, faceH),
                juce::RectanglePlacement::stretchToFit);

    // Floating value readout badge when hovering or dragging any front-panel knob
    if (readoutVisible && activeReadoutText.isNotEmpty())
    {
        const juce::Font f = LeviaUI::LeviaLookAndFeel::makeHardwareFont(std::max(10.0f, faceH * 0.034f), false);
        g.setFont(f);
        const float textW = juce::GlyphArrangement::getStringWidth(f, activeReadoutText) + 18.0f;
        const float pillH = std::max(18.0f, faceH * 0.062f);
        const juce::Rectangle<float> pill(W * 0.5f - textW * 0.5f, faceH * 0.035f, textW, pillH);

        g.setColour(juce::Colour(0xFF1A1918).withAlpha(0.92f));
        g.fillRoundedRectangle(pill, 4.0f);
        g.setColour(LeviaUI::Palette::crimsonHighlight);
        g.drawRoundedRectangle(pill, 4.0f, 1.0f);
        g.setColour(LeviaUI::Palette::inkLight);
        g.drawText(activeReadoutText, pill, juce::Justification::centred, false);
    }
}

void LeviaCompressorAudioProcessorEditor::resized()
{
    const float W     = static_cast<float>(getWidth());
    const float faceH = static_cast<float>(std::lround(static_cast<double>(getWidth()) / kReferenceAspect));

    // Helper placing a square component centered at normalized (nx, ny) with visual knob radius ratio 0.31
    auto placeKnob = [&](juce::Component& comp, float nx, float ny, float visualRadiusH)
    {
        const int sz = static_cast<int>(std::lround((visualRadiusH / 0.31f) * faceH));
        const int cx = static_cast<int>(std::lround(nx * W));
        const int cy = static_cast<int>(std::lround(ny * faceH));
        comp.setBounds(cx - sz / 2, cy - sz / 2, sz, sz);
    };

    // --- Exact Hardware Coordinates matching the Reference Image ---
    placeKnob(trimKnob,       0.108f,  0.254f, 0.045f);
    placeKnob(inputKnob,      0.2195f, 0.500f, 0.122f);
    placeKnob(modelKnob,      0.344f,  0.258f, 0.082f);
    placeKnob(recoveryKnob,   0.344f,  0.785f, 0.082f);
    placeKnob(autoGainSwitch, 0.654f,  0.258f, 0.062f);
    placeKnob(saturationKnob, 0.654f,  0.785f, 0.082f);
    placeKnob(outputKnob,     0.7795f, 0.500f, 0.122f);
    placeKnob(dryWetKnob,     0.891f,  0.258f, 0.052f);

    // Center Analog VU Meter (crimson ring radius = 0.305 * H -> generous 0.785 * H bounds for unclipped shadow)
    {
        const int vuSz = static_cast<int>(std::lround(faceH * 0.785f));
        const int cx   = static_cast<int>(std::lround(0.500f * W));
        const int cy   = static_cast<int>(std::lround(0.500f * faceH));
        vuMeter.setBounds(cx - vuSz / 2, cy - vuSz / 2, vuSz, vuSz);
    }

    // Power Push Button + adjacent Crimson LED
    {
        const int pH = static_cast<int>(std::lround(faceH * 0.132f));
        const int pW = static_cast<int>(std::lround(faceH * 0.215f));
        const int x  = static_cast<int>(std::lround(0.108f * W)) - pH / 2;
        const int cy = static_cast<int>(std::lround(0.800f * faceH));
        powerButton.setBounds(x, cy - pH / 2, pW, pH);
    }

    // Discreet bottom-center pull-tab for Calibration Bay & Presets
    {
        const int tabW = static_cast<int>(std::lround(W * 0.155f));
        const int tabH = std::max(14, static_cast<int>(std::lround(faceH * 0.056f)));
        drawerTab.setBounds(static_cast<int>(W * 0.5f) - tabW / 2,
                            static_cast<int>(faceH) - tabH - 3,
                            tabW, tabH);
    }

    // Extended Dark Studio Calibration Bay below faceplate
    if (extendedOpen)
    {
        const int bayY = static_cast<int>(std::lround(faceH));
        extendedPanel.setBounds(0, bayY, getWidth(), std::max(0, getHeight() - bayY));
    }
}
