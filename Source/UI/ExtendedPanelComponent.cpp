#include "ExtendedPanelComponent.h"
#include <cmath>
#include <algorithm>

namespace LeviaUI
{
    ExtendedPanelComponent::ExtendedPanelComponent(LeviaCompressorAudioProcessor& proc)
        : processor(proc)
    {
        auto& apvts = processor.getAPVTS();
        auto& pm    = processor.getPresetManager();

        // --- Tag Filter & Preset Browser ---
        const auto tags = pm.getAllTags();
        for (int i = 0; i < tags.size(); ++i)
            tagCombo.addItem(tags[i], i + 1);
        tagCombo.setSelectedId(1, juce::dontSendNotification);
        tagCombo.onChange = [this]() { populatePresetsForSelectedTag(); };
        addAndMakeVisible(tagCombo);

        presetCombo.onChange = [this]()
        {
            if (suppressPresetCallback) return;
            const int sel = presetCombo.getSelectedItemIndex();
            if (sel >= 0 && sel < static_cast<int>(filteredPresetIndices.size()))
            {
                processor.getPresetManager().loadPreset(filteredPresetIndices[static_cast<size_t>(sel)]);
                updateMiniReadouts();
            }
        };
        addAndMakeVisible(presetCombo);

        prevPresetBtn.onClick = [this]()
        {
            if (filteredPresetIndices.empty()) return;
            int idx = presetCombo.getSelectedItemIndex();
            idx = (idx <= 0) ? static_cast<int>(filteredPresetIndices.size()) - 1 : idx - 1;
            presetCombo.setSelectedItemIndex(idx, juce::sendNotification);
        };
        nextPresetBtn.onClick = [this]()
        {
            if (filteredPresetIndices.empty()) return;
            int idx = presetCombo.getSelectedItemIndex();
            idx = (idx + 1) % static_cast<int>(filteredPresetIndices.size());
            presetCombo.setSelectedItemIndex(idx, juce::sendNotification);
        };
        addAndMakeVisible(prevPresetBtn);
        addAndMakeVisible(nextPresetBtn);

        // --- A/B Comparison & Undo/Redo ---
        slotABtn.setClickingTogglesState(false);
        slotBBtn.setClickingTogglesState(false);
        slotABtn.onClick = [this]()
        {
            processor.getPresetManager().selectSlot(0);
            updateABButtonStates();
            updateMiniReadouts();
        };
        slotBBtn.onClick = [this]()
        {
            processor.getPresetManager().selectSlot(1);
            updateABButtonStates();
            updateMiniReadouts();
        };
        copyABBtn.onClick = [this]()
        {
            processor.getPresetManager().copyActiveToOtherSlot();
        };
        undoBtn.onClick = [this]()
        {
            processor.getUndoManager().undo();
            updateMiniReadouts();
        };
        redoBtn.onClick = [this]()
        {
            processor.getUndoManager().redo();
            updateMiniReadouts();
        };

        addAndMakeVisible(slotABtn);
        addAndMakeVisible(slotBBtn);
        addAndMakeVisible(copyABBtn);
        addAndMakeVisible(undoBtn);
        addAndMakeVisible(redoBtn);

        // --- Mode Selectors & Toggles ---
        oversamplingCombo.addItem("OS: Off (1x)", 1);
        oversamplingCombo.addItem("OS: 2x",       2);
        oversamplingCombo.addItem("OS: 4x",       3);
        addAndMakeVisible(oversamplingCombo);
        osAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, LeviaParams::oversampling, oversamplingCombo);

        topologyCombo.addItem("Feedback",     1);
        topologyCombo.addItem("Feed-Forward", 2);
        addAndMakeVisible(topologyCombo);
        topoAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment>(
            apvts, LeviaParams::topology, topologyCombo);

        extScBtn.setClickingTogglesState(true);
        xfmrBtn.setClickingTogglesState(true);
        limiterBtn.setClickingTogglesState(true);
        addAndMakeVisible(extScBtn);
        addAndMakeVisible(xfmrBtn);
        addAndMakeVisible(limiterBtn);

        extScAttachment   = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, LeviaParams::extSidechain, extScBtn);
        xfmrAttachment    = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, LeviaParams::transformer,  xfmrBtn);
        limiterAttachment = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment>(apvts, LeviaParams::safetyLimiter, limiterBtn);

        // --- 7 Darker Hardware-Matched Vari-Mu Calibration Knobs ---
        initMiniKnob(threshCtrl,  LeviaParams::thresholdDb,  "THRESHOLD", " dB", 1);
        initMiniKnob(ratioCtrl,   LeviaParams::ratio,        "RATIO",     ":1",  1);
        initMiniKnob(attackCtrl,  LeviaParams::attackMs,     "ATTACK",    " ms", 1);
        initMiniKnob(releaseCtrl, LeviaParams::releaseMs,    "RELEASE",   " ms", 0);
        initMiniKnob(kneeCtrl,    LeviaParams::kneeDb,       "KNEE",      " dB", 1);
        initMiniKnob(scHpfCtrl,   LeviaParams::scHpfHz,      "SC HPF",    " Hz", 0);
        initMiniKnob(makeupCtrl,  LeviaParams::makeupGainDb, "MAKEUP",    " dB", 1);
        scHpfCtrl.slider.getProperties().set("OnCrimsonPlate", true);
        makeupCtrl.slider.getProperties().set("OnCrimsonPlate", true);

        // --- Stereo Meters & Auto-Gain Telemetry ---
        addAndMakeVisible(levelMeter);
        autoGainReadout.setJustificationType(juce::Justification::centred);
        autoGainReadout.setColour(juce::Label::textColourId, Palette::amberMid);
        autoGainReadout.setFont(LeviaLookAndFeel::makeHardwareFont(10.0f, true));
        autoGainReadout.setText("AUTO: 0.0 dB", juce::dontSendNotification);
        addAndMakeVisible(autoGainReadout);

        populatePresetsForSelectedTag();
        updateABButtonStates();
        updateMiniReadouts();
    }

    void ExtendedPanelComponent::initMiniKnob(MiniKnobControl& ctrl,
                                              const juce::String& paramId,
                                              const juce::String& title,
                                              const juce::String& suffix,
                                              int decimals)
    {
        ctrl.slider.setSliderStyle(juce::Slider::RotaryHorizontalVerticalDrag);
        ctrl.slider.setTextBoxStyle(juce::Slider::NoTextBox, false, 0, 0);
        ctrl.slider.setRotaryParameters(juce::degreesToRadians(-144.0f), juce::degreesToRadians(144.0f), true);
        ctrl.slider.getProperties().set(kKnobStyleProp, static_cast<int>(KnobStyle::CalibrationMini));
        ctrl.slider.setDoubleClickReturnValue(true,
            static_cast<double>(processor.getAPVTS().getParameter(paramId)->convertFrom0to1(
                processor.getAPVTS().getParameter(paramId)->getDefaultValue())));

        ctrl.slider.onValueChange = [&ctrl, suffix, decimals]()
        {
            const double v = ctrl.slider.getValue();
            if (suffix == " Hz" && v <= 20.5)
                ctrl.valueLabel.setText("OFF", juce::dontSendNotification);
            else
                ctrl.valueLabel.setText(juce::String(v, decimals) + suffix, juce::dontSendNotification);
        };

        ctrl.titleLabel.setText(title, juce::dontSendNotification);
        ctrl.titleLabel.setJustificationType(juce::Justification::centred);
        ctrl.titleLabel.setColour(juce::Label::textColourId, Palette::inkLight);
        ctrl.titleLabel.setFont(LeviaLookAndFeel::makeHardwareFont(10.5f, true));

        ctrl.valueLabel.setJustificationType(juce::Justification::centred);
        ctrl.valueLabel.setColour(juce::Label::textColourId, Palette::creamKnobMid);
        ctrl.valueLabel.setFont(LeviaLookAndFeel::makeHardwareFont(10.0f, true));

        addAndMakeVisible(ctrl.slider);
        addAndMakeVisible(ctrl.titleLabel);
        addAndMakeVisible(ctrl.valueLabel);

        ctrl.attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>(
            processor.getAPVTS(), paramId, ctrl.slider);

        ctrl.slider.onValueChange();
    }

    void ExtendedPanelComponent::populatePresetsForSelectedTag()
    {
        suppressPresetCallback = true;
        presetCombo.clear(juce::dontSendNotification);
        const juce::String tag = tagCombo.getText();
        filteredPresetIndices = processor.getPresetManager().getPresetIndicesForTag(tag);

        const auto& all = processor.getPresetManager().getFactoryPresets();
        int matchItem = 0;
        const int curIdx = processor.getPresetManager().getCurrentPresetIndex();

        for (int i = 0; i < static_cast<int>(filteredPresetIndices.size()); ++i)
        {
            const int pIdx = filteredPresetIndices[static_cast<size_t>(i)];
            presetCombo.addItem(all[static_cast<size_t>(pIdx)].name, i + 1);
            if (pIdx == curIdx)
                matchItem = i;
        }

        if (!filteredPresetIndices.empty())
            presetCombo.setSelectedItemIndex(matchItem, juce::dontSendNotification);
        suppressPresetCallback = false;
    }

    void ExtendedPanelComponent::refreshPresetControls()
    {
        populatePresetsForSelectedTag();
        updateABButtonStates();
        updateMiniReadouts();
    }

    void ExtendedPanelComponent::updateABButtonStates()
    {
        const int slot = processor.getPresetManager().getActiveSlot();
        slotABtn.setToggleState(slot == 0, juce::dontSendNotification);
        slotBBtn.setToggleState(slot == 1, juce::dontSendNotification);
        copyABBtn.setButtonText(slot == 0 ? "A>B" : "B>A");
    }

    void ExtendedPanelComponent::updateMiniReadouts()
    {
        if (threshCtrl.slider.onValueChange)  threshCtrl.slider.onValueChange();
        if (ratioCtrl.slider.onValueChange)   ratioCtrl.slider.onValueChange();
        if (attackCtrl.slider.onValueChange)  attackCtrl.slider.onValueChange();
        if (releaseCtrl.slider.onValueChange) releaseCtrl.slider.onValueChange();
        if (kneeCtrl.slider.onValueChange)    kneeCtrl.slider.onValueChange();
        if (scHpfCtrl.slider.onValueChange)   scHpfCtrl.slider.onValueChange();
        if (makeupCtrl.slider.onValueChange)  makeupCtrl.slider.onValueChange();
    }

    void ExtendedPanelComponent::tickMeters(float dtSec)
    {
        if (levelMeter.updateLevels(processor.getMeterInPeakL(),
                                    processor.getMeterInPeakR(),
                                    processor.getMeterGrDb(),
                                    processor.getMeterOutPeakL(),
                                    processor.getMeterOutPeakR(),
                                    dtSec))
        {
            levelMeter.repaint();
        }

        const float ag = processor.getMeterAutoGainDb();
        const int agTenths = static_cast<int>(std::lround(ag * 10.0f));
        if (agTenths != lastAutoGainTenths)
        {
            lastAutoGainTenths = agTenths;
            const juce::String sign = (agTenths >= 1) ? "+" : "";
            autoGainReadout.setText("AUTO: " + sign + juce::String(static_cast<float>(agTenths) * 0.1f, 1) + " dB",
                                    juce::dontSendNotification);
        }

        const bool canU = processor.getUndoManager().canUndo();
        const bool canR = processor.getUndoManager().canRedo();
        if (undoBtn.isEnabled() != canU) undoBtn.setEnabled(canU);
        if (redoBtn.isEnabled() != canR) redoBtn.setEnabled(canR);
    }

    void ExtendedPanelComponent::rebuildDarkFaceplateCache(int w, int h, float scale)
    {
        if (w <= 4 || h <= 4)
            return;

        const int imgW = std::max(1, static_cast<int>(std::ceil(static_cast<float>(w) * scale)));
        const int imgH = std::max(1, static_cast<int>(std::ceil(static_cast<float>(h) * scale)));

        cachedBg    = juce::Image(juce::Image::ARGB, imgW, imgH, true);
        cachedW     = w;
        cachedH     = h;
        cachedScale = scale;

        juce::Graphics g(cachedBg);
        g.addTransform(juce::AffineTransform::scale(scale));

        const float W = static_cast<float>(w);
        const float H = static_cast<float>(h);

        // --- 1. Dark Vintage Brushed Anodized Faceplate with Overhead Ceiling-Light Gradient ---
        {
            juce::ColourGradient baseGrad(juce::Colour(0xFF545049), W * 0.5f, 0.0f,
                                          juce::Colour(0xFF282622), W * 0.5f, H, false);
            baseGrad.addColour(0.45, Palette::bayBgMid);
            g.setGradientFill(baseGrad);
            g.fillRect(0.0f, 0.0f, W, H);

            // Soft overhead ceiling down-light pool sweeping from top-center downward
            juce::ColourGradient ceilingLight(juce::Colour(0xFFFFFBF2).withAlpha(0.13f), W * 0.50f, -H * 0.25f,
                                              juce::Colours::transparentWhite,           W * 0.50f,  H * 0.92f, true);
            ceilingLight.addColour(0.48, juce::Colour(0xFFFFFBF2).withAlpha(0.055f));
            g.setGradientFill(ceilingLight);
            g.fillRect(0.0f, 0.0f, W, H);

            // Matching side edge & lower-corner depth vignettes
            juce::ColourGradient leftEdge(juce::Colours::black.withAlpha(0.32f), 0.0f, H * 0.5f,
                                          juce::Colours::transparentBlack,       W * 0.055f, H * 0.5f, false);
            g.setGradientFill(leftEdge);
            g.fillRect(0.0f, 0.0f, W * 0.07f, H);

            juce::ColourGradient rightEdge(juce::Colours::transparentBlack,       W * 0.945f, H * 0.5f,
                                           juce::Colours::black.withAlpha(0.34f), W, H * 0.5f, false);
            g.setGradientFill(rightEdge);
            g.fillRect(W * 0.93f, 0.0f, W * 0.07f, H);

            // Subtle lower-edge falloff away from overhead ceiling fixture
            juce::ColourGradient bottomShade(juce::Colours::transparentBlack,       W * 0.5f, H * 0.62f,
                                             juce::Colours::black.withAlpha(0.22f), W * 0.5f, H, false);
            g.setGradientFill(bottomShade);
            g.fillRect(0.0f, H * 0.60f, W, H * 0.40f);

            // Matching horizontal brushed anodized micro-grain
            for (float y = 1.0f; y < H; y += 2.0f)
            {
                const uint32_t hash = static_cast<uint32_t>(y * 2654435761.0f);
                const float a = 0.012f + 0.016f * static_cast<float>((hash >> 16) & 0xFF) / 255.0f;
                g.setColour(((hash & 1u) == 0 ? juce::Colours::white : juce::Colours::black).withAlpha(a));
                g.drawHorizontalLine(static_cast<int>(y), 0.0f, W);
            }

            // Recessed rack seam shadow beneath main cream faceplate + signature dark crimson divider line
            juce::ColourGradient seamShadow(juce::Colours::black.withAlpha(0.58f), 0.0f, 0.0f,
                                            juce::Colours::transparentBlack,       0.0f, 9.0f, false);
            g.setGradientFill(seamShadow);
            g.fillRect(0.0f, 0.0f, W, 9.0f);

            g.setColour(Palette::crimsonDarkHi);
            g.fillRect(0.0f, 0.0f, W, 2.0f);

            // Hardware side & bottom specular bevels matching main faceplate
            g.setColour(juce::Colours::white.withAlpha(0.14f));
            g.fillRect(0.0f, 2.0f, 1.2f, H - 2.0f);
            g.setColour(juce::Colours::black.withAlpha(0.55f));
            g.fillRect(W - 1.5f, 0.0f, 1.5f, H);
            g.fillRect(0.0f, H - 2.0f, W, 2.0f);
        }

        // --- 2. Symmetrical 4-Corner Hardware Hex Socket Screws matching the Main Faceplate ---
        {
            const float faceEquivH = W / (1344.0f / 468.0f); // keeps screws proportional to main panel
            const float scrR = faceEquivH * 0.022f;
            const float topY = std::max(16.0f, H * 0.125f);
            const float botY = std::min(H - 16.0f, H * 0.895f);
            LeviaLookAndFeel::drawHexSocketScrew(g, W * 0.0184f, topY, scrR);
            LeviaLookAndFeel::drawHexSocketScrew(g, W * 0.9810f, topY, scrR);
            LeviaLookAndFeel::drawHexSocketScrew(g, W * 0.0184f, botY, scrR);
            LeviaLookAndFeel::drawHexSocketScrew(g, W * 0.9810f, botY, scrR);
        }

        // --- 3. Matching Dark Crimson Hardware Panels (Echoing Main Panel's Crimson Outline + Solid Crimson Plate) ---
        if (!dynamicsFrameBounds.isEmpty())
        {
            // Chamfered-bottom dark crimson outline frame around Dynamics controls (mirrors INPUT CONTROL shield!)
            const float xL = dynamicsFrameBounds.getX();
            const float xR = dynamicsFrameBounds.getRight();
            const float yT = dynamicsFrameBounds.getY();
            const float yB = dynamicsFrameBounds.getBottom();
            const float cham = 10.0f;

            juce::Path rawFrame;
            rawFrame.startNewSubPath(xL, yT);
            rawFrame.lineTo(xR, yT);
            rawFrame.lineTo(xR, yB - cham);
            rawFrame.lineTo(xR - cham, yB);
            rawFrame.lineTo(xL + cham, yB);
            rawFrame.lineTo(xL, yB - cham);
            rawFrame.closeSubPath();

            const juce::Path framePath = rawFrame.createPathWithRoundedCorners(6.0f);

            // Subtle recessed dark interior fill inside outline
            g.setColour(juce::Colours::black.withAlpha(0.14f));
            g.fillPath(framePath);

            // Signature crimson outline stroke (slightly darkened to harmonize with smoked faceplate)
            g.setColour(Palette::crimsonDarkHi);
            g.strokePath(framePath, juce::PathStrokeType(1.8f));
        }

        if (!tonePlateBounds.isEmpty())
        {
            // Solid darkened vintage crimson beveled rounded plate behind SC HPF & MAKEUP (mirrors OUTPUT ATTENUATOR plate!)
            const float cr = 7.0f;
            g.setColour(juce::Colours::black.withAlpha(0.28f));
            g.fillRoundedRectangle(tonePlateBounds.translated(2.0f, 3.0f), cr);

            juce::ColourGradient plateGrad(Palette::crimsonDarkHi.interpolatedWith(Palette::crimsonDarkPanel, 0.55f),
                                           tonePlateBounds.getX(), tonePlateBounds.getY(),
                                           Palette::crimsonDarkLo.interpolatedWith(Palette::crimsonDarkPanel, 0.45f),
                                           tonePlateBounds.getRight(), tonePlateBounds.getBottom(), false);
            g.setGradientFill(plateGrad);
            g.fillRoundedRectangle(tonePlateBounds, cr);

            juce::ColourGradient plateRim(juce::Colours::white.withAlpha(0.18f), tonePlateBounds.getX(), tonePlateBounds.getY(),
                                          juce::Colours::black.withAlpha(0.45f), tonePlateBounds.getRight(), tonePlateBounds.getBottom(), false);
            g.setGradientFill(plateRim);
            g.drawRoundedRectangle(tonePlateBounds.reduced(0.6f), cr, 1.1f);
        }

        // --- 4. Crisp Radial Hardware Scale Tick Marks around all 7 Dark Calibration Knobs ---
        const MiniKnobControl* knobs[] = {
            &threshCtrl, &ratioCtrl, &attackCtrl, &releaseCtrl, &kneeCtrl, &scHpfCtrl, &makeupCtrl
        };

        for (int k = 0; k < 7; ++k)
        {
            const auto sb = knobs[k]->slider.getBounds().toFloat();
            if (sb.isEmpty()) continue;

            const float cx   = sb.getCentreX();
            const float cy   = sb.getCentreY();
            const float kRad = std::min(sb.getWidth(), sb.getHeight()) * 0.31f;

            const float rIn     = kRad * 1.13f;
            const float rMinOut = kRad * 1.24f;
            const float rMajOut = kRad * 1.33f;

            const bool onCrimson = (k >= 5);
            const juce::Colour tickCol = onCrimson ? Palette::inkLight : Palette::creamKnobLight;

            constexpr int kTotalTicks = 20; // 11 major/medium ticks + minor subdivisions
            for (int i = 0; i <= kTotalTicks; ++i)
            {
                const float frac = static_cast<float>(i) / static_cast<float>(kTotalTicks);
                const float a    = juce::degreesToRadians(-144.0f + frac * 288.0f);
                const float sx   = std::sin(a);
                const float cd   = -std::cos(a);
                const bool major = (i % 2 == 0);

                const float rOut = major ? rMajOut : rMinOut;
                g.setColour(tickCol.withAlpha(major ? 0.88f : 0.45f));
                g.drawLine(cx + sx * rIn,  cy + cd * rIn,
                           cx + sx * rOut, cy + cd * rOut,
                           major ? 1.35f : 0.90f);
            }
        }
    }

    void ExtendedPanelComponent::paint(juce::Graphics& g)
    {
        const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.0f, 3.0f);
        if (!cachedBg.isValid() || cachedW != getWidth() || cachedH != getHeight() || std::abs(cachedScale - scale) > 0.01f)
            rebuildDarkFaceplateCache(getWidth(), getHeight(), scale);

        g.drawImage(cachedBg, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);
    }

    void ExtendedPanelComponent::resized()
    {
        const int sideMargin = std::max(34, static_cast<int>(static_cast<float>(getWidth()) * 0.036f));
        auto b = getLocalBounds().reduced(sideMargin, 9);

        const int topBarH = std::clamp(static_cast<int>(static_cast<float>(getHeight()) * 0.19f), 22, 32);
        auto topBar = b.removeFromTop(topBarH);
        b.removeFromTop(8);

        const int gap = 5;

        // --- Row 1 Layout: Presets, Tag Filter, A/B, Undo/Redo, DSP Modes ---
        const int w = topBar.getWidth();
        tagCombo.setBounds(topBar.removeFromLeft(std::max(62, w * 8 / 100)));
        topBar.removeFromLeft(gap);

        prevPresetBtn.setBounds(topBar.removeFromLeft(22));
        topBar.removeFromLeft(2);
        presetCombo.setBounds(topBar.removeFromLeft(std::max(105, w * 15 / 100)));
        topBar.removeFromLeft(2);
        nextPresetBtn.setBounds(topBar.removeFromLeft(22));
        topBar.removeFromLeft(gap * 2);

        slotABtn.setBounds(topBar.removeFromLeft(28));
        topBar.removeFromLeft(2);
        slotBBtn.setBounds(topBar.removeFromLeft(28));
        topBar.removeFromLeft(2);
        copyABBtn.setBounds(topBar.removeFromLeft(44));
        topBar.removeFromLeft(gap * 2);

        undoBtn.setBounds(topBar.removeFromLeft(52));
        topBar.removeFromLeft(2);
        redoBtn.setBounds(topBar.removeFromLeft(52));
        topBar.removeFromLeft(gap * 2);

        const int toggleW = std::max(50, w * 6 / 100);
        limiterBtn.setBounds(topBar.removeFromRight(toggleW));
        topBar.removeFromRight(gap);
        xfmrBtn.setBounds(topBar.removeFromRight(toggleW));
        topBar.removeFromRight(gap);
        extScBtn.setBounds(topBar.removeFromRight(toggleW + 10));
        topBar.removeFromRight(gap * 2);

        const int comboW = std::max(84, w * 11 / 100);
        topologyCombo.setBounds(topBar.removeFromRight(comboW + 6));
        topBar.removeFromRight(gap);
        oversamplingCombo.setBounds(topBar.removeFromRight(comboW));

        // --- Row 2 Layout: [5 Dynamics Knobs in Crimson Outline Frame] [2 Tone/Level Knobs on Solid Dark Crimson Plate] [Stereo LED Meters] ---
        const int meterW = std::max(106, b.getWidth() * 15 / 100);
        auto meterCol = b.removeFromRight(meterW);
        b.removeFromRight(10);

        autoGainReadout.setBounds(meterCol.removeFromBottom(15));
        meterCol.removeFromBottom(2);
        levelMeter.setBounds(meterCol);

        const int groupGap = 10;
        const int totalKnobAreaW = b.getWidth() - groupGap;
        const int dynW  = totalKnobAreaW * 5 / 7;
        const int toneW = totalKnobAreaW - dynW;

        auto dynArea  = b.removeFromLeft(dynW);
        b.removeFromLeft(groupGap);
        auto toneArea = b.removeFromLeft(toneW);

        dynamicsFrameBounds = dynArea.toFloat();
        tonePlateBounds     = toneArea.toFloat();

        auto layoutKnobGroup = [](juce::Rectangle<int> area, MiniKnobControl** list, int count)
        {
            auto inner = area.reduced(6, 4);
            const int cellW = inner.getWidth() / count;
            for (int i = 0; i < count; ++i)
            {
                auto cell = inner.removeFromLeft(cellW);
                list[i]->titleLabel.setBounds(cell.removeFromTop(15));
                list[i]->valueLabel.setBounds(cell.removeFromBottom(15));
                // Generous square bounds leaving full unclipped room for 3-layer shadows + radial ticks & clean label clearance
                const int sz = std::min(cell.getWidth() + 8, cell.getHeight() + 2);
                list[i]->slider.setBounds(cell.withSizeKeepingCentre(sz, sz));
            }
        };

        MiniKnobControl* dynKnobs[5]  = { &threshCtrl, &ratioCtrl, &attackCtrl, &releaseCtrl, &kneeCtrl };
        MiniKnobControl* toneKnobs[2] = { &scHpfCtrl, &makeupCtrl };

        layoutKnobGroup(dynArea,  dynKnobs,  5);
        layoutKnobGroup(toneArea, toneKnobs, 2);

        // Invalidate cached dark brushed faceplate so radial ticks re-align cleanly to new knob centers
        cachedBg = {};
    }
} // namespace LeviaUI
