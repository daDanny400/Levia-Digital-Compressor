#include <iostream>
#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "UI/PluginEditor.h"

static bool renderComponentToPng(juce::Component& comp, const juce::File& outFile, float scale = 1.0f)
{
    const int w = std::max(1, static_cast<int>(std::lround(static_cast<float>(comp.getWidth()) * scale)));
    const int h = std::max(1, static_cast<int>(std::lround(static_cast<float>(comp.getHeight()) * scale)));

    juce::Image img(juce::Image::ARGB, w, h, true);
    {
        juce::Graphics g(img);
        g.addTransform(juce::AffineTransform::scale(scale));
        comp.paintEntireComponent(g, false);
    }

    outFile.deleteFile();
    juce::PNGImageFormat png;
    juce::FileOutputStream out(outFile);
    if (!out.openedOk())
        return false;
    out.setPosition(0);
    out.truncate();
    return png.writeImageToStream(img, out);
}

int main(int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI juceInit;

    const juce::String outDir = (argc > 1) ? juce::String(argv[1]) : juce::String("/tmp");
    juce::File dir(outDir);
    dir.createDirectory();

    LeviaCompressorAudioProcessor proc;
    // Set Mix Bus musical showcase state closely matching reference photo knob positions:
    //  Input Control ~4.2, Model A, Recovery HOLD (top), Autogain OFF, Saturation ~80, Output -3.5, Dry/Wet ~50%
    proc.getAPVTS().getParameter(LeviaParams::inputControl)->setValueNotifyingHost(
        proc.getAPVTS().getParameter(LeviaParams::inputControl)->convertTo0to1(4.35f));
    proc.getAPVTS().getParameter(LeviaParams::model)->setValueNotifyingHost(0.0f); // Model A
    proc.getAPVTS().getParameter(LeviaParams::recovery)->setValueNotifyingHost(0.0f); // HOLD (12:00 like photo)
    proc.getAPVTS().getParameter(LeviaParams::autoGain)->setValueNotifyingHost(0.0f); // OFF (left like photo)
    proc.getAPVTS().getParameter(LeviaParams::saturation)->setValueNotifyingHost(
        proc.getAPVTS().getParameter(LeviaParams::saturation)->convertTo0to1(100.0f)); // ~100% pointing lower-right like photo
    proc.getAPVTS().getParameter(LeviaParams::outputAttenDb)->setValueNotifyingHost(
        proc.getAPVTS().getParameter(LeviaParams::outputAttenDb)->convertTo0to1(-3.8f)); // pointing upper-right like photo
    proc.getAPVTS().getParameter(LeviaParams::dryWet)->setValueNotifyingHost(
        proc.getAPVTS().getParameter(LeviaParams::dryWet)->convertTo0to1(50.0f)); // straight up like photo

    std::unique_ptr<LeviaCompressorAudioProcessorEditor> ed(
        dynamic_cast<LeviaCompressorAudioProcessorEditor*>(proc.createEditor()));

    // 1. Render Default Hardware Faceplate at exact reference dimensions (1344 x 468)
    ed->setExtendedPanelOpen(false);
    ed->setSize(1344, 468);
    ed->setPreviewGainReductionDb(0.0f);

    const juce::File faceFile = dir.getChildFile("levia_ui_faceplate.png");
    if (!renderComponentToPng(*ed, faceFile, 1.0f))
    {
        std::cerr << "Failed to write " << faceFile.getFullPathName() << "\n";
        return 1;
    }
    std::cout << "Rendered faceplate preview: " << faceFile.getFullPathName() << "\n";

    // 2. Render Expanded Studio Calibration Bay with active 4.5 dB GR needle swing
    proc.setCurrentProgram(2); // Mix Bus
    ed->setExtendedPanelOpen(true);
    ed->setSize(1120, 591);
    ed->setPreviewGainReductionDb(4.5f);

    const juce::File expFile = dir.getChildFile("levia_ui_expanded.png");
    if (!renderComponentToPng(*ed, expFile, 1.0f))
    {
        std::cerr << "Failed to write " << expFile.getFullPathName() << "\n";
        return 1;
    }
    std::cout << "Rendered expanded bay preview: " << expFile.getFullPathName() << "\n";

    return 0;
}
