/*
  ==============================================================================

    PluginEditor.h  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW GATE (Barre verticale kHs Gate)

    Design compact & immédiat (780 × 520 px, redimensionnable par les coins) :
      - Barre supérieure : Presets + BYPASS + Thème | FLIP + LOOKAHEAD + EXT SC
      - À gauche : Grande barre verticale temps réel façon kHs Gate
                   (échelle dB, niveau live vertical qui s'illumine quand OPEN et s'éteint quand CLOSED,
                   poignée THRESHOLD glissable + zone TOLERANCE ombrée + barres verticales GR & OUT)
      - À droite : Panneau CNC propre en 2 rangées de 3 gros potards 3D
                   (THRESHOLD, TOLERANCE, RANGE / ATTACK, HOLD, RELEASE) + bandeau d'état
      - Barre de pied : statut live | "MEOW GATE" centré | Chat interactif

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
// GRANDE BARRE VERTICALE INTERACTIVE FAÇON kHs GATE
//==============================================================================
class MeowGateVerticalMeter  : public juce::Component
{
public:
    explicit MeowGateVerticalMeter (MeowGateAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void mouseMove      (const juce::MouseEvent& e) override;
    void mouseDown      (const juce::MouseEvent& e) override;
    void mouseDrag      (const juce::MouseEvent& e) override;
    void mouseUp        (const juce::MouseEvent& e) override;
    void mouseExit      (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    void pushFrame (float smoothInDb, float smoothGrDb, float openAmt,
                    float outPeakL, float outPeakR, juce::uint32 blockCounter) noexcept;

    bool isIdle() const noexcept
    {
        return idleFrameCount > 16
            && liveInDb <= -79.5f && peakHoldDb <= -79.5f
            && liveGrDb <= 0.02f
            && outSmoothL <= -79.5f && outSmoothR <= -79.5f
            && outHoldL <= -79.5f && outHoldR <= -79.5f;
    }

private:
    juce::Rectangle<float> getGlassArea()    const;
    juce::Rectangle<float> getMainBarArea()  const;
    juce::Rectangle<float> getGrBarArea()    const;
    juce::Rectangle<float> getOutBarArea()   const;
    juce::Rectangle<float> getScaleArea()    const;
    juce::Rectangle<float> getBottomBar()    const;

    static float dbToY (float db, const juce::Rectangle<float>& bar) noexcept;
    static float yToDb (float y,  const juce::Rectangle<float>& bar) noexcept;

    MeowGateAudioProcessor& processor;

    float liveInDb   = -80.0f;
    float peakHoldDb = -80.0f;
    int   peakHoldFrames = 0;

    float liveGrDb   = 0.0f;
    float liveOpen   = 0.0f;

    float outSmoothL = -80.0f, outSmoothR = -80.0f;
    float outHoldL   = -80.0f, outHoldR   = -80.0f;
    int   outHoldFramesL = 0,  outHoldFramesR = 0;

    juce::uint32 lastBlockCounter = 0;
    int idleFrameCount = 0;

    bool hoveringBar       = false;
    bool hoveringTolerance = false;
    bool draggingThresh    = false;
    bool draggingTolerance = false;
    float dragOffsetY      = 0.0f;
    juce::Point<float> lastDragPos;
    float dragThreshDb     = -36.0f;
    float dragToleranceDb  = 4.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowGateVerticalMeter)
};

//==============================================================================
class MeowGateMainView  : public juce::Component,
                          private juce::Timer
{
public:
    explicit MeowGateMainView (MeowGateAudioProcessor&);
    ~MeowGateMainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob (juce::Slider& s, int accentRole, double defaultVal, int knobStyle, int dragSensitivity = 175);
    static std::vector<MeowFactoryPreset> createFactoryPresets();
    std::vector<MeowTutorialStep> createTutorialSteps();

    MeowGateAudioProcessor& audioProcessor;
    MeowLookAndFeel         meowLaf;
    std::function<void()>   themeListener;

    // Presets par dossiers
    MeowPresetManager        presetManager;
    MeowPresetBrowserOverlay presetBrowser;
    MeowPresetBar            presetBar;

    // Barre supérieure épurée
    MeowPushButton  bypassBtn    { "BYPASS",    MeowPushButton::Style::Gunpowder3D, 1 };
    MeowThemeButton themeBtn;
    MeowPushButton  flipBtn      { "FLIP",      MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  lookaheadBtn { "LOOKAHEAD", MeowPushButton::Style::Gunpowder3D, 0 };
    MeowPushButton  extScBtn     { "EXT SC",    MeowPushButton::Style::Gunpowder3D, 1 };

    // À gauche : Grande barre verticale façon kHs Gate
    MeowGateVerticalMeter verticalMeter;

    // À droite : 2 rangées propres de 3 potards 3D
    juce::Slider threshKnob;
    juce::Slider toleranceKnob;
    juce::Slider rangeKnob;
    juce::Slider attackKnob;
    juce::Slider holdKnob;
    juce::Slider releaseKnob;

    // Zones de layout
    juce::Rectangle<int> controlsPanelArea;
    juce::Rectangle<int> statusStripArea;
    juce::Rectangle<int> footerArea;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAtt> flipAtt, lookaheadAtt, extScAtt;
    std::unique_ptr<SliderAtt> threshAtt, toleranceAtt, rangeAtt, attackAtt, holdAtt, releaseAtt;

    // Petit chat lumineux + Aide interactive FabFilter
    MeowCatButton       catBtn;
    MeowTutorialOverlay tutorialOverlay;
    bool                tutorialChecked = false;
    int                 lastFooterHash  = -1;
    int                 lastStateIdx    = -1;
    float               lastUiParamHash = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowGateMainView)
};

//==============================================================================
using MeowGateAudioProcessorEditor = MeowScaledEditorBase<MeowGateAudioProcessor, MeowGateMainView, 780, 520>;
