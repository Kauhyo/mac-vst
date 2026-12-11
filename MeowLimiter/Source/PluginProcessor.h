/*
  ==============================================================================

    PluginProcessor.h  —  CERVEAU AUDIO DE MEOW LIMITER (True Peak Brickwall)

    Limiteur de mastering True Peak haute précision (inspiré FabFilter Pro-L 2) :
      - 4 styles de limitation :
          0) Transparent : brickwall mastering ultra-propre sans coloration
          1) Punchy      : laisse passer le punch des transitoires + micro-clipping doux
          2) Dynamic     : limiteur hybride 2 étages (RMS doux + brickwall crêtes)
          3) Modern Loud : densité maximale (EDM / Rap / Club) + retour rapide propre
      - Oversampling True Peak : OFF / 2x / 4x / 8x (4x par défaut + PDC auto)
      - Lookahead réglable (0.1 - 5.0 ms) sur tampon fixe 5 ms (zéro coupure PDC au réglage !)
      - Attack / Release logarithmiques + Auto-Release programme-dépendant
      - Stereo Link (0% Dual-Mono <-> 100% Stéréo lié)
      - 1:1 Monitor (écoute à volume égal avant/après pour juger la transparence)
      - Dither TPDF avec léger noise-shaping (OFF / 16-bit / 24-bit)
      - Compteur LUFS ITU-R BS.1770-4 (Momentary / Short-Term / Integrated) + True Peak dBTP

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <cmath>

//==============================================================================
namespace LimiterParamIDs
{
    inline const juce::String limIn           = "limIn";
    inline const juce::String limStyle        = "limStyle";
    inline const juce::String limGain         = "limGain";
    inline const juce::String limCeiling      = "limCeiling";
    inline const juce::String limLookaheadOn  = "limLookaheadOn";
    inline const juce::String limLookahead    = "limLookahead";
    inline const juce::String limAttack       = "limAttack";
    inline const juce::String limRelease      = "limRelease";
    inline const juce::String limAutoRel      = "limAutoRel";
    inline const juce::String limStereoLink   = "limStereoLink";
    inline const juce::String limTruePeak     = "limTruePeak";
    inline const juce::String limUnityGain    = "limUnityGain";
    inline const juce::String limOversampling = "limOversampling";
    inline const juce::String limDither       = "limDither";

    inline const juce::StringArray styleChoices  { "Transparent", "Punchy", "Dynamic", "Modern Loud" };
    inline const juce::StringArray osChoices     { "OFF", "2x", "4x", "8x" };
    inline const juce::StringArray ditherChoices { "OFF", "16-bit", "24-bit" };

    enum StyleIndex
    {
        StyleTransparent = 0,
        StylePunchy      = 1,
        StyleDynamic     = 2,
        StyleModernLoud  = 3
    };
}

//==============================================================================
class MeowLimiterAudioProcessor  : public juce::AudioProcessor,
                                   private juce::AsyncUpdater
{
public:
    MeowLimiterAudioProcessor();
    ~MeowLimiterAudioProcessor() override;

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
    float getSmoothedInputDb()  const noexcept { return smoothInputDb.load (std::memory_order_relaxed); }
    float getSmoothedOutputDb() const noexcept { return smoothOutputDb.load (std::memory_order_relaxed); }
    float getSmoothedGrDb()     const noexcept { return smoothGrDb.load (std::memory_order_relaxed); }
    float getMaxGrDb()          const noexcept { return maxGrHoldDb.load (std::memory_order_relaxed); }
    float getTruePeakDb()       const noexcept { return truePeakDb.load (std::memory_order_relaxed); }
    float getMaxTruePeakDb()    const noexcept { return maxTruePeakHoldDb.load (std::memory_order_relaxed); }
    float getMomentaryLufs()    const noexcept { return momentaryLufs.load (std::memory_order_relaxed); }
    float getShortTermLufs()    const noexcept { return shortTermLufs.load (std::memory_order_relaxed); }
    float getIntegratedLufs()   const noexcept { return integratedLufs.load (std::memory_order_relaxed); }
    int   getEffectiveOsFactor() const noexcept { return effectiveOsFactor.load (std::memory_order_relaxed); }
    juce::uint32 getAudioBlockCounter() const noexcept { return audioBlockCounter.load (std::memory_order_relaxed); }

    void requestLoudnessReset() noexcept
    {
        resetLoudnessFlag.store (true, std::memory_order_relaxed);
        momentaryLufs    .store (-70.0f, std::memory_order_relaxed);
        shortTermLufs    .store (-70.0f, std::memory_order_relaxed);
        integratedLufs   .store (-70.0f, std::memory_order_relaxed);
        truePeakDb       .store (-60.0f, std::memory_order_relaxed);
        maxTruePeakHoldDb.store (-60.0f, std::memory_order_relaxed);
        maxGrHoldDb      .store (0.0f,   std::memory_order_relaxed);
    }

private:
    // Biquad 64-bit (double) Direct Form II Transposed : zéro erreur numérique pour K-weighting BS.1770-4
    struct Biquad64
    {
        double b0 = 1.0, b1 = 0.0, b2 = 0.0;
        double a1 = 0.0, a2 = 0.0;
        double z1 = 0.0, z2 = 0.0;

        void reset() noexcept { z1 = 0.0; z2 = 0.0; }

        void setCoeffs (double nb0, double nb1, double nb2, double na1, double na2) noexcept
        {
            b0 = nb0; b1 = nb1; b2 = nb2; a1 = na1; a2 = na2;
        }

        inline double process (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
    };

    // Détecteur True Peak 4x ITU-R BS.1770-4 Annexe 2 (FIR polyphase 48 taps exact, zéro allocation)
    struct TruePeakMeter4x
    {
        static constexpr int tapsPerPhase = 12;
        float hist[2][tapsPerPhase] {};
        int   writePos = 0;

        void reset() noexcept
        {
            for (int ch = 0; ch < 2; ++ch)
                for (int i = 0; i < tapsPerPhase; ++i)
                    hist[ch][i] = 0.0f;
            writePos = 0;
        }

        // Mesure le vrai pic inter-échantillon (dBTP) sur un bloc de sortie final (Mono ou Stéréo)
        float processBlock (const float* ch0, const float* ch1, int numSamples) noexcept
        {
            // Table officielle ITU-R BS.1770-4 Annexe 2 (4 phases × 12 taps, linéaire en phase)
            static constexpr float kCoeffs[4][tapsPerPhase] = {
                {  0.0017089843750f,  0.0109863281250f, -0.0196533203125f,  0.0332031250000f,
                  -0.0594482421875f,  0.1373291015625f,  0.9721679687500f, -0.1022949218750f,
                   0.0476074218750f, -0.0266113281250f,  0.0148925781250f, -0.0083007812500f },
                { -0.0291748046875f,  0.0292968750000f, -0.0517578125000f,  0.0891113281250f,
                  -0.1665039062500f,  0.4650878906250f,  0.7797851562500f, -0.2003173828125f,
                   0.1015625000000f, -0.0582275390625f,  0.0330810546875f, -0.0189208984375f },
                { -0.0189208984375f,  0.0330810546875f, -0.0582275390625f,  0.1015625000000f,
                  -0.2003173828125f,  0.7797851562500f,  0.4650878906250f, -0.1665039062500f,
                   0.0891113281250f, -0.0517578125000f,  0.0292968750000f, -0.0291748046875f },
                { -0.0083007812500f,  0.0148925781250f, -0.0266113281250f,  0.0476074218750f,
                  -0.1022949218750f,  0.9721679687500f,  0.1373291015625f, -0.0594482421875f,
                   0.0332031250000f, -0.0196533203125f,  0.0109863281250f,  0.0017089843750f }
            };

            const int numCh = (ch1 != nullptr) ? 2 : 1;
            const float* ptrs[2] { ch0, ch1 };
            float maxPeak = 0.0f;

            for (int i = 0; i < numSamples; ++i)
            {
                for (int ch = 0; ch < numCh; ++ch)
                {
                    const float x = ptrs[ch][i];
                    hist[ch][writePos] = x;

                    const float ax = std::abs (x);
                    if (ax > maxPeak) maxPeak = ax;

                    // Évalue les 4 phases polyphase (x[n], x[n-1], ..., x[n-11])
                    for (int p = 0; p < 4; ++p)
                    {
                        float acc = 0.0f;
                        int idx = writePos;
                        for (int k = 0; k < tapsPerPhase; ++k)
                        {
                            acc += kCoeffs[p][k] * hist[ch][idx];
                            if (--idx < 0) idx = tapsPerPhase - 1;
                        }
                        const float ap = std::abs (acc);
                        if (ap > maxPeak) maxPeak = ap;
                    }
                }

                if (++writePos >= tapsPerPhase) writePos = 0;
            }

            return maxPeak;
        }
    };

    void handleAsyncUpdate() override;
    void updateTotalLatency();
    void resetLimiterStates (double effSr);
    void resetLoudnessInternal();
    void updateKWeightingCoeffs (double sr);

    void processLimiterCore (float* ch0, float* ch1, int numSamples, float effSr,
                             bool limActive, int style, bool lookaheadOn, float lookaheadMs,
                             float attackMs, float releaseMs, bool autoRel,
                             float stereoLink, bool truePeakOn,
                             float& blockMaxIn, float& blockMaxOut,
                             float& blockMaxGr,
                             double& blockSumSqIn, double& blockSumSqOut) noexcept;

    void processDitherAndMeters (juce::AudioBuffer<float>& buffer, int numChannels, int numSamples,
                                 double sr, int ditherMode, float ceilingLin, bool limActive) noexcept;

    // Oversampling True Peak phase linéaire FIR (2x, 4x, 8x) : zéro overshoot de phase au downsampling !
    juce::dsp::Oversampling<float> os2x { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true };
    juce::dsp::Oversampling<float> os4x { 2, 2, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true };
    juce::dsp::Oversampling<float> os8x { 2, 3, juce::dsp::Oversampling<float>::filterHalfBandFIREquiripple, true };
    int  lastEffOsMode     = 2; // 0=1x, 1=2x, 2=4x, 3=8x
    bool lastLookaheadOn   = true;
    int  preparedBlockSize = 1024;

    // Ligne à retard fixe 5 ms (pour PDC 100 % stable même quand on tourne LOOKAHEAD en direct !)
    // 8192 échantillons supporte 5 ms jusqu'à 8x @ 192 kHz (7680 éch.)
    static constexpr int delayBufSize = 8192;
    static constexpr int delayBufMask = delayBufSize - 1;
    std::array<float, delayBufSize> delayBuf[2] {};
    std::array<float, delayBufSize> peakRing[2] {};
    int delayWritePos = 0;

    // Deque monotone circulaire O(1) par canal pour le vrai pic max sur la fenêtre lookahead
    std::array<juce::uint64, delayBufSize> maxDequeIdx[2] {};
    std::array<float,        delayBufSize> maxDequeVal[2] {};
    int dqHead[2] { 0, 0 };
    int dqTail[2] { 0, 0 };
    juce::uint64 sampleCounter = 0;

    // Enveloppes DSP par canal (zéro allocation)
    float fastGrDb[2]   { 0.0f, 0.0f };
    float slowGrDb[2]   { 0.0f, 0.0f };
    float dynRmsSq[2]   { 0.0f, 0.0f };

    // Lisseurs anti-clic
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> limWetMix;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> gainLinSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> ceilingLinSmooth;
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> unityCompSmooth;

    // Filtres K-weighting ITU-R BS.1770-4 en double précision 64-bit + Détecteur True Peak 4x dédié
    Biquad64        kShelf[2];
    Biquad64        kHighPass[2];
    TruePeakMeter4x truePeakMeter;

    static constexpr int numLufsBlocks = 30; // 30 x 100 ms = 3.0 s (Short-Term)
    std::array<double, numLufsBlocks> lufsBlockEnergy {};
    int    lufsBlockIdx       = 0;
    int    lufsBlockCount     = 0;
    double lufsAccumEnergy    = 0.0;
    int    lufsAccumSamples   = 0;
    int    lufsSamplesPer100ms = 4410;

    // Histogramme haute précision BS.1770-4 sans allocation (-70 à +10 LUFS par pas de 0.05 LU, énergie exacte !)
    static constexpr int lufsHistBins = 1600;
    std::array<juce::uint32, lufsHistBins> lufsHistCount  {};
    std::array<double,       lufsHistBins> lufsHistEnergy {};
    juce::uint64 lufsHistTotalBlocks = 0;

    // Générateur TPDF Dither + léger noise-shaping 1er ordre
    juce::uint32 ditherRngState = 0x12345678u;
    float ditherErr[2] { 0.0f, 0.0f };
    inline float nextUniformRand() noexcept
    {
        // Xorshift32 ultra-rapide dans [-1, +1]
        juce::uint32 x = ditherRngState;
        x ^= x << 13;
        x ^= x >> 17;
        x ^= x << 5;
        ditherRngState = x;
        return (float) (juce::int32) x * 4.6566128730773926e-10f;
    }

    // Balistique VU DSP continue
    float dspMeterInDb  = -60.0f;
    float dspMeterOutDb = -60.0f;
    float dspMeterGrDb  = 0.0f;

    std::atomic<double> currentSampleRate  { 44100.0 };
    std::atomic<bool>   latencyNeedsUpdate { false };
    std::atomic<bool>   resetLoudnessFlag  { false };
    std::atomic<int>    effectiveOsFactor  { 4 };

    std::atomic<float>  outputPeaks[2];
    std::atomic<float>  smoothInputDb      { -60.0f };
    std::atomic<float>  smoothOutputDb     { -60.0f };
    std::atomic<float>  smoothGrDb         { 0.0f };
    std::atomic<float>  maxGrHoldDb        { 0.0f };
    std::atomic<float>  truePeakDb         { -60.0f };
    std::atomic<float>  maxTruePeakHoldDb  { -60.0f };
    std::atomic<float>  momentaryLufs      { -70.0f };
    std::atomic<float>  shortTermLufs      { -70.0f };
    std::atomic<float>  integratedLufs     { -70.0f };
    std::atomic<juce::uint32> audioBlockCounter { 0u };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowLimiterAudioProcessor)
};
