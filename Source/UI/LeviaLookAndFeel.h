#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <unordered_map>

namespace LeviaUI
{
    namespace Palette
    {
        // Exact vintage cream/ivory faceplate sampled from reference hardware
        inline const juce::Colour faceplateTop     { 0xFFE6E1D5 };
        inline const juce::Colour faceplateMid     { 0xFFDFD9CC };
        inline const juce::Colour faceplateBottom  { 0xFFD5CFC2 };
        inline const juce::Colour faceplateEdge    { 0xFFB8B2A5 };

        // Signature Vintage Crimson / Burgundy accents
        inline const juce::Colour crimsonBase      { 0xFF7C2A28 };
        inline const juce::Colour crimsonHighlight { 0xFF983735 };
        inline const juce::Colour crimsonDark      { 0xFF561B1A };

        // Crisp charcoal silkscreen ink
        inline const juce::Colour inkDark          { 0xFF1D1C1A };
        inline const juce::Colour inkMuted         { 0xFF4A4742 };
        inline const juce::Colour inkLight         { 0xFFF4EFE4 };

        // Cream Bakelite vintage pointer knobs
        inline const juce::Colour creamKnobLight   { 0xFFE7E0D1 };
        inline const juce::Colour creamKnobMid     { 0xFFD6CEBE };
        inline const juce::Colour creamKnobDark    { 0xFFAEA696 };

        // Brushed machined aluminum tones
        inline const juce::Colour aluBright        { 0xFFF6F5F2 };
        inline const juce::Colour aluMid           { 0xFFC8C6C1 };
        inline const juce::Colour aluDark          { 0xFF8C8A85 };

        // Warm backlit VU meter tones
        inline const juce::Colour meterFaceLight   { 0xFFF1E8CC };
        inline const juce::Colour meterFaceMid     { 0xFFDDD1AE };
        inline const juce::Colour meterFaceShadow  { 0xFF9C8F72 };
        inline const juce::Colour meterGlowCore    { 0xFFFFF2B6 };
        inline const juce::Colour meterHousing     { 0xFF282827 };

        // Amber pilot jewel lamp
        inline const juce::Colour amberHot         { 0xFFFFF5BE };
        inline const juce::Colour amberMid         { 0xFFF39C1A };
        inline const juce::Colour amberDeep        { 0xFF8E3305 };

        // Extended Studio Calibration Bay — matching vintage hardware design, darkened
        inline const juce::Colour bayBgTop         { 0xFF4B4741 };
        inline const juce::Colour bayBgMid         { 0xFF3F3C36 };
        inline const juce::Colour bayBgBottom      { 0xFF33302B };
        inline const juce::Colour bayWell          { 0xFF23211E };
        inline const juce::Colour bayBorder        { 0xFF5D5850 };
        inline const juce::Colour crimsonDarkPanel { 0xFF5E201E };
        inline const juce::Colour crimsonDarkHi    { 0xFF782A28 };
        inline const juce::Colour crimsonDarkLo    { 0xFF3E1312 };
    } // namespace Palette

    enum class KnobStyle : int
    {
        BigSilverInput  = 0, // Brushed conical silver + burgundy skirt + crimson line
        BigSilverOutput = 1, // Brushed conical silver + recessed dark collar + crimson line
        CreamPointer    = 2, // Sculpted circular satin-ivory Bakelite knob with recessed crimson pointer
        SmallSilver     = 3, // Knurled/machined small silver cap (AUTOGAIN / DRY-WET)
        TrimScrew       = 4, // Recessed slotted silver calibration screw pot
        CalibrationMini = 5  // Dark anodized studio mini knob for Extended Bay
    };

    inline const juce::Identifier kKnobStyleProp { "LeviaKnobStyle" };

    /**
     * Custom vector LookAndFeel implementing photorealistic vintage hardware rendering:
     *  - Smooth C-infinity overhead studio softbox lighting across main & expanded faceplates
     *  - Multi-layer cached HiDPI Gaussian soft shadows (ambient occlusion + umbra + penumbra)
     *  - Anisotropic conical brushed aluminum shaders
     *  - Sculpted circular satin-ivory Bakelite knobs with recessed crimson pointer inlays
     *  - Recessed wells, hex screws, rack slots, and ruby-crimson power indicator LED
     */
    class LeviaLookAndFeel : public juce::LookAndFeel_V4
    {
    public:
        LeviaLookAndFeel();
        ~LeviaLookAndFeel() override;

        void drawRotarySlider(juce::Graphics& g,
                              int x, int y, int width, int height,
                              float sliderPosProportional,
                              float rotaryStartAngle,
                              float rotaryEndAngle,
                              juce::Slider& slider) override;

        void drawButtonBackground(juce::Graphics& g,
                                  juce::Button& button,
                                  const juce::Colour& backgroundColour,
                                  bool shouldDrawButtonAsHighlighted,
                                  bool shouldDrawButtonAsDown) override;

        void drawComboBox(juce::Graphics& g, int width, int height, bool isButtonDown,
                          int buttonX, int buttonY, int buttonW, int buttonH,
                          juce::ComboBox& box) override;

        juce::Font getTextButtonFont(juce::TextButton&, int buttonHeight) override;
        juce::Font getComboBoxFont(juce::ComboBox& box) override;
        juce::Font getLabelFont(juce::Label& label) override;
        juce::Font getPopupMenuFont() override;

        // --- Hardware Drawing Primitives (pure vector + cached software shadows/discs) ---
        static void renderBrushedMetalLighting(juce::Image& target,
                                               bool darkFaceplate,
                                               bool isLowerDrawer = false);

        static void drawSoftCircularShadow(juce::Graphics& g,
                                           float cx, float cy, float radius,
                                           float intensity = 1.0f,
                                           float heightScale = 1.0f,
                                           float maxExtentFactor = 1.54f);

        static void drawSoftRoundedRectShadow(juce::Graphics& g,
                                              juce::Rectangle<float> rect,
                                              float cornerRadius,
                                              float intensity = 0.72f,
                                              float blurRadius = 8.0f,
                                              float offsetX = 0.0f,
                                              float offsetY = 4.5f);

        static void drawSoftPathShadow(juce::Graphics& g,
                                       const juce::Path& path,
                                       float intensity = 0.76f,
                                       float blurRadius = 7.0f,
                                       float offsetX = 0.0f,
                                       float offsetY = 4.0f);

        /** Subtle studio softbox light reflection hugging the high rounded corner(s) of plates/buttons/frames. */
        static void drawHighCornerReflection(juce::Graphics& g,
                                             juce::Rectangle<float> rect,
                                             float cornerRadius,
                                             float intensity = 0.34f,
                                             bool bothTopCorners = true);

        static void drawConicalBrushedMetal(juce::Graphics& g,
                                            float cx, float cy, float radius,
                                            bool addLatheGrooves = true,
                                            bool darkMetal = false);

        static void drawSmallSilverKnob(juce::Graphics& g, float cx, float cy, float radius,
                                        float angleRad, bool isToggleMode);

        static void drawCornerRackSlot(juce::Graphics& g, float cx, float cy, float w, float h);
        static void drawHexSocketScrew(juce::Graphics& g, float cx, float cy, float radius);
        static void drawPowerButton(juce::Graphics& g, float cx, float cy, float radius, bool isOn, bool isHover, bool isDown);
        static void drawPowerLed(juce::Graphics& g, float cx, float cy, float radius, bool isOn);

        /**
         * Returns the embedded SIL OFL 1.1 geometric SemiBold (bold=true) or Light (bold=false) typeface
         * compiled directly into the plugin binary for consistent typography on every platform.
         */
        static juce::Font makeHardwareFont(float heightPx, bool bold = true);

        struct SharedRenderResources;

    private:
        void drawBigSilverKnob(juce::Graphics& g, float cx, float cy, float radius,
                               float angleRad, bool crimsonSkirt);
        void drawCreamPointerKnob(juce::Graphics& g, float cx, float cy, float radius,
                                  float angleRad);
        void drawTrimScrewKnob(juce::Graphics& g, float cx, float cy, float radius,
                               float angleRad);
        void drawCalibrationMiniKnob(juce::Graphics& g, float cx, float cy, float radius,
                                     float sliderPos, float startAngle, float endAngle, float angleRad,
                                     bool onCrimsonPlate);

        // HiDPI cached software shadow & brushed-metal disc stamps (owned by SharedResourcePointer; zero globals!)
        static juce::Image getOrCreateShadowStamp(int radiusPx, float heightScale, float maxExtentFactor);
        static juce::Image getOrCreateBrushedMetalDisc(int radiusPx, bool addLatheGrooves, bool darkMetal);

        // Lifetime-managed shared cache: releases ALL Typefaces & Images immediately when the last editor closes
        // (strictly BEFORE DLL_PROCESS_DETACH / shutdownJuce_GUI — eliminates DAW-close hangs & freezes!)
        juce::SharedResourcePointer<SharedRenderResources> sharedResources;
    };
} // namespace LeviaUI
