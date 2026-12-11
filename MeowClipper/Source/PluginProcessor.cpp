/*
  ==============================================================================

    PluginProcessor.cpp  —  CERVEAU AUDIO DE MEOW CLIPPER (Esprit Classic Clipper+)

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String formatDb (float db, int)
    {
        if (std::abs (db) < 0.05f) return "0.0 dB";
        return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
    }

    juce::String formatCeiling (float db, int)
    {
        if (std::abs (db) < 0.02f) return "0.0 dB";
        return juce::String (db, 1) + " dB";
    }

    juce::String formatSlope (float pct, int)
    {
        const int v = juce::roundToInt (pct);
        if (v <= 1)  return "HARD";
        if (v >= 99) return "SOFT";
        return juce::String (v) + "% SOFT";
    }

    float parseSlope (const juce::String& text)
    {
        auto lower = text.trim().toLowerCase();
        if (lower.contains ("hard")) return 0.0f;
        if (lower == "soft")         return 100.0f;
        return lower.retainCharacters ("0123456789.,").replaceCharacter (',', '.').getFloatValue();
    }

    juce::String formatPercent (float pct, int)
    {
        return juce::String (juce::roundToInt (pct)) + "%";
    }

    float parseFloatSimple (const juce::String& text)
    {
        return text.trim().retainCharacters ("-0123456789.,").replaceCharacter (',', '.').getFloatValue();
    }

    void updateAtomicPeak (std::atomic<float>& target, float newPeak) noexcept
    {
        float current = target.load (std::memory_order_relaxed);
        while (newPeak > current && ! target.compare_exchange_weak (current, newPeak, std::memory_order_relaxed)) {}
    }
}

//==============================================================================
// COURBE DE TRANSFERT CONTINU HARD (0.0) <-> SOFT (1.0) FAÇON CLASSIC CLIPPER
//   - À 0.0 : Hard Clip chirurgical strict à ±Ceiling (zéro coloration en dessous)
//   - De 0.0 à 1.0 : genou C1-continu qui descend progressivement (saturateur tanh
//     strictement borné à ±Ceiling, jamais de dépassement, zéro cassure de pente)
//==============================================================================
float MeowClipperAudioProcessor::shapeSample (float x, float ceilingLin, float slope01) noexcept
{
    const float ceilSafe = juce::jmax (1.0e-5f, ceilingLin);
    const float ax       = std::abs (x);
    const float s        = juce::jlimit (0.0f, 1.0f, slope01);

    // 0 % = Hard Clip pur brickwall
    if (s <= 0.005f)
        return juce::jlimit (-ceilSafe, ceilSafe, x);

    // Genou progressif : de 1.0 * ceil (Hard) jusqu'à 0.26 * ceil (Soft bien rond façon T-RackS)
    const float kneeStart = ceilSafe * (1.0f - 0.74f * s);
    if (ax <= kneeStart)
        return x;

    const float range  = juce::jmax (1.0e-5f, ceilSafe - kneeStart);
    const float over   = (ax - kneeStart) / range;
    const float shaped = kneeStart + range * MeowDsp::fastTanh (over);
    const float out    = juce::jmin (ceilSafe, shaped);
    return (x >= 0.0f) ? out : -out;
}

//==============================================================================
MeowClipperAudioProcessor::MeowClipperAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MeowClipperParams", createParameterLayout())
{
    outputPeaks[0].store (0.0f);
    outputPeaks[1].store (0.0f);
}

MeowClipperAudioProcessor::~MeowClipperAudioProcessor()
{
    cancelPendingUpdate();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MeowClipperAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttrs    = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatDb).withValueFromStringFunction (parseFloatSimple);
    auto ceilAttrs  = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatCeiling).withValueFromStringFunction (parseFloatSimple);
    auto slopeAttrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatSlope).withValueFromStringFunction (parseSlope);
    auto pctAttrs   = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatPercent).withValueFromStringFunction (parseFloatSimple);

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ClipperParamIDs::clipIn, 1 }, "Clipper Active", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ClipperParamIDs::clipGain, 1 }, "Gain",
        juce::NormalisableRange<float> (0.0f, 18.0f, 0.1f), 0.0f, dbAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ClipperParamIDs::clipSlope, 1 }, "Slope",
        juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 25.0f, slopeAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ClipperParamIDs::clipCeiling, 1 }, "Ceiling",
        juce::NormalisableRange<float> (-12.0f, 0.0f, 0.1f), -0.3f, ceilAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ClipperParamIDs::clipMix, 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pctAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { ClipperParamIDs::clipOutput, 1 }, "Output",
        juce::NormalisableRange<float> (-18.0f, 6.0f, 0.1f), 0.0f, dbAttrs));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { ClipperParamIDs::clipOversampling, 1 }, "Oversampling",
        ClipperParamIDs::osChoices, 2)); // 4x HQ par défaut

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ClipperParamIDs::clipUnityGain, 1 }, "1:1 Monitor", false));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { ClipperParamIDs::clipDelta, 1 }, "Delta", false));

    return layout;
}

//==============================================================================
const juce::String MeowClipperAudioProcessor::getName() const { return JucePlugin_Name; }
bool MeowClipperAudioProcessor::acceptsMidi() const  { return false; }
bool MeowClipperAudioProcessor::producesMidi() const { return false; }
bool MeowClipperAudioProcessor::isMidiEffect() const { return false; }
double MeowClipperAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int MeowClipperAudioProcessor::getNumPrograms() { return 1; }
int MeowClipperAudioProcessor::getCurrentProgram() { return 0; }
void MeowClipperAudioProcessor::setCurrentProgram (int) {}
const juce::String MeowClipperAudioProcessor::getProgramName (int) { return {}; }
void MeowClipperAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void MeowClipperAudioProcessor::resetMetersInternal()
{
    maxInHoldDb  .store (-60.0f, std::memory_order_relaxed);
    maxOutHoldDb .store (-60.0f, std::memory_order_relaxed);
    maxClipHoldDb.store (0.0f,   std::memory_order_relaxed);
}

void MeowClipperAudioProcessor::resetClipperStates (double effSr)
{
    const double baseSr   = juce::jmax (8000.0, currentSampleRate.load());
    const bool  active    = apvts.getRawParameterValue (ClipperParamIDs::clipIn)->load() > 0.5f;
    const float gainDb    = apvts.getRawParameterValue (ClipperParamIDs::clipGain)->load();
    const float slopePct  = apvts.getRawParameterValue (ClipperParamIDs::clipSlope)->load();
    const float ceilDb    = apvts.getRawParameterValue (ClipperParamIDs::clipCeiling)->load();
    const float mixPct    = apvts.getRawParameterValue (ClipperParamIDs::clipMix)->load();
    const float outputDb  = apvts.getRawParameterValue (ClipperParamIDs::clipOutput)->load();
    const bool  unityOn   = apvts.getRawParameterValue (ClipperParamIDs::clipUnityGain)->load() > 0.5f;
    const bool  deltaOn   = apvts.getRawParameterValue (ClipperParamIDs::clipDelta)->load() > 0.5f;

    gainLinSmooth   .reset (effSr, 0.015);
    gainLinSmooth   .setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDb));

    slopeSmooth     .reset (effSr, 0.015);
    slopeSmooth     .setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, slopePct * 0.01f));

    ceilingLinSmooth.reset (effSr, 0.015);
    ceilingLinSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (ceilDb));

    mixSmooth       .reset (effSr, 0.015);
    mixSmooth       .setCurrentAndTargetValue (juce::jlimit (0.0f, 1.0f, mixPct * 0.01f));

    bypassMixSmooth .reset (effSr, 0.015);
    bypassMixSmooth .setCurrentAndTargetValue (active ? 1.0f : 0.0f);

    deltaMixSmooth  .reset (effSr, 0.015);
    deltaMixSmooth  .setCurrentAndTargetValue ((deltaOn && active) ? 1.0f : 0.0f);

    outputLinSmooth .reset (baseSr, 0.015);
    outputLinSmooth .setCurrentAndTargetValue (active ? juce::Decibels::decibelsToGain (outputDb) : 1.0f);

    unityCompSmooth .reset (baseSr, 0.020);
    unityCompSmooth .setCurrentAndTargetValue ((unityOn && active && ! deltaOn) ? juce::Decibels::decibelsToGain (-gainDb) : 1.0f);
}

void MeowClipperAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate);

    lastOsMode       = juce::jlimit (0, 3, (int) apvts.getRawParameterValue (ClipperParamIDs::clipOversampling)->load());
    const int factor = 1 << lastOsMode;
    effectiveOsFactor.store (factor, std::memory_order_relaxed);

    preparedBlockSize = juce::jmax (samplesPerBlock, 1024);
    const size_t maxBlock = (size_t) preparedBlockSize;
    os2x.initProcessing (maxBlock); os2x.reset();
    os4x.initProcessing (maxBlock); os4x.reset();
    os8x.initProcessing (maxBlock); os8x.reset();

    resetClipperStates (sampleRate * (double) factor);
    resetMetersInternal();

    dspMeterInDb   = -60.0f;
    dspMeterOutDb  = -60.0f;
    dspMeterClipDb = 0.0f;
    smoothInDb  .store (-60.0f, std::memory_order_relaxed);
    smoothOutDb .store (-60.0f, std::memory_order_relaxed);
    smoothClipDb.store (0.0f,   std::memory_order_relaxed);
    outputPeaks[0].store (0.0f);
    outputPeaks[1].store (0.0f);

    updateTotalLatency();
}

void MeowClipperAudioProcessor::updateTotalLatency()
{
    const int osMode = juce::jlimit (0, 3, (int) apvts.getRawParameterValue (ClipperParamIDs::clipOversampling)->load());
    int totalLat = 0;
    if      (osMode == 1) totalLat = juce::roundToInt (os2x.getLatencyInSamples());
    else if (osMode == 2) totalLat = juce::roundToInt (os4x.getLatencyInSamples());
    else if (osMode == 3) totalLat = juce::roundToInt (os8x.getLatencyInSamples());
    setLatencySamples (totalLat);
}

void MeowClipperAudioProcessor::handleAsyncUpdate()
{
    if (latencyNeedsUpdate.exchange (false))
        updateTotalLatency();
}

void MeowClipperAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool MeowClipperAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainOutputChannelSet() == layouts.getMainInputChannelSet();
}
#endif

//==============================================================================
void MeowClipperAudioProcessor::processClipperCore (float* ch0, float* ch1, int numSamples,
                                                    bool clipActive,
                                                    float& blockMaxIn, float& blockMaxOutClip, float& blockMaxClipDb) noexcept
{
    const bool isStereo = (ch1 != nullptr);

    for (int i = 0; i < numSamples; ++i)
    {
        const float gainLin   = gainLinSmooth   .getNextValue();
        const float slope01   = slopeSmooth     .getNextValue();
        const float ceilLin   = ceilingLinSmooth.getNextValue();
        const float mix01     = mixSmooth       .getNextValue();
        const float bypassWet = bypassMixSmooth .getNextValue();
        const float deltaMix  = deltaMixSmooth  .getNextValue();

        const float raw0 = (ch0 != nullptr) ? ch0[i] : 0.0f;
        const float raw1 = isStereo ? ch1[i] : raw0;
        const float raws[2] { raw0, raw1 };

        float outSample[2] { raw0, raw1 };

        for (int ch = 0; ch < (isStereo ? 2 : 1); ++ch)
        {
            const float raw    = raws[ch];
            const float driven = raw * gainLin;

            // 1) Clipping continu Hard <-> Soft (SLOPE)
            const float clipped = shapeSample (driven, ceilLin, slope01);

            // 2) Mix parallèle 100 % aligné en phase dans le bloc oversamplé
            const float parallelOut = raw + mix01 * (clipped - raw);

            // 3) Mode DELTA : écoute uniquement la crête rabotée
            const float deltaSig  = (clipped - driven) * mix01;
            const float processed = parallelOut + deltaMix * (deltaSig - parallelOut);

            // 4) Bypass doux 15 ms sans clic
            outSample[ch] = raw + bypassWet * (processed - raw);

            // 5) Télémétrie temps réel
            const float absIn      = std::abs (clipActive ? driven : raw);
            const float absClipped = std::abs (clipActive ? parallelOut : raw);
            if (absIn > blockMaxIn)           blockMaxIn      = absIn;
            if (absClipped > blockMaxOutClip) blockMaxOutClip = absClipped;

            if (clipActive && mix01 > 0.001f && absIn > 1.0e-4f)
            {
                const float absWet = std::abs (clipped);
                if (absIn > absWet + 1.0e-5f)
                {
                    const float shavedDb = MeowDsp::fastGainToDb (absIn / juce::jmax (1.0e-5f, absWet), 0.0f) * mix01;
                    if (shavedDb > blockMaxClipDb)
                        blockMaxClipDb = shavedDb;
                }
            }
        }

        if (ch0 != nullptr) ch0[i] = outSample[0];
        if (isStereo)       ch1[i] = outSample[1];
    }
}

//==============================================================================
void MeowClipperAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int totalIn  = getTotalNumInputChannels();
    const int totalOut = getTotalNumOutputChannels();
    for (int i = totalIn; i < totalOut; ++i)
        buffer.clear (i, 0, buffer.getNumSamples());

    const int numSamples  = buffer.getNumSamples();
    const int numChannels = juce::jmin (totalIn, 2);
    if (numSamples <= 0 || numChannels <= 0)
        return;

    if (resetMetersFlag.exchange (false, std::memory_order_relaxed))
        resetMetersInternal();

    const bool  clipActive = apvts.getRawParameterValue (ClipperParamIDs::clipIn)->load() > 0.5f;
    const float gainDb     = apvts.getRawParameterValue (ClipperParamIDs::clipGain)->load();
    const float slopePct   = apvts.getRawParameterValue (ClipperParamIDs::clipSlope)->load();
    const float ceilDb     = apvts.getRawParameterValue (ClipperParamIDs::clipCeiling)->load();
    const float mixPct     = apvts.getRawParameterValue (ClipperParamIDs::clipMix)->load();
    const float outputDb   = apvts.getRawParameterValue (ClipperParamIDs::clipOutput)->load();
    const int   osMode     = juce::jlimit (0, 3, (int) apvts.getRawParameterValue (ClipperParamIDs::clipOversampling)->load());
    const bool  unityOn    = apvts.getRawParameterValue (ClipperParamIDs::clipUnityGain)->load() > 0.5f;
    const bool  deltaOn    = apvts.getRawParameterValue (ClipperParamIDs::clipDelta)->load() > 0.5f;

    const int    osFactor = 1 << osMode;
    const double sr       = juce::jmax (8000.0, currentSampleRate.load());
    const double effSr    = sr * (double) osFactor;
    effectiveOsFactor.store (osFactor, std::memory_order_relaxed);

    if (osMode != lastOsMode)
    {
        os2x.reset(); os4x.reset(); os8x.reset();
        lastOsMode = osMode;
        resetClipperStates (effSr);
        latencyNeedsUpdate.store (true);
        triggerAsyncUpdate();
    }

    const float ceilLin = MeowDsp::fastDbToGain (ceilDb);
    gainLinSmooth   .setTargetValue (MeowDsp::fastDbToGain (gainDb));
    slopeSmooth     .setTargetValue (juce::jlimit (0.0f, 1.0f, slopePct * 0.01f));
    ceilingLinSmooth.setTargetValue (ceilLin);
    mixSmooth       .setTargetValue (juce::jlimit (0.0f, 1.0f, mixPct * 0.01f));
    bypassMixSmooth .setTargetValue (clipActive ? 1.0f : 0.0f);
    deltaMixSmooth  .setTargetValue ((deltaOn && clipActive) ? 1.0f : 0.0f);
    outputLinSmooth .setTargetValue (clipActive ? MeowDsp::fastDbToGain (outputDb) : 1.0f);
    unityCompSmooth .setTargetValue ((unityOn && clipActive && ! deltaOn) ? MeowDsp::fastDbToGain (-gainDb) : 1.0f);

    float blockMaxIn      = 0.0f;
    float blockMaxOutClip = 0.0f;
    float blockMaxClipDb  = 0.0f;

    int offset = 0;
    while (offset < numSamples)
    {
        const int chunkLen = juce::jmin (preparedBlockSize, numSamples - offset);
        juce::dsp::AudioBlock<float> fullBlock (buffer);
        auto subBlock = fullBlock.getSubBlock ((size_t) offset, (size_t) chunkLen)
                                 .getSubsetChannelBlock (0, (size_t) numChannels);

        auto runOversampled = [&] (juce::dsp::Oversampling<float>& os)
        {
            auto osBlock  = os.processSamplesUp (subBlock);
            const int osN = (int) osBlock.getNumSamples();
            float* c0 = osBlock.getChannelPointer (0);
            float* c1 = (numChannels > 1) ? osBlock.getChannelPointer (1) : nullptr;
            processClipperCore (c0, c1, osN, clipActive, blockMaxIn, blockMaxOutClip, blockMaxClipDb);
            os.processSamplesDown (subBlock);
        };

        if      (osMode == 1) runOversampled (os2x);
        else if (osMode == 2) runOversampled (os4x);
        else if (osMode == 3) runOversampled (os8x);
        else
        {
            float* c0 = subBlock.getChannelPointer (0);
            float* c1 = (numChannels > 1) ? subBlock.getChannelPointer (1) : nullptr;
            processClipperCore (c0, c1, chunkLen, clipActive, blockMaxIn, blockMaxOutClip, blockMaxClipDb);
        }
        offset += chunkLen;
    }

    // Garde-fou brickwall post-downsampling
    if (clipActive && ! deltaOn && ! unityOn && mixPct >= 99.5f)
    {
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* s = buffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                if (s[i] >  ceilLin) s[i] =  ceilLin;
                if (s[i] < -ceilLin) s[i] = -ceilLin;
            }
        }
    }

    // Gain de sortie OUTPUT + compensation 1:1 MONITOR
    if (outputLinSmooth.isSmoothing() || unityCompSmooth.isSmoothing()
        || std::abs (outputLinSmooth.getTargetValue() - 1.0f) > 1.0e-4f
        || std::abs (unityCompSmooth.getTargetValue() - 1.0f) > 1.0e-4f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = outputLinSmooth.getNextValue() * unityCompSmooth.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.getWritePointer (ch)[i] *= g;
        }
    }

    const float finalOutPeakL = buffer.getMagnitude (0, 0, numSamples);
    const float finalOutPeakR = (numChannels > 1) ? buffer.getMagnitude (1, 0, numSamples) : finalOutPeakL;
    const float finalOutPeak  = juce::jmax (finalOutPeakL, finalOutPeakR);

    {
        const float dtSec     = (float) numSamples / (float) sr;
        const float targetIn  = juce::jlimit (-60.0f, 18.0f, MeowDsp::fastGainToDb (blockMaxIn,      -60.0f));
        const float targetOut = juce::jlimit (-60.0f, 12.0f, MeowDsp::fastGainToDb (blockMaxOutClip, -60.0f));
        const float targetClp = juce::jlimit (  0.0f, 36.0f, blockMaxClipDb);

        const float inC  = std::exp (-dtSec / (targetIn  > dspMeterInDb   ? 0.010f : 0.130f));
        const float outC = std::exp (-dtSec / (targetOut > dspMeterOutDb  ? 0.010f : 0.130f));
        const float clpC = std::exp (-dtSec / (targetClp > dspMeterClipDb ? 0.012f : 0.150f));

        dspMeterInDb   = inC  * dspMeterInDb   + (1.0f - inC)  * targetIn;
        dspMeterOutDb  = outC * dspMeterOutDb  + (1.0f - outC) * targetOut;
        dspMeterClipDb = clpC * dspMeterClipDb + (1.0f - clpC) * targetClp;
        if (dspMeterInDb   < -59.7f) dspMeterInDb   = -60.0f;
        if (dspMeterOutDb  < -59.7f) dspMeterOutDb  = -60.0f;
        if (dspMeterClipDb <  0.02f) dspMeterClipDb =   0.0f;

        smoothInDb  .store (dspMeterInDb,   std::memory_order_relaxed);
        smoothOutDb .store (dspMeterOutDb,  std::memory_order_relaxed);
        smoothClipDb.store (dspMeterClipDb, std::memory_order_relaxed);

        const float curInHold  = juce::jlimit (-60.0f, 18.0f, MeowDsp::fastGainToDb (blockMaxIn,   -60.0f));
        const float curOutHold = juce::jlimit (-60.0f, 12.0f, MeowDsp::fastGainToDb (finalOutPeak, -60.0f));

        float prevIn  = maxInHoldDb.load (std::memory_order_relaxed);
        if (curInHold > prevIn) maxInHoldDb.store (curInHold, std::memory_order_relaxed);

        float prevOut = maxOutHoldDb.load (std::memory_order_relaxed);
        if (curOutHold > prevOut) maxOutHoldDb.store (curOutHold, std::memory_order_relaxed);

        float prevClp = maxClipHoldDb.load (std::memory_order_relaxed);
        if (targetClp > prevClp) maxClipHoldDb.store (targetClp, std::memory_order_relaxed);

        audioBlockCounter.fetch_add (1u, std::memory_order_relaxed);
    }

    updateAtomicPeak (outputPeaks[0], finalOutPeakL);
    updateAtomicPeak (outputPeaks[1], finalOutPeakR);
}

//==============================================================================
float MeowClipperAudioProcessor::consumeOutputPeak (int channel) noexcept
{
    return outputPeaks[juce::jlimit (0, 1, channel)].exchange (0.0f, std::memory_order_relaxed);
}

bool MeowClipperAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* MeowClipperAudioProcessor::createEditor() { return new MeowClipperAudioProcessorEditor (*this); }

void MeowClipperAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void MeowClipperAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeowClipperAudioProcessor();
}
