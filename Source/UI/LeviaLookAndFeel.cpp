#include "LeviaLookAndFeel.h"
#include "LeviaFontData.h"
#include <cmath>
#include <algorithm>
#include <vector>

namespace LeviaUI
{
    // Lifetime-managed shared cache of embedded Typefaces, Gaussian shadow stamps, and brushed metal knob discs.
    // Owned via juce::SharedResourcePointer on LeviaLookAndFeel: automatically releases ALL OS graphics/font
    // handles immediately when the last editor closes (strictly BEFORE DLL_PROCESS_DETACH / shutdownJuce_GUI),
    // preventing Windows Loader-Lock / Direct2D / DirectWrite deadlocks and freezes when closing a DAW.
    struct LeviaLookAndFeel::SharedRenderResources
    {
        juce::Typeface::Ptr boldTypeface;
        juce::Typeface::Ptr regularTypeface;

        juce::CriticalSection cacheLock;
        std::unordered_map<int64_t, juce::Image> shadowCache;
        std::unordered_map<int64_t, juce::Image> metalDiscCache;

        SharedRenderResources()
        {
            boldTypeface = juce::Typeface::createSystemTypefaceFor(LeviaFontData::OutfitSemiBold_ttf,
                                                                   LeviaFontData::OutfitSemiBold_ttfSize);
            regularTypeface = juce::Typeface::createSystemTypefaceFor(LeviaFontData::OutfitLight_ttf,
                                                                      LeviaFontData::OutfitLight_ttfSize);
        }

        ~SharedRenderResources()
        {
            const juce::ScopedLock sl(cacheLock);
            shadowCache.clear();
            metalDiscCache.clear();
            boldTypeface    = nullptr;
            regularTypeface = nullptr;
        }
    };

    namespace
    {
        // High-speed 3-pass separable box blur operating purely on contiguous single-channel alpha buffers
        // (~20x faster than per-pixel BitmapData::getPixelColour/setPixelColour and zero GPU readback stalls).
        void blurAlphaImage(juce::Image& img, int radius, uint8_t rgbR = 14, uint8_t rgbG = 11, uint8_t rgbB = 9)
        {
            if (radius <= 0)
                return;

            const int w = img.getWidth();
            const int h = img.getHeight();
            if (w <= 1 || h <= 1)
                return;

            const size_t total = static_cast<size_t>(w) * static_cast<size_t>(h);
            std::vector<uint8_t> src(total, 0);
            std::vector<uint8_t> tmp(total, 0);

            {
                juce::Image::BitmapData data(img, juce::Image::BitmapData::readOnly);
                const int pixStride = data.pixelStride;
                for (int y = 0; y < h; ++y)
                {
                    const uint8_t* row = data.getLinePointer(y);
                    uint8_t* dstRow    = src.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
                    for (int x = 0; x < w; ++x)
                    {
                        const auto* p = reinterpret_cast<const juce::PixelARGB*>(row + x * pixStride);
                        dstRow[x] = p->getAlpha();
                    }
                }
            }

            const int diam = radius * 2 + 1;
            const int invScale = (1 << 16) / diam; // fast fixed-point division

            auto passHorizontal = [&](const std::vector<uint8_t>& in, std::vector<uint8_t>& out)
            {
                for (int y = 0; y < h; ++y)
                {
                    const uint8_t* inRow = in.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
                    uint8_t* outRow      = out.data() + static_cast<size_t>(y) * static_cast<size_t>(w);

                    int sum = 0;
                    for (int k = -radius; k <= radius; ++k)
                        sum += inRow[std::clamp(k, 0, w - 1)];

                    for (int x = 0; x < w; ++x)
                    {
                        outRow[x] = static_cast<uint8_t>(std::min(255, (sum * invScale + (1 << 15)) >> 16));
                        const int outIdx = std::max(0, x - radius);
                        const int inIdx  = std::min(w - 1, x + radius + 1);
                        sum += static_cast<int>(inRow[inIdx]) - static_cast<int>(inRow[outIdx]);
                    }
                }
            };

            auto passVertical = [&](const std::vector<uint8_t>& in, std::vector<uint8_t>& out)
            {
                for (int x = 0; x < w; ++x)
                {
                    int sum = 0;
                    for (int k = -radius; k <= radius; ++k)
                        sum += in[static_cast<size_t>(std::clamp(k, 0, h - 1)) * static_cast<size_t>(w) + static_cast<size_t>(x)];

                    for (int y = 0; y < h; ++y)
                    {
                        out[static_cast<size_t>(y) * static_cast<size_t>(w) + static_cast<size_t>(x)]
                            = static_cast<uint8_t>(std::min(255, (sum * invScale + (1 << 15)) >> 16));
                        const int outIdx = std::max(0, y - radius);
                        const int inIdx  = std::min(h - 1, y + radius + 1);
                        sum += static_cast<int>(in[static_cast<size_t>(inIdx) * static_cast<size_t>(w) + static_cast<size_t>(x)])
                             - static_cast<int>(in[static_cast<size_t>(outIdx) * static_cast<size_t>(w) + static_cast<size_t>(x)]);
                    }
                }
            };

            // 3 passes of separable box blur converge tightly to a smooth Gaussian
            for (int p = 0; p < 3; ++p)
            {
                passHorizontal(src, tmp);
                passVertical(tmp, src);
            }

            {
                juce::Image::BitmapData data(img, juce::Image::BitmapData::writeOnly);
                const int pixStride = data.pixelStride;
                for (int y = 0; y < h; ++y)
                {
                    uint8_t* row          = data.getLinePointer(y);
                    const uint8_t* srcRow = src.data() + static_cast<size_t>(y) * static_cast<size_t>(w);
                    for (int x = 0; x < w; ++x)
                    {
                        const uint8_t a = srcRow[x];
                        auto* p = reinterpret_cast<juce::PixelARGB*>(row + x * pixStride);
                        // PixelARGB expects premultiplied channels
                        const uint8_t pr = static_cast<uint8_t>((static_cast<int>(rgbR) * a + 127) / 255);
                        const uint8_t pg = static_cast<uint8_t>((static_cast<int>(rgbG) * a + 127) / 255);
                        const uint8_t pb = static_cast<uint8_t>((static_cast<int>(rgbB) * a + 127) / 255);
                        p->setARGB(a, pr, pg, pb);
                    }
                }
            }
        }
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

    LeviaLookAndFeel::~LeviaLookAndFeel() = default;

    juce::Font LeviaLookAndFeel::makeHardwareFont(float heightPx, bool bold)
    {
        juce::SharedResourcePointer<SharedRenderResources> res;
        auto tf = bold ? res->boldTypeface : res->regularTypeface;
        if (tf != nullptr)
            return juce::Font(juce::FontOptions(tf).withHeight(heightPx));

        auto opts = juce::FontOptions(juce::Font::getDefaultSansSerifFontName(), heightPx,
                                      bold ? juce::Font::bold : juce::Font::plain);
        return juce::Font(opts);
    }

    juce::Image LeviaLookAndFeel::getOrCreateShadowStamp(int radiusPx, float heightScale, float maxExtentFactor)
    {
        const int quantR = std::clamp(radiusPx, 4, 320);
        const int quantH = std::clamp(static_cast<int>(std::lround(heightScale * 20.0f)), 4, 60);
        const int quantE = std::clamp(static_cast<int>(std::lround(maxExtentFactor * 50.0f)), 55, 110);
        const int64_t key = (static_cast<int64_t>(quantR) << 24)
                          | (static_cast<int64_t>(quantH) << 12)
                          | static_cast<int64_t>(quantE);

        juce::SharedResourcePointer<SharedRenderResources> res;
        {
            const juce::ScopedLock sl(res->cacheLock);
            auto it = res->shadowCache.find(key);
            if (it != res->shadowCache.end())
                return it->second;
        }

        const float r   = static_cast<float>(quantR);
        const float hs  = static_cast<float>(quantH) / 20.0f;
        const float ext = static_cast<float>(quantE) / 50.0f;

        // Strictly bounded software stamp so circular penumbra NEVER clips at component bounding boxes
        // and never triggers Direct2D GPU staging/readback overhead on Windows.
        const int halfSize = std::max(quantR + 6, static_cast<int>(std::floor(r * ext)));
        const int size     = halfSize * 2;
        const float cx     = static_cast<float>(halfSize);
        const float cy     = static_cast<float>(halfSize);
        const float availPad = std::max(2.0f, static_cast<float>(halfSize) - r);

        const juce::SoftwareImageType swType;
        juce::Image stamp(juce::Image::ARGB, size, size, true, swType);

        // Layer 3: Wide diffused penumbra cast softly downward from overhead studio ceiling softbox
        {
            juce::Image penumbra(juce::Image::ARGB, size, size, true, swType);
            juce::Graphics pg(penumbra);
            pg.setColour(juce::Colour::fromRGBA(14, 11, 9, 64));
            const float ox   = std::min(availPad * 0.14f, r * 0.045f * hs);
            const float oy   = std::min(availPad * 0.34f, r * 0.19f * hs);
            const float pRad = r * 1.01f;
            pg.fillEllipse(cx - pRad + ox, cy - pRad + oy, pRad * 2.0f, pRad * 2.0f);
            const int blurR = std::max(1, static_cast<int>(std::min(availPad * 0.24f, r * 0.16f * hs)));
            blurAlphaImage(penumbra, blurR, 14, 11, 9);

            juce::Graphics sg(stamp);
            sg.drawImageAt(penumbra, 0, 0);
        }

        // Layer 2: Rich medium directional umbra deepening the shadowed underside
        {
            juce::Image umbra(juce::Image::ARGB, size, size, true, swType);
            juce::Graphics ug(umbra);
            ug.setColour(juce::Colour::fromRGBA(12, 10, 8, 104));
            const float ox = std::min(availPad * 0.08f, r * 0.025f * hs);
            const float oy = std::min(availPad * 0.22f, r * 0.115f * hs);
            ug.fillEllipse(cx - r * 0.995f + ox, cy - r * 0.995f + oy, r * 1.99f, r * 1.99f);
            const int blurR = std::max(1, static_cast<int>(std::min(availPad * 0.15f, r * 0.09f * hs)));
            blurAlphaImage(umbra, blurR, 12, 10, 8);

            juce::Graphics sg(stamp);
            sg.drawImageAt(umbra, 0, 0);
        }

        // Layer 1: Deep tight contact ambient occlusion grounding the hardware cleanly to the faceplate
        {
            juce::Image ao(juce::Image::ARGB, size, size, true, swType);
            juce::Graphics ag(ao);
            ag.setColour(juce::Colour::fromRGBA(9, 7, 6, 146));
            const float ox = r * 0.010f * hs;
            const float oy = std::min(availPad * 0.09f, r * 0.042f * hs);
            ag.fillEllipse(cx - r * 0.99f + ox, cy - r * 0.99f + oy, r * 1.98f, r * 1.98f);
            blurAlphaImage(ao, std::max(1, static_cast<int>(std::min(availPad * 0.08f, r * 0.042f))), 9, 7, 6);

            juce::Graphics sg(stamp);
            sg.drawImageAt(ao, 0, 0);
        }

        // Smooth quintic circular radial feather guaranteeing exact zero alpha well before square stamp border
        {
            juce::Image::BitmapData sd(stamp, juce::Image::BitmapData::readWrite);
            const int pixStride    = sd.pixelStride;
            const float rFadeStart = static_cast<float>(halfSize) * 0.72f;
            const float rFadeEnd   = static_cast<float>(halfSize) * 0.96f;
            const float rFadeStart2 = rFadeStart * rFadeStart;
            const float invSpan    = 1.0f / std::max(1.0f, rFadeEnd - rFadeStart);

            for (int y = 0; y < size; ++y)
            {
                const float dy  = static_cast<float>(y) + 0.5f - cy;
                const float dy2 = dy * dy;
                uint8_t* row    = sd.getLinePointer(y);
                for (int x = 0; x < size; ++x)
                {
                    const float dx = static_cast<float>(x) + 0.5f - cx;
                    const float d2 = dx * dx + dy2;
                    if (d2 > rFadeStart2)
                    {
                        auto* p = reinterpret_cast<juce::PixelARGB*>(row + x * pixStride);
                        const uint8_t oldA = p->getAlpha();
                        if (oldA > 0)
                        {
                            const float d = std::sqrt(d2);
                            const float t = std::clamp((rFadeEnd - d) * invSpan, 0.0f, 1.0f);
                            const float w = t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); // C2 quintic smoothstep
                            p->setARGB(static_cast<uint8_t>(std::lround(static_cast<float>(oldA) * w)),
                                       static_cast<uint8_t>(std::lround(static_cast<float>(p->getRed()) * w)),
                                       static_cast<uint8_t>(std::lround(static_cast<float>(p->getGreen()) * w)),
                                       static_cast<uint8_t>(std::lround(static_cast<float>(p->getBlue()) * w)));
                        }
                    }
                }
            }
        }

        const juce::ScopedLock sl(res->cacheLock);
        if (res->shadowCache.size() > 48)
            res->shadowCache.clear();
        res->shadowCache.emplace(key, stamp);
        return stamp;
    }

    juce::Image LeviaLookAndFeel::getOrCreateBrushedMetalDisc(int radiusPx, bool addLatheGrooves, bool darkMetal)
    {
        const int quantR = std::clamp(radiusPx, 6, 320);
        const int64_t key = (static_cast<int64_t>(quantR) << 2)
                          | (addLatheGrooves ? 2 : 0)
                          | (darkMetal ? 1 : 0);

        juce::SharedResourcePointer<SharedRenderResources> res;
        {
            const juce::ScopedLock sl(res->cacheLock);
            auto it = res->metalDiscCache.find(key);
            if (it != res->metalDiscCache.end())
                return it->second;
        }

        const int pad    = 2;
        const int size   = quantR * 2 + pad * 2;
        const float cx   = static_cast<float>(size) * 0.5f;
        const float cy   = static_cast<float>(size) * 0.5f;
        const float radius = static_cast<float>(quantR);

        juce::Image disc(juce::Image::ARGB, size, size, true, juce::SoftwareImageType());
        {
            juce::Graphics g(disc);

            juce::Path clip;
            clip.addEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
            g.reduceClipRegion(clip);

            // Base brushed metallic fill
            g.setColour(darkMetal ? juce::Colour(0xFF474542) : Palette::aluMid);
            g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

            // Anisotropic conical reflection aligned to overhead studio ceiling softbox
            constexpr int kWedges = 72;
            constexpr float kLightAngle = -1.80f;
            const float dTheta = juce::MathConstants<float>::twoPi / static_cast<float>(kWedges);
            const float drawR  = radius * 1.08f;

            for (int i = 0; i < kWedges; ++i)
            {
                const float a0  = static_cast<float>(i) * dTheta;
                const float a1  = a0 + dTheta * 1.15f;
                const float mid = 0.5f * (a0 + a1);

                const float lobe = 0.5f + 0.5f * std::cos(2.0f * (mid - kLightAngle));
                const float dir  = 0.5f + 0.5f * std::cos(mid - kLightAngle);
                const float lum  = darkMetal
                    ? std::clamp(0.15f + 0.25f * std::pow(lobe, 1.35f) + 0.11f * dir, 0.11f, 0.53f)
                    : std::clamp(0.45f + 0.37f * std::pow(lobe, 1.35f) + 0.15f * dir, 0.38f, 0.97f);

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

            // Smooth overhead radial dome shading with richer darker lower edge
            juce::ColourGradient dome(juce::Colours::white.withAlpha(darkMetal ? 0.15f : 0.20f), cx - radius * 0.08f, cy - radius * 0.40f,
                                      juce::Colours::black.withAlpha(darkMetal ? 0.34f : 0.22f), cx + radius * 0.10f, cy + radius * 1.15f, true);
            dome.addColour(0.55, juce::Colours::transparentBlack);
            g.setGradientFill(dome);
            g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

            // Fine concentric lathe micro-grooves
            if (addLatheGrooves && radius >= 12.0f)
            {
                const float step = std::max(1.30f, radius / 20.0f);
                for (float gr = step * 1.5f; gr < radius * 0.96f; gr += step)
                {
                    const float alpha = ((static_cast<int>(gr * 3.0f) & 1) == 0)
                                            ? (darkMetal ? 0.060f : 0.042f)
                                            : (darkMetal ? 0.036f : 0.025f);
                    g.setColour(((static_cast<int>(gr * 2.0f) & 1) == 0 ? juce::Colours::black : juce::Colours::white)
                                    .withAlpha(alpha));
                    g.drawEllipse(cx - gr, cy - gr, gr * 2.0f, gr * 2.0f, 0.65f);
                }
            }

            // Smooth overhead-lit machined metallic rim highlight
            juce::ColourGradient rimGrad(juce::Colours::white.withAlpha(darkMetal ? 0.40f : 0.84f), cx - radius * 0.15f, cy - radius,
                                         juce::Colour(darkMetal ? 0xFF141312 : 0xFF474541).withAlpha(0.86f), cx + radius * 0.15f, cy + radius, false);
            g.setGradientFill(rimGrad);
            g.drawEllipse(cx - radius + 0.9f, cy - radius + 0.9f,
                          (radius - 0.9f) * 2.0f, (radius - 0.9f) * 2.0f,
                          std::max(1.1f, radius * 0.055f));

            // Crisp studio light reflection arc along the high chamfered rim (~10:30 - 12:30)
            juce::Path highGlint;
            const float glintR = radius - std::max(1.1f, radius * 0.035f);
            highGlint.addCentredArc(cx, cy, glintR, glintR, 0.0f,
                                    juce::degreesToRadians(-52.0f), juce::degreesToRadians(18.0f), true);
            juce::ColourGradient glintGrad(juce::Colour(0xFFFFFCF5).withAlpha(darkMetal ? 0.50f : 0.82f),
                                           cx - glintR * 0.30f, cy - glintR * 0.92f,
                                           juce::Colours::transparentWhite,
                                           cx + glintR * 0.55f, cy - glintR * 0.25f, true);
            g.setGradientFill(glintGrad);
            g.strokePath(highGlint, juce::PathStrokeType(std::max(1.0f, radius * 0.038f),
                                                         juce::PathStrokeType::curved,
                                                         juce::PathStrokeType::rounded));
        }

        const juce::ScopedLock sl(res->cacheLock);
        if (res->metalDiscCache.size() > 32)
            res->metalDiscCache.clear();
        res->metalDiscCache.emplace(key, disc);
        return disc;
    }

    void LeviaLookAndFeel::renderBrushedMetalLighting(juce::Image& target,
                                                      bool darkFaceplate,
                                                      bool isLowerDrawer)
    {
        const int W = target.getWidth();
        const int H = target.getHeight();
        if (W <= 0 || H <= 0)
            return;

        juce::Image::BitmapData dst(target, juce::Image::BitmapData::writeOnly);

        // True physical aspect-ratio reference height (matches 1344:468 main faceplate proportion)
        // Ensures isotropic, sweeping elliptical studio ceiling-light contours with ZERO rectangular distortion or edge seams!
        const float hRef   = std::max(1.0f, static_cast<float>(W) / (1344.0f / 468.0f));
        const float invRef = 1.0f / hRef;
        const float halfW  = static_cast<float>(W) * 0.5f;
        const float invW   = 1.0f / static_cast<float>(W);

        // Precompute continuous per-row fine anodized brushed grain & phase
        std::vector<float> rowGrain(static_cast<size_t>(H));
        std::vector<float> rowPhase(static_cast<size_t>(H));
        for (int y = 0; y < H; ++y)
        {
            uint32_t h1 = static_cast<uint32_t>(y + 17) * 2654435761u;
            h1 ^= (h1 >> 15);
            h1 *= 2246822519u;
            h1 ^= (h1 >> 13);
            const float r1 = (static_cast<float>(h1 & 0xFFFFu) / 32767.5f) - 1.0f;
            const float r2 = (static_cast<float>((h1 >> 16) & 0xFFFFu) / 32767.5f) - 1.0f;
            rowGrain[static_cast<size_t>(y)] = 0.62f * r1 + 0.38f * r2;
            rowPhase[static_cast<size_t>(y)] = static_cast<float>(h1 & 0xFFu) * (6.2831853f / 256.0f);
        }

        // Precompute smooth horizontal terms once per column (ZERO hard edge strips / ZERO creases!)
        std::vector<float> colEx2(static_cast<size_t>(W));
        std::vector<float> colSpecX(static_cast<size_t>(W));
        std::vector<float> colVigX2(static_cast<size_t>(W));
        std::vector<float> colMod1Sin(static_cast<size_t>(W));
        std::vector<float> colMod1Cos(static_cast<size_t>(W));
        std::vector<float> colMod2Cos(static_cast<size_t>(W));

        for (int x = 0; x < W; ++x)
        {
            const float px = (static_cast<float>(x) + 0.5f - halfW) * invRef;
            const float ex = px / 1.32f;
            colEx2[static_cast<size_t>(x)] = ex * ex;

            const float sx = px / 0.88f;
            colSpecX[static_cast<size_t>(x)] = std::exp(-0.5f * sx * sx);

            const float vx = px / 1.60f;
            colVigX2[static_cast<size_t>(x)] = vx * vx;

            const float u = (static_cast<float>(x) + 0.5f) * invW;
            colMod1Sin[static_cast<size_t>(x)] = std::sin(u * 23.0f);
            colMod1Cos[static_cast<size_t>(x)] = std::cos(u * 23.0f);
            colMod2Cos[static_cast<size_t>(x)] = std::cos(u * 41.0f + 1.3f);
        }

        const float maxPx    = halfW * invRef;
        const float maxPy    = static_cast<float>(H) * invRef;
        const float yShift   = isLowerDrawer ? 0.42f : 0.28f;
        const float yScale   = isLowerDrawer ? 0.92f : 1.06f;
        const float kFalloff = isLowerDrawer ? 0.62f : 0.58f;

        const float eyTop  = yShift / yScale;
        const float eyBot  = (maxPy + yShift) / yScale;
        const float exEdge = maxPx / 1.32f;

        const float domeMax  = std::pow(1.0f / (1.0f + kFalloff * (eyTop * eyTop)), 1.38f);
        const float domeMin  = std::pow(1.0f / (1.0f + kFalloff * (exEdge * exEdge + eyBot * eyBot)), 1.38f);
        const float invRange = 1.0f / std::max(0.001f, domeMax - domeMin);

        // Rich, silky studio ceiling lighting with deeper velvety dark corners on both cream & dark faceplates
        const float loR = darkFaceplate ?  21.0f : 138.0f;
        const float loG = darkFaceplate ?  19.5f : 132.0f;
        const float loB = darkFaceplate ?  17.5f : 121.0f;

        const float hiR = darkFaceplate ?  68.0f : 235.0f;
        const float hiG = darkFaceplate ?  64.5f : 231.0f;
        const float hiB = darkFaceplate ?  59.0f : 221.0f;

        const float specR = darkFaceplate ? 11.5f : 12.5f;
        const float specG = darkFaceplate ? 10.8f : 12.0f;
        const float specB = darkFaceplate ?  9.5f : 10.5f;

        const float grainAmp = darkFaceplate ? 1.35f : 1.30f;

        for (int y = 0; y < H; ++y)
        {
            const float py  = (static_cast<float>(y) + 0.5f) * invRef;
            const float ey  = (py + yShift) / yScale;
            const float ey2 = ey * ey;

            const float sy    = (py - (isLowerDrawer ? 0.14f : 0.06f)) / (isLowerDrawer ? 0.46f : 0.52f);
            const float specY = std::exp(-0.5f * sy * sy);

            const float vy   = (py - (isLowerDrawer ? 0.18f : 0.25f)) / (isLowerDrawer ? 1.12f : 1.35f);
            const float vy2  = vy * vy;

            float seamAO = 1.0f;
            if (isLowerDrawer)
            {
                const float yPx = static_cast<float>(y);
                seamAO = 1.0f - 0.28f * std::exp(-yPx / std::max(7.0f, static_cast<float>(H) * 0.080f));
            }

            const float gBase = rowGrain[static_cast<size_t>(y)];
            const float phase = rowPhase[static_cast<size_t>(y)];
            const float pCos  = std::cos(phase);
            const float pSin  = std::sin(phase);

            uint8_t* rowPtr = dst.getLinePointer(y);
            const int pixStride = dst.pixelStride;

            uint32_t rng = static_cast<uint32_t>(y + 1) * 747796405u + 2891336453u;

            for (int x = 0; x < W; ++x)
            {
                const float r2   = colEx2[static_cast<size_t>(x)] + ey2;
                const float dome = std::pow(1.0f / (1.0f + kFalloff * r2), 1.38f);
                const float L    = std::clamp((dome - domeMin) * invRange, 0.0f, 1.0f);
                const float Ls   = std::pow(L, 0.92f);

                const float vr2 = colVigX2[static_cast<size_t>(x)] + vy2;
                const float vig = (1.0f - (darkFaceplate ? 0.17f : 0.15f) * (1.0f - std::exp(-0.85f * vr2))) * seamAO;

                const float spec = colSpecX[static_cast<size_t>(x)] * specY;

                const float mod1 = colMod1Cos[static_cast<size_t>(x)] * pCos - colMod1Sin[static_cast<size_t>(x)] * pSin;
                const float streakMod = 0.78f + 0.14f * mod1 + 0.08f * colMod2Cos[static_cast<size_t>(x)];
                const float grain = gBase * streakMod * grainAmp;

                rng = rng * 1664525u + 1013904223u;
                const float d1 = static_cast<float>((rng >> 16) & 0xFFu) * (1.0f / 255.0f);
                const float d2 = static_cast<float>((rng >> 24) & 0xFFu) * (1.0f / 255.0f);
                const float dither = (d1 - d2) * 0.85f;

                const float rF = ((loR + (hiR - loR) * Ls + specR * spec) * vig) + grain + dither;
                const float gF = ((loG + (hiG - loG) * Ls + specG * spec) * vig) + grain + dither;
                const float bF = ((loB + (hiB - loB) * Ls + specB * spec) * vig) + grain + dither;

                const uint8_t r8 = static_cast<uint8_t>(std::clamp(static_cast<int>(rF + 0.5f), 0, 255));
                const uint8_t g8 = static_cast<uint8_t>(std::clamp(static_cast<int>(gF + 0.5f), 0, 255));
                const uint8_t b8 = static_cast<uint8_t>(std::clamp(static_cast<int>(bF + 0.5f), 0, 255));

                auto* p = reinterpret_cast<juce::PixelARGB*>(rowPtr + x * pixStride);
                p->setARGB(255, r8, g8, b8);
            }
        }
    }

    void LeviaLookAndFeel::drawSoftCircularShadow(juce::Graphics& g,
                                                  float cx, float cy, float radius,
                                                  float intensity,
                                                  float heightScale,
                                                  float maxExtentFactor)
    {
        const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.0f, 3.0f);
        const int radiusPx = std::max(4, static_cast<int>(std::lround(radius * scale)));
        const juce::Image stamp = getOrCreateShadowStamp(radiusPx, heightScale, maxExtentFactor);

        const float logicalW = static_cast<float>(stamp.getWidth()) / scale;
        const float logicalH = static_cast<float>(stamp.getHeight()) / scale;

        juce::Graphics::ScopedSaveState ss(g);
        g.setOpacity(std::clamp(intensity, 0.0f, 1.0f));
        g.drawImage(stamp,
                    juce::Rectangle<float>(cx - logicalW * 0.5f, cy - logicalH * 0.5f, logicalW, logicalH),
                    juce::RectanglePlacement::stretchToFit);
    }

    void LeviaLookAndFeel::drawSoftRoundedRectShadow(juce::Graphics& g,
                                                     juce::Rectangle<float> rect,
                                                     float cornerRadius,
                                                     float intensity,
                                                     float blurRadius,
                                                     float offsetX,
                                                     float offsetY)
    {
        if (rect.isEmpty() || intensity <= 0.001f)
            return;

        const float pad = std::ceil(blurRadius * 2.8f + std::max(std::abs(offsetX), std::abs(offsetY)) + 4.0f);
        const int imgW  = std::max(4, static_cast<int>(std::ceil(rect.getWidth()  + pad * 2.0f)));
        const int imgH  = std::max(4, static_cast<int>(std::ceil(rect.getHeight() + pad * 2.0f)));

        const juce::SoftwareImageType swType;
        juce::Image shImg(juce::Image::ARGB, imgW, imgH, true, swType);
        {
            juce::Graphics sg(shImg);
            const uint8_t a = static_cast<uint8_t>(std::clamp(static_cast<int>(intensity * 190.0f), 0, 255));
            sg.setColour(juce::Colour::fromRGBA(14, 10, 8, a));
            sg.fillRoundedRectangle(pad + offsetX, pad + offsetY, rect.getWidth(), rect.getHeight(), cornerRadius);
        }
        blurAlphaImage(shImg, std::max(1, static_cast<int>(std::lround(blurRadius))), 14, 10, 8);

        juce::Image aoImg(juce::Image::ARGB, imgW, imgH, true, swType);
        {
            juce::Graphics ag(aoImg);
            const uint8_t a = static_cast<uint8_t>(std::clamp(static_cast<int>(intensity * 145.0f), 0, 255));
            ag.setColour(juce::Colour::fromRGBA(10, 7, 6, a));
            ag.fillRoundedRectangle(pad + offsetX * 0.25f, pad + offsetY * 0.35f,
                                    rect.getWidth(), rect.getHeight(), cornerRadius);
        }
        blurAlphaImage(aoImg, std::max(1, static_cast<int>(std::lround(blurRadius * 0.35f))), 10, 7, 6);

        const juce::Rectangle<float> dest(rect.getX() - pad, rect.getY() - pad,
                                          static_cast<float>(imgW), static_cast<float>(imgH));
        g.drawImage(shImg, dest, juce::RectanglePlacement::stretchToFit);
        g.drawImage(aoImg, dest, juce::RectanglePlacement::stretchToFit);
    }

    void LeviaLookAndFeel::drawSoftPathShadow(juce::Graphics& g,
                                              const juce::Path& path,
                                              float intensity,
                                              float blurRadius,
                                              float offsetX,
                                              float offsetY)
    {
        const auto bounds = path.getBounds();
        if (bounds.isEmpty() || intensity <= 0.001f)
            return;

        const float pad = std::ceil(blurRadius * 2.8f + std::max(std::abs(offsetX), std::abs(offsetY)) + 4.0f);
        const int imgW  = std::max(4, static_cast<int>(std::ceil(bounds.getWidth()  + pad * 2.0f)));
        const int imgH  = std::max(4, static_cast<int>(std::ceil(bounds.getHeight() + pad * 2.0f)));

        const float tx = pad - bounds.getX();
        const float ty = pad - bounds.getY();

        const juce::SoftwareImageType swType;
        juce::Image shImg(juce::Image::ARGB, imgW, imgH, true, swType);
        {
            juce::Graphics sg(shImg);
            juce::Path shifted = path;
            shifted.applyTransform(juce::AffineTransform::translation(tx + offsetX, ty + offsetY));
            const uint8_t a = static_cast<uint8_t>(std::clamp(static_cast<int>(intensity * 185.0f), 0, 255));
            sg.setColour(juce::Colour::fromRGBA(12, 8, 7, a));
            sg.fillPath(shifted);
        }
        blurAlphaImage(shImg, std::max(1, static_cast<int>(std::lround(blurRadius))), 12, 8, 7);

        juce::Image aoImg(juce::Image::ARGB, imgW, imgH, true, swType);
        {
            juce::Graphics ag(aoImg);
            juce::Path shifted = path;
            shifted.applyTransform(juce::AffineTransform::translation(tx + offsetX * 0.28f, ty + offsetY * 0.35f));
            const uint8_t a = static_cast<uint8_t>(std::clamp(static_cast<int>(intensity * 150.0f), 0, 255));
            ag.setColour(juce::Colour::fromRGBA(10, 6, 5, a));
            ag.fillPath(shifted);
        }
        blurAlphaImage(aoImg, std::max(1, static_cast<int>(std::lround(blurRadius * 0.38f))), 10, 6, 5);

        const juce::Rectangle<float> dest(bounds.getX() - pad, bounds.getY() - pad,
                                          static_cast<float>(imgW), static_cast<float>(imgH));
        g.drawImage(shImg, dest, juce::RectanglePlacement::stretchToFit);
        g.drawImage(aoImg, dest, juce::RectanglePlacement::stretchToFit);
    }

    void LeviaLookAndFeel::drawHighCornerReflection(juce::Graphics& g,
                                                    juce::Rectangle<float> rect,
                                                    float cornerRadius,
                                                    float intensity,
                                                    bool bothTopCorners)
    {
        if (rect.isEmpty() || intensity <= 0.001f)
            return;

        auto r = rect.reduced(0.55f);
        const float cr    = std::min({ cornerRadius, r.getWidth() * 0.45f, r.getHeight() * 0.45f });
        const float spanX = std::min(r.getWidth() * 0.34f, std::clamp(cr * 3.2f, 10.0f, 34.0f));
        const float spanY = std::min(r.getHeight() * 0.34f, std::clamp(cr * 2.4f, 8.0f, 24.0f));

        const juce::Colour glintCol(0xFFFFFBF2);

        // Primary crisp high upper-left corner specular bevel glint (tightly hugs the rounded chamfer, zero foggy blob)
        {
            juce::Path tlArc;
            tlArc.startNewSubPath(r.getX(), r.getY() + spanY);
            tlArc.lineTo(r.getX(), r.getY() + cr);
            tlArc.quadraticTo(r.getX(), r.getY(), r.getX() + cr, r.getY());
            tlArc.lineTo(r.getX() + spanX, r.getY());

            const float peakX = r.getX() + cr * 0.28f;
            const float peakY = r.getY() + cr * 0.28f;
            const float rad   = std::max(spanX, spanY) * 1.02f;
            juce::ColourGradient grad(glintCol.withAlpha(std::clamp(intensity * 1.15f, 0.0f, 0.92f)),
                                      peakX, peakY,
                                      glintCol.withAlpha(0.0f),
                                      peakX + rad, peakY + rad * 0.58f, true);
            grad.addColour(0.32, glintCol.withAlpha(std::clamp(intensity * 0.62f, 0.0f, 0.85f)));
            g.setGradientFill(grad);
            g.strokePath(tlArc, juce::PathStrokeType(1.25f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Tight micro specular pin-bloom right on the corner chamfer (strictly capped <= 9 px radius)
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addRoundedRectangle(r, cr);
            g.reduceClipRegion(clip);
            const float bR = std::clamp(cr * 1.35f, 3.5f, 9.0f);
            juce::ColourGradient bloom(glintCol.withAlpha(intensity * 0.26f),
                                       r.getX() + cr * 0.30f, r.getY() + cr * 0.28f,
                                       glintCol.withAlpha(0.0f),
                                       r.getX() + bR * 1.25f, r.getY() + bR * 1.10f, true);
            g.setGradientFill(bloom);
            g.fillEllipse(r.getX() - bR * 0.35f, r.getY() - bR * 0.35f, bR * 1.8f, bR * 1.5f);
        }

        // Secondary gentler specular glint on the opposite upper-right corner (balanced studio ceiling light)
        if (bothTopCorners && r.getWidth() > 26.0f)
        {
            const float trInt = intensity * 0.58f;
            juce::Path trArc;
            trArc.startNewSubPath(r.getRight() - spanX * 0.82f, r.getY());
            trArc.lineTo(r.getRight() - cr, r.getY());
            trArc.quadraticTo(r.getRight(), r.getY(), r.getRight(), r.getY() + cr);
            trArc.lineTo(r.getRight(), r.getY() + spanY * 0.78f);

            const float peakX = r.getRight() - cr * 0.28f;
            const float peakY = r.getY() + cr * 0.28f;
            const float rad   = std::max(spanX, spanY) * 0.88f;
            juce::ColourGradient grad(glintCol.withAlpha(std::clamp(trInt * 1.10f, 0.0f, 0.80f)),
                                      peakX, peakY,
                                      glintCol.withAlpha(0.0f),
                                      peakX - rad, peakY + rad * 0.58f, true);
            g.setGradientFill(grad);
            g.strokePath(trArc, juce::PathStrokeType(1.10f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void LeviaLookAndFeel::drawConicalBrushedMetal(juce::Graphics& g,
                                                   float cx, float cy, float radius,
                                                   bool addLatheGrooves,
                                                   bool darkMetal)
    {
        const float scale = std::clamp(g.getInternalContext().getPhysicalPixelScaleFactor(), 1.0f, 3.0f);
        const int radiusPx = std::max(6, static_cast<int>(std::lround(radius * scale)));
        const juce::Image disc = getOrCreateBrushedMetalDisc(radiusPx, addLatheGrooves, darkMetal);

        const float logicalW = static_cast<float>(disc.getWidth()) / scale;
        const float logicalH = static_cast<float>(disc.getHeight()) / scale;

        g.drawImage(disc,
                    juce::Rectangle<float>(cx - logicalW * 0.5f, cy - logicalH * 0.5f, logicalW, logicalH),
                    juce::RectanglePlacement::stretchToFit);
    }

    void LeviaLookAndFeel::drawBigSilverKnob(juce::Graphics& g, float cx, float cy, float radius,
                                             float angleRad, bool crimsonSkirt)
    {
        // 1. Unclipped 3-layer overhead-aligned soft drop shadow with deep contact dark spot
        drawSoftCircularShadow(g, cx, cy, radius * 1.005f, 0.96f, 1.10f, 1.54f);

        // 2. Outer Skirt / Collar
        const float skirtR = radius;
        if (crimsonSkirt)
        {
            juce::ColourGradient skirtGrad(Palette::crimsonHighlight, cx - skirtR * 0.14f, cy - skirtR * 0.88f,
                                           Palette::crimsonDark.darker(0.24f), cx + skirtR * 0.14f, cy + skirtR * 0.95f, false);
            skirtGrad.addColour(0.46, Palette::crimsonBase);
            g.setGradientFill(skirtGrad);
            g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

            g.setColour(juce::Colours::black.withAlpha(0.36f));
            g.drawEllipse(cx - skirtR + 0.5f, cy - skirtR + 0.5f, skirtR * 2.0f - 1.0f, skirtR * 2.0f - 1.0f, 1.0f);

            // Subtle upper-left specular reflection arc on crimson skirt chamfer
            juce::Path skGlint;
            skGlint.addCentredArc(cx, cy, skirtR - 1.0f, skirtR - 1.0f, 0.0f,
                                  juce::degreesToRadians(-58.0f), juce::degreesToRadians(12.0f), true);
            juce::ColourGradient skGrad(juce::Colour(0xFFFFF4EE).withAlpha(0.34f), cx - skirtR * 0.35f, cy - skirtR * 0.92f,
                                        juce::Colours::transparentWhite, cx + skirtR * 0.35f, cy - skirtR * 0.35f, true);
            g.setGradientFill(skGrad);
            g.strokePath(skGlint, juce::PathStrokeType(1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            const float grooveR = radius * 0.875f;
            g.setColour(juce::Colour(0xFF240908).withAlpha(0.80f));
            g.fillEllipse(cx - grooveR, cy - grooveR, grooveR * 2.0f, grooveR * 2.0f);
        }
        else
        {
            juce::ColourGradient collarGrad(juce::Colour(0xFF6B6965), cx - skirtR * 0.15f, cy - skirtR * 0.90f,
                                            juce::Colour(0xFF171514), cx + skirtR * 0.15f, cy + skirtR * 0.92f, false);
            g.setGradientFill(collarGrad);
            g.fillEllipse(cx - skirtR * 0.95f, cy - skirtR * 0.95f, skirtR * 1.90f, skirtR * 1.90f);
        }

        // 3. Cached Machined Conical Brushed Silver Aluminum Cap (1 fast image blit!)
        const float capR = crimsonSkirt ? (radius * 0.845f) : (radius * 0.875f);
        drawConicalBrushedMetal(g, cx, cy, capR, true);

        const float innerBevelR = capR * 0.90f;
        juce::ColourGradient innerBevel(juce::Colours::black.withAlpha(0.18f), cx, cy - innerBevelR,
                                        juce::Colours::white.withAlpha(0.34f), cx, cy + innerBevelR, false);
        g.setGradientFill(innerBevel);
        g.drawEllipse(cx - innerBevelR, cy - innerBevelR, innerBevelR * 2.0f, innerBevelR * 2.0f, 1.0f);

        // 4. Recessed Crimson Pointer Groove
        const float dirX = std::sin(angleRad);
        const float dirY = -std::cos(angleRad);
        const float perpX = -dirY;
        const float perpY = dirX;

        const float rStart = capR * 0.08f;
        const float rEnd   = capR * 0.965f;
        const float lineW  = std::max(2.2f, radius * 0.075f);

        g.setColour(juce::Colours::white.withAlpha(0.45f));
        g.drawLine(cx + dirX * rStart + perpX * 0.7f, cy + dirY * rStart + perpY * 0.7f,
                   cx + dirX * rEnd   + perpX * 0.7f, cy + dirY * rEnd   + perpY * 0.7f,
                   lineW + 0.6f);

        g.setColour(Palette::crimsonBase.darker(0.08f));
        g.drawLine(cx + dirX * rStart, cy + dirY * rStart,
                   cx + dirX * rEnd,   cy + dirY * rEnd,
                   lineW);
    }

    void LeviaLookAndFeel::drawCreamPointerKnob(juce::Graphics& g, float cx, float cy, float radius,
                                                float angleRad)
    {
        // Sculpted circular satin-ivory Bakelite rotary knob with velvety overhead ceiling lighting & crisp rim glint
        drawSoftCircularShadow(g, cx, cy, radius * 0.995f, 0.96f, 1.10f, 1.54f);

        const float skirtR = radius * 0.98f;
        juce::ColourGradient skirtGrad(juce::Colour(0xFFF6F2E8), cx - skirtR * 0.08f, cy - skirtR * 0.92f,
                                       juce::Colour(0xFF7D7567), cx + skirtR * 0.10f, cy + skirtR * 0.96f, false);
        skirtGrad.addColour(0.32, juce::Colour(0xFFE4DDD0));
        skirtGrad.addColour(0.64, juce::Colour(0xFFB5ADA0));
        skirtGrad.addColour(0.88, juce::Colour(0xFF888072));
        skirtGrad.addColour(0.98, juce::Colour(0xFF9C9587));
        g.setGradientFill(skirtGrad);
        g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

        juce::ColourGradient outerRim(juce::Colours::white.withAlpha(0.66f), cx - skirtR * 0.06f, cy - skirtR,
                                      juce::Colour(0xFF3E3931).withAlpha(0.58f), cx + skirtR * 0.06f, cy + skirtR, false);
        g.setGradientFill(outerRim);
        g.drawEllipse(cx - skirtR + 0.55f, cy - skirtR + 0.55f,
                      (skirtR - 0.55f) * 2.0f, (skirtR - 0.55f) * 2.0f, 1.0f);

        const float grooveR = radius * 0.858f;
        juce::ColourGradient grooveGrad(juce::Colour(0xFF6B6458).withAlpha(0.55f), cx, cy - grooveR,
                                        juce::Colour(0xFFEDE8DE).withAlpha(0.45f), cx, cy + grooveR, false);
        g.setGradientFill(grooveGrad);
        g.fillEllipse(cx - grooveR, cy - grooveR, grooveR * 2.0f, grooveR * 2.0f);

        const float capR = radius * 0.830f;
        juce::ColourGradient chamferGrad(juce::Colour(0xFFFCF9F2), cx - capR * 0.06f, cy - capR * 0.95f,
                                         juce::Colour(0xFF989082), cx + capR * 0.08f, cy + capR * 0.96f, false);
        chamferGrad.addColour(0.44, juce::Colour(0xFFDDD6C7));
        chamferGrad.addColour(0.76, juce::Colour(0xFFB5ADA0));
        g.setGradientFill(chamferGrad);
        g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

        const float faceR = radius * 0.755f;
        juce::ColourGradient faceGrad(juce::Colour(0xFFFCF9F3), cx - faceR * 0.08f, cy - faceR * 0.45f,
                                      juce::Colour(0xFFAEAA9A).interpolatedWith(juce::Colour(0xFFA79E8D), 0.75f),
                                      cx + faceR * 0.10f, cy + faceR * 1.18f, true);
        faceGrad.addColour(0.35, juce::Colour(0xFFEEE8DC));
        faceGrad.addColour(0.68, juce::Colour(0xFFD2CABB));
        faceGrad.addColour(0.88, juce::Colour(0xFFBCB3A3));
        g.setGradientFill(faceGrad);
        g.fillEllipse(cx - faceR, cy - faceR, faceR * 2.0f, faceR * 2.0f);

        {
            juce::Graphics::ScopedSaveState ss(g);
            juce::Path clip;
            clip.addEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);
            g.reduceClipRegion(clip);

            juce::ColourGradient sheen(juce::Colours::white.withAlpha(0.30f), cx - capR * 0.06f, cy - capR * 0.58f,
                                       juce::Colours::transparentWhite,       cx,                cy + capR * 0.55f, true);
            g.setGradientFill(sheen);
            g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

            juce::ColourGradient lowerShade(juce::Colours::transparentBlack,            cx, cy + capR * 0.15f,
                                            juce::Colour(0xFF3A352D).withAlpha(0.24f),  cx, cy + capR * 1.05f, false);
            g.setGradientFill(lowerShade);
            g.fillEllipse(cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

            if (faceR >= 10.0f)
            {
                const float step = std::max(1.5f, faceR / 14.0f);
                for (float gr = step * 1.5f; gr < faceR * 0.94f; gr += step)
                {
                    g.setColour(((static_cast<int>(gr * 2.0f) & 1) == 0
                                    ? juce::Colour(0xFF5D564B) : juce::Colours::white).withAlpha(0.026f));
                    g.drawEllipse(cx - gr, cy - gr, gr * 2.0f, gr * 2.0f, 0.6f);
                }
            }
        }

        juce::ColourGradient dishRim(juce::Colour(0xFF6B6458).withAlpha(0.20f), cx, cy - faceR,
                                     juce::Colours::white.withAlpha(0.46f),     cx, cy + faceR, false);
        g.setGradientFill(dishRim);
        g.drawEllipse(cx - faceR, cy - faceR, faceR * 2.0f, faceR * 2.0f, 0.8f);

        // Delicate high-rim specular arc reflection catching the studio ceiling softbox
        {
            juce::Path rimGlint;
            const float gR = capR - 0.8f;
            rimGlint.addCentredArc(cx, cy, gR, gR, 0.0f,
                                   juce::degreesToRadians(-50.0f), juce::degreesToRadians(16.0f), true);
            juce::ColourGradient gGrad(juce::Colour(0xFFFFFFFF).withAlpha(0.68f), cx - gR * 0.28f, cy - gR * 0.93f,
                                       juce::Colours::transparentWhite, cx + gR * 0.45f, cy - gR * 0.35f, true);
            g.setGradientFill(gGrad);
            g.strokePath(rimGlint, juce::PathStrokeType(1.1f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Recessed Precision-Milled Crimson Pointer Groove
        const float dirX  = std::sin(angleRad);
        const float dirY  = -std::cos(angleRad);
        const float perpX = -dirY;
        const float perpY = dirX;

        const float rStart = capR * 0.16f;
        const float rEnd   = capR * 0.95f;
        const float indW   = std::max(2.1f, radius * 0.082f);

        g.setColour(juce::Colours::white.withAlpha(0.48f));
        g.drawLine(cx + dirX * rStart + perpX * 0.7f, cy + dirY * rStart + perpY * 0.7f,
                   cx + dirX * rEnd   + perpX * 0.7f, cy + dirY * rEnd   + perpY * 0.7f,
                   indW + 0.5f);

        g.setColour(Palette::crimsonBase.darker(0.08f));
        g.drawLine(cx + dirX * rStart, cy + dirY * rStart,
                   cx + dirX * rEnd,   cy + dirY * rEnd,
                   indW);
    }

    void LeviaLookAndFeel::drawSmallSilverKnob(juce::Graphics& g, float cx, float cy, float radius,
                                               float angleRad, bool /*isToggleMode*/)
    {
        drawSoftCircularShadow(g, cx, cy, radius * 1.00f, 0.94f, 1.08f, 1.54f);

        const float skirtR = radius;
        juce::ColourGradient skirtGrad(juce::Colour(0xFFDAD8D2), cx - skirtR * 0.12f, cy - skirtR * 0.88f,
                                       juce::Colour(0xFF474541), cx + skirtR * 0.12f, cy + skirtR * 0.92f, false);
        g.setGradientFill(skirtGrad);
        g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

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

        const float capR = radius * 0.82f;
        drawConicalBrushedMetal(g, cx, cy, capR, false);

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
        const float wellR = radius * 1.10f;
        juce::ColourGradient wellGrad(juce::Colour(0xFF2F2C28).withAlpha(0.78f), cx, cy - wellR,
                                      juce::Colours::white.withAlpha(0.58f),     cx, cy + wellR, false);
        g.setGradientFill(wellGrad);
        g.fillEllipse(cx - wellR, cy - wellR, wellR * 2.0f, wellR * 2.0f);

        drawSoftCircularShadow(g, cx, cy, radius * 0.95f, 0.58f, 0.65f, 1.48f);
        drawConicalBrushedMetal(g, cx, cy, radius * 0.96f, false);

        const float dirX  = std::sin(angleRad);
        const float dirY  = -std::cos(angleRad);
        const float perpX = -dirY;
        const float perpY = dirX;
        const float slotL = radius * 0.86f;
        const float slotW = std::max(2.2f, radius * 0.22f);

        g.setColour(juce::Colours::white.withAlpha(0.65f));
        g.drawLine(cx - dirX * slotL + perpX * 1.0f, cy - dirY * slotL + perpY * 1.0f,
                   cx + dirX * slotL + perpX * 1.0f, cy + dirY * slotL + perpY * 1.0f,
                   slotW);

        g.setColour(juce::Colour(0xFF3B3935));
        g.drawLine(cx - dirX * slotL, cy - dirY * slotL,
                   cx + dirX * slotL, cy + dirY * slotL,
                   slotW * 0.85f);

        g.setColour(juce::Colour(0xFF1D1C1A));
        g.drawLine(cx - dirX * slotL * 0.92f, cy - dirY * slotL * 0.92f,
                   cx + dirX * slotL * 0.92f, cy + dirY * slotL * 0.92f,
                   slotW * 0.42f);
    }

    void LeviaLookAndFeel::drawCalibrationMiniKnob(juce::Graphics& g, float cx, float cy, float radius,
                                                   float /*sliderPos*/, float /*startAngle*/, float /*endAngle*/, float angleRad,
                                                   bool onCrimsonPlate)
    {
        drawSoftCircularShadow(g, cx, cy, radius * 1.005f, 0.98f, 1.10f, 1.54f);

        const float skirtR = radius;
        if (!onCrimsonPlate)
        {
            juce::ColourGradient skirtGrad(Palette::crimsonDarkHi, cx - skirtR * 0.14f, cy - skirtR * 0.88f,
                                           Palette::crimsonDarkLo.darker(0.28f), cx + skirtR * 0.14f, cy + skirtR * 0.94f, false);
            g.setGradientFill(skirtGrad);
            g.fillEllipse(cx - skirtR, cy - skirtR, skirtR * 2.0f, skirtR * 2.0f);

            g.setColour(juce::Colours::black.withAlpha(0.50f));
            g.drawEllipse(cx - skirtR + 0.5f, cy - skirtR + 0.5f, skirtR * 2.0f - 1.0f, skirtR * 2.0f - 1.0f, 1.0f);

            const float grooveR = radius * 0.865f;
            g.setColour(juce::Colour(0xFF140504).withAlpha(0.88f));
            g.fillEllipse(cx - grooveR, cy - grooveR, grooveR * 2.0f, grooveR * 2.0f);
        }
        else
        {
            juce::ColourGradient collarGrad(juce::Colour(0xFF4B4945), cx - skirtR * 0.14f, cy - skirtR * 0.88f,
                                            juce::Colour(0xFF0E0D0C), cx + skirtR * 0.14f, cy + skirtR * 0.94f, false);
            g.setGradientFill(collarGrad);
            g.fillEllipse(cx - skirtR * 0.96f, cy - skirtR * 0.96f, skirtR * 1.92f, skirtR * 1.92f);
        }

        const float capR = onCrimsonPlate ? (radius * 0.865f) : (radius * 0.830f);
        drawConicalBrushedMetal(g, cx, cy, capR, true, true);

        const float innerBevelR = capR * 0.89f;
        juce::ColourGradient innerBevel(juce::Colours::black.withAlpha(0.36f), cx, cy - innerBevelR,
                                        juce::Colours::white.withAlpha(0.16f), cx, cy + innerBevelR, false);
        g.setGradientFill(innerBevel);
        g.drawEllipse(cx - innerBevelR, cy - innerBevelR, innerBevelR * 2.0f, innerBevelR * 2.0f, 0.95f);

        const float dirX  = std::sin(angleRad);
        const float dirY  = -std::cos(angleRad);
        const float perpX = -dirY;
        const float perpY = dirX;

        const float rStart = capR * 0.08f;
        const float rEnd   = capR * 0.95f;
        const float lineW  = std::max(2.0f, radius * 0.085f);

        g.setColour(juce::Colours::white.withAlpha(0.22f));
        g.drawLine(cx + dirX * rStart + perpX * 0.7f, cy + dirY * rStart + perpY * 0.7f,
                   cx + dirX * rEnd   + perpX * 0.7f, cy + dirY * rEnd   + perpY * 0.7f,
                   lineW + 0.5f);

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

        const float radiusRatio = 0.31f;
        const float radius = std::min(static_cast<float>(width), static_cast<float>(height)) * radiusRatio;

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

        // Subtle tactile hardware drop shadow
        g.setColour(juce::Colours::black.withAlpha(0.36f));
        g.fillRoundedRectangle(bounds.translated(0.6f, 1.6f), 4.0f);

        juce::Colour topCol = toggled ? Palette::crimsonDarkHi : juce::Colour(0xFF47433E);
        juce::Colour botCol = toggled ? Palette::crimsonDarkLo : juce::Colour(0xFF282522);

        if (shouldDrawButtonAsHighlighted)
        {
            topCol = topCol.brighter(0.10f);
            botCol = botCol.brighter(0.08f);
        }
        if (shouldDrawButtonAsDown)
        {
            std::swap(topCol, botCol);
        }

        juce::ColourGradient grad(topCol, bounds.getCentreX(), bounds.getY(),
                                  botCol, bounds.getCentreX(), bounds.getBottom(), false);
        g.setGradientFill(grad);
        g.fillRoundedRectangle(bounds, 4.0f);

        // Metallic bevel outline
        juce::ColourGradient rim(juce::Colours::white.withAlpha(toggled ? 0.24f : 0.18f), bounds.getX(), bounds.getY(),
                                 juce::Colours::black.withAlpha(0.52f), bounds.getRight(), bounds.getBottom(), false);
        g.setGradientFill(rim);
        g.drawRoundedRectangle(bounds, 4.0f, 0.95f);

        // Crisp high-corner studio light reflection on the raised machined button cap
        if (!shouldDrawButtonAsDown)
            drawHighCornerReflection(g, bounds, 4.0f, toggled ? 0.44f : 0.36f, true);
    }

    juce::Font LeviaLookAndFeel::getTextButtonFont(juce::TextButton&, int buttonHeight)
    {
        return makeHardwareFont(std::clamp(static_cast<float>(buttonHeight) * 0.44f, 9.5f, 12.0f), false);
    }

    juce::Font LeviaLookAndFeel::getComboBoxFont(juce::ComboBox& box)
    {
        return makeHardwareFont(std::clamp(static_cast<float>(box.getHeight()) * 0.50f, 10.0f, 13.0f), false);
    }

    juce::Font LeviaLookAndFeel::getLabelFont(juce::Label& label)
    {
        const auto cur = label.getFont();
        if (cur.getTypefacePtr() != nullptr && cur.getTypefaceName().containsIgnoreCase("Outfit"))
            return cur;
        return makeHardwareFont(cur.getHeight(), cur.isBold());
    }

    juce::Font LeviaLookAndFeel::getPopupMenuFont()
    {
        return makeHardwareFont(13.0f, false);
    }

    void LeviaLookAndFeel::drawComboBox(juce::Graphics& g, int width, int height, bool /*isButtonDown*/,
                                        int /*buttonX*/, int /*buttonY*/, int /*buttonW*/, int /*buttonH*/,
                                        juce::ComboBox& box)
    {
        auto bounds = juce::Rectangle<float>(1.0f, 1.0f, static_cast<float>(width) - 2.0f, static_cast<float>(height) - 2.0f);

        juce::ColourGradient wellGrad(juce::Colour(0xFF1F1D1A), bounds.getX(), bounds.getY(),
                                      juce::Colour(0xFF302D29), bounds.getX(), bounds.getBottom(), false);
        g.setGradientFill(wellGrad);
        g.fillRoundedRectangle(bounds, 4.0f);

        juce::ColourGradient rim(juce::Colours::black.withAlpha(0.58f), bounds.getX(), bounds.getY(),
                                 juce::Colours::white.withAlpha(0.20f), bounds.getRight(), bounds.getBottom(), false);
        g.setGradientFill(rim);
        g.drawRoundedRectangle(bounds, 4.0f, 1.0f);

        // Subtle high-corner reflection on the anodized selector bezel lip
        drawHighCornerReflection(g, bounds, 4.0f, 0.24f, true);

        if (box.hasKeyboardFocus(false))
        {
            g.setColour(Palette::crimsonHighlight);
            g.drawRoundedRectangle(bounds, 4.0f, 1.2f);
        }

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
        const juce::Rectangle<float> slotRect(cx - w * 0.5f, cy - h * 0.5f, w, h);

        // Subtle anodized lower catch-light lip
        g.setColour(juce::Colours::white.withAlpha(0.30f));
        g.fillRoundedRectangle(slotRect.translated(0.4f, 0.7f), r);

        // Deep black rack-mount cutout
        juce::ColourGradient slotGrad(juce::Colour(0xFF0A0A0A), cx, slotRect.getY(),
                                      juce::Colour(0xFF262523), cx, slotRect.getBottom(), false);
        g.setGradientFill(slotGrad);
        g.fillRoundedRectangle(slotRect, r);

        // Crisp subtle reflection on the high milled upper-left chamfer of the rack slot
        drawHighCornerReflection(g, slotRect.expanded(0.4f), r, 0.26f, false);
    }

    void LeviaLookAndFeel::drawHexSocketScrew(juce::Graphics& g, float cx, float cy, float radius)
    {
        const float wellR = radius * 1.18f;
        juce::ColourGradient wellGrad(juce::Colour(0xFF1F1D1B).withAlpha(0.72f), cx, cy - wellR,
                                      juce::Colours::white.withAlpha(0.42f),     cx, cy + wellR, false);
        g.setGradientFill(wellGrad);
        g.fillEllipse(cx - wellR, cy - wellR, wellR * 2.0f, wellR * 2.0f);

        juce::ColourGradient headGrad(juce::Colour(0xFF53514D), cx - radius * 0.25f, cy - radius * 0.78f,
                                      juce::Colour(0xFF131312), cx + radius * 0.25f, cy + radius * 0.80f, false);
        g.setGradientFill(headGrad);
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        // Crisp steel specular glint on the high upper-left rim of the anodized screw head
        {
            juce::Path screwGlint;
            const float gR = radius - 0.55f;
            screwGlint.addCentredArc(cx, cy, gR, gR, 0.0f,
                                     juce::degreesToRadians(-68.0f), juce::degreesToRadians(8.0f), true);
            juce::ColourGradient gGrad(juce::Colour(0xFFFFFCF5).withAlpha(0.55f), cx - gR * 0.42f, cy - gR * 0.88f,
                                       juce::Colours::transparentWhite, cx + gR * 0.30f, cy - gR * 0.30f, true);
            g.setGradientFill(gGrad);
            g.strokePath(screwGlint, juce::PathStrokeType(0.95f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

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

    void LeviaLookAndFeel::drawPowerButton(juce::Graphics& g, float cx, float cy, float radius,
                                           bool isOn, bool isHover, bool isDown)
    {
        drawSoftCircularShadow(g, cx, cy, radius * 1.03f, 0.82f, 0.85f, 1.50f);

        const float collarR = radius * 1.08f;
        juce::ColourGradient collarGrad(juce::Colour(0xFF151514), cx, cy - collarR,
                                        juce::Colour(0xFF474542), cx, cy + collarR, false);
        g.setGradientFill(collarGrad);
        g.fillEllipse(cx - collarR, cy - collarR, collarR * 2.0f, collarR * 2.0f);

        const float capR  = radius * (isDown ? 0.82f : 0.88f);
        const float shift = isDown ? 0.8f : 0.0f;

        juce::Colour topC = isOn ? juce::Colour(0xFF7B7A77) : juce::Colour(0xFF565552);
        juce::Colour botC = isOn ? juce::Colour(0xFF242422) : juce::Colour(0xFF181817);
        if (isHover)
        {
            topC = topC.brighter(0.12f);
            botC = botC.brighter(0.08f);
        }

        juce::ColourGradient capGrad(topC, cx - capR * 0.25f + shift, cy - capR * 0.85f + shift,
                                     botC, cx + capR * 0.25f + shift, cy + capR * 0.85f + shift, false);
        g.setGradientFill(capGrad);
        g.fillEllipse(cx - capR + shift, cy - capR + shift, capR * 2.0f, capR * 2.0f);

        const float innerR = capR * 0.72f;
        juce::ColourGradient concave(botC.brighter(0.14f), cx + shift, cy - innerR + shift,
                                     topC.brighter(0.16f), cx + shift, cy + innerR + shift, false);
        g.setGradientFill(concave);
        g.fillEllipse(cx - innerR + shift, cy - innerR + shift, innerR * 2.0f, innerR * 2.0f);

        g.setColour(juce::Colours::white.withAlpha(0.28f));
        g.drawEllipse(cx - capR + shift + 0.5f, cy - capR + shift + 0.5f, capR * 2.0f - 1.0f, capR * 2.0f - 1.0f, 0.85f);

        // Crisp metallic studio light reflection on the high upper-left bevel arc of the POWER push-button
        if (!isDown)
        {
            juce::Path pGlint;
            const float gR = capR - 0.65f;
            pGlint.addCentredArc(cx + shift, cy + shift, gR, gR, 0.0f,
                                 juce::degreesToRadians(-62.0f), juce::degreesToRadians(12.0f), true);
            juce::ColourGradient gGrad(juce::Colour(0xFFFFFCF5).withAlpha(0.68f), cx - gR * 0.38f, cy - gR * 0.90f,
                                       juce::Colours::transparentWhite, cx + gR * 0.35f, cy - gR * 0.32f, true);
            g.setGradientFill(gGrad);
            g.strokePath(pGlint, juce::PathStrokeType(1.15f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
    }

    void LeviaLookAndFeel::drawPowerLed(juce::Graphics& g, float cx, float cy, float radius, bool isOn)
    {
        if (isOn)
        {
            const float haloR = radius * 2.4f;
            juce::ColourGradient halo(Palette::crimsonHighlight.withAlpha(0.30f), cx, cy,
                                      Palette::crimsonHighlight.withAlpha(0.0f),  cx + haloR, cy, true);
            g.setGradientFill(halo);
            g.fillEllipse(cx - haloR, cy - haloR, haloR * 2.0f, haloR * 2.0f);
        }

        const float bezelR = radius * 1.25f;
        g.setColour(juce::Colour(0xFF7D776A));
        g.fillEllipse(cx - bezelR, cy - bezelR, bezelR * 2.0f, bezelR * 2.0f);

        if (isOn)
        {
            juce::ColourGradient ledGrad(juce::Colour(0xFFEF5E59), cx - radius * 0.25f, cy - radius * 0.28f,
                                         Palette::crimsonDark,     cx + radius * 0.90f, cy + radius * 0.90f, true);
            g.setGradientFill(ledGrad);
        }
        else
        {
            juce::ColourGradient ledGrad(juce::Colour(0xFF4F3E3D), cx - radius * 0.25f, cy - radius * 0.25f,
                                         juce::Colour(0xFF282020), cx + radius * 0.90f, cy + radius * 0.90f, true);
            g.setGradientFill(ledGrad);
        }
        g.fillEllipse(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        // Crisp glass jewel highlight glint on the upper-left high corner of the ruby-crimson LED dome
        const float spR = std::max(0.85f, radius * 0.30f);
        g.setColour(juce::Colour(0xFFFFFAF2).withAlpha(isOn ? 0.85f : 0.42f));
        g.fillEllipse(cx - radius * 0.42f - spR * 0.5f, cy - radius * 0.44f - spR * 0.5f, spR * 1.25f, spR * 0.95f);
    }
} // namespace LeviaUI
