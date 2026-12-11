/*
  ==============================================================================

    PluginProcessor.cpp  —  CERVEAU AUDIO DE MEOW COMP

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

    juce::String formatRatio (float r, int)
    {
        if (r >= 95.0f) return juce::String (juce::CharPointer_UTF8 ("\xe2\x88\x9e:1"));
        if (r >= 10.0f) return juce::String (r, 0) + ":1";
        return juce::String (r, 1) + ":1";
    }

    float parseRatio (const juce::String& text)
    {
        auto lower = text.trim().toLowerCase();
        if (lower.contains ("inf") || lower.contains (juce::CharPointer_UTF8 ("\xe2\x88\x9e")))
            return 100.0f;
        return lower.upToFirstOccurrenceOf (":", false, false)
                    .retainCharacters ("0123456789.,").replaceCharacter (',', '.').getFloatValue();
    }

    juce::String formatMs (float ms, int)
    {
        if (ms < 10.0f) return juce::String (ms, 1) + " ms";
        return juce::String (juce::roundToInt (ms)) + " ms";
    }

    juce::String formatPercent (float pct, int)
    {
        return juce::String (juce::roundToInt (pct)) + "%";
    }

    juce::String formatHz (float hz, int)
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
MeowCompAudioProcessor::MeowCompAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MeowCompParams", createParameterLayout())
{
    outputPeaks[0].store (0.0f);
    outputPeaks[1].store (0.0f);
    inputPeakLevel.store (0.0f);
    gainReductionDb.store (0.0f);
}

MeowCompAudioProcessor::~MeowCompAudioProcessor()
{
    cancelPendingUpdate();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MeowCompAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttrs    = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatDb).withValueFromStringFunction (parseFloatSimple);
    auto ratioAttrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatRatio).withValueFromStringFunction (parseRatio);
    auto msAttrs    = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatMs).withValueFromStringFunction (parseFloatSimple);
    auto pctAttrs   = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatPercent).withValueFromStringFunction (parseFloatSimple);
    auto hzAttrs    = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatHz).withValueFromStringFunction (parseFrequency);

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { CompParamIDs::compIn, 1 }, "Comp Active", true));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { CompParamIDs::compStyle, 1 }, "Character",
        CompParamIDs::styleChoices, CompParamIDs::StyleClassic));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { CompParamIDs::compThresh, 1 }, "Threshold",
        juce::NormalisableRange<float> (-60.0f, 0.0f, 0.1f), -16.0f, dbAttrs));

    // Vraies courbes logarithmiques fluides sur RATIO, ATTACK et RELEASE
    // (supprime totalement la zone morte / petit à-coup en début de course des skewFactors !)
    juce::NormalisableRange<float> ratioRange (
        1.0f, 100.0f,
        [] (float start, float end, float p)
        {
            return start * std::pow (end / start, juce::jlimit (0.0f, 1.0f, p));
        },
        [] (float start, float end, float v)
        {
            return std::log (juce::jlimit (start, end, v) / start) / std::log (end / start);
        });

    juce::NormalisableRange<float> attackRange (
        0.1f, 100.0f,
        [] (float start, float end, float p)
        {
            constexpr float off = 1.5f;
            return (start + off) * std::pow ((end + off) / (start + off), juce::jlimit (0.0f, 1.0f, p)) - off;
        },
        [] (float start, float end, float v)
        {
            constexpr float off = 1.5f;
            return std::log ((juce::jlimit (start, end, v) + off) / (start + off)) / std::log ((end + off) / (start + off));
        });

    juce::NormalisableRange<float> releaseRange (
        10.0f, 1200.0f,
        [] (float start, float end, float p)
        {
            return start * std::pow (end / start, juce::jlimit (0.0f, 1.0f, p));
        },
        [] (float start, float end, float v)
        {
            return std::log (juce::jlimit (start, end, v) / start) / std::log (end / start);
        });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { CompParamIDs::compRatio, 1 }, "Ratio",
        ratioRange, 4.0f, ratioAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { CompParamIDs::compAttack, 1 }, "Attack",
        attackRange, 10.0f, msAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { CompParamIDs::compRelease, 1 }, "Release",
        releaseRange, 100.0f, msAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { CompParamIDs::compMakeup, 1 }, "Makeup",
        juce::NormalisableRange<float> (0.0f, 24.0f, 0.1f), 0.0f, dbAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { CompParamIDs::compMix, 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pctAttrs));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { CompParamIDs::scHpfOn, 1 }, "SC HPF Active", false));

    juce::NormalisableRange<float> scFreqRange (
        20.0f, 20000.0f,
        [] (float start, float end, float proportion)
        {
            return start * std::pow (end / start, juce::jlimit (0.0f, 1.0f, proportion));
        },
        [] (float start, float end, float value)
        {
            return std::log (juce::jlimit (start, end, value) / start) / std::log (end / start);
        });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { CompParamIDs::scHpfFreq, 1 }, "SC HPF Freq",
        scFreqRange, 80.0f, hzAttrs));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { CompParamIDs::lookaheadOn, 1 }, "Lookahead", false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { CompParamIDs::oversampling, 1 }, "Oversampling",
        CompParamIDs::osChoices, 0));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { CompParamIDs::outputGain, 1 }, "Output Gain",
        juce::NormalisableRange<float> (-24.0f, 12.0f, 0.1f), 0.0f, dbAttrs));

    return layout;
}

//==============================================================================
const juce::String MeowCompAudioProcessor::getName() const { return JucePlugin_Name; }
bool MeowCompAudioProcessor::acceptsMidi() const  { return false; }
bool MeowCompAudioProcessor::producesMidi() const { return false; }
bool MeowCompAudioProcessor::isMidiEffect() const { return false; }
double MeowCompAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int MeowCompAudioProcessor::getNumPrograms() { return 1; }
int MeowCompAudioProcessor::getCurrentProgram() { return 0; }
void MeowCompAudioProcessor::setCurrentProgram (int) {}
const juce::String MeowCompAudioProcessor::getProgramName (int) { return {}; }
void MeowCompAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void MeowCompAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate);

    lastOsMode      = juce::jlimit (0, 2, (int) apvts.getRawParameterValue (CompParamIDs::oversampling)->load());
    lastLookaheadOn = apvts.getRawParameterValue (CompParamIDs::lookaheadOn)->load() > 0.5f;
    const double effSr = sampleRate * (lastOsMode == 2 ? 4.0 : (lastOsMode == 1 ? 2.0 : 1.0));

    const bool active   = apvts.getRawParameterValue (CompParamIDs::compIn)->load() > 0.5f;
    const float mixFrac = apvts.getRawParameterValue (CompParamIDs::compMix)->load() * 0.01f;
    compWetMix.reset (effSr, 0.015);
    compWetMix.setCurrentAndTargetValue (active ? mixFrac : 0.0f);

    threshSmooth.reset (effSr, 0.015);
    threshSmooth.setCurrentAndTargetValue (apvts.getRawParameterValue (CompParamIDs::compThresh)->load());

    makeupLinSmooth.reset (effSr, 0.015);
    makeupLinSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (
        apvts.getRawParameterValue (CompParamIDs::compMakeup)->load()));

    compEnvelopeDb     = 0.0f;
    compSlowEnvelopeDb = 0.0f;
    compRmsSq          = 0.0f;
    scHpfLpState[0]    = 0.0f;
    scHpfLpState[1]    = 0.0f;
    lookaheadBuf[0].fill (0.0f);
    lookaheadBuf[1].fill (0.0f);
    lookaheadWritePos  = 0;
    dspMeterInDb       = -60.0f;
    dspMeterGrDb       = 0.0f;
    smoothInputLevelDb.store (-60.0f, std::memory_order_relaxed);
    smoothGrLevelDb   .store (0.0f,   std::memory_order_relaxed);

    preparedBlockSize = juce::jmax (samplesPerBlock, 1024);
    const size_t maxBlock = (size_t) preparedBlockSize;
    os2x.initProcessing (maxBlock);
    os2x.reset();
    os4x.initProcessing (maxBlock);
    os4x.reset();

    juce::dsp::ProcessSpec spec;
    spec.sampleRate       = sampleRate;
    spec.maximumBlockSize = (juce::uint32) maxBlock;
    spec.numChannels      = (juce::uint32) juce::jmax (1, getTotalNumOutputChannels());

    outputGainProcessor.setRampDurationSeconds (0.025);
    outputGainProcessor.setGainDecibels (apvts.getRawParameterValue (CompParamIDs::outputGain)->load());
    outputGainProcessor.prepare (spec);

    updateTotalLatency();

    scopeFifo.reset();
    scopeBuffer.fill (0.0f);
    outputPeaks[0].store (0.0f);
    outputPeaks[1].store (0.0f);
    inputPeakLevel.store (0.0f);
    gainReductionDb.store (0.0f);
}

void MeowCompAudioProcessor::updateTotalLatency()
{
    const double sr   = juce::jmax (8000.0, currentSampleRate.load());
    const int osMode  = juce::jlimit (0, 2, (int) apvts.getRawParameterValue (CompParamIDs::oversampling)->load());
    const bool laOn   = apvts.getRawParameterValue (CompParamIDs::lookaheadOn)->load() > 0.5f;

    int totalLat = 0;
    if (osMode == 1)      totalLat += juce::roundToInt (os2x.getLatencyInSamples());
    else if (osMode == 2) totalLat += juce::roundToInt (os4x.getLatencyInSamples());

    if (laOn)
        totalLat += juce::roundToInt (0.005 * sr); // 5.0 ms exact à la fréquence hôte

    setLatencySamples (totalLat);
}

void MeowCompAudioProcessor::handleAsyncUpdate()
{
    if (latencyNeedsUpdate.exchange (false))
        updateTotalLatency();
}

void MeowCompAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool MeowCompAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainOutputChannelSet() == layouts.getMainInputChannelSet();
}
#endif

//==============================================================================
void MeowCompAudioProcessor::processCompressorBlock (float* ch0, float* ch1, int numSamples, float effSr,
                                                     bool compActive, int style, float ratio,
                                                     float attackMs, float releaseMs,
                                                     bool userHpfOn, float userHpfHz,
                                                     int lookaheadSamples,
                                                     float& blockMaxIn, float& blockMaxGr, double& blockSumSqIn) noexcept
{
    const float kneeDb = CompParamIDs::getKneeDbForStyle (style);
    float atkMult = 1.0f, relMult = 1.0f, rmsBlend = 0.0f, slowRelMix = 0.0f;
    float styleHpfHz = 0.0f, satDrive = 0.0f, pumpDepth = 1.0f;

    switch (style)
    {
        case CompParamIDs::StyleClassic:
            atkMult = 0.90f; relMult = 1.00f; rmsBlend = 0.20f; slowRelMix = 0.35f; styleHpfHz = 45.0f;  satDrive = 0.22f; break;
        case CompParamIDs::StyleOpto:
            atkMult = 2.20f; relMult = 1.50f; rmsBlend = 0.85f; slowRelMix = 0.60f; styleHpfHz = 0.0f;   satDrive = 0.30f; break;
        case CompParamIDs::StylePunch:
            atkMult = 1.45f; relMult = 0.72f; rmsBlend = 0.00f; slowRelMix = 0.00f; styleHpfHz = 90.0f;  satDrive = 0.38f; break;
        case CompParamIDs::StyleMastering:
            atkMult = 1.25f; relMult = 1.15f; rmsBlend = 0.55f; slowRelMix = 0.45f; styleHpfHz = 35.0f;  satDrive = 0.00f; break;
        case CompParamIDs::StylePumping:
            atkMult = 0.45f; relMult = 0.65f; rmsBlend = 0.00f; slowRelMix = 0.00f; styleHpfHz = 120.0f; satDrive = 0.18f; pumpDepth = 1.22f; break;
        case CompParamIDs::StyleClean:
        default:
            break;
    }

    const float scHpfHz      = juce::jmin (effSr * 0.45f, userHpfOn ? juce::jmax (styleHpfHz, userHpfHz) : styleHpfHz);
    const float effAttackMs  = juce::jmax (0.1f, attackMs  * atkMult);
    const float effReleaseMs = juce::jmax (8.0f, releaseMs * relMult);

    const float attackCoeff  = std::exp (-1.0f / juce::jmax (1.0f, effAttackMs  * 0.001f * effSr));
    const float releaseCoeff = std::exp (-1.0f / juce::jmax (1.0f, effReleaseMs * 0.001f * effSr));
    const float slowRelCoeff = std::exp (-1.0f / juce::jmax (1.0f, (effReleaseMs * 4.5f) * 0.001f * effSr));
    const float rmsCoeff     = std::exp (-1.0f / juce::jmax (1.0f, 0.018f * effSr));
    const float scLpCoeff    = (scHpfHz > 0.0f) ? std::exp (-juce::MathConstants<float>::twoPi * scHpfHz / effSr) : 0.0f;

    const float slope        = (ratio >= 95.0f) ? 1.0f : (1.0f - 1.0f / juce::jmax (1.0f, ratio));
    const float halfKnee     = kneeDb * 0.5f;
    const float invTwoKnee   = 1.0f / (2.0f * juce::jmax (0.001f, kneeDb));
    const bool  useLookahead = (lookaheadSamples > 0);
    const bool  useSat       = (satDrive > 0.0f);
    const bool  useSlowRel   = (slowRelMix > 0.0f);

    for (int i = 0; i < numSamples; ++i)
    {
        const float in0 = (ch0 != nullptr) ? ch0[i] : 0.0f;
        const float in1 = (ch1 != nullptr) ? ch1[i] : in0;

        // Télémétrie sur le signal d'entrée réel
        const float absPeak = juce::jmax (std::abs (in0), std::abs (in1));
        if (absPeak > blockMaxIn) blockMaxIn = absPeak;
        blockSumSqIn += 0.5 * ((double) in0 * (double) in0 + (double) in1 * (double) in1);

        // 1) Détecteur sur le signal EN AVANCE (Lookahead voit les transitoires 5 ms avant !)
        float sc0 = in0;
        float sc1 = in1;
        if (scHpfHz > 0.0f)
        {
            scHpfLpState[0] = scLpCoeff * scHpfLpState[0] + (1.0f - scLpCoeff) * sc0;
            scHpfLpState[1] = scLpCoeff * scHpfLpState[1] + (1.0f - scLpCoeff) * sc1;
            sc0 -= scHpfLpState[0];
            sc1 -= scHpfLpState[1];
        }

        const float peakDet = juce::jmax (std::abs (sc0), std::abs (sc1));
        float detector = peakDet;
        if (rmsBlend > 0.0f)
        {
            const float instSq = 0.5f * (sc0 * sc0 + sc1 * sc1);
            compRmsSq = rmsCoeff * compRmsSq + (1.0f - rmsCoeff) * instSq;
            const float rmsDet = std::sqrt (juce::jmax (0.0f, compRmsSq)) * 1.4142135f;
            detector = peakDet * (1.0f - rmsBlend) + rmsDet * rmsBlend;
        }

        const float threshDb = threshSmooth.getNextValue();
        const float inputDb  = MeowDsp::fastGainToDb (detector, -100.0f);
        const float overDb   = inputDb - threshDb;

        float targetGrDb = 0.0f;
        if (overDb > halfKnee)
            targetGrDb = overDb * slope;
        else if (overDb > -halfKnee)
        {
            const float x = overDb + halfKnee;
            targetGrDb = slope * (x * x) * invTwoKnee;
        }
        targetGrDb *= pumpDepth;

        if (targetGrDb > compEnvelopeDb)
            compEnvelopeDb = attackCoeff * compEnvelopeDb + (1.0f - attackCoeff) * targetGrDb;
        else
            compEnvelopeDb = releaseCoeff * compEnvelopeDb + (1.0f - releaseCoeff) * targetGrDb;

        float effGrDb = compEnvelopeDb;
        if (useSlowRel)
        {
            if (targetGrDb > compSlowEnvelopeDb)
                compSlowEnvelopeDb = attackCoeff * compSlowEnvelopeDb + (1.0f - attackCoeff) * targetGrDb;
            else
                compSlowEnvelopeDb = slowRelCoeff * compSlowEnvelopeDb + (1.0f - slowRelCoeff) * targetGrDb;

            effGrDb = juce::jmax (compEnvelopeDb, compSlowEnvelopeDb * slowRelMix);
        }

        // 2) Chemin audio : retardé de 5 ms si LOOKAHEAD est activé (zéro allocation)
        float sig0 = in0;
        float sig1 = in1;
        if (useLookahead)
        {
            lookaheadBuf[0][(size_t) lookaheadWritePos] = in0;
            lookaheadBuf[1][(size_t) lookaheadWritePos] = in1;
            const int readPos = (lookaheadWritePos - lookaheadSamples) & lookaheadBufMask;
            sig0 = lookaheadBuf[0][(size_t) readPos];
            sig1 = lookaheadBuf[1][(size_t) readPos];
            lookaheadWritePos = (lookaheadWritePos + 1) & lookaheadBufMask;
        }

        const float wetMix    = compWetMix.getNextValue();
        const float makeupLin = makeupLinSmooth.getNextValue();
        const float wetGain   = MeowDsp::fastDbToGain (-effGrDb) * makeupLin;

        if (useSat)
        {
            const float dynDrive = 1.0f + satDrive * juce::jlimit (0.0f, 1.5f, effGrDb * 0.08333333f);
            const float normSat  = 1.0f / MeowDsp::fastTanh (dynDrive);

            if (ch0 != nullptr)
            {
                const float wet = MeowDsp::fastTanh (sig0 * wetGain * dynDrive) * normSat;
                ch0[i] = sig0 + wetMix * (wet - sig0);
            }
            if (ch1 != nullptr)
            {
                const float wet = MeowDsp::fastTanh (sig1 * wetGain * dynDrive) * normSat;
                ch1[i] = sig1 + wetMix * (wet - sig1);
            }
        }
        else
        {
            if (ch0 != nullptr)
                ch0[i] = sig0 + wetMix * (sig0 * wetGain - sig0);
            if (ch1 != nullptr)
                ch1[i] = sig1 + wetMix * (sig1 * wetGain - sig1);
        }

        if (compActive && effGrDb > blockMaxGr)
            blockMaxGr = effGrDb;
    }
}

void MeowCompAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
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

    const bool  compActive  = apvts.getRawParameterValue (CompParamIDs::compIn)->load() > 0.5f;
    const int   style       = (int) apvts.getRawParameterValue (CompParamIDs::compStyle)->load();
    const float threshDb    = apvts.getRawParameterValue (CompParamIDs::compThresh)->load();
    const float ratio       = apvts.getRawParameterValue (CompParamIDs::compRatio)->load();
    const float attackMs    = apvts.getRawParameterValue (CompParamIDs::compAttack)->load();
    const float releaseMs   = apvts.getRawParameterValue (CompParamIDs::compRelease)->load();
    const float makeupDb    = apvts.getRawParameterValue (CompParamIDs::compMakeup)->load();
    const float mixFrac     = apvts.getRawParameterValue (CompParamIDs::compMix)->load() * 0.01f;
    const bool  userHpfOn   = apvts.getRawParameterValue (CompParamIDs::scHpfOn)->load() > 0.5f;
    const float userHpfHz   = apvts.getRawParameterValue (CompParamIDs::scHpfFreq)->load();
    const bool  lookaheadOn = apvts.getRawParameterValue (CompParamIDs::lookaheadOn)->load() > 0.5f;
    const int   osMode      = juce::jlimit (0, 2, (int) apvts.getRawParameterValue (CompParamIDs::oversampling)->load());

    const double sr     = juce::jmax (8000.0, currentSampleRate.load());
    const int osFactor  = (osMode == 2) ? 4 : (osMode == 1 ? 2 : 1);
    const double effSr  = sr * (double) osFactor;

    // Si changement de mode Oversampling ou Lookahead -> reset propre + MAJ latence PDC
    if (osMode != lastOsMode || lookaheadOn != lastLookaheadOn)
    {
        if (osMode != lastOsMode)
        {
            os2x.reset();
            os4x.reset();
            compWetMix     .reset (effSr, 0.015);
            threshSmooth   .reset (effSr, 0.015);
            makeupLinSmooth.reset (effSr, 0.015);
            threshSmooth   .setCurrentAndTargetValue (threshDb);
            makeupLinSmooth.setCurrentAndTargetValue (MeowDsp::fastDbToGain (makeupDb));
            compWetMix     .setCurrentAndTargetValue (compActive ? mixFrac : 0.0f);
        }
        lookaheadBuf[0].fill (0.0f);
        lookaheadBuf[1].fill (0.0f);
        lookaheadWritePos = 0;

        lastOsMode      = osMode;
        lastLookaheadOn = lookaheadOn;
        latencyNeedsUpdate.store (true);
        triggerAsyncUpdate();
    }

    compWetMix     .setTargetValue (compActive ? mixFrac : 0.0f);
    threshSmooth   .setTargetValue (threshDb);
    makeupLinSmooth.setTargetValue (MeowDsp::fastDbToGain (makeupDb));

    const int lookaheadSamples = lookaheadOn
        ? juce::jlimit (1, lookaheadBufMask - 1, juce::roundToInt (0.005 * effSr))
        : 0;

    float blockMaxIn = 0.0f;
    float blockMaxGr = 0.0f;
    double blockSumSqIn = 0.0;
    int totalProcessedSamples = 0;

    juce::dsp::AudioBlock<float> mainBlock (buffer);

    // Découpe en sous-blocs <= preparedBlockSize (indispensable sous FL Studio en blocs variables)
    int offset = 0;
    while (offset < numSamples)
    {
        const int chunkLen = juce::jmin (preparedBlockSize, numSamples - offset);
        auto subBlock = mainBlock.getSubBlock ((size_t) offset, (size_t) chunkLen)
                                 .getSubsetChannelBlock (0, (size_t) numChannels);

        if (osMode == 1)
        {
            auto osBlock = os2x.processSamplesUp (subBlock);
            const int osN = (int) osBlock.getNumSamples();
            totalProcessedSamples += osN;
            float* c0 = osBlock.getChannelPointer (0);
            float* c1 = (numChannels > 1) ? osBlock.getChannelPointer (1) : nullptr;
            processCompressorBlock (c0, c1, osN, (float) effSr, compActive, style, ratio,
                                    attackMs, releaseMs, userHpfOn, userHpfHz, lookaheadSamples,
                                    blockMaxIn, blockMaxGr, blockSumSqIn);
            os2x.processSamplesDown (subBlock);
        }
        else if (osMode == 2)
        {
            auto osBlock = os4x.processSamplesUp (subBlock);
            const int osN = (int) osBlock.getNumSamples();
            totalProcessedSamples += osN;
            float* c0 = osBlock.getChannelPointer (0);
            float* c1 = (numChannels > 1) ? osBlock.getChannelPointer (1) : nullptr;
            processCompressorBlock (c0, c1, osN, (float) effSr, compActive, style, ratio,
                                    attackMs, releaseMs, userHpfOn, userHpfHz, lookaheadSamples,
                                    blockMaxIn, blockMaxGr, blockSumSqIn);
            os4x.processSamplesDown (subBlock);
        }
        else
        {
            totalProcessedSamples += chunkLen;
            float* c0 = subBlock.getChannelPointer (0);
            float* c1 = (numChannels > 1) ? subBlock.getChannelPointer (1) : nullptr;
            processCompressorBlock (c0, c1, chunkLen, (float) sr, compActive, style, ratio,
                                    attackMs, releaseMs, userHpfOn, userHpfHz, lookaheadSamples,
                                    blockMaxIn, blockMaxGr, blockSumSqIn);
        }

        offset += chunkLen;
    }

    // Output Gain
    outputGainProcessor.setGainDecibels (apvts.getRawParameterValue (CompParamIDs::outputGain)->load());
    juce::dsp::ProcessContextReplacing<float> outCtx (mainBlock);
    outputGainProcessor.process (outCtx);

    // Télémétrie + Balistique VU continue
    updateAtomicPeak (inputPeakLevel,  blockMaxIn);
    updateAtomicPeak (gainReductionDb, blockMaxGr);

    if (totalProcessedSamples > 0)
    {
        const float dtSec     = (float) numSamples / (float) sr;
        const float blockRms  = (float) std::sqrt (blockSumSqIn / (double) totalProcessedSamples) * 1.4142135f;
        const float meterLin  = 0.55f * blockRms + 0.45f * blockMaxIn;
        const float targetIn  = (meterLin > 0.00001f)
                                    ? juce::jlimit (-60.0f, 0.0f, MeowDsp::fastGainToDb (meterLin, -60.0f))
                                    : -60.0f;

        const float inCoeff = std::exp (-dtSec / (targetIn > dspMeterInDb ? 0.040f : 0.140f));
        dspMeterInDb = inCoeff * dspMeterInDb + (1.0f - inCoeff) * targetIn;
        if (dspMeterInDb < -59.8f) dspMeterInDb = -60.0f;

        const float targetGr = juce::jlimit (0.0f, 30.0f, blockMaxGr);
        const float grCoeff  = std::exp (-dtSec / (targetGr > dspMeterGrDb ? 0.035f : 0.18f));
        dspMeterGrDb = grCoeff * dspMeterGrDb + (1.0f - grCoeff) * targetGr;
        if (dspMeterGrDb < 0.03f) dspMeterGrDb = 0.0f;

        smoothInputLevelDb.store (dspMeterInDb, std::memory_order_relaxed);
        smoothGrLevelDb   .store (dspMeterGrDb, std::memory_order_relaxed);
        audioBlockCounter .fetch_add (1u, std::memory_order_relaxed);
    }

    if (numChannels > 0)
    {
        const float* r0 = buffer.getReadPointer (0);
        const float* r1 = (numChannels > 1) ? buffer.getReadPointer (1) : r0;

        updateAtomicPeak (outputPeaks[0], buffer.getMagnitude (0, 0, numSamples));
        updateAtomicPeak (outputPeaks[1], (numChannels > 1) ? buffer.getMagnitude (1, 0, numSamples) : buffer.getMagnitude (0, 0, numSamples));

        int s1, n1, s2, n2;
        scopeFifo.prepareToWrite (numSamples, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i)
            scopeBuffer[(size_t) (s1 + i)] = 0.5f * (r0[i] + r1[i]);
        for (int i = 0; i < n2; ++i)
            scopeBuffer[(size_t) (s2 + i)] = 0.5f * (r0[n1 + i] + r1[n1 + i]);
        scopeFifo.finishedWrite (n1 + n2);
    }
}

//==============================================================================
float MeowCompAudioProcessor::consumeOutputPeak (int channel) noexcept
{
    return outputPeaks[juce::jlimit (0, 1, channel)].exchange (0.0f, std::memory_order_relaxed);
}

float MeowCompAudioProcessor::consumeInputPeak() noexcept
{
    return inputPeakLevel.exchange (0.0f, std::memory_order_relaxed);
}

float MeowCompAudioProcessor::consumeGainReductionDb() noexcept
{
    return gainReductionDb.exchange (0.0f, std::memory_order_relaxed);
}

int MeowCompAudioProcessor::pullScopeSamples (float* dest, int maxSamples) noexcept
{
    const int avail = juce::jmin (scopeFifo.getNumReady(), maxSamples);
    if (avail <= 0) return 0;

    int s1, n1, s2, n2;
    scopeFifo.prepareToRead (avail, s1, n1, s2, n2);
    if (n1 > 0) std::memcpy (dest,      scopeBuffer.data() + s1, (size_t) n1 * sizeof (float));
    if (n2 > 0) std::memcpy (dest + n1, scopeBuffer.data() + s2, (size_t) n2 * sizeof (float));
    scopeFifo.finishedRead (n1 + n2);
    return n1 + n2;
}

bool MeowCompAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* MeowCompAudioProcessor::createEditor() { return new MeowCompAudioProcessorEditor (*this); }

void MeowCompAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void MeowCompAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeowCompAudioProcessor();
}
