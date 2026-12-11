/*
  ==============================================================================

    PluginProcessor.cpp  —  CERVEAU AUDIO DE MEOW EQ (v2)

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String formatFrequency (float hz, int)
    {
        if (hz >= 1000.0f)
            return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz";
        return juce::String (juce::roundToInt (hz)) + " Hz";
    }

    float parseFrequency (const juce::String& text)
    {
        auto lower = text.trim().toLowerCase();
        const bool isKilo = lower.containsChar ('k');
        const float val = lower.retainCharacters ("0123456789.,").replaceCharacter (',', '.').getFloatValue();
        return isKilo ? val * 1000.0f : val;
    }

    juce::String formatDb (float db, int)
    {
        if (std::abs (db) < 0.05f) return "0.0 dB";
        return (db > 0.0f ? "+" : "") + juce::String (db, 1) + " dB";
    }

    juce::String formatQ (float q, int)
    {
        return juce::String (q, 2);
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
MeowEqAudioProcessor::MeowEqAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MeowEqParams", createParameterLayout())
{
    peakLevels[0].store (0.0f);
    peakLevels[1].store (0.0f);
    lastBandOn.fill (true);
    lastBandFreqs.fill (-1.0f);
    lastBandGains.fill (-999.0f);
    lastBandQs.fill (-1.0f);
    lastBandTypes.fill (-1);
}

MeowEqAudioProcessor::~MeowEqAudioProcessor()
{
    cancelPendingUpdate();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MeowEqAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto freqAttrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatFrequency).withValueFromStringFunction (parseFrequency);
    auto dbAttrs   = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatDb).withValueFromStringFunction (parseFloatSimple);
    auto qAttrs    = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatQ).withValueFromStringFunction (parseFloatSimple);

    // Vrai mapping logarithmique continu 20 Hz - 20 kHz (1:1 avec l'axe X de la courbe EQ !)
    juce::NormalisableRange<float> fullFreqRange (
        20.0f, 20000.0f,
        [] (float start, float end, float proportion)
        {
            return start * std::pow (end / start, juce::jlimit (0.0f, 1.0f, proportion));
        },
        [] (float start, float end, float value)
        {
            return std::log (juce::jlimit (start, end, value) / start) / std::log (end / start);
        });
    juce::NormalisableRange<float> qRange        (0.30f, 10.0f, 0.01f, 0.40f);
    juce::NormalisableRange<float> bandGainRange (-12.0f, 12.0f, 0.05f);
    juce::NormalisableRange<float> outGainRange  (-24.0f, 12.0f, 0.1f);

    // Filtres Low Cut / High Cut façon FabFilter Pro-Q 4 — DÉSACTIVÉS PAR DÉFAUT (12 dB/oct, Q = 0.71 plat) !
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { EqParamIDs::lowCutOn, 1 }, "Low Cut On", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { EqParamIDs::lowCutFreq, 1 }, "Low Cut Freq", fullFreqRange, 80.0f, freqAttrs));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { EqParamIDs::lowCutQ, 1 }, "Low Cut Q", qRange, 0.71f, qAttrs));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { EqParamIDs::lowCutSlope, 1 }, "Low Cut Slope", EqParamIDs::slopeChoices, 1)); // 12 dB/oct (Pro-Q 4)

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { EqParamIDs::highCutOn, 1 }, "High Cut On", false));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { EqParamIDs::highCutFreq, 1 }, "High Cut Freq", fullFreqRange, 16000.0f, freqAttrs));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { EqParamIDs::highCutQ, 1 }, "High Cut Q", qRange, 0.71f, qAttrs));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { EqParamIDs::highCutSlope, 1 }, "High Cut Slope", EqParamIDs::slopeChoices, 1)); // 12 dB/oct (Pro-Q 4)

    // Les 5 bandes paramétriques libres avec bouton ON/OFF individuel
    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const auto& spec = EqParamIDs::bands[(size_t) b];
        layout.add (std::make_unique<juce::AudioParameterBool> (
            juce::ParameterID { spec.onId, 1 }, juce::String (spec.name) + " On", true));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { spec.freqId, 1 }, juce::String (spec.name) + " Freq", fullFreqRange, spec.defaultFreq, freqAttrs));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { spec.gainId, 1 }, juce::String (spec.name) + " Gain", bandGainRange, 0.0f, dbAttrs));
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { spec.qId, 1 }, juce::String (spec.name) + " Q", qRange, spec.defaultQ, qAttrs));
        layout.add (std::make_unique<juce::AudioParameterChoice> (
            juce::ParameterID { spec.typeId, 1 }, juce::String (spec.name) + " Type", EqParamIDs::bandTypeChoices, spec.defaultType));
    }

    // Active global, Mode Phase et Output Gain
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { EqParamIDs::eqIn, 1 }, "EQ Active", true));
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { EqParamIDs::zeroLatency, 1 }, "Zero Latency", true));
    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { EqParamIDs::oversampling, 1 }, "Oversampling", EqParamIDs::osChoices, 0));
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { EqParamIDs::outputGain, 1 }, "Output Gain", outGainRange, 0.0f, dbAttrs));

    return layout;
}

//==============================================================================
const juce::String MeowEqAudioProcessor::getName() const { return JucePlugin_Name; }
bool MeowEqAudioProcessor::acceptsMidi() const  { return false; }
bool MeowEqAudioProcessor::producesMidi() const { return false; }
bool MeowEqAudioProcessor::isMidiEffect() const { return false; }
double MeowEqAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int MeowEqAudioProcessor::getNumPrograms() { return 1; }
int MeowEqAudioProcessor::getCurrentProgram() { return 0; }
void MeowEqAudioProcessor::setCurrentProgram (int) {}
const juce::String MeowEqAudioProcessor::getProgramName (int) { return {}; }
void MeowEqAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void MeowEqAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate);

    lastZeroLatencyMode = apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() > 0.5f;
    lastOs2xEnabled     = apvts.getRawParameterValue (EqParamIDs::oversampling)->load() > 0.5f;
    const double effSr  = (lastZeroLatencyMode && lastOs2xEnabled) ? (sampleRate * 2.0) : sampleRate;

    for (int ch = 0; ch < 2; ++ch)
    {
        for (int s = 0; s < maxCutStages; ++s)
        {
            lowCut[ch][s].reset();
            highCut[ch][s].reset();
        }
        for (int b = 0; b < EqParamIDs::numEqBands; ++b)
            eqBands[ch][b].reset();

        const bool engaged = apvts.getRawParameterValue (EqParamIDs::eqIn)->load() > 0.5f;
        eqWetMix[ch].reset (effSr, 0.015);
        eqWetMix[ch].setCurrentAndTargetValue (engaged ? 1.0f : 0.0f);
        soloWetMix[ch].reset (sampleRate, 0.015);
        soloWetMix[ch].setCurrentAndTargetValue (0.0f);
        soloFilters[ch][0].reset();
        soloFilters[ch][1].reset();
        dryDelayBuf[ch].fill (0.0f);
    }

    lastSoloBand = -1;
    lastSoloType = -1;
    lastSoloFreq = -1.0f;
    lastSoloQ    = -1.0f;

    dryDelayWritePos = 0;
    dryWorkBuffer.setSize (2, juce::jmax (samplesPerBlock, 4096));
    dryWorkBuffer.clear();
    soloPreBuffer.setSize (2, juce::jmax (samplesPerBlock, 4096));
    soloPreBuffer.clear();

    modeMuteRamp.reset (sampleRate, 0.012);
    modeMuteRamp.setCurrentAndTargetValue (1.0f);

    preparedBlockSize = juce::jmax (samplesPerBlock, 1024);
    const size_t maxBlock = (size_t) preparedBlockSize;
    os2x.initProcessing (maxBlock);
    os2x.reset();

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = sampleRate;
    spec.maximumBlockSize = (juce::uint32) maxBlock;
    spec.numChannels      = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());

    outputGainProcessor.setRampDurationSeconds (0.025);
    outputGainProcessor.setGainDecibels (apvts.getRawParameterValue (EqParamIDs::outputGain)->load());
    outputGainProcessor.prepare (spec);

    updateFilters (true, effSr);
    rebuildLinearPhaseFir();
    linearPhaseConv.prepare (spec);

    updateTotalLatency();

    monitorFifo.reset();
    monitorBuffer.fill (0.0f);
    peakLevels[0].store (0.0f);
    peakLevels[1].store (0.0f);
}

void MeowEqAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool MeowEqAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainOutputChannelSet() == layouts.getMainInputChannelSet();
}
#endif

//==============================================================================
void MeowEqAudioProcessor::rebuildLinearPhaseFir()
{
    const double sr = juce::jmax (44100.0, currentSampleRate.load());
    const float maxFreq = (float) (sr * 0.45);

    const bool  lcOn      = apvts.getRawParameterValue (EqParamIDs::lowCutOn)->load() > 0.5f;
    const float lowFreq   = juce::jmin (apvts.getRawParameterValue (EqParamIDs::lowCutFreq)->load(), maxFreq);
    const float lowQ      = apvts.getRawParameterValue (EqParamIDs::lowCutQ)->load();
    const int   lowSlope  = (int) apvts.getRawParameterValue (EqParamIDs::lowCutSlope)->load();

    const bool  hcOn      = apvts.getRawParameterValue (EqParamIDs::highCutOn)->load() > 0.5f;
    const float highFreq  = juce::jmin (apvts.getRawParameterValue (EqParamIDs::highCutFreq)->load(), maxFreq);
    const float highQ     = apvts.getRawParameterValue (EqParamIDs::highCutQ)->load();
    const int   highSlope = (int) apvts.getRawParameterValue (EqParamIDs::highCutSlope)->load();

    std::array<MeowBiquadCoeffs64, maxCutStages> lowCoeffs {}, highCoeffs {};
    const int numLowStages  = lcOn ? EqParamIDs::designProQCutStages (true,  lowFreq,  sr, lowSlope,  lowQ,  lowCoeffs)  : 0;
    const int numHighStages = hcOn ? EqParamIDs::designProQCutStages (false, highFreq, sr, highSlope, highQ, highCoeffs) : 0;

    std::array<juce::dsp::IIR::Coefficients<float>::Ptr, EqParamIDs::numEqBands> bandCoeffs;
    std::array<bool, EqParamIDs::numEqBands> bandActive {};
    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const auto& spec = EqParamIDs::bands[(size_t) b];
        bandActive[(size_t) b] = apvts.getRawParameterValue (spec.onId)->load() > 0.5f;
        if (bandActive[(size_t) b])
        {
            const float freq    = juce::jmin (apvts.getRawParameterValue (spec.freqId)->load(), maxFreq);
            const float gainLin = juce::Decibels::decibelsToGain (apvts.getRawParameterValue (spec.gainId)->load());
            const float q       = juce::jmax (0.1f, apvts.getRawParameterValue (spec.qId)->load());
            const int   typeIdx = (int) apvts.getRawParameterValue (spec.typeId)->load();
            bandCoeffs[(size_t) b] = EqParamIDs::makeBandPtrCoeffs (typeIdx, sr, freq, q, gainLin);
        }
    }

    std::vector<float> fftBuf ((size_t) firSize * 2, 0.0f);
    for (int k = 0; k <= firHalfSize; ++k)
    {
        const double freq = (double) k * sr / (double) firSize;
        double mag = 1.0;
        for (int s = 0; s < numLowStages;  ++s) mag *= std::abs (lowCoeffs [(size_t) s].evalComplex (freq, sr));
        for (int s = 0; s < numHighStages; ++s) mag *= std::abs (highCoeffs[(size_t) s].evalComplex (freq, sr));
        for (int b = 0; b < EqParamIDs::numEqBands; ++b)
            if (bandActive[(size_t) b] && bandCoeffs[(size_t) b] != nullptr)
                mag *= bandCoeffs[(size_t) b]->getMagnitudeForFrequency (freq, sr);

        fftBuf[(size_t) (2 * k)]     = (float) mag;
        fftBuf[(size_t) (2 * k + 1)] = 0.0f;
    }

    firFft.performRealOnlyInverseTransform (fftBuf.data());

    juce::AudioBuffer<float> irBuffer (1, firSize);
    float* ir = irBuffer.getWritePointer (0);
    for (int n = 0; n < firSize; ++n)
    {
        const int srcIdx = (n + firHalfSize) & (firSize - 1);
        const float hann = 0.5f * (1.0f - std::cos (juce::MathConstants<float>::twoPi * (float) n / (float) firSize));
        ir[n] = fftBuf[(size_t) srcIdx] * hann;
    }

    linearPhaseConv.loadImpulseResponse (std::move (irBuffer), sr,
                                         juce::dsp::Convolution::Stereo::no,
                                         juce::dsp::Convolution::Trim::no,
                                         juce::dsp::Convolution::Normalise::no);
}

void MeowEqAudioProcessor::updateTotalLatency()
{
    const bool isZeroLat = apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() > 0.5f;
    const bool osOn      = apvts.getRawParameterValue (EqParamIDs::oversampling)->load() > 0.5f;
    if (isZeroLat)
        setLatencySamples (osOn ? juce::roundToInt (os2x.getLatencyInSamples()) : 0);
    else
        setLatencySamples (firHalfSize + linearPhaseConv.getLatency());
}

void MeowEqAudioProcessor::handleAsyncUpdate()
{
    if (firNeedsRebuild.exchange (false))
        rebuildLinearPhaseFir();

    if (latencyNeedsUpdate.exchange (false))
        updateTotalLatency();
}

//==============================================================================
void MeowEqAudioProcessor::updateFilters (bool forceUpdate, double filterSr)
{
    const double sr = juce::jmax (8000.0, filterSr);
    const bool srChanged = (std::abs (sr - lastFilterSr) > 1.0);
    if (srChanged)
    {
        forceUpdate  = true;
        lastFilterSr = sr;
    }

    const float maxFreq = (float) (sr * 0.45);
    bool anyChanged = false;

    const bool  lcOn     = apvts.getRawParameterValue (EqParamIDs::lowCutOn)->load() > 0.5f;
    const float lowFreq  = juce::jmin (apvts.getRawParameterValue (EqParamIDs::lowCutFreq)->load(), maxFreq);
    const float lowQ     = apvts.getRawParameterValue (EqParamIDs::lowCutQ)->load();
    const int   lowSlope = (int) apvts.getRawParameterValue (EqParamIDs::lowCutSlope)->load();
    if (forceUpdate || lcOn != lastLowCutOn || lowFreq != lastLowCutFreq || lowQ != lastLowCutQ || lowSlope != lastLowCutSlope)
    {
        anyChanged = true;
        std::array<MeowBiquadCoeffs64, maxCutStages> stageCoeffs {};
        const int lowStages = EqParamIDs::designProQCutStages (true, lowFreq, sr, lowSlope, lowQ, stageCoeffs);
        if (lowStages != lowCutActiveStages || lcOn != lastLowCutOn || lowSlope != lastLowCutSlope || srChanged)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < maxCutStages; ++s)
                    lowCut[ch][s].reset();
            lowCutActiveStages = lowStages;
        }
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < lowStages; ++s)
                lowCut[ch][s].setCoeffs (stageCoeffs[(size_t) s]);

        lastLowCutOn    = lcOn;
        lastLowCutFreq  = lowFreq;
        lastLowCutQ     = lowQ;
        lastLowCutSlope = lowSlope;
    }

    const bool  hcOn      = apvts.getRawParameterValue (EqParamIDs::highCutOn)->load() > 0.5f;
    const float highFreq  = juce::jmin (apvts.getRawParameterValue (EqParamIDs::highCutFreq)->load(), maxFreq);
    const float highQ     = apvts.getRawParameterValue (EqParamIDs::highCutQ)->load();
    const int   highSlope = (int) apvts.getRawParameterValue (EqParamIDs::highCutSlope)->load();
    if (forceUpdate || hcOn != lastHighCutOn || highFreq != lastHighCutFreq || highQ != lastHighCutQ || highSlope != lastHighCutSlope)
    {
        anyChanged = true;
        std::array<MeowBiquadCoeffs64, maxCutStages> stageCoeffs {};
        const int highStages = EqParamIDs::designProQCutStages (false, highFreq, sr, highSlope, highQ, stageCoeffs);
        if (highStages != highCutActiveStages || hcOn != lastHighCutOn || highSlope != lastHighCutSlope || srChanged)
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int s = 0; s < maxCutStages; ++s)
                    highCut[ch][s].reset();
            highCutActiveStages = highStages;
        }
        for (int ch = 0; ch < 2; ++ch)
            for (int s = 0; s < highStages; ++s)
                highCut[ch][s].setCoeffs (stageCoeffs[(size_t) s]);

        lastHighCutOn    = hcOn;
        lastHighCutFreq  = highFreq;
        lastHighCutQ     = highQ;
        lastHighCutSlope = highSlope;
    }

    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const auto& spec = EqParamIDs::bands[(size_t) b];
        const bool  bOn     = apvts.getRawParameterValue (spec.onId)->load() > 0.5f;
        const float freq    = juce::jmin (apvts.getRawParameterValue (spec.freqId)->load(), maxFreq);
        const float gainDb  = apvts.getRawParameterValue (spec.gainId)->load();
        const float q       = juce::jmax (0.1f, apvts.getRawParameterValue (spec.qId)->load());
        const int   typeIdx = (int) apvts.getRawParameterValue (spec.typeId)->load();

        if (forceUpdate || bOn != lastBandOn[(size_t) b]
                        || freq != lastBandFreqs[(size_t) b]
                        || gainDb != lastBandGains[(size_t) b]
                        || q != lastBandQs[(size_t) b]
                        || typeIdx != lastBandTypes[(size_t) b])
        {
            anyChanged = true;
            const float gainLin = juce::Decibels::decibelsToGain (gainDb);
            auto coeffs = EqParamIDs::makeBandArrayCoeffs (typeIdx, sr, freq, q, gainLin);

            if (typeIdx != lastBandTypes[(size_t) b] || bOn != lastBandOn[(size_t) b] || srChanged)
                for (int ch = 0; ch < 2; ++ch)
                    eqBands[ch][b].reset();

            for (int ch = 0; ch < 2; ++ch)
                *eqBands[ch][b].coefficients = coeffs;

            lastBandOn[(size_t) b]    = bOn;
            lastBandFreqs[(size_t) b] = freq;
            lastBandGains[(size_t) b] = gainDb;
            lastBandQs[(size_t) b]    = q;
            lastBandTypes[(size_t) b] = typeIdx;
        }
    }

    if (anyChanged && ! forceUpdate)
    {
        if (apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() <= 0.5f)
        {
            firNeedsRebuild.store (true);
            triggerAsyncUpdate();
        }
    }
}

void MeowEqAudioProcessor::processIirBlock (float* ch0, float* ch1, int numSamples) noexcept
{
    float* ptrs[2] { ch0, ch1 };
    for (int ch = 0; ch < 2; ++ch)
    {
        float* samples = ptrs[ch];
        if (samples == nullptr) continue;

        for (int i = 0; i < numSamples; ++i)
        {
            const float dry = samples[i];
            double cutSig = (double) dry;

            if (lastLowCutOn)
                for (int s = 0; s < lowCutActiveStages; ++s)
                    cutSig = lowCut[ch][s].processSample (cutSig);

            if (lastHighCutOn)
                for (int s = 0; s < highCutActiveStages; ++s)
                    cutSig = highCut[ch][s].processSample (cutSig);

            float wet = (float) cutSig;
            for (int b = 0; b < EqParamIDs::numEqBands; ++b)
                if (lastBandOn[(size_t) b])
                    wet = eqBands[ch][b].processSample (wet);

            const float mix = eqWetMix[ch].getNextValue();
            samples[i] = dry + mix * (wet - dry);
        }
    }
}

//==============================================================================
void MeowEqAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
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

    const double baseSr   = juce::jmax (8000.0, currentSampleRate.load());
    const bool isZeroLat  = apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() > 0.5f;
    const bool os2xOn     = apvts.getRawParameterValue (EqParamIDs::oversampling)->load() > 0.5f;
    const double effIirSr = (isZeroLat && os2xOn) ? (baseSr * 2.0) : baseSr;

    if (isZeroLat != lastZeroLatencyMode || os2xOn != lastOs2xEnabled)
    {
        lastZeroLatencyMode = isZeroLat;
        lastOs2xEnabled     = os2xOn;
        os2x.reset();
        const float curWet = (apvts.getRawParameterValue (EqParamIDs::eqIn)->load() > 0.5f) ? 1.0f : 0.0f;
        eqWetMix[0].reset (effIirSr, 0.015);
        eqWetMix[1].reset (effIirSr, 0.015);
        eqWetMix[0].setCurrentAndTargetValue (curWet);
        eqWetMix[1].setCurrentAndTargetValue (curWet);

        modeMuteRamp.setCurrentAndTargetValue (0.0f);
        modeMuteRamp.setTargetValue (1.0f);
        if (! isZeroLat) firNeedsRebuild.store (true);
        latencyNeedsUpdate.store (true);
        triggerAsyncUpdate();
    }

    updateFilters (false, effIirSr);

    const int  reqSoloBand = soloBandIndex.load (std::memory_order_relaxed);
    const bool soloIsCut   = (reqSoloBand == soloLowCutIdx || reqSoloBand == soloHighCutIdx
                              || lastSoloBand == soloLowCutIdx || lastSoloBand == soloHighCutIdx);
    const int  safeSoloN   = juce::jmin (numSamples, soloPreBuffer.getNumSamples());
    if (soloIsCut)
    {
        for (int ch = 0; ch < numChannels; ++ch)
            soloPreBuffer.copyFrom (ch, 0, buffer, ch, 0, safeSoloN);
    }

    const float targetWet = (apvts.getRawParameterValue (EqParamIDs::eqIn)->load() > 0.5f) ? 1.0f : 0.0f;
    eqWetMix[0].setTargetValue (targetWet);
    eqWetMix[1].setTargetValue (targetWet);

    if (isZeroLat)
    {
        if (os2xOn)
        {
            // Découpe en sous-blocs <= preparedBlockSize (indispensable sous FL Studio en blocs variables)
            int offset = 0;
            while (offset < numSamples)
            {
                const int chunkLen = juce::jmin (preparedBlockSize, numSamples - offset);
                juce::dsp::AudioBlock<float> mainBlock (buffer);
                auto subBlock = mainBlock.getSubBlock ((size_t) offset, (size_t) chunkLen)
                                         .getSubsetChannelBlock (0, (size_t) numChannels);
                auto osBlock = os2x.processSamplesUp (subBlock);
                float* c0 = osBlock.getChannelPointer (0);
                float* c1 = (numChannels > 1) ? osBlock.getChannelPointer (1) : nullptr;
                processIirBlock (c0, c1, (int) osBlock.getNumSamples());
                os2x.processSamplesDown (subBlock);
                offset += chunkLen;
            }
        }
        else
        {
            float* c0 = buffer.getWritePointer (0);
            float* c1 = (numChannels > 1) ? buffer.getWritePointer (1) : nullptr;
            processIirBlock (c0, c1, numSamples);
        }
    }
    else
    {
        const int safeN = juce::jmin (numSamples, dryWorkBuffer.getNumSamples());
        for (int ch = 0; ch < numChannels; ++ch)
        {
            const float* src = buffer.getReadPointer (ch);
            float* dryDelayed = dryWorkBuffer.getWritePointer (ch);
            int wp = dryDelayWritePos;
            for (int i = 0; i < safeN; ++i)
            {
                dryDelayed[i] = dryDelayBuf[ch][(size_t) wp];
                dryDelayBuf[ch][(size_t) wp] = src[i];
                wp = (wp + 1) & (firHalfSize - 1);
            }
        }
        dryDelayWritePos = (dryDelayWritePos + safeN) & (firHalfSize - 1);

        juce::dsp::AudioBlock<float> eqBlock (buffer);
        juce::dsp::ProcessContextReplacing<float> eqCtx (eqBlock);
        linearPhaseConv.process (eqCtx);

        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* wetSamples = buffer.getWritePointer (ch);
            const float* drySamples = dryWorkBuffer.getReadPointer (ch);
            for (int i = 0; i < safeN; ++i)
            {
                const float mix = eqWetMix[ch].getNextValue();
                wetSamples[i] = drySamples[i] + mix * (wetSamples[i] - drySamples[i]);
            }
        }
    }

    if (modeMuteRamp.isSmoothing())
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float g = modeMuteRamp.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.getWritePointer (ch)[i] *= g;
        }
    }

    outputGainProcessor.setGainDecibels (apvts.getRawParameterValue (EqParamIDs::outputGain)->load());
    juce::dsp::AudioBlock<float> outBlock (buffer);
    juce::dsp::ProcessContextReplacing<float> outCtx (outBlock);
    outputGainProcessor.process (outCtx);

    // Envoie le spectre complet post-EQ vers l'Analyzer (reste lisible sur tout le spectre même en Solo !)
    if (numChannels > 0)
    {
        const float* r0 = buffer.getReadPointer (0);
        const float* r1 = (numChannels > 1) ? buffer.getReadPointer (1) : r0;

        int s1, n1, s2, n2;
        monitorFifo.prepareToWrite (numSamples, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i)
            monitorBuffer[(size_t) (s1 + i)] = 0.5f * (r0[i] + r1[i]);
        for (int i = 0; i < n2; ++i)
            monitorBuffer[(size_t) (s2 + i)] = 0.5f * (r0[n1 + i] + r1[n1 + i]);
        monitorFifo.finishedWrite (n1 + n2);
    }

    // Écoute Solo façon Pro-Q 4 :
    //  - Bandes 1-5 : écoute POST-EQ (on entend le boost/cut/Q en direct)
    //  - LOW CUT (5) / HIGH CUT (6) : écoute PRÉ-EQ de la zone coupée (pour vérifier qu'on ne mange rien d'utile !)
    const bool soloEngaged = (reqSoloBand >= 0 && reqSoloBand <= soloHighCutIdx);
    soloWetMix[0].setTargetValue (soloEngaged ? 1.0f : 0.0f);
    soloWetMix[1].setTargetValue (soloEngaged ? 1.0f : 0.0f);

    if (soloEngaged || soloWetMix[0].isSmoothing() || soloWetMix[1].isSmoothing())
    {
        const int activeIdx = soloEngaged ? reqSoloBand
                            : ((lastSoloBand >= 0 && lastSoloBand <= soloHighCutIdx) ? lastSoloBand : 0);

        float sFreq = 1000.0f;
        float sQ    = 0.71f;
        int   sType = EqParamIDs::TypeBell;
        bool  usePreEqSource = false;

        if (activeIdx == soloLowCutIdx)
        {
            sFreq = juce::jmin (apvts.getRawParameterValue (EqParamIDs::lowCutFreq)->load(), (float) (baseSr * 0.45));
            sQ    = 0.71f;
            sType = EqParamIDs::TypeLowCut;
            usePreEqSource = true;
        }
        else if (activeIdx == soloHighCutIdx)
        {
            sFreq = juce::jmin (apvts.getRawParameterValue (EqParamIDs::highCutFreq)->load(), (float) (baseSr * 0.45));
            sQ    = 0.71f;
            sType = EqParamIDs::TypeHighCut;
            usePreEqSource = true;
        }
        else
        {
            const auto& sSpec = EqParamIDs::bands[(size_t) activeIdx];
            sFreq = juce::jmin (apvts.getRawParameterValue (sSpec.freqId)->load(), (float) (baseSr * 0.45));
            sQ    = juce::jmax (0.1f, apvts.getRawParameterValue (sSpec.qId)->load());
            sType = (int) apvts.getRawParameterValue (sSpec.typeId)->load();
        }

        if (activeIdx != lastSoloBand || sType != lastSoloType || sFreq != lastSoloFreq || sQ != lastSoloQ)
        {
            if (activeIdx != lastSoloBand || sType != lastSoloType)
            {
                for (int ch = 0; ch < 2; ++ch)
                {
                    soloFilters[ch][0].reset();
                    soloFilters[ch][1].reset();
                }
            }
            const auto sCoeffs = EqParamIDs::makeSoloArrayCoeffs (sType, baseSr, sFreq, sQ);
            for (int ch = 0; ch < 2; ++ch)
            {
                *soloFilters[ch][0].coefficients = sCoeffs;
                *soloFilters[ch][1].coefficients = sCoeffs;
            }
            lastSoloBand = activeIdx;
            lastSoloType = sType;
            lastSoloFreq = sFreq;
            lastSoloQ    = sQ;
        }

        const float outGainLin = juce::Decibels::decibelsToGain (apvts.getRawParameterValue (EqParamIDs::outputGain)->load());
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* samples = buffer.getWritePointer (ch);
            const float* preSrc = (usePreEqSource && safeSoloN == numSamples) ? soloPreBuffer.getReadPointer (ch) : nullptr;
            for (int i = 0; i < numSamples; ++i)
            {
                const float eqSig   = samples[i];
                const float srcSig  = (preSrc != nullptr) ? (preSrc[i] * outGainLin) : eqSig;
                const float soloSig = soloFilters[ch][1].processSample (soloFilters[ch][0].processSample (srcSig));
                const float sm      = soloWetMix[ch].getNextValue();
                samples[i] = eqSig + sm * (soloSig - eqSig);
            }
        }
    }

    if (numChannels > 0)
    {
        updateAtomicPeak (peakLevels[0], buffer.getMagnitude (0, 0, numSamples));
        updateAtomicPeak (peakLevels[1], (numChannels > 1) ? buffer.getMagnitude (1, 0, numSamples) : buffer.getMagnitude (0, 0, numSamples));
    }
}

//==============================================================================
float MeowEqAudioProcessor::consumePeakLevel (int channel) noexcept
{
    return peakLevels[juce::jlimit (0, 1, channel)].exchange (0.0f, std::memory_order_relaxed);
}

int MeowEqAudioProcessor::pullMonitorSamples (float* destMono, int maxSamples) noexcept
{
    const int avail = juce::jmin (monitorFifo.getNumReady(), maxSamples);
    if (avail <= 0) return 0;

    int s1, n1, s2, n2;
    monitorFifo.prepareToRead (avail, s1, n1, s2, n2);
    if (n1 > 0) std::memcpy (destMono,      monitorBuffer.data() + s1, (size_t) n1 * sizeof (float));
    if (n2 > 0) std::memcpy (destMono + n1, monitorBuffer.data() + s2, (size_t) n2 * sizeof (float));
    monitorFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

bool MeowEqAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* MeowEqAudioProcessor::createEditor() { return new MeowEqAudioProcessorEditor (*this); }

void MeowEqAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void MeowEqAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeowEqAudioProcessor();
}
