/*
  ==============================================================================

    PluginEditor.h  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW COMP (v3)
                       Thèmes dynamiques + SC 20 kHz + Gain Cannelé + Presets par dossiers

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "MeowUi.h"
#include "MeowPresetManager.h"
#include "MeowTutorial.h"
#include <array>
#include <functional>

//==============================================================================
class MeowCompCrtScreen  : public juce::Component
{
public:
    enum class ViewMode { Split = 0, History = 1, Curve = 2 };

    explicit MeowCompCrtScreen (MeowCompAudioProcessor& p);

    void setViewMode (ViewMode m) noexcept { viewMode = m; repaint(); }
    void pushFrame (float smoothInDb, float smoothGrDb, juce::uint32 blockCounter) noexcept;
    bool isIdle() const noexcept { return idleFrameCount > 12 && liveInputDb <= -59.6f && curveBallDb <= -59.6f && liveGrDb <= 0.01f; }

    void paint (juce::Graphics& g) override;
    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;
    void mouseDown (const juce::MouseEvent& e) override;
    void mouseDrag (const juce::MouseEvent& e) override;
    void mouseUp   (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    juce::Rectangle<int> getScaleBadgeBoundsInParent() const;

private:
    juce::Rectangle<float> getGlassArea() const;
    juce::Rectangle<float> getPlotArea()  const;
    juce::Rectangle<float> getHudArea()   const;
    juce::Rectangle<float> getScaleBadgeArea() const;
    bool isPointInCurveZone (juce::Point<float> pos) const;
    void showScaleMenu();

    float getScaleRangeDb() const noexcept;
    int   getScaleStepDb()  const noexcept;

    void drawScrollGraph   (juce::Graphics& g, juce::Rectangle<float> area, float threshDb, bool active) const;
    void drawTransferCurve (juce::Graphics& g, juce::Rectangle<float> area, float threshDb, float ratio, int style, bool active) const;

    MeowCompAudioProcessor& processor;
    ViewMode viewMode = ViewMode::Split;

    static constexpr int historySize = 240;
    std::array<float, historySize> inHistoryDb {};
    std::array<float, historySize> grHistoryDb {};
    int writeIdx = 0;

    float liveInputDb     = -60.0f;
    float curveBallDb     = -60.0f; // Lissage balistique doux pour le point lumineux sur la courbe !
    float liveGrDb        = 0.0f;
    juce::uint32 lastBlockCounter = 0;
    int   idleFrameCount  = 0;

    bool  draggingThresh    = false;
    bool  draggingFromCurve = false;
    bool  hoveringPlot      = false;
    bool  hoveringScale     = false;
    int   scalePresetIdx    = 0; // 0 = 12 dB (3 dB/div), 1 = 18 dB (3 dB/div), 2 = 30 dB (6 dB/div), 3 = 60 dB (12 dB/div)
    juce::Point<float> lastDragPos;
    float dragThreshDb      = -16.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowCompCrtScreen)
};

//==============================================================================
class MeowCompMainView  : public juce::Component,
                          private juce::Timer
{
public:
    explicit MeowCompMainView (MeowCompAudioProcessor&);
    ~MeowCompMainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity = 170);
    void setViewMode (MeowCompCrtScreen::ViewMode m);
    static std::vector<MeowFactoryPreset> createFactoryPresets();
    std::vector<MeowTutorialStep> createTutorialSteps();

    MeowCompAudioProcessor& audioProcessor;
    MeowLookAndFeel         meowLaf;
    std::function<void()>   themeListener;

    // Gestionnaire + Barre + Fenêtre modale de Presets
    MeowPresetManager        presetManager;
    MeowPresetBrowserOverlay presetBrowser;
    MeowPresetBar            presetBar;

    // Barre supérieure propre et explicite + LOOKAHEAD 5ms + Bouton thème spectre arrondi
    MeowPushButton  activeBtn    { "ACTIVE",    MeowPushButton::Style::Gunpowder3D, 0 };
    MeowThemeButton themeBtn;
    MeowPushButton  lookaheadBtn { "LOOKAHEAD", MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  splitBtn     { "SPLIT",     MeowPushButton::Style::Gunpowder3D, 0 };
    MeowPushButton  historyBtn   { "HISTORY",   MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  curveBtn     { "CURVE",     MeowPushButton::Style::Gunpowder3D, 1 };

    // Petit bouton ON/OFF 3D collé en bas à droite du potard SC HPF
    MeowPushButton  scHpfBtn   { "ON",      MeowPushButton::Style::PowerPill3D, 1 };

    // Grand écran moderne encastré + panneau Threshold / Meters à droite
    MeowCompCrtScreen crtScreen;
    juce::Slider      threshKnob;
    MeowEdgeMeter     grMeter     { MeowEdgeMeter::Mode::GainReduction };
    MeowEdgeMeter     outputMeter { MeowEdgeMeter::Mode::StereoOutput };

    // Panneau bas gauche : Gros sélecteur rotatif cranté 3D CHARACTER
    MeowCharacterDial characterDial;

    // Panneau bas droite : 7 potards 3D (avec nouveau design Gain Studio sur MAKEUP & OUTPUT)
    juce::Slider ratioKnob, attackKnob, releaseKnob, makeupKnob;
    juce::Slider scHpfFreqKnob, mixKnob, outputKnob;

    // Badge Oversampling (OFF / 2x / 4x) + Petit chat lumineux + Tutoriel FabFilter
    MeowOversamplingBadge osBadge;
    MeowCatButton         catBtn;
    MeowTutorialOverlay   tutorialOverlay;
    bool                  tutorialChecked = false;
    int                   lastFooterStyle = -1;
    int                   lastOsMode      = -1;
    float                 lastUiParamHash = -99999.0f;

    // Zones de mise en page
    juce::Rectangle<int> threshPanelArea;
    juce::Rectangle<int> characterPanelArea;
    juce::Rectangle<int> dynamicsPanelArea;
    juce::Rectangle<int> footerArea;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAtt> compInAtt, scHpfOnAtt, lookaheadAtt;
    std::unique_ptr<SliderAtt> threshAtt, ratioAtt, attackAtt, releaseAtt, makeupAtt;
    std::unique_ptr<SliderAtt> mixAtt, scHpfFreqAtt, outputAtt;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowCompMainView)
};

//==============================================================================
// Fenêtre éditeur redimensionnable fluide par les coins (via socle partagé)
using MeowCompAudioProcessorEditor = MeowScaledEditorBase<MeowCompAudioProcessor, MeowCompMainView, 980, 640>;
