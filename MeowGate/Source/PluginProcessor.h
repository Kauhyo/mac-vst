/*
  ==============================================================================

    PluginProcessor.h  —  CERVEAU AUDIO DE MEOW GATE (Simple & Efficace façon kHs Gate)

    Contrôles essentiels uniquement (zéro surcharge) :
      - THRESHOLD : niveau d'ouverture (-80 à 0 dB)
      - RANGE     : atténuation quand fermé (0 à 80 dB / -inf dB silence total)
      - TOLERANCE : hystérésis anti-cliquetis (0 à 12 dB sous le seuil)
      - ATTACK    : vitesse d'ouverture (0.05 à 50 ms, log)
      - HOLD      : maintien ouvert avant fermeture (0 à 500 ms)
      - RELEASE   : vitesse de fermeture (5 à 1000 ms, log)
      - FLIP      : inverse le gate (mode Ducker / écoute de ce qui est coupé)
      - LOOKAHEAD : anticipation 2 ms (ON/OFF, PDC automatique)
      - EXT SC    : bus Sidechain stéréo externe optionnel (FL Studio / Pro Tools)
      - BYPASS    : fondu 15 ms sans clic

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>

//==============================================================================
namespace GateParamIDs
{
    inline const juce::String gateIn        = "gateIn";
    inline const juce::String gateThresh    = "gateThresh";
    inline const juce::String gateRange     = "gateRange";
    inline const juce::String gateTolerance = "gateTolerance";
    inline const juce::String gateAttack    = "gateAttack";
    inline const juce::String gateHold      = "gateHold";
    inline const juce::String gateRelease   = "gateRelease";
    inline const juce::String gateFlip      = "gateFlip";
    inline const juce::String gateLookahead = "gateLookahead";
    inline const juce::String extSidechain  = "extSidechain";

    enum LiveStateIndex
    {
        StateClosed = 0,
        StateHold   = 1,
        StateOpen   = 2
    };
}

//==============================================================================
class MeowGateAudioProcessor  : public juce::AudioProcessor,
                                private juce::AsyncUpdater
{
public:
    MeowGateAudioProcessor();
    ~MeowGateAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==========================================================================
    juce::AudioProcessorValueTreeState apvts;
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Télémétrie temps réel vers l'interface (atomique sans verrou)
    float consumeOutputPeak (int channel) noexcept;
    float getSmoothedInDb()   const noexcept { return smoothInDb.load (std::memory_order_relaxed); }
    float getSmoothedOutDb()  const noexcept { return smoothOutDb.load (std::memory_order_relaxed); }
    float getSmoothedGrDb()   const noexcept { return smoothGrDb.load (std::memory_order_relaxed); }
    float getGateOpenState()  const noexcept { return gateOpenState.load (std::memory_order_relaxed); }
    int   getLiveStateIndex() const noexcept { return liveStateIndex.load (std::memory_order_relaxed); }
    bool  isExtScConnected()  const noexcept { return extScConnected.load (std::memory_order_relaxed); }
    juce::uint32 getAudioBlockCounter() const noexcept { return audioBlockCounter.load (std::memory_order_relaxed); }

private:
    void handleAsyncUpdate() override;
    void updateTotalLatency();

    enum class GateFsmState
    {
        Closed = 0,
        Open   = 1,
        Hold   = 2
    };

    // Tampon circulaire pré-alloué pour Lookahead 2.0 ms (zéro allocation en processBlock)
    static constexpr int delayBufSize = 2048;
    static constexpr int delayBufMask = delayBufSize - 1;
    std::array<float, delayBufSize> audioDelayBuf[2] {};
    int  delayWritePos   = 0;
    bool lastLookaheadOn = false;

    // Machine à états (Closed / Open / Hold) + enveloppes DSP
    GateFsmState fsmState    = GateFsmState::Closed;
    int          holdCounter = 0;
    float        detEnvLin   = 0.0f;
    float        envGainLin  = 0.0f;

    // Lisseur anti-clic pour le Bypass (15 ms)
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gateWetMix;

    // Balistique VU DSP continue
    float dspMeterInDb  = -80.0f;
    float dspMeterOutDb = -80.0f;
    float dspMeterGrDb  = 0.0f;

    std::atomic<double> currentSampleRate  { 44100.0 };
    std::atomic<bool>   latencyNeedsUpdate { false };
    std::atomic<bool>   extScConnected     { false };

    std::atomic<float>  outputPeaks[2];
    std::atomic<float>  smoothInDb         { -80.0f };
    std::atomic<float>  smoothOutDb        { -80.0f };
    std::atomic<float>  smoothGrDb         { 0.0f };
    std::atomic<float>  gateOpenState      { 0.0f };
    std::atomic<int>    liveStateIndex     { GateParamIDs::StateClosed };
    std::atomic<juce::uint32> audioBlockCounter { 0u };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowGateAudioProcessor)
};
