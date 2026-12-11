/*
  ==============================================================================

    PluginProcessor.h  —  CERVEAU AUDIO DE MEOW COMP (Compresseur dédié)

    6 caractères inspirés du FabFilter Pro-C / hardware analogique :
      0) Clean     : VCA moderne 100 % transparent
      1) Classic   : console SSL (coude 6 dB, double release + légère chaleur)
      2) Opto      : optique LA-2A (détecteur RMS doux, coude large 12 dB, queue lente)
      3) Punch     : batterie / transitoires (coude serré 1.5 dB + HPF sidechain 90 Hz)
      4) Mastering : glue ultra-propre hybride Peak/RMS
      5) Pumping   : bus EDM/House (HPF sidechain 120 Hz + retour accentué)

    Enrichissements de la version dédiée :
      - Mix parallèle (0 % – 100 %)
      - Filtre coupe-bas Sidechain réglable (20 Hz – 300 Hz + interrupteur SC HPF)
      - Output Gain (-24 à +12 dB)
      - Télémétrie temps réel (Niveau IN dB, GR dB, Pics L/R, Mini-Scope FIFO)

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

//==============================================================================
namespace CompParamIDs
{
    inline const juce::String compIn       = "compIn";
    inline const juce::String compStyle    = "compStyle";
    inline const juce::String compThresh   = "compThresh";
    inline const juce::String compRatio    = "compRatio";
    inline const juce::String compAttack   = "compAttack";
    inline const juce::String compRelease  = "compRelease";
    inline const juce::String compMakeup   = "compMakeup";
    inline const juce::String compMix      = "compMix";
    inline const juce::String scHpfOn      = "scHpfOn";
    inline const juce::String scHpfFreq    = "scHpfFreq";
    inline const juce::String lookaheadOn  = "lookaheadOn";
    inline const juce::String oversampling = "oversampling";
    inline const juce::String outputGain   = "outputGain";

    inline const juce::StringArray styleChoices { "Clean", "Classic", "Opto", "Punch", "Mastering", "Pumping" };
    inline const juce::StringArray osChoices    { "OFF", "2x", "4x" };

    enum StyleIndex
    {
        StyleClean     = 0,
        StyleClassic   = 1,
        StyleOpto      = 2,
        StylePunch     = 3,
        StyleMastering = 4,
        StylePumping   = 5
    };

    inline float getKneeDbForStyle (int styleIdx) noexcept
    {
        switch (styleIdx)
        {
            case StyleClassic:   return 6.0f;
            case StyleOpto:      return 12.0f;
            case StylePunch:     return 1.5f;
            case StyleMastering: return 10.0f;
            case StylePumping:   return 2.0f;
            case StyleClean:
            default:             return 3.0f;
        }
    }
}

//==============================================================================
class MeowCompAudioProcessor  : public juce::AudioProcessor,
                                private juce::AsyncUpdater
{
public:
    MeowCompAudioProcessor();
    ~MeowCompAudioProcessor() override;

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

    // Télémétrie temps réel vers l'écran moderne
    float consumeOutputPeak (int channel) noexcept;
    float consumeInputPeak() noexcept;
    float consumeGainReductionDb() noexcept;
    float getSmoothedInputDb() const noexcept { return smoothInputLevelDb.load (std::memory_order_relaxed); }
    float getSmoothedGrDb()    const noexcept { return smoothGrLevelDb.load (std::memory_order_relaxed); }
    juce::uint32 getAudioBlockCounter() const noexcept { return audioBlockCounter.load (std::memory_order_relaxed); }
    int   pullScopeSamples (float* dest, int maxSamples) noexcept;

private:
    void handleAsyncUpdate() override;
    void processCompressorBlock (float* ch0, float* ch1, int numSamples, float effSr,
                                 bool compActive, int style, float ratio,
                                 float attackMs, float releaseMs,
                                 bool userHpfOn, float userHpfHz,
                                 int lookaheadSamples,
                                 float& blockMaxIn, float& blockMaxGr, double& blockSumSqIn) noexcept;
    void updateTotalLatency();

    // États internes DSP du compresseur
    float compEnvelopeDb     = 0.0f;
    float compSlowEnvelopeDb = 0.0f;
    float compRmsSq          = 0.0f;
    float scHpfLpState[2]    { 0.0f, 0.0f };
    float dspMeterInDb       = -60.0f;
    float dspMeterGrDb       = 0.0f;

    // Ligne à retard circulaire pré-allouée pour Lookahead 5 ms (zéro allocation en processBlock !)
    static constexpr int lookaheadBufMask = 8191; // 8192 samples (> 10 ms même à 192 kHz x 4x)
    std::array<float, lookaheadBufMask + 1> lookaheadBuf[2] {};
    int  lookaheadWritePos  = 0;
    bool lastLookaheadOn    = false;
    int  lastOsMode         = 0;
    int  preparedBlockSize  = 1024;

    // Oversamplers pré-alloués (2x et 4x, filtres IIR polyphases anti-aliasing HQ)
    juce::dsp::Oversampling<float> os2x { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    juce::dsp::Oversampling<float> os4x { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> compWetMix;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> threshSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> makeupLinSmooth;
    juce::dsp::Gain<float> outputGainProcessor;
    std::atomic<bool> latencyNeedsUpdate { false };

    // Mini-scope FIFO sans verrou
    static constexpr int scopeFifoSize = 4096;
    juce::AbstractFifo scopeFifo { scopeFifoSize };
    std::array<float, scopeFifoSize> scopeBuffer {};

    std::atomic<double> currentSampleRate { 44100.0 };
    std::atomic<float>  outputPeaks[2];
    std::atomic<float>  inputPeakLevel     { 0.0f };
    std::atomic<float>  gainReductionDb    { 0.0f };
    std::atomic<float>  smoothInputLevelDb { -60.0f };
    std::atomic<float>  smoothGrLevelDb    { 0.0f };
    std::atomic<juce::uint32> audioBlockCounter { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowCompAudioProcessor)
};
