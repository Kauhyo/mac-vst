/*
  ==============================================================================

    PluginProcessor.cpp  —  CERVEAU AUDIO DE MEOW LIMITER (True Peak Brickwall)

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
        if (std::abs (db) < 0.02f) return "0.0 dBTP";
        return juce::String (db, 1) + " dBTP";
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

    float parseFloatSimple (const juce::String& text)
    {
        return text.trim().retainCharacters ("-0123456789.,").replaceCharacter (',', '.').getFloatValue();
    }

    void updateAtomicPeak (std::atomic<float>& target, float newPeak) noexcept
    {
        float current = target.load (std::memory_order_relaxed);
        while (newPeak > current && ! target.compare_exchange_weak (current, newPeak, std::memory_order_relaxed)) {}
    }

    // Soft-clipper musical (courbe C1 au-dessus du genou) pour les styles Punchy / Modern Loud
    inline float softLimitAbove (float x, float ceiling, float softness) noexcept
    {
        const float ax = std::abs (x);
        const float kneeStart = ceiling * (1.0f - softness);
        if (ax <= kneeStart) return x;
        const float range = juce::jmax (1.0e-5f, ceiling - kneeStart);
        const float over  = (ax - kneeStart) / range;
        const float shaped = kneeStart + range * MeowDsp::fastTanh (over);
        return (x >= 0.0f) ? shaped : -shaped;
    }
}

//==============================================================================
MeowLimiterAudioProcessor::MeowLimiterAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "MeowLimiterParams", createParameterLayout())
{
    outputPeaks[0].store (0.0f);
    outputPeaks[1].store (0.0f);
}

MeowLimiterAudioProcessor::~MeowLimiterAudioProcessor()
{
    cancelPendingUpdate();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MeowLimiterAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttrs   = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatDb).withValueFromStringFunction (parseFloatSimple);
    auto ceilAttrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatCeiling).withValueFromStringFunction (parseFloatSimple);
    auto msAttrs   = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatMs).withValueFromStringFunction (parseFloatSimple);
    auto pctAttrs  = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatPercent).withValueFromStringFunction (parseFloatSimple);

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { LimiterParamIDs::limIn, 1 }, "Limiter Active", true));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { LimiterParamIDs::limStyle, 1 }, "Style",
        LimiterParamIDs::styleChoices, LimiterParamIDs::StyleTransparent));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { LimiterParamIDs::limGain, 1 }, "Gain",
        juce::NormalisableRange<float> (0.0f, 18.0f, 0.1f), 0.0f, dbAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { LimiterParamIDs::limCeiling, 1 }, "Ceiling",
        juce::NormalisableRange<float> (-6.0f, 0.0f, 0.1f), -1.0f, ceilAttrs));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { LimiterParamIDs::limLookaheadOn, 1 }, "Lookahead On", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { LimiterParamIDs::limLookahead, 1 }, "Lookahead",
        juce::NormalisableRange<float> (0.1f, 5.0f, 0.1f), 1.5f, msAttrs));

    // Courbes logarithmiques continues sur Attack et Release (zéro zone morte)
    juce::NormalisableRange<float> attackRange (
        0.1f, 50.0f,
        [] (float s, float e, float p)
        {
            constexpr float off = 1.0f;
            return (s + off) * std::pow ((e + off) / (s + off), juce::jlimit (0.0f, 1.0f, p)) - off;
        },
        [] (float s, float e, float v)
        {
            constexpr float off = 1.0f;
            return std::log ((juce::jlimit (s, e, v) + off) / (s + off)) / std::log ((e + off) / (s + off));
        });

    juce::NormalisableRange<float> releaseRange (
        10.0f, 1200.0f,
        [] (float s, float e, float p)
        {
            return s * std::pow (e / s, juce::jlimit (0.0f, 1.0f, p));
        },
        [] (float s, float e, float v)
        {
            return std::log (juce::jlimit (s, e, v) / s) / std::log (e / s);
        });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { LimiterParamIDs::limAttack, 1 }, "Attack",
        attackRange, 1.5f, msAttrs));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { LimiterParamIDs::limRelease, 1 }, "Release",
        releaseRange, 120.0f, msAttrs));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { LimiterParamIDs::limAutoRel, 1 }, "Auto Release", true));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { LimiterParamIDs::limStereoLink, 1 }, "Stereo Link",
        juce::NormalisableRange<float> (0.0f, 100.0f, 1.0f), 100.0f, pctAttrs));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { LimiterParamIDs::limTruePeak, 1 }, "True Peak", true));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { LimiterParamIDs::limUnityGain, 1 }, "1:1 Monitor", false));

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { LimiterParamIDs::limOversampling, 1 }, "Oversampling",
        LimiterParamIDs::osChoices, 2)); // 4x True Peak par défaut !

    layout.add (std::make_unique<juce::AudioParameterChoice> (
        juce::ParameterID { LimiterParamIDs::limDither, 1 }, "Dither",
        LimiterParamIDs::ditherChoices, 0));

    return layout;
}

//==============================================================================
const juce::String MeowLimiterAudioProcessor::getName() const { return JucePlugin_Name; }
bool MeowLimiterAudioProcessor::acceptsMidi() const  { return false; }
bool MeowLimiterAudioProcessor::producesMidi() const { return false; }
bool MeowLimiterAudioProcessor::isMidiEffect() const { return false; }
double MeowLimiterAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int MeowLimiterAudioProcessor::getNumPrograms() { return 1; }
int MeowLimiterAudioProcessor::getCurrentProgram() { return 0; }
void MeowLimiterAudioProcessor::setCurrentProgram (int) {}
const juce::String MeowLimiterAudioProcessor::getProgramName (int) { return {}; }
void MeowLimiterAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void MeowLimiterAudioProcessor::updateKWeightingCoeffs (double sr)
{
    const double safeSr = juce::jmax (8000.0, sr);

    // Formules analytiques EXACTES ITU-R BS.1770-4 (Brecht De Man 2018) en double 64-bit
    // Reproduit à 14 décimales les coefficients officiels à 48 kHz et reste exact à 44.1 / 88.2 / 96 / 192 kHz !
    {
        // Stage 1 : Pre-filter High Shelf (+3.99984 dB à 1681.97 Hz, modèle acoustique tête humaine)
        const double db = 3.999843853973347;
        const double f0 = 1681.974450955533;
        const double Q  = 0.7071752369554196;
        const double K  = std::tan (juce::MathConstants<double>::pi * juce::jmin (f0, safeSr * 0.45) / safeSr);
        const double Vh = std::pow (10.0, db / 20.0);
        const double Vb = std::pow (Vh, 0.4996667741545416);
        const double a0 = 1.0 + K / Q + K * K;

        const double b0 = (Vh + Vb * K / Q + K * K) / a0;
        const double b1 = 2.0 * (K * K - Vh) / a0;
        const double b2 = (Vh - Vb * K / Q + K * K) / a0;
        const double a1 = 2.0 * (K * K - 1.0) / a0;
        const double a2 = (1.0 - K / Q + K * K) / a0;

        for (int ch = 0; ch < 2; ++ch)
        {
            kShelf[ch].setCoeffs (b0, b1, b2, a1, a2);
            kShelf[ch].reset();
        }
    }

    {
        // Stage 2 : RLB High-Pass 2ème ordre (38.135 Hz, b = [1, -2, 1] exactement comme BS.1770-4)
        const double f0 = 38.13547087602444;
        const double Q  = 0.5003270373238773;
        const double K  = std::tan (juce::MathConstants<double>::pi * f0 / safeSr);
        const double a0 = 1.0 + K / Q + K * K;

        const double b0 =  1.0;
        const double b1 = -2.0;
        const double b2 =  1.0;
        const double a1 =  2.0 * (K * K - 1.0) / a0;
        const double a2 = (1.0 - K / Q + K * K) / a0;

        for (int ch = 0; ch < 2; ++ch)
        {
            kHighPass[ch].setCoeffs (b0, b1, b2, a1, a2);
            kHighPass[ch].reset();
        }
    }

    truePeakMeter.reset();
    lufsSamplesPer100ms = juce::jmax (64, juce::roundToInt (safeSr * 0.1));
}

void MeowLimiterAudioProcessor::resetLoudnessInternal()
{
    lufsBlockEnergy.fill (0.0);
    lufsBlockIdx        = 0;
    lufsBlockCount      = 0;
    lufsAccumEnergy     = 0.0;
    lufsAccumSamples    = 0;
    lufsHistCount.fill  (0u);
    lufsHistEnergy.fill (0.0);
    lufsHistTotalBlocks = 0;
    truePeakMeter.reset();
    for (int ch = 0; ch < 2; ++ch)
    {
        kShelf[ch].reset();
        kHighPass[ch].reset();
    }

    momentaryLufs    .store (-70.0f, std::memory_order_relaxed);
    shortTermLufs    .store (-70.0f, std::memory_order_relaxed);
    integratedLufs   .store (-70.0f, std::memory_order_relaxed);
    truePeakDb       .store (-60.0f, std::memory_order_relaxed);
    maxTruePeakHoldDb.store (-60.0f, std::memory_order_relaxed);
    maxGrHoldDb      .store (0.0f,   std::memory_order_relaxed);
}

void MeowLimiterAudioProcessor::resetLimiterStates (double effSr)
{
    const bool active     = apvts.getRawParameterValue (LimiterParamIDs::limIn)->load() > 0.5f;
    const float gainDb    = apvts.getRawParameterValue (LimiterParamIDs::limGain)->load();
    const float ceilDb    = apvts.getRawParameterValue (LimiterParamIDs::limCeiling)->load();
    const bool unityOn    = apvts.getRawParameterValue (LimiterParamIDs::limUnityGain)->load() > 0.5f;

    limWetMix.reset (effSr, 0.015);
    limWetMix.setCurrentAndTargetValue (active ? 1.0f : 0.0f);

    gainLinSmooth.reset (effSr, 0.015);
    gainLinSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (gainDb));

    ceilingLinSmooth.reset (effSr, 0.015);
    ceilingLinSmooth.setCurrentAndTargetValue (juce::Decibels::decibelsToGain (ceilDb));

    unityCompSmooth.reset (currentSampleRate.load(), 0.020);
    unityCompSmooth.setCurrentAndTargetValue ((unityOn && active) ? juce::Decibels::decibelsToGain (-gainDb) : 1.0f);

    for (int ch = 0; ch < 2; ++ch)
    {
        delayBuf[ch].fill (0.0f);
        peakRing[ch].fill (0.0f);
        dqHead[ch]    = 0;
        dqTail[ch]    = 0;
        fastGrDb[ch]  = 0.0f;
        slowGrDb[ch]  = 0.0f;
        dynRmsSq[ch]  = 0.0f;
        ditherErr[ch] = 0.0f;
    }
    delayWritePos = 0;
    sampleCounter = 0;
}

void MeowLimiterAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate.store (sampleRate);

    const int reqOs   = juce::jlimit (0, 3, (int) apvts.getRawParameterValue (LimiterParamIDs::limOversampling)->load());
    const bool tpOn   = apvts.getRawParameterValue (LimiterParamIDs::limTruePeak)->load() > 0.5f;
    lastEffOsMode     = tpOn ? juce::jmax (2, reqOs) : reqOs;
    lastLookaheadOn   = apvts.getRawParameterValue (LimiterParamIDs::limLookaheadOn)->load() > 0.5f;
    const int factor  = 1 << lastEffOsMode;
    effectiveOsFactor.store (factor, std::memory_order_relaxed);

    preparedBlockSize = juce::jmax (samplesPerBlock, 1024);
    const size_t maxBlock = (size_t) preparedBlockSize;
    os2x.initProcessing (maxBlock); os2x.reset();
    os4x.initProcessing (maxBlock); os4x.reset();
    os8x.initProcessing (maxBlock); os8x.reset();

    resetLimiterStates (sampleRate * (double) factor);
    updateKWeightingCoeffs (sampleRate);
    resetLoudnessInternal();

    dspMeterInDb  = -60.0f;
    dspMeterOutDb = -60.0f;
    dspMeterGrDb  = 0.0f;
    smoothInputDb .store (-60.0f, std::memory_order_relaxed);
    smoothOutputDb.store (-60.0f, std::memory_order_relaxed);
    smoothGrDb    .store (0.0f,   std::memory_order_relaxed);
    truePeakDb    .store (-60.0f, std::memory_order_relaxed);
    outputPeaks[0].store (0.0f);
    outputPeaks[1].store (0.0f);

    updateTotalLatency();
}

void MeowLimiterAudioProcessor::updateTotalLatency()
{
    const double sr   = juce::jmax (8000.0, currentSampleRate.load());
    const int reqOs   = juce::jlimit (0, 3, (int) apvts.getRawParameterValue (LimiterParamIDs::limOversampling)->load());
    const bool tpOn   = apvts.getRawParameterValue (LimiterParamIDs::limTruePeak)->load() > 0.5f;
    const bool laOn   = apvts.getRawParameterValue (LimiterParamIDs::limLookaheadOn)->load() > 0.5f;
    const int effMode = tpOn ? juce::jmax (2, reqOs) : reqOs;

    int totalLat = laOn ? juce::roundToInt (0.005 * sr) : 0; // 0 latence lookahead quand désactivé !
    if      (effMode == 1) totalLat += juce::roundToInt (os2x.getLatencyInSamples());
    else if (effMode == 2) totalLat += juce::roundToInt (os4x.getLatencyInSamples());
    else if (effMode == 3) totalLat += juce::roundToInt (os8x.getLatencyInSamples());

    setLatencySamples (totalLat);
}

void MeowLimiterAudioProcessor::handleAsyncUpdate()
{
    if (latencyNeedsUpdate.exchange (false))
        updateTotalLatency();
}

void MeowLimiterAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool MeowLimiterAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainOutputChannelSet() == layouts.getMainInputChannelSet();
}
#endif

//==============================================================================
// CŒUR DSP TRUE PEAK BRICKWALL (100 % zéro-allocation, O(1) par échantillon)
//==============================================================================
void MeowLimiterAudioProcessor::processLimiterCore (float* ch0, float* ch1, int numSamples, float effSr,
                                                    bool limActive, int style, bool lookaheadOn, float lookaheadMs,
                                                    float attackMs, float releaseMs, bool autoRel,
                                                    float stereoLink, bool truePeakOn,
                                                    float& blockMaxIn, float& blockMaxOut,
                                                    float& blockMaxGr,
                                                    double& blockSumSqIn, double& blockSumSqOut) noexcept
{
    // Si Lookahead ON : ligne à retard fixe 5.0 ms (zéro coupure PDC au réglage).
    // Si Lookahead OFF : 0 ms de retard (limiteur brickwall instantané zéro-latence lookahead).
    const int maxLaSmp = juce::jlimit (4, delayBufMask - 8, juce::roundToInt (0.005f * effSr));
    const int laSmp    = lookaheadOn
        ? juce::jlimit (1, maxLaSmp, juce::roundToInt (lookaheadMs * 0.001f * effSr))
        : 0;

    // Réglages musicaux propres à chacun des 4 styles
    float atkScale = 1.0f, relScale = 1.0f, slowMix = 0.0f;
    float autoFastRelMs = 55.0f, autoSlowRelMs = 380.0f;
    float softClipAmt = 0.0f, rmsStageMix = 0.0f;

    switch (style)
    {
        case LimiterParamIDs::StylePunchy:
            atkScale      = 1.60f;
            relScale      = 0.72f;
            autoFastRelMs = 40.0f;
            autoSlowRelMs = 260.0f;
            slowMix       = autoRel ? 0.40f : 0.0f;
            softClipAmt   = 0.08f; // Micro soft-clipping sur la crête extrême pour garder le snap
            break;
        case LimiterParamIDs::StyleDynamic:
            atkScale      = 1.35f;
            relScale      = 1.15f;
            autoFastRelMs = 70.0f;
            autoSlowRelMs = 480.0f;
            slowMix       = autoRel ? 0.70f : 0.25f;
            rmsStageMix   = 0.32f; // Étage RMS doux qui préserve le contraste macro-dynamique
            break;
        case LimiterParamIDs::StyleModernLoud:
            atkScale      = 0.75f;
            relScale      = 0.55f;
            autoFastRelMs = 28.0f;
            autoSlowRelMs = 200.0f;
            slowMix       = autoRel ? 0.32f : 0.0f;
            softClipAmt   = 0.14f; // Pré-mise en forme harmonique dense pour LUFS élevé propre
            break;
        case LimiterParamIDs::StyleTransparent:
        default:
            atkScale      = 0.85f;
            relScale      = 1.00f;
            autoFastRelMs = 55.0f;
            autoSlowRelMs = 380.0f;
            slowMix       = autoRel ? 0.58f : 0.0f;
            break;
    }

    // En mode AUTO REL, le limiteur pilote lui-même le double Release (le potard RELEASE est grisé)
    const float effAtkMs  = lookaheadOn
        ? juce::jmax (0.05f, juce::jmin (attackMs * atkScale, lookaheadMs * 0.42f + 0.08f))
        : juce::jmax (0.05f, attackMs * atkScale);
    const float effRelMs  = autoRel ? autoFastRelMs : juce::jmax (8.0f, releaseMs * relScale);
    const float slowRelMs = autoRel ? autoSlowRelMs : (effRelMs * 4.2f);

    const float atkCoeff     = std::exp (-1.0f / juce::jmax (1.0f, effAtkMs  * 0.001f * effSr));
    const float relCoeff     = std::exp (-1.0f / juce::jmax (1.0f, effRelMs  * 0.001f * effSr));
    const float slowRelCoeff = std::exp (-1.0f / juce::jmax (1.0f, slowRelMs * 0.001f * effSr));
    const float rmsCoeff     = std::exp (-1.0f / juce::jmax (1.0f, 0.035f * effSr));
    const float linkFrac     = juce::jlimit (0.0f, 1.0f, stereoLink * 0.01f);

    for (int i = 0; i < numSamples; ++i)
    {
        const float raw0 = (ch0 != nullptr) ? ch0[i] : 0.0f;
        const float raw1 = (ch1 != nullptr) ? ch1[i] : raw0;

        const float driveLin = gainLinSmooth.getNextValue();
        // Micro-marge interne -0.04 dB en mode True Peak ON : compense tout micro-ringing du filtre downsampling
        const float rawCeil  = ceilingLinSmooth.getNextValue();
        const float ceilLin  = truePeakOn ? (rawCeil * 0.9954054f) : rawCeil;
        const float wetMix   = limWetMix.getNextValue();

        const float in0 = raw0 * driveLin;
        const float in1 = raw1 * driveLin;

        float d0 = in0;
        float d1 = in1;
        float det[2] { 0.0f, 0.0f };

        if (lookaheadOn)
        {
            // Écrit le signal d'entrée (avec Gain) dans le tampon circulaire fixe 5 ms
            delayBuf[0][(size_t) delayWritePos] = in0;
            delayBuf[1][(size_t) delayWritePos] = in1;

            const int audioReadPos = (delayWritePos - maxLaSmp) & delayBufMask;
            d0 = delayBuf[0][(size_t) audioReadPos];
            d1 = delayBuf[1][(size_t) audioReadPos];

            const int leadPos = (audioReadPos + laSmp) & delayBufMask;
            const float lead0 = std::abs (delayBuf[0][(size_t) leadPos]);
            const float lead1 = std::abs (delayBuf[1][(size_t) leadPos]);

            const float leadLinked = juce::jmax (lead0, lead1);
            det[0] = lead0 + linkFrac * (leadLinked - lead0);
            det[1] = lead1 + linkFrac * (leadLinked - lead1);
        }
        else
        {
            // Lookahead OFF : détection instantanée sans aucun retard !
            const float a0 = std::abs (in0);
            const float a1 = std::abs (in1);
            const float linked = juce::jmax (a0, a1);
            det[0] = a0 + linkFrac * (linked - a0);
            det[1] = a1 + linkFrac * (linked - a1);
        }

        // Télémétrie du signal entrant au point de lecture (aligné dans le temps avec la sortie)
        const float inPeak = juce::jmax (std::abs (d0), std::abs (d1));
        if (inPeak > blockMaxIn) blockMaxIn = inPeak;
        blockSumSqIn += 0.5 * ((double) d0 * (double) d0 + (double) d1 * (double) d1);

        ++sampleCounter;
        const juce::uint64 expireBefore = (lookaheadOn && sampleCounter > (juce::uint64) laSmp)
                                            ? (sampleCounter - (juce::uint64) laSmp)
                                            : 0u;

        float outSample[2] { d0, d1 };
        float maxChGr = 0.0f;

        for (int ch = 0; ch < 2; ++ch)
        {
            float peakWin = det[ch];
            if (lookaheadOn)
            {
                // Mise à jour O(1) de la deque monotone max sur la fenêtre [audioReadPos .. leadPos]
                auto& head = dqHead[ch];
                auto& tail = dqTail[ch];

                while (tail != head && maxDequeVal[ch][(size_t) ((tail - 1) & delayBufMask)] <= det[ch])
                    tail = (tail - 1) & delayBufMask;

                maxDequeIdx[ch][(size_t) tail] = sampleCounter;
                maxDequeVal[ch][(size_t) tail] = det[ch];
                tail = (tail + 1) & delayBufMask;

                while (head != tail && maxDequeIdx[ch][(size_t) head] <= expireBefore)
                    head = (head + 1) & delayBufMask;

                peakWin = juce::jmax (maxDequeVal[ch][(size_t) head], std::abs (outSample[ch]));
            }

            // Étage RMS doux optionnel pour le style "Dynamic"
            if (rmsStageMix > 0.0f)
            {
                const float sq = outSample[ch] * outSample[ch];
                dynRmsSq[ch] = rmsCoeff * dynRmsSq[ch] + (1.0f - rmsCoeff) * sq;
                const float rmsLev = std::sqrt (juce::jmax (0.0f, dynRmsSq[ch])) * 1.4142135f;
                if (rmsLev > ceilLin * 0.72f)
                    peakWin = juce::jmax (peakWin, rmsLev * (1.0f + rmsStageMix * 0.35f));
            }

            // Réduction de gain requise (en dB positifs) pour tenir sous le Ceiling
            const float targetGrDb = (peakWin > ceilLin)
                                       ? MeowDsp::fastGainToDb (peakWin / juce::jmax (1.0e-5f, ceilLin), 0.0f)
                                       : 0.0f;

            // Enveloppe rapide (attrape chaque transitoire)
            if (targetGrDb > fastGrDb[ch])
                fastGrDb[ch] = atkCoeff * fastGrDb[ch] + (1.0f - atkCoeff) * targetGrDb;
            else
                fastGrDb[ch] = relCoeff * fastGrDb[ch] + (1.0f - relCoeff) * targetGrDb;

            float effGr = fastGrDb[ch];

            // Auto-Release programme-dépendant (évite le pompage sur basses longues)
            if (slowMix > 0.0f)
            {
                if (targetGrDb > slowGrDb[ch])
                    slowGrDb[ch] = atkCoeff * slowGrDb[ch] + (1.0f - atkCoeff) * targetGrDb;
                else
                    slowGrDb[ch] = slowRelCoeff * slowGrDb[ch] + (1.0f - slowRelCoeff) * targetGrDb;

                effGr = juce::jmax (fastGrDb[ch], slowGrDb[ch] * slowMix);
            }

            // Applique la réduction de gain sur l'échantillon retardé
            float limited = outSample[ch] * MeowDsp::fastDbToGain (-effGr);

            // Mise en forme douce sur les styles Punchy / Modern Loud
            if (softClipAmt > 0.0f)
                limited = softLimitAbove (limited, ceilLin, softClipAmt);

            // Garde-fou Brickwall absolu : zéro dépassement au-dessus du Ceiling !
            if (limited >  ceilLin) limited =  ceilLin;
            if (limited < -ceilLin) limited = -ceilLin;

            // Bypass doux (15 ms sans clic) : en bypass, on sort le signal brut non poussé
            const float dryDelayed = outSample[ch] / juce::jmax (1.0e-5f, driveLin);
            outSample[ch] = dryDelayed + wetMix * (limited - dryDelayed);

            if (limActive && effGr > maxChGr)
                maxChGr = effGr;
        }

        if (ch0 != nullptr) ch0[i] = outSample[0];
        if (ch1 != nullptr) ch1[i] = outSample[1];

        const float outPeak = juce::jmax (std::abs (outSample[0]), std::abs (outSample[1]));
        if (outPeak > blockMaxOut) blockMaxOut = outPeak;
        if (maxChGr > blockMaxGr)  blockMaxGr  = maxChGr;
        blockSumSqOut += 0.5 * ((double) outSample[0] * (double) outSample[0]
                              + (double) outSample[1] * (double) outSample[1]);

        delayWritePos = (delayWritePos + 1) & delayBufMask;
    }
}

//==============================================================================
// DITHER TPDF + VRAI COMPTEUR TRUE PEAK 4x & LUFS ITU-R BS.1770-4 + 1:1 MONITOR
//==============================================================================
void MeowLimiterAudioProcessor::processDitherAndMeters (juce::AudioBuffer<float>& buffer,
                                                        int numChannels, int numSamples,
                                                        double sr, int ditherMode,
                                                        float ceilingLin, bool limActive) noexcept
{
    juce::ignoreUnused (sr);

    // 1) TPDF Dither (16-bit ou 24-bit) avec léger noise-shaping 1er ordre
    //    Appliqué AVANT les compteurs pour mesurer la vraie sortie finale envoyée au DAW !
    if (ditherMode > 0 && limActive)
    {
        const float lsb = (ditherMode == 1) ? (1.0f / 32768.0f) : (1.0f / 8388608.0f);
        for (int ch = 0; ch < numChannels; ++ch)
        {
            float* dst = buffer.getWritePointer (ch);
            for (int i = 0; i < numSamples; ++i)
            {
                const float triNoise = (nextUniformRand() + nextUniformRand()) * 0.5f * lsb;
                const float shaped   = dst[i] + triNoise - 0.5f * ditherErr[ch];
                const float quant    = std::round (shaped / lsb) * lsb;
                ditherErr[ch]        = quant - shaped;
                dst[i]               = juce::jlimit (-ceilingLin, ceilingLin, quant);
            }
        }
    }

    const float* r0 = buffer.getReadPointer (0);
    const float* r1 = (numChannels > 1) ? buffer.getReadPointer (1) : nullptr;

    // 2) Mesure TRUE PEAK 4x ITU-R BS.1770-4 Annexe 2 sur la vraie sortie finale (avant 1:1 Monitor)
    const float tpLin = truePeakMeter.processBlock (r0, r1, numSamples);
    const float curTpDb = (tpLin > 1.0e-6f)
        ? juce::jlimit (-60.0f, 12.0f, (float) (20.0 * std::log10 ((double) tpLin)))
        : -60.0f;
    truePeakDb.store (curTpDb, std::memory_order_relaxed);
    float prevMaxTp = maxTruePeakHoldDb.load (std::memory_order_relaxed);
    if (curTpDb > prevMaxTp)
        maxTruePeakHoldDb.store (curTpDb, std::memory_order_relaxed);

    // 3) Mesure LUFS ITU-R BS.1770-4 exacte (K-weighting 64-bit, Mono = 1 canal, Stéréo = L + R)
    for (int i = 0; i < numSamples; ++i)
    {
        const double k0 = kHighPass[0].process (kShelf[0].process ((double) r0[i]));
        double sqSum = k0 * k0;
        if (r1 != nullptr)
        {
            const double k1 = kHighPass[1].process (kShelf[1].process ((double) r1[i]));
            sqSum += k1 * k1;
        }
        lufsAccumEnergy += sqSum;
        ++lufsAccumSamples;

        if (lufsAccumSamples >= lufsSamplesPer100ms)
        {
            const double meanSq = lufsAccumEnergy / (double) lufsAccumSamples;
            lufsAccumEnergy  = 0.0;
            lufsAccumSamples = 0;

            lufsBlockEnergy[(size_t) lufsBlockIdx] = meanSq;
            lufsBlockIdx = (lufsBlockIdx + 1) % numLufsBlocks;
            if (lufsBlockCount < numLufsBlocks) ++lufsBlockCount;

            // Momentary = vraie fenêtre glissante 400 ms (toujours divisé par 4 blocs de 100 ms)
            double mSum = 0.0;
            for (int b = 0; b < 4; ++b)
            {
                const int idx = (lufsBlockIdx - 1 - b + numLufsBlocks) % numLufsBlocks;
                mSum += lufsBlockEnergy[(size_t) idx];
            }
            const double mMean = mSum * 0.25;
            const double mLufsD = (mMean > 1.0e-12) ? (-0.691 + 10.0 * std::log10 (mMean)) : -100.0;
            momentaryLufs.store (juce::jlimit (-70.0f, 10.0f, (float) mLufsD), std::memory_order_relaxed);

            // Short-Term = vraie fenêtre glissante 3.0 s (toujours divisé par 30 blocs -> zéro saut artificiel !)
            double sSum = 0.0;
            for (int b = 0; b < numLufsBlocks; ++b)
                sSum += lufsBlockEnergy[(size_t) b];
            const double sMean = sSum / (double) numLufsBlocks;
            const double sLufsD = (sMean > 1.0e-12) ? (-0.691 + 10.0 * std::log10 (sMean)) : -100.0;
            shortTermLufs.store (juce::jlimit (-70.0f, 10.0f, (float) sLufsD), std::memory_order_relaxed);

            // Integrated BS.1770-4 : uniquement après les 400 premières ms et au-dessus du gate absolu (-70 LUFS)
            if (lufsBlockCount >= 4 && mLufsD > -70.0)
            {
                // Bins de 0.05 LU (-70.0 à +10.0 LUFS) stockant l'énergie LINÉAIRE EXACTE (précision < 0.01 LU)
                const int bin = juce::jlimit (0, lufsHistBins - 1, (int) std::floor ((mLufsD + 70.0) * 20.0));
                ++lufsHistCount[(size_t) bin];
                lufsHistEnergy[(size_t) bin] += mMean;
                ++lufsHistTotalBlocks;

                // Pass 1 : moyenne d'énergie exacte de tous les blocs au-dessus de -70 LUFS
                double absEnergySum = 0.0;
                for (int k = 0; k < lufsHistBins; ++k)
                    if (lufsHistCount[(size_t) k] > 0u)
                        absEnergySum += lufsHistEnergy[(size_t) k];

                const double absAvg      = absEnergySum / (double) lufsHistTotalBlocks;
                const double relGateLufs = (-0.691 + 10.0 * std::log10 (juce::jmax (1.0e-12, absAvg))) - 10.0;
                const int    startBin    = juce::jlimit (0, lufsHistBins - 1, (int) std::floor ((relGateLufs + 70.0) * 20.0));

                // Pass 2 : moyenne exacte de tous les blocs au-dessus du gate relatif (L_abs - 10 LU)
                double       relEnergySum = 0.0;
                juce::uint64 relCount     = 0;
                for (int k = startBin; k < lufsHistBins; ++k)
                {
                    if (lufsHistCount[(size_t) k] > 0u)
                    {
                        relEnergySum += lufsHistEnergy[(size_t) k];
                        relCount     += lufsHistCount[(size_t) k];
                    }
                }
                if (relCount > 0u)
                {
                    const double iLufsD = -0.691 + 10.0 * std::log10 (juce::jmax (1.0e-12, relEnergySum / (double) relCount));
                    integratedLufs.store (juce::jlimit (-70.0f, 10.0f, (float) iLufsD), std::memory_order_relaxed);
                }
            }
        }
    }

    // 4) 1:1 Monitor (compensation -Gain pour écoute à volume égal sans fausser les compteurs mastering !)
    if (unityCompSmooth.isSmoothing() || std::abs (unityCompSmooth.getTargetValue() - 1.0f) > 0.0005f)
    {
        for (int i = 0; i < numSamples; ++i)
        {
            const float c = unityCompSmooth.getNextValue();
            for (int ch = 0; ch < numChannels; ++ch)
                buffer.getWritePointer (ch)[i] *= c;
        }
    }
}

//==============================================================================
void MeowLimiterAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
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

    if (resetLoudnessFlag.exchange (false, std::memory_order_relaxed))
        resetLoudnessInternal();

    const bool  limActive   = apvts.getRawParameterValue (LimiterParamIDs::limIn)->load() > 0.5f;
    const int   style       = (int) apvts.getRawParameterValue (LimiterParamIDs::limStyle)->load();
    const float gainDb      = apvts.getRawParameterValue (LimiterParamIDs::limGain)->load();
    const float ceilDb      = apvts.getRawParameterValue (LimiterParamIDs::limCeiling)->load();
    const bool  lookaheadOn = apvts.getRawParameterValue (LimiterParamIDs::limLookaheadOn)->load() > 0.5f;
    const float lookaheadMs = apvts.getRawParameterValue (LimiterParamIDs::limLookahead)->load();
    const float attackMs    = apvts.getRawParameterValue (LimiterParamIDs::limAttack)->load();
    const float releaseMs   = apvts.getRawParameterValue (LimiterParamIDs::limRelease)->load();
    const bool  autoRel     = apvts.getRawParameterValue (LimiterParamIDs::limAutoRel)->load() > 0.5f;
    const float stereoLink  = apvts.getRawParameterValue (LimiterParamIDs::limStereoLink)->load();
    const bool  truePeakOn  = apvts.getRawParameterValue (LimiterParamIDs::limTruePeak)->load() > 0.5f;
    const bool  unityOn     = apvts.getRawParameterValue (LimiterParamIDs::limUnityGain)->load() > 0.5f;
    const int   reqOsMode   = juce::jlimit (0, 3, (int) apvts.getRawParameterValue (LimiterParamIDs::limOversampling)->load());
    const int   ditherMode  = juce::jlimit (0, 2, (int) apvts.getRawParameterValue (LimiterParamIDs::limDither)->load());

    const int    effOsMode = truePeakOn ? juce::jmax (2, reqOsMode) : reqOsMode;
    const int    osFactor  = 1 << effOsMode;
    const double sr        = juce::jmax (8000.0, currentSampleRate.load());
    const double effSr     = sr * (double) osFactor;
    effectiveOsFactor.store (osFactor, std::memory_order_relaxed);

    if (effOsMode != lastEffOsMode || lookaheadOn != lastLookaheadOn)
    {
        if (effOsMode != lastEffOsMode)
        {
            os2x.reset(); os4x.reset(); os8x.reset();
        }
        lastEffOsMode   = effOsMode;
        lastLookaheadOn = lookaheadOn;
        resetLimiterStates (effSr);
        latencyNeedsUpdate.store (true);
        triggerAsyncUpdate();
    }

    const float ceilLin = MeowDsp::fastDbToGain (ceilDb);
    limWetMix       .setTargetValue (limActive ? 1.0f : 0.0f);
    gainLinSmooth   .setTargetValue (MeowDsp::fastDbToGain (gainDb));
    ceilingLinSmooth.setTargetValue (ceilLin);
    unityCompSmooth .setTargetValue ((unityOn && limActive) ? MeowDsp::fastDbToGain (-gainDb) : 1.0f);

    float  blockMaxIn    = 0.0f;
    float  blockMaxOut   = 0.0f;
    float  blockMaxGr    = 0.0f;
    double blockSumSqIn  = 0.0;
    double blockSumSqOut = 0.0;
    int    procSamples   = 0;

    // Découpe en sous-blocs <= preparedBlockSize (indispensable sous FL Studio en blocs variables)
    int offset = 0;
    while (offset < numSamples)
    {
        const int chunkLen = juce::jmin (preparedBlockSize, numSamples - offset);
        juce::dsp::AudioBlock<float> fullBlock (buffer);
        auto subBlock = fullBlock.getSubBlock ((size_t) offset, (size_t) chunkLen)
                                 .getSubsetChannelBlock (0, (size_t) numChannels);

        auto runOversampled = [&] (juce::dsp::Oversampling<float>& os)
        {
            auto osBlock = os.processSamplesUp (subBlock);
            const int osN = (int) osBlock.getNumSamples();
            procSamples += osN;
            float* c0 = osBlock.getChannelPointer (0);
            float* c1 = (numChannels > 1) ? osBlock.getChannelPointer (1) : nullptr;
            processLimiterCore (c0, c1, osN, (float) effSr, limActive, style, lookaheadOn, lookaheadMs,
                                attackMs, releaseMs, autoRel, stereoLink, truePeakOn,
                                blockMaxIn, blockMaxOut, blockMaxGr,
                                blockSumSqIn, blockSumSqOut);
            os.processSamplesDown (subBlock);
        };

        if      (effOsMode == 1) runOversampled (os2x);
        else if (effOsMode == 2) runOversampled (os4x);
        else if (effOsMode == 3) runOversampled (os8x);
        else
        {
            procSamples += chunkLen;
            float* c0 = subBlock.getChannelPointer (0);
            float* c1 = (numChannels > 1) ? subBlock.getChannelPointer (1) : nullptr;
            processLimiterCore (c0, c1, chunkLen, (float) sr, limActive, style, lookaheadOn, lookaheadMs,
                                attackMs, releaseMs, autoRel, stereoLink, truePeakOn,
                                blockMaxIn, blockMaxOut, blockMaxGr,
                                blockSumSqIn, blockSumSqOut);
        }

        offset += chunkLen;
    }

    // Garde-fou final post-downsampling (empêche tout dépassement échantillon au-dessus du Ceiling)
    if (limActive)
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

    // Dither + Vrai True Peak 4x BS.1770-4 + LUFS BS.1770-4 + 1:1 Monitor
    processDitherAndMeters (buffer, numChannels, numSamples, sr, ditherMode, ceilLin, limActive);

    // Télémétrie + Balistique VU continue
    if (procSamples > 0)
    {
        const float dtSec     = (float) numSamples / (float) sr;
        const float rmsIn     = (float) std::sqrt (blockSumSqIn  / (double) procSamples) * 1.4142135f;
        const float rmsOut    = (float) std::sqrt (blockSumSqOut / (double) procSamples) * 1.4142135f;
        const float targetIn  = juce::jlimit (-60.0f, 12.0f, MeowDsp::fastGainToDb (0.45f * rmsIn  + 0.55f * blockMaxIn,  -60.0f));
        const float targetOut = juce::jlimit (-60.0f, 6.0f,  MeowDsp::fastGainToDb (0.45f * rmsOut + 0.55f * blockMaxOut, -60.0f));

        const float inC  = std::exp (-dtSec / (targetIn  > dspMeterInDb  ? 0.025f : 0.140f));
        const float outC = std::exp (-dtSec / (targetOut > dspMeterOutDb ? 0.025f : 0.140f));
        dspMeterInDb  = inC  * dspMeterInDb  + (1.0f - inC)  * targetIn;
        dspMeterOutDb = outC * dspMeterOutDb + (1.0f - outC) * targetOut;
        if (dspMeterInDb  < -59.8f) dspMeterInDb  = -60.0f;
        if (dspMeterOutDb < -59.8f) dspMeterOutDb = -60.0f;

        const float targetGr = juce::jlimit (0.0f, 36.0f, blockMaxGr);
        const float grC      = std::exp (-dtSec / (targetGr > dspMeterGrDb ? 0.020f : 0.160f));
        dspMeterGrDb = grC * dspMeterGrDb + (1.0f - grC) * targetGr;
        if (dspMeterGrDb < 0.03f) dspMeterGrDb = 0.0f;

        smoothInputDb .store (dspMeterInDb,  std::memory_order_relaxed);
        smoothOutputDb.store (dspMeterOutDb, std::memory_order_relaxed);
        smoothGrDb    .store (dspMeterGrDb,  std::memory_order_relaxed);

        // Max Hold GR
        float prevMaxGr = maxGrHoldDb.load (std::memory_order_relaxed);
        if (targetGr > prevMaxGr) maxGrHoldDb.store (targetGr, std::memory_order_relaxed);

        audioBlockCounter.fetch_add (1u, std::memory_order_relaxed);
    }

    updateAtomicPeak (outputPeaks[0], buffer.getMagnitude (0, 0, numSamples));
    updateAtomicPeak (outputPeaks[1], (numChannels > 1) ? buffer.getMagnitude (1, 0, numSamples)
                                                        : buffer.getMagnitude (0, 0, numSamples));
}

//==============================================================================
float MeowLimiterAudioProcessor::consumeOutputPeak (int channel) noexcept
{
    return outputPeaks[juce::jlimit (0, 1, channel)].exchange (0.0f, std::memory_order_relaxed);
}

bool MeowLimiterAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* MeowLimiterAudioProcessor::createEditor() { return new MeowLimiterAudioProcessorEditor (*this); }

void MeowLimiterAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void MeowLimiterAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeowLimiterAudioProcessor();
}
