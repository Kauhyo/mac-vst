/*
  ==============================================================================

    PluginProcessor.h  —  CERVEAU AUDIO DE MEOW EQ (v2 — Boutons ON/OFF par bande
                          et par filtre Cut + Low/High Cut OFF par défaut)

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>
#include <complex>
#include <vector>

//==============================================================================
// Biquad 64-bit (double) Direct Form II Transposed : stabilité absolue même en 96 dB/oct & Brickwall à 20 Hz !
struct MeowBiquadCoeffs64
{
    double b0 = 1.0, b1 = 0.0, b2 = 0.0;
    double a1 = 0.0, a2 = 0.0;

    std::complex<double> evalComplex (double freq, double sr) const noexcept
    {
        const double w = juce::MathConstants<double>::twoPi * freq / sr;
        const std::complex<double> z1 = std::polar (1.0, -w);
        const std::complex<double> z2 = z1 * z1;
        const std::complex<double> num = b0 + b1 * z1 + b2 * z2;
        const std::complex<double> den = 1.0 + a1 * z1 + a2 * z2;
        return num / den;
    }
};

struct MeowBiquad64
{
    MeowBiquadCoeffs64 c;
    double z1 = 0.0, z2 = 0.0;

    void reset() noexcept { z1 = 0.0; z2 = 0.0; }
    void setCoeffs (const MeowBiquadCoeffs64& nc) noexcept { c = nc; }

    inline double processSample (double x) noexcept
    {
        const double y = c.b0 * x + z1;
        z1 = c.b1 * x - c.a1 * y + z2;
        z2 = c.b2 * x - c.a2 * y;
        return y;
    }
};

//==============================================================================
namespace EqParamIDs
{
    inline const juce::String lowCutOn     = "lowCutOn";
    inline const juce::String lowCutFreq   = "lowCutFreq";
    inline const juce::String lowCutQ      = "lowCutQ";
    inline const juce::String lowCutSlope  = "lowCutSlope";
    inline const juce::String highCutOn    = "highCutOn";
    inline const juce::String highCutFreq  = "highCutFreq";
    inline const juce::String highCutQ     = "highCutQ";
    inline const juce::String highCutSlope = "highCutSlope";
    inline const juce::String eqIn         = "eqIn";
    inline const juce::String zeroLatency  = "zeroLatency";
    inline const juce::String oversampling = "oversampling";
    inline const juce::String outputGain   = "outputGain";

    // Pentes complètes façon FabFilter Pro-Q 4 (6 dB/oct jusqu'à 96 dB/oct + Brickwall !)
    inline const juce::StringArray slopeChoices     { "6 dB", "12 dB", "18 dB", "24 dB", "30 dB", "36 dB", "48 dB", "72 dB", "96 dB", "Brickwall" };
    inline const juce::StringArray slopeShortLabels { "6",    "12",    "18",    "24",    "30",    "36",    "48",    "72",    "96",    "BW" };
    inline const juce::StringArray bandTypeChoices  { "Bell", "Low Shelf", "High Shelf", "Low Cut", "High Cut", "Notch" };
    inline const juce::StringArray osChoices        { "OFF", "2x" };

    static constexpr int maxCutStages = 12; // Jusqu'à ordre 24 (12 biquads = 144 dB/oct Brickwall !)

    // En 6 dB/oct (1er ordre) et Brickwall, la résonance Q n'est pas réglable (exactement comme Pro-Q 4)
    inline bool slopeUsesQ (int slopeIdx) noexcept
    {
        return slopeIdx >= 1 && slopeIdx <= 8;
    }

    // Design exact 64-bit façon FabFilter Pro-Q 4 (zéro allocation) :
    //  - Ordres exacts : 1 (6), 2 (12), 3 (18), 4 (24), 5 (30), 6 (36), 8 (48), 12 (72), 16 (96), 24 (Brickwall)
    //  - À Q = 0.707 (0.71), réponse Butterworth 100 % plate (-3.01 dB pile à fc)
    //  - En montant Q > 0.71, bosse résonante musicale sur le coude ; en baissant Q < 0.71, coude adouci !
    inline int designProQCutStages (bool isHighPass, float freq, double sr, int slopeIdx, float userQ,
                                    std::array<MeowBiquadCoeffs64, maxCutStages>& outStages) noexcept
    {
        static constexpr int orders[10] { 1, 2, 3, 4, 5, 6, 8, 12, 16, 24 };
        const int    clampedIdx = juce::jlimit (0, 9, slopeIdx);
        const int    order      = orders[clampedIdx];
        const double safeFreq   = juce::jlimit (10.0, sr * 0.45, (double) freq);
        const double clampedQ   = juce::jlimit (0.30, 10.0, (double) userQ);

        int stageIdx = 0;

        // 1) Si ordre impair (6, 18 ou 30 dB/oct), 1er étage = vrai filtre 1er ordre bilinéaire exact
        if ((order & 1) != 0)
        {
            const double n     = std::tan (juce::MathConstants<double>::pi * safeFreq / sr);
            const double invA0 = 1.0 / (n + 1.0);
            const double a1    = (n - 1.0) * invA0;
            if (isHighPass)
                outStages[(size_t) stageIdx++] = { invA0, -invA0, 0.0, a1, 0.0 };
            else
                outStages[(size_t) stageIdx++] = { n * invA0, n * invA0, 0.0, a1, 0.0 };
        }

        // 2) Étages biquads Butterworth 2ème ordre (avec modulation Q façon Pro-Q 4 sur l'étage de coude)
        const int    numBiquads = order / 2;
        const double w0         = juce::MathConstants<double>::twoPi * safeFreq / sr;
        const double cosW0      = std::cos (w0);
        const double sinW0      = std::sin (w0);
        const bool   applyUserQ = slopeUsesQ (clampedIdx);
        const double qScale     = clampedQ / 0.7071067811865475;

        for (int k = 0; k < numBiquads; ++k)
        {
            // Angle exact des pôles Butterworth (ordre croissant : k = numBiquads - 1 a le Q le plus élevé)
            const double theta = ((order & 1) == 0)
                ? (juce::MathConstants<double>::pi * (double) (2 * k + 1) / (double) (2 * order))
                : (juce::MathConstants<double>::pi * (double) (k + 1)     / (double) order);
            double qStage = 1.0 / (2.0 * std::cos (theta));

            if (applyUserQ && k == numBiquads - 1)
            {
                if (order == 2)
                    qStage = clampedQ;
                else
                    qStage = juce::jlimit (0.30, 22.0, qStage * qScale);
            }

            const double alpha = sinW0 / (2.0 * qStage);
            const double invA0 = 1.0 / (1.0 + alpha);
            const double a1    = -2.0 * cosW0 * invA0;
            const double a2    = (1.0 - alpha) * invA0;

            if (isHighPass)
            {
                const double b0 = (1.0 + cosW0) * 0.5 * invA0;
                outStages[(size_t) stageIdx++] = { b0, -(1.0 + cosW0) * invA0, b0, a1, a2 };
            }
            else
            {
                const double b0 = (1.0 - cosW0) * 0.5 * invA0;
                outStages[(size_t) stageIdx++] = { b0,  (1.0 - cosW0) * invA0, b0, a1, a2 };
            }
        }

        return stageIdx;
    }

    enum BandTypeIndex
    {
        TypeBell      = 0,
        TypeLowShelf  = 1,
        TypeHighShelf = 2,
        TypeLowCut    = 3,
        TypeHighCut   = 4,
        TypeNotch     = 5
    };

    inline bool bandTypeUsesGain (int typeIdx) noexcept
    {
        return typeIdx == TypeBell || typeIdx == TypeLowShelf || typeIdx == TypeHighShelf;
    }

    constexpr int numEqBands = 5;

    struct BandSpec
    {
        const char* onId;
        const char* freqId;
        const char* gainId;
        const char* qId;
        const char* typeId;
        const char* shortName;
        const char* name;
        float defaultFreq;
        float defaultQ;
        int   defaultType;
        juce::uint32 accentColour;
    };

    inline constexpr std::array<BandSpec, numEqBands> bands {{
        { "band0On", "band0Freq", "band0Gain", "band0Q", "band0Type", "B1", "BAND 1",    80.0f, 0.71f, TypeLowShelf,  0xffe82838 },
        { "band1On", "band1Freq", "band1Gain", "band1Q", "band1Type", "B2", "BAND 2",   300.0f, 1.00f, TypeBell,      0xfff25c3a },
        { "band2On", "band2Freq", "band2Gain", "band2Q", "band2Type", "B3", "BAND 3",  1000.0f, 1.00f, TypeBell,      0xfff59a2e },
        { "band3On", "band3Freq", "band3Gain", "band3Q", "band3Type", "B4", "BAND 4",  3500.0f, 1.00f, TypeBell,      0xffeac25c },
        { "band4On", "band4Freq", "band4Gain", "band4Q", "band4Type", "B5", "BAND 5", 10000.0f, 0.71f, TypeHighShelf, 0xffe8d6cc }
    }};

    inline std::array<float, 6> makeBandArrayCoeffs (int typeIdx, double sr, float freq, float q, float gainLin)
    {
        switch (typeIdx)
        {
            case TypeLowShelf:  return juce::dsp::IIR::ArrayCoefficients<float>::makeLowShelf  (sr, freq, q, gainLin);
            case TypeHighShelf: return juce::dsp::IIR::ArrayCoefficients<float>::makeHighShelf (sr, freq, q, gainLin);
            case TypeLowCut:    return juce::dsp::IIR::ArrayCoefficients<float>::makeHighPass  (sr, freq, q);
            case TypeHighCut:   return juce::dsp::IIR::ArrayCoefficients<float>::makeLowPass   (sr, freq, q);
            case TypeNotch:     return juce::dsp::IIR::ArrayCoefficients<float>::makeNotch     (sr, freq, q);
            case TypeBell:
            default:            return juce::dsp::IIR::ArrayCoefficients<float>::makePeakFilter(sr, freq, q, gainLin);
        }
    }

    // Filtre d'écoute Solo façon FabFilter Pro-Q (gain crête constant 0 dB, zéro allocation)
    inline std::array<float, 6> makeSoloArrayCoeffs (int typeIdx, double sr, float freq, float q) noexcept
    {
        const double safeFreq = juce::jlimit (20.0, sr * 0.45, (double) freq);
        if (typeIdx == TypeLowShelf || typeIdx == TypeLowCut)
            return juce::dsp::IIR::ArrayCoefficients<float>::makeLowPass (sr, (float) safeFreq, 0.70710678f);
        if (typeIdx == TypeHighShelf || typeIdx == TypeHighCut)
            return juce::dsp::IIR::ArrayCoefficients<float>::makeHighPass (sr, (float) safeFreq, 0.70710678f);

        // Passe-bande RBJ à gain crête constant 0 dB (|H(w0)| == 1.0)
        const double w0    = juce::MathConstants<double>::twoPi * safeFreq / sr;
        const double cosW0 = std::cos (w0);
        const double sinW0 = std::sin (w0);
        const double soloQ = (double) juce::jlimit (0.65f, 12.0f, q);
        const double alpha = sinW0 / (2.0 * soloQ);
        const double invA0 = 1.0 / (1.0 + alpha);

        const float b0 = (float) (alpha * invA0);
        const float b2 = (float) (-alpha * invA0);
        const float a1 = (float) (-2.0 * cosW0 * invA0);
        const float a2 = (float) ((1.0 - alpha) * invA0);
        return { b0, 0.0f, b2, 1.0f, a1, a2 };
    }

    inline juce::dsp::IIR::Coefficients<float>::Ptr makeBandPtrCoeffs (int typeIdx, double sr, float freq, float q, float gainLin)
    {
        switch (typeIdx)
        {
            case TypeLowShelf:  return juce::dsp::IIR::Coefficients<float>::makeLowShelf  (sr, freq, q, gainLin);
            case TypeHighShelf: return juce::dsp::IIR::Coefficients<float>::makeHighShelf (sr, freq, q, gainLin);
            case TypeLowCut:    return juce::dsp::IIR::Coefficients<float>::makeHighPass  (sr, freq, q);
            case TypeHighCut:   return juce::dsp::IIR::Coefficients<float>::makeLowPass   (sr, freq, q);
            case TypeNotch:     return juce::dsp::IIR::Coefficients<float>::makeNotch     (sr, freq, q);
            case TypeBell:
            default:            return juce::dsp::IIR::Coefficients<float>::makePeakFilter(sr, freq, q, gainLin);
        }
    }
}

//==============================================================================
class MeowEqAudioProcessor  : public juce::AudioProcessor,
                              private juce::AsyncUpdater
{
public:
    MeowEqAudioProcessor();
    ~MeowEqAudioProcessor() override;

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

    float  consumePeakLevel (int channel) noexcept;
    int    pullMonitorSamples (float* destMono, int maxSamples) noexcept;
    double getCurrentSampleRate() const noexcept { return currentSampleRate.load(); }

    // Écoute Solo temporaire (-1 = OFF, 0..4 = bandes B1..B5 post-EQ, 5 = LOW CUT pré-EQ, 6 = HIGH CUT pré-EQ)
    static constexpr int soloLowCutIdx  = EqParamIDs::numEqBands;
    static constexpr int soloHighCutIdx = EqParamIDs::numEqBands + 1;

    void setSoloBand (int bandIdx) noexcept
    {
        soloBandIndex.store (bandIdx >= 0 && bandIdx <= soloHighCutIdx ? bandIdx : -1,
                             std::memory_order_relaxed);
    }
    int getSoloBand() const noexcept { return soloBandIndex.load (std::memory_order_relaxed); }

    static constexpr int firOrder    = 12;
    static constexpr int firSize     = 1 << firOrder;
    static constexpr int firHalfSize = firSize / 2;

private:
    void updateFilters (bool forceUpdate, double filterSr);
    void processIirBlock (float* ch0, float* ch1, int numSamples) noexcept;
    void rebuildLinearPhaseFir();
    void handleAsyncUpdate() override;
    void updateTotalLatency();

    static constexpr int maxCutStages = EqParamIDs::maxCutStages;

    MeowBiquad64                  lowCut  [2][maxCutStages];
    MeowBiquad64                  highCut [2][maxCutStages];
    juce::dsp::IIR::Filter<float> eqBands [2][EqParamIDs::numEqBands];

    int lowCutActiveStages  = 1;
    int highCutActiveStages = 1;

    // Oversampling 2x anti-cramping (mode Zero Latency)
    juce::dsp::Oversampling<float> os2x { 2, 1, juce::dsp::Oversampling<float>::filterHalfBandPolyphaseIIR, true };
    bool   lastOs2xEnabled   = false;
    int    preparedBlockSize = 1024;
    double lastFilterSr      = 44100.0;

    juce::dsp::FFT firFft { firOrder };
    juce::dsp::Convolution linearPhaseConv;

    std::array<float, firHalfSize> dryDelayBuf[2] {};
    int dryDelayWritePos = 0;
    juce::AudioBuffer<float> dryWorkBuffer;
    juce::AudioBuffer<float> soloPreBuffer; // Copie pré-EQ zéro-allocation pour le Solo des Low/High Cut façon Pro-Q 4 !

    std::atomic<bool> firNeedsRebuild    { false };
    std::atomic<bool> latencyNeedsUpdate { false };
    bool lastZeroLatencyMode = true;

    // Cache paramètres (incluant ON/OFF et Q des Low/High Cut)
    bool  lastLowCutOn     = false;
    float lastLowCutFreq   = -1.0f;
    float lastLowCutQ      = -1.0f;
    int   lastLowCutSlope  = -1;
    bool  lastHighCutOn    = false;
    float lastHighCutFreq  = -1.0f;
    float lastHighCutQ     = -1.0f;
    int   lastHighCutSlope = -1;
    std::array<bool,  EqParamIDs::numEqBands> lastBandOn    {};
    std::array<float, EqParamIDs::numEqBands> lastBandFreqs {};
    std::array<float, EqParamIDs::numEqBands> lastBandGains {};
    std::array<float, EqParamIDs::numEqBands> lastBandQs    {};
    std::array<int,   EqParamIDs::numEqBands> lastBandTypes {};

    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> eqWetMix[2];
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> soloWetMix[2];
    juce::SmoothedValue<float, juce::ValueSmoothingTypes::Linear> modeMuteRamp;
    juce::dsp::Gain<float> outputGainProcessor;

    // Moteur Solo temps réel post-EQ (2 biquads cascadés 12 dB/oct, zéro allocation)
    std::atomic<int> soloBandIndex { -1 };
    juce::dsp::IIR::Filter<float> soloFilters[2][2];
    int   lastSoloBand = -1;
    int   lastSoloType = -1;
    float lastSoloFreq = -1.0f;
    float lastSoloQ    = -1.0f;

    static constexpr int monitorFifoSize = 8192;
    juce::AbstractFifo monitorFifo { monitorFifoSize };
    std::array<float, monitorFifoSize> monitorBuffer {};

    std::atomic<double> currentSampleRate { 44100.0 };
    std::atomic<float>  peakLevels[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowEqAudioProcessor)
};
