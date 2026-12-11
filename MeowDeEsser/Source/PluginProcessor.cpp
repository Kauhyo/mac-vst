/*
  ==============================================================================

    PluginProcessor.cpp  —  CERVEAU AUDIO DE MEOW DE-ESSER (Esprit Waves DeEsser)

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

    juce::String formatThreshDb (float db, int)
    {
        if (std::abs (db) < 0.05f) return "0.0 dB";
        return juce::String (db, 1) + " dB";
    }

    juce::String formatRangeDb (float db, int)
    {
        if (db < 0.05f) return "0.0 dB";
        return "-" + juce::String (db, 1) + " dB";
    }

    juce::String formatFreqHz (float hz, int)
    {
        if (hz >= 1000.0f)
            return juce::String (hz / 1000.0f, hz >= 10000.0f ? 1 : 2) + " kHz";
        return juce::String (juce::roundToInt (hz)) + " Hz";
    }

    float parseFreqHz (const juce::String& text)
    {
        auto lower = text.trim().toLowerCase();
        const bool isKilo = lower.containsChar ('k');
        const float val = lower.retainCharacters ("0123456789.,").replaceCharacter (',', '.').getFloatValue();
        return isKilo ? val * 1000.0f : val;
    }

    juce::String formatQ (float q, int)
    {
        return "Q " + juce::String (q, 2);
    }

    float parseFloatSimple (const juce::String& text)
    {
        return text.trim().retainCharacters ("-0123456789.,").replaceCharacter (',', '.').getFloatValue();
    }

    float parseRangeSimple (const juce::String& text)
    {
        return std::abs (parseFloatSimple (text));
    }

    void updateAtomicPeak (std::atomic<float>& target, float newPeak) noexcept
    {
        float current = target.load (std::memory_order_relaxed);
        while (newPeak > current && ! target.compare_exchange_weak (current, newPeak, std::memory_order_relaxed)) {}
    }

    // Courbe de réduction douce (soft-knee 3 dB, ratio musical 8:1, bornée par RANGE)
    inline float computeDeEsserGrDb (float scDb, float threshDb, float rangeDb) noexcept
    {
        if (rangeDb <= 0.01f)
            return 0.0f;

        constexpr float kneeDb   = 3.0f;
        constexpr float slope    = 1.0f - (1.0f / 8.0f); // 8:1 façon Waves DeEsser
        const float halfKnee     = kneeDb * 0.5f;
        const float overDb       = scDb - threshDb;

        float gr = 0.0f;
        if (overDb >= halfKnee)
        {
            gr = overDb * slope;
        }
        else if (overDb > -halfKnee)
        {
            const float x = overDb + halfKnee;
            gr = slope * (x * x) / (2.0f * kneeDb);
        }

        return juce::jlimit (0.0f, rangeDb, gr);
    }
}

//==============================================================================
MeowDeEsserAudioProcessor::MeowDeEsserAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MeowDeEsserParams", createParameterLayout())
{
    outputPeaks[0].store (0.0f);
    outputPeaks[1].store (0.0f);
}

MeowDeEsserAudioProcessor::~MeowDeEsserAudioProcessor()
{
    cancelPendingUpdate();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MeowDeEsserAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttrs     = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatDb).withValueFromStringFunction (parseFloatSimple);
    auto threshAttrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatThreshDb).withValueFromStringFunction (parseFloatSimple);
    auto rangeAttrs  = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatRangeDb).withValueFromStringFunction (parseRangeSimple);
    auto freqAttrs   = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatFreqHz).withValueFromStringFunction (parseFreqHz);
    auto qAttrs      = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatQ).withValueFromStringFunction (parseFloatSimple);

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { DeEsserParamIDs::dsIn, 1 }, "De-Esser Active", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { DeEsserParamIDs::dsThresh, 1 }, "Threshold",
        juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -24.0f, threshAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { DeEsserParamIDs::dsRange, 1 }, "Range",
        juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 10.0f, rangeAttrs));

    // Fréquence 2 kHz - 16 kHz : vraie courbe logarithmique par lambdas
    juce::NormalisableRange<float> freqRange (
        2000.0f, 16000.0f,
        [] (float s, float e, float p) { return s * std::pow (e / s, juce::jlimit (0.0f, 1.0f, p)); },
        [] (float s, float e, float v) { return std::log (juce::jlimit (s, e, v) / s) / std::log (e / s); });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { DeEsserParamIDs::dsFreq, 1 }, "Frequency",
        freqRange, 6500.0f, freqAttrs));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { DeEsserParamIDs::dsFilterType, 1 }, "Filter Type",
        DeEsserParamIDs::filterTypeChoices, DeEsserParamIDs::FilterBandPass));

    // Largeur Q (0.5 à 6.0) en mode Band-Pass : vraie courbe log
    juce::NormalisableRange<float> widthRange (
        0.5f, 6.0f,
        [] (float s, float e, float p) { return s * std::pow (e / s, juce::jlimit (0.0f, 1.0f, p)); },
        [] (float s, float e, float v) { return std::log (juce::jlimit (s, e, v) / s) / std::log (e / s); });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { DeEsserParamIDs::dsWidth, 1 }, "Width",
        widthRange, 1.6f, qAttrs));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { DeEsserParamIDs::dsSplitBand, 1 }, "Split Band", true));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { DeEsserParamIDs::dsLookahead, 1 }, "Lookahead", true));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { DeEsserParamIDs::dsAudition, 1 }, "Audition", false));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { DeEsserParamIDs::dsOutput, 1 }, "Output",
        juce::NormalisableRange<float> (-12.0f, 12.0f, 0.1f), 0.0f, dbAttrs));

    return layout;
}

//==============================================================================
const juce::String MeowDeEsserAudioProcessor::getName() const { return JucePlugin_Name; }
bool MeowDeEsserAudioProcessor::acceptsMidi() const  { return false; }
bool MeowDeEsserAudioProcessor::producesMidi() const { return false; }
bool MeowDeEsserAudioProcessor::isMidiEffect() const { return false; }
double MeowDeEsserAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int MeowDeEsserAudioProcessor::getNumPrograms() { return 1; }
int MeowDeEsserAudioProcessor::getCurrentProgram() { return 0; }
void MeowDeEsserAudioProcessor::setCurrentProgram (int) {}
const juce::String MeowDeEsserAudioProcessor::getProgramName (int) { return {}; }
void MeowDeEsserAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void MeowDeEsserAudioProcessor::resetAllDspStates (double sr)
{
    const double safeSr = juce::jmax (8000.0, sr);
    const bool active   = apvts.getRawParameterValue (DeEsserParamIDs::dsIn)->load() > 0.5f;
    const bool audition = apvts.getRawParameterValue (DeEsserParamIDs::dsAudition)->load() > 0.5f;
    const float outDb   = apvts.getRawParameterValue (DeEsserParamIDs::dsOutput)->load();
    const float freqHz  = apvts.getRawParameterValue (DeEsserParamIDs::dsFreq)->load();
    const float widthQ  = apvts.getRawParameterValue (DeEsserParamIDs::dsWidth)->load();

    wetMixSmooth     .reset (safeSr, 0.015); wetMixSmooth     .setCurrentAndTargetValue (active ? 1.0f : 0.0f);
    auditionMixSmooth.reset (safeSr, 0.015); auditionMixSmooth.setCurrentAndTargetValue (audition ? 1.0f : 0.0f);
    outputGainSmooth .reset (safeSr, 0.015); outputGainSmooth .setCurrentAndTargetValue (juce::Decibels::decibelsToGain (outDb));
    freqSmooth       .reset (safeSr, 0.018); freqSmooth       .setCurrentAndTargetValue (freqHz);
    widthSmooth      .reset (safeSr, 0.018); widthSmooth      .setCurrentAndTargetValue (widthQ);
    modeMuteRamp     .reset (safeSr, 0.010); modeMuteRamp     .setCurrentAndTargetValue (1.0f);

    for (int ch = 0; ch < 2; ++ch)
    {
        audioDelayBuf[ch].fill (0.0f);
        scDelayBuf[ch].fill (0.0f);
        dynBell[ch].reset();
        for (int s = 0; s < 2; ++s)
        {
            scFilter[ch][s].reset();
            lr4Low[ch][s].reset();
            lr4High[ch][s].reset();
        }
    }
    dqHead = dqTail = 0;
    delayWritePos   = 0;
    sampleCounter   = 0;
    grEnvDb         = 0.0f;
    lastBellGrDb    = -1.0f;
    lastCoeffFreq   = -1.0f;
    lastCoeffQ      = -1.0f;
}

void MeowDeEsserAudioProcessor::updateSidechainAndCrossoverCoeffs (double sr, float freqHz, float widthQ,
                                                                   int filterType, bool force) noexcept
{
    const float safeFreq = (float) juce::jlimit (200.0, sr * 0.45, (double) freqHz);
    const float safeQ    = juce::jlimit (0.5f, 6.0f, widthQ);

    if (! force && filterType == lastFilterType
        && std::abs (safeFreq - lastCoeffFreq) < 0.25f
        && std::abs (safeQ    - lastCoeffQ)    < 0.002f)
        return;

    constexpr float bwQ = 0.70710678f;
    const auto lpCoeffs = juce::dsp::IIR::ArrayCoefficients<float>::makeLowPass  (sr, safeFreq, bwQ);
    const auto hpCoeffs = juce::dsp::IIR::ArrayCoefficients<float>::makeHighPass (sr, safeFreq, bwQ);
    const auto scCoeffs = (filterType == DeEsserParamIDs::FilterHighPass)
        ? hpCoeffs
        : DeEsserParamIDs::makeConstantPeakBandPassCoeffs (sr, safeFreq, safeQ);

    for (int ch = 0; ch < 2; ++ch)
    {
        for (int s = 0; s < 2; ++s)
        {
            *scFilter[ch][s].coefficients = scCoeffs;
            *lr4Low[ch][s].coefficients   = lpCoeffs;
            *lr4High[ch][s].coefficients  = hpCoeffs;
        }
    }

    lastCoeffFreq  = safeFreq;
    lastCoeffQ     = safeQ;
    lastFilterType = filterType;
}

void MeowDeEsserAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    const double safeSr = juce::jmax (8000.0, sampleRate);
    currentSampleRate.store (safeSr, std::memory_order_relaxed);

    lastLookaheadOn = apvts.getRawParameterValue (DeEsserParamIDs::dsLookahead)->load() > 0.5f;
    lastSplitBand   = apvts.getRawParameterValue (DeEsserParamIDs::dsSplitBand)->load() > 0.5f;
    lastFilterType  = (int) apvts.getRawParameterValue (DeEsserParamIDs::dsFilterType)->load();

    resetAllDspStates (safeSr);

    const float initFreq = apvts.getRawParameterValue (DeEsserParamIDs::dsFreq)->load();
    const float initQ    = apvts.getRawParameterValue (DeEsserParamIDs::dsWidth)->load();
    updateSidechainAndCrossoverCoeffs (safeSr, initFreq, initQ, lastFilterType, true);

    const auto unityBell = juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter (safeSr, initFreq, initQ, 1.0f);
    for (int ch = 0; ch < 2; ++ch)
    {
        *dynBell[ch].coefficients = unityBell;
        dynBell[ch].reset();
    }
    lastBellGrDb = 0.0f;

    monitorFifo.reset();
    monitorBuffer.fill (0.0f);
    dspMeterGrDb = 0.0f;
    dspMeterScDb = -60.0f;
    smoothGrDb       .store (0.0f,   std::memory_order_relaxed);
    maxGrHoldDb      .store (0.0f,   std::memory_order_relaxed);
    smoothSidechainDb.store (-60.0f, std::memory_order_relaxed);
    outputPeaks[0]   .store (0.0f,   std::memory_order_relaxed);
    outputPeaks[1]   .store (0.0f,   std::memory_order_relaxed);

    updateTotalLatency();
}

void MeowDeEsserAudioProcessor::updateTotalLatency()
{
    const double sr   = juce::jmax (8000.0, currentSampleRate.load (std::memory_order_relaxed));
    const bool   laOn = apvts.getRawParameterValue (DeEsserParamIDs::dsLookahead)->load() > 0.5f;
    const int    lat  = laOn ? juce::jlimit (1, delayBufMask - 8, juce::roundToInt (0.002 * sr)) : 0; // 2.0 ms
    setLatencySamples (lat);
}

void MeowDeEsserAudioProcessor::handleAsyncUpdate()
{
    if (latencyNeedsUpdate.exchange (false))
        updateTotalLatency();
}

void MeowDeEsserAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool MeowDeEsserAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainOutputChannelSet() == layouts.getMainInputChannelSet();
}
#endif

//==============================================================================
void MeowDeEsserAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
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

    if (resetMaxGrFlag.exchange (false, std::memory_order_relaxed))
        maxGrHoldDb.store (0.0f, std::memory_order_relaxed);

    const double sr = juce::jmax (8000.0, currentSampleRate.load (std::memory_order_relaxed));

    // Alimente l'analyseur FFT 4096 pts AVANT Audition/Output pour un spectre toujours propre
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

    const bool  dsActive    = apvts.getRawParameterValue (DeEsserParamIDs::dsIn)->load() > 0.5f;
    const float threshDb    = apvts.getRawParameterValue (DeEsserParamIDs::dsThresh)->load();
    const float rangeDb     = apvts.getRawParameterValue (DeEsserParamIDs::dsRange)->load();
    const float targetFreq  = apvts.getRawParameterValue (DeEsserParamIDs::dsFreq)->load();
    const int   filterType  = juce::jlimit (0, 1, (int) apvts.getRawParameterValue (DeEsserParamIDs::dsFilterType)->load());
    const float targetWidth = apvts.getRawParameterValue (DeEsserParamIDs::dsWidth)->load();
    const bool  splitBand   = apvts.getRawParameterValue (DeEsserParamIDs::dsSplitBand)->load() > 0.5f;
    const bool  lookaheadOn = apvts.getRawParameterValue (DeEsserParamIDs::dsLookahead)->load() > 0.5f;
    const bool  auditionOn  = apvts.getRawParameterValue (DeEsserParamIDs::dsAudition)->load() > 0.5f;
    const float outputDb    = apvts.getRawParameterValue (DeEsserParamIDs::dsOutput)->load();

    if (lookaheadOn != lastLookaheadOn)
    {
        lastLookaheadOn = lookaheadOn;
        audioDelayBuf[0].fill (0.0f); audioDelayBuf[1].fill (0.0f);
        scDelayBuf[0].fill (0.0f);    scDelayBuf[1].fill (0.0f);
        dqHead = dqTail = 0;
        delayWritePos = 0;
        sampleCounter = 0;
        modeMuteRamp.setCurrentAndTargetValue (0.0f);
        modeMuteRamp.setTargetValue (1.0f);
        latencyNeedsUpdate.store (true);
        triggerAsyncUpdate();
    }

    if (filterType != lastFilterType || splitBand != lastSplitBand)
    {
        const bool filterChanged = (filterType != lastFilterType);
        lastSplitBand = splitBand;
        for (int ch = 0; ch < 2; ++ch)
        {
            dynBell[ch].reset();
            for (int s = 0; s < 2; ++s)
            {
                if (filterChanged) scFilter[ch][s].reset();
                lr4Low[ch][s].reset();
                lr4High[ch][s].reset();
            }
        }
        lastBellGrDb = -1.0f;
        updateSidechainAndCrossoverCoeffs (sr, freqSmooth.getCurrentValue(), widthSmooth.getCurrentValue(), filterType, true);
        modeMuteRamp.setCurrentAndTargetValue (0.0f);
        modeMuteRamp.setTargetValue (1.0f);
    }

    wetMixSmooth     .setTargetValue (dsActive ? 1.0f : 0.0f);
    auditionMixSmooth.setTargetValue (auditionOn ? 1.0f : 0.0f);
    outputGainSmooth .setTargetValue (MeowDsp::fastDbToGain (outputDb));
    freqSmooth       .setTargetValue (targetFreq);
    widthSmooth      .setTargetValue (targetWidth);

    // Balistique calibrée façon Waves DeEsser (attaque vive 0.8 ms + release naturel 55 ms)
    const float atkCoeff = std::exp (-1.0f / juce::jmax (1.0f, 0.0008f * (float) sr));
    const float relCoeff = std::exp (-1.0f / juce::jmax (1.0f, 0.055f  * (float) sr));
    const int   laSmp    = lookaheadOn
        ? juce::jlimit (1, delayBufMask - 8, juce::roundToInt (0.002 * sr))
        : 0;

    float* ch0 = buffer.getWritePointer (0);
    float* ch1 = (numChannels > 1) ? buffer.getWritePointer (1) : nullptr;

    float blockMaxGr = 0.0f;
    float blockMaxSc = 0.0f;

    constexpr int subBlockSize = 16;
    const bool useDynBell = splitBand && (filterType == DeEsserParamIDs::FilterBandPass);

    int pos = 0;
    while (pos < numSamples)
    {
        const int subN = juce::jmin (subBlockSize, numSamples - pos);

        const float curFreq  = freqSmooth.getNextValue();
        const float curWidth = widthSmooth.getNextValue();
        if (subN > 1) { freqSmooth.skip (subN - 1); widthSmooth.skip (subN - 1); }

        const float prevFreq = lastCoeffFreq;
        const float prevQ    = lastCoeffQ;
        updateSidechainAndCrossoverCoeffs (sr, curFreq, curWidth, filterType, false);
        const bool filterMoved = (std::abs (lastCoeffFreq - prevFreq) > 0.01f
                               || std::abs (lastCoeffQ    - prevQ)    > 0.0005f);

        if (useDynBell)
        {
            const float effGr        = juce::jlimit (0.0f, 24.0f, grEnvDb);
            const bool snappedToZero = (effGr <= 0.005f && lastBellGrDb > 0.0f);
            if (filterMoved || snappedToZero || std::abs (effGr - lastBellGrDb) > 0.015f || lastBellGrDb < 0.0f)
            {
                const float gainLin = (effGr > 0.005f) ? MeowDsp::fastDbToGain (-effGr) : 1.0f;
                const auto bellC = juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter (
                    sr, (float) juce::jlimit (200.0, sr * 0.45, (double) curFreq),
                    juce::jlimit (0.5f, 6.0f, curWidth), gainLin);
                *dynBell[0].coefficients = bellC;
                *dynBell[1].coefficients = bellC;
                lastBellGrDb = (effGr > 0.005f) ? effGr : 0.0f;
            }
        }

        for (int s = 0; s < subN; ++s)
        {
            const int idx = pos + s;
            const float in0 = ch0[idx];
            const float in1 = (ch1 != nullptr) ? ch1[idx] : in0;

            const float scNow0 = scFilter[0][1].processSample (scFilter[0][0].processSample (in0));
            const float scNow1 = (numChannels > 1)
                ? scFilter[1][1].processSample (scFilter[1][0].processSample (in1))
                : scNow0;

            float audioDelayed[2] { in0, in1 };
            float scAtAudio[2]    { scNow0, scNow1 };
            const float leadScPeak = juce::jmax (std::abs (scNow0), std::abs (scNow1));

            if (lookaheadOn)
            {
                audioDelayBuf[0][(size_t) delayWritePos] = in0;
                audioDelayBuf[1][(size_t) delayWritePos] = in1;
                scDelayBuf[0][(size_t) delayWritePos]    = scNow0;
                scDelayBuf[1][(size_t) delayWritePos]    = scNow1;

                const int readPos = (delayWritePos - laSmp) & delayBufMask;
                audioDelayed[0] = audioDelayBuf[0][(size_t) readPos];
                audioDelayed[1] = audioDelayBuf[1][(size_t) readPos];
                scAtAudio[0]    = scDelayBuf[0][(size_t) readPos];
                scAtAudio[1]    = scDelayBuf[1][(size_t) readPos];
            }

            // Pic max stéréo-lié sur la fenêtre Lookahead 2 ms (O(1))
            ++sampleCounter;
            float detLevel = leadScPeak;
            if (lookaheadOn)
            {
                const juce::uint64 expireBefore = (sampleCounter > (juce::uint64) laSmp)
                    ? (sampleCounter - (juce::uint64) laSmp) : 0u;

                while (dqTail != dqHead && maxDequeVal[(size_t) ((dqTail - 1) & delayBufMask)] <= leadScPeak)
                    dqTail = (dqTail - 1) & delayBufMask;

                maxDequeIdx[(size_t) dqTail] = sampleCounter;
                maxDequeVal[(size_t) dqTail] = leadScPeak;
                dqTail = (dqTail + 1) & delayBufMask;

                while (dqHead != dqTail && maxDequeIdx[(size_t) dqHead] <= expireBefore)
                    dqHead = (dqHead + 1) & delayBufMask;

                detLevel = juce::jmax (maxDequeVal[(size_t) dqHead],
                                       juce::jmax (std::abs (scAtAudio[0]), std::abs (scAtAudio[1])));
            }

            if (detLevel > blockMaxSc) blockMaxSc = detLevel;

            const float scDb       = MeowDsp::fastGainToDb (detLevel, -100.0f);
            const float targetGrDb = computeDeEsserGrDb (scDb, threshDb, rangeDb);

            if (targetGrDb > grEnvDb)
                grEnvDb = atkCoeff * grEnvDb + (1.0f - atkCoeff) * targetGrDb;
            else
                grEnvDb = relCoeff * grEnvDb + (1.0f - relCoeff) * targetGrDb;

            if (grEnvDb < 0.002f) grEnvDb = 0.0f;
            if (dsActive && grEnvDb > blockMaxGr) blockMaxGr = grEnvDb;

            const float gainLin = (grEnvDb > 0.002f) ? MeowDsp::fastDbToGain (-grEnvDb) : 1.0f;
            const float wetMix  = wetMixSmooth.getNextValue();
            const float audMix  = auditionMixSmooth.getNextValue();
            const float outGain = outputGainSmooth.getNextValue();
            const float muteG   = modeMuteRamp.isSmoothing() ? modeMuteRamp.getNextValue() : 1.0f;

            for (int ch = 0; ch < numChannels; ++ch)
            {
                float wet = audioDelayed[ch];
                if (! splitBand)
                {
                    wet = audioDelayed[ch] * gainLin;
                }
                else if (filterType == DeEsserParamIDs::FilterHighPass)
                {
                    const float lo = lr4Low[ch][1].processSample  (lr4Low[ch][0].processSample  (audioDelayed[ch]));
                    const float hi = lr4High[ch][1].processSample (lr4High[ch][0].processSample (audioDelayed[ch]));
                    wet = lo + hi * gainLin; // LR4 : 100 % plat 0.000 dB au repos !
                }
                else
                {
                    wet = dynBell[ch].processSample (audioDelayed[ch]); // PeakFilter : 100 % plat 0.000 dB au repos !
                }

                wet *= outGain;
                const float processed = wet + audMix * (scAtAudio[ch] - wet);
                const float finalOut  = (audioDelayed[ch] + wetMix * (processed - audioDelayed[ch])) * muteG;
                if (ch == 0) ch0[idx] = finalOut;
                else         ch1[idx] = finalOut;
            }

            if (lookaheadOn)
                delayWritePos = (delayWritePos + 1) & delayBufMask;
        }
        pos += subN;
    }

    // Télémétrie VU continue vers l'interface
    {
        const float dtSec = (float) numSamples / (float) sr;
        const float targetGr = juce::jlimit (0.0f, 24.0f, blockMaxGr);
        const float grC      = std::exp (-dtSec / (targetGr > dspMeterGrDb ? 0.015f : 0.140f));
        dspMeterGrDb = grC * dspMeterGrDb + (1.0f - grC) * targetGr;
        if (dspMeterGrDb < 0.03f) dspMeterGrDb = 0.0f;

        const float targetScDb = juce::jlimit (-60.0f, 0.0f, MeowDsp::fastGainToDb (blockMaxSc, -60.0f));
        const float scC        = std::exp (-dtSec / (targetScDb > dspMeterScDb ? 0.014f : 0.135f));
        dspMeterScDb = scC * dspMeterScDb + (1.0f - scC) * targetScDb;
        if (dspMeterScDb < -59.7f) dspMeterScDb = -60.0f;

        smoothGrDb       .store (dspMeterGrDb, std::memory_order_relaxed);
        smoothSidechainDb.store (dspMeterScDb, std::memory_order_relaxed);

        float prevMaxGr = maxGrHoldDb.load (std::memory_order_relaxed);
        if (targetGr > prevMaxGr)
            maxGrHoldDb.store (targetGr, std::memory_order_relaxed);

        audioBlockCounter.fetch_add (1u, std::memory_order_relaxed);
    }

    updateAtomicPeak (outputPeaks[0], buffer.getMagnitude (0, 0, numSamples));
    updateAtomicPeak (outputPeaks[1], (numChannels > 1) ? buffer.getMagnitude (1, 0, numSamples)
                                                        : buffer.getMagnitude (0, 0, numSamples));
}

//==============================================================================
float MeowDeEsserAudioProcessor::consumeOutputPeak (int channel) noexcept
{
    return outputPeaks[juce::jlimit (0, 1, channel)].exchange (0.0f, std::memory_order_relaxed);
}

int MeowDeEsserAudioProcessor::pullMonitorSamples (float* destMono, int maxSamples) noexcept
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

bool MeowDeEsserAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* MeowDeEsserAudioProcessor::createEditor() { return new MeowDeEsserAudioProcessorEditor (*this); }

void MeowDeEsserAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void MeowDeEsserAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeowDeEsserAudioProcessor();
}
