#include "LevelMeterComponent.h"
#include <algorithm>
#include <cmath>

namespace LeviaUI
{
    bool LevelMeterComponent::updateLevels(float inDbL, float inDbR, float grDb,
                                           float outDbL, float outDbR, float dtSec) noexcept
    {
        const float fall = 32.0f * std::clamp(dtSec, 0.001f, 0.05f);
        const float peakFall = 10.0f * std::clamp(dtSec, 0.001f, 0.05f);

        bool changed = false;
        auto smoothLevel = [&](float& cur, float& pk, float target)
        {
            const float prevCur = cur;
            const float prevPk  = pk;
            const float t = std::clamp(target, -60.0f, 3.0f);
            cur = (t > cur) ? t : std::max(t, cur - fall);
            pk  = (t > pk)  ? t : std::max(cur, pk - peakFall);
            if (std::abs(cur - prevCur) > 0.05f || std::abs(pk - prevPk) > 0.05f)
                changed = true;
        };

        smoothLevel(curInL,  peakInL,  inDbL);
        smoothLevel(curInR,  peakInR,  inDbR);
        smoothLevel(curOutL, peakOutL, outDbL);
        smoothLevel(curOutR, peakOutR, outDbR);

        const float prevGr = curGr, prevPkGr = peakGr;
        const float g = std::clamp(grDb, 0.0f, 20.0f);
        curGr  = (g > curGr)  ? g : std::max(g, curGr - fall * 0.6f);
        peakGr = (g > peakGr) ? g : std::max(curGr, peakGr - peakFall * 0.4f);
        if (std::abs(curGr - prevGr) > 0.02f || std::abs(peakGr - prevPkGr) > 0.02f)
            changed = true;

        return changed;
    }

    void LevelMeterComponent::drawBar(juce::Graphics& g, juce::Rectangle<float> area,
                                      float dbVal, float peakVal, bool isGainReduction) const
    {
        // Recessed dark LED trough
        g.setColour(Palette::bayWell);
        g.fillRoundedRectangle(area, 2.0f);
        g.setColour(Palette::bayBorder.withAlpha(0.75f));
        g.drawRoundedRectangle(area, 2.0f, 0.8f);

        auto inner = area.reduced(1.5f);
        const int segments = 14;
        const float gap = 1.2f;
        const float segH = (inner.getHeight() - gap * static_cast<float>(segments - 1)) / static_cast<float>(segments);

        float norm = 0.0f;
        float peakNorm = 0.0f;
        if (isGainReduction)
        {
            norm     = std::clamp(dbVal / 16.0f, 0.0f, 1.0f);
            peakNorm = std::clamp(peakVal / 16.0f, 0.0f, 1.0f);
        }
        else
        {
            norm     = std::clamp((dbVal + 60.0f) / 60.0f, 0.0f, 1.0f);
            peakNorm = std::clamp((peakVal + 60.0f) / 60.0f, 0.0f, 1.0f);
        }

        for (int i = 0; i < segments; ++i)
        {
            const float frac = static_cast<float>(i + 1) / static_cast<float>(segments);
            const float y = isGainReduction
                ? (inner.getY() + static_cast<float>(i) * (segH + gap))
                : (inner.getBottom() - static_cast<float>(i + 1) * segH - static_cast<float>(i) * gap);

            const bool lit = (frac <= norm + 0.02f);
            const bool isPeak = (std::abs(frac - peakNorm) < (1.0f / static_cast<float>(segments))) && (peakNorm > 0.02f);

            juce::Colour col;
            if (isGainReduction)
                col = (frac > 0.65f) ? Palette::amberMid : Palette::crimsonHighlight;
            else if (frac > 0.90f)
                col = juce::Colour(0xFFE04238);
            else if (frac > 0.72f)
                col = Palette::amberMid;
            else
                col = juce::Colour(0xFF5FA868);

            g.setColour((lit || isPeak) ? col : col.withAlpha(0.12f));
            g.fillRoundedRectangle(inner.getX(), y, inner.getWidth(), std::max(1.5f, segH), 1.0f);
        }
    }

    void LevelMeterComponent::paint(juce::Graphics& g)
    {
        auto b = getLocalBounds().toFloat().reduced(2.0f);

        // Deeply recessed dark hardware meter well with crimson pinstripe accent
        juce::ColourGradient wellGrad(juce::Colour(0xFF0E0D0C), b.getX(), b.getY(),
                                      juce::Colour(0xFF1E1C19), b.getX(), b.getBottom(), false);
        g.setGradientFill(wellGrad);
        g.fillRoundedRectangle(b, 5.0f);

        juce::ColourGradient cavityTop(juce::Colours::black.withAlpha(0.80f), b.getX(), b.getY(),
                                       juce::Colours::transparentBlack, b.getX(), b.getY() + 14.0f, false);
        g.setGradientFill(cavityTop);
        g.fillRoundedRectangle(b.reduced(1.0f), 4.5f);

        g.setColour(Palette::crimsonDarkHi.withAlpha(0.82f));
        g.drawRoundedRectangle(b, 5.0f, 1.3f);

        // Restrained high-corner specular reflection on the meter frame bezel
        LeviaLookAndFeel::drawHighCornerReflection(g, b, 5.0f, 0.18f, true);

        auto inner = b.reduced(6.0f, 4.0f);
        const float lblH = 13.0f;
        auto lblRow = inner.removeFromBottom(lblH);
        inner.removeFromBottom(2.0f);

        const float groupGap = 8.0f;
        const float totalW   = inner.getWidth() - groupGap * 2.0f;
        const float inW      = totalW * 0.36f;
        const float grW      = totalW * 0.28f;
        const float outW     = totalW * 0.36f;

        auto inArea  = inner.removeFromLeft(inW);
        inner.removeFromLeft(groupGap);
        auto grArea  = inner.removeFromLeft(grW);
        inner.removeFromLeft(groupGap);
        auto outArea = inner.removeFromLeft(outW);

        // Stereo IN bars
        const float chGap = 2.5f;
        const float chW   = (inArea.getWidth() - chGap) * 0.5f;
        drawBar(g, inArea.withWidth(chW), curInL, peakInL, false);
        drawBar(g, inArea.withX(inArea.getX() + chW + chGap).withWidth(chW), curInR, peakInR, false);

        // GR bar (top-down)
        drawBar(g, grArea.reduced(grArea.getWidth() * 0.16f, 0.0f), curGr, peakGr, true);

        // Stereo OUT bars
        const float outChW = (outArea.getWidth() - chGap) * 0.5f;
        drawBar(g, outArea.withWidth(outChW), curOutL, peakOutL, false);
        drawBar(g, outArea.withX(outArea.getX() + outChW + chGap).withWidth(outChW), curOutR, peakOutR, false);

        // Bottom labels
        g.setFont(LeviaLookAndFeel::makeHardwareFont(9.5f, true));
        g.setColour(Palette::creamKnobMid);
        g.drawText("IN",  lblRow.withX(inArea.getX()).withWidth(inArea.getWidth()),   juce::Justification::centred, false);
        g.setColour(Palette::crimsonHighlight.brighter(0.25f));
        g.drawText("GR",  lblRow.withX(grArea.getX()).withWidth(grArea.getWidth()),   juce::Justification::centred, false);
        g.setColour(Palette::creamKnobMid);
        g.drawText("OUT", lblRow.withX(outArea.getX()).withWidth(outArea.getWidth()), juce::Justification::centred, false);
    }
} // namespace LeviaUI
