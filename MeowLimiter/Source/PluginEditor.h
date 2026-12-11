/*
  ==============================================================================

    PluginEditor.h  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW LIMITER (True Peak)

    Dimensions de base : 1040 × 650 px (redimensionnable fluide par les coins).
      - Barre supérieure : Presets par dossiers + BYPASS + Thème + TRUE PEAK / 1:1 MONITOR / AUTO REL
      - Grand écran moderne encastré : forme d'onde + ruban GR + ligne CEILING + HUD LUFS & True Peak
      - Panneau droit : grosse roue HeroWheel GAIN + Mètres GR & OUT
      - Panneau bas gauche : Sélecteur cranté 3D STYLE (Transparent / Punchy / Dynamic / Modern Loud)
      - Panneau bas droite : CEILING, LOOKAHEAD, ATTACK, RELEASE, STEREO LINK, DITHER, RESET METERS
      - Barre de pied : statut | "MEOW LIMITER" centré | OS Badge (OFF/2x/4x/8x) | Chat interactif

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
class MeowLimiterScreen  : public juce::Component
{
public:
    explicit MeowLimiterScreen (MeowLimiterAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void mouseMove      (const juce::MouseEvent& e) override;
    void mouseDown      (const juce::MouseEvent& e) override;
    void mouseDrag      (const juce::MouseEvent& e) override;
    void mouseUp        (const juce::MouseEvent& e) override;
    void mouseExit      (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    void pushFrame (float smoothInDb, float smoothOutDb, float smoothGrDb, juce::uint32 blockCounter) noexcept;
    bool isIdle() const noexcept { return idleFrameCount > 26 && liveInDb <= -59.5f && liveOutDb <= -59.5f && liveGrDb <= 0.01f; }
    juce::Rectangle<int> getScaleBadgeBoundsInParent() const;
    juce::Rectangle<int> getHudBoundsInParent() const;

private:
    juce::Rectangle<float> getGlassArea() const;
    juce::Rectangle<float> getPlotArea()  const;
    juce::Rectangle<float> getHudArea()   const;
    juce::Rectangle<float> getScaleBadgeArea() const;
    float getScaleRangeDb() const noexcept;
    int   getScaleStepDb()  const noexcept;
    void  showScaleMenu();

    MeowLimiterAudioProcessor& processor;

    static constexpr int historySize = 240;
    std::array<float, historySize> inHistoryDb  {};
    std::array<float, historySize> outHistoryDb {};
    std::array<float, historySize> grHistoryDb  {};
    int writeIdx = 0;

    float liveInDb  = -60.0f;
    float liveOutDb = -60.0f;
    float liveGrDb  = 0.0f;
    juce::uint32 lastBlockCounter = 0;
    int idleFrameCount = 0;

    int  scalePresetIdx = 1; // 0=6dB (1.5), 1=12dB (3dB/div par défaut), 2=18dB (3dB/div), 3=30dB (6dB/div)
    bool hoveringPlot   = false;
    bool hoveringScale  = false;
    bool hoveringHud    = false;
    bool draggingCeil   = false;
    juce::Point<float> lastDragPos;
    float dragCeilDb    = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowLimiterScreen)
};

//==============================================================================
class MeowLimiterMainView  : public juce::Component,
                             private juce::Timer
{
public:
    explicit MeowLimiterMainView (MeowLimiterAudioProcessor&);
    ~MeowLimiterMainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity = 175);
    static std::vector<MeowFactoryPreset> createFactoryPresets();
    std::vector<MeowTutorialStep> createTutorialSteps();

    MeowLimiterAudioProcessor& audioProcessor;
    MeowLookAndFeel            meowLaf;
    std::function<void()>      themeListener;

    // Presets par dossiers
    MeowPresetManager        presetManager;
    MeowPresetBrowserOverlay presetBrowser;
    MeowPresetBar            presetBar;

    // Barre supérieure
    MeowPushButton  bypassBtn   { "BYPASS",      MeowPushButton::Style::Gunpowder3D, 1 };
    MeowThemeButton themeBtn;
    MeowPushButton  truePeakBtn { "TRUE PEAK",   MeowPushButton::Style::Gunpowder3D, 0 };
    MeowPushButton  unityBtn    { "1:1 MONITOR", MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  autoRelBtn  { "AUTO REL",    MeowPushButton::Style::Gunpowder3D, 0 };

    // Grand écran moderne + Panneau Gain & Mètres
    MeowLimiterScreen crtScreen;
    juce::Slider      gainKnob;
    MeowEdgeMeter     grMeter     { MeowEdgeMeter::Mode::GainReduction };
    MeowEdgeMeter     outputMeter { MeowEdgeMeter::Mode::StereoOutput };

    // Panneau bas gauche : gros sélecteur cranté 3D STYLE
    MeowCharacterDial styleDial;

    // Panneau bas droite : Contrôles Limiteur
    juce::Slider    ceilingKnob;
    juce::Slider    lookaheadKnob;
    MeowPushButton  lookaheadOnBtn { "ON", MeowPushButton::Style::PowerPill3D, 1 };
    juce::Slider    attackKnob;
    juce::Slider    releaseKnob;
    juce::Slider    stereoLinkKnob;
    juce::ComboBox  ditherBox;
    MeowPushButton  resetMetersBtn { "RESET LUFS", MeowPushButton::Style::Gunpowder3D, 1 };

    // Zones de layout
    juce::Rectangle<int> gainPanelArea;
    juce::Rectangle<int> stylePanelArea;
    juce::Rectangle<int> controlsPanelArea;
    juce::Rectangle<int> footerArea;

    // Attachments APVTS
    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;

    std::unique_ptr<ButtonAtt> truePeakAtt, unityAtt, autoRelAtt, lookaheadOnAtt;
    std::unique_ptr<SliderAtt> gainAtt, ceilingAtt, lookaheadAtt, attackAtt, releaseAtt, stereoLinkAtt;
    std::unique_ptr<ComboAtt>  ditherAtt;

    // Badge Oversampling (OFF / 2x / 4x / 8x) + Petit chat + Aide interactive FabFilter
    MeowOversamplingBadge osBadge;
    MeowCatButton         catBtn;
    MeowTutorialOverlay   tutorialOverlay;
    bool                  tutorialChecked = false;
    int                   lastFooterHash  = -1;
    int                   lastOsMode      = -1;
    float                 lastUiParamHash = -1.0f;
    int                   lastHudHash     = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowLimiterMainView)
};

//==============================================================================
using MeowLimiterAudioProcessorEditor = MeowScaledEditorBase<MeowLimiterAudioProcessor, MeowLimiterMainView, 1040, 650>;
