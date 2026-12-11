/*
  ==============================================================================

    PluginEditor.h  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW SPECTRUM (v3)
                       Thèmes dynamiques + Couleurs L/R & M/S nettes + Resize instantané

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"
#include "MeowUi.h"
#include "MeowTutorial.h"
#include <array>
#include <functional>

//==============================================================================
class MeowSpectrumAudioProcessorEditor  : public juce::AudioProcessorEditor,
                                          private juce::Timer
{
public:
    explicit MeowSpectrumAudioProcessorEditor (MeowSpectrumAudioProcessor&);
    ~MeowSpectrumAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    void mouseMove (const juce::MouseEvent& e) override;
    void mouseExit (const juce::MouseEvent& e) override;

private:
    enum class DisplayMode { Stereo = 0, LeftRight = 1, MidSide = 2 };

    void timerCallback() override;
    void setDisplayMode (DisplayMode m);
    void setupKnob (juce::Slider& s, int accentRole, double minV, double maxV, double defV, const juce::String& suffix);
    std::vector<MeowTutorialStep> createTutorialSteps();
    void computeFft (const std::array<float, 4096>& timeDomain, std::array<float, 2049>& outDb);

    juce::Rectangle<float> getGlassArea() const;
    juce::Rectangle<float> getPlotArea()  const;
    juce::Rectangle<float> getHudArea()   const;

    juce::Path buildSpectrumPath (const std::array<float, 2049>& binsDb,
                                  const juce::Rectangle<float>& plot,
                                  double sampleRate,
                                  float slopeDbPerOct,
                                  float minDb,
                                  float smoothNorm) const;

    static float freqToX (float freq, const juce::Rectangle<float>& plot);
    static float xToFreq (float x,    const juce::Rectangle<float>& plot);
    static float dbToY   (float db, float minDb, const juce::Rectangle<float>& plot);
    static float yToDb   (float y,  float minDb, const juce::Rectangle<float>& plot);
    static juce::String freqToNoteName (float freqHz);

    MeowSpectrumAudioProcessor& audioProcessor;
    MeowLookAndFeel             meowLaf;
    std::function<void()>       themeListener;

    static constexpr int fftOrder = 12;
    static constexpr int fftSize  = 1 << fftOrder;
    static constexpr int numBins  = fftSize / 2 + 1;

    juce::dsp::FFT fft { fftOrder };
    juce::dsp::WindowingFunction<float> hannWindow { (size_t) fftSize, juce::dsp::WindowingFunction<float>::hann };

    std::array<float, fftSize>     ringLeft  {};
    std::array<float, fftSize>     ringRight {};
    int ringWritePos = 0;

    std::array<float, fftSize>     orderedA  {};
    std::array<float, fftSize>     orderedB  {};
    std::array<float, fftSize * 2> fftBuffer {};
    std::array<float, 4096>        pullLeft  {};
    std::array<float, 4096>        pullRight {};

    std::array<float, numBins> smoothedA {};
    std::array<float, numBins> smoothedB {};
    std::array<float, numBins> peakHoldA {};
    std::array<float, numBins> peakHoldB {};

    float dominantFreqHz = 0.0f;
    float dominantDb     = -120.0f;
    DisplayMode displayMode = DisplayMode::Stereo;

    // Barre supérieure pro + Bouton Thème spectre arrondi
    MeowPushButton  stereoBtn { "STEREO",       MeowPushButton::Style::Gunpowder3D, 0 };
    MeowPushButton  lrBtn     { "LEFT / RIGHT", MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  msBtn     { "MID / SIDE",   MeowPushButton::Style::Gunpowder3D, 1 };
    MeowThemeButton themeBtn;
    MeowPushButton  peakBtn   { "PEAK HOLD",    MeowPushButton::Style::Gunpowder3D, 1 };
    MeowPushButton  freezeBtn { "FREEZE",       MeowPushButton::Style::Gunpowder3D, 0 };
    MeowPushButton  clearBtn  { "CLEAR",        MeowPushButton::Style::Momentary3D };

    // Panneau droit sobre : 3 potards 3D Gunpowder + Edge Meter
    juce::Slider  slopeKnob;
    juce::Slider  smoothKnob;
    juce::Slider  floorKnob;
    MeowEdgeMeter levelMeter { MeowEdgeMeter::Mode::StereoOutput };

    juce::Rectangle<int> screenBounds;
    juce::Rectangle<int> rightPanelArea;
    juce::Rectangle<int> footerArea;

    bool mouseInsidePlot = false;
    juce::Point<float> mousePos;

    // Buffers réutilisés dans buildSpectrumPath -> zéro allocation mémoire par frame !
    mutable std::vector<float> pathDbWork;
    mutable std::vector<float> pathDbTmp;
    int idleFrames = 0;

    // Petit chat lumineux cliquable + Tutoriel interactif guidé
    MeowCatButton       catBtn;
    MeowTutorialOverlay tutorialOverlay;
    bool                tutorialChecked = false;
    MeowSpacebarBridge  spacebarBridge;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowSpectrumAudioProcessorEditor)
};
