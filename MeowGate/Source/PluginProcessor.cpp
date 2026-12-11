/*
  ==============================================================================

    PluginProcessor.cpp  —  CERVEAU AUDIO DE MEOW GATE (façon kHs Gate)

    Ultra-simple, ultra-rapide, zéro allocation mémoire en processBlock.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String formatDb (float db, int)
    {
        if (std::abs (db) < 0.05f) return "0.0 dB";
        return juce::String (db, 1) + " dB";
    }

    juce::String formatRange (float db, int)
    {
        if (db >= 79.75f) return "-inf dB";
        if (db < 0.05f)   return "0.0 dB";
        return "-" + juce::String (db, 1) + " dB";
    }

    float parseRange (const juce::String& text)
    {
        auto lower = text.trim().toLowerCase();
        if (lower.contains ("inf"))
            return 80.0f;
        return std::abs (lower.retainCharacters ("-0123456789.,").replaceCharacter (',', '.').getFloatValue());
    }

    juce::String formatMs (float ms, int)
    {
        if (ms < 1.0f)  return juce::String (ms, 2) + " ms";
        if (ms < 10.0f) return juce::String (ms, 1) + " ms";
        return juce::String (juce::roundToInt (ms)) + " ms";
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
MeowGateAudioProcessor::MeowGateAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",     juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output",    juce::AudioChannelSet::stereo(), true)
                        .withInput  ("Sidechain", juce::AudioChannelSet::stereo(), false)),
      apvts (*this, nullptr, "MeowGateParams", createParameterLayout())
{
    outputPeaks[0].store (0.0f);
    outputPeaks[1].store (0.0f);
}

MeowGateAudioProcessor::~MeowGateAudioProcessor()
{
    cancelPendingUpdate();
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout MeowGateAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    auto dbAttrs    = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatDb).withValueFromStringFunction (parseFloatSimple);
    auto rangeAttrs = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatRange).withValueFromStringFunction (parseRange);
    auto msAttrs    = juce::AudioParameterFloatAttributes().withStringFromValueFunction (formatMs).withValueFromStringFunction (parseFloatSimple);

    // 1) Actif / Bypass doux 15 ms
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { GateParamIDs::gateIn, 1 }, "Gate Active", true));

    // 2) Threshold (-80 à 0 dB)
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { GateParamIDs::gateThresh, 1 }, "Threshold",
        juce::NormalisableRange<float> (-80.0f, 0.0f, 0.1f), -36.0f, dbAttrs));

    // 3) Range (0 à 80 dB -> à 80 dB = -inf dB silence complet)
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { GateParamIDs::gateRange, 1 }, "Range",
        juce::NormalisableRange<float> (0.0f, 80.0f, 0.5f), 80.0f, rangeAttrs));

    // 4) Tolerance / Hystérésis (0 à 12 dB sous le seuil pour éviter le cliquetis)
    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { GateParamIDs::gateTolerance, 1 }, "Tolerance",
        juce::NormalisableRange<float> (0.0f, 12.0f, 0.1f), 4.0f, dbAttrs));

    // 5) Attack (0.05 à 50 ms — vraie courbe logarithmique fluide)
    juce::NormalisableRange<float> attackRange (
        0.05f, 50.0f,
        [] (float s, float e, float p)
        {
            constexpr float off = 0.25f;
            return (s + off) * std::pow ((e + off) / (s + off), juce::jlimit (0.0f, 1.0f, p)) - off;
        },
        [] (float s, float e, float v)
        {
            constexpr float off = 0.25f;
            return std::log ((juce::jlimit (s, e, v) + off) / (s + off)) / std::log ((e + off) / (s + off));
        });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { GateParamIDs::gateAttack, 1 }, "Attack",
        attackRange, 0.5f, msAttrs));

    // 6) Hold (0 à 500 ms — courbe douce précise sur les valeurs courtes)
    juce::NormalisableRange<float> holdRange (
        0.0f, 500.0f,
        [] (float s, float e, float p)
        {
            constexpr float off = 10.0f;
            return (s + off) * std::pow ((e + off) / (s + off), juce::jlimit (0.0f, 1.0f, p)) - off;
        },
        [] (float s, float e, float v)
        {
            constexpr float off = 10.0f;
            return std::log ((juce::jlimit (s, e, v) + off) / (s + off)) / std::log ((e + off) / (s + off));
        });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { GateParamIDs::gateHold, 1 }, "Hold",
        holdRange, 40.0f, msAttrs));

    // 7) Release (5 à 1000 ms — vraie courbe logarithmique fluide)
    juce::NormalisableRange<float> releaseRange (
        5.0f, 1000.0f,
        [] (float s, float e, float p)
        {
            return s * std::pow (e / s, juce::jlimit (0.0f, 1.0f, p));
        },
        [] (float s, float e, float v)
        {
            return std::log (juce::jlimit (s, e, v) / s) / std::log (e / s);
        });

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { GateParamIDs::gateRelease, 1 }, "Release",
        releaseRange, 120.0f, msAttrs));

    // 8) Flip (façon kHs Gate : inverse le gate -> devient Ducker ou écoute ce qui est coupé !)
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { GateParamIDs::gateFlip, 1 }, "Flip", false));

    // 9) Lookahead ON/OFF (2.0 ms fixe pour attraper l'attaque sans rien manger)
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { GateParamIDs::gateLookahead, 1 }, "Lookahead", false));

    // 10) Sidechain externe (optionnel)
    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { GateParamIDs::extSidechain, 1 }, "External Sidechain", false));

    return layout;
}

//==============================================================================
const juce::String MeowGateAudioProcessor::getName() const { return JucePlugin_Name; }
bool MeowGateAudioProcessor::acceptsMidi() const  { return false; }
bool MeowGateAudioProcessor::producesMidi() const { return false; }
bool MeowGateAudioProcessor::isMidiEffect() const { return false; }
double MeowGateAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int MeowGateAudioProcessor::getNumPrograms() { return 1; }
int MeowGateAudioProcessor::getCurrentProgram() { return 0; }
void MeowGateAudioProcessor::setCurrentProgram (int) {}
const juce::String MeowGateAudioProcessor::getProgramName (int) { return {}; }
void MeowGateAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void MeowGateAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    const double safeSr = juce::jmax (8000.0, sampleRate);
    currentSampleRate.store (safeSr);

    const bool  active  = apvts.getRawParameterValue (GateParamIDs::gateIn)->load() > 0.5f;
    const bool  flipOn  = apvts.getRawParameterValue (GateParamIDs::gateFlip)->load() > 0.5f;
    const float rangeDb = apvts.getRawParameterValue (GateParamIDs::gateRange)->load();
    lastLookaheadOn     = apvts.getRawParameterValue (GateParamIDs::gateLookahead)->load() > 0.5f;

    gateWetMix.reset (safeSr, 0.015);
    gateWetMix.setCurrentAndTargetValue (active ? 1.0f : 0.0f);

    audioDelayBuf[0].fill (0.0f);
    audioDelayBuf[1].fill (0.0f);
    delayWritePos = 0;

    fsmState    = GateFsmState::Closed;
    holdCounter = 0;
    detEnvLin   = 0.0f;
    envGainLin  = flipOn ? 1.0f : (rangeDb >= 79.75f ? 0.0f : juce::Decibels::decibelsToGain (-rangeDb));

    dspMeterInDb  = -80.0f;
    dspMeterOutDb = -80.0f;
    dspMeterGrDb  = 0.0f;

    smoothInDb    .store (-80.0f, std::memory_order_relaxed);
    smoothOutDb   .store (-80.0f, std::memory_order_relaxed);
    smoothGrDb    .store (0.0f,   std::memory_order_relaxed);
    gateOpenState .store (flipOn ? 1.0f : 0.0f, std::memory_order_relaxed);
    liveStateIndex.store (flipOn ? GateParamIDs::StateOpen : GateParamIDs::StateClosed, std::memory_order_relaxed);
    outputPeaks[0].store (0.0f, std::memory_order_relaxed);
    outputPeaks[1].store (0.0f, std::memory_order_relaxed);

    updateTotalLatency();
}

void MeowGateAudioProcessor::updateTotalLatency()
{
    const double sr  = juce::jmax (8000.0, currentSampleRate.load());
    const bool laOn  = apvts.getRawParameterValue (GateParamIDs::gateLookahead)->load() > 0.5f;
    const int latSmp = laOn ? juce::jlimit (1, delayBufMask - 8, juce::roundToInt (0.002 * sr)) : 0; // 2.0 ms
    setLatencySamples (latSmp);
}

void MeowGateAudioProcessor::handleAsyncUpdate()
{
    if (latencyNeedsUpdate.exchange (false))
        updateTotalLatency();
}

void MeowGateAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool MeowGateAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto mainOut = layouts.getMainOutputChannelSet();
    const auto mainIn  = layouts.getMainInputChannelSet();

    if (mainOut != juce::AudioChannelSet::mono()
     && mainOut != juce::AudioChannelSet::stereo())
        return false;

    if (mainOut != mainIn)
        return false;

    if (layouts.inputBuses.size() > 1)
    {
        const auto scIn = layouts.getChannelSet (true, 1);
        if (! scIn.isDisabled()
         && scIn != juce::AudioChannelSet::mono()
         && scIn != juce::AudioChannelSet::stereo())
            return false;
    }

    return true;
}
#endif

//==============================================================================
void MeowGateAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numSamples = buffer.getNumSamples();
    if (numSamples <= 0)
        return;

    auto mainInBuf  = getBusBuffer (buffer, true,  0);
    auto mainOutBuf = getBusBuffer (buffer, false, 0);

    const int mainInCh  = mainInBuf.getNumChannels();
    const int mainOutCh = mainOutBuf.getNumChannels();
    if (mainOutCh <= 0 || mainInCh <= 0)
        return;

    for (int ch = mainInCh; ch < mainOutCh; ++ch)
        mainOutBuf.clear (ch, 0, numSamples);

    const int numChannels = juce::jmin (juce::jmin (mainInCh, mainOutCh), 2);

    // Lecture sécurisée du bus Sidechain externe optionnel
    bool scBusAvailable = false;
    const float* scExtPtr0 = nullptr;
    const float* scExtPtr1 = nullptr;

    if (getBusCount (true) > 1)
    {
        if (const auto* scBus = getBus (true, 1))
        {
            if (scBus->isEnabled())
            {
                auto scBuf = getBusBuffer (buffer, true, 1);
                if (scBuf.getNumChannels() > 0)
                {
                    scBusAvailable = true;
                    scExtPtr0 = scBuf.getReadPointer (0);
                    scExtPtr1 = (scBuf.getNumChannels() > 1) ? scBuf.getReadPointer (1) : scExtPtr0;
                }
            }
        }
    }
    extScConnected.store (scBusAvailable, std::memory_order_relaxed);

    // Lecture des paramètres APVTS
    const bool  gateActive  = apvts.getRawParameterValue (GateParamIDs::gateIn)->load() > 0.5f;
    const float threshDb    = apvts.getRawParameterValue (GateParamIDs::gateThresh)->load();
    const float rangeDb     = apvts.getRawParameterValue (GateParamIDs::gateRange)->load();
    const float tolDb       = apvts.getRawParameterValue (GateParamIDs::gateTolerance)->load();
    const float attackMs    = apvts.getRawParameterValue (GateParamIDs::gateAttack)->load();
    const float holdMs      = apvts.getRawParameterValue (GateParamIDs::gateHold)->load();
    const float releaseMs   = apvts.getRawParameterValue (GateParamIDs::gateRelease)->load();
    const bool  flipOn      = apvts.getRawParameterValue (GateParamIDs::gateFlip)->load() > 0.5f;
    const bool  lookaheadOn = apvts.getRawParameterValue (GateParamIDs::gateLookahead)->load() > 0.5f;
    const bool  extScOn     = apvts.getRawParameterValue (GateParamIDs::extSidechain)->load() > 0.5f;

    const bool   useExtSc = extScOn && scBusAvailable && (scExtPtr0 != nullptr);
    const double sr       = juce::jmax (8000.0, currentSampleRate.load());
    const float  fsr      = (float) sr;

    if (lookaheadOn != lastLookaheadOn)
    {
        lastLookaheadOn = lookaheadOn;
        audioDelayBuf[0].fill (0.0f);
        audioDelayBuf[1].fill (0.0f);
        delayWritePos = 0;
        latencyNeedsUpdate.store (true);
        triggerAsyncUpdate();
    }

    gateWetMix.setTargetValue (gateActive ? 1.0f : 0.0f);

    // Lookahead 2.0 ms (le détecteur voit le signal 2 ms avant que l'audio n'arrive !)
    const int laSmp = lookaheadOn
        ? juce::jlimit (1, delayBufMask - 8, juce::roundToInt (0.002f * fsr))
        : 0;

    // Détecteur crête réactif + anti-battement sur les graves (0.25 ms attaque / 10 ms relâchement)
    const float detAtkCoeff = std::exp (-1.0f / juce::jmax (1.0f, 0.00025f * fsr));
    const float detRelCoeff = std::exp (-1.0f / juce::jmax (1.0f, 0.010f   * fsr));

    const float atkCoeff    = std::exp (-2.302585f / juce::jmax (1.0f, attackMs  * 0.001f * fsr));
    const float relCoeff    = std::exp (-2.302585f / juce::jmax (2.0f, releaseMs * 0.001f * fsr));
    const int   holdSamples = juce::roundToInt (holdMs * 0.001f * fsr);

    const float openThresh  = threshDb;
    const float closeThresh = threshDb - tolDb;
    const bool  isInfRange  = (rangeDb >= 79.75f);
    const float minGainLin  = isInfRange ? 0.0f : MeowDsp::fastDbToGain (-rangeDb);

    const float* inPtr0  = mainInBuf.getReadPointer (0);
    const float* inPtr1  = (numChannels > 1) ? mainInBuf.getReadPointer (1) : inPtr0;
    float*       outPtr0 = mainOutBuf.getWritePointer (0);
    float*       outPtr1 = (numChannels > 1) ? mainOutBuf.getWritePointer (1) : nullptr;

    float  blockMaxOutL  = 0.0f, blockMaxOutR = 0.0f;
    float  blockMaxDet   = 0.0f;
    float  blockMaxOut   = 0.0f;
    float  blockMaxGr    = 0.0f;
    double blockSumSqDet = 0.0;
    double blockSumSqOut = 0.0;

    for (int i = 0; i < numSamples; ++i)
    {
        const float raw0 = inPtr0[i];
        const float raw1 = inPtr1[i];

        // 1) Signal de détection (en avance de 2 ms si Lookahead ON !)
        const float det0 = useExtSc ? scExtPtr0[i] : raw0;
        const float det1 = useExtSc ? scExtPtr1[i] : raw1;

        // 2) Chemin audio principal (retardé de 2 ms si Lookahead ON)
        float d0 = raw0, d1 = raw1;
        if (lookaheadOn)
        {
            audioDelayBuf[0][(size_t) delayWritePos] = raw0;
            audioDelayBuf[1][(size_t) delayWritePos] = raw1;
            const int readPos = (delayWritePos - laSmp) & delayBufMask;
            d0 = audioDelayBuf[0][(size_t) readPos];
            d1 = audioDelayBuf[1][(size_t) readPos];
            delayWritePos = (delayWritePos + 1) & delayBufMask;
        }

        // 3) Détecteur stéréo-lié
        const float instDet = juce::jmax (std::abs (det0), std::abs (det1));
        if (instDet > detEnvLin)
            detEnvLin = detAtkCoeff * detEnvLin + (1.0f - detAtkCoeff) * instDet;
        else
            detEnvLin = detRelCoeff * detEnvLin + (1.0f - detRelCoeff) * instDet;

        if (detEnvLin < 1.0e-6f) detEnvLin = 0.0f;
        const float detDb = MeowDsp::fastGainToDb (detEnvLin, -100.0f);

        if (instDet > blockMaxDet) blockMaxDet = instDet;
        blockSumSqDet += 0.5 * ((double) det0 * (double) det0 + (double) det1 * (double) det1);

        // 4) Machine à états (Closed / Open / Hold) avec Tolerance (Hystérésis)
        switch (fsmState)
        {
            case GateFsmState::Closed:
                if (detDb >= openThresh)
                    fsmState = GateFsmState::Open;
                break;

            case GateFsmState::Open:
                if (detDb < closeThresh)
                {
                    if (holdSamples > 0)
                    {
                        fsmState    = GateFsmState::Hold;
                        holdCounter = holdSamples;
                    }
                    else
                    {
                        fsmState = GateFsmState::Closed;
                    }
                }
                break;

            case GateFsmState::Hold:
                if (detDb >= openThresh)
                {
                    fsmState = GateFsmState::Open;
                }
                else if (holdCounter > 0)
                {
                    --holdCounter;
                }
                else
                {
                    fsmState = GateFsmState::Closed;
                }
                break;
        }

        // 5) Gain cible : normal ou FLIP (façon kHs Gate)
        const bool triggered = (fsmState == GateFsmState::Open || fsmState == GateFsmState::Hold);
        const float targetGain = flipOn
            ? (triggered ? minGainLin : 1.0f)   // FLIP ON  : baisse quand le signal dépasse le seuil
            : (triggered ? 1.0f : minGainLin);  // FLIP OFF : ouvre quand le signal dépasse le seuil

        // Enveloppe douce sans clic : Attack vers l'état déclenché, Release vers l'état de repos
        const bool movingToTriggered = flipOn ? (targetGain < envGainLin) : (targetGain > envGainLin);
        const float c = movingToTriggered ? atkCoeff : relCoeff;
        envGainLin = c * envGainLin + (1.0f - c) * targetGain;

        if (isInfRange && targetGain <= 0.0f && envGainLin < 1.0e-5f)
            envGainLin = 0.0f;
        envGainLin = juce::jlimit (0.0f, 1.0f, envGainLin);

        // 6) Application du gain + Bypass doux 15 ms
        const float wetMix = gateWetMix.getNextValue();
        const float out0   = d0 + wetMix * (d0 * envGainLin - d0);
        const float out1   = d1 + wetMix * (d1 * envGainLin - d1);

        outPtr0[i] = out0;
        if (outPtr1 != nullptr)
            outPtr1[i] = out1;

        const float absOut0 = std::abs (out0);
        const float absOut1 = std::abs (out1);
        if (absOut0 > blockMaxOutL) blockMaxOutL = absOut0;
        if (absOut1 > blockMaxOutR) blockMaxOutR = absOut1;

        const float outPeak = juce::jmax (absOut0, absOut1);
        if (outPeak > blockMaxOut) blockMaxOut = outPeak;
        blockSumSqOut += 0.5 * ((double) out0 * (double) out0 + (double) out1 * (double) out1);

        if (gateActive)
        {
            const float instGrDb = (envGainLin >= 0.9998f)
                                     ? 0.0f
                                     : juce::jlimit (0.0f, 80.0f, -MeowDsp::fastGainToDb (envGainLin, -80.0f));
            if (instGrDb > blockMaxGr) blockMaxGr = instGrDb;
        }
    }

    // 7) Télémétrie VU continue vers l'interface
    const float dtSec     = (float) numSamples / fsr;
    const float rmsDet    = (float) std::sqrt (blockSumSqDet / (double) numSamples) * 1.4142135f;
    const float rmsOut    = (float) std::sqrt (blockSumSqOut / (double) numSamples) * 1.4142135f;
    const float targetIn  = juce::jlimit (-80.0f, 6.0f, MeowDsp::fastGainToDb (0.42f * rmsDet + 0.58f * blockMaxDet, -80.0f));
    const float targetOut = juce::jlimit (-80.0f, 6.0f, MeowDsp::fastGainToDb (0.42f * rmsOut + 0.58f * blockMaxOut, -80.0f));

    const float inC  = std::exp (-dtSec / (targetIn  > dspMeterInDb  ? 0.022f : 0.135f));
    const float outC = std::exp (-dtSec / (targetOut > dspMeterOutDb ? 0.022f : 0.135f));
    dspMeterInDb  = inC  * dspMeterInDb  + (1.0f - inC)  * targetIn;
    dspMeterOutDb = outC * dspMeterOutDb + (1.0f - outC) * targetOut;
    if (dspMeterInDb  < -79.7f) dspMeterInDb  = -80.0f;
    if (dspMeterOutDb < -79.7f) dspMeterOutDb = -80.0f;

    const float targetGr = gateActive ? juce::jlimit (0.0f, 80.0f, blockMaxGr) : 0.0f;
    const float grC      = std::exp (-dtSec / (targetGr > dspMeterGrDb ? 0.018f : 0.120f));
    dspMeterGrDb = grC * dspMeterGrDb + (1.0f - grC) * targetGr;
    if (dspMeterGrDb < 0.03f) dspMeterGrDb = 0.0f;

    smoothInDb .store (dspMeterInDb,  std::memory_order_relaxed);
    smoothOutDb.store (dspMeterOutDb, std::memory_order_relaxed);
    smoothGrDb .store (dspMeterGrDb,  std::memory_order_relaxed);

    // État visuel ouvert (1.0) / fermé (0.0)
    const float visOpen = ! gateActive ? 1.0f : juce::jlimit (0.0f, 1.0f, envGainLin);
    gateOpenState.store (visOpen, std::memory_order_relaxed);

    int stateIdx = GateParamIDs::StateClosed;
    if (! gateActive)
        stateIdx = GateParamIDs::StateOpen;
    else if (flipOn)
        stateIdx = (fsmState == GateFsmState::Closed) ? GateParamIDs::StateOpen
                 : (fsmState == GateFsmState::Hold    ? GateParamIDs::StateHold : GateParamIDs::StateClosed);
    else
        stateIdx = (fsmState == GateFsmState::Open) ? GateParamIDs::StateOpen
                 : (fsmState == GateFsmState::Hold  ? GateParamIDs::StateHold : GateParamIDs::StateClosed);

    liveStateIndex.store (stateIdx, std::memory_order_relaxed);
    updateAtomicPeak (outputPeaks[0], blockMaxOutL);
    updateAtomicPeak (outputPeaks[1], (numChannels > 1) ? blockMaxOutR : blockMaxOutL);
    audioBlockCounter.fetch_add (1u, std::memory_order_relaxed);
}

//==============================================================================
float MeowGateAudioProcessor::consumeOutputPeak (int channel) noexcept
{
    return outputPeaks[juce::jlimit (0, 1, channel)].exchange (0.0f, std::memory_order_relaxed);
}

bool MeowGateAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* MeowGateAudioProcessor::createEditor() { return new MeowGateAudioProcessorEditor (*this); }

void MeowGateAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void MeowGateAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeowGateAudioProcessor();
}
