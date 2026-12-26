#include "LeviaLookAndFeel.h"
#include <cmath>
#include <algorithm>
#include <mutex>

namespace LeviaUI
{
    namespace
    {
        // Fast separable box-blur approximation of a Gaussian kernel on an ARGB Image
        void blurAlphaImage(juce::Image& img, int radius)
        {
            if (radius <= 0)
                return;

            const int w = img.getWidth();
            const int h = img.getHeight();
            juce::Image::BitmapData data(img, juce::Image::BitmapData::readWrite);

            std::vector<uint8_t> temp(static_cast<size_t>(w * h), 0);

            auto pass = [&](bool horizontal)
            {
                const int outerMax = horizontal ? h : w;
                const int innerMax = horizontal ? w : h;
                const int diam = radius * 2 + 1;

                for (int o = 0; o < outerMax; ++o)
                {
                    int sum = 0;
                    for (int k = -radius; k <= radius; ++k)
                    {
                        const int idx = std::clamp(k, 0, innerMax - 1);
                        const int px = horizontal ? idx : o;
                        const int py = horizontal ? o : idx;
                        sum += data.getPixelColour(px, py).getAlpha();
                    }

                    for (int i = 0; i < innerMax; ++i)
                    {
                        const int px = horizontal ? i : o;
                        const int py = horizontal ? o : i;
                        temp[static_cast<size_t>(py * w + px)] = static_cast<uint8_t>(std::clamp(sum / diam, 0, 255));

                        const int outIdx = std::clamp(i - radius, 0, innerMax - 1);
                        const int inIdx  = std::clamp(i + radius + 1, 0, innerMax - 1);

                        const int ox = horizontal ? outIdx : o;
                        const int oy = horizontal ? o : outIdx;
                        const int ix = horizontal ? inIdx : o;
                        const int iy = horizontal ? o : inIdx;

                        sum += data.getPixelColour(ix, iy).getAlpha()
                             - data.getPixelColour(ox, oy).getAlpha();
                    }
                }

                for (int py = 0; py < h; ++py)
                {
                    for (int px = 0; px < w; ++px)
                    {
                        const uint8_t a = temp[static_cast<size_t>(py * w + px)];
                        data.setPixelColour(px, py, juce::Colour::fromRGBA(18, 15, 12, a));
                    }
                }
            };

            // 3 passes of box blur converge tightly to a smooth Gaussian
            for (int p = 0; p < 3; ++p)
            {
                pass(true);
                pass(false);
            }
        }

        // Thread-safe LRU-bounded cache of pre-blurred multi-layer circular drop shadows
        std::mutex gShadowCacheMutex;
        std::unordered_map<int64_t, juce::Image> gShadowCache;
    } // namespace

    LeviaLookAndFeel::LeviaLookAndFeel()
    {
        setColour(juce::ComboBox::backgroundColourId, Palette::bayWell);
        setColour(juce::ComboBox::outlineColourId,    Palette::bayBorder);
        setColour(juce::ComboBox::textColourId,       Palette::inkLight);
        setColour(juce::ComboBox::arrowColourId,      Palette::creamKnobMid);

        setColour(juce::PopupMenu::backgroundColourId,            Palette::bayBgTop);
        setColour(juce::PopupMenu::textColourId,                  Palette::inkLight);
        setColour(juce::PopupMenu::highlightedBackgroundColourId, Palette::crimsonBase);
        setColour(juce::PopupMenu::highlightedTextColourId,       juce::Colours::white);

        setColour(juce::TextButton::buttonColourId,   Palette::bayWell);
        setColour(juce::TextButton::buttonOnColourId, Palette::crimsonBase);
        setColour(juce::TextButton::textColourOffId,  Palette::creamKnobMid);
        setColour(juce::TextButton::textColourOnId,   juce::Colours::white);
    }

    juce::Font LeviaLookAndFeel::makeHardwareFont(float heightPx, bool bold)
    {
        auto opts = juce::FontOptions(juce::Font::getDefaultSansSerifFontName(), heightPx,
                                      bold ? juce::Font::bold : juce::Font::plain);
        return juce::Font(opts);
    }

    juce::Image LeviaLookAndFeel::getOrCreateShadowStamp(int radiusPx, float heightScale)
    {
        const int quantR = std::clamp(radiusPx, 4, 320);
        const int quantH = std::clamp(static_cast<int>(std::lround(heightScale * 20.0f)), 5, 60);
        const int64_t key = (static_cast<int64_t>(quantR) << 16) | static_cast<int64_t>(quantH);

        std::lock_guard<std::mutex> lock(gShadowCacheMutex);
        auto it = gShadowCache.find(key);
        if (it != gShadowCache.end())
            return it->second;

        if (gShadowCache.size() > 64)
            gShadowCache.clear();

        const float r  = static_cast<float>(quantR);
        const float hs = static_cast<float>(quantH) / 20.0f;

        // Margin large enough for directional penumbra offset + blur spread
        const int pad  = std::max(8, static_cast<int>(std::ceil(r * 0.95f * hs)));
        const int size = quantR * 2 + pad * 2;
        const float cx = static_cast<float>(size) * 0.5f;
        const float cy = static_cast<float>(size) * 0.5f;

        juce::Image stamp(juce::Image::ARGB, size, size, true);

        // Layer 3: Wide diffused penumbra (consistent top-left light -> falls down-right)
        {
            juce::Image penumbra(juce::Image::ARGB, size, size, true);
            juce::Graphics pg(penumbra);
            pg.setColour(juce::Colour::fromRGBA(18, 15, 12, 54));
            const float ox = r * 0.22f * hs;
            const float oy = r * 0.34f * hs;
            pg.fillEllipse(cx - r * 1.03f + ox, cy - r * 1.03f + oy, r * 2.06f, r * 2.06f);
            blurAlphaImage(penumbra, std::max(2, static_cast<int>(r * 0.24f * hs)));

            juce::Graphics sg(stamp);
            sg.drawImageAt(penumbra, 0, 0);
        }

        // Layer 2: Medium directional umbra
        {
            juce::Image umbra(juce::Image::ARGB, size, size, true);
            juce::Graphics ug(umbra);
            ug.setColour(juce::Colour::fromRGBA(16, 13, 10, 88));
            const float ox = r * 0.11f * hs;
            const float oy = r * 0.18f * hs;
            ug.fillEllipse(cx - r * 1.00f + ox, cy - r * 1.00f + oy, r * 2.00f, r * 2.00f);
            blurAlphaImage(umbra, std::max(1, static_cast<int>(r * 0.11f * hs)));

            juce::Graphics sg(stamp);
            sg.drawImageAt(umbra, 0, 0);
        }

        // Layer 1: Tight contact ambient occlusion grounding the control to the panel
        {
            juce::Image ao(juce::Image::ARGB, size, size, true);
            juce::Graphics ag(ao);
            ag.setColour(juce::Colour::fromRGBA(12, 10, 8, 118));
            const float ox = r * 0.03f * hs;
            const float oy = r * 0.05f * hs;
            ag.fillEllipse(cx - r * 1.00f + ox, cy - r * 1.00f + oy, r * 2.00f, r * 2.00f);
            blurAlphaImage(ao, std::max(1, static_cast<int>(r * 0.045f)));

            juce::Graphics sg(stamp);
            sg.drawImageAt(ao, 0, 0);
        }

        gShadowCache.emplace(key, stamp);
        return stamp;
    }

    void LeviaLookAndFeel::drawSoftCircularShadow(juce::Graphics& g,
                                                  float cx, float cy, float radius,
                                                  float intensity,
                                                  float heightScale)
    {
        const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.0f, 3.0f);
        const int radiusPx = std::max(4, static_cast<int>(std::lround(radius * scale)));
        const juce::Image stamp = getOrCreateShadowStamp(radiusPx, heightScale);

        const float logicalW = static_cast<float>(stamp.getWidth()) / scale;
        const float logicalH = static_cast<float>(stamp.getHeight()) / scale;

        juce::Graphics::ScopedSaveState ss(g);
        g.setOpacity(std::clamp(intensity, 0.0f, 1.0f));
        g.drawImage(stamp,
                    juce::Rectangle<float>(cx - logicalW * 0.5f, cy - logicalH * 0.5f, logicalW, logicalH),
                    juce::RectanglePlacement::stretchToFit);
    }

    void LeviaLookAndFeel::drawConicalBrushedMetal(juce::Graphics& g,
                                                   float cx, float cy, float radius,
                                                   bool addLatheGrooves,
                                                   bool darkMetal)
    {
        juce::Graphics::ScopedSaveState ss(g);

        // Clip cleanly to the metallic cap disc
        juce::Path clip;
        clip.addEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
        g.reduceClipRegion(clip);

        // Base brushed metallic fill (bright silver or darkened smoked gunmetal)
        g.setColour(darkMetal ? juce::Colour(0xFF4E4C48) : Palette::aluMid);
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        // Anisotropic conical reflection: 64 smooth angular wedges following cos(2*(theta - lightAngle))
        constexpr int kWedges = 64;
        constexpr float kLightAngle = -2.25f; // Consistent top-left studio light
        const float dTheta = juce::MathConstants<float>::twoPi / static_cast<float>(kWedges);
        const float drawR  = radius * 1.08f;

        for (int i = 0; i < kWedges; ++i)
        {
            const float a0 = static_cast<float>(i) * dTheta;
            const float a1 = a0 + dTheta * 1.15f;
            const float mid = 0.5f * (a0 + a1);

            const float lobe = 0.5f + 0.5f * std::cos(2.0f * (mid - kLightAngle));
            const float dir  = 0.5f + 0.5f * std::cos(mid - kLightAngle);
            const float lum  = darkMetal
                ? std::clamp(0.18f + 0.25f * std::pow(lobe, 1.35f) + 0.09f * dir, 0.14f, 0.54f)
                : std::clamp(0.49f + 0.36f * std::pow(lobe, 1.35f) + 0.13f * dir, 0.42f, 0.98f);

            const uint8_t rCh = static_cast<uint8_t>(std::clamp(lum * 252.0f, 0.0f, 255.0f));
            const uint8_t gCh = static_cast<uint8_t>(std::clamp(lum * 248.0f, 0.0f, 255.0f));
            const uint8_t bCh = static_cast<uint8_t>(std::clamp(lum * 240.0f, 0.0f, 255.0f));

            juce::Path wedge;
            wedge.startNewSubPath(cx, cy);
            wedge.lineTo(cx + drawR * std::cos(a0), cy + drawR * std::sin(a0));
            wedge.lineTo(cx + drawR * std::cos(a1), cy + drawR * std::sin(a1));
            wedge.closeSubPath();

            g.setColour(juce::Colour::fromRGB(rCh, gCh, bCh));
            g.fillPath(wedge);
        }

        // Subtle radial dome gradient for tactile 3D surface curvature
        juce::ColourGradient dome(juce::Colours::white.withAlpha(darkMetal ? 0.14f : 0.18f), cx - radius * 0.25f, cy - radius * 0.25f,
                                  juce::Colours::black.withAlpha(darkMetal ? 0.24f : 0.14f), cx + radius * 0.85f, cy + radius * 0.85f, true);
        g.setGradientFill(dome);
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        // Fine concentric lathe micro-grooves
        if (addLatheGrooves && radius >= 12.0f)
        {
            const float step = std::max(1.30f, radius / 20.0f);
            for (float gr = step * 1.5f; gr < radius * 0.96f; gr += step)
            {
                const float alpha = ((static_cast<int>(gr * 3.0f) & 1) == 0)
                                        ? (darkMetal ? 0.065f : 0.045f)
                                        : (darkMetal ? 0.040f : 0.028f);
                g.setColour(((static_cast<int>(gr * 2.0f) & 1) == 0 ? juce::Colours::black : juce::Colours::white)
                                .withAlpha(alpha));
                g.drawEllipse(cx - gr, cy - gr, gr * 2.0f, gr * 2.0f, 0.65f);
            }
        }

        // Chamfered machined metallic rim highlight (top-left bright, bottom-right shaded)
        juce::ColourGradient rimGrad(juce::Colours::white.withAlpha(darkMetal ? 0.42f : 0.88f), cx - radius * 0.7f, cy - radius * 0.7f,
                                     juce::Colour(darkMetal ? 0xFF191817 : 0xFF5A5854).withAlpha(0.82f), cx + radius * 0.7f, cy + radius * 0.7f, false);
        g.setGradientFill(rimGrad);
        g.drawEllipse(cx - radius + 0.9f, cy - radius + 0.9f,
                      (radius - 0.9f) * 2.0f, (radius - 0.9f) * 2.0f,
                      std::max(1.1f, radius * 0.055f));
    }

    void LeviaLookAndFeel::drawBigSilverKnob(juce::Graphics& g, float cx, float cy, float radius,
                                             float angleRad, bool crimsonSkirt)
    {
        // 1. Physically plausible 3-layer soft drop shadow cast down-right
        drawSoftCircularShadow(g, cx, cy, radius * 1.01f, 0.95f, 1.15f);

        // 2. Outer Skirt / Collar (burgundy collar on Input Control; dark recessed collar on Output Attenuator)
        const float skirtR = radius;
        if (crimsonSkirt)
        {
            juce::ColourGradient skirtGrad(Palette::crimsonHighlight, cx - skirtR * 0.65f, cy - skirtR * 0.65f,
                                           Palette::crimsonDark,      cx + skirtR * 0.70f, cy + skirtR * 0.70f, false);
            g.setGradientFill(skirtGrad);
            g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

            // Subtle outer edge bevel on crimson skirt
            g.setColour(juce::Colours::black.withAlpha(0.32f));
            g.drawEllipse(cx - skirtR + 0.5f, cy - skirtR + 0.5f, skirtR * 2.0f - 1.0f, skirtR * 2.0f - 1.0f, 1.0f);

            // Recessed shadow groove between skirt and aluminum cap
            const float grooveR = radius * 0.875f;
            g.setColour(juce::Colour(0xFF2E0D0C).withAlpha(0.75f));
            g.fillEllipse(cx - grooveR, cy - grooveR, grooveR * 2.0f, grooveR * 2.0f);
        }
        else
        {
            // Dark gunmetal/charcoal knurled base collar standing proud against the solid crimson plate
            juce::ColourGradient collarGrad(juce::Colour(0xFF6B6965), cx - skirtR * 0.6f, cy - skirtR * 0.6f,
                                            juce::Colour(0xFF1F1D1C), cx + skirtR * 0.7f, cy + skirtR * 0.7f, false);
            g.setGradientFill(collarGrad);
            g.fillEllipse(cx - skirtR * 0.95f, cy - skirtR * 0.95f, skirtR * 1.90f, skirtR * 1.90f);
        }

        // 3. Machined Conical Brushed Silver Aluminum Cap
        const float capR = crimsonSkirt ? (radius * 0.845f) : (radius * 0.875f);
        drawConicalBrushedMetal(g, cx, cy, capR, true);

        // Subtle inner chamfer ring on cap face
        const float innerBevelR = capR * 0.90f;
        juce::ColourGradient innerBevel(juce::Colours::black.withAlpha(0.16f), cx - innerBevelR, cy - innerBevelR,
                                        juce::Colours::white.withAlpha(0.38f), cx + innerBevelR, cy + innerBevelR, false);
        g.setGradientFill(innerBevel);
        g.drawEllipse(cx - innerBevelR, cy - innerBevelR, innerBevelR * 2.0f, innerBevelR * 2.0f, 1.0f);

        // 4. Recessed Crimson Pointer Groove (from near center out to chamfered rim)
        const float dirX = std::sin(angleRad);
        const float dirY = -std::cos(angleRad);
        const float perpX = -dirY;
        const float perpY = dirX;

        const float rStart = capR * 0.08f;
        const float rEnd   = capR * 0.965f;
        const float lineW  = std::max(2.2f, radius * 0.075f);

        // Subtle micro-bevel shadow under indicator groove
        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawLine(cx + dirX * rStart + perpX * 0.7f, cy + dirY * rStart + perpY * 0.7f,
                   cx + dirX * rEnd   + perpX * 0.7f, cy + dirY * rEnd   + perpY * 0.7f,
                   lineW + 0.6f);

        // Deep burgundy/crimson painted pointer slot
        g.setColour(Palette::crimsonBase.darker(0.08f));
        g.drawLine(cx + dirX * rStart, cy + dirY * rStart,
                   cx + dirX * rEnd,   cy + dirY * rEnd,
                   lineW);
    }

    void LeviaLookAndFeel::drawCreamPointerKnob(juce::Graphics& g, float cx, float cy, float radius,
                                                float angleRad)
    {
        // 1. Soft multi-layer directional shadow beneath the cream Bakelite cylinder
        drawSoftCircularShadow(g, cx, cy, radius * 0.98f, 0.90f, 1.05f);

        // 2. Cylindrical Cream/Ivory Base Skirt
        const float baseR = radius * 0.95f;
        juce::ColourGradient baseGrad(Palette::creamKnobLight, cx - baseR * 0.65f, cy - baseR * 0.65f,
                                      Palette::creamKnobDark,  cx + baseR * 0.75f, cy + baseR * 0.75f, false);
        g.setGradientFill(baseGrad);
        g.fillEllipse(cx - baseR, cy - baseR, baseR * 2.0f, baseR * 2.0f);

        // Slight top-face chamfer step on cylinder
        const float topR = baseR * 0.89f;
        juce::ColourGradient topGrad(juce::Colour(0xFFEAE4D7), cx - topR * 0.6f, cy - topR * 0.6f,
                                     juce::Colour(0xFFC9C1B0), cx + topR * 0.7f, cy + topR * 0.7f, false);
        g.setGradientFill(topGrad);
        g.fillEllipse(cx - topR, cy - topR, topR * 2.0f, topR * 2.0f);

        // Top-left rim highlight + subtle bottom-right edge definition
        juce::ColourGradient rimGrad(juce::Colours::white.withAlpha(0.75f), cx - baseR * 0.7f, cy - baseR * 0.7f,
                                     juce::Colour(0xFF6E675A).withAlpha(0.45f), cx + baseR * 0.7f, cy + baseR * 0.7f, false);
        g.setGradientFill(rimGrad);
        g.drawEllipse(cx - baseR + 0.6f, cy - baseR + 0.6f, baseR * 2.0f - 1.2f, baseR * 2.0f - 1.2f, 1.1f);

        // 3. Raised Rectangular Vintage Bar/Pointer spanning slightly past the cylinder
        const float barW      = radius * 0.50f;
        const float barLenTip = radius * 1.00f;
        const float barLenTail= radius * 1.04f;
        const float cornerR   = barW * 0.24f;

        auto makeBarPath = [&](float ox, float oy, float expand = 0.0f) -> juce::Path
        {
            juce::Path p;
            p.addRoundedRectangle(-barW * 0.5f - expand,
                                  -barLenTip - expand,
                                  barW + expand * 2.0f,
                                  barLenTip + barLenTail + expand * 2.0f,
                                  cornerR);
            p.applyTransform(juce::AffineTransform::rotation(angleRad).translated(cx + ox, cy + oy));
            return p;
        };

        // Cast shadow of the raised bar onto the cream cylinder & faceplate (top-left light -> down-right)
        const float shX = radius * 0.14f;
        const float shY = radius * 0.20f;
        g.setColour(juce::Colour(0xFF1A1713).withAlpha(0.14f));
        g.fillPath(makeBarPath(shX * 1.45f, shY * 1.45f, 1.8f));
        g.setColour(juce::Colour(0xFF1A1713).withAlpha(0.24f));
        g.fillPath(makeBarPath(shX * 0.85f, shY * 0.85f, 0.4f));

        // Main molded Bakelite bar body (lit from top-left in global screen coordinates!)
        const juce::Path barPath = makeBarPath(0.0f, 0.0f, 0.0f);
        juce::ColourGradient barGrad(juce::Colour(0xFFECE6D9), cx - radius * 0.55f, cy - radius * 0.55f,
                                     juce::Colour(0xFFB5AD9C), cx + radius * 0.65f, cy + radius * 0.65f, false);
        g.setGradientFill(barGrad);
        g.fillPath(barPath);

        // Subtle inner top facet on the bar for realistic molded bevel depth
        const juce::Path topFacet = makeBarPath(-0.4f, -0.5f, -barW * 0.11f);
        juce::ColourGradient facetGrad(juce::Colour(0xFFF3EEE3), cx - radius * 0.5f, cy - radius * 0.5f,
                                       juce::Colour(0xFFD5CEBF), cx + radius * 0.5f, cy + radius * 0.5f, false);
        g.setGradientFill(facetGrad);
        g.fillPath(topFacet);

        // Bar edge outline highlight/shadow
        g.setGradientFill(rimGrad);
        g.strokePath(barPath, juce::PathStrokeType(0.95f));

        // 4. Recessed Burgundy/Crimson Pointer Indicator Line on the pointing tip
        const float dirX = std::sin(angleRad);
        const float dirY = -std::cos(angleRad);
        const float r1   = barLenTip * 0.18f;
        const float r2   = barLenTip * 0.90f;
        const float indW = std::max(2.0f, radius * 0.088f);

        g.setColour(Palette::crimsonBase);
        g.drawLine(cx + dirX * r1, cy + dirY * r1,
                   cx + dirX * r2, cy + dirY * r2,
                   indW);
    }

    void LeviaLookAndFeel::drawSmallSilverKnob(juce::Graphics& g, float cx, float cy, float radius,
                                               float angleRad, bool /*isToggleMode*/)
    {
        // 1. Multi-layer soft directional shadow
        drawSoftCircularShadow(g, cx, cy, radius * 1.02f, 0.92f, 1.15f);

        // 2. Knurled / Fluted Machined Aluminum Skirt
        const float skirtR = radius;
        juce::ColourGradient skirtGrad(juce::Colour(0xFFD8D6D0), cx - skirtR * 0.6f, cy - skirtR * 0.6f,
                                       juce::Colour(0xFF5D5B57), cx + skirtR * 0.7f, cy + skirtR * 0.7f, false);
        g.setGradientFill(skirtGrad);
        g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

        // Subtle knurl flutes around outer skirt
        constexpr int kKnurls = 28;
        for (int i = 0; i < kKnurls; ++i)
        {
            const float a = static_cast<float>(i) * juce::MathConstants<float>::twoPi / static_cast<float>(kKnurls);
            const float x1 = cx + skirtR * 0.84f * std::cos(a);
            const float y1 = cy + skirtR * 0.84f * std::sin(a);
            const float x2 = cx + skirtR * 0.99f * std::cos(a);
            const float y2 = cy + skirtR * 0.99f * std::sin(a);
            g.setColour(((i & 1) == 0 ? juce::Colours::black : juce::Colours::white).withAlpha(0.16f));
            g.drawLine(x1, y1, x2, y2, 0.9f);
        }

        // 3. Conical Brushed Silver Top Cap
        const float capR = radius * 0.82f;
        drawConicalBrushedMetal(g, cx, cy, capR, false);

        // 4. Crisp Pointer Line (white/bright machined notch or dark engraved line)
        const float dirX = std::sin(angleRad);
        const float dirY = -std::cos(angleRad);
        const float r1   = capR * 0.14f;
        const float r2   = capR * 0.95f;
        const float indW = std::max(1.8f, radius * 0.11f);

        g.setColour(juce::Colour(0xFF2B2A28).withAlpha(0.75f));
        g.drawLine(cx + dirX * r1 + 0.5f, cy + dirY * r1 + 0.5f,
                   cx + dirX * r2 + 0.5f, cy + dirY * r2 + 0.5f,
                   indW + 0.5f);

        g.setColour(juce::Colours::white.withAlpha(0.92f));
        g.drawLine(cx + dirX * r1, cy + dirY * r1,
                   cx + dirX * r2, cy + dirY * r2,
                   indW * 0.72f);
    }

    void LeviaLookAndFeel::drawTrimScrewKnob(juce::Graphics& g, float cx, float cy, float radius,
                                             float angleRad)
    {
        // Recessed shadow well around trim pot
        const float wellR = radius * 1.10f;
        juce::ColourGradient wellGrad(juce::Colour(0xFF3E3B36).withAlpha(0.72f), cx - wellR, cy - wellR,
                                      juce::Colours::white.withAlpha(0.65f),     cx + wellR, cy + wellR, false);
        g.setGradientFill(wellGrad);
        g.fillEllipse(cx - wellR, cy - wellR, wellR * 2.0f, wellR * 2.0f);

        // Subtle soft drop shadow inside recess
        drawSoftCircularShadow(g, cx, cy, radius * 0.95f, 0.55f, 0.65f);

        // Machined silver trim screw head
        drawConicalBrushedMetal(g, cx, cy, radius * 0.96f, false);

        // Chamfered diagonal screwdriver slot rotating with value
        const float dirX  = std::sin(angleRad);
        const float dirY  = -std::cos(angleRad);
        const float perpX = -dirY;
        const float perpY = dirX;
        const float slotL = radius * 0.86f;
        const float slotW = std::max(2.2f, radius * 0.22f);

        // Slot bright bottom-right chamfer edge
        g.setColour(juce::Colours::white.withAlpha(0.65f));
        g.drawLine(cx - dirX * slotL + perpX * 1.0f, cy - dirY * slotL + perpY * 1.0f,
                   cx + dirX * slotL + perpX * 1.0f, cy + dirY * slotL + perpY * 1.0f,
                   slotW);

        // Deep dark machined screw slot
        g.setColour(juce::Colour(0xFF3B3935));
        g.drawLine(cx - dirX * slotL, cy - dirY * slotL,
                   cx + dirX * slotL, cy + dirY * slotL,
                   slotW * 0.85f);

        // Center inner slot shadow
        g.setColour(juce::Colour(0xFF1D1C1A));
        g.drawLine(cx - dirX * slotL * 0.92f, cy - dirY * slotL * 0.92f,
                   cx + dirX * slotL * 0.92f, cy + dirY * slotL * 0.92f,
                   slotW * 0.42f);
    }

    void LeviaLookAndFeel::drawCalibrationMiniKnob(juce::Graphics& g, float cx, float cy, float radius,
                                                   float /*sliderPos*/, float /*startAngle*/, float /*endAngle*/, float angleRad,
                                                   bool onCrimsonPlate)
    {
        // Darker hardware twin of the main faceplate's machined aluminum + crimson/gunmetal collar knobs:
        // 1. Multi-layer physically plausible directional soft shadow (top-left light -> down-right)
        drawSoftCircularShadow(g, cx, cy, radius * 1.02f, 0.96f, 1.15f);

        // 2. Outer Beveled Skirt Collar (dark crimson inside outline frame; dark charcoal on solid crimson plate)
        const float skirtR = radius;
        if (!onCrimsonPlate)
        {
            juce::ColourGradient skirtGrad(Palette::crimsonDarkHi, cx - skirtR * 0.65f, cy - skirtR * 0.65f,
                                           Palette::crimsonDarkLo, cx + skirtR * 0.72f, cy + skirtR * 0.72f, false);
            g.setGradientFill(skirtGrad);
            g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

            g.setColour(juce::Colours::black.withAlpha(0.45f));
            g.drawEllipse(cx - skirtR + 0.5f, cy - skirtR + 0.5f, skirtR * 2.0f - 1.0f, skirtR * 2.0f - 1.0f, 1.0f);

            const float grooveR = radius * 0.865f;
            g.setColour(juce::Colour(0xFF1A0706).withAlpha(0.85f));
            g.fillEllipse(cx - grooveR, cy - grooveR, grooveR * 2.0f, grooveR * 2.0f);
        }
        else
        {
            juce::ColourGradient collarGrad(juce::Colour(0xFF474542), cx - skirtR * 0.6f, cy - skirtR * 0.6f,
                                            juce::Colour(0xFF141312), cx + skirtR * 0.7f, cy + skirtR * 0.7f, false);
            g.setGradientFill(collarGrad);
            g.fillEllipse(cx - skirtR * 0.96f, cy - skirtR * 0.96f, skirtR * 1.92f, skirtR * 1.92f);
        }

        // 3. Dark Smoked-Gunmetal Anisotropic Conical Brushed Cap + Concentric Lathe Micro-Grooves
        const float capR = onCrimsonPlate ? (radius * 0.865f) : (radius * 0.830f);
        drawConicalBrushedMetal(g, cx, cy, capR, true, true);

        // Subtle inner chamfer ring on cap face
        const float innerBevelR = capR * 0.89f;
        juce::ColourGradient innerBevel(juce::Colours::black.withAlpha(0.32f), cx - innerBevelR, cy - innerBevelR,
                                        juce::Colours::white.withAlpha(0.18f), cx + innerBevelR, cy + innerBevelR, false);
        g.setGradientFill(innerBevel);
        g.drawEllipse(cx - innerBevelR, cy - innerBevelR, innerBevelR * 2.0f, innerBevelR * 2.0f, 0.95f);

        // 4. Crisp Recessed Crimson Indicator Line (identical geometry to main INPUT/OUTPUT knobs)
        const float dirX  = std::sin(angleRad);
        const float dirY  = -std::cos(angleRad);
        const float perpX = -dirY;
        const float perpY = dirX;

        const float rStart = capR * 0.08f;
        const float rEnd   = capR * 0.95f;
        const float lineW  = std::max(2.0f, radius * 0.085f);

        // Subtle metallic highlight lip beside indicator groove
        g.setColour(juce::Colours::white.withAlpha(0.22f));
        g.drawLine(cx + dirX * rStart + perpX * 0.7f, cy + dirY * rStart + perpY * 0.7f,
                   cx + dirX * rEnd   + perpX * 0.7f, cy + dirY * rEnd   + perpY * 0.7f,
                   lineW + 0.5f);

        // Rich burgundy-crimson indicator stripe
        g.setColour(juce::Colour(0xFFB33E3B));
        g.drawLine(cx + dirX * rStart, cy + dirY * rStart,
                   cx + dirX * rEnd,   cy + dirY * rEnd,
                   lineW);
    }

    void LeviaLookAndFeel::drawRotarySlider(juce::Graphics& g,
                                            int x, int y, int width, int height,
                                            float sliderPosProportional,
                                            float rotaryStartAngle,
                                            float rotaryEndAngle,
                                            juce::Slider& slider)
    {
        const float cx = static_cast<float>(x) + static_cast<float>(width) * 0.5f;
        const float cy = static_cast<float>(y) + static_cast<float>(height) * 0.5f;

        const int styleInt = slider.getProperties().getWithDefault(kKnobStyleProp, static_cast<int>(KnobStyle::BigSilverInput));
        const auto style   = static_cast<KnobStyle>(styleInt);

        // Generous shadow margin on ALL hardware knobs (main & expanded bay) so soft penumbra never clips
        const float radiusRatio = 0.31f;
        const float radius = std::min(static_cast<float>(width), static_cast<float>(height)) * radiusRatio;

        // Optional custom explicit angle override (used by non-uniform 11-dot Recovery switch)
        float angle = rotaryStartAngle + sliderPosProportional * (rotaryEndAngle - rotaryStartAngle);
        if (slider.getProperties().contains("ExplicitAngleRad"))
            angle = static_cast<float>(slider.getProperties()["ExplicitAngleRad"]);

        switch (style)
        {
            case KnobStyle::BigSilverInput:
                drawBigSilverKnob(g, cx, cy, radius, angle, true);
                break;
            case KnobStyle::BigSilverOutput:
                drawBigSilverKnob(g, cx, cy, radius, angle, false);
                break;
            case KnobStyle::CreamPointer:
                drawCreamPointerKnob(g, cx, cy, radius, angle);
                break;
            case KnobStyle::SmallSilver:
                drawSmallSilverKnob(g, cx, cy, radius, angle, false);
                break;
            case KnobStyle::TrimScrew:
                drawTrimScrewKnob(g, cx, cy, radius, angle);
                break;
            case KnobStyle::CalibrationMini:
            {
                const bool onCrimson = static_cast<bool>(slider.getProperties().getWithDefault("OnCrimsonPlate", false));
                drawCalibrationMiniKnob(g, cx, cy, radius, sliderPosProportional, rotaryStartAngle, rotaryEndAngle, angle, onCrimson);
                break;
            }
            default:
                drawBigSilverKnob(g, cx, cy, radius, angle, true);
                break;
        }
    }

    void LeviaLookAndFeel::drawButtonBackground(juce::Graphics& g,
                                                juce::Button& button,
                                                const juce::Colour& /*backgroundColour*/,
                                                bool shouldDrawButtonAsHighlighted,
                                                bool shouldDrawButtonAsDown)
    {
        auto bounds = button.getLocalBounds().toFloat().reduced(1.0f);
        const bool toggled = button.getToggleState();

        // Subtle tactile hardware drop shadow matching top-left studio lighting
        g.setColour(juce::Colours::black.withAlpha(0.32f));
        g.fillRoundedRectangle(bounds.translated(1.0f, 1.8f), 4.0f);

        juce::Colour topCol = toggled ? Palette::crimsonDarkHi : juce::Colour(0xFF47433E);
        juce::Colour botCol = toggled ? Palette::crimsonDarkLo : juce::Colour(0xFF2D2A26);

        if (shouldDrawButtonAsHighlighted)
        {
            topCol = topCol.brighter(0.10f);
            botCol = botCol.brighter(0.08f);
        }
        if (shouldDrawButtonAsDown)
        {
            std::swap(topCol, botCol);
        }

        juce::ColourGradient grad(topCol, bounds.getX(), bounds.getY(),
                                  botCol, bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 4.0f);

        // Vintage metallic top-left specular bevel
        juce::ColourGradient rim(juce::Colours::white.withAlpha(toggled ? 0.28f : 0.20f), bounds.getX(), bounds.getY(),
                                 juce::Colours::black.withAlpha(0.45f), bounds.getRight(), bounds.getBottom(), false);
        g.setGradientFill(rim);
        g.drawRoundedRectangle(bounds, 4.0f, 1.0f);
    }

    juce::Font LeviaLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
    {
        return makeHardwareFont(std::clamp(static_cast<float>(buttonHeight) * 0.44f, 9.5f, 12.0f), true);
    }

    void LeviaLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                                        int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                                        juce::ComboBox& box)
    {
        auto bounds = juce::Rectangle<float>(1.0f, 1.0f, static_cast<float>(width) - 2.0f, static_cast<float>(height) - 2.0f);

        // Recessed hardware well shadow
        juce::ColourGradient wellGrad(juce::Colour(0xFF23211E), bounds.getX(), bounds.getY(),
                                      juce::Colour(0xFF312E2A), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(wellGrad);
        g.fillRoundedRectangle(bounds, 4.0f);

        juce::ColourGradient rim(juce::Colours::black.withAlpha(0.55f), bounds.getX(), bounds.getY(),
                                 juce::Colours::white.withAlpha(0.18f), bounds.getRight(), bounds.getBottom(), false);
        g.setGradientFill(rim);
        g.drawRoundedRectangle(bounds, 4.0f, 1.0f);

        if (box.hasKeyboardFocus(false))
        {
            g.setColour(Palette::crimsonHighlight);
            g.drawRoundedRectangle(bounds, 4.0f, 1.2f);
        }

        // Down arrow
        const float ax = static_cast<float>(width) - 13.0f;
        const float ay = static_cast<float>(height) * 0.5f - 2.0f;
        juce::Path arrow;
        arrow.addTriangle(ax - 3.5f, ay, ax + 3.5f, ay, ax, ay + 4.5f);
        g.setColour(Palette::creamKnobLight);
        g.fillPath(arrow);
    }

    void LeviaLookAndFeel::drawCornerRackSlot(juce::Graphics& g, float cx, float cy, float w, float h)
    {
        const float r = h * 0.48f;
        // Subtle recessed rim around rack ear cutout
        g.setColour(juce::Colours::white.withAlpha(0.35f));
        g.fillRoundedRectangle(cx - w * 0.5f + 0.6f, cy - h * 0.5f + 0.8f, w, h, r);

        // Deep black rack-mount slot
        juce::ColourGradient slotGrad(juce::Colour(0xFF0A0A0A), cx, cy - h * 0.5f,
                                      juce::Colour(0xFF262523), cx, cy + h * 0.5f, false);
        g.setGradientFill(slotGrad);
        g.fillRoundedRectangle(cx - w * 0.5f, cy - h * 0.5f, w, h, r);
    }

    void LeviaLookAndFeel::drawHexSocketScrew(juce::Graphics& g, float cx, float cy, float radius)
    {
        // Recessed socket counterbore well
        const float wellR = radius * 1.18f;
        juce::ColourGradient wellGrad(juce::Colour(0xFF22201E).withAlpha(0.65f), cx - wellR, cy - wellR,
                                      juce::Colours::white.withAlpha(0.45f),     cx + wellR, cy + wellR, false);
        g.setGradientFill(wellGrad);
        g.fillEllipse(cx - wellR, cy - wellR, wellR * 2.0f, wellR * 2.0f);

        // Dark anodized steel screw head
        juce::ColourGradient headGrad(juce::Colour(0xFF4F4D4A), cx - radius * 0.65f, cy - radius * 0.65f,
                                      juce::Colour(0xFF141413), cx + radius * 0.70f, cy + radius * 0.70f, false);
        g.setGradientFill(headGrad);
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        // Outer metallic rim sheen
        g.setColour(juce::Colours::white.withAlpha(0.24f));
        g.drawEllipse(cx - radius + 0.5f, cy - radius + 0.5f, radius * 2.0f - 1.0f, radius * 2.0f - 1.0f, 0.8f);

        // Inner hexagonal Allen socket
        juce::Path hex;
        const float hexR = radius * 0.48f;
        for (int i = 0; i < 6; ++i)
        {
            const float a = static_cast<float>(i) * juce::MathConstants<float>::pi / 3.0f;
            const float px = cx + hexR * std::cos(a);
            const float py = cy + hexR * std::sin(a);
            if (i == 0) hex.startNewSubPath(px, py);
            else        hex.lineTo(px, py);
        }
        hex.closeSubPath();

        g.setColour(juce::Colour(0xFF0A0A09));
        g.fillPath(hex);
        g.setColour(juce::Colours::white.withAlpha(0.18f));
        g.strokePath(hex, juce::PathStrokeType(0.65f));
    }

    void LeviaLookAndFeel::drawCrownLogo(juce::Graphics& g, float cx, float cy, float width, float height)
    {
        // Minimal geometric 3-peak crown with crossing interior V-strokes (faithful to reference emblem)
        const float hw = width * 0.5f;
        const float hh = height * 0.5f;
        const float botW = hw * 0.72f;

        const juce::Point<float> botL(cx - botW, cy + hh);
        const juce::Point<float> botR(cx + botW, cy + hh);
        const juce::Point<float> peakL(cx - hw, cy - hh * 0.65f);
        const juce::Point<float> peakC(cx,      cy - hh);
        const juce::Point<float> peakR(cx + hw, cy - hh * 0.65f);
        const juce::Point<float> valL(cx - hw * 0.42f, cy + hh * 0.12f);
        const juce::Point<float> valR(cx + hw * 0.42f, cy + hh * 0.12f);

        juce::Path crown;
        // Outer crown silhouette
        crown.startNewSubPath(botL);
        crown.lineTo(peakL);
        crown.lineTo(valL);
        crown.lineTo(peakC);
        crown.lineTo(valR);
        crown.lineTo(peakR);
        crown.lineTo(botR);
        crown.closeSubPath();

        // Interior geometric cross-lines
        crown.startNewSubPath(botL);
        crown.lineTo(peakC);
        crown.lineTo(botR);

        crown.startNewSubPath(peakL);
        crown.lineTo(botR);
        crown.startNewSubPath(peakR);
        crown.lineTo(botL);

        g.setColour(Palette::inkDark);
        g.strokePath(crown, juce::PathStrokeType(std::max(1.05f, height * 0.085f),
                                                 juce::PathStrokeType::mitered,
                                                 juce::PathStrokeType::rounded));
    }

    void LeviaLookAndFeel::drawPowerButton(juce::Graphics& g, float cx, float cy, float radius,
                                           bool isOn, bool isHover, bool isDown)
    {
        // Soft shadow cast down-right
        drawSoftCircularShadow(g, cx, cy, radius * 1.04f, 0.80f, 0.85f);

        // Recessed black anodized mounting collar
        const float collarR = radius * 1.08f;
        juce::ColourGradient collarGrad(juce::Colour(0xFF151514), cx - collarR, cy - collarR,
                                        juce::Colour(0xFF474542), cx + collarR, cy + collarR, false);
        g.setGradientFill(collarGrad);
        g.fillEllipse(cx - collarR, cy - collarR, collarR * 2.0f, collarR * 2.0f);

        // Gunmetal brushed concave metal push cap
        const float capR = radius * (isDown ? 0.82f : 0.88f);
        const float shift = isDown ? 0.8f : 0.0f;

        juce::Colour topC = isOn ? juce::Colour(0xFF7B7A77) : juce::Colour(0xFF565552);
        juce::Colour botC = isOn ? juce::Colour(0xFF282826) : juce::Colour(0xFF1B1B1A);
        if (isHover)
        {
            topC = topC.brighter(0.12f);
            botC = botC.brighter(0.08f);
        }

        // Horizontal/diagonal metallic sheen like real anodized push-switch
        juce::ColourGradient capGrad(topC, cx - capR * 0.7f + shift, cy - capR * 0.6f + shift,
                                     botC, cx + capR * 0.8f + shift, cy + capR * 0.7f + shift, false);
        g.setGradientFill(capGrad);
        g.fillEllipse(cx - capR + shift, cy - capR + shift, capR * 2.0f, capR * 2.0f);

        // Subtle concave center sheen
        const float innerR = capR * 0.72f;
        juce::ColourGradient concave(botC.brighter(0.15f), cx - innerR + shift, cy - innerR + shift,
                                     topC.brighter(0.18f), cx + innerR + shift, cy + innerR + shift, false);
        g.setGradientFill(concave);
        g.fillEllipse(cx - innerR + shift, cy - innerR + shift, innerR * 2.0f, innerR * 2.0f);

        // Crisp metallic rim highlight
        g.setColour(juce::Colours::white.withAlpha(0.32f));
        g.drawEllipse(cx - capR + shift + 0.5f, cy - capR + shift + 0.5f, capR * 2.0f - 1.0f, capR * 2.0f - 1.0f, 0.9f);
    }

    void LeviaLookAndFeel::drawPowerLed(juce::Graphics& g, float cx, float cy, float radius, bool isOn)
    {
        // Warm ambient light spill onto faceplate when powered ON
        if (isOn)
        {
            const float haloR = radius * 3.0f;
            juce::ColourGradient halo(Palette::amberMid.withAlpha(0.34f), cx, cy,
                                      Palette::amberMid.withAlpha(0.0f),  cx + haloR, cy, true);
            g.setGradientFill(halo);
            g.fillEllipse(cx - haloR, cy - haloR, haloR * 2.0f, haloR * 2.0f);
        }

        // Tiny recessed bezel ring
        const float bezelR = radius * 1.25f;
        g.setColour(juce::Colour(0xFF7D776A));
        g.fillEllipse(cx - bezelR, cy - bezelR, bezelR * 2.0f, bezelR * 2.0f);

        // LED dome
        if (isOn)
        {
            juce::ColourGradient ledGrad(Palette::amberHot, cx - radius * 0.25f, cy - radius * 0.25f,
                                         Palette::amberMid, cx + radius * 0.9f,  cy + radius * 0.9f, true);
            g.setGradientFill(ledGrad);
        }
        else
        {
            juce::ColourGradient ledGrad(juce::Colour(0xFF6B5938), cx - radius * 0.25f, cy - radius * 0.25f,
                                         juce::Colour(0xFF3A301F), cx + radius * 0.9f,  cy + radius * 0.9f, true);
            g.setGradientFill(ledGrad);
        }
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
    }

    void LeviaLookAndFeel::drawAmberJewelLamp(juce::Graphics& g, float cx, float cy, float radius, bool isOn)
    {
        // 1. Ambient warm amber glow cast onto the surrounding cream faceplate when ON
        if (isOn)
        {
            const float haloR = radius * 2.35f;
            juce::ColourGradient halo(Palette::amberMid.withAlpha(0.24f), cx, cy,
                                      Palette::amberMid.withAlpha(0.0f),  cx + haloR, cy, true);
            g.setGradientFill(halo);
            g.fillEllipse(cx - haloR, cy - haloR, haloR * 2.0f, haloR * 2.0f);
        }

        // 2. Soft physical shadow beneath chrome pilot bezel
        drawSoftCircularShadow(g, cx, cy, radius * 1.03f, 0.88f, 1.05f);

        // 3. Machined Polished Chrome Bezel Ring
        juce::ColourGradient chromeGrad(juce::Colour(0xFFF3F1EC), cx - radius * 0.7f, cy - radius * 0.7f,
                                        juce::Colour(0xFF47443F), cx + radius * 0.75f, cy + radius * 0.75f, false);
        chromeGrad.addColour(0.45, juce::Colour(0xFFA9A59D));
        chromeGrad.addColour(0.70, juce::Colour(0xFFE0DDD5));
        g.setGradientFill(chromeGrad);
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        // Recessed inner chrome lip
        const float innerBezelR = radius * 0.82f;
        juce::ColourGradient innerLip(juce::Colour(0xFF3A2412), cx - innerBezelR, cy - innerBezelR,
                                      juce::Colour(0xFFD9C7A3), cx + innerBezelR, cy + innerBezelR, false);
        g.setGradientFill(innerLip);
        g.fillEllipse(cx - innerBezelR, cy - innerBezelR, innerBezelR * 2.0f, innerBezelR * 2.0f);

        // 4. Faceted Glowing Amber Glass Jewel Dome (rich incandescent fiery orange-amber)
        const float jewelR = radius * 0.74f;
        if (isOn)
        {
            juce::ColourGradient jewelGrad(Palette::amberHot,            cx - jewelR * 0.08f, cy - jewelR * 0.06f,
                                           juce::Colour(0xFF6B2102),     cx + jewelR * 0.96f, cy + jewelR * 0.96f, true);
            jewelGrad.addColour(0.24, juce::Colour(0xFFFFD863));
            jewelGrad.addColour(0.55, juce::Colour(0xFFE87E0C));
            jewelGrad.addColour(0.82, juce::Colour(0xFFB34404));
            g.setGradientFill(jewelGrad);
        }
        else
        {
            juce::ColourGradient jewelGrad(juce::Colour(0xFF7B4A16), cx - jewelR * 0.15f, cy - jewelR * 0.15f,
                                           juce::Colour(0xFF321B06), cx + jewelR * 0.95f, cy + jewelR * 0.95f, true);
            g.setGradientFill(jewelGrad);
        }
        g.fillEllipse(cx - jewelR, cy - jewelR, jewelR * 2.0f, jewelR * 2.0f);

        // Subtle diamond-cut jewel facets inside the glass dome
        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addEllipse(cx - jewelR, cy - jewelR, jewelR * 2.0f, jewelR * 2.0f);
            g.reduceClipRegion(clip);

            constexpr int kFacets = 12;
            for (int i = 0; i < kFacets; ++i)
            {
                const float a0 = static_cast<float>(i) * juce::MathConstants<float>::twoPi / static_cast<float>(kFacets);
                const float a1 = a0 + juce::MathConstants<float>::twoPi / static_cast<float>(kFacets);
                juce::Path facet;
                facet.startNewSubPath(cx, cy);
                facet.lineTo(cx + jewelR * std::cos(a0), cy + jewelR * std::sin(a0));
                facet.lineTo(cx + jewelR * std::cos(a1), cy + jewelR * std::sin(a1));
                facet.closeSubPath();
                g.setColour(((i & 1) == 0 ? juce::Colours::white : juce::Colour(0xFF5A1D02))
                                .withAlpha(isOn ? 0.13f : 0.08f));
                g.fillPath(facet);
            }

            // Glass specular dome highlight (top-left light source)
            const float specR = jewelR * 0.36f;
            juce::ColourGradient spec(juce::Colours::white.withAlpha(isOn ? 0.72f : 0.34f),
                                      cx - jewelR * 0.30f, cy - jewelR * 0.32f,
                                      juce::Colours::white.withAlpha(0.0f),
                                      cx + jewelR * 0.15f, cy + jewelR * 0.15f, true);
            g.setGradientFill(spec);
            g.fillEllipse(cx - jewelR * 0.56f, cy - jewelR * 0.56f, specR * 2.2f, specR * 1.7f);
        }
    }
} // namespace LeviaUI
