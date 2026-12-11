/*
  ==============================================================================

    PluginEditor.cpp  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW EQ (v3)

    Dimensions de base : 1080 × 660 px (redimensionnable fluide par les coins).
      - Barre supérieure : Presets par dossiers + BYPASS + Thème Couleur +
                           PHASE CORRECTION / PHASE VIEW / ANALYZER
      - Grand écran moderne encastré + panneau Output 3D à droite
      - Panneau bas gauche : LOW CUT & HIGH CUT (6/12/24/36/48 dB/oct, OFF par défaut)
      - Panneau bas droite : 5 bandes EQ (ON/OFF 3D, forme, Gain, Freq, Q)
      - Barre de pied : statut | "MEOW EQ" centré | tête de chat vectorielle

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// 1) ÉCRAN MODERNE INTERACTIF DE MEOW EQ
//==============================================================================
MeowEqCrtScreen::MeowEqCrtScreen (MeowEqAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    rtaTargetDb.fill (-110.0f);
    rtaSmoothed.fill (-110.0f);
    cachedBandFreq.fill (-1.0f);
    cachedBandGain.fill (-999.0f);
    cachedBandQ.fill (-1.0f);
    cachedBandType.fill (-1);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

void MeowEqCrtScreen::setSelectedBand (int idx)
{
    selectedBand = juce::jlimit (0, EqParamIDs::numEqBands - 1, idx);
    repaint();
}

juce::Rectangle<float> MeowEqCrtScreen::getGlassArea() const { return getLocalBounds().toFloat().reduced (7.5f); }

juce::Rectangle<float> MeowEqCrtScreen::getPlotArea() const
{
    return getGlassArea().withTrimmedTop (22.0f).withTrimmedBottom (6.0f).reduced (10.0f, 5.0f);
}

float MeowEqCrtScreen::freqToX (float freq, const juce::Rectangle<float>& plot)
{
    const float clamped = juce::jlimit (20.0f, 20000.0f, freq);
    return plot.getX() + (std::log10 (clamped / 20.0f) / 3.0f) * plot.getWidth();
}

float MeowEqCrtScreen::xToFreq (float x, const juce::Rectangle<float>& plot)
{
    const float norm = juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth()));
    return 20.0f * std::pow (10.0f, norm * 3.0f);
}

float MeowEqCrtScreen::dbToY (float db, const juce::Rectangle<float>& plot)
{
    const float clamped = juce::jlimit (-18.0f, 18.0f, db);
    return plot.getY() + (1.0f - (clamped + 18.0f) / 36.0f) * plot.getHeight();
}

float MeowEqCrtScreen::yToDb (float y, const juce::Rectangle<float>& plot)
{
    const float norm = juce::jlimit (0.0f, 1.0f, (y - plot.getY()) / juce::jmax (1.0f, plot.getHeight()));
    return (1.0f - norm) * 36.0f - 18.0f;
}

float MeowEqCrtScreen::qToVisualDb (float q) noexcept
{
    const float safeQ = juce::jlimit (0.30f, 10.0f, q);
    return juce::jlimit (-6.0f, 12.0f, 10.45f * std::log10 (safeQ / 0.70710678f));
}

float MeowEqCrtScreen::visualDbToQ (float db) noexcept
{
    const float clampedDb = juce::jlimit (-6.0f, 12.0f, db);
    return juce::jlimit (0.30f, 10.0f, 0.70710678f * std::pow (10.0f, clampedDb / 10.45f));
}

juce::Point<float> MeowEqCrtScreen::getHandlePosition (int h, const juce::Rectangle<float>& plot) const
{
    if (h == handleLowCut)
    {
        const bool isOn = processor.apvts.getRawParameterValue (EqParamIDs::lowCutOn)->load() > 0.5f;
        if (! isOn)
            return { plot.getX() + 14.0f, dbToY (0.0f, plot) };
        const float freq  = processor.apvts.getRawParameterValue (EqParamIDs::lowCutFreq)->load();
        const float q     = processor.apvts.getRawParameterValue (EqParamIDs::lowCutQ)->load();
        const int   slope = (int) processor.apvts.getRawParameterValue (EqParamIDs::lowCutSlope)->load();
        const float visDb = EqParamIDs::slopeUsesQ (slope) ? qToVisualDb (q) : 0.0f;
        return { freqToX (freq, plot), dbToY (visDb, plot) };
    }

    if (h == handleHighCut)
    {
        const bool isOn = processor.apvts.getRawParameterValue (EqParamIDs::highCutOn)->load() > 0.5f;
        if (! isOn)
            return { plot.getRight() - 14.0f, dbToY (0.0f, plot) };
        const float freq  = processor.apvts.getRawParameterValue (EqParamIDs::highCutFreq)->load();
        const float q     = processor.apvts.getRawParameterValue (EqParamIDs::highCutQ)->load();
        const int   slope = (int) processor.apvts.getRawParameterValue (EqParamIDs::highCutSlope)->load();
        const float visDb = EqParamIDs::slopeUsesQ (slope) ? qToVisualDb (q) : 0.0f;
        return { freqToX (freq, plot), dbToY (visDb, plot) };
    }

    const auto& spec    = EqParamIDs::bands[(size_t) juce::jlimit (0, EqParamIDs::numEqBands - 1, h)];
    const float freq    = processor.apvts.getRawParameterValue (spec.freqId)->load();
    const float gainDb  = processor.apvts.getRawParameterValue (spec.gainId)->load();
    const int   typeIdx = (int) processor.apvts.getRawParameterValue (spec.typeId)->load();
    const float visualDb = EqParamIDs::bandTypeUsesGain (typeIdx) ? gainDb : 0.0f;
    return { freqToX (freq, plot), dbToY (visualDb, plot) };
}

juce::Rectangle<float> MeowEqCrtScreen::getHoverPillRect (int h, const juce::Rectangle<float>& plot, bool& flippedBelow) const
{
    const auto pos = getHandlePosition (h, plot);
    const float pillW = isCutHandle (h) ? 86.0f : 54.0f;
    constexpr float pillH = 24.0f;
    constexpr float gap   = 13.0f;

    flippedBelow = (pos.y - gap - pillH < plot.getY() + 3.0f);
    float px = pos.x - pillW * 0.5f;
    float py = flippedBelow ? (pos.y + gap) : (pos.y - gap - pillH);

    px = juce::jlimit (plot.getX() + 3.0f, plot.getRight() - pillW - 3.0f, px);
    py = juce::jlimit (plot.getY() + 3.0f, plot.getBottom() - pillH - 3.0f, py);
    return { px, py, pillW, pillH };
}

juce::Rectangle<float> MeowEqCrtScreen::getHoverPowerRect (int h, const juce::Rectangle<float>& plot) const
{
    bool flipped = false;
    auto pill = getHoverPillRect (h, plot, flipped).reduced (3.0f, 2.5f);
    return pill.withWidth (23.0f);
}

juce::Rectangle<float> MeowEqCrtScreen::getHoverSoloRect (int h, const juce::Rectangle<float>& plot) const
{
    bool flipped = false;
    auto pill = getHoverPillRect (h, plot, flipped).reduced (3.0f, 2.5f);
    if (isCutHandle (h))
        return { pill.getX() + 25.0f, pill.getY(), 23.0f, pill.getHeight() };
    return pill.withTrimmedLeft (pill.getWidth() - 23.0f);
}

juce::Rectangle<float> MeowEqCrtScreen::getHoverSlopeRect (int h, const juce::Rectangle<float>& plot) const
{
    if (! isCutHandle (h)) return {};
    bool flipped = false;
    auto pill = getHoverPillRect (h, plot, flipped).reduced (3.0f, 2.5f);
    return { pill.getX() + 50.0f, pill.getY(), pill.getWidth() - 50.0f, pill.getHeight() };
}

juce::Rectangle<float> MeowEqCrtScreen::getSoloHeaderBadgeRect() const
{
    auto header = getGlassArea().withHeight (20.0f).reduced (10.0f, 2.0f);
    return { header.getX() + 74.0f, header.getY() + 0.5f, 84.0f, header.getHeight() - 1.0f };
}

bool MeowEqCrtScreen::isInHoverCorridor (int h, juce::Point<float> pos, const juce::Rectangle<float>& plot) const
{
    if (h < 0 || h >= numHandles) return false;
    const auto handle = getHandlePosition (h, plot);
    if (pos.getDistanceFrom (handle) <= 21.0f) return true;

    bool flipped = false;
    const auto pill = getHoverPillRect (h, plot, flipped);
    if (pill.expanded (5.0f, 4.0f).contains (pos)) return true;

    // Pont vertical doux entre le point et la pilule pour ne jamais perdre le survol en montant vers les boutons
    const float bridgeTop    = juce::jmin (handle.y - 10.0f, pill.getY());
    const float bridgeBottom = juce::jmax (handle.y + 10.0f, pill.getBottom());
    const float bridgeLeft   = juce::jmin (handle.x - 16.0f, pill.getX() - 2.0f);
    const float bridgeRight  = juce::jmax (handle.x + 16.0f, pill.getRight() + 2.0f);
    return juce::Rectangle<float> (bridgeLeft, bridgeTop, bridgeRight - bridgeLeft, bridgeBottom - bridgeTop).contains (pos);
}

void MeowEqCrtScreen::toggleHandleEnabled (int h)
{
    if (h < 0 || h >= numHandles) return;
    const juce::String onId = (h == handleLowCut)  ? EqParamIDs::lowCutOn
                            : (h == handleHighCut) ? EqParamIDs::highCutOn
                                                   : juce::String (EqParamIDs::bands[(size_t) h].onId);
    const bool isOn = processor.apvts.getRawParameterValue (onId)->load() > 0.5f;
    if (auto* p = processor.apvts.getParameter (onId))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (isOn ? 0.0f : 1.0f);
        p->endChangeGesture();
    }
    repaint();
}

void MeowEqCrtScreen::stepCutSlope (int h, int delta)
{
    if (! isCutHandle (h) || delta == 0) return;
    const juce::String slopeId = (h == handleLowCut) ? EqParamIDs::lowCutSlope : EqParamIDs::highCutSlope;
    const int cur  = (int) processor.apvts.getRawParameterValue (slopeId)->load();
    const int next = juce::jlimit (0, EqParamIDs::slopeChoices.size() - 1, cur + delta);
    if (next == cur) return;
    if (auto* p = processor.apvts.getParameter (slopeId))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) next));
        p->endChangeGesture();
    }
    repaint();
}

int MeowEqCrtScreen::findHandleAt (juce::Point<float> pos, const juce::Rectangle<float>& plot) const
{
    int best = -1;
    float bestScore = 20.0f;

    // 1) Vérifie les 5 bandes EQ en priorité normale
    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const float d = pos.getDistanceFrom (getHandlePosition (b, plot));
        if (d < bestScore) { bestScore = d; best = b; }
    }

    // 2) Vérifie les poignées LC et HC (rayon plus discret quand OFF sur le bord)
    for (int h : { handleLowCut, handleHighCut })
    {
        const bool isOn = processor.apvts.getRawParameterValue (h == handleLowCut ? EqParamIDs::lowCutOn : EqParamIDs::highCutOn)->load() > 0.5f;
        const float maxR = isOn ? 20.0f : 14.5f;
        const float d = pos.getDistanceFrom (getHandlePosition (h, plot));
        const float score = isOn ? d : (d + 3.0f); // Laisse la priorité aux bandes actives si superposées au bord OFF
        if (d < maxR && score < bestScore)
        {
            bestScore = score;
            best = h;
        }
    }

    return best;
}

void MeowEqCrtScreen::setParamActual (const juce::String& paramId, float value)
{
    if (auto* p = processor.apvts.getParameter (paramId))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}

void MeowEqCrtScreen::showBandContextMenu (int bandIdx, juce::Point<int> screenPos)
{
    const auto& spec = EqParamIDs::bands[(size_t) bandIdx];
    const int  currentType = (int) processor.apvts.getRawParameterValue (spec.typeId)->load();
    const bool isOn        = processor.apvts.getRawParameterValue (spec.onId)->load() > 0.5f;
    const bool isSoloed    = (processor.getSoloBand() == bandIdx);

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader (juce::String (spec.name));
    menu.addItem (100, isOn ? "Disable Band (OFF)" : "Enable Band (ON)", true, isOn);
    menu.addItem (101, isSoloed ? "Stop Solo" : "Solo Band", true, isSoloed);
    menu.addSeparator();
    for (int i = 0; i < EqParamIDs::bandTypeChoices.size(); ++i)
        menu.addItem (i + 1, EqParamIDs::bandTypeChoices[i], true, i == currentType);

    juce::Component::SafePointer<MeowEqCrtScreen> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (this)
                            .withTargetScreenArea (juce::Rectangle<int> (screenPos.x, screenPos.y, 1, 1)),
        [safeThis, bandIdx, typeId = juce::String (spec.typeId), onId = juce::String (spec.onId), isOn, isSoloed] (int chosen)
        {
            if (safeThis == nullptr) return;
            if (chosen == 100)
            {
                if (auto* p = safeThis->processor.apvts.getParameter (onId))
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (isOn ? 0.0f : 1.0f);
                    p->endChangeGesture();
                }
            }
            else if (chosen == 101)
            {
                safeThis->processor.setSoloBand (isSoloed ? -1 : bandIdx);
                safeThis->repaint();
            }
            else if (chosen >= 1 && chosen <= EqParamIDs::bandTypeChoices.size())
            {
                if (auto* p = safeThis->processor.apvts.getParameter (typeId))
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->convertTo0to1 ((float) (chosen - 1)));
                    p->endChangeGesture();
                }
            }
        });
}

void MeowEqCrtScreen::showCutContextMenu (int cutHandle, juce::Point<int> screenPos, bool slopesOnly)
{
    const bool isLow    = (cutHandle == handleLowCut);
    const juce::String onId    = isLow ? EqParamIDs::lowCutOn    : EqParamIDs::highCutOn;
    const juce::String qId     = isLow ? EqParamIDs::lowCutQ     : EqParamIDs::highCutQ;
    const juce::String slopeId = isLow ? EqParamIDs::lowCutSlope : EqParamIDs::highCutSlope;
    const bool isOn     = processor.apvts.getRawParameterValue (onId)->load() > 0.5f;
    const int  curSlope = (int) processor.apvts.getRawParameterValue (slopeId)->load();
    const bool isSoloed = (processor.getSoloBand() == cutHandle);

    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader (isLow ? "LOW CUT (PRO-Q 4)" : "HIGH CUT (PRO-Q 4)");

    if (! slopesOnly)
    {
        menu.addItem (100, isOn ? "Disable Filter (OFF)" : "Enable Filter (ON)", true, isOn);
        menu.addItem (101, isSoloed ? "Stop Solo" : "Solo Cut Region", true, isSoloed);
        menu.addItem (102, "Reset Q (Flat 0.71)", EqParamIDs::slopeUsesQ (curSlope), false);
        menu.addSeparator();
    }

    for (int i = 0; i < EqParamIDs::slopeChoices.size(); ++i)
    {
        const juce::String lbl = (i == EqParamIDs::slopeChoices.size() - 1)
            ? "Brickwall"
            : (EqParamIDs::slopeChoices[i] + "/oct");
        menu.addItem (i + 1, lbl, true, i == curSlope);
    }

    juce::Component::SafePointer<MeowEqCrtScreen> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (this)
                            .withTargetScreenArea (juce::Rectangle<int> (screenPos.x, screenPos.y, 1, 1)),
        [safeThis, cutHandle, onId, qId, slopeId, isOn, isSoloed] (int chosen)
        {
            if (safeThis == nullptr) return;
            if (chosen == 100)
            {
                if (auto* p = safeThis->processor.apvts.getParameter (onId))
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (isOn ? 0.0f : 1.0f);
                    p->endChangeGesture();
                }
            }
            else if (chosen == 101)
            {
                safeThis->processor.setSoloBand (isSoloed ? -1 : cutHandle);
                safeThis->repaint();
            }
            else if (chosen == 102)
            {
                if (auto* p = safeThis->processor.apvts.getParameter (qId))
                {
                    p->beginChangeGesture();
                    p->setValueNotifyingHost (p->convertTo0to1 (0.71f));
                    p->endChangeGesture();
                }
            }
            else if (chosen >= 1 && chosen <= EqParamIDs::slopeChoices.size())
            {
                if (! isOn)
                {
                    if (auto* pon = safeThis->processor.apvts.getParameter (onId))
                    {
                        pon->beginChangeGesture();
                        pon->setValueNotifyingHost (1.0f);
                        pon->endChangeGesture();
                    }
                }
                if (auto* ps = safeThis->processor.apvts.getParameter (slopeId))
                {
                    ps->beginChangeGesture();
                    ps->setValueNotifyingHost (ps->convertTo0to1 ((float) (chosen - 1)));
                    ps->endChangeGesture();
                }
            }
        });
}

bool MeowEqCrtScreen::hasParametersChanged() const noexcept
{
    if (curveCacheDirty || processor.getSoloBand() != lastPaintedSoloBand) return true;
    const bool  eqAct   = processor.apvts.getRawParameterValue (EqParamIDs::eqIn)->load() > 0.5f;
    const bool  zeroLat = processor.apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() > 0.5f;
    const bool  lcOn    = processor.apvts.getRawParameterValue (EqParamIDs::lowCutOn)->load() > 0.5f;
    const float lcFreq  = processor.apvts.getRawParameterValue (EqParamIDs::lowCutFreq)->load();
    const float lcQ     = processor.apvts.getRawParameterValue (EqParamIDs::lowCutQ)->load();
    const int   lcSlope = (int) processor.apvts.getRawParameterValue (EqParamIDs::lowCutSlope)->load();
    const bool  hcOn    = processor.apvts.getRawParameterValue (EqParamIDs::highCutOn)->load() > 0.5f;
    const float hcFreq  = processor.apvts.getRawParameterValue (EqParamIDs::highCutFreq)->load();
    const float hcQ     = processor.apvts.getRawParameterValue (EqParamIDs::highCutQ)->load();
    const int   hcSlope = (int) processor.apvts.getRawParameterValue (EqParamIDs::highCutSlope)->load();

    if (eqAct != cachedEqActive || zeroLat != cachedZeroLat
        || lcOn != cachedLcOn || lcFreq != cachedLcFreq || lcQ != cachedLcQ || lcSlope != cachedLcSlope
        || hcOn != cachedHcOn || hcFreq != cachedHcFreq || hcQ != cachedHcQ || hcSlope != cachedHcSlope)
        return true;

    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const auto& spec = EqParamIDs::bands[(size_t) b];
        if ((processor.apvts.getRawParameterValue (spec.onId)->load() > 0.5f) != cachedBandOn[(size_t) b]
            || processor.apvts.getRawParameterValue (spec.freqId)->load() != cachedBandFreq[(size_t) b]
            || processor.apvts.getRawParameterValue (spec.gainId)->load() != cachedBandGain[(size_t) b]
            || processor.apvts.getRawParameterValue (spec.qId)->load() != cachedBandQ[(size_t) b]
            || (int) processor.apvts.getRawParameterValue (spec.typeId)->load() != cachedBandType[(size_t) b])
            return true;
    }
    return false;
}

bool MeowEqCrtScreen::feedAudioSamples (const float* monoSamples, int count)
{
    const bool hasNewAudio = (monoSamples != nullptr && count > 0);
    if (hasNewAudio)
    {
        rtaIdleFrames = 0;
        for (int i = 0; i < count; ++i)
        {
            rtaRing[(size_t) rtaWritePos] = monoSamples[i];
            rtaWritePos = (rtaWritePos + 1) & (rtaSize - 1);
        }
    }
    else
    {
        ++rtaIdleFrames;
    }

    if (! showRtaSpectrum) return false;

    // 1) Met à jour la cible FFT uniquement quand un nouveau bloc audio arrive (4096 pts Hann)
    if (hasNewAudio)
    {
        std::fill (rtaBuf.begin(), rtaBuf.end(), 0.0f);
        for (int i = 0; i < rtaSize; ++i)
            rtaBuf[(size_t) i] = rtaRing[(size_t) ((rtaWritePos + i) & (rtaSize - 1))];

        rtaWindow.multiplyWithWindowingTable (rtaBuf.data(), (size_t) rtaSize);
        rtaFft.performFrequencyOnlyForwardTransform (rtaBuf.data());

        const float scale = 2.0f / (float) rtaSize;
        for (int k = 0; k < rtaBins; ++k)
            rtaTargetDb[(size_t) k] = MeowDsp::fastGainToDb (rtaBuf[(size_t) k] * scale, -110.0f);
    }
    else if (rtaIdleFrames >= 12)
    {
        // Lecture vraiment arrêtée (> 200 ms sans audio) -> cible redescend doucement à -110 dB
        rtaTargetDb.fill (-110.0f);
    }

    // 2) Interpolation continue à 60 FPS réels (Pro-Q 4 : attaque vive + descente fluide ~27 dB/s)
    bool anyActive = false;
    for (int k = 1; k < rtaBins; ++k)
    {
        const float target = rtaTargetDb[(size_t) k];
        const float prev   = rtaSmoothed[(size_t) k];
        float next = prev;

        if (target > prev)
            next = prev + (target - prev) * 0.52f; // Attaque vive pour voir chaque pic/résonance
        else
            next = juce::jmax (target, prev - 0.45f); // Descente régulière ~27 dB/s à 60 FPS

        if (next < -109.5f) next = -110.0f;
        rtaSmoothed[(size_t) k] = next;

        if (next > -108.0f || std::abs (next - prev) > 0.01f)
            anyActive = true;
    }

    return anyActive;
}

void MeowEqCrtScreen::mouseMove (const juce::MouseEvent& e)
{
    const auto plot = getPlotArea();
    const bool soloActive = (processor.getSoloBand() >= 0);
    const bool overSoloBadge = soloActive && getSoloHeaderBadgeRect().contains (e.position);

    int newHoveredBand = -1;
    int newPillBtn     = 0;

    if (! overSoloBadge)
    {
        // Si une pilule est déjà ouverte, vérifie d'abord si la souris est sur un de ses boutons
        if (hoveredBand >= 0 && isInHoverCorridor (hoveredBand, e.position, plot))
        {
            newHoveredBand = hoveredBand;
            if (getHoverPowerRect (hoveredBand, plot).expanded (1.5f).contains (e.position))
                newPillBtn = 1;
            else if (getHoverSoloRect (hoveredBand, plot).expanded (1.5f).contains (e.position))
                newPillBtn = 2;
            else if (isCutHandle (hoveredBand) && getHoverSlopeRect (hoveredBand, plot).expanded (1.5f).contains (e.position))
                newPillBtn = 3;
            else
            {
                // Si la souris touche directement un AUTRE point plus proche, bascule vers cet autre point
                const int directHit = findHandleAt (e.position, plot);
                if (directHit >= 0 && directHit != hoveredBand)
                    newHoveredBand = directHit;
            }
        }
        else
        {
            newHoveredBand = findHandleAt (e.position, plot);
        }
    }

    if (newHoveredBand != hoveredBand || newPillBtn != hoveredPillBtn || overSoloBadge != hoveredSoloBadge)
    {
        hoveredBand      = newHoveredBand;
        hoveredPillBtn   = newPillBtn;
        hoveredSoloBadge = overSoloBadge;
        setMouseCursor ((hoveredBand >= 0 || hoveredSoloBadge) ? juce::MouseCursor::PointingHandCursor
                                                               : juce::MouseCursor::CrosshairCursor);
        repaint();
    }
}

void MeowEqCrtScreen::mouseExit (const juce::MouseEvent&)
{
    if (draggedBand < 0 && soloPressBand < 0 && (hoveredBand >= 0 || hoveredPillBtn != 0 || hoveredSoloBadge))
    {
        hoveredBand      = -1;
        hoveredPillBtn   = 0;
        hoveredSoloBadge = false;
        repaint();
    }
}

void MeowEqCrtScreen::mouseDown (const juce::MouseEvent& e)
{
    // 1) Clic sur le badge "SOLO" dans l'en-tête -> coupe le Solo immédiatement
    if (processor.getSoloBand() >= 0 && getSoloHeaderBadgeRect().contains (e.position))
    {
        processor.setSoloBand (-1);
        hoveredSoloBadge = false;
        repaint();
        return;
    }

    const auto plot = getPlotArea();

    // 2) Clic sur la mini-pilule flottante (Power ON/OFF, Solo Casque, ou Pente pour LC/HC)
    if (hoveredBand >= 0 && ! e.mods.isRightButtonDown() && ! e.mods.isPopupMenu())
    {
        if (getHoverPowerRect (hoveredBand, plot).expanded (1.5f).contains (e.position))
        {
            if (! isCutHandle (hoveredBand))
            {
                selectedBand = hoveredBand;
                if (onBandSelected) onBandSelected (hoveredBand);
            }
            toggleHandleEnabled (hoveredBand);
            return;
        }

        if (getHoverSoloRect (hoveredBand, plot).expanded (1.5f).contains (e.position))
        {
            if (! isCutHandle (hoveredBand))
            {
                selectedBand = hoveredBand;
                if (onBandSelected) onBandSelected (hoveredBand);
            }

            soloPressBand        = hoveredBand;
            soloPressStartMs     = juce::Time::getMillisecondCounter();
            soloPressPos         = e.position;
            soloPressWasActive   = (processor.getSoloBand() == hoveredBand);
            releaseSoloOnMouseUp = false;

            if (soloPressWasActive)
                processor.setSoloBand (-1);
            else
                processor.setSoloBand (hoveredBand);

            repaint();
            return;
        }

        if (isCutHandle (hoveredBand) && getHoverSlopeRect (hoveredBand, plot).expanded (1.5f).contains (e.position))
        {
            const auto slopeScr = localAreaToGlobal (getHoverSlopeRect (hoveredBand, plot).toNearestInt());
            showCutContextMenu (hoveredBand, { slopeScr.getX(), slopeScr.getBottom() + 2 }, true);
            return;
        }
    }

    // 3) Interaction directe sur un point (Bandes 1-5 OU Low Cut / High Cut !)
    const int hit = findHandleAt (e.position, plot);
    if (hit < 0) return;

    if (! isCutHandle (hit))
    {
        selectedBand = hit;
        if (onBandSelected) onBandSelected (hit);
    }

    if (e.mods.isRightButtonDown() || e.mods.isPopupMenu())
    {
        if (isCutHandle (hit))
            showCutContextMenu (hit, e.getScreenPosition(), false);
        else
            showBandContextMenu (hit, e.getScreenPosition());
        return;
    }

    draggedBand = hit;
    lastDragPos = e.position;
    draggingGainGesture = false;
    draggingQGesture    = false;

    if (isCutHandle (hit))
    {
        const bool isLow = (hit == handleLowCut);
        const juce::String onId    = isLow ? EqParamIDs::lowCutOn    : EqParamIDs::highCutOn;
        const juce::String freqId  = isLow ? EqParamIDs::lowCutFreq  : EqParamIDs::highCutFreq;
        const juce::String qId     = isLow ? EqParamIDs::lowCutQ     : EqParamIDs::highCutQ;
        const juce::String slopeId = isLow ? EqParamIDs::lowCutSlope : EqParamIDs::highCutSlope;

        const bool wasOn = processor.apvts.getRawParameterValue (onId)->load() > 0.5f;
        const int  slope = (int) processor.apvts.getRawParameterValue (slopeId)->load();
        draggingQGesture = EqParamIDs::slopeUsesQ (slope);

        if (! wasOn)
        {
            // Tirer depuis le bord OFF active immédiatement le Low Cut / High Cut façon Pro-Q 4 !
            if (auto* pon = processor.apvts.getParameter (onId))
            {
                pon->beginChangeGesture();
                pon->setValueNotifyingHost (1.0f);
                pon->endChangeGesture();
            }
            dragOffset = { 0.0f, 0.0f };
            dragFreqHz = juce::jlimit (20.0f, 20000.0f, xToFreq (e.position.x, plot));
            dragCutQ   = 0.71f;
            if (auto* pf = processor.apvts.getParameter (freqId)) pf->beginChangeGesture();
            if (draggingQGesture)
                if (auto* pq = processor.apvts.getParameter (qId)) pq->beginChangeGesture();
            setParamActual (freqId, dragFreqHz);
            if (draggingQGesture) setParamActual (qId, dragCutQ);
        }
        else
        {
            const auto handlePos = getHandlePosition (hit, plot);
            dragOffset = handlePos - e.position;
            dragFreqHz = processor.apvts.getRawParameterValue (freqId)->load();
            dragCutQ   = processor.apvts.getRawParameterValue (qId)->load();
            if (auto* pf = processor.apvts.getParameter (freqId)) pf->beginChangeGesture();
            if (draggingQGesture)
                if (auto* pq = processor.apvts.getParameter (qId)) pq->beginChangeGesture();
        }
        repaint();
        return;
    }

    const auto& spec     = EqParamIDs::bands[(size_t) hit];
    const auto handlePos = getHandlePosition (hit, plot);

    dragOffset  = handlePos - e.position;
    dragFreqHz  = processor.apvts.getRawParameterValue (spec.freqId)->load();
    dragGainDb  = processor.apvts.getRawParameterValue (spec.gainId)->load();

    if (processor.apvts.getRawParameterValue (spec.onId)->load() < 0.5f)
    {
        if (auto* pon = processor.apvts.getParameter (spec.onId))
        {
            pon->beginChangeGesture();
            pon->setValueNotifyingHost (1.0f);
            pon->endChangeGesture();
        }
    }

    const int typeIdx = (int) processor.apvts.getRawParameterValue (spec.typeId)->load();
    draggingGainGesture = EqParamIDs::bandTypeUsesGain (typeIdx);

    if (auto* pf = processor.apvts.getParameter (spec.freqId)) pf->beginChangeGesture();
    if (draggingGainGesture)
        if (auto* pg = processor.apvts.getParameter (spec.gainId)) pg->beginChangeGesture();

    repaint();
}

void MeowEqCrtScreen::mouseDrag (const juce::MouseEvent& e)
{
    // Maintien sur le bouton Solo + glisser -> balayage instantané du point en Solo façon Pro-Q 4 !
    if (soloPressBand >= 0 && ! soloPressWasActive && draggedBand < 0)
    {
        if (e.position.getDistanceFrom (soloPressPos) > 5.0f)
        {
            const auto plot      = getPlotArea();
            draggedBand          = soloPressBand;
            releaseSoloOnMouseUp = true;
            lastDragPos          = e.position;
            draggingGainGesture  = false;
            draggingQGesture     = false;

            if (isCutHandle (draggedBand))
            {
                const bool isLow = (draggedBand == handleLowCut);
                const juce::String onId    = isLow ? EqParamIDs::lowCutOn    : EqParamIDs::highCutOn;
                const juce::String freqId  = isLow ? EqParamIDs::lowCutFreq  : EqParamIDs::highCutFreq;
                const juce::String qId     = isLow ? EqParamIDs::lowCutQ     : EqParamIDs::highCutQ;
                const juce::String slopeId = isLow ? EqParamIDs::lowCutSlope : EqParamIDs::highCutSlope;
                const bool wasOn = processor.apvts.getRawParameterValue (onId)->load() > 0.5f;
                draggingQGesture = EqParamIDs::slopeUsesQ ((int) processor.apvts.getRawParameterValue (slopeId)->load());

                if (! wasOn)
                {
                    // Active le filtre si l'utilisateur balaye LC/HC en Solo depuis le bord OFF
                    if (auto* pon = processor.apvts.getParameter (onId))
                    {
                        pon->beginChangeGesture();
                        pon->setValueNotifyingHost (1.0f);
                        pon->endChangeGesture();
                    }
                    dragOffset = { 0.0f, 0.0f };
                    dragFreqHz = juce::jlimit (20.0f, 20000.0f, xToFreq (e.position.x, plot));
                    dragCutQ   = 0.71f;
                }
                else
                {
                    const auto handlePos = getHandlePosition (draggedBand, plot);
                    dragOffset = handlePos - e.position;
                    dragFreqHz = processor.apvts.getRawParameterValue (freqId)->load();
                    dragCutQ   = processor.apvts.getRawParameterValue (qId)->load();
                }

                if (auto* pf = processor.apvts.getParameter (freqId)) pf->beginChangeGesture();
                if (draggingQGesture)
                    if (auto* pq = processor.apvts.getParameter (qId)) pq->beginChangeGesture();
            }
            else
            {
                const auto& spec     = EqParamIDs::bands[(size_t) draggedBand];
                const auto handlePos = getHandlePosition (draggedBand, plot);
                dragOffset  = handlePos - e.position;
                dragFreqHz  = processor.apvts.getRawParameterValue (spec.freqId)->load();
                dragGainDb  = processor.apvts.getRawParameterValue (spec.gainId)->load();
                const int typeIdx = (int) processor.apvts.getRawParameterValue (spec.typeId)->load();
                draggingGainGesture = EqParamIDs::bandTypeUsesGain (typeIdx);
                if (auto* pf = processor.apvts.getParameter (spec.freqId)) pf->beginChangeGesture();
                if (draggingGainGesture)
                    if (auto* pg = processor.apvts.getParameter (spec.gainId)) pg->beginChangeGesture();
            }
        }
        else
        {
            return;
        }
    }

    if (draggedBand < 0) return;
    const auto plot = getPlotArea();

    if (isCutHandle (draggedBand))
    {
        const bool isLow = (draggedBand == handleLowCut);
        const juce::String freqId = isLow ? EqParamIDs::lowCutFreq : EqParamIDs::highCutFreq;
        const juce::String qId    = isLow ? EqParamIDs::lowCutQ    : EqParamIDs::highCutQ;

        if (e.mods.isShiftDown())
        {
            const auto delta = (e.position - lastDragPos) * 0.25f;
            const float curX = freqToX (dragFreqHz, plot) + delta.x;
            const float curY = dbToY   (qToVisualDb (dragCutQ), plot) + delta.y;
            dragFreqHz = juce::jlimit (20.0f, 20000.0f, xToFreq (curX, plot));
            if (draggingQGesture)
                dragCutQ = visualDbToQ (yToDb (curY, plot));
        }
        else
        {
            const auto targetPos = e.position + dragOffset;
            dragFreqHz = juce::jlimit (20.0f, 20000.0f, xToFreq (targetPos.x, plot));
            if (draggingQGesture)
                dragCutQ = visualDbToQ (yToDb (targetPos.y, plot));
        }
        lastDragPos = e.position;

        setParamActual (freqId, dragFreqHz);
        if (draggingQGesture)
            setParamActual (qId, dragCutQ);
        repaint();
        return;
    }

    const auto& spec = EqParamIDs::bands[(size_t) draggedBand];

    if (e.mods.isShiftDown())
    {
        const auto delta = (e.position - lastDragPos) * 0.25f;
        const float curX = freqToX (dragFreqHz, plot) + delta.x;
        const float curY = dbToY   (dragGainDb, plot) + delta.y;
        dragFreqHz = juce::jlimit (20.0f, 20000.0f, xToFreq (curX, plot));
        dragGainDb = juce::jlimit (-12.0f, 12.0f,   yToDb   (curY, plot));
    }
    else
    {
        const auto targetPos = e.position + dragOffset;
        dragFreqHz = juce::jlimit (20.0f, 20000.0f, xToFreq (targetPos.x, plot));
        dragGainDb = juce::jlimit (-12.0f, 12.0f,   yToDb   (targetPos.y, plot));
    }
    lastDragPos = e.position;

    setParamActual (spec.freqId, dragFreqHz);
    if (draggingGainGesture)
        setParamActual (spec.gainId, dragGainDb);
    repaint();
}

void MeowEqCrtScreen::mouseUp (const juce::MouseEvent&)
{
    if (soloPressBand >= 0)
    {
        const juce::uint32 heldMs = juce::Time::getMillisecondCounter() - soloPressStartMs;
        if (! soloPressWasActive && (releaseSoloOnMouseUp || heldMs >= 260u))
            processor.setSoloBand (-1);

        soloPressBand        = -1;
        soloPressWasActive   = false;
        releaseSoloOnMouseUp = false;
        repaint();
    }

    if (draggedBand < 0) return;

    if (isCutHandle (draggedBand))
    {
        const bool isLow = (draggedBand == handleLowCut);
        if (auto* pf = processor.apvts.getParameter (isLow ? EqParamIDs::lowCutFreq : EqParamIDs::highCutFreq))
            pf->endChangeGesture();
        if (draggingQGesture)
            if (auto* pq = processor.apvts.getParameter (isLow ? EqParamIDs::lowCutQ : EqParamIDs::highCutQ))
                pq->endChangeGesture();
    }
    else
    {
        const auto& spec = EqParamIDs::bands[(size_t) draggedBand];
        if (auto* pf = processor.apvts.getParameter (spec.freqId)) pf->endChangeGesture();
        if (draggingGainGesture)
            if (auto* pg = processor.apvts.getParameter (spec.gainId)) pg->endChangeGesture();
    }

    draggedBand         = -1;
    draggingGainGesture = false;
    draggingQGesture    = false;
    repaint();
}

void MeowEqCrtScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    const auto plot = getPlotArea();
    // Ignore les double-clics rapides sur les boutons de la pilule
    if (hoveredBand >= 0)
    {
        bool flipped = false;
        if (getHoverPillRect (hoveredBand, plot, flipped).expanded (2.0f).contains (e.position))
            return;
    }

    const int hit = findHandleAt (e.position, plot);
    if (hit >= 0)
    {
        if (isCutHandle (hit))
        {
            const bool isLow = (hit == handleLowCut);
            const juce::String onId = isLow ? EqParamIDs::lowCutOn : EqParamIDs::highCutOn;
            const juce::String qId  = isLow ? EqParamIDs::lowCutQ  : EqParamIDs::highCutQ;
            const bool isOn = processor.apvts.getRawParameterValue (onId)->load() > 0.5f;
            if (! isOn)
                toggleHandleEnabled (hit);
            else if (auto* pq = processor.apvts.getParameter (qId))
            {
                pq->beginChangeGesture();
                pq->setValueNotifyingHost (pq->convertTo0to1 (0.71f));
                pq->endChangeGesture();
            }
            return;
        }

        const auto& spec = EqParamIDs::bands[(size_t) hit];
        if (auto* pg = processor.apvts.getParameter (spec.gainId))
        {
            pg->beginChangeGesture();
            pg->setValueNotifyingHost (pg->convertTo0to1 (0.0f));
            pg->endChangeGesture();
        }
        return;
    }

    // Double-clic sur le bord gauche (< 115 Hz) ou droit (> 4.5 kHz) : crée/active Low Cut ou High Cut façon Pro-Q 4 !
    if (plot.contains (e.position))
    {
        const float f = xToFreq (e.position.x, plot);
        if (f <= 115.0f)
        {
            if (auto* pon = processor.apvts.getParameter (EqParamIDs::lowCutOn))
            {
                pon->beginChangeGesture();
                pon->setValueNotifyingHost (1.0f);
                pon->endChangeGesture();
            }
            if (auto* pf = processor.apvts.getParameter (EqParamIDs::lowCutFreq))
            {
                pf->beginChangeGesture();
                pf->setValueNotifyingHost (pf->convertTo0to1 (juce::jlimit (20.0f, 20000.0f, f)));
                pf->endChangeGesture();
            }
            repaint();
        }
        else if (f >= 4500.0f)
        {
            if (auto* pon = processor.apvts.getParameter (EqParamIDs::highCutOn))
            {
                pon->beginChangeGesture();
                pon->setValueNotifyingHost (1.0f);
                pon->endChangeGesture();
            }
            if (auto* pf = processor.apvts.getParameter (EqParamIDs::highCutFreq))
            {
                pf->beginChangeGesture();
                pf->setValueNotifyingHost (pf->convertTo0to1 (juce::jlimit (20.0f, 20000.0f, f)));
                pf->endChangeGesture();
            }
            repaint();
        }
    }
}

void MeowEqCrtScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    const auto plot = getPlotArea();
    const int target = (draggedBand >= 0) ? draggedBand
                     : (hoveredBand >= 0) ? hoveredBand
                     : findHandleAt (e.position, plot);
    if (target < 0 || std::abs (wheel.deltaY) < 0.001f) return;

    if (isCutHandle (target))
    {
        const bool isLow = (target == handleLowCut);
        const juce::String slopeId = isLow ? EqParamIDs::lowCutSlope : EqParamIDs::highCutSlope;
        const juce::String qId     = isLow ? EqParamIDs::lowCutQ     : EqParamIDs::highCutQ;
        const int curSlope = (int) processor.apvts.getRawParameterValue (slopeId)->load();

        // Molette sur le badge Pente, ou Ctrl/Alt+Molette, ou pente sans Q (6dB / Brickwall) -> change la pente !
        const bool onSlopePill = (hoveredBand == target && hoveredPillBtn == 3);
        if (onSlopePill || e.mods.isCtrlDown() || e.mods.isAltDown() || ! EqParamIDs::slopeUsesQ (curSlope))
        {
            stepCutSlope (target, wheel.deltaY > 0.0f ? 1 : -1);
            return;
        }

        const float curQ = processor.apvts.getRawParameterValue (qId)->load();
        const float newQ = juce::jlimit (0.30f, 10.0f, curQ * std::pow (1.16f, wheel.deltaY * 3.0f));
        if (auto* pq = processor.apvts.getParameter (qId))
        {
            pq->beginChangeGesture();
            pq->setValueNotifyingHost (pq->convertTo0to1 (newQ));
            pq->endChangeGesture();
        }
        return;
    }

    const auto& spec = EqParamIDs::bands[(size_t) target];
    const float curQ = processor.apvts.getRawParameterValue (spec.qId)->load();
    const float newQ = juce::jlimit (0.30f, 10.0f, curQ * std::pow (1.16f, wheel.deltaY * 3.0f));
    if (auto* pq = processor.apvts.getParameter (spec.qId))
    {
        pq->beginChangeGesture();
        pq->setValueNotifyingHost (pq->convertTo0to1 (newQ));
        pq->endChangeGesture();
    }
}

// Recalcule la courbe EQ + phase UNIQUEMENT si un paramètre a changé (gain CPU énorme !)
void MeowEqCrtScreen::updateCurveCacheIfNeeded (const juce::Rectangle<float>& plot)
{
    const double sr        = juce::jmax (44100.0, processor.getCurrentSampleRate());
    const float  maxFreq   = (float) (sr * 0.45);
    const bool   eqActive  = processor.apvts.getRawParameterValue (EqParamIDs::eqIn)->load() > 0.5f;
    const bool   isZeroLat = processor.apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() > 0.5f;
    const bool   lcOn      = processor.apvts.getRawParameterValue (EqParamIDs::lowCutOn)->load() > 0.5f;
    const float  lowFreq   = juce::jmin (processor.apvts.getRawParameterValue (EqParamIDs::lowCutFreq)->load(), maxFreq);
    const float  lowQ      = processor.apvts.getRawParameterValue (EqParamIDs::lowCutQ)->load();
    const int    lowSlope  = (int) processor.apvts.getRawParameterValue (EqParamIDs::lowCutSlope)->load();
    const bool   hcOn      = processor.apvts.getRawParameterValue (EqParamIDs::highCutOn)->load() > 0.5f;
    const float  highFreq  = juce::jmin (processor.apvts.getRawParameterValue (EqParamIDs::highCutFreq)->load(), maxFreq);
    const float  highQ     = processor.apvts.getRawParameterValue (EqParamIDs::highCutQ)->load();
    const int    highSlope = (int) processor.apvts.getRawParameterValue (EqParamIDs::highCutSlope)->load();

    bool dirty = curveCacheDirty || (plot != cachedPlotBounds) || (sr != cachedSr)
              || (eqActive != cachedEqActive) || (isZeroLat != cachedZeroLat)
              || (lcOn != cachedLcOn) || (lowFreq != cachedLcFreq) || (lowQ != cachedLcQ) || (lowSlope != cachedLcSlope)
              || (hcOn != cachedHcOn) || (highFreq != cachedHcFreq) || (highQ != cachedHcQ) || (highSlope != cachedHcSlope);

    std::array<bool,  EqParamIDs::numEqBands> bOn {};
    std::array<float, EqParamIDs::numEqBands> bFreq {}, bGain {}, bQ {};
    std::array<int,   EqParamIDs::numEqBands> bType {};

    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const auto& spec = EqParamIDs::bands[(size_t) b];
        bOn[(size_t) b]   = processor.apvts.getRawParameterValue (spec.onId)->load() > 0.5f;
        bFreq[(size_t) b] = juce::jmin (processor.apvts.getRawParameterValue (spec.freqId)->load(), maxFreq);
        bGain[(size_t) b] = processor.apvts.getRawParameterValue (spec.gainId)->load();
        bQ[(size_t) b]    = juce::jmax (0.1f, processor.apvts.getRawParameterValue (spec.qId)->load());
        bType[(size_t) b] = (int) processor.apvts.getRawParameterValue (spec.typeId)->load();

        if (bOn[(size_t) b]   != cachedBandOn[(size_t) b]
         || bFreq[(size_t) b] != cachedBandFreq[(size_t) b]
         || bGain[(size_t) b] != cachedBandGain[(size_t) b]
         || bQ[(size_t) b]    != cachedBandQ[(size_t) b]
         || bType[(size_t) b] != cachedBandType[(size_t) b])
            dirty = true;
    }

    if (! dirty)
        return;

    curveCacheDirty  = false;
    cachedPlotBounds = plot;
    cachedSr         = sr;
    cachedEqActive   = eqActive;
    cachedZeroLat    = isZeroLat;
    cachedLcOn       = lcOn;   cachedLcFreq = lowFreq;  cachedLcQ = lowQ;   cachedLcSlope = lowSlope;
    cachedHcOn       = hcOn;   cachedHcFreq = highFreq; cachedHcQ = highQ;  cachedHcSlope = highSlope;
    cachedBandOn     = bOn;    cachedBandFreq = bFreq;  cachedBandGain = bGain;
    cachedBandQ      = bQ;     cachedBandType = bType;

    std::array<MeowBiquadCoeffs64, EqParamIDs::maxCutStages> lowStages {}, highStages {};
    const int numLowStages  = lcOn ? EqParamIDs::designProQCutStages (true,  lowFreq,  sr, lowSlope,  lowQ,  lowStages)  : 0;
    const int numHighStages = hcOn ? EqParamIDs::designProQCutStages (false, highFreq, sr, highSlope, highQ, highStages) : 0;

    std::array<juce::dsp::IIR::Coefficients<float>::Ptr, EqParamIDs::numEqBands> bandCoeffs;
    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        if (bOn[(size_t) b])
        {
            const float gLin = juce::Decibels::decibelsToGain (bGain[(size_t) b]);
            bandCoeffs[(size_t) b] = EqParamIDs::makeBandPtrCoeffs (bType[(size_t) b], sr, bFreq[(size_t) b], bQ[(size_t) b], gLin);
        }
    }

    auto evalComplex = [sr] (const juce::dsp::IIR::Coefficients<float>& c, double freq)
    {
        const auto* raw = c.getRawCoefficients();
        const double w = juce::MathConstants<double>::twoPi * freq / sr;
        const std::complex<double> z1 = std::polar (1.0, -w);
        const std::complex<double> z2 = z1 * z1;
        const std::complex<double> num = (double) raw[0] + (double) raw[1] * z1 + (double) raw[2] * z2;
        const std::complex<double> den = 1.0 + (double) raw[3] * z1 + (double) raw[4] * z2;
        return num / den;
    };

    cachedMagCurve.clear();
    cachedPhaseCurve.clear();
    constexpr int numPts = 280; // Haute résolution pour tracer net même un Brickwall !

    for (int i = 0; i < numPts; ++i)
    {
        const float norm  = (float) i / (float) (numPts - 1);
        const double freq = 20.0 * std::pow (10.0, (double) norm * 3.0);

        std::complex<double> H (1.0, 0.0);
        for (int s = 0; s < numLowStages;  ++s) H *= lowStages [(size_t) s].evalComplex (freq, sr);
        for (int s = 0; s < numHighStages; ++s) H *= highStages[(size_t) s].evalComplex (freq, sr);
        for (int b = 0; b < EqParamIDs::numEqBands; ++b)
            if (bOn[(size_t) b] && bandCoeffs[(size_t) b] != nullptr)
                H *= evalComplex (*bandCoeffs[(size_t) b], freq);

        const float db = eqActive ? juce::Decibels::gainToDecibels ((float) std::abs (H), -40.0f) : 0.0f;
        const float px = plot.getX() + norm * plot.getWidth();
        const float py = dbToY (db, plot);

        if (i == 0) cachedMagCurve.startNewSubPath (px, py);
        else        cachedMagCurve.lineTo (px, py);

        if (showPhaseCurve)
        {
            const float phaseDeg = (eqActive && isZeroLat)
                ? (float) (std::arg (H) * 180.0 / juce::MathConstants<double>::pi)
                : 0.0f;
            const float phaseY = plot.getCentreY() - (phaseDeg / 180.0f) * (plot.getHeight() * 0.44f);
            if (i == 0) cachedPhaseCurve.startNewSubPath (px, phaseY);
            else        cachedPhaseCurve.lineTo (px, phaseY);
        }
    }
}

//==============================================================================
void MeowEqCrtScreen::paint (juce::Graphics& g)
{
    g.fillAll (MeowTheme::gunpowderMid);
    const auto glass = MeowDraw::drawCrtFrame (g, getLocalBounds());
    const auto plot  = getPlotArea();

    const bool eqActive  = processor.apvts.getRawParameterValue (EqParamIDs::eqIn)->load() > 0.5f;
    const bool isZeroLat = processor.apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() > 0.5f;
    const int  soloBand  = processor.getSoloBand();
    lastPaintedSoloBand  = soloBand;
    const double sr      = juce::jmax (44100.0, processor.getCurrentSampleRate());

    const juce::Colour pri       = MeowTheme::primary();
    const juce::Colour priBright = MeowTheme::primaryBright();
    const juce::Colour priDeep   = MeowTheme::primaryDeep();
    const juce::Colour sec       = MeowTheme::secondary();
    const juce::Colour core      = MeowTheme::traceCore();

    // 1) En-tête moderne sobre (+ badge cliquable SOLO: Bx si une bande est en solo)
    {
        auto header = glass.withHeight (20.0f).reduced (10.0f, 2.0f);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::bold));
        g.setColour (eqActive ? priBright : sec);
        g.drawText (eqActive ? "ONLINE" : "BYPASSED", header.toNearestInt(), juce::Justification::centredLeft, false);

        if (soloBand >= 0 && soloBand < numHandles)
        {
            const auto badge = getSoloHeaderBadgeRect();
            const juce::Colour sbCol = isCutHandle (soloBand) ? sec : MeowTheme::bandColour (soloBand);
            g.setColour (sbCol.withAlpha (hoveredSoloBadge ? 0.34f : 0.22f));
            g.fillRoundedRectangle (badge, 3.5f);
            g.setColour (sbCol.withAlpha (hoveredSoloBadge ? 0.98f : 0.78f));
            g.drawRoundedRectangle (badge.reduced (0.5f), 3.5f, 1.0f);

            const juce::String soloLbl = (soloBand == handleLowCut)  ? "SOLO LC  x"
                                       : (soloBand == handleHighCut) ? "SOLO HC  x"
                                                                     : ("SOLO B" + juce::String (soloBand + 1) + "  x");
            g.setColour (core);
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::bold));
            g.drawText (soloLbl, badge.toNearestInt(), juce::Justification::centred, false);
        }

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::bold));
        g.setColour (MeowTheme::silkText.withAlpha (0.85f));
        g.drawText ("FREQUENCY RESPONSE", header.toNearestInt(), juce::Justification::centred, false);

        g.setColour (isZeroLat ? MeowTheme::silkMuted : sec);
        g.drawText (isZeroLat ? "ZERO LATENCY" : "PHASE CORRECTION | 2048 SMP", header.toNearestInt(), juce::Justification::centredRight, false);
    }

    // 2) Grille précise
    {
        const float freqs[] = { 30.0f, 50.0f, 100.0f, 200.0f, 500.0f, 1000.0f, 2000.0f, 5000.0f, 10000.0f, 15000.0f };
        const char* names[] = { "30",  "50",  "100",  "200",  "500",  "1k",    "2k",    "5k",    "10k",    "15k" };

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::plain));
        for (int i = 0; i < 10; ++i)
        {
            const float x = freqToX (freqs[i], plot);
            g.setColour (MeowTheme::screenGrid);
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (MeowTheme::silkMuted.withAlpha (0.68f));
            g.drawText (names[i], juce::roundToInt (x) - 16, juce::roundToInt (plot.getBottom()) - 12, 32, 11, juce::Justification::centred);
        }

        const float dbs[] = { -12.0f, -6.0f, 0.0f, 6.0f, 12.0f };
        for (float d : dbs)
        {
            const float y = dbToY (d, plot);
            g.setColour (d == 0.0f ? MeowTheme::screenGridMain : MeowTheme::screenGrid);
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            if (d != 0.0f)
            {
                g.setColour (MeowTheme::silkMuted.withAlpha (0.58f));
                g.drawText ((d > 0 ? "+" : "") + juce::String ((int) d),
                            juce::roundToInt (plot.getX()) + 3, juce::roundToInt (y) - 6, 26, 12, juce::Justification::centredLeft);
            }
        }
    }

    // 3) Spectre Analyzer haute résolution façon FabFilter Pro-Q 4 (4096 pts, +4.5 dB/oct, pics précis 60 FPS)
    if (showRtaSpectrum)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.toNearestInt());

        // Table pré-calculée UNE SEULE FOIS : évite 960 std::pow + 320 std::log2 par frame (rendu 100 % identique !)
        static constexpr int numPts = 320;
        struct RtaLutEntry { float freq, freqLo, freqHi, tiltDb; };
        static const auto rtaLut = [] ()
        {
            std::array<RtaLutEntry, numPts> lut {};
            for (int i = 0; i < numPts; ++i)
            {
                const float t0 = juce::jmax (0.0f, ((float) i - 0.5f) / (float) (numPts - 1));
                const float t  = (float) i / (float) (numPts - 1);
                const float t1 = juce::jmin (1.0f, ((float) i + 0.5f) / (float) (numPts - 1));
                const float f  = 20.0f * std::pow (10.0f, t * 3.0f);
                lut[(size_t) i] = {
                    f,
                    20.0f * std::pow (10.0f, t0 * 3.0f),
                    20.0f * std::pow (10.0f, t1 * 3.0f),
                    4.5f * std::log2 (juce::jmax (20.0f, f) / 1000.0f)
                };
            }
            return lut;
        }();

        std::array<float, numPts> dbVals {};
        std::array<float, numPts> dbTmp  {};
        const float binsPerHz = (float) rtaSize / (float) sr;

        for (int i = 0; i < numPts; ++i)
        {
            const auto& e     = rtaLut[(size_t) i];
            const float binF  = e.freq * binsPerHz;
            const int   binLo = juce::jlimit (1, rtaBins - 2, (int) std::floor (e.freqLo * binsPerHz));
            const int   binHi = juce::jlimit (binLo, rtaBins - 1, (int) std::ceil  (e.freqHi * binsPerHz));

            float db = -110.0f;
            if (binHi <= binLo + 1)
            {
                const int b0 = juce::jlimit (1, rtaBins - 2, (int) binF);
                const float frac = binF - (float) b0;
                db = rtaSmoothed[(size_t) b0] * (1.0f - frac) + rtaSmoothed[(size_t) (b0 + 1)] * frac;
            }
            else
            {
                // Dans les médiums/aigus : conserve le vrai pic max par colonne pour ne rater aucune résonance !
                for (int b = binLo; b <= binHi; ++b)
                    if (rtaSmoothed[(size_t) b] > db)
                        db = rtaSmoothed[(size_t) b];
            }

            dbVals[(size_t) i] = db + e.tiltDb; // Tilt Pro-Q 4 (+4.5 dB/oct)
        }

        // Micro-filtre 1-2-1 d'un seul pixel (garde 100 % des pics nets sans marches d'escalier)
        dbTmp[0] = dbVals[0];
        dbTmp[numPts - 1] = dbVals[numPts - 1];
        for (int i = 1; i < numPts - 1; ++i)
            dbTmp[(size_t) i] = 0.25f * dbVals[(size_t) (i - 1)] + 0.50f * dbVals[(size_t) i] + 0.25f * dbVals[(size_t) (i + 1)];

        juce::Path rtaLine;
        for (int i = 0; i < numPts; ++i)
        {
            const float t     = (float) i / (float) (numPts - 1);
            const float normY = juce::jlimit (0.0f, 1.0f, (dbTmp[(size_t) i] + 90.0f) / 90.0f);
            const float px    = plot.getX() + t * plot.getWidth();
            const float py    = plot.getBottom() - normY * plot.getHeight();
            if (i == 0) rtaLine.startNewSubPath (px, py);
            else        rtaLine.lineTo (px, py);
        }

        juce::Path rtaFill (rtaLine);
        rtaFill.lineTo (plot.getRight(), plot.getBottom());
        rtaFill.lineTo (plot.getX(),     plot.getBottom());
        rtaFill.closeSubPath();

        juce::ColourGradient fillGrad (pri.withAlpha (0.24f),     plot.getX(), plot.getY(),
                                       priDeep.withAlpha (0.02f), plot.getX(), plot.getBottom(), false);
        g.setGradientFill (fillGrad);
        g.fillPath (rtaFill);

        g.setColour (pri.withAlpha (0.36f));
        g.strokePath (rtaLine, juce::PathStrokeType (1.1f));
    }

    // 4) Courbe EQ + Phase (mise en cache pour un rendu ultra-fluide !)
    updateCurveCacheIfNeeded (plot);
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.toNearestInt());
        const float zeroY = dbToY (0.0f, plot);

        if (eqActive)
        {
            juce::Path fill (cachedMagCurve);
            fill.lineTo (plot.getRight(), zeroY);
            fill.lineTo (plot.getX(),     zeroY);
            fill.closeSubPath();

            juce::ColourGradient grad (sec.withAlpha (0.18f), plot.getX(), plot.getY(),
                                       pri.withAlpha (0.14f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill (grad);
            g.fillPath (fill);
        }

        if (showPhaseCurve && ! cachedPhaseCurve.isEmpty())
        {
            juce::Path dashed;
            const float dashes[] { 4.0f, 3.0f };
            juce::PathStrokeType (1.25f).createDashedStroke (dashed, cachedPhaseCurve, dashes, 2);
            g.setColour (sec.withAlpha (0.80f));
            g.fillPath (dashed);
        }

        if (eqActive)
        {
            g.setColour (pri.withAlpha (0.28f));
            g.strokePath (cachedMagCurve, juce::PathStrokeType (6.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (sec.withAlpha (0.52f));
            g.strokePath (cachedMagCurve, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (core);
            g.strokePath (cachedMagCurve, juce::PathStrokeType (1.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }
        else
        {
            g.setColour (MeowTheme::silkMuted.withAlpha (0.45f));
            g.strokePath (cachedMagCurve, juce::PathStrokeType (1.4f));
        }

        // 4.5) Halo subtil de la bande passante écoutée en SOLO (Bandes 1-5 + Low Cut / High Cut)
        if (soloBand >= 0 && soloBand < numHandles)
        {
            float sFreq = 1000.0f;
            float sQ    = 0.71f;
            int   sType = EqParamIDs::TypeBell;
            juce::Colour sCol = sec;

            if (soloBand == handleLowCut)
            {
                sFreq = processor.apvts.getRawParameterValue (EqParamIDs::lowCutFreq)->load();
                sType = EqParamIDs::TypeLowCut;
            }
            else if (soloBand == handleHighCut)
            {
                sFreq = processor.apvts.getRawParameterValue (EqParamIDs::highCutFreq)->load();
                sType = EqParamIDs::TypeHighCut;
            }
            else
            {
                const auto& sSpec = EqParamIDs::bands[(size_t) soloBand];
                sFreq = processor.apvts.getRawParameterValue (sSpec.freqId)->load();
                sQ    = juce::jlimit (0.65f, 12.0f, processor.apvts.getRawParameterValue (sSpec.qId)->load());
                sType = (int) processor.apvts.getRawParameterValue (sSpec.typeId)->load();
                sCol  = MeowTheme::bandColour (soloBand);
            }

            const float sx = freqToX (sFreq, plot);

            if (sType == EqParamIDs::TypeLowShelf || sType == EqParamIDs::TypeLowCut)
            {
                juce::ColourGradient gLo (sCol.withAlpha (0.16f), plot.getX(), plot.getY(),
                                          sCol.withAlpha (0.02f), sx + 22.0f,  plot.getY(), false);
                g.setGradientFill (gLo);
                g.fillRect (plot.withRight (juce::jmin (plot.getRight(), sx + 22.0f)));
            }
            else if (sType == EqParamIDs::TypeHighShelf || sType == EqParamIDs::TypeHighCut)
            {
                juce::ColourGradient gHi (sCol.withAlpha (0.02f), sx - 22.0f,     plot.getY(),
                                          sCol.withAlpha (0.16f), plot.getRight(), plot.getY(), false);
                g.setGradientFill (gHi);
                g.fillRect (plot.withLeft (juce::jmax (plot.getX(), sx - 22.0f)));
            }
            else
            {
                const float octHalf = 0.55f / std::sqrt (sQ);
                const float xLo = freqToX (sFreq / std::pow (2.0f, octHalf), plot);
                const float xHi = freqToX (sFreq * std::pow (2.0f, octHalf), plot);
                const float bw  = juce::jmax (16.0f, xHi - xLo);
                juce::ColourGradient gBp (sCol.withAlpha (0.0f), sx - bw, plot.getY(),
                                          sCol.withAlpha (0.0f), sx + bw, plot.getY(), false);
                gBp.addColour (0.5, sCol.withAlpha (0.18f));
                g.setGradientFill (gBp);
                g.fillRect (juce::Rectangle<float> (sx - bw, plot.getY(), bw * 2.0f, plot.getHeight()));
            }
            g.setColour (sCol.withAlpha (0.42f));
            g.drawVerticalLine (juce::roundToInt (sx), plot.getY(), plot.getBottom());
        }

        // 5) Les 5 points de bandes + les 2 poignées Low Cut / High Cut façon FabFilter Pro-Q 4 !
        for (int b = 0; b < EqParamIDs::numEqBands; ++b)
        {
            const auto pos     = getHandlePosition (b, plot);
            const bool isOn    = cachedBandOn[(size_t) b] && eqActive;
            const bool isSolo  = (b == soloBand);
            const bool isSel   = (b == selectedBand);
            const bool isAct   = (b == draggedBand || b == hoveredBand || isSel || isSolo);
            const float r      = (b == draggedBand) ? 10.0f : (isAct ? 8.8f : 7.6f);
            const juce::Colour col = (isOn || isSolo) ? MeowTheme::bandColour (b) : MeowTheme::silkMuted;

            if (isOn || isSolo)
            {
                g.setColour (col.withAlpha (isSolo ? 0.44f : (isAct ? 0.34f : 0.16f)));
                g.fillEllipse (pos.x - r * 1.95f, pos.y - r * 1.95f, r * 3.9f, r * 3.9f);
            }

            if (isSolo)
            {
                g.setColour (core.withAlpha (0.85f));
                g.drawEllipse (pos.x - (r + 3.0f), pos.y - (r + 3.0f), (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f, 1.25f);
            }

            g.setColour (juce::Colour (0xff070709).withAlpha ((isOn || isSolo) ? 1.0f : 0.65f));
            g.fillEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f);
            g.setColour (((isSel && isOn) || isSolo) ? core : col.withAlpha (isOn ? 0.95f : 0.45f));
            g.drawEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f, (isSel || isSolo) ? 1.8f : 1.4f);

            // Chiffre vectoriel centré exactement sur le centre géométrique du rond !
            juce::GlyphArrangement ga;
            ga.addLineOfText (juce::Font (juce::FontOptions (r * 1.12f, juce::Font::bold)),
                              juce::String (b + 1), 0.0f, 0.0f);
            juce::Path numPath;
            ga.createPath (numPath);
            const auto nb = numPath.getBounds();
            if (! nb.isEmpty())
            {
                numPath.applyTransform (juce::AffineTransform::translation (pos.x - nb.getCentreX(),
                                                                            pos.y - nb.getCentreY()));
                g.setColour ((isOn || isSolo) ? core : MeowTheme::silkMuted.withAlpha (0.60f));
                g.fillPath (numPath);
            }
        }

        // 5.5) Poignées interactives LOW CUT (LC) et HIGH CUT (HC) façon Pro-Q 4
        for (int h : { handleLowCut, handleHighCut })
        {
            const bool isLow   = (h == handleLowCut);
            const bool cutOn   = isLow ? cachedLcOn : cachedHcOn;
            const bool isOn    = cutOn && eqActive;
            const bool isSolo  = (h == soloBand);
            const bool isDrag  = (h == draggedBand);
            const bool isHov   = (h == hoveredBand);
            const auto pos     = getHandlePosition (h, plot);
            const float r      = isDrag ? 10.5f : (isHov || isSolo ? 9.4f : (cutOn ? 8.4f : 7.2f));
            const juce::Colour col = (isOn || isSolo) ? sec : MeowTheme::silkMuted;

            if (isOn || isSolo)
            {
                // Ligne verticale discrète de fréquence de coupure pendant le survol/drag
                if (isDrag || isHov)
                {
                    g.setColour (sec.withAlpha (0.28f));
                    g.drawVerticalLine (juce::roundToInt (pos.x), plot.getY(), plot.getBottom());
                }
                g.setColour (col.withAlpha (isSolo ? 0.44f : (isDrag || isHov ? 0.36f : 0.18f)));
                g.fillEllipse (pos.x - r * 2.0f, pos.y - r * 2.0f, r * 4.0f, r * 4.0f);
            }

            if (isSolo)
            {
                g.setColour (core.withAlpha (0.85f));
                g.drawEllipse (pos.x - (r + 3.0f), pos.y - (r + 3.0f), (r + 3.0f) * 2.0f, (r + 3.0f) * 2.0f, 1.25f);
            }

            g.setColour (juce::Colour (0xff070709).withAlpha (cutOn ? 1.0f : (isHov ? 0.88f : 0.48f)));
            g.fillEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f);
            g.setColour ((isDrag || isSolo) ? core : col.withAlpha (isOn ? 0.96f : (isHov ? 0.78f : 0.34f)));
            g.drawEllipse (pos.x - r, pos.y - r, r * 2.0f, r * 2.0f, (isDrag || isHov || isSolo) ? 1.8f : 1.35f);

            // Monogramme vectoriel centré ("LC" / "HC")
            juce::GlyphArrangement ga;
            ga.addLineOfText (juce::Font (juce::FontOptions (r * 0.86f, juce::Font::bold)),
                              isLow ? "LC" : "HC", 0.0f, 0.0f);
            juce::Path lblPath;
            ga.createPath (lblPath);
            const auto lb = lblPath.getBounds();
            if (! lb.isEmpty())
            {
                lblPath.applyTransform (juce::AffineTransform::translation (pos.x - lb.getCentreX(),
                                                                            pos.y - lb.getCentreY()));
                g.setColour ((isOn || isSolo) ? core : MeowTheme::silkMuted.withAlpha (isHov ? 0.85f : 0.50f));
                g.fillPath (lblPath);
            }
        }

        // 5.8) Info-bulle flottante temps réel pendant le glisser de LC / HC (façon Pro-Q 4)
        if (isCutHandle (draggedBand))
        {
            const bool isLow   = (draggedBand == handleLowCut);
            const float fHz    = isLow ? cachedLcFreq : cachedHcFreq;
            const float qVal   = isLow ? cachedLcQ    : cachedHcQ;
            const int   sIdx   = juce::jlimit (0, EqParamIDs::slopeChoices.size() - 1, isLow ? cachedLcSlope : cachedHcSlope);
            const auto  pos    = getHandlePosition (draggedBand, plot);

            const juce::String fTxt = (fHz >= 1000.0f)
                ? (juce::String (fHz / 1000.0f, fHz >= 10000.0f ? 1 : 2) + " kHz")
                : (juce::String (juce::roundToInt (fHz)) + " Hz");
            const juce::String sTxt = (sIdx == EqParamIDs::slopeChoices.size() - 1)
                ? "Brickwall"
                : (EqParamIDs::slopeChoices[sIdx] + "/oct");
            const juce::String info = (isLow ? "LC  " : "HC  ") + fTxt + "  |  " + sTxt
                                    + (EqParamIDs::slopeUsesQ (sIdx) ? ("  |  Q " + juce::String (qVal, 2)) : "");

            const float tw = 196.0f;
            const float th = 22.0f;
            const float tx = juce::jlimit (plot.getX() + 4.0f, plot.getRight() - tw - 4.0f,
                                           isLow ? (pos.x + 16.0f) : (pos.x - tw - 16.0f));
            const float ty = juce::jlimit (plot.getY() + 4.0f, plot.getBottom() - th - 4.0f, pos.y - th * 0.5f);
            const juce::Rectangle<float> tip (tx, ty, tw, th);

            g.setColour (juce::Colour (0xec0a0b10));
            g.fillRoundedRectangle (tip, 4.0f);
            g.setColour (sec.withAlpha (0.82f));
            g.drawRoundedRectangle (tip.reduced (0.4f), 4.0f, 1.0f);
            g.setColour (core);
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.2f, juce::Font::bold));
            g.drawText (info, tip.toNearestInt(), juce::Justification::centred, false);
        }

        // 6) Mini-pilule flottante au survol d'un point (Bandes 1-5 : Power + Solo | LC/HC : Power + Solo + Pente)
        if (hoveredBand >= 0 && hoveredBand < numHandles && draggedBand < 0)
        {
            const int h = hoveredBand;
            const bool isCut = isCutHandle (h);
            const bool isLow = (h == handleLowCut);
            const auto pos   = getHandlePosition (h, plot);
            bool flippedBelow = false;
            const auto pill   = getHoverPillRect  (h, plot, flippedBelow);
            const auto pwrR   = getHoverPowerRect (h, plot);
            const auto soloR  = getHoverSoloRect  (h, plot);

            const bool bOn   = isCut ? (isLow ? cachedLcOn : cachedHcOn) : cachedBandOn[(size_t) h];
            const bool bSolo = (soloBand == h);
            const juce::Colour bCol = isCut ? sec : MeowTheme::bandColour (h);

            // Ombre portée douce
            g.setColour (juce::Colours::black.withAlpha (0.50f));
            g.fillRoundedRectangle (pill.expanded (1.5f).translated (0.0f, 2.0f), 7.0f);

            // Fond capsule Gunpowder 3D
            juce::ColourGradient pillBg (juce::Colour (0xf41c1e26), pill.getX(), pill.getY(),
                                         juce::Colour (0xf60d0e13), pill.getX(), pill.getBottom(), false);
            g.setGradientFill (pillBg);
            g.fillRoundedRectangle (pill, 6.0f);

            // Petite pointe dirigée vers le point
            juce::Path arrow;
            const float ax = juce::jlimit (pill.getX() + 9.0f, pill.getRight() - 9.0f, pos.x);
            if (flippedBelow)
                arrow.addTriangle (ax - 4.0f, pill.getY() + 0.5f, ax + 4.0f, pill.getY() + 0.5f, ax, pill.getY() - 4.0f);
            else
                arrow.addTriangle (ax - 4.0f, pill.getBottom() - 0.5f, ax + 4.0f, pill.getBottom() - 0.5f, ax, pill.getBottom() + 4.0f);
            g.setColour (juce::Colour (0xf413151b));
            g.fillPath (arrow);

            g.setColour (bCol.withAlpha (0.62f));
            g.drawRoundedRectangle (pill.reduced (0.5f), 6.0f, 1.0f);

            // --- Bouton GAUCHE : Power ON/OFF ---
            {
                const bool hov = (hoveredPillBtn == 1);
                g.setColour (bOn ? bCol.withAlpha (hov ? 0.34f : 0.20f)
                                 : (hov ? juce::Colour (0xff262934) : juce::Colour (0xff121319)));
                g.fillRoundedRectangle (pwrR, 4.0f);
                if (bOn || hov)
                {
                    g.setColour (bOn ? bCol.withAlpha (hov ? 0.95f : 0.72f) : MeowTheme::hairlineBright);
                    g.drawRoundedRectangle (pwrR.reduced (0.4f), 4.0f, 0.9f);
                }

                const float cx = pwrR.getCentreX();
                const float cy = pwrR.getCentreY() + 0.5f;
                const float ir = 4.5f;
                juce::Path pwrArc;
                pwrArc.addCentredArc (cx, cy, ir, ir, 0.0f, 0.58f, juce::MathConstants<float>::twoPi - 0.58f, true);
                const juce::Colour ic = bOn ? core : (hov ? MeowTheme::silkBright : MeowTheme::silkMuted);
                g.setColour (ic);
                g.strokePath (pwrArc, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.drawLine (cx, cy - ir - 1.2f, cx, cy - 0.8f, 1.55f);
            }

            // --- Bouton MILIEU/DROIT : Casque SOLO ---
            {
                const bool hov = (hoveredPillBtn == 2);
                const juce::Colour sTint = sec;
                g.setColour (bSolo ? sTint.withAlpha (hov ? 0.42f : 0.30f)
                                   : (hov ? juce::Colour (0xff262934) : juce::Colour (0xff121319)));
                g.fillRoundedRectangle (soloR, 4.0f);
                if (bSolo || hov)
                {
                    g.setColour (bSolo ? sTint.withAlpha (0.96f) : MeowTheme::hairlineBright);
                    g.drawRoundedRectangle (soloR.reduced (0.4f), 4.0f, 0.9f);
                }

                const float cx = soloR.getCentreX();
                const float cy = soloR.getCentreY() + 0.6f;
                const juce::Colour ic = bSolo ? core : (hov ? MeowTheme::silkBright : MeowTheme::silkText.withAlpha (0.82f));
                g.setColour (ic);

                juce::Path band;
                band.addCentredArc (cx, cy, 4.6f, 4.4f, 0.0f, -juce::MathConstants<float>::halfPi, juce::MathConstants<float>::halfPi, true);
                g.strokePath (band, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.fillRoundedRectangle (cx - 5.6f, cy - 0.4f, 2.3f, 4.5f, 1.0f);
                g.fillRoundedRectangle (cx + 3.3f, cy - 0.4f, 2.3f, 4.5f, 1.0f);
            }

            // --- Bouton 3 (LC / HC uniquement) : Badge PENTE cliquable façon Pro-Q 4 ! ---
            if (isCut)
            {
                const auto slopeR = getHoverSlopeRect (h, plot);
                const int  sIdx   = juce::jlimit (0, EqParamIDs::slopeShortLabels.size() - 1,
                                                  isLow ? cachedLcSlope : cachedHcSlope);
                const bool hov    = (hoveredPillBtn == 3);

                g.setColour (hov ? sec.withAlpha (0.30f) : juce::Colour (0xff121319));
                g.fillRoundedRectangle (slopeR, 4.0f);
                g.setColour (hov ? sec.withAlpha (0.92f) : MeowTheme::hairlineBright);
                g.drawRoundedRectangle (slopeR.reduced (0.4f), 4.0f, 0.85f);

                g.setColour (hov ? core : MeowTheme::silkBright);
                g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.6f, juce::Font::bold));
                g.drawText (EqParamIDs::slopeShortLabels[sIdx], slopeR.toNearestInt(), juce::Justification::centred, false);
            }
        }
    }

    MeowDraw::drawCrtOverlay (g, glass);
}

//==============================================================================
// 2) PRESETS D'USINE PRO ORGANISÉS PAR DOSSIERS POUR MEOW EQ
//    Indices de pente Pro-Q 4 : 0=6dB, 1=12dB, 2=18dB, 3=24dB, 4=30dB, 5=36dB, 6=48dB, 7=72dB, 8=96dB, 9=Brickwall
//==============================================================================
std::vector<MeowFactoryPreset> MeowEqMainView::createFactoryPresets()
{
    return {
        // --- INIT ---
        { "Init", "Init (Flat)", {
            { EqParamIDs::lowCutOn, 0.0f }, { EqParamIDs::highCutOn, 0.0f }
        }},

        // --- VOCALS ---
        { "Vocals", "Lead Vocal Presence", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 85.0f }, { EqParamIDs::lowCutSlope, 2.0f }, // 18 dB/oct
            { "band1Freq", 260.0f },  { "band1Gain", -2.2f }, { "band1Q", 1.4f },
            { "band3Freq", 3600.0f }, { "band3Gain",  2.8f }, { "band3Q", 1.1f },
            { "band4Freq", 11000.0f },{ "band4Gain",  2.5f }, { "band4Q", 0.71f }
        }},
        { "Vocals", "Vocal Air & Silk", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 100.0f }, { EqParamIDs::lowCutSlope, 1.0f },
            { "band1Freq", 220.0f },  { "band1Gain", -1.8f }, { "band1Q", 1.2f },
            { "band2Freq", 1200.0f }, { "band2Gain",  1.0f }, { "band2Q", 0.9f },
            { "band4Freq", 12500.0f },{ "band4Gain",  3.8f }, { "band4Q", 0.65f }
        }},
        { "Vocals", "Vocal De-Harsh", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 90.0f }, { EqParamIDs::lowCutSlope, 1.0f },
            { "band1Freq", 320.0f },  { "band1Gain", -1.5f }, { "band1Q", 1.5f },
            { "band3Freq", 3100.0f }, { "band3Gain", -3.2f }, { "band3Q", 2.8f },
            { "band4Freq", 7200.0f }, { "band4Gain", -2.0f }, { "band4Q", 2.0f }, { "band4Type", 0.0f }
        }},
        { "Vocals", "Rap / Hip-Hop Cut", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 110.0f }, { EqParamIDs::lowCutSlope, 3.0f }, // 24 dB/oct
            { "band1Freq", 380.0f },  { "band1Gain", -2.8f }, { "band1Q", 1.6f },
            { "band2Freq", 1800.0f }, { "band2Gain",  2.4f }, { "band2Q", 1.2f },
            { "band3Freq", 4800.0f }, { "band3Gain",  3.0f }, { "band3Q", 1.4f },
            { "band4Freq", 11500.0f },{ "band4Gain",  2.2f }, { "band4Q", 0.71f }
        }},
        { "Vocals", "Backing Vocals Tuck", {
            { EqParamIDs::lowCutOn, 1.0f },  { EqParamIDs::lowCutFreq, 180.0f },  { EqParamIDs::lowCutSlope, 2.0f }, // 18 dB/oct
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 9500.0f }, { EqParamIDs::highCutSlope, 1.0f },
            { "band2Freq", 1600.0f }, { "band2Gain", -2.2f }, { "band2Q", 1.0f },
            { "band3Freq", 3400.0f }, { "band3Gain", -2.5f }, { "band3Q", 1.1f }
        }},

        // --- DRUMS ---
        { "Drums", "Kick Punch", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 30.0f }, { EqParamIDs::lowCutSlope, 3.0f }, // 24 dB/oct
            { "band0Type", 0.0f }, { "band0Freq", 62.0f },  { "band0Gain",  3.5f }, { "band0Q", 1.3f },
            { "band1Freq", 340.0f },  { "band1Gain", -4.2f }, { "band1Q", 1.6f },
            { "band3Freq", 3800.0f }, { "band3Gain",  3.0f }, { "band3Q", 1.5f }
        }},
        { "Drums", "Kick Sub & Click", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 26.0f }, { EqParamIDs::lowCutSlope, 3.0f },
            { "band0Type", 0.0f }, { "band0Freq", 52.0f },  { "band0Gain",  4.0f }, { "band0Q", 1.4f },
            { "band1Freq", 260.0f },  { "band1Gain", -5.0f }, { "band1Q", 1.8f },
            { "band3Freq", 4800.0f }, { "band3Gain",  3.8f }, { "band3Q", 1.6f }
        }},
        { "Drums", "Snare Crack", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 110.0f }, { EqParamIDs::lowCutSlope, 1.0f },
            { "band0Type", 0.0f }, { "band0Freq", 205.0f }, { "band0Gain",  2.8f }, { "band0Q", 1.6f },
            { "band1Freq", 620.0f },  { "band1Gain", -3.2f }, { "band1Q", 1.8f },
            { "band3Freq", 4200.0f }, { "band3Gain",  3.4f }, { "band3Q", 1.2f },
            { "band4Freq", 9500.0f }, { "band4Gain",  2.2f }, { "band4Q", 0.75f }
        }},
        { "Drums", "Hi-Hat & Cymbals Clean", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 380.0f }, { EqParamIDs::lowCutSlope, 2.0f },
            { "band3Freq", 5200.0f }, { "band3Gain", -1.8f }, { "band3Q", 2.0f },
            { "band4Freq", 12000.0f },{ "band4Gain",  2.6f }, { "band4Q", 0.71f }
        }},
        { "Drums", "Drum Bus Punch & Air", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 28.0f }, { EqParamIDs::lowCutSlope, 1.0f },
            { "band0Freq", 72.0f },   { "band0Gain",  2.0f }, { "band0Q", 0.8f },
            { "band1Freq", 360.0f },  { "band1Gain", -2.0f }, { "band1Q", 1.2f },
            { "band3Freq", 3200.0f }, { "band3Gain",  1.6f }, { "band3Q", 1.0f },
            { "band4Freq", 10500.0f },{ "band4Gain",  2.4f }, { "band4Q", 0.71f }
        }},

        // --- BASS ---
        { "Bass", "Bass Tightness", {
            { EqParamIDs::lowCutOn, 1.0f },  { EqParamIDs::lowCutFreq, 34.0f },   { EqParamIDs::lowCutSlope, 3.0f },
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 4800.0f }, { EqParamIDs::highCutSlope, 1.0f },
            { "band0Type", 0.0f }, { "band0Freq", 85.0f },  { "band0Gain",  2.4f }, { "band0Q", 1.1f },
            { "band2Freq", 920.0f },  { "band2Gain",  2.2f }, { "band2Q", 1.3f }
        }},
        { "Bass", "808 Sub Weight", {
            { EqParamIDs::lowCutOn, 1.0f },  { EqParamIDs::lowCutFreq, 25.0f },   { EqParamIDs::lowCutSlope, 3.0f },
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 2200.0f }, { EqParamIDs::highCutSlope, 0.0f },
            { "band0Type", 0.0f }, { "band0Freq", 48.0f },  { "band0Gain",  3.2f }, { "band0Q", 1.2f },
            { "band1Freq", 210.0f },  { "band1Gain", -2.4f }, { "band1Q", 1.4f },
            { "band2Freq", 780.0f },  { "band2Gain",  2.6f }, { "band2Q", 1.1f }
        }},
        { "Bass", "Picked Rock Bass", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 40.0f }, { EqParamIDs::lowCutSlope, 2.0f },
            { "band0Type", 0.0f }, { "band0Freq", 95.0f },  { "band0Gain",  2.0f }, { "band0Q", 1.0f },
            { "band1Freq", 320.0f },  { "band1Gain", -2.6f }, { "band1Q", 1.5f },
            { "band2Freq", 1300.0f }, { "band2Gain",  3.4f }, { "band2Q", 1.2f },
            { "band3Freq", 2900.0f }, { "band3Gain",  2.2f }, { "band3Q", 1.5f }
        }},

        // --- GUITAR ---
        { "Guitar", "Acoustic Warmth", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 75.0f }, { EqParamIDs::lowCutSlope, 1.0f },
            { "band1Freq", 185.0f },  { "band1Gain",  1.8f }, { "band1Q", 0.9f },
            { "band2Freq", 850.0f },  { "band2Gain", -1.5f }, { "band2Q", 1.4f },
            { "band4Freq", 9000.0f }, { "band4Gain",  2.4f }, { "band4Q", 0.71f }
        }},
        { "Guitar", "Electric Rhythm Tight", {
            { EqParamIDs::lowCutOn, 1.0f },  { EqParamIDs::lowCutFreq, 95.0f },   { EqParamIDs::lowCutSlope, 3.0f },
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 8200.0f }, { EqParamIDs::highCutSlope, 1.0f },
            { "band1Freq", 240.0f },  { "band1Gain", -2.5f }, { "band1Q", 1.4f },
            { "band2Freq", 1600.0f }, { "band2Gain",  2.2f }, { "band2Q", 1.1f },
            { "band3Freq", 4200.0f }, { "band3Gain", -1.8f }, { "band3Q", 2.4f }
        }},
        { "Guitar", "Lead Solo Cut", {
            { EqParamIDs::lowCutOn, 1.0f },  { EqParamIDs::lowCutFreq, 130.0f },  { EqParamIDs::lowCutSlope, 2.0f },
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 9500.0f }, { EqParamIDs::highCutSlope, 0.0f },
            { "band2Freq", 1400.0f }, { "band2Gain",  3.0f }, { "band2Q", 1.0f },
            { "band3Freq", 3200.0f }, { "band3Gain",  2.6f }, { "band3Q", 1.2f }
        }},
        { "Guitar", "Clean Shimmer", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 85.0f }, { EqParamIDs::lowCutSlope, 0.0f },
            { "band1Freq", 300.0f },  { "band1Gain", -1.8f }, { "band1Q", 1.2f },
            { "band3Freq", 4500.0f }, { "band3Gain",  2.0f }, { "band3Q", 0.9f },
            { "band4Freq", 11000.0f },{ "band4Gain",  3.0f }, { "band4Q", 0.71f }
        }},

        // --- KEYS & SYNTH ---
        { "Keys & Synth", "Piano Clarity", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 55.0f }, { EqParamIDs::lowCutSlope, 0.0f },
            { "band1Freq", 280.0f },  { "band1Gain", -2.0f }, { "band1Q", 1.2f },
            { "band3Freq", 3200.0f }, { "band3Gain",  1.8f }, { "band3Q", 1.0f },
            { "band4Freq", 10000.0f },{ "band4Gain",  2.2f }, { "band4Q", 0.71f }
        }},
        { "Keys & Synth", "Pad Wide Space", {
            { EqParamIDs::lowCutOn, 1.0f },  { EqParamIDs::lowCutFreq, 140.0f },  { EqParamIDs::lowCutSlope, 1.0f },
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 12000.0f }, { EqParamIDs::highCutSlope, 0.0f },
            { "band1Freq", 420.0f },  { "band1Gain", -2.2f }, { "band1Q", 1.0f },
            { "band2Freq", 1800.0f }, { "band2Gain", -1.6f }, { "band2Q", 0.9f },
            { "band4Freq", 8500.0f }, { "band4Gain",  2.0f }, { "band4Q", 0.71f }
        }},
        { "Keys & Synth", "Synth Lead Bite", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 120.0f }, { EqParamIDs::lowCutSlope, 1.0f },
            { "band2Freq", 1100.0f }, { "band2Gain",  1.8f }, { "band2Q", 1.1f },
            { "band3Freq", 3600.0f }, { "band3Gain",  3.2f }, { "band3Q", 1.3f },
            { "band4Freq", 11000.0f },{ "band4Gain",  1.8f }, { "band4Q", 0.71f }
        }},

        // --- MIX BUS ---
        { "Mix Bus", "De-Mud Mix Bus", {
            { "band1Freq", 270.0f },  { "band1Gain", -2.5f }, { "band1Q", 1.1f },
            { "band3Freq", 2600.0f }, { "band3Gain",  1.4f }, { "band3Q", 0.9f },
            { "band4Freq", 11500.0f },{ "band4Gain",  1.8f }, { "band4Q", 0.71f }
        }},
        { "Mix Bus", "Gentle Smile Curve", {
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 24.0f }, { EqParamIDs::lowCutSlope, 0.0f },
            { "band0Freq", 75.0f },   { "band0Gain",  1.6f }, { "band0Q", 0.71f },
            { "band2Freq", 750.0f },  { "band2Gain", -0.9f }, { "band2Q", 0.8f },
            { "band4Freq", 10500.0f },{ "band4Gain",  1.8f }, { "band4Q", 0.71f }
        }},
        { "Mix Bus", "Warm Analog Tilt", {
            { "band0Freq", 120.0f },  { "band0Gain",  1.5f }, { "band0Q", 0.6f },
            { "band3Freq", 3500.0f }, { "band3Gain", -0.8f }, { "band3Q", 0.8f },
            { "band4Freq", 12000.0f },{ "band4Gain", -1.2f }, { "band4Q", 0.71f }
        }},

        // --- MASTERING ---
        { "Mastering", "Master Bus Polish (Lin)", {
            { EqParamIDs::zeroLatency, 0.0f },
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 28.0f }, { EqParamIDs::lowCutSlope, 2.0f }, // 18 dB/oct
            { "band0Freq", 60.0f },   { "band0Gain",  1.2f }, { "band0Q", 0.71f },
            { "band1Freq", 250.0f },  { "band1Gain", -0.8f }, { "band1Q", 1.2f },
            { "band4Freq", 12000.0f },{ "band4Gain",  1.5f }, { "band4Q", 0.71f }
        }},
        { "Mastering", "Linear Air & Weight", {
            { EqParamIDs::zeroLatency, 0.0f },
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 24.0f }, { EqParamIDs::lowCutSlope, 3.0f }, // 24 dB/oct
            { "band0Freq", 55.0f },   { "band0Gain",  1.0f }, { "band0Q", 0.71f },
            { "band2Freq", 1100.0f }, { "band2Gain",  0.5f }, { "band2Q", 0.7f },
            { "band4Freq", 14000.0f },{ "band4Gain",  2.0f }, { "band4Q", 0.65f }
        }},
        { "Mastering", "Gentle 6dB Sub Roll-Off", {
            { EqParamIDs::zeroLatency, 0.0f },
            { EqParamIDs::lowCutOn, 1.0f }, { EqParamIDs::lowCutFreq, 32.0f }, { EqParamIDs::lowCutSlope, 0.0f },
            { "band1Freq", 300.0f },  { "band1Gain", -0.6f }, { "band1Q", 1.0f },
            { "band4Freq", 11000.0f },{ "band4Gain",  1.0f }, { "band4Q", 0.71f }
        }},

        // --- FX ---
        { "FX", "Radio / Telephone", {
            { EqParamIDs::lowCutOn, 1.0f },  { EqParamIDs::lowCutFreq, 440.0f },  { EqParamIDs::lowCutSlope, 5.0f }, // 36 dB/oct
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 3300.0f }, { EqParamIDs::highCutSlope, 5.0f },
            { "band2Freq", 1450.0f }, { "band2Gain",  5.5f }, { "band2Q", 1.4f }
        }},
        { "FX", "Lo-Fi Vintage Vinyl", {
            { EqParamIDs::lowCutOn, 1.0f },  { EqParamIDs::lowCutFreq, 180.0f },  { EqParamIDs::lowCutSlope, 2.0f },
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 5400.0f }, { EqParamIDs::highCutSlope, 2.0f },
            { "band1Freq", 480.0f },  { "band1Gain",  2.8f }, { "band1Q", 1.0f },
            { "band2Freq", 2100.0f }, { "band2Gain", -2.4f }, { "band2Q", 1.2f }
        }},
        { "FX", "Underwater Muffled", {
            { EqParamIDs::highCutOn, 1.0f }, { EqParamIDs::highCutFreq, 520.0f }, { EqParamIDs::highCutSlope, 3.0f },
            { "band0Freq", 110.0f },  { "band0Gain",  3.0f }, { "band0Q", 0.9f }
        }}
    };
}

//==============================================================================
// 2.5) INFOBULLES INTERACTIVES FAÇON FABFILTER DE MEOW EQ
//==============================================================================
std::vector<MeowTutorialStep> MeowEqMainView::createTutorialSteps()
{
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    std::vector<MeowTutorialStep> hints {
        { u8 ("PRESETS"),          u8 ("Voici des presets pour démarrer, mais utilisez déjà vos oreilles avant !"), [this] { return presetBar.getBounds(); } },
        { u8 ("Courbe EQ"),        u8 ("Glisse les points 1-5 et LC/HC (vertical sur LC/HC = Q, molette = Q, Ctrl+molette = Pente, double-clic sur un bord = activer Cut)."), [this] { return crtScreen.getBounds(); } },
        { u8 ("BYPASS"),           u8 ("Coupe ou réactive l'EQ instantanément (sans clic) pour comparer avant/après."), [this] { return bypassBtn.getBounds(); } },
        { u8 ("PHASE CORRECTION"), u8 ("Active le moteur FIR à phase linéaire (zéro déphasage, idéal sur Master / Mix Bus)."), [this] { return linPhaseBtn.getBounds(); } },
        { u8 ("PHASE VIEW"),       u8 ("Affiche en pointillés la courbe de phase réelle de tes filtres."), [this] { return phaseCurveBtn.getBounds(); } },
        { u8 ("ANALYZER"),         u8 ("Affiche ou masque le spectre audio temps réel derrière la courbe EQ."), [this] { return analyzerBtn.getBounds(); } },
        { u8 ("LOW CUT (Pro-Q 4)"),u8 ("Coupe-bas 6 à 96 dB/oct + Brickwall avec Q résonant. Aussi déplaçable directement via le point LC sur l'écran !"), [this] { return lowCutOnBtn.getBounds().getUnion (lowCutFreqKnob.getBounds()).getUnion (lowCutQKnob.getBounds()).getUnion (lowCutSlopeBox.getBounds()).expanded (4, 8); } },
        { u8 ("HIGH CUT (Pro-Q 4)"),u8 ("Coupe-haut 6 à 96 dB/oct + Brickwall avec Q résonant. Aussi déplaçable directement via le point HC sur l'écran !"), [this] { return highCutOnBtn.getBounds().getUnion (highCutFreqKnob.getBounds()).getUnion (highCutQKnob.getBounds()).getUnion (highCutSlopeBox.getBounds()).expanded (4, 8); } },
        { u8 ("OUTPUT"),           u8 ("Ajuste le volume final après égalisation (-24 à +12 dB, double-clic = 0 dB)."), [this] { return outputPanelArea; } },
        { u8 ("OVERSAMPLING 2x"),  u8 ("Suréchantillonnage 2x en mode Zero Latency : garde les courbes parfaitement symétriques jusqu'à 20 kHz."), [this] { return osBadge.getBounds(); } },
        { u8 ("Aide Interactive"), u8 ("Clique sur le chat pour activer ou désactiver les infobulles au survol."), [this] { return catBtn.getBounds(); } }
    };

    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        hints.push_back ({
            u8 ("Bande ") + juce::String (b + 1),
            u8 ("Active/coupe la bande, choisis sa forme (Bell, Shelf, Cut, Notch) et règle Gain, Freq et Q."),
            [this, b] { return bandColumns[(size_t) b]; }
        });
    }
    return hints;
}

//==============================================================================
// 3) VUE PRINCIPALE MEOW EQ (GUNPOWDER PRO v3)
//==============================================================================
MeowEqMainView::MeowEqMainView (MeowEqAudioProcessor& p)
    : audioProcessor (p),
      presetManager (p.apvts, "MEOW EQ", createFactoryPresets()),
      presetBrowser (presetManager),
      presetBar (presetManager, presetBrowser),
      crtScreen (p),
      osBadge (p.apvts, EqParamIDs::oversampling, EqParamIDs::osChoices),
      tutorialOverlay ("MeowEq",
                       juce::String::fromUTF8 ("Bienvenue dans MEOW EQ"),
                       juce::String::fromUTF8 ("L'aide interactive est activée : survole n'importe quel contrôle pour voir son rôle.\nTu peux la désactiver à tout moment avec le petit chat en bas à droite."),
                       createTutorialSteps())
{
    setOpaque (true);
    setLookAndFeel (&meowLaf);

    themeListener = [this]
    {
        meowLaf.refreshThemeColours();
        repaint();
        crtScreen.repaint();
        outputMeter.repaint();
        presetBar.repaint();
        presetBrowser.repaint();
        osBadge.repaint();
        catBtn.repaint();
        tutorialOverlay.repaint();
    };
    MeowThemeManager::getInstance().addListener (&themeListener);

    // Barre supérieure : Presets + Bypass + Bouton Thème + Phase Correction / Phase View / Analyzer
    addAndMakeVisible (presetBar);

    bypassBtn.setToggleState (audioProcessor.apvts.getRawParameterValue (EqParamIDs::eqIn)->load() < 0.5f,
                              juce::dontSendNotification);
    bypassBtn.onClick = [this]
    {
        const bool bypassed = bypassBtn.getToggleState();
        if (auto* param = audioProcessor.apvts.getParameter (EqParamIDs::eqIn))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (bypassed ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    };
    addAndMakeVisible (bypassBtn);
    addAndMakeVisible (themeBtn);

    linPhaseBtn.setToggleState (audioProcessor.apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() < 0.5f,
                                juce::dontSendNotification);
    linPhaseBtn.onClick = [this]
    {
        const bool linOn = linPhaseBtn.getToggleState();
        if (auto* param = audioProcessor.apvts.getParameter (EqParamIDs::zeroLatency))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (linOn ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    };
    addAndMakeVisible (linPhaseBtn);

    phaseCurveBtn.onClick = [this] { crtScreen.setShowPhase (phaseCurveBtn.getToggleState()); };
    addAndMakeVisible (phaseCurveBtn);

    analyzerBtn.setToggleState (true, juce::dontSendNotification);
    analyzerBtn.onClick = [this] { crtScreen.setShowAnalyzer (analyzerBtn.getToggleState()); };
    addAndMakeVisible (analyzerBtn);

    // Grand écran moderne + panneau Output à droite
    crtScreen.onBandSelected = [this] (int idx) { selectBand (idx); };
    addAndMakeVisible (crtScreen);

    setupKnob (outputKnob, 0, 0.0, true, 1, 190); // HeroWheel 3D (rôle 0 = primary)
    addAndMakeVisible (outputMeter);

    // Section FILTERS (bas gauche, façon Pro-Q 4 : ON/OFF + FREQ + Q résonance + 10 pentes)
    addAndMakeVisible (lowCutOnBtn);
    addAndMakeVisible (highCutOnBtn);
    setupKnob (lowCutFreqKnob,  1,    80.0, false, 0, 280);
    setupKnob (highCutFreqKnob, 1, 16000.0, false, 0, 280);
    setupKnob (lowCutQKnob,     1,    0.71, false, 2, 185);
    setupKnob (highCutQKnob,    1,    0.71, false, 2, 185);
    lowCutSlopeBox .addItemList (EqParamIDs::slopeChoices, 1);
    highCutSlopeBox.addItemList (EqParamIDs::slopeChoices, 1);
    lowCutSlopeBox .setJustificationType (juce::Justification::centred);
    highCutSlopeBox.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (lowCutSlopeBox);
    addAndMakeVisible (highCutSlopeBox);

    // Section 5-BAND EQUALIZER (bas droite)
    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const auto& spec = EqParamIDs::bands[(size_t) b];
        const int role = 2 + b;

        bandOnBtns[(size_t) b] = std::make_unique<MeowPushButton> (
            spec.shortName, MeowPushButton::Style::PowerPill3D, role);
        addAndMakeVisible (*bandOnBtns[(size_t) b]);

        bandTypeBoxes[(size_t) b].addItemList (EqParamIDs::bandTypeChoices, 1);
        bandTypeBoxes[(size_t) b].setJustificationType (juce::Justification::centred);
        bandTypeBoxes[(size_t) b].onChange = [this, b]
        {
            selectBand (b);
            refreshControlEnabledStates();
        };
        addAndMakeVisible (bandTypeBoxes[(size_t) b]);

        setupKnob (bandGainKnobs[(size_t) b], role, 0.0,              true,  0, 175);
        setupKnob (bandFreqKnobs[(size_t) b], role, spec.defaultFreq, false, 0, 280);
        setupKnob (bandQKnobs   [(size_t) b], role, spec.defaultQ,    false, 2, 185);

        bandGainKnobs[(size_t) b].onDragStart = [this, b] { selectBand (b); };
        bandFreqKnobs[(size_t) b].onDragStart = [this, b] { selectBand (b); };
        bandQKnobs   [(size_t) b].onDragStart = [this, b] { selectBand (b); };
    }

    addChildComponent (presetBrowser);

    addAndMakeVisible (osBadge);
    tutorialOverlay.onActiveChanged = [this] (bool on) { catBtn.setActive (on); };
    tutorialOverlay.isSuppressed    = [this] { return presetBrowser.isVisible(); };
    catBtn.onClick = [this] { tutorialOverlay.toggleHelp(); };
    addAndMakeVisible (catBtn);
    addChildComponent (tutorialOverlay);

    // Attachments APVTS
    lowCutOnAtt    = std::make_unique<ButtonAtt> (audioProcessor.apvts, EqParamIDs::lowCutOn,     lowCutOnBtn);
    highCutOnAtt   = std::make_unique<ButtonAtt> (audioProcessor.apvts, EqParamIDs::highCutOn,    highCutOnBtn);
    outputAtt      = std::make_unique<SliderAtt> (audioProcessor.apvts, EqParamIDs::outputGain,   outputKnob);
    lowCutFreqAtt  = std::make_unique<SliderAtt> (audioProcessor.apvts, EqParamIDs::lowCutFreq,   lowCutFreqKnob);
    highCutFreqAtt = std::make_unique<SliderAtt> (audioProcessor.apvts, EqParamIDs::highCutFreq,  highCutFreqKnob);
    lowCutQAtt     = std::make_unique<SliderAtt> (audioProcessor.apvts, EqParamIDs::lowCutQ,      lowCutQKnob);
    highCutQAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, EqParamIDs::highCutQ,     highCutQKnob);
    lowCutSlopeAtt = std::make_unique<ComboAtt>  (audioProcessor.apvts, EqParamIDs::lowCutSlope,  lowCutSlopeBox);
    highCutSlopeAtt= std::make_unique<ComboAtt>  (audioProcessor.apvts, EqParamIDs::highCutSlope, highCutSlopeBox);

    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const auto& spec = EqParamIDs::bands[(size_t) b];
        bandOnAtts  [(size_t) b] = std::make_unique<ButtonAtt> (audioProcessor.apvts, spec.onId,   *bandOnBtns[(size_t) b]);
        bandTypeAtts[(size_t) b] = std::make_unique<ComboAtt>  (audioProcessor.apvts, spec.typeId,  bandTypeBoxes[(size_t) b]);
        bandGainAtts[(size_t) b] = std::make_unique<SliderAtt> (audioProcessor.apvts, spec.gainId,  bandGainKnobs[(size_t) b]);
        bandFreqAtts[(size_t) b] = std::make_unique<SliderAtt> (audioProcessor.apvts, spec.freqId,  bandFreqKnobs[(size_t) b]);
        bandQAtts   [(size_t) b] = std::make_unique<SliderAtt> (audioProcessor.apvts, spec.qId,     bandQKnobs[(size_t) b]);
    }

    selectBand (0);
    refreshControlEnabledStates();

    startTimerHz (60);
}

MeowEqMainView::~MeowEqMainView()
{
    audioProcessor.setSoloBand (-1); // Coupe toujours le Solo proprement si on ferme la fenêtre
    stopTimer();
    MeowThemeManager::getInstance().removeListener (&themeListener);
    setLookAndFeel (nullptr);
}

void MeowEqMainView::setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 64, 15);
    s.setDoubleClickReturnValue (true, defaultVal);
    s.setMouseDragSensitivity (dragSensitivity);
    s.getProperties().set (MeowTheme::propAccentRole, accentRole);
    s.getProperties().set (MeowTheme::propBipolar,    bipolar);
    s.getProperties().set (MeowTheme::propKnobStyle,  knobStyle);
    addAndMakeVisible (s);
}

void MeowEqMainView::selectBand (int idx)
{
    selectedBand = juce::jlimit (0, EqParamIDs::numEqBands - 1, idx);
    crtScreen.setSelectedBand (selectedBand);
    repaint();
}

void MeowEqMainView::refreshControlEnabledStates()
{
    const bool lcOn    = audioProcessor.apvts.getRawParameterValue (EqParamIDs::lowCutOn)->load() > 0.5f;
    const bool hcOn    = audioProcessor.apvts.getRawParameterValue (EqParamIDs::highCutOn)->load() > 0.5f;
    const int  lcSlope = (int) audioProcessor.apvts.getRawParameterValue (EqParamIDs::lowCutSlope)->load();
    const int  hcSlope = (int) audioProcessor.apvts.getRawParameterValue (EqParamIDs::highCutSlope)->load();

    const bool lcQEn = lcOn && EqParamIDs::slopeUsesQ (lcSlope);
    const bool hcQEn = hcOn && EqParamIDs::slopeUsesQ (hcSlope);
    const bool filterStateChanged = (lowCutFreqKnob.isEnabled()  != lcOn)
                                 || (lowCutQKnob.isEnabled()     != lcQEn)
                                 || (highCutFreqKnob.isEnabled() != hcOn)
                                 || (highCutQKnob.isEnabled()    != hcQEn);

    lowCutFreqKnob .setEnabled (lcOn);
    lowCutQKnob    .setEnabled (lcQEn);
    lowCutSlopeBox .setEnabled (lcOn);
    highCutFreqKnob.setEnabled (hcOn);
    highCutQKnob   .setEnabled (hcQEn);
    highCutSlopeBox.setEnabled (hcOn);

    if (filterStateChanged)
        repaint (filterPanelArea);

    bool bandStateChanged = false;
    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        const auto& spec = EqParamIDs::bands[(size_t) b];
        const bool bOn    = audioProcessor.apvts.getRawParameterValue (spec.onId)->load() > 0.5f;
        const int typeIdx = (int) audioProcessor.apvts.getRawParameterValue (spec.typeId)->load();
        const bool gEn    = bOn && EqParamIDs::bandTypeUsesGain (typeIdx);

        if (bandGainKnobs[(size_t) b].isEnabled() != gEn
            || bandFreqKnobs[(size_t) b].isEnabled() != bOn
            || bandQKnobs[(size_t) b].isEnabled() != bOn)
            bandStateChanged = true;

        bandGainKnobs[(size_t) b].setEnabled (gEn);
        bandFreqKnobs[(size_t) b].setEnabled (bOn);
        bandQKnobs   [(size_t) b].setEnabled (bOn);
    }

    if (bandStateChanged)
        repaint (bandsPanelArea);
}

void MeowEqMainView::timerCallback()
{
    const bool isBypassed = audioProcessor.apvts.getRawParameterValue (EqParamIDs::eqIn)->load() < 0.5f;
    if (bypassBtn.getToggleState() != isBypassed)
        bypassBtn.setToggleState (isBypassed, juce::dontSendNotification);

    const bool linPhaseOn = audioProcessor.apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() < 0.5f;
    if (linPhaseBtn.getToggleState() != linPhaseOn)
        linPhaseBtn.setToggleState (linPhaseOn, juce::dontSendNotification);

    refreshControlEnabledStates();

    // Mise à jour immédiate du texte en bas à gauche & du badge Oversampling
    const int curZeroLat = (audioProcessor.apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() > 0.5f) ? 1 : 0;
    if (curZeroLat != lastFooterZeroLat)
    {
        lastFooterZeroLat = curZeroLat;
        repaint (footerArea);
    }

    const int curOs = (int) audioProcessor.apvts.getRawParameterValue (EqParamIDs::oversampling)->load();
    if (curOs != lastOsMode)
    {
        lastOsMode = curOs;
        osBadge.repaint();
    }

    const int  n = audioProcessor.pullMonitorSamples (pullBuf.data(), (int) pullBuf.size());
    const bool rtaActive = crtScreen.feedAudioSamples (n > 0 ? pullBuf.data() : nullptr, n);

    const bool meterWasIdle = outputMeter.isIdle();
    outputMeter.setLevels (audioProcessor.consumePeakLevel (0), audioProcessor.consumePeakLevel (1));
    if (! meterWasIdle || ! outputMeter.isIdle())
        outputMeter.repaint();

    // En idle total, on ne repeint l'écran que si le RTA bouge OU si un paramètre EQ a changé !
    if (rtaActive || n > 0 || crtScreen.hasParametersChanged())
        crtScreen.repaint();
}

//==============================================================================
void MeowEqMainView::resized()
{
    presetBrowser.setBounds (getLocalBounds());
    tutorialOverlay.setBounds (getLocalBounds());

    auto area = getLocalBounds();
    footerArea = area.removeFromBottom (38);
    catBtn .setBounds (footerArea.getRight() - 56, footerArea.getY() + 3, 36, footerArea.getHeight() - 6);
    osBadge.setBounds (catBtn.getX() - 84, footerArea.getCentreY() - 11, 74, 22);

    auto body = area.reduced (16, 10);

    // --- 1) BARRE SUPÉRIEURE PRO + BOUTON THÈME SPECTRE ---
    topBarArea = body.removeFromTop (36);
    auto topLeft  = topBarArea.withWidth (510);
    auto topRight = topBarArea.withTrimmedLeft (topBarArea.getWidth() - 446);

    presetBar.setBounds (topLeft.removeFromLeft (330).reduced (0, 2));
    topLeft.removeFromLeft (10);
    bypassBtn.setBounds (topLeft.removeFromLeft (94).reduced (0, 2));
    topLeft.removeFromLeft (10);
    themeBtn .setBounds (topLeft.removeFromLeft (44).withSizeKeepingCentre (44, 24));

    analyzerBtn  .setBounds (topRight.removeFromRight (114).reduced (0, 2));
    topRight.removeFromRight (8);
    phaseCurveBtn.setBounds (topRight.removeFromRight (126).reduced (0, 2));
    topRight.removeFromRight (8);
    linPhaseBtn  .setBounds (topRight.removeFromRight (172).reduced (0, 2));

    body.removeFromTop (10);

    // --- 2) ZONE HAUTE : GRAND ÉCRAN MODERNE + PANNEAU OUTPUT DROITE ---
    auto upperDeck = body.removeFromTop (306);
    outputPanelArea = upperDeck.removeFromRight (168);
    upperDeck.removeFromRight (12);
    crtScreen.setBounds (upperDeck);

    auto outIn = outputPanelArea.reduced (10, 12);
    auto meterZone = outIn.removeFromRight (22);
    outputMeter.setBounds (meterZone.withTrimmedTop (18).withTrimmedBottom (4));
    outIn.removeFromRight (6);
    outputKnob.setBounds (outIn.withTrimmedTop (24).withSizeKeepingCentre (116, 126));

    body.removeFromTop (12);

    // --- 3) ZONE BASSE : FILTERS (gauche) + 5-BAND EQUALIZER (droite) ---
    filterPanelArea = body.removeFromLeft (232);
    body.removeFromLeft (12);
    bandsPanelArea = body;

    {
        auto fIn = filterPanelArea.withTrimmedTop (22).reduced (8, 6);
        auto lcCol = fIn.removeFromLeft (fIn.getWidth() / 2).reduced (4, 0);
        auto hcCol = fIn.reduced (4, 0);

        lowCutOnBtn   .setBounds (lcCol.removeFromTop (24));
        lcCol.removeFromTop (12);
        lowCutFreqKnob.setBounds (lcCol.removeFromTop (76).withSizeKeepingCentre (78, 76));
        lcCol.removeFromTop (10);
        lowCutQKnob   .setBounds (lcCol.removeFromTop (56).withSizeKeepingCentre (66, 56));
        lcCol.removeFromTop (3);
        lowCutSlopeBox.setBounds (lcCol.removeFromTop (22).reduced (2, 0));

        highCutOnBtn   .setBounds (hcCol.removeFromTop (24));
        hcCol.removeFromTop (12);
        highCutFreqKnob.setBounds (hcCol.removeFromTop (76).withSizeKeepingCentre (78, 76));
        hcCol.removeFromTop (10);
        highCutQKnob   .setBounds (hcCol.removeFromTop (56).withSizeKeepingCentre (66, 56));
        hcCol.removeFromTop (3);
        highCutSlopeBox.setBounds (hcCol.removeFromTop (22).reduced (2, 0));
    }

    {
        auto bIn = bandsPanelArea.withTrimmedTop (22).reduced (8, 6);
        const int colW = bIn.getWidth() / EqParamIDs::numEqBands;

        for (int b = 0; b < EqParamIDs::numEqBands; ++b)
        {
            auto col = bIn.removeFromLeft (b == EqParamIDs::numEqBands - 1 ? bIn.getWidth() : colW);
            bandColumns[(size_t) b] = col.reduced (4, 0);

            auto c = bandColumns[(size_t) b];
            auto headerRow = c.removeFromTop (26);
            bandOnBtns[(size_t) b]->setBounds (headerRow.removeFromLeft (46));
            headerRow.removeFromLeft (5);
            bandTypeBoxes[(size_t) b].setBounds (headerRow.reduced (0, 1));

            c.removeFromTop (14);
            auto midKnobs = c.removeFromTop (88);
            auto leftK = midKnobs.removeFromLeft (midKnobs.getWidth() / 2);
            bandGainKnobs[(size_t) b].setBounds (leftK.withSizeKeepingCentre (74, 84));
            bandFreqKnobs[(size_t) b].setBounds (midKnobs.withSizeKeepingCentre (74, 84));

            c.removeFromTop (14);
            bandQKnobs[(size_t) b].setBounds (c.withSizeKeepingCentre (66, 66));
        }
    }

    if (! tutorialChecked && getWidth() > 0 && getHeight() > 0)
    {
        tutorialChecked = true;
        tutorialOverlay.startIfFirstLaunch();
    }
}

//==============================================================================
void MeowEqMainView::paint (juce::Graphics& g)
{
    MeowDraw::drawGunpowderChassisFast (g, getWidth(), getHeight());

    MeowDraw::drawScrew (g, 10.0f, 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, 10.0f);
    MeowDraw::drawScrew (g, 10.0f, (float) getHeight() - 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, (float) getHeight() - 10.0f);

    MeowDraw::drawRecessedPanel (g, outputPanelArea);
    MeowDraw::drawRecessedPanel (g, filterPanelArea);
    MeowDraw::drawRecessedPanel (g, bandsPanelArea);

    MeowDraw::drawSectionHeader (g, outputPanelArea.withHeight (22).reduced (8, 3), "OUTPUT");
    MeowDraw::drawKnobLabel (g, outputKnob, "GAIN", true);
    g.setColour (MeowTheme::silkMuted);
    g.setFont (juce::FontOptions (8.4f, juce::Font::bold));
    g.drawText ("OUT", outputMeter.getX() - 4, outputMeter.getY() - 13, outputMeter.getWidth() + 8, 12, juce::Justification::centred);

    MeowDraw::drawSectionHeader (g, filterPanelArea.withHeight (22).reduced (8, 3), "FILTERS");
    MeowDraw::drawKnobLabel (g, lowCutFreqKnob,  "FREQ", true);
    MeowDraw::drawKnobLabel (g, lowCutQKnob,     "Q",    true);
    MeowDraw::drawKnobLabel (g, highCutFreqKnob, "FREQ", true);
    MeowDraw::drawKnobLabel (g, highCutQKnob,    "Q",    true);

    MeowDraw::drawSectionHeader (g, bandsPanelArea.withHeight (22).reduced (8, 3), "5-BAND EQUALIZER");

    for (int b = 0; b < EqParamIDs::numEqBands; ++b)
    {
        auto col = bandColumns[(size_t) b];
        const bool isSel = (b == selectedBand);

        if (isSel)
        {
            g.setColour (juce::Colours::white.withAlpha (0.028f));
            g.fillRoundedRectangle (col.toFloat().expanded (2.0f, 2.0f), 5.0f);
            g.setColour (MeowTheme::bandColour (b).withAlpha (0.44f));
            g.drawRoundedRectangle (col.toFloat().expanded (2.0f, 2.0f), 5.0f, 1.0f);
        }

        if (b > 0)
        {
            g.setColour (MeowTheme::hairline.withAlpha (0.65f));
            g.drawVerticalLine (col.getX() - 4, (float) col.getY() + 4.0f, (float) col.getBottom() - 4.0f);
        }

        MeowDraw::drawKnobLabel (g, bandGainKnobs[(size_t) b], "GAIN", true);
        MeowDraw::drawKnobLabel (g, bandFreqKnobs[(size_t) b], "FREQ", true);
        MeowDraw::drawKnobLabel (g, bandQKnobs[(size_t) b],    "Q",    true);
    }

    const bool isZeroLat = audioProcessor.apvts.getRawParameterValue (EqParamIDs::zeroLatency)->load() > 0.5f;
    MeowDraw::drawCenteredFooter (g, footerArea,
                                  isZeroLat ? "ZERO LATENCY | 0 SMP" : "PHASE CORRECTION | 2048 SMP",
                                  "MEOW EQ",
                                  false);
}
