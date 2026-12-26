#include "PluginProcessor.h"
#include "UI/PluginEditor.h"
#include <cmath>
#include <algorithm>

LeviaCompressorAudioProcessor::LeviaCompressorAudioProcessor()
    : AudioProcessor(BusesProperties()
                         .withInput ("Input",     juce::AudioChannelSet::stereo(), true)
                         .withOutput("Output",    juce::AudioChannelSet::stereo(), true)
                         .withInput ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts(*this, &undoManager, "LeviaDigitalCompressorState", LeviaParams::createParameterLayout()),
      presetManager(apvts)
{
    cacheParameterPointers();
}

LeviaCompressorAudioProcessor::~LeviaCompressorAudioProcessor()
{
    cancelPendingUpdate();
    undoManager.clearUndoHistory();
}

void LeviaCompressorAudioProcessor::handleAsyncUpdate()
{
    setLatencySamples(pendingLatencySamples.load(std::memory_order_relaxed));
}

void LeviaCompressorAudioProcessor::cacheParameterPointers()
{
    using namespace LeviaParams;
    pPower         = apvts.getRawParameterValue(power);
    pTrimDb        = apvts.getRawParameterValue(trimDb);
    pInputControl  = apvts.getRawParameterValue(inputControl);
    pModel         = apvts.getRawParameterValue(model);
    pRecovery      = apvts.getRawParameterValue(recovery);
    pAutoGain      = apvts.getRawParameterValue(autoGain);
    pSaturation    = apvts.getRawParameterValue(saturation);
    pOutputAttenDb = apvts.getRawParameterValue(outputAttenDb);
    pDryWet        = apvts.getRawParameterValue(dryWet);

    pThresholdDb   = apvts.getRawParameterValue(thresholdDb);
    pRatio         = apvts.getRawParameterValue(ratio);
    pAttackMs      = apvts.getRawParameterValue(attackMs);
    pReleaseMs     = apvts.getRawParameterValue(releaseMs);
    pKneeDb        = apvts.getRawParameterValue(kneeDb);
    pMakeupGainDb  = apvts.getRawParameterValue(makeupGainDb);
    pScHpfHz       = apvts.getRawParameterValue(scHpfHz);
    pOversampling  = apvts.getRawParameterValue(oversampling);
    pTopology      = apvts.getRawParameterValue(topology);
    pExtSidechain  = apvts.getRawParameterValue(extSidechain);
    pTransformer   = apvts.getRawParameterValue(transformer);
    pSafetyLimiter = apvts.getRawParameterValue(safetyLimiter);
    pHoldMode      = apvts.getRawParameterValue(holdMode);
}

bool LeviaCompressorAudioProcessor::isBusesLayoutSupported(const BusesLayout& layouts) const
{
    const auto& mainIn  = layouts.getMainInputChannelSet();
    const auto& mainOut = layouts.getMainOutputChannelSet();

    // Main bus must be Mono->Mono or Stereo->Stereo
    if (mainOut != juce::AudioChannelSet::mono() && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainIn != mainOut)
        return false;

    // Optional sidechain bus may be disabled, mono, or stereo
    if (layouts.inputBuses.size() > 1)
    {
        const auto& scIn = layouts.inputBuses[1];
        if (!scIn.isDisabled()
            && scIn != juce::AudioChannelSet::mono()
            && scIn != juce::AudioChannelSet::stereo())
        {
            return false;
        }
    }

    return true;
}

void LeviaCompressorAudioProcessor::prepareToPlay(double sampleRate, int samplesPerBlock)
{
    currentSampleRate    = std::max(8000.0, sampleRate);
    maxPreparedBlockSize = std::max(64, samplesPerBlock);

    // Pre-allocate all DSP scratch buffers (zero heap allocations during processBlock)
    workBuffer.setSize(2, maxPreparedBlockSize, false, true, false);
    dryBuffer.setSize(2, maxPreparedBlockSize, false, true, false);
    grScratch.assign(static_cast<size_t>(maxPreparedBlockSize), 0.0);

    detector.prepare(currentSampleRate);
    oversampler.prepare(currentSampleRate, maxPreparedBlockSize, 2);
    outputStage.prepare(currentSampleRate);

    // Prepare 3 independent TubeStage instances for 1x, 2x, 4x rates
    tubeStages[0].prepare(currentSampleRate * 1.0, 1);
    tubeStages[1].prepare(currentSampleRate * 2.0, 2);
    tubeStages[2].prepare(currentSampleRate * 4.0, 4);

    const double initDriveDb = static_cast<double>(pInputControl->load(std::memory_order_relaxed)) * 2.4
                             + static_cast<double>(pTrimDb->load(std::memory_order_relaxed));
    inputGainDbSmoother.prepare(currentSampleRate, 10.0, initDriveDb);
    lastDriveDb   = initDriveDb;
    lastDriveGain = LeviaDSP::fastDbToGain(initDriveDb);

    feedbackPrevL = 0.0;
    feedbackPrevR = 0.0;

    // Report initial latency for selected oversampling mode (safe on setup thread)
    const auto osMode = static_cast<LeviaParams::OversamplingMode>(
        static_cast<int>(std::lround(pOversampling->load(std::memory_order_relaxed))));
    oversampler.setMode(osMode);

    lastReportedLatency = static_cast<int>(std::lround(oversampler.getLatencySamples()));
    pendingLatencySamples.store(lastReportedLatency, std::memory_order_relaxed);
    setLatencySamples(lastReportedLatency);
}

void LeviaCompressorAudioProcessor::releaseResources()
{
    detector.reset();
    oversampler.reset();
    outputStage.reset();
    for (auto& ts : tubeStages)
        ts.reset();
    feedbackPrevL = 0.0;
    feedbackPrevR = 0.0;
}

void LeviaCompressorAudioProcessor::processBlockBypassed(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    // True unity-gain pass-through; update meters cleanly to reflect untouched signal
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();
    float peakL = 0.0f, peakR = 0.0f;

    if (numSamples > 0 && numChannels > 0)
    {
        const float* chL = buffer.getReadPointer(0);
        const float* chR = (numChannels > 1) ? buffer.getReadPointer(1) : chL;
        for (int i = 0; i < numSamples; ++i)
        {
            peakL = std::max(peakL, std::abs(chL[i]));
            peakR = std::max(peakR, std::abs(chR[i]));
        }
    }

    const float inDbL = static_cast<float>(LeviaDSP::gainToDb(peakL));
    const float inDbR = static_cast<float>(LeviaDSP::gainToDb(peakR));
    meterGrDb.store(0.0f, std::memory_order_relaxed);
    meterInPeakL.store(inDbL, std::memory_order_relaxed);
    meterInPeakR.store(inDbR, std::memory_order_relaxed);
    meterOutPeakL.store(inDbL, std::memory_order_relaxed);
    meterOutPeakR.store(inDbR, std::memory_order_relaxed);
    meterAutoGainDb.store(0.0f, std::memory_order_relaxed);
}

void LeviaCompressorAudioProcessor::processBlock(juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int totalSamples = buffer.getNumSamples();
    if (totalSamples <= 0)
        return;

    auto mainBus = getBusBuffer(buffer, true, 0);
    if (mainBus.getNumChannels() <= 0)
        return;

    // Safely obtain optional external sidechain bus if enabled by host
    juce::AudioBuffer<float> scBusStorage;
    const juce::AudioBuffer<float>* scBusPtr = nullptr;
    if (getBusCount(true) > 1)
    {
        scBusStorage = getBusBuffer(buffer, true, 1);
        if (scBusStorage.getNumChannels() > 0 && scBusStorage.getNumSamples() >= totalSamples)
            scBusPtr = &scBusStorage;
    }

    // Clear any unused output channels
    const int totalOutCh = getTotalNumOutputChannels();
    for (int ch = mainBus.getNumChannels(); ch < totalOutCh; ++ch)
        buffer.clear(ch, 0, totalSamples);

    // Chunk safely into <= maxPreparedBlockSize slices (immune to oversized host blocks, zero allocations)
    int offset = 0;
    while (offset < totalSamples)
    {
        const int chunk = std::min(totalSamples - offset, maxPreparedBlockSize);
        processSubBlock(mainBus, scBusPtr, offset, chunk);
        offset += chunk;
    }
}

void LeviaCompressorAudioProcessor::processSubBlock(juce::AudioBuffer<float>& mainBus,
                                                    const juce::AudioBuffer<float>* scBus,
                                                    int startSample,
                                                    int numSamples) noexcept
{
    // --- 1. Fetch atomic parameters (lock-free, zero allocation) ---
    const bool   powerOn      = pPower->load(std::memory_order_relaxed) >= 0.5f;
    const double trimValDb    = static_cast<double>(pTrimDb->load(std::memory_order_relaxed));
    const double inputCtrl    = static_cast<double>(pInputControl->load(std::memory_order_relaxed));
    const double inputDriveDb = inputCtrl * 2.4; // 0..10 -> 0..+24 dB vari-mu drive
    const auto   tubeModel    = static_cast<LeviaParams::TubeModel>(
                                    std::clamp(static_cast<int>(std::lround(pModel->load(std::memory_order_relaxed))), 0, 2));
    const bool   autoGainOn   = pAutoGain->load(std::memory_order_relaxed) >= 0.5f;
    const double satPct       = static_cast<double>(pSaturation->load(std::memory_order_relaxed));
    const double outAttenDb   = static_cast<double>(pOutputAttenDb->load(std::memory_order_relaxed));
    const double dryWetPct    = static_cast<double>(pDryWet->load(std::memory_order_relaxed));

    const double threshValDb  = static_cast<double>(pThresholdDb->load(std::memory_order_relaxed));
    const double ratioVal     = static_cast<double>(pRatio->load(std::memory_order_relaxed));
    const double attackValMs  = static_cast<double>(pAttackMs->load(std::memory_order_relaxed));
    const double releaseValMs = static_cast<double>(pReleaseMs->load(std::memory_order_relaxed));
    const double kneeValDb    = static_cast<double>(pKneeDb->load(std::memory_order_relaxed));
    const double makeupValDb  = static_cast<double>(pMakeupGainDb->load(std::memory_order_relaxed));
    const double scHpfValHz   = static_cast<double>(pScHpfHz->load(std::memory_order_relaxed));
    const auto   osMode       = static_cast<LeviaParams::OversamplingMode>(
                                    std::clamp(static_cast<int>(std::lround(pOversampling->load(std::memory_order_relaxed))), 0, 2));
    const auto   topo         = static_cast<LeviaParams::DetectorTopology>(
                                    std::clamp(static_cast<int>(std::lround(pTopology->load(std::memory_order_relaxed))), 0, 1));
    const bool   extScOn      = (pExtSidechain->load(std::memory_order_relaxed) >= 0.5f) && (scBus != nullptr);
    const bool   xfmrOn       = pTransformer->load(std::memory_order_relaxed) >= 0.5f;
    const bool   limiterOn    = pSafetyLimiter->load(std::memory_order_relaxed) >= 0.5f;
    const bool   holdOn       = pHoldMode->load(std::memory_order_relaxed) >= 0.5f;

    // --- 2. Configure DSP modules ---
    oversampler.setMode(osMode);
    const double osLatency = oversampler.getLatencySamples();
    const int reportedLat  = static_cast<int>(std::lround(osLatency));
    if (reportedLat != lastReportedLatency)
    {
        lastReportedLatency = reportedLat;
        pendingLatencySamples.store(reportedLat, std::memory_order_relaxed);
        // Never call setLatencySamples() / updateHostDisplay() synchronously on the audio thread!
        if (juce::MessageManager::getInstanceWithoutCreating() != nullptr)
            triggerAsyncUpdate();
    }

    detector.setParameters(attackValMs, releaseValMs, scHpfValHz, tubeModel, holdOn);
    gainComputer.setParameters(threshValDb, ratioVal, kneeValDb, tubeModel, topo);

    const size_t osIdx = static_cast<size_t>(osMode);
    tubeStages[osIdx].setParameters(satPct, tubeModel, xfmrOn);

    const double totalDriveDb  = inputDriveDb + trimValDb;
    const double staticEstGrDb = gainComputer.estimateStaticGrDb(inputDriveDb, trimValDb);
    inputGainDbSmoother.setTarget(totalDriveDb);

    outputStage.setParameters(outAttenDb, makeupValDb, autoGainOn,
                              totalDriveDb, staticEstGrDb,
                              dryWetPct, limiterOn, powerOn, osLatency);

    // --- 3. Prepare stereo working pointers ---
    const int  numCh  = mainBus.getNumChannels();
    const bool isMono = (numCh == 1);

    float* mainL = mainBus.getWritePointer(0, startSample);
    float* mainR = isMono ? mainL : mainBus.getWritePointer(1, startSample);

    // Zero-cost exact unity-gain pass-through when Power is OFF and 10 ms crossfade has settled
    if (!powerOn && outputStage.isFullyBypassed())
    {
        double peakL = 0.0;
        double peakR = 0.0;
        for (int i = 0; i < numSamples; ++i)
        {
            double sL = static_cast<double>(mainL[i]);
            double sR = static_cast<double>(mainR[i]);
            if (!std::isfinite(sL)) { sL = 0.0; mainL[i] = 0.0f; }
            if (!std::isfinite(sR)) { sR = 0.0; if (!isMono) mainR[i] = 0.0f; }
            peakL = std::max(peakL, std::abs(sL));
            peakR = std::max(peakR, std::abs(sR));
        }
        const float pkDbL = static_cast<float>(LeviaDSP::fastGainToDb(peakL));
        const float pkDbR = static_cast<float>(LeviaDSP::fastGainToDb(peakR));
        meterGrDb.store(0.0f, std::memory_order_relaxed);
        meterInPeakL.store(pkDbL, std::memory_order_relaxed);
        meterInPeakR.store(pkDbR, std::memory_order_relaxed);
        meterOutPeakL.store(pkDbL, std::memory_order_relaxed);
        meterOutPeakR.store(pkDbR, std::memory_order_relaxed);
        meterAutoGainDb.store(0.0f, std::memory_order_relaxed);
        return;
    }

    const float* scL = extScOn ? scBus->getReadPointer(0, startSample) : nullptr;
    const float* scR = extScOn ? ((scBus->getNumChannels() > 1)
                                      ? scBus->getReadPointer(1, startSample)
                                      : scL)
                               : nullptr;

    double* dryL = dryBuffer.getWritePointer(0);
    double* dryR = dryBuffer.getWritePointer(1);
    double* wrkL = workBuffer.getWritePointer(0);
    double* wrkR = workBuffer.getWritePointer(1);

    double blockInPeakL  = 0.0;
    double blockInPeakR  = 0.0;
    double blockMaxGrDb  = 0.0;
    const bool isFeedback = (!extScOn && topo == LeviaParams::DetectorTopology::Feedback);

    // --- 4. Input Drive + Vari-Mu Detection & Gain Reduction ---
    for (int i = 0; i < numSamples; ++i)
    {
        // NaN/Inf input sanitization for absolute stability
        double inL = static_cast<double>(mainL[i]);
        double inR = static_cast<double>(mainR[i]);
        if (!std::isfinite(inL)) inL = 0.0;
        if (!std::isfinite(inR)) inR = 0.0;

        dryL[i] = inL;
        dryR[i] = inR;

        blockInPeakL = std::max(blockInPeakL, std::abs(inL));
        blockInPeakR = std::max(blockInPeakR, std::abs(inR));

        // Smooth input drive + trim (cached linear gain skips exponentiation when settled)
        const double driveDb = inputGainDbSmoother.getNext();
        if (std::abs(driveDb - lastDriveDb) > 1.0e-7)
        {
            lastDriveDb   = driveDb;
            lastDriveGain = LeviaDSP::fastDbToGain(driveDb);
        }
        const double driveGain = lastDriveGain;
        const double drvL = inL * driveGain;
        const double drvR = inR * driveGain;

        // Sidechain sensing: External SC -> Feedback (previous compressed) -> Feed-Forward
        double detInL = drvL;
        double detInR = drvR;
        if (extScOn)
        {
            double sL = static_cast<double>(scL[i]);
            double sR = static_cast<double>(scR[i]);
            if (!std::isfinite(sL)) sL = 0.0;
            if (!std::isfinite(sR)) sR = 0.0;
            detInL = sL * driveGain;
            detInR = sR * driveGain;
        }
        else if (isFeedback)
        {
            detInL = feedbackPrevL;
            detInR = feedbackPrevR;
        }

        const double detDb      = detector.detectLevelDb(detInL, detInR);
        const double targetGrDb = gainComputer.computeGainReductionDb(detDb);
        const double grDb       = detector.processEnvelope(targetGrDb);

        grScratch[static_cast<size_t>(i)] = grDb;
        blockMaxGrDb = std::max(blockMaxGrDb, grDb);

        const double grLin = (grDb <= 1.0e-9) ? 1.0 : LeviaDSP::fastDbToGain(-grDb);
        const double compL = drvL * grLin;
        const double compR = drvR * grLin;

        wrkL[i] = compL;
        wrkR[i] = compR;

        feedbackPrevL = LeviaDSP::flushDenormal(compL);
        feedbackPrevR = LeviaDSP::flushDenormal(compR);
    }

    // --- 5. Oversampled Variable-Mu Tube & Transformer Saturation Stage ---
    {
        double* chPtrs[2] = { wrkL, wrkR };
        juce::dsp::AudioBlock<double> baseBlock(chPtrs, 2, static_cast<size_t>(numSamples));
        auto osBlock = oversampler.processSamplesUp(baseBlock);

        const int osFactor = oversampler.getFactor();
        double*   osL      = osBlock.getChannelPointer(0);
        double*   osR      = osBlock.getChannelPointer(1);
        tubeStages[osIdx].processStereoBlock(osL, osR, grScratch.data(), numSamples, osFactor);

        oversampler.processSamplesDown(baseBlock);
    }

    // --- 6. Output Stage (Auto Makeup, Manual Output, Latency-Aligned Dry/Wet, Limiter, Unity Bypass) ---
    double blockOutPeakL = 0.0;
    double blockOutPeakR = 0.0;
    outputStage.processStereoBlock(dryL, dryR, wrkL, wrkR, grScratch.data(),
                                   mainL, mainR, isMono, numSamples,
                                   blockOutPeakL, blockOutPeakR);

    // --- 7. Update Lock-Free Metering Telemetry ---
    meterGrDb.store(powerOn ? static_cast<float>(blockMaxGrDb) : 0.0f, std::memory_order_relaxed);
    meterInPeakL.store(static_cast<float>(LeviaDSP::gainToDb(blockInPeakL)), std::memory_order_relaxed);
    meterInPeakR.store(static_cast<float>(LeviaDSP::gainToDb(blockInPeakR)), std::memory_order_relaxed);
    meterOutPeakL.store(static_cast<float>(LeviaDSP::gainToDb(blockOutPeakL)), std::memory_order_relaxed);
    meterOutPeakR.store(static_cast<float>(LeviaDSP::gainToDb(blockOutPeakR)), std::memory_order_relaxed);
    meterAutoGainDb.store(static_cast<float>(outputStage.getCurrentAutoGainDb()), std::memory_order_relaxed);
}

int LeviaCompressorAudioProcessor::getNumPrograms()
{
    return std::max(1, static_cast<int>(presetManager.getFactoryPresets().size()));
}

int LeviaCompressorAudioProcessor::getCurrentProgram()
{
    return std::max(0, presetManager.getCurrentPresetIndex());
}

void LeviaCompressorAudioProcessor::setCurrentProgram(int index)
{
    presetManager.loadPreset(index);
}

const juce::String LeviaCompressorAudioProcessor::getProgramName(int index)
{
    const auto& list = presetManager.getFactoryPresets();
    if (index >= 0 && index < static_cast<int>(list.size()))
        return list[static_cast<size_t>(index)].name;
    return {};
}

void LeviaCompressorAudioProcessor::changeProgramName(int, const juce::String&)
{
}

void LeviaCompressorAudioProcessor::getStateInformation(juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml(state.createXml());
    if (xml)
    {
        xml->setAttribute("extendedPanelOpen", isExtendedPanelOpen() ? 1 : 0);
        copyXmlToBinary(*xml, destData);
    }
}

void LeviaCompressorAudioProcessor::setStateInformation(const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xmlState(getXmlFromBinary(data, sizeInBytes));
    if (xmlState && xmlState->hasTagName(apvts.state.getType()))
    {
        if (xmlState->hasAttribute("extendedPanelOpen"))
            setExtendedPanelOpen(xmlState->getIntAttribute("extendedPanelOpen", 0) != 0);
        apvts.replaceState(juce::ValueTree::fromXml(*xmlState));
    }
}

juce::AudioProcessorEditor* LeviaCompressorAudioProcessor::createEditor()
{
    return new LeviaCompressorAudioProcessorEditor(*this);
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new LeviaCompressorAudioProcessor();
}
