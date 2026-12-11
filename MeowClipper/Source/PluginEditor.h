/*
  ==============================================================================

    PluginEditor.h  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW CLIPPER (Classic Clipper+)

    Design épuré, immédiat et studio (920 × 560 px, redimensionnable par les coins) :
      - Barre supérieure : Presets + BYPASS + Thème | 1:1 MONITOR + DELTA
      - Zone haute : Grand écran unifié (Forme d'onde + zones coupées + ligne CEILING glissable
                     à gauche, courbe de transfert SLOPE Hard<->Soft en direct à droite + HUD)
                     + panneau GAIN (HeroWheel 3D + Mètres CLIP & OUT)
      - Zone basse : 1 seule rangée aérée de 4 gros potards 3D (SLOPE, CEILING, MIX, OUTPUT)
      - Barre de pied : statut live | "MEOW CLIPPER" centré | OS Badge (OFF/2x/4x/8x) | Chat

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
class MeowClipperScreen  : public juce::Component
{
public:
    explicit MeowClipperScreen (MeowClipperAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void mouseMove      (const juce::MouseEvent& e) override;
    void mouseDown      (const juce::MouseEvent& e) override;
    void mouseDrag      (const juce::MouseEvent& e) override;
    void mouseUp        (const juce::MouseEvent& e) override;
    void mouseExit      (const juce::MouseEvent& e) override;
    void mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;

    void pushFrame (float smoothInDb, float smoothOutDb, float smoothClipDb, juce::uint32 blockCounter) noexcept;
    bool isIdle() const noexcept
    {
        return idleFrameCount > 14 && liveInDb <= -59.5f && liveOutDb <= -59.5f && liveClipDb <= 0.01f;
    }

    juce::Rectangle<int> getScaleBadgeBoundsInParent() const;
    juce::Rectangle<int> getHudBoundsInParent() const;

private:
    juce::Rectangle<float> getGlassArea()      const;
    juce::Rectangle<float> getPlotArea()       const;
    juce::Rectangle<float> getWaveArea()       const;
    juce::Rectangle<float> getCurveArea()      const;
    juce::Rectangle<float> getHudArea()        const;
    juce::Rectangle<float> getScaleBadgeArea() const;

    float getScaleRangeDb() const noexcept;
    int   getScaleStepDb()  const noexcept;
    void  showScaleMenu();

    MeowClipperAudioProcessor& processor;

    static constexpr int historySize = 200;
    std::array<float, historySize> inHistoryDb  {};
    std::array<float, historySize> outHistoryDb {};
    int writeIdx = 0;

    float liveInDb   = -60.0f;
    float liveOutDb  = -60.0f;
    float liveClipDb = 0.0f;
    float ballInDb   = -60.0f;
    juce::uint32 lastBlockCounter = 0;
    int idleFrameCount = 0;

    int  scalePresetIdx = 1; // 0=6 dB, 1=12 dB (défaut, 3 dB/div), 2=18 dB, 3=30 dB
    bool hoveringWave   = false;
    bool hoveringScale  = false;
    bool hoveringHud    = false;
    bool draggingCeil   = false;
    juce::Point<float> lastDragPos;
    float dragCeilDb    = -0.3f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowClipperScreen)
};

//==============================================================================
class MeowClipperMainView  : public juce::Component,
                             private juce::Timer
{
public:
    explicit MeowClipperMainView (MeowClipperAudioProcessor&);
    ~MeowClipperMainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity = 175);
    static std::vector<MeowFactoryPreset> createFactoryPresets();
    std::vector<MeowTutorialStep> createTutorialSteps();

    MeowClipperAudioProcessor& audioProcessor;
    MeowLookAndFeel            meowLaf;
    std::function<void()>      themeListener;

    // Presets par dossiers
    MeowPresetManager        presetManager;
    MeowPresetBrowserOverlay presetBrowser;
    MeowPresetBar            presetBar;

    // Barre supérieure épurée
    MeowPushButton  bypassBtn { "BYPASS",      MeowPushButton::Style::Gunpowder3D, 1 };
    MeowThemeButton themeBtn;
    MeowPushButton  unityBtn  { "1:1 MONITOR", MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  deltaBtn  { "DELTA",       MeowPushButton::Style::Gunpowder3D, 0 };

    // Zone haute : Écran unifié + Panneau GAIN & Mètres
    MeowClipperScreen crtScreen;
    juce::Slider      gainKnob;
    MeowEdgeMeter     clipMeter   { MeowEdgeMeter::Mode::GainReduction };
    MeowEdgeMeter     outputMeter { MeowEdgeMeter::Mode::StereoOutput };

    // Zone basse : 1 seule rangée aérée de 4 gros potards façon Classic Clipper+
    juce::Slider slopeKnob;
    juce::Slider ceilingKnob;
    juce::Slider mixKnob;
    juce::Slider outputKnob;

    // Zones de layout
    juce::Rectangle<int> gainPanelArea;
    juce::Rectangle<int> controlsPanelArea;
    juce::Rectangle<int> footerArea;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAtt> unityAtt, deltaAtt;
    std::unique_ptr<SliderAtt> gainAtt, slopeAtt, ceilingAtt, mixAtt, outputAtt;

    // Badge Oversampling + Chat interactif + Aide FabFilter
    MeowOversamplingBadge osBadge;
    MeowCatButton         catBtn;
    MeowTutorialOverlay   tutorialOverlay;
    bool                  tutorialChecked = false;
    int                   lastFooterHash  = -1;
    int                   lastOsMode      = -1;
    float                 lastUiParamHash = -1.0f;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowClipperMainView)
};

//==============================================================================
using MeowClipperAudioProcessorEditor = MeowScaledEditorBase<MeowClipperAudioProcessor, MeowClipperMainView, 920, 560>;
