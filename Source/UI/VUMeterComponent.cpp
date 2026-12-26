#include "VUMeterComponent.h"
#include <cmath>
#include <algorithm>

namespace LeviaUI
{
    VUMeterComponent::VUMeterComponent()
    {
        setInterceptsMouseClicks(false, false);
    }

    void VUMeterComponent::snapNeedleToGrDb(float grDb) noexcept
    {
        targetGrDb = std::clamp(grDb, 0.0f, 20.0f);
        needleGrDb = targetGrDb;
        needleVel  = 0.0f;
        lampGlow   = powerOn ? 1.0f : 0.0f;
    }

    bool VUMeterComponent::tickBallistics(float dtSec) noexcept
    {
        const float dt = std::clamp(dtSec, 0.001f, 0.05f);
        const float prevNeedle = needleGrDb;
        const float prevGlow   = lampGlow;

        // Authentic VU mechanical movement: 2nd-order damped oscillator
        // Slightly faster attack response than release, subtle organic inertia
        const bool rising  = (targetGrDb > needleGrDb);
        const float omega  = rising ? 24.0f : 16.5f;
        const float zeta   = rising ? 0.78f : 0.86f;

        const float acc = omega * omega * (targetGrDb - needleGrDb)
                        - 2.0f * zeta * omega * needleVel;
        needleVel  += acc * dt;
        needleGrDb += needleVel * dt;

        if (needleGrDb < 0.0f)
        {
            needleGrDb = 0.0f;
            needleVel  = std::max(0.0f, needleVel * -0.15f);
        }
        else if (needleGrDb > 18.0f)
        {
            needleGrDb = 18.0f;
            needleVel  = std::min(0.0f, needleVel * -0.15f);
        }

        // Smooth filament warm-up / cool-down when Power toggles
        const float targetLamp = powerOn ? 1.0f : 0.0f;
        lampGlow += (targetLamp - lampGlow) * std::min(1.0f, dt * 8.0f);

        if (std::abs(targetGrDb - needleGrDb) < 0.0015f && std::abs(needleVel) < 0.005f)
        {
            needleGrDb = targetGrDb;
            needleVel  = 0.0f;
        }
        if (std::abs(targetLamp - lampGlow) < 0.002f)
            lampGlow = targetLamp;

        return (std::abs(needleGrDb - prevNeedle) > 0.0005f)
            || (std::abs(lampGlow - prevGlow) > 0.001f)
            || (cachedPower != powerOn);
    }

    float VUMeterComponent::grDbToAngleRad(float grDb) const noexcept
    {
        // Piecewise non-linear analog scale matching the printed reference marks:
        //   0 dB -> +48.5 deg (right resting position)
        //   1 dB -> +34.5 deg
        //   3 dB -> +15.0 deg
        //   6 dB -> -13.5 deg
        //  10 dB -> -44.0 deg
        //  15 dB -> -50.5 deg (far-left end stop)
        struct Point { float db; float deg; };
        static constexpr Point kScale[] = {
            {  0.0f,  48.5f },
            {  1.0f,  34.5f },
            {  3.0f,  15.0f },
            {  6.0f, -13.5f },
            { 10.0f, -44.0f },
            { 15.0f, -50.5f }
        };

        const float g = std::clamp(grDb, 0.0f, 15.0f);
        float deg = kScale[0].deg;
        for (int i = 0; i < 5; ++i)
        {
            if (g <= kScale[i + 1].db)
            {
                const float t = (g - kScale[i].db) / (kScale[i + 1].db - kScale[i].db);
                deg = kScale[i].deg + t * (kScale[i + 1].deg - kScale[i].deg);
                break;
            }
        }
        return juce::degreesToRadians(deg);
    }

    juce::Path VUMeterComponent::buildBakeliteHousingPath(float cx, float cy, float R) const
    {
        // Vintage British Ernst Turner / Sifam fan-shield silhouette matching reference photo proportions
        const float topY   = cy - R * 0.800f;
        const float shX    = R * 0.805f;
        const float shY    = cy - R * 0.375f;
        const float midX   = R * 0.748f;
        const float midY   = cy + R * 0.165f;
        const float botY   = cy + R * 0.820f;

        juce::Path p;
        p.startNewSubPath(cx - shX, shY);
        p.cubicTo(cx - shX * 0.68f, topY - R * 0.02f,
                  cx + shX * 0.68f, topY - R * 0.02f,
                  cx + shX, shY);
        p.cubicTo(cx + shX * 1.01f, cy - R * 0.09f,
                  cx + midX * 1.02f, midY,
                  cx + R * 0.61f, cy + R * 0.43f);
        p.cubicTo(cx + R * 0.44f, botY + R * 0.01f,
                  cx - R * 0.44f, botY + R * 0.01f,
                  cx - R * 0.61f, cy + R * 0.43f);
        p.cubicTo(cx - midX * 1.02f, midY,
                  cx - shX * 1.01f, cy - R * 0.09f,
                  cx - shX, shY);
        p.closeSubPath();
        return p;
    }

    juce::Path VUMeterComponent::buildMeterWindowPath(float cx, float cy, float R) const
    {
        // Recessed glass fan window nestled cleanly inside Bakelite housing
        const float topY   = cy - R * 0.715f;
        const float shX    = R * 0.715f;
        const float shY    = cy - R * 0.340f;
        const float botX   = R * 0.595f;
        const float botY   = cy + R * 0.190f;

        juce::Path p;
        p.startNewSubPath(cx - shX, shY);
        p.cubicTo(cx - shX * 0.65f, topY - R * 0.018f,
                  cx + shX * 0.65f, topY - R * 0.018f,
                  cx + shX, shY);
        p.cubicTo(cx + shX * 1.00f, cy - R * 0.06f,
                  cx + botX * 1.07f, botY - R * 0.02f,
                  cx + botX * 0.89f, botY);
        p.quadraticTo(cx, botY + R * 0.024f,
                      cx - botX * 0.89f, botY);
        p.cubicTo(cx - botX * 1.07f, botY - R * 0.02f,
                  cx - shX * 1.00f, cy - R * 0.06f,
                  cx - shX, shY);
        p.closeSubPath();
        return p;
    }

    void VUMeterComponent::resized()
    {
        cachedStaticLayer = {};
    }

    void VUMeterComponent::rebuildStaticCache(float scale)
    {
        const int w = getWidth();
        const int h = getHeight();
        if (w <= 4 || h <= 4)
            return;

        const int imgW = std::max(1, static_cast<int>(std::ceil(static_cast<float>(w) * scale)));
        const int imgH = std::max(1, static_cast<int>(std::ceil(static_cast<float>(h) * scale)));
        cachedStaticLayer = juce::Image(juce::Image::ARGB, imgW, imgH, true, juce::SoftwareImageType());
        cachedScale = scale;
        cachedPower = powerOn;

        juce::Graphics g(cachedStaticLayer);
        g.addTransform(juce::AffineTransform::scale(scale));

        const float cx = static_cast<float>(w) * 0.5f;
        const float cy = static_cast<float>(h) * 0.5f;
        // Main crimson ring radius preserves exact 0.306*faceH diameter while giving full margin for deep cast shadow
        const float R  = std::min(static_cast<float>(w), static_cast<float>(h)) * 0.362f;

        // --- 1. Outer Crimson Pinstripe Ring ---
        const float pinR = R * 1.055f;
        g.setColour(Palette::crimsonBase.darker(0.10f));
        g.drawEllipse(cx - pinR, cy - pinR, pinR * 2.0f, pinR * 2.0f, std::max(1.5f, R * 0.020f));

        // --- 2. Deep Sculptural Cast Shadow Beneath Bold Crimson Meter Ring ---
        LeviaLookAndFeel::drawSoftCircularShadow(g, cx, cy, R * 1.005f, 1.0f, 1.18f, 1.36f);

        // --- 3. Bold Moody Low-Key Crimson Circular Bezel Ring ---
        juce::ColourGradient ringGrad(juce::Colour(0xFF7D2A28), cx, cy - R * 0.88f,
                                      juce::Colour(0xFF280807), cx, cy + R * 1.02f, true);
        ringGrad.addColour(0.46, juce::Colour(0xFF5D1D1B));
        ringGrad.addColour(0.84, juce::Colour(0xFF360E0D));
        g.setGradientFill(ringGrad);
        g.fillEllipse(cx - R, cy - R, R * 2.0f, R * 2.0f);

        // Realistic warm tungsten bounce emitted from the dB meter window onto the dark crimson ring
        if (powerOn)
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path ringClip;
            ringClip.addEllipse(cx - R, cy - R, R * 2.0f, R * 2.0f);
            g.reduceClipRegion(ringClip);

            const float emitX = cx;
            const float emitY = cy - R * 0.14f;
            juce::ColourGradient ringWarm(juce::Colour(0xFFFFCF7A).withAlpha(0.18f), emitX, emitY,
                                          juce::Colour(0xFFFFB84D).withAlpha(0.0f),  emitX, emitY - R * 1.05f, true);
            ringWarm.addColour(0.55, juce::Colour(0xFFFFBF5E).withAlpha(0.08f));
            g.setGradientFill(ringWarm);
            g.fillEllipse(cx - R, cy - R, R * 2.0f, R * 2.0f);
        }

        // Subtle rim bevel around crimson ring
        juce::ColourGradient ringRim(juce::Colours::white.withAlpha(0.15f), cx, cy - R,
                                     juce::Colours::black.withAlpha(0.68f), cx, cy + R, false);
        g.setGradientFill(ringRim);
        g.drawEllipse(cx - R + 0.8f, cy - R + 0.8f, (R - 0.8f) * 2.0f, (R - 0.8f) * 2.0f, 1.2f);

        // Restrained high-rim studio light reflection arc along upper-left & top crest of the crimson ring
        {
            juce::Path ringGlint;
            const float gR = R - 1.0f;
            ringGlint.addCentredArc(cx, cy, gR, gR, 0.0f,
                                    juce::degreesToRadians(-52.0f), juce::degreesToRadians(18.0f), true);
            juce::ColourGradient gGrad(juce::Colour(0xFFFFF8EE).withAlpha(0.30f), cx - gR * 0.25f, cy - gR * 0.94f,
                                       juce::Colours::transparentWhite, cx + gR * 0.52f, cy - gR * 0.35f, true);
            g.setGradientFill(gGrad);
            g.strokePath(ringGlint, juce::PathStrokeType(std::max(1.1f, R * 0.014f),
                                                         juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));
        }

        // --- 4. Fan-Shaped Black Bakelite Meter Housing + Deep Cast Shadow onto Crimson Ring ---
        const juce::Path housingPath = buildBakeliteHousingPath(cx, cy, R);

        // Deep heavy 3-layer Gaussian cast shadow under Bakelite housing
        LeviaLookAndFeel::drawSoftPathShadow(g, housingPath, 1.0f, std::max(4.5f, R * 0.072f),
                                             R * 0.018f, R * 0.068f);

        // Deep matte black Bakelite body (low-key moody shading, darker base)
        juce::ColourGradient bodyGrad(juce::Colour(0xFF33312E), cx, cy - R * 0.78f,
                                      juce::Colour(0xFF0A0A09), cx, cy + R * 0.90f, true);
        bodyGrad.addColour(0.52, juce::Colour(0xFF1A1918));
        g.setGradientFill(bodyGrad);
        g.fillPath(housingPath);

        // Tactile Bakelite beveled rim highlight
        juce::ColourGradient housingRim(juce::Colours::white.withAlpha(0.16f), cx, cy - R * 0.80f,
                                        juce::Colours::black.withAlpha(0.78f), cx, cy + R * 0.82f, false);
        g.setGradientFill(housingRim);
        g.strokePath(housingPath, juce::PathStrokeType(std::max(1.2f, R * 0.015f)));

        // Restrained satin light reflections catching the upper-left and upper-right high shoulders of the Bakelite casing
        {
            juce::Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(housingPath);

            juce::ColourGradient shL(juce::Colour(0xFFFFFBF2).withAlpha(0.18f), cx - R * 0.62f, cy - R * 0.56f,
                                     juce::Colours::transparentWhite, cx - R * 0.14f, cy - R * 0.25f, true);
            g.setGradientFill(shL);
            g.strokePath(housingPath, juce::PathStrokeType(std::max(1.8f, R * 0.022f)));

            juce::ColourGradient shR(juce::Colour(0xFFFFFBF2).withAlpha(0.12f), cx + R * 0.62f, cy - R * 0.56f,
                                     juce::Colours::transparentWhite, cx + R * 0.14f, cy - R * 0.25f, true);
            g.setGradientFill(shR);
            g.strokePath(housingPath, juce::PathStrokeType(std::max(1.6f, R * 0.018f)));
        }

        // Subtle curved step dividing upper window bezel from lower solid Bakelite chin
        {
            juce::Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(housingPath);
            juce::Path chinSep;
            chinSep.startNewSubPath(cx - R * 0.62f, cy + R * 0.24f);
            chinSep.quadraticTo(cx, cy + R * 0.29f, cx + R * 0.62f, cy + R * 0.24f);
            g.setColour(juce::Colours::white.withAlpha(0.08f));
            g.strokePath(chinSep, juce::PathStrokeType(1.2f));
        }

        // --- 5. Two Lower Socket-Head Mounting Screws on Crimson Ring (7:30 & 4:30) ---
        const float screwR = R * 0.068f;
        LeviaLookAndFeel::drawHexSocketScrew(g, cx - R * 0.595f, cy + R * 0.655f, screwR);
        LeviaLookAndFeel::drawHexSocketScrew(g, cx + R * 0.595f, cy + R * 0.655f, screwR);

        // --- 6. Lower Center Recessed Zero-Adjust Slotted Black Screw ---
        {
            const float zx = cx;
            const float zy = cy + R * 0.530f;
            const float zr = R * 0.072f;

            // Counterbore shadow
            g.setColour(juce::Colour(0xFF0A0A09));
            g.fillEllipse(zx - zr * 1.15f, zy - zr * 1.15f, zr * 2.3f, zr * 2.3f);

            juce::ColourGradient zGrad(juce::Colour(0xFF474643), zx - zr, zy - zr,
                                       juce::Colour(0xFF1D1D1C), zx + zr, zy + zr, false);
            g.setGradientFill(zGrad);
            g.fillEllipse(zx - zr, zy - zr, zr * 2.0f, zr * 2.0f);

            // Diagonal screwdriver slot
            const float sl = zr * 0.78f;
            g.setColour(juce::Colour(0xFF0E0E0D));
            g.drawLine(zx - sl * 0.70f, zy + sl * 0.70f, zx + sl * 0.70f, zy - sl * 0.70f, std::max(1.5f, zr * 0.28f));
            g.setColour(juce::Colours::white.withAlpha(0.14f));
            g.drawLine(zx - sl * 0.65f + 0.8f, zy + sl * 0.65f + 0.8f,
                       zx + sl * 0.65f + 0.8f, zy - sl * 0.65f + 0.8f, 0.8f);
        }

        // --- 7. Recessed Glass Meter Window & Vintage Backlit Dial ---
        const juce::Path winPath = buildMeterWindowPath(cx, cy, R);

        // Outer beveled window sill rim
        juce::ColourGradient sillGrad(juce::Colour(0xFF0C0C0B), cx - R * 0.5f, cy - R * 0.6f,
                                      juce::Colour(0xFF565552), cx + R * 0.5f, cy + R * 0.3f, false);
        g.setGradientFill(sillGrad);
        g.strokePath(winPath, juce::PathStrokeType(std::max(2.6f, R * 0.032f)));

        {
            juce::Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(winPath);

            // Warm aged vintage parchment face (slightly moodier so meter feels deeply recessed, never floodlit)
            juce::ColourGradient faceGrad(juce::Colour(0xFFC5B997), cx, cy - R * 0.62f,
                                          juce::Colour(0xFFE3D5AC), cx, cy + R * 0.18f, false);
            g.setGradientFill(faceGrad);
            g.fillPath(winPath);

            // Incandescent filament warm amber backlight radiating organically up from bottom center
            if (powerOn)
            {
                juce::ColourGradient glow(juce::Colour(0xFFFFF1C2).withAlpha(0.80f), cx, cy + R * 0.17f,
                                          juce::Colour(0xFFE09E42).withAlpha(0.0f),  cx, cy - R * 0.56f, true);
                glow.addColour(0.36, juce::Colour(0xFFF6C96E).withAlpha(0.50f));
                glow.addColour(0.68, juce::Colour(0xFFE6A84C).withAlpha(0.18f));
                g.setGradientFill(glow);
                g.fillPath(winPath);
            }
            else
            {
                // Dimmed cool-parchment shade when unit is bypassed/off
                g.setColour(juce::Colour(0xFF332E24).withAlpha(0.42f));
                g.fillPath(winPath);
            }

            // Deep dark recessed inner bezel cavity shadow around upper arch & sides
            for (int k = 9; k >= 1; --k)
            {
                const float strokeW = R * 0.020f * static_cast<float>(k);
                const float alpha   = 0.068f * (10.0f - static_cast<float>(k)) * 0.42f;
                juce::Path shadowPath = winPath;
                shadowPath.applyTransform(juce::AffineTransform::translation(R * 0.014f, R * 0.024f));
                g.setColour(juce::Colour(0xFF14110B).withAlpha(alpha));
                g.strokePath(shadowPath, juce::PathStrokeType(strokeW));
            }

            // Deep dramatic top inner shadow cast by overhanging Bakelite brow
            juce::ColourGradient browShadow(juce::Colour(0xFF110E09).withAlpha(0.76f), cx, cy - R * 0.65f,
                                            juce::Colour(0xFF110E09).withAlpha(0.0f),  cx, cy - R * 0.24f, false);
            g.setGradientFill(browShadow);
            g.fillPath(winPath);

            // --- Authentic Curved Scale Arc & Markings (0, 1, 3, 6, 10) ---
            const float pivX  = cx;
            const float pivY  = cy + R * 0.34f;
            const float arcR  = R * 0.815f;
            const float aZero = grDbToAngleRad(0.0f);
            const float aTen  = grDbToAngleRad(10.0f);

            juce::Path scaleArc;
            scaleArc.addCentredArc(pivX, pivY, arcR, arcR, 0.0f, aTen, aZero, true);
            g.setColour(Palette::inkDark.withAlpha(0.86f));
            g.strokePath(scaleArc, juce::PathStrokeType(std::max(1.0f, R * 0.011f)));

            // Bold zero calibration rectangular bar sitting right above the 0 dB tick
            {
                const float a0Start = grDbToAngleRad(0.32f);
                const float a0End   = grDbToAngleRad(0.0f);
                juce::Path zeroBlock;
                zeroBlock.addCentredArc(pivX, pivY, arcR + R * 0.025f, arcR + R * 0.025f, 0.0f, a0Start, a0End, true);
                g.setColour(Palette::inkDark.withAlpha(0.90f));
                g.strokePath(zeroBlock, juce::PathStrokeType(std::max(3.5f, R * 0.044f),
                                                             juce::PathStrokeType::curved,
                                                             juce::PathStrokeType::butt));
            }

            // Major scale ticks & numbers matching reference photo layout
            struct TickSpec { float db; const char* label; bool above; float tickLen; };
            const TickSpec ticks[] = {
                {  0.0f, "0",  false, 0.060f },
                {  1.0f, "1",  true,  0.060f },
                {  3.0f, "3",  true,  0.060f },
                {  6.0f, "6",  true,  0.060f },
                { 10.0f, "10", false, 0.068f }
            };

            const juce::Font numFont = LeviaLookAndFeel::makeHardwareFont(std::max(8.5f, R * 0.100f), false);
            g.setFont(numFont);
            g.setColour(Palette::inkDark.withAlpha(0.90f));

            for (const auto& t : ticks)
            {
                const float a  = grDbToAngleRad(t.db);
                const float sx = std::sin(a);
                const float cyDir = -std::cos(a);

                const float rIn  = arcR - R * (t.above ? 0.015f : t.tickLen);
                const float rOut = arcR + R * (t.above ? t.tickLen : 0.018f);
                g.drawLine(pivX + sx * rIn,  pivY + cyDir * rIn,
                           pivX + sx * rOut, pivY + cyDir * rOut,
                           std::max(1.1f, R * 0.012f));

                const float rLbl = arcR + R * (t.above ? 0.125f : -0.115f);
                const float lx   = pivX + sx * rLbl;
                const float ly   = pivY + cyDir * rLbl;

                juce::Graphics::ScopedSaveState ts(g);
                g.addTransform(juce::AffineTransform::rotation(a, lx, ly));
                g.drawText(t.label,
                           juce::Rectangle<float>(lx - R * 0.14f, ly - R * 0.08f, R * 0.28f, R * 0.16f),
                           juce::Justification::centred, false);
            }

            // Secondary subtle "5" mark above the far-left 10 tick (faithful vintage double-scale detail)
            {
                const float a = grDbToAngleRad(9.2f);
                const float sx = std::sin(a);
                const float cyDir = -std::cos(a);
                const float lx = pivX + sx * (arcR + R * 0.120f);
                const float ly = pivY + cyDir * (arcR + R * 0.120f);
                juce::Graphics::ScopedSaveState ts(g);
                g.addTransform(juce::AffineTransform::rotation(a, lx, ly));
                g.setFont(LeviaLookAndFeel::makeHardwareFont(std::max(7.5f, R * 0.088f), false));
                g.drawText("5", juce::Rectangle<float>(lx - R * 0.10f, ly - R * 0.06f, R * 0.20f, R * 0.12f),
                           juce::Justification::centred, false);
            }

            // Crisp "-dB COMPRESSION" center typography (clean separation from 10 and 0 ticks)
            g.setFont(LeviaLookAndFeel::makeHardwareFont(std::max(8.5f, R * 0.105f), false));
            g.setColour(Palette::inkDark.withAlpha(0.88f));
            g.drawText("-dB COMPRESSION",
                       juce::Rectangle<float>(cx - R * 0.48f, cy - R * 0.20f, R * 0.96f, R * 0.16f),
                       juce::Justification::centred, false);

            // Tiny dark metallic pivot hub peeking at bottom edge of the window
            const float hubR = R * 0.145f;
            juce::ColourGradient hubGrad(juce::Colour(0xFF5A564D), cx, cy + R * 0.12f,
                                         juce::Colour(0xFF1F1D1B), cx, cy + R * 0.28f, false);
            g.setGradientFill(hubGrad);
            g.fillEllipse(cx - hubR, cy + R * 0.115f, hubR * 2.0f, hubR * 1.65f);
        }

        // --- 8. Realistic Warm Tungsten Light Escaping the dB Meter Window (when powered ON) ---
        if (powerOn)
        {
            // 8a. Warm incandescent grazing catch-light along the beveled inner lip of the Bakelite window sill
            {
                juce::ColourGradient lipGlow(juce::Colour(0xFFFFE19B).withAlpha(0.46f), cx, cy + R * 0.22f,
                                             juce::Colour(0xFFFFC96B).withAlpha(0.10f), cx, cy - R * 0.58f, false);
                g.setGradientFill(lipGlow);
                g.strokePath(winPath, juce::PathStrokeType(std::max(1.3f, R * 0.015f)));
            }

            // 8b. Subtle warm tungsten grazing spill onto the upper Bakelite chin & flanking housing bevel
            {
                juce::Graphics::ScopedSaveState ss(g);
                g.reduceClipRegion(housingPath);
                juce::ColourGradient chinBounce(juce::Colour(0xFFFFD480).withAlpha(0.16f), cx, cy + R * 0.18f,
                                                juce::Colour(0xFFFFBD59).withAlpha(0.0f),  cx, cy + R * 0.56f, true);
                g.setGradientFill(chinBounce);
                g.fillEllipse(cx - R * 0.68f, cy - R * 0.12f, R * 1.36f, R * 0.72f);
            }

            // 8c. Soft atmospheric tungsten bloom right off the glass & gentle ambient bounce onto surrounding chassis
            // Strictly terminates inside R * 1.24f (< 1.38f component half-size) so zero box clipping ever occurs
            const float emitX = cx;
            const float emitY = cy - R * 0.11f;
            {
                const float tightR = R * 0.90f;
                juce::ColourGradient glassHalo(juce::Colour(0xFFFFDE96).withAlpha(0.13f), emitX, emitY + R * 0.08f,
                                               juce::Colour(0xFFFFC463).withAlpha(0.0f),  emitX, emitY - tightR, true);
                glassHalo.addColour(0.45, juce::Colour(0xFFFFCE78).withAlpha(0.065f));
                g.setGradientFill(glassHalo);
                g.fillEllipse(emitX - tightR, emitY - tightR, tightR * 2.0f, tightR * 2.0f);
            }
            {
                const float wideR = R * 1.24f;
                juce::ColourGradient chassisSpill(juce::Colour(0xFFFFCB70).withAlpha(0.095f), emitX, emitY,
                                                  juce::Colour(0xFFFFB84D).withAlpha(0.0f),   emitX, emitY - wideR, true);
                chassisSpill.addColour(0.50, juce::Colour(0xFFFFC261).withAlpha(0.042f));
                chassisSpill.addColour(0.82, juce::Colour(0xFFFFB84D).withAlpha(0.008f));
                g.setGradientFill(chassisSpill);
                g.fillEllipse(emitX - wideR, emitY - wideR, wideR * 2.0f, wideR * 2.0f);
            }
        }
    }

    void VUMeterComponent::paint(juce::Graphics& g)
    {
        const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.0f, 3.0f);
        if (!cachedStaticLayer.isValid() || std::abs(scale - cachedScale) > 0.01f || cachedPower != powerOn)
            rebuildStaticCache(scale);

        // 1. Draw cached HiDPI meter bezel, Bakelite housing, screws, and dial face
        g.drawImage(cachedStaticLayer, getLocalBounds().toFloat(), juce::RectanglePlacement::stretchToFit);

        // 2. Draw dynamic analog needle + needle shadow + glass reflection clipped to meter window
        const float cx = static_cast<float>(getWidth()) * 0.5f;
        const float cy = static_cast<float>(getHeight()) * 0.5f;
        const float R  = std::min(static_cast<float>(getWidth()), static_cast<float>(getHeight())) * 0.362f;

        const juce::Path winPath = buildMeterWindowPath(cx, cy, R);
        {
            juce::Graphics::ScopedSaveState ss(g);
            g.reduceClipRegion(winPath);

            const float pivX   = cx;
            const float pivY   = cy + R * 0.34f;
            const float angle  = grDbToAngleRad(needleGrDb);
            const float sx     = std::sin(angle);
            const float cyDir  = -std::cos(angle);
            const float perpX  = -cyDir;
            const float perpY  = sx;

            const float len    = R * 0.895f;
            const float tipX   = pivX + sx * len;
            const float tipY   = pivY + cyDir * len;
            const float baseW  = std::max(1.5f, R * 0.017f);
            const float tipW   = std::max(0.75f, R * 0.006f);

            // Subtle needle drop shadow cast onto parchment face (down-right)
            {
                const float ox = R * 0.016f;
                const float oy = R * 0.024f;
                juce::Path needleSh;
                needleSh.startNewSubPath(pivX + ox - perpX * baseW, pivY + oy - perpY * baseW);
                needleSh.lineTo(tipX + ox - perpX * tipW,  tipY + oy - perpY * tipW);
                needleSh.lineTo(tipX + ox + perpX * tipW,  tipY + oy + perpY * tipW);
                needleSh.lineTo(pivX + ox + perpX * baseW, pivY + oy + perpY * baseW);
                needleSh.closeSubPath();
                g.setColour(juce::Colour(0xFF1F1A12).withAlpha(0.22f));
                g.fillPath(needleSh);
            }

            // Crisp tapered vintage black meter pointer needle
            {
                juce::Path needle;
                needle.startNewSubPath(pivX - perpX * baseW, pivY - perpY * baseW);
                needle.lineTo(tipX - perpX * tipW, tipY - perpY * tipW);
                needle.lineTo(tipX + perpX * tipW, tipY + perpY * tipW);
                needle.lineTo(pivX + perpX * baseW, pivY + perpY * baseW);
                needle.closeSubPath();
                g.setColour(juce::Colour(0xFF191817));
                g.fillPath(needle);

                // Small balanced arrow counter-tip just before the end (classic Sifam detail)
                const float dotR = std::max(1.8f, R * 0.020f);
                const float dx = pivX + sx * (len * 0.945f);
                const float dy = pivY + cyDir * (len * 0.945f);
                g.fillEllipse(dx - dotR, dy - dotR, dotR * 2.0f, dotR * 2.0f);
            }

            // Subtle curved protective glass corner reflection across upper-left arch of window
            juce::ColourGradient glassSpec(juce::Colour(0xFFFFFCF5).withAlpha(0.20f), cx - R * 0.42f, cy - R * 0.62f,
                                           juce::Colours::white.withAlpha(0.0f),      cx + R * 0.18f, cy - R * 0.14f, false);
            g.setGradientFill(glassSpec);
            g.fillEllipse(cx - R * 0.62f, cy - R * 0.68f, R * 0.90f, R * 0.40f);
        }
    }
} // namespace LeviaUI
