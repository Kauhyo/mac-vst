/*
  ==============================================================================

    PluginEditor.h  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW EQ (v3)
                       Thèmes dynamiques + 6 dB/oct + Presets par dossiers + Resize fluide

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
class MeowEqCrtScreen  : public juce::Component
{
public:
    explicit MeowEqCrtScreen (MeowEqAudioProcessor& p);

    void paint (juce::Graphics& g) override;
    void mouseMove        (const juce::MouseEvent& e) override;
    void mouseDown        (const juce::MouseEvent& e) override;
    void mouseDrag        (const juce::MouseEvent& e) override;
    void mouseUp          (const juce::MouseEvent& e) override;
    void mouseDoubleClick (const juce::MouseEvent& e) override;
    void mouseWheelMove   (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel) override;
    void mouseExit        (const juce::MouseEvent& e) override;

    void setSelectedBand (int idx);
    void setShowPhase    (bool show) noexcept { showPhaseCurve  = show; curveCacheDirty = true; repaint(); }
    void setShowAnalyzer (bool show) noexcept { showRtaSpectrum = show; repaint(); }
    void invalidateCurveCache() noexcept      { curveCacheDirty = true; }

    bool feedAudioSamples (const float* monoSamples, int count);
    bool hasParametersChanged() const noexcept;

    std::function<void (int)> onBandSelected;

private:
    juce::Rectangle<float> getGlassArea() const;
    juce::Rectangle<float> getPlotArea()  const;

    static float freqToX     (float freq, const juce::Rectangle<float>& plot);
    static float xToFreq     (float x,    const juce::Rectangle<float>& plot);
    static float dbToY       (float db,   const juce::Rectangle<float>& plot);
    static float yToDb       (float y,    const juce::Rectangle<float>& plot);
    static float qToVisualDb (float q) noexcept;
    static float visualDbToQ (float db) noexcept;

    static constexpr int handleLowCut  = EqParamIDs::numEqBands;
    static constexpr int handleHighCut = EqParamIDs::numEqBands + 1;
    static constexpr int numHandles    = EqParamIDs::numEqBands + 2;
    static bool isCutHandle (int h) noexcept { return h == handleLowCut || h == handleHighCut; }

    juce::Point<float>     getHandlePosition (int h, const juce::Rectangle<float>& plot) const;
    juce::Rectangle<float> getHoverPillRect  (int h, const juce::Rectangle<float>& plot, bool& flippedBelow) const;
    juce::Rectangle<float> getHoverPowerRect (int h, const juce::Rectangle<float>& plot) const;
    juce::Rectangle<float> getHoverSoloRect  (int h, const juce::Rectangle<float>& plot) const;
    juce::Rectangle<float> getHoverSlopeRect (int h, const juce::Rectangle<float>& plot) const;
    juce::Rectangle<float> getSoloHeaderBadgeRect() const;
    bool isInHoverCorridor (int h, juce::Point<float> pos, const juce::Rectangle<float>& plot) const;
    int  findHandleAt (juce::Point<float> pos, const juce::Rectangle<float>& plot) const;
    void toggleHandleEnabled (int h);
    void stepCutSlope (int h, int delta);
    void setParamActual (const juce::String& paramId, float value);
    void showBandContextMenu (int bandIdx, juce::Point<int> screenPos);
    void showCutContextMenu  (int cutHandle, juce::Point<int> screenPos, bool slopesOnly = false);
    void updateCurveCacheIfNeeded (const juce::Rectangle<float>& plot);

    MeowEqAudioProcessor& processor;

    int  selectedBand      = 0;
    int  hoveredBand       = -1; // -1 = aucun, 0..4 = B1..B5, 5 = LC, 6 = HC
    int  hoveredPillBtn    = 0;  // 0 = aucun, 1 = Power ON/OFF, 2 = Solo, 3 = Slope (LC/HC)
    bool hoveredSoloBadge  = false;
    int  draggedBand       = -1;
    bool showPhaseCurve    = false;
    bool showRtaSpectrum   = true;

    // Gestion Solo tactile (clic = toggle verrouillé, maintien > 260 ms ou glisser = solo momentané façon Pro-Q)
    int          soloPressBand         = -1;
    bool         soloPressWasActive    = false;
    bool         releaseSoloOnMouseUp  = false;
    juce::uint32 soloPressStartMs      = 0;
    juce::Point<float> soloPressPos;
    int          lastPaintedSoloBand   = -1;

    juce::Point<float> dragOffset;
    juce::Point<float> lastDragPos;
    bool  draggingGainGesture = false;
    bool  draggingQGesture    = false;
    float dragFreqHz = 1000.0f;
    float dragGainDb = 0.0f;
    float dragCutQ   = 0.71f;

    // Cache de la courbe EQ & Phase (évite 260 évaluations complexes × 60 Hz au resize !)
    bool curveCacheDirty = true;
    juce::Path cachedMagCurve;
    juce::Path cachedPhaseCurve;
    juce::Rectangle<float> cachedPlotBounds;
    double cachedSr = 0.0;
    bool   cachedEqActive = true, cachedZeroLat = true, cachedLcOn = false, cachedHcOn = false;
    float  cachedLcFreq = -1.0f, cachedHcFreq = -1.0f;
    float  cachedLcQ    = -1.0f, cachedHcQ    = -1.0f;
    int    cachedLcSlope = -1, cachedHcSlope = -1;
    std::array<bool,  EqParamIDs::numEqBands> cachedBandOn    {};
    std::array<float, EqParamIDs::numEqBands> cachedBandFreq  {};
    std::array<float, EqParamIDs::numEqBands> cachedBandGain  {};
    std::array<float, EqParamIDs::numEqBands> cachedBandQ     {};
    std::array<int,   EqParamIDs::numEqBands> cachedBandType  {};

    static constexpr int rtaOrder = 12; // 4096 pts comme FabFilter Pro-Q 4 (Medium)
    static constexpr int rtaSize  = 1 << rtaOrder;
    static constexpr int rtaBins  = rtaSize / 2 + 1;
    juce::dsp::FFT rtaFft { rtaOrder };
    juce::dsp::WindowingFunction<float> rtaWindow { (size_t) rtaSize, juce::dsp::WindowingFunction<float>::hann };
    std::array<float, rtaSize>     rtaRing {};
    std::array<float, rtaSize * 2> rtaBuf  {};
    std::array<float, rtaBins>     rtaTargetDb {};
    std::array<float, rtaBins>     rtaSmoothed {};
    int rtaWritePos   = 0;
    int rtaIdleFrames = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowEqCrtScreen)
};

//==============================================================================
class MeowEqMainView  : public juce::Component,
                        private juce::Timer
{
public:
    explicit MeowEqMainView (MeowEqAudioProcessor&);
    ~MeowEqMainView() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;
    void setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity = 175);
    void selectBand (int idx);
    void refreshControlEnabledStates();
    static std::vector<MeowFactoryPreset> createFactoryPresets();
    std::vector<MeowTutorialStep> createTutorialSteps();

    MeowEqAudioProcessor& audioProcessor;
    MeowLookAndFeel       meowLaf;
    std::function<void()> themeListener;

    // Gestionnaire + Barre + Fenêtre modale de Presets
    MeowPresetManager        presetManager;
    MeowPresetBrowserOverlay presetBrowser;
    MeowPresetBar            presetBar;

    // Barre supérieure claire et lisible + Bouton thème spectre arrondi
    MeowPushButton  bypassBtn     { "BYPASS",           MeowPushButton::Style::Gunpowder3D, 1 };
    MeowThemeButton themeBtn;
    MeowPushButton  linPhaseBtn   { "PHASE CORRECTION", MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  phaseCurveBtn { "PHASE VIEW",       MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  analyzerBtn   { "ANALYZER",         MeowPushButton::Style::Gunpowder3D, 0 };

    // Grand écran moderne encastré
    MeowEqCrtScreen crtScreen;

    // Panneau Output à droite
    juce::Slider  outputKnob;
    MeowEdgeMeter outputMeter { MeowEdgeMeter::Mode::StereoOutput };

    // Section FILTERS en bas à gauche (façon Pro-Q 4 : ON/OFF + FREQ + Q résonance + 10 pentes)
    MeowPushButton lowCutOnBtn  { "LOW CUT",  MeowPushButton::Style::PowerPill3D, 1 };
    MeowPushButton highCutOnBtn { "HIGH CUT", MeowPushButton::Style::PowerPill3D, 1 };
    juce::Slider   lowCutFreqKnob, highCutFreqKnob;
    juce::Slider   lowCutQKnob,    highCutQKnob;
    juce::ComboBox lowCutSlopeBox, highCutSlopeBox;

    // Section 5-BAND EQUALIZER en bas à droite (avec boutons ON/OFF 3D par bande !)
    std::array<std::unique_ptr<MeowPushButton>, EqParamIDs::numEqBands> bandOnBtns;
    std::array<juce::ComboBox, EqParamIDs::numEqBands> bandTypeBoxes;
    std::array<juce::Slider,   EqParamIDs::numEqBands> bandGainKnobs;
    std::array<juce::Slider,   EqParamIDs::numEqBands> bandFreqKnobs;
    std::array<juce::Slider,   EqParamIDs::numEqBands> bandQKnobs;

    // Zones de layout pour paint()
    juce::Rectangle<int> topBarArea;
    juce::Rectangle<int> outputPanelArea;
    juce::Rectangle<int> filterPanelArea;
    juce::Rectangle<int> bandsPanelArea;
    juce::Rectangle<int> footerArea;
    std::array<juce::Rectangle<int>, EqParamIDs::numEqBands> bandColumns;

    int selectedBand = 0;

    using SliderAtt = juce::AudioProcessorValueTreeState::SliderAttachment;
    using ComboAtt  = juce::AudioProcessorValueTreeState::ComboBoxAttachment;
    using ButtonAtt = juce::AudioProcessorValueTreeState::ButtonAttachment;

    std::unique_ptr<ButtonAtt> lowCutOnAtt, highCutOnAtt;
    std::unique_ptr<SliderAtt> outputAtt, lowCutFreqAtt, highCutFreqAtt, lowCutQAtt, highCutQAtt;
    std::unique_ptr<ComboAtt>  lowCutSlopeAtt, highCutSlopeAtt;

    std::array<std::unique_ptr<ButtonAtt>, EqParamIDs::numEqBands> bandOnAtts;
    std::array<std::unique_ptr<ComboAtt>,  EqParamIDs::numEqBands> bandTypeAtts;
    std::array<std::unique_ptr<SliderAtt>, EqParamIDs::numEqBands> bandGainAtts;
    std::array<std::unique_ptr<SliderAtt>, EqParamIDs::numEqBands> bandFreqAtts;
    std::array<std::unique_ptr<SliderAtt>, EqParamIDs::numEqBands> bandQAtts;

    std::array<float, 2048> pullBuf {};

    // Badge Oversampling (OFF / 2x) + Petit chat lumineux + Tutoriel FabFilter
    MeowOversamplingBadge osBadge;
    MeowCatButton         catBtn;
    MeowTutorialOverlay   tutorialOverlay;
    bool                  tutorialChecked   = false;
    int                   lastFooterZeroLat = -1;
    int                   lastOsMode        = -1;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowEqMainView)
};

//==============================================================================
// Fenêtre éditeur redimensionnable fluide par les coins (via socle partagé)
using MeowEqAudioProcessorEditor = MeowScaledEditorBase<MeowEqAudioProcessor, MeowEqMainView, 1080, 660>;
