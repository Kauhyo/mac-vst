/*
  ==============================================================================

    PluginEditor.h  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW DE-ESSER (Waves DeEsser)

    Design épuré, immédiat et studio (820 × 520 px, redimensionnable par les coins) :
      - Barre supérieure : Presets + BYPASS + Thème | SPLIT / WIDE + AUDITION + LOOKAHEAD
      - À gauche (252 px) : Grande barre verticale Sidechain + poignée THRESHOLD glissable
                            + barre verticale ATTEN (GR) + mètre stéréo OUT (façon Waves DeEsser)
      - À droite (524 px) :
          * Haut : Écran courbe de filtre dynamique 1-20 kHz + spectre FFT temps réel
                   (la courbe s'enfonce en direct à chaque sifflante !) + point FREQ glissable
          * Bas  : Boutons 3D HIGH-PASS / BAND-PASS + 4 gros potards (FREQ, RANGE, WIDTH, OUTPUT)
      - Barre de pied : statut live | "MEOW DE-ESSER" centré | Chat interactif

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "MeowUi.h"
#include "MeowPresetManager.h"
#include "MeowTutorial.h"
#include <array>

//==============================================================================
// 1) TOUR VERTICALE SIDECHAIN + THRESHOLD + ATTEN + OUT (FAÇON WAVES DEESSER)
//==============================================================================
class MeowDeEsserVerticalBar  : public juce::Component
{
public:
    explicit MeowDeEsserVerticalBar (MeowDeEsserAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp   (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;

    void pushFrame (float smoothScDb, float smoothGrDb,
                    float outPeakL, float outPeakR, juce::uint32 blockCounter) noexcept;

    bool isIdle() const noexcept
    {
        return idleFrameCount > 16
            && liveScDb <= -59.5f && peakHoldScDb <= -59.5f
            && liveGrDb <= 0.02f
            && outSmoothL <= -59.5f && outSmoothR <= -59.5f
            && outHoldL <= -59.5f && outHoldR <= -59.5f;
    }

private:
    juce::Rectangle<float> getGlassArea()  const;
    juce::Rectangle<float> getScaleArea()  const;
    juce::Rectangle<float> getScBarArea()  const;
    juce::Rectangle<float> getGrBarArea()  const;
    juce::Rectangle<float> getOutBarArea() const;
    juce::Rectangle<float> getBottomBar()  const;

    static float dbToY (float db, const juce::Rectangle<float>& bar) noexcept;
    static float yToDb (float y,  const juce::Rectangle<float>& bar) noexcept;

    MeowDeEsserAudioProcessor& processor;

    float liveScDb     = -60.0f;
    float peakHoldScDb = -60.0f;
    int   scHoldFrames = 0;

    float liveGrDb     = 0.0f;
    float outSmoothL   = -60.0f, outSmoothR = -60.0f;
    float outHoldL     = -60.0f, outHoldR   = -60.0f;
    int   outHoldFramesL = 0,    outHoldFramesR = 0;

    juce::uint32 lastBlockCounter = 0;
    int idleFrameCount = 0;

    bool hoveringBar    = false;
    bool hoveringBottom = false;
    bool draggingThresh = false;
    float dragOffsetY   = 0.0f;
    juce::Point<float> lastDragPos;
    float dragThreshDb  = -24.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowDeEsserVerticalBar)
};

//==============================================================================
// 2) ÉCRAN COURBE DE FILTRE DYNAMIQUE 1-20 kHz + SPECTRE FFT TEMPS RÉEL
//==============================================================================
class MeowDeEsserFilterScreen  : public juce::Component
{
public:
    explicit MeowDeEsserFilterScreen (MeowDeEsserAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void mouseMove        (const juce::MouseEvent& e) override;
    void mouseDown        (const juce::MouseEvent& e) override;
    void mouseDrag        (const juce::MouseEvent& e) override;
    void mouseUp          (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove   (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void mouseExit        (const juce::MouseEvent& e) override;

    bool feedAudioAndGr (const float* monoSamples, int count, float liveGr);
    bool isIdle() const noexcept { return ! rtaMoving && liveGrDb <= 0.02f; }

private:
    juce::Rectangle<float> getGlassArea() const;
    juce::Rectangle<float> getPlotArea()  const;

    static float freqToX (float freq, const juce::Rectangle<float>& plot) noexcept;
    static float xToFreq (float x,    const juce::Rectangle<float>& plot) noexcept;
    static float dbToY   (float db,   const juce::Rectangle<float>& plot) noexcept;

    MeowDeEsserAudioProcessor& processor;

    // FFT 4096 pts (balistique validée Pro-Q 4 : cible séparée + interpolation 60 FPS continue)
    static constexpr int rtaOrder = 12;
    static constexpr int rtaSize  = 1 << rtaOrder;
    static constexpr int rtaBins  = rtaSize / 2 + 1;
    juce::dsp::FFT rtaFft { rtaOrder };
    juce::dsp::WindowingFunction<float> rtaWindow { (size_t) rtaSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, rtaSize>     rtaRing {};
    std::array<float, rtaSize * 2> rtaBuf  {};
    std::array<float, rtaBins>     rtaTargetDb {};
    std::array<float, rtaBins>     rtaSmoothed {};
    int  rtaWritePos   = 0;
    int  rtaIdleFrames = 0;
    bool rtaMoving     = false;
    float liveGrDb     = 0.0f;

    bool hoveringHandle = false;
    bool draggingFreq   = false;
    juce::Point<float> lastDragPos;
    float dragFreqHz    = 6500.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowDeEsserFilterScreen)
};

//==============================================================================
// 3) VUE PRINCIPALE MEOW DE-ESSER (ESPRIT WAVES DEESSER)
//==============================================================================
class MeowDeEsserMainView  : public juce::Component,
                             private juce::Timer
{
public:
    explicit MeowDeEsserMainView (MeowDeEsserAudioProcessor&);
    ~MeowDeEsserMainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity = 175);
    void setSplitMode (bool split);
    void setFilterType (int filterIdx);
    static std::vector<MeowFactoryPreset> createFactoryPresets();
    std::vector<MeowTutorialStep> createTutorialSteps();

    MeowDeEsserAudioProcessor& audioProcessor;
    MeowLookAndFeel            meowLaf;
    std::function<void()>      themeListener;

    // Presets par dossiers
    MeowPresetManager        presetManager;
    MeowPresetBrowserOverlay presetBrowser;
    MeowPresetBar            presetBar;

    // Barre supérieure épurée
    MeowPushButton  bypassBtn    { "BYPASS",    MeowPushButton::Style::Gunpowder3D, 1 };
    MeowThemeButton themeBtn;
    MeowPushButton  splitBtn     { "SPLIT",     MeowPushButton::Style::Gunpowder3D, 0 };
    MeowPushButton  wideBtn      { "WIDE",      MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  auditionBtn  { "AUDITION",  MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  lookaheadBtn { "LOOKAHEAD", MeowPushButton::Style::Gunpowder3D, 0 };

    // À gauche : Grande barre verticale Threshold / Sidechain + ATTEN + OUT
    MeowDeEsserVerticalBar verticalBar;

    // À droite haut : Écran de filtre dynamique 1-20 kHz
    MeowDeEsserFilterScreen filterScreen;

    // À droite bas : Boutons 3D HIGH-PASS / BAND-PASS + 4 gros potards
    MeowPushButton highPassBtn { "HIGH-PASS", MeowPushButton::Style::PowerPill3D, 1 };
    MeowPushButton bandPassBtn { "BAND-PASS", MeowPushButton::Style::PowerPill3D, 0 };
    juce::Slider   freqKnob;
    juce::Slider   rangeKnob;
    juce::Slider   widthKnob;
    juce::Slider   outputKnob;

    // Zones de layout
    juce::Rectangle<int> controlsPanelArea;
    juce::Rectangle<int> footerArea;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAtt> auditionAtt, lookaheadAtt;
    std::unique_ptr<SliderAtt> freqAtt, rangeAtt, widthAtt, outputAtt;

    std::array<float, 2048> pullBuf {};

    // Chat interactif + Aide FabFilter
    MeowCatButton       catBtn;
    MeowTutorialOverlay tutorialOverlay;
    bool                tutorialChecked = false;
    int                 lastFooterHash  = -1;
    float               lastUiParamHash = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowDeEsserMainView)
};

//==============================================================================
using MeowDeEsserAudioProcessorEditor = MeowScaledEditorBase<MeowDeEsserAudioProcessor, MeowDeEsserMainView, 820, 520>;
