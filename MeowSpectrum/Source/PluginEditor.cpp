/*
  ==============================================================================

    PluginEditor.cpp  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW SPECTRUM (v3)

    Redimensionnable instantanément et fluidement (défaut 960 × 560 px).
      - Barre supérieure : STEREO / LEFT-RIGHT / MID-SIDE + Thème + PEAK HOLD / FREEZE / CLEAR
      - Grand écran moderne encastré avec couleurs L/R et M/S ultra-lisibles + légende intégrée
      - Panneau droit encastré (SLOPE, SMOOTH, FLOOR + OUT)
      - Barre de pied : statut | "MEOW SPECTRUM" centré | tête de chat vectorielle

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    constexpr float kMaxDb = 6.0f;
}

//==============================================================================
// INFOBULLES INTERACTIVES FAÇON FABFILTER DE MEOW SPECTRUM
//==============================================================================
std::vector<MeowTutorialStep> MeowSpectrumAudioProcessorEditor::createTutorialSteps()
{
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    return {
        { u8 ("Écran FFT"),        u8 ("Analyseur 100% transparent (20 Hz - 20 kHz). Passe la souris pour lire la fréquence, la note et les dB."), [this] { return screenBounds; } },
        { u8 ("STEREO"),           u8 ("Affiche la somme globale gauche + droite du signal."), [this] { return stereoBtn.getBounds(); } },
        { u8 ("LEFT / RIGHT"),     u8 ("Affiche séparément le canal Gauche et le canal Droit en deux couleurs."), [this] { return lrBtn.getBounds(); } },
        { u8 ("MID / SIDE"),       u8 ("Affiche séparément le centre mono (MID) et la largeur stéréo (SIDE)."), [this] { return msBtn.getBounds(); } },
        { u8 ("PEAK HOLD"),        u8 ("Garde visibles les pics maximaux atteints sur chaque fréquence."), [this] { return peakBtn.getBounds(); } },
        { u8 ("FREEZE"),           u8 ("Fige l'image actuelle du spectre pour l'examiner tranquillement."), [this] { return freezeBtn.getBounds(); } },
        { u8 ("CLEAR"),            u8 ("Efface immédiatement la courbe des pics enregistrés (Peak Hold)."), [this] { return clearBtn.getBounds(); } },
        { u8 ("SLOPE"),            u8 ("Pente visuelle en dB/octave (+3 ou +4.5 dB rend un mix équilibré horizontal)."), [this] { return slopeKnob.getBounds().expanded (4, 14); } },
        { u8 ("SMOOTH"),           u8 ("Lisse le spectre dans le temps et en fréquence : 0% = très réactif, 100% = ultra-lisse."), [this] { return smoothKnob.getBounds().expanded (4, 14); } },
        { u8 ("FLOOR"),            u8 ("Règle le bas de l'échelle verticale d'affichage (-120 à -60 dB, -100 dB par défaut)."), [this] { return floorKnob.getBounds().expanded (4, 14); } },
        { u8 ("Aide Interactive"), u8 ("Clique sur le chat pour activer ou désactiver les infobulles au survol."), [this] { return catBtn.getBounds(); } }
    };
}

//==============================================================================
MeowSpectrumAudioProcessorEditor::MeowSpectrumAudioProcessorEditor (MeowSpectrumAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      tutorialOverlay ("MeowSpectrum",
                       juce::String::fromUTF8 ("Bienvenue dans MEOW SPECTRUM"),
                       juce::String::fromUTF8 ("L'aide interactive est activée : survole n'importe quel contrôle pour voir son rôle.\nTu peux la désactiver à tout moment avec le petit chat en bas à droite."),
                       createTutorialSteps())
{
    setOpaque (true);
    setLookAndFeel (&meowLaf);

    themeListener = [this]
    {
        meowLaf.refreshThemeColours();
        levelMeter.repaint();
        catBtn.repaint();
        tutorialOverlay.repaint();
        repaint();
    };
    MeowThemeManager::getInstance().addListener (&themeListener);

    smoothedA.fill (-140.0f);
    smoothedB.fill (-140.0f);
    peakHoldA.fill (-140.0f);
    peakHoldB.fill (-140.0f);

    stereoBtn.onClick = [this] { setDisplayMode (DisplayMode::Stereo);    };
    lrBtn    .onClick = [this] { setDisplayMode (DisplayMode::LeftRight); };
    msBtn    .onClick = [this] { setDisplayMode (DisplayMode::MidSide);   };
    addAndMakeVisible (stereoBtn);
    addAndMakeVisible (lrBtn);
    addAndMakeVisible (msBtn);
    addAndMakeVisible (themeBtn);

    peakBtn.setToggleState (true, juce::dontSendNotification);
    addAndMakeVisible (peakBtn);
    freezeBtn.onClick = [this] { repaint (footerArea); repaint (screenBounds); };
    addAndMakeVisible (freezeBtn);

    clearBtn.onClick = [this]
    {
        peakHoldA.fill (-140.0f);
        peakHoldB.fill (-140.0f);
        repaint();
    };
    addAndMakeVisible (clearBtn);

    setupKnob (slopeKnob,  0, 0.0,   6.0,   3.0,   " dB");
    setupKnob (smoothKnob, 1, 0.0, 100.0,  45.0,   "%");
    setupKnob (floorKnob,  1, -120.0, -60.0, -100.0, " dB");
    slopeKnob .onValueChange = [this] { repaint (screenBounds); };
    smoothKnob.onValueChange = [this] { repaint (screenBounds); };
    floorKnob .onValueChange = [this] { repaint (screenBounds); };
    addAndMakeVisible (levelMeter);

    tutorialOverlay.onActiveChanged = [this] (bool on) { catBtn.setActive (on); };
    catBtn.onClick = [this] { tutorialOverlay.toggleHelp(); };
    addAndMakeVisible (catBtn);
    addChildComponent (tutorialOverlay);

    setDisplayMode (DisplayMode::Stereo);

    // Passerelle FL Studio : la barre Espace déclenche Play/Pause sans sortir du plugin !
    MeowSpacebarBridge::configureNonTextChildren (*this);
    setWantsKeyboardFocus (true);
    addKeyListener (&spacebarBridge);

    setResizable (true, true);
    setResizeLimits (760, 440, 1680, 1040);
    setSize (960, 560);

    startTimerHz (60);
}

MeowSpectrumAudioProcessorEditor::~MeowSpectrumAudioProcessorEditor()
{
    stopTimer();
    removeKeyListener (&spacebarBridge);
    MeowThemeManager::getInstance().removeListener (&themeListener);
    setLookAndFeel (nullptr);
}

void MeowSpectrumAudioProcessorEditor::setupKnob (juce::Slider& s, int accentRole,
                                                  double minV, double maxV, double defV, const juce::String& suffix)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 15);
    s.setRange (minV, maxV, 0.5);
    s.setValue (defV, juce::dontSendNotification);
    s.setDoubleClickReturnValue (true, defV);
    s.setTextValueSuffix (suffix);
    s.setMouseDragSensitivity (155);
    s.getProperties().set (MeowTheme::propAccentRole, accentRole);
    s.getProperties().set (MeowTheme::propBipolar,    false);
    s.getProperties().set (MeowTheme::propKnobStyle,  0);
    addAndMakeVisible (s);
}

void MeowSpectrumAudioProcessorEditor::setDisplayMode (DisplayMode m)
{
    displayMode = m;
    stereoBtn.setToggleState (m == DisplayMode::Stereo,    juce::dontSendNotification);
    lrBtn    .setToggleState (m == DisplayMode::LeftRight, juce::dontSendNotification);
    msBtn    .setToggleState (m == DisplayMode::MidSide,   juce::dontSendNotification);
    peakHoldA.fill (-140.0f);
    peakHoldB.fill (-140.0f);
    repaint();
}

//==============================================================================
void MeowSpectrumAudioProcessorEditor::resized()
{
    // Plus de génération pixel-par-pixel bloquante au resize -> redimensionnement 100 % fluide !
    auto area = getLocalBounds();
    footerArea = area.removeFromBottom (38);
    catBtn.setBounds (footerArea.getRight() - 56, footerArea.getY() + 3, 36, footerArea.getHeight() - 6);
    tutorialOverlay.setBounds (getLocalBounds());

    auto body = area.reduced (16, 10);

    // Barre supérieure pro + Bouton Thème spectre arrondi
    auto topBar = body.removeFromTop (36);
    stereoBtn.setBounds (topBar.removeFromLeft (96).reduced (0, 2));
    topBar.removeFromLeft (6);
    lrBtn    .setBounds (topBar.removeFromLeft (122).reduced (0, 2));
    topBar.removeFromLeft (6);
    msBtn    .setBounds (topBar.removeFromLeft (112).reduced (0, 2));
    topBar.removeFromLeft (10);
    themeBtn .setBounds (topBar.removeFromLeft (44).withSizeKeepingCentre (44, 24));

    clearBtn .setBounds (topBar.removeFromRight (74).reduced (0, 2));
    topBar.removeFromRight (8);
    freezeBtn.setBounds (topBar.removeFromRight (96).reduced (0, 2));
    topBar.removeFromRight (6);
    peakBtn  .setBounds (topBar.removeFromRight (116).reduced (0, 2));

    body.removeFromTop (10);

    // Panneau droit sobre (162 px) + Grand écran moderne panoramique
    rightPanelArea = body.removeFromRight (162);
    body.removeFromRight (12);
    screenBounds = body;

    auto rIn = rightPanelArea.withTrimmedTop (22).reduced (10, 8);
    auto meterZone = rIn.removeFromRight (22);
    levelMeter.setBounds (meterZone.withTrimmedTop (14).withTrimmedBottom (4));
    rIn.removeFromRight (8);

    const int slotH = rIn.getHeight() / 3;
    slopeKnob .setBounds (rIn.removeFromTop (slotH).withSizeKeepingCentre (98, 104));
    smoothKnob.setBounds (rIn.removeFromTop (slotH).withSizeKeepingCentre (98, 104));
    floorKnob .setBounds (rIn.withSizeKeepingCentre (98, 104));

    if (! tutorialChecked && getWidth() > 0 && getHeight() > 0)
    {
        tutorialChecked = true;
        tutorialOverlay.startIfFirstLaunch();
    }
}

//==============================================================================
juce::Rectangle<float> MeowSpectrumAudioProcessorEditor::getGlassArea() const { return screenBounds.toFloat().reduced (7.5f); }
juce::Rectangle<float> MeowSpectrumAudioProcessorEditor::getPlotArea()  const { return getGlassArea().withTrimmedTop (22.0f).withTrimmedBottom (38.0f).reduced (12.0f, 5.0f); }
juce::Rectangle<float> MeowSpectrumAudioProcessorEditor::getHudArea()   const { return getGlassArea().removeFromBottom (34.0f).reduced (8.0f, 4.0f); }

float MeowSpectrumAudioProcessorEditor::freqToX (float freq, const juce::Rectangle<float>& plot)
{
    const float clamped = juce::jlimit (20.0f, 20000.0f, freq);
    return plot.getX() + (std::log10 (clamped / 20.0f) / 3.0f) * plot.getWidth();
}

float MeowSpectrumAudioProcessorEditor::xToFreq (float x, const juce::Rectangle<float>& plot)
{
    const float norm = juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth()));
    return 20.0f * std::pow (10.0f, norm * 3.0f);
}

float MeowSpectrumAudioProcessorEditor::dbToY (float db, float minDb, const juce::Rectangle<float>& plot)
{
    const float clamped = juce::jlimit (minDb, kMaxDb, db);
    const float norm = (clamped - minDb) / juce::jmax (1.0f, kMaxDb - minDb);
    return plot.getY() + (1.0f - norm) * plot.getHeight();
}

float MeowSpectrumAudioProcessorEditor::yToDb (float y, float minDb, const juce::Rectangle<float>& plot)
{
    const float norm = juce::jlimit (0.0f, 1.0f, (y - plot.getY()) / juce::jmax (1.0f, plot.getHeight()));
    return minDb + (1.0f - norm) * (kMaxDb - minDb);
}

juce::String MeowSpectrumAudioProcessorEditor::freqToNoteName (float freqHz)
{
    if (freqHz < 16.0f || freqHz > 20000.0f) return "--";
    static const char* noteNames[12] = { "C", "C#", "D", "D#", "E", "F", "F#", "G", "G#", "A", "A#", "B" };
    const int midi = juce::roundToInt (69.0 + 12.0 * std::log2 ((double) freqHz / 440.0));
    return juce::String (noteNames[((midi % 12) + 12) % 12]) + juce::String ((midi / 12) - 1);
}

void MeowSpectrumAudioProcessorEditor::computeFft (const std::array<float, 4096>& timeDomain,
                                                   std::array<float, 2049>& outDb)
{
    std::fill (fftBuffer.begin(), fftBuffer.end(), 0.0f);
    std::memcpy (fftBuffer.data(), timeDomain.data(), (size_t) fftSize * sizeof (float));

    hannWindow.multiplyWithWindowingTable (fftBuffer.data(), (size_t) fftSize);
    fft.performFrequencyOnlyForwardTransform (fftBuffer.data());

    const float normFactor = 2.0f / (float) fftSize;
    for (int k = 0; k < numBins; ++k)
    {
        const float mag = fftBuffer[(size_t) k] * normFactor;
        outDb[(size_t) k] = juce::Decibels::gainToDecibels (mag, -140.0f);
    }
}

void MeowSpectrumAudioProcessorEditor::timerCallback()
{
    const int pulled = audioProcessor.pullSamples (pullLeft.data(), pullRight.data(), (int) pullLeft.size());
    if (pulled > 0)
    {
        idleFrames = 0;
        for (int i = 0; i < pulled; ++i)
        {
            ringLeft [(size_t) ringWritePos] = pullLeft [(size_t) i];
            ringRight[(size_t) ringWritePos] = pullRight[(size_t) i];
            ringWritePos = (ringWritePos + 1) & (fftSize - 1);
        }
    }
    else
    {
        ++idleFrames;
    }

    const bool meterWasIdle = levelMeter.isIdle();
    levelMeter.setLevels (audioProcessor.consumePeakLevel (0), audioProcessor.consumePeakLevel (1));
    if (! meterWasIdle || ! levelMeter.isIdle())
        levelMeter.repaint();

    if (freezeBtn.getToggleState())
        return;

    // 0 % CPU FFT/UI lorsque l'audio est silencieux/arrêté et que la courbe est déjà retombée !
    const bool audioStopped = (pulled == 0 && idleFrames >= 12);
    if (audioStopped)
    {
        bool stillDecaying = false;
        for (int k = 0; k < numBins; ++k)
        {
            if (smoothedA[(size_t) k] > -138.0f) { stillDecaying = true; break; }
            if (displayMode != DisplayMode::Stereo && smoothedB[(size_t) k] > -138.0f) { stillDecaying = true; break; }
        }
        if (! stillDecaying)
            return;
    }

    std::array<float, numBins> rawA {}, rawB {};
    if (audioStopped)
    {
        // Lecture arrêtée / Smart Disable : laisse la courbe redescendre proprement au plancher
        // au lieu de recalculer la FFT en boucle sur l'ancien tampon figé !
        rawA.fill (-140.0f);
        rawB.fill (-140.0f);
    }
    else
    {
        for (int i = 0; i < fftSize; ++i)
        {
            const int idx = (ringWritePos + i) & (fftSize - 1);
            const float L = ringLeft [(size_t) idx];
            const float R = ringRight[(size_t) idx];

            if (displayMode == DisplayMode::Stereo)
                orderedA[(size_t) i] = 0.5f * (L + R);
            else if (displayMode == DisplayMode::LeftRight)
                { orderedA[(size_t) i] = L; orderedB[(size_t) i] = R; }
            else
                { orderedA[(size_t) i] = 0.5f * (L + R); orderedB[(size_t) i] = 0.5f * (L - R); }
        }

        computeFft (orderedA, rawA);
        if (displayMode != DisplayMode::Stereo)
            computeFft (orderedB, rawB);
    }

    // Lissage temporel exponentiel boosté :
    //  - 0 %   = instantané / chirurgical
    //  - 25 %  = équivalent à l'ancien ~50 %
    //  - 50 %  = équivalent à l'ancien ~100 %
    //  - 100 % = ultra-lisse et soyeux (moyenne longue mastering)
    const float smoothNorm   = juce::jlimit (0.0f, 1.0f, (float) smoothKnob.getValue() * 0.01f);
    const float attackAlpha  = 0.85f * std::pow (0.024f  / 0.85f, smoothNorm);
    const float releaseAlpha = 0.34f * std::pow (0.0065f / 0.34f, smoothNorm);

    const double sr = juce::jmax (44100.0, audioProcessor.getCurrentSampleRate());
    float bestDb = -140.0f;
    int   bestBin = 0;

    for (int k = 0; k < numBins; ++k)
    {
        const float a = (rawA[(size_t) k] > smoothedA[(size_t) k]) ? attackAlpha : releaseAlpha;
        smoothedA[(size_t) k] += (rawA[(size_t) k] - smoothedA[(size_t) k]) * a;

        if (smoothedA[(size_t) k] > peakHoldA[(size_t) k])
            peakHoldA[(size_t) k] = smoothedA[(size_t) k];
        else
            peakHoldA[(size_t) k] = juce::jmax (smoothedA[(size_t) k], peakHoldA[(size_t) k] - 0.06f);

        if (displayMode != DisplayMode::Stereo)
        {
            const float b = (rawB[(size_t) k] > smoothedB[(size_t) k]) ? attackAlpha : releaseAlpha;
            smoothedB[(size_t) k] += (rawB[(size_t) k] - smoothedB[(size_t) k]) * b;

            if (smoothedB[(size_t) k] > peakHoldB[(size_t) k])
                peakHoldB[(size_t) k] = smoothedB[(size_t) k];
            else
                peakHoldB[(size_t) k] = juce::jmax (smoothedB[(size_t) k], peakHoldB[(size_t) k] - 0.06f);
        }

        if (k >= 3 && smoothedA[(size_t) k] > bestDb)
        {
            bestDb  = smoothedA[(size_t) k];
            bestBin = k;
        }
    }

    dominantDb     = bestDb;
    dominantFreqHz = (bestBin > 0 && bestDb > -78.0f) ? (float) ((double) bestBin * sr / (double) fftSize) : 0.0f;

    repaint (screenBounds);
}

juce::Path MeowSpectrumAudioProcessorEditor::buildSpectrumPath (const std::array<float, 2049>& binsDb,
                                                                const juce::Rectangle<float>& plot,
                                                                double sampleRate,
                                                                float slopeDbPerOct,
                                                                float minDb,
                                                                float smoothNorm) const
{
    juce::Path path;
    const int numPts = juce::jmax (180, (int) (plot.getWidth() * 0.65f));
    if ((int) pathDbWork.size() != numPts)
    {
        pathDbWork.resize ((size_t) numPts);
        pathDbTmp .resize ((size_t) numPts);
    }

    for (int i = 0; i < numPts; ++i)
    {
        const float norm = (float) i / (float) (numPts - 1);
        const float freq = 20.0f * std::pow (10.0f, norm * 3.0f);
        const float binF = freq * (float) fftSize / (float) sampleRate;
        const int b0 = juce::jlimit (1, numBins - 2, (int) binF);
        const float frac = binF - (float) b0;

        float db = binsDb[(size_t) b0] * (1.0f - frac) + binsDb[(size_t) (b0 + 1)] * frac;
        if (slopeDbPerOct != 0.0f)
            db += slopeDbPerOct * std::log2 (juce::jmax (20.0f, freq) / 1000.0f);

        pathDbWork[(size_t) i] = db;
    }

    // Lissage fréquentiel doux (en fraction d'octave) SANS allocation par frame !
    const int radius = juce::roundToInt (smoothNorm * smoothNorm * ((float) numPts * 0.028f));
    if (radius >= 1)
    {
        for (int pass = 0; pass < 2; ++pass)
        {
            for (int i = 0; i < numPts; ++i)
            {
                const int lo = juce::jmax (0, i - radius);
                const int hi = juce::jmin (numPts - 1, i + radius);
                float sum = 0.0f;
                for (int j = lo; j <= hi; ++j)
                    sum += pathDbWork[(size_t) j];
                pathDbTmp[(size_t) i] = sum / (float) (hi - lo + 1);
            }
            pathDbWork.swap (pathDbTmp);
        }
    }

    for (int i = 0; i < numPts; ++i)
    {
        const float norm = (float) i / (float) (numPts - 1);
        const float px   = plot.getX() + norm * plot.getWidth();
        const float py   = dbToY (pathDbWork[(size_t) i], minDb, plot);

        if (i == 0) path.startNewSubPath (px, py);
        else        path.lineTo (px, py);
    }

    return path;
}

//==============================================================================
void MeowSpectrumAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Châssis Gunpowder instantané (tuile de grain pré-générée -> zéro lag au resize !)
    MeowDraw::drawGunpowderChassisFast (g, getWidth(), getHeight());

    MeowDraw::drawScrew (g, 10.0f, 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, 10.0f);
    MeowDraw::drawScrew (g, 10.0f, (float) getHeight() - 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, (float) getHeight() - 10.0f);

    MeowDraw::drawRecessedPanel (g, rightPanelArea);
    MeowDraw::drawSectionHeader (g, rightPanelArea.withHeight (22).reduced (8, 3), "ANALYZER");
    MeowDraw::drawKnobLabel (g, slopeKnob,  "SLOPE",  true);
    MeowDraw::drawKnobLabel (g, smoothKnob, "SMOOTH", true);
    MeowDraw::drawKnobLabel (g, floorKnob,  "FLOOR",  true);

    g.setColour (MeowTheme::silkMuted);
    g.setFont (juce::FontOptions (8.2f, juce::Font::bold));
    g.drawText ("OUT", levelMeter.getX() - 4, levelMeter.getY() - 13, levelMeter.getWidth() + 8, 12, juce::Justification::centred);

    const auto glass = MeowDraw::drawCrtFrame (g, screenBounds);
    const auto plot  = getPlotArea();
    const auto hud   = getHudArea();

    const juce::Colour pri       = MeowTheme::primary();
    const juce::Colour priBright = MeowTheme::primaryBright();
    const juce::Colour priDeep   = MeowTheme::primaryDeep();
    const juce::Colour sec       = MeowTheme::secondary();
    const juce::Colour secHot    = MeowTheme::secondaryHot();
    const juce::Colour core      = MeowTheme::traceCore();
    const juce::Colour colA      = MeowTheme::specTraceA();
    const juce::Colour colB      = MeowTheme::specTraceB();

    const double sr         = juce::jmax (44100.0, audioProcessor.getCurrentSampleRate());
    const float  slope      = (float) slopeKnob.getValue();
    const float  smoothNorm = juce::jlimit (0.0f, 1.0f, (float) smoothKnob.getValue() * 0.01f);
    const float  minDb      = (float) floorKnob.getValue();
    const juce::String modeTxt = (displayMode == DisplayMode::Stereo)    ? "STEREO (L+R)"
                               : (displayMode == DisplayMode::LeftRight) ? "LEFT / RIGHT"
                                                                         : "MID / SIDE";

    {
        auto header = glass.withHeight (20.0f).reduced (10.0f, 2.0f);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::bold));
        g.setColour (freezeBtn.getToggleState() ? sec : priBright);
        g.drawText (freezeBtn.getToggleState() ? "FROZEN" : "LIVE 60HZ", header.toNearestInt(), juce::Justification::centredLeft, false);

        g.setColour (MeowTheme::silkText.withAlpha (0.88f));
        g.drawText ("REAL-TIME FFT SPECTRUM", header.toNearestInt(), juce::Justification::centred, false);

        g.setColour (MeowTheme::silkMuted);
        g.drawText ("4096 PTS | HANN", header.toNearestInt(), juce::Justification::centredRight, false);
    }

    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.toNearestInt());

        const float freqs[] = { 30.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 15000.0f };
        const char* names[] = { "30",  "50",  "100",  "200",  "500",  "1k",    "2k",    "5k",    "10k",    "15k" };

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::plain));
        for (int i = 0; i < 10; ++i)
        {
            const float x = freqToX (freqs[i], plot);
            g.setColour (MeowTheme::screenGrid);
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (MeowTheme::silkMuted.withAlpha (0.68f));
            g.drawText (names[i], juce::roundToInt (x) - 16, juce::roundToInt (plot.getBottom()) - 13, 32, 12, juce::Justification::centred);
        }

        for (int db = 0; db >= (int) minDb + 10; db -= 12)
        {
            const float y = dbToY ((float) db, minDb, plot);
            g.setColour (db == 0 ? MeowTheme::screenGridMain : MeowTheme::screenGrid);
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            g.setColour (MeowTheme::silkMuted.withAlpha (0.58f));
            g.drawText (juce::String (db), juce::roundToInt (plot.getX()) + 3, juce::roundToInt (y) - 6, 28, 12, juce::Justification::centredLeft);
        }

        auto pathA = buildSpectrumPath (smoothedA, plot, sr, slope, minDb, smoothNorm);

        if (displayMode == DisplayMode::Stereo)
        {
            // Mode STEREO : signature lumineuse complète du thème actif
            juce::Path fillA (pathA);
            fillA.lineTo (plot.getRight(), plot.getBottom());
            fillA.lineTo (plot.getX(),     plot.getBottom());
            fillA.closeSubPath();

            juce::ColourGradient gradA (sec.withAlpha (0.28f),     plot.getX(), plot.getY(),
                                        priDeep.withAlpha (0.03f), plot.getX(), plot.getBottom(), false);
            gradA.addColour (0.40, pri.withAlpha (0.24f));
            g.setGradientFill (gradA);
            g.fillPath (fillA);

            g.setColour (pri.withAlpha (0.28f));
            g.strokePath (pathA, juce::PathStrokeType (5.8f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (sec.withAlpha (0.55f));
            g.strokePath (pathA, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (core);
            g.strokePath (pathA, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (peakBtn.getToggleState())
            {
                auto peakPath = buildSpectrumPath (peakHoldA, plot, sr, slope, minDb, smoothNorm * 0.55f);
                g.setColour (core.withAlpha (0.42f));
                g.strokePath (peakPath, juce::PathStrokeType (1.0f));
            }
        }
        else
        {
            // Modes LEFT/RIGHT et MID/SIDE : 2 couleurs franches, très contrastées et lisibles !
            // Plus de blanc + jaune qui se confondent !
            auto pathB = buildSpectrumPath (smoothedB, plot, sr, slope, minDb, smoothNorm);

            // Remplissage léger courbe A (Left ou Mid)
            juce::Path fillA (pathA);
            fillA.lineTo (plot.getRight(), plot.getBottom());
            fillA.lineTo (plot.getX(),     plot.getBottom());
            fillA.closeSubPath();
            juce::ColourGradient gradA (colA.withAlpha (0.22f), plot.getX(), plot.getY(),
                                        colA.withAlpha (0.02f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill (gradA);
            g.fillPath (fillA);

            // Remplissage léger courbe B (Right ou Side)
            juce::Path fillB (pathB);
            fillB.lineTo (plot.getRight(), plot.getBottom());
            fillB.lineTo (plot.getX(),     plot.getBottom());
            fillB.closeSubPath();
            juce::ColourGradient gradB (colB.withAlpha (0.18f), plot.getX(), plot.getY(),
                                        colB.withAlpha (0.02f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill (gradB);
            g.fillPath (fillB);

            // Tracés nets, fins et immédiatement distinguables
            g.setColour (colA.withAlpha (0.26f));
            g.strokePath (pathA, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (colA);
            g.strokePath (pathA, juce::PathStrokeType (1.75f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            g.setColour (colB.withAlpha (0.24f));
            g.strokePath (pathB, juce::PathStrokeType (4.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (colB);
            g.strokePath (pathB, juce::PathStrokeType (1.70f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            if (peakBtn.getToggleState())
            {
                auto peakPathA = buildSpectrumPath (peakHoldA, plot, sr, slope, minDb, smoothNorm * 0.55f);
                auto peakPathB = buildSpectrumPath (peakHoldB, plot, sr, slope, minDb, smoothNorm * 0.55f);
                g.setColour (colA.withAlpha (0.38f));
                g.strokePath (peakPathA, juce::PathStrokeType (0.95f));
                g.setColour (colB.withAlpha (0.38f));
                g.strokePath (peakPathB, juce::PathStrokeType (0.95f));
            }

            // Légende couleur intégrée en haut à droite de la zone de tracé
            const juce::String lblA = (displayMode == DisplayMode::LeftRight) ? "LEFT"  : "MID";
            const juce::String lblB = (displayMode == DisplayMode::LeftRight) ? "RIGHT" : "SIDE";
            auto legend = juce::Rectangle<float> (plot.getRight() - 148.0f, plot.getY() + 6.0f, 142.0f, 22.0f);
            g.setColour (juce::Colour (0xd807080c));
            g.fillRoundedRectangle (legend, 4.0f);
            g.setColour (MeowTheme::hairline);
            g.drawRoundedRectangle (legend, 4.0f, 0.85f);

            const float cy = legend.getCentreY();
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.2f, juce::Font::bold));

            g.setColour (colA);
            g.fillEllipse (legend.getX() + 10.0f, cy - 3.5f, 7.0f, 7.0f);
            g.drawText (lblA, juce::roundToInt (legend.getX() + 21.0f), juce::roundToInt (legend.getY()), 46, (int) legend.getHeight(), juce::Justification::centredLeft, false);

            g.setColour (colB);
            g.fillEllipse (legend.getX() + 74.0f, cy - 3.5f, 7.0f, 7.0f);
            g.drawText (lblB, juce::roundToInt (legend.getX() + 85.0f), juce::roundToInt (legend.getY()), 50, (int) legend.getHeight(), juce::Justification::centredLeft, false);
        }

        if (dominantFreqHz >= 25.0f)
        {
            float adjDb = dominantDb;
            if (slope != 0.0f) adjDb += slope * std::log2 (dominantFreqHz / 1000.0f);
            const float dx = freqToX (dominantFreqHz, plot);
            const float dy = dbToY (adjDb, minDb, plot);

            g.setColour (sec.withAlpha (0.32f));
            g.fillEllipse (dx - 8.5f, dy - 8.5f, 17.0f, 17.0f);
            g.setColour (core);
            g.drawEllipse (dx - 3.8f, dy - 3.8f, 7.6f, 7.6f, 1.3f);
        }

        if (mouseInsidePlot && plot.contains (mousePos))
        {
            g.setColour (core.withAlpha (0.28f));
            g.drawVerticalLine   (juce::roundToInt (mousePos.x), plot.getY(), plot.getBottom());
            g.drawHorizontalLine (juce::roundToInt (mousePos.y), plot.getX(), plot.getRight());

            const float fHz = xToFreq (mousePos.x, plot);
            const float dB  = yToDb   (mousePos.y, minDb, plot);
            const juce::String fStr = (fHz >= 1000.0f)
                ? juce::String (fHz / 1000.0f, 2) + " kHz"
                : juce::String (juce::roundToInt (fHz)) + " Hz";
            const juce::String info = fStr + " (" + freqToNoteName (fHz) + ")  " + juce::String (dB, 1) + " dB";

            const float bx = juce::jlimit (plot.getX() + 6.0f, plot.getRight() - 186.0f, mousePos.x + 12.0f);
            const float by = juce::jlimit (plot.getY() + 6.0f, plot.getBottom() - 32.0f, mousePos.y - 26.0f);
            auto tip = juce::Rectangle<float> (bx, by, 180.0f, 22.0f);

            g.setColour (juce::Colour (0xe608090c));
            g.fillRoundedRectangle (tip, 3.0f);
            g.setColour (pri.withAlpha (0.72f));
            g.drawRoundedRectangle (tip, 3.0f, 1.0f);

            g.setColour (core);
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.8f, juce::Font::bold));
            g.drawText (info, tip.toNearestInt(), juce::Justification::centred, false);
        }
    }

    {
        const juce::String peakStr = (dominantFreqHz >= 25.0f)
            ? ((dominantFreqHz >= 1000.0f ? juce::String (dominantFreqHz / 1000.0f, 2) + " kHz"
                                          : juce::String (juce::roundToInt (dominantFreqHz)) + " Hz")
               + " (" + freqToNoteName (dominantFreqHz) + ")")
            : "--";

        const std::array<std::pair<juce::String, juce::String>, 4> cells {{
            { "MODE",  modeTxt },
            { "SLOPE", "+" + juce::String (slope, 1) + " dB/oct" },
            { "FLOOR", juce::String (juce::roundToInt (minDb)) + " dB" },
            { "PEAK",  peakStr }
        }};

        const float gap = 5.0f;
        const float cellW = (hud.getWidth() - gap * 3.0f) / 4.0f;
        for (int i = 0; i < 4; ++i)
        {
            auto c = juce::Rectangle<float> (hud.getX() + (float) i * (cellW + gap), hud.getY(), cellW, hud.getHeight());
            const bool hi = (i == 3 && dominantFreqHz >= 25.0f);
            g.setColour (i == 3 ? MeowTheme::hudAccentBg() : MeowTheme::hudCellDark);
            g.fillRoundedRectangle (c, 3.0f);
            g.setColour (hi ? pri.withAlpha (0.55f) : MeowTheme::hairline);
            g.drawRoundedRectangle (c, 3.0f, 0.8f);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.6f, juce::Font::plain));
            g.setColour (MeowTheme::silkMuted);
            g.drawText (cells[(size_t) i].first, c.reduced (7.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, false);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::bold));
            g.setColour (i == 3 ? secHot : MeowTheme::silkBright);
            g.drawText (cells[(size_t) i].second, c.reduced (7.0f, 0.0f).toNearestInt(), juce::Justification::centredRight, false);
        }
    }

    MeowDraw::drawCrtOverlay (g, glass);

    MeowDraw::drawCenteredFooter (g, footerArea,
                                  modeTxt + (freezeBtn.getToggleState() ? " | FROZEN" : " | FFT 4096"),
                                  "MEOW SPECTRUM", false);
}

void MeowSpectrumAudioProcessorEditor::mouseMove (const juce::MouseEvent& e)
{
    mousePos = e.position;
    mouseInsidePlot = getPlotArea().contains (mousePos);
    if (mouseInsidePlot)
        repaint (screenBounds);
}

void MeowSpectrumAudioProcessorEditor::mouseExit (const juce::MouseEvent&)
{
    if (mouseInsidePlot) { mouseInsidePlot = false; repaint (screenBounds); }
}
