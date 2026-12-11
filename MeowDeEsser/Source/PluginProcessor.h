/*
  ==============================================================================

    PluginProcessor.h  —  CERVEAU AUDIO DE MEOW DE-ESSER (Esprit Waves DeEsser)

    Simple, direct, chirurgical et 100 % zéro-allocation dans processBlock :
      - THRESHOLD   : seuil sur l'énergie sidechain (-60 à 0 dB)
      - FREQ        : fréquence cible des sifflantes (2 à 16 kHz, log)
      - RANGE       : atténuation maximale de sécurité (0 à 24 dB)
      - WIDTH (Q)   : largeur de bande en mode Band-Pass (0.5 à 6.0 Q, grisé en High-Pass)
      - FILTER      : High-Pass (Shelf/LR4) ou Band-Pass (Bell dynamique)
      - MODE        : SPLIT-BAND (ne réduit que les aigus, reconstruction plate 0.000 dB)
                      ou WIDEBAND (réduit tout le spectre)
      - AUDITION    : écoute solo sans clic de la bande Sidechain détectée
      - LOOKAHEAD   : anticipation 2 ms ON/OFF (0 latence quand OFF, PDC auto)
      - OUTPUT      : trim final (-12 à +12 dB)
      - BYPASS      : fondu 15 ms sans clic

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>

//==============================================================================
namespace DeEsserParamIDs
{
    inline const juce::String dsIn          = "dsIn";
    inline const juce::String dsThresh      = "dsThresh";
    inline const juce::String dsRange       = "dsRange";
    inline const juce::String dsFreq        = "dsFreq";
    inline const juce::String dsFilterType  = "dsFilterType";
    inline const juce::String dsWidth       = "dsWidth";
    inline const juce::String dsSplitBand   = "dsSplitBand";
    inline const juce::String dsLookahead   = "dsLookahead";
    inline const juce::String dsAudition    = "dsAudition";
    inline const juce::String dsOutput      = "dsOutput";

    inline const juce::StringArray filterTypeChoices { "High-Pass", "Band-Pass" };

    enum FilterTypeIndex
    {
        FilterHighPass = 0,
        FilterBandPass = 1
    };

    // Passe-bande RBJ à gain crête constant 0 dB (|H(w0)| == 1.0000), zéro allocation
    inline std::array<float, 6> makeConstantPeakBandPassCoeffs (double sr, float freqHz, float q) noexcept
    {
        const double safeSr   = juce::jmax (8000.0, sr);
        const double safeFreq = juce::jlimit (200.0, safeSr * 0.45, (double) freqHz);
        const double safeQ    = (double) juce::jlimit (0.5f, 6.0f, q);
        const double w0       = juce::MathConstants<double>::twoPi * safeFreq / safeSr;
        const double cosW0    = std::cos (w0);
        const double sinW0    = std::sin (w0);
        const double alpha    = sinW0 / (2.0 * safeQ);
        const double invA0    = 1.0 / (1.0 + alpha);

        const float b0 = (float) (alpha * invA0);
        const float b2 = (float) (-alpha * invA0);
        const float a1 = (float) (-2.0 * cosW0 * invA0);
        const float a2 = (float) ((1.0 - alpha) * invA0);
        return { b0, 0.0f, b2, 1.0f, a1, a2 };
    }
}

//==============================================================================
class MeowDeEsserAudioProcessor  : public juce::AudioProcessor,
                                   private juce::AsyncUpdater
{
public:
    MeowDeEsserAudioProcessor();
    ~MeowDeEsserAudioProcessor() override;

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

    // Télémétrie temps réel vers l'interface (sans verrou)
    float  consumeOutputPeak (int channel) noexcept;
    int    pullMonitorSamples (float* destMono, int maxSamples) noexcept;
    double getCurrentSampleRate() const noexcept { return currentSampleRate.load (std::memory_order_relaxed); }

    float getSmoothedGrDb()        const noexcept { return smoothGrDb.load (std::memory_order_relaxed); }
    float getMaxGrDb()             const noexcept { return maxGrHoldDb.load (std::memory_order_relaxed); }
    float getSmoothedSidechainDb() const noexcept { return smoothSidechainDb.load (std::memory_order_relaxed); }
    juce::uint32 getAudioBlockCounter() const noexcept { return audioBlockCounter.load (std::memory_order_relaxed); }

    void requestResetMaxGr() noexcept
    {
        resetMaxGrFlag.store (true, std::memory_order_relaxed);
        maxGrHoldDb.store (0.0f, std::memory_order_relaxed);
    }

private:
    void handleAsyncUpdate() override;
    void updateTotalLatency();
    void resetAllDspStates (double sr);
    void updateSidechainAndCrossoverCoeffs (double sr, float freqHz, float widthQ, int filterType, bool force) noexcept;

    // Filtres Sidechain (2 étages) + Crossover LR4 (24 dB/oct plat) + Peak dynamique (Band-Pass)
    juce::dsp::IIR::Filter<float> scFilter[2][2];
    juce::dsp::IIR::Filter<float> lr4Low[2][2];
    juce::dsp::IIR::Filter<float> lr4High[2][2];
    juce::dsp::IIR::Filter<float> dynBell[2];

    // Tampon circulaire pré-alloué pour Lookahead 2.0 ms + deque monotone max O(1)
    static constexpr int delayBufSize = 2048;
    static constexpr int delayBufMask = delayBufSize - 1;
    std::array<float, delayBufSize> audioDelayBuf[2] {};
    std::array<float, delayBufSize> scDelayBuf[2]    {};
    std::array<juce::uint64, delayBufSize> maxDequeIdx {};
    std::array<float,        delayBufSize> maxDequeVal {};
    int dqHead = 0, dqTail = 0;
    int delayWritePos = 0;
    juce::uint64 sampleCounter = 0;

    // Enveloppe de réduction de gain stéréo-liée (image stéréo 100 % centrée)
    float grEnvDb      = 0.0f;
    float lastBellGrDb = -1.0f;

    // Lisseurs anti-clic
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> wetMixSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> auditionMixSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> outputGainSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> freqSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> widthSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeMuteRamp;

    // Cache pour recalcul des filtres uniquement si nécessaire
    float lastCoeffFreq   = -1.0f;
    float lastCoeffQ      = -1.0f;
    int   lastFilterType  = -1;
    bool  lastSplitBand   = true;
    bool  lastLookaheadOn = true;

    // FIFO lock-free pour l'analyseur FFT 4096 pts
    static constexpr int monitorFifoSize = 8192;
    juce::AbstractFifo monitorFifo { monitorFifoSize };
    std::array<float, monitorFifoSize> monitorBuffer {};

    // Balistique VU continue
    float dspMeterGrDb = 0.0f;
    float dspMeterScDb = -60.0f;

    std::atomic<double> currentSampleRate  { 44100.0 };
    std::atomic<bool>   latencyNeedsUpdate { false };
    std::atomic<bool>   resetMaxGrFlag     { false };

    std::atomic<float>  outputPeaks[2];
    std::atomic<float>  smoothGrDb         { 0.0f };
    std::atomic<float>  maxGrHoldDb        { 0.0f };
    std::atomic<float>  smoothSidechainDb  { -60.0f };
    std::atomic<juce::uint32> audioBlockCounter { 0u };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowDeEsserAudioProcessor)
};
