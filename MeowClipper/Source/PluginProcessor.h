/*
  ==============================================================================

    PluginProcessor.h  —  CERVEAU AUDIO DE MEOW CLIPPER (Esprit Classic Clipper+)

    Simple, direct et musical façon T-RackS Classic Clipper, enrichi des outils pro :
      - GAIN         : pousse le signal dans le clipper (0 à +18 dB)
      - SLOPE        : morphing continu 0% HARD CLIP <-> 100% SOFT CLIP (courbe C1 exacte)
      - CEILING      : plafond brickwall strict (-12 à 0 dBFS, défaut -0.3 dBFS)
      - MIX          : mix parallèle 100 % aligné en phase (dans le bloc oversamplé)
      - OUTPUT       : trim de sortie final (-18 à +6 dB)
      - OVERSAMPLING : OFF / 2x / 4x / 8x (défaut 4x + PDC automatique)
      - 1:1 MONITOR  : compense -GAIN pour juger la transparence à volume égal
      - DELTA        : écoute uniquement les crêtes coupées par le clipper
      - BYPASS       : fondu 15 ms sans clic

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>

//==============================================================================
namespace ClipperParamIDs
{
    inline const juce::String clipIn           = "clipIn";
    inline const juce::String clipGain         = "clipGain";
    inline const juce::String clipSlope        = "clipSlope";
    inline const juce::String clipCeiling      = "clipCeiling";
    inline const juce::String clipMix          = "clipMix";
    inline const juce::String clipOutput       = "clipOutput";
    inline const juce::String clipOversampling = "clipOversampling";
    inline const juce::String clipUnityGain    = "clipUnityGain";
    inline const juce::String clipDelta        = "clipDelta";

    inline const juce::StringArray osChoices { "OFF", "2x", "4x", "8x" };
}

//==============================================================================
class MeowClipperAudioProcessor  : public juce::AudioProcessor,
                                   private juce::AsyncUpdater
{
public:
    MeowClipperAudioProcessor();
    ~MeowClipperAudioProcessor() override;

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

    // Courbe de transfert continue Hard (0.0) <-> Soft (1.0), partagée DSP + UI
    static float shapeSample (float x, float ceilingLin, float slope01) noexcept;

    // Télémétrie temps réel vers l'interface (atomique sans verrou)
    float consumeOutputPeak (int channel) noexcept;
    float getSmoothedInDb()    const noexcept { return smoothInDb.load (std::memory_order_relaxed); }
    float getSmoothedOutDb()   const noexcept { return smoothOutDb.load (std::memory_order_relaxed); }
    float getSmoothedClipDb()  const noexcept { return smoothClipDb.load (std::memory_order_relaxed); }
    float getMaxInHoldDb()     const noexcept { return maxInHoldDb.load (std::memory_order_relaxed); }
    float getMaxOutHoldDb()    const noexcept { return maxOutHoldDb.load (std::memory_order_relaxed); }
    float getMaxClipHoldDb()   const noexcept { return maxClipHoldDb.load (std::memory_order_relaxed); }
    int   getEffectiveOsFactor() const noexcept { return effectiveOsFactor.load (std::memory_order_relaxed); }
    juce::uint32 getAudioBlockCounter() const noexcept { return audioBlockCounter.load (std::memory_order_relaxed); }

    void requestResetMeters() noexcept
    {
        resetMetersFlag.store (true, std::memory_order_relaxed);
        maxInHoldDb  .store (-60.0f, std::memory_order_relaxed);
        maxOutHoldDb .store (-60.0f, std::memory_order_relaxed);
        maxClipHoldDb.store (0.0f,   std::memory_order_relaxed);
    }

private:
    void handleAsyncUpdate() override;
    void updateTotalLatency();
    void resetClipperStates (double effSr);
    void resetMetersInternal();

    void processClipperCore (float* ch0, float* ch1, int numSamples,
                             bool clipActive,
                             float& blockMaxIn, float& blockMaxOutClip, float& blockMaxClipDb) noexcept;

    // Oversampling 2x / 4x / 8x pré-alloué (zéro allocation en processBlock)
    juce::dsp::Oversampling<float> os2x { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    juce::dsp::Oversampling<float> os4x { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    juce::dsp::Oversampling<float> os8x { 2, 3, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    int lastOsMode        = 2; // 4x par défaut
    int preparedBlockSize = 1024;

    // Lisseurs anti-clic
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gainLinSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> slopeSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ceilingLinSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> mixSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> bypassMixSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> deltaMixSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputLinSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> unityCompSmooth;

    // Balistique VU DSP continue
    float dspMeterInDb   = -60.0f;
    float dspMeterOutDb  = -60.0f;
    float dspMeterClipDb = 0.0f;

    std::atomic<double> currentSampleRate  { 44100.0 };
    std::atomic<bool>   latencyNeedsUpdate { false };
    std::atomic<bool>   resetMetersFlag    { false };
    std::atomic<int>    effectiveOsFactor  { 4 };

    std::atomic<float>  outputPeaks[2];
    std::atomic<float>  smoothInDb         { -60.0f };
    std::atomic<float>  smoothOutDb        { -60.0f };
    std::atomic<float>  smoothClipDb       { 0.0f };
    std::atomic<float>  maxInHoldDb        { -60.0f };
    std::atomic<float>  maxOutHoldDb       { -60.0f };
    std::atomic<float>  maxClipHoldDb      { 0.0f };
    std::atomic<juce::uint32> audioBlockCounter { 0u };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowClipperAudioProcessor)
};
