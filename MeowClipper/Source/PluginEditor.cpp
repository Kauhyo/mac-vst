/*
  ==============================================================================

    PluginEditor.cpp  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW CLIPPER (Classic Clipper+)

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String formatPeakDb (float db)
    {
        if (db <= -59.5f) return "-inf dB";
        return (db > 0.05f ? "+" : "") + juce::String (db, 1) + " dB";
    }
}

//==============================================================================
// 1) ÉCRAN MODERNE UNIFIÉ DE MEOW CLIPPER (Waveform + Courbe SLOPE + HUD)
//==============================================================================
MeowClipperScreen::MeowClipperScreen (MeowClipperAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    inHistoryDb .fill (-60.0f);
    outHistoryDb.fill (-60.0f);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void MeowClipperScreen::pushFrame (float smoothInDb, float smoothOutDb, float smoothClipDb, juce::uint32 blockCounter) noexcept
{
    if (blockCounter != lastBlockCounter)
    {
        lastBlockCounter = blockCounter;
        idleFrameCount   = 0;
    }
    else
    {
        ++idleFrameCount;
    }

    const bool stopped = (idleFrameCount > 10);
    const float tIn    = stopped ? -60.0f : juce::jlimit (-60.0f, 18.0f, smoothInDb);
    const float tOut   = stopped ? -60.0f : juce::jlimit (-60.0f, 12.0f, smoothOutDb);
    const float tClip  = stopped ?   0.0f : juce::jlimit (  0.0f, 36.0f, smoothClipDb);

    liveInDb   += (tIn   - liveInDb)   * (tIn   > liveInDb   ? 0.48f : 0.16f);
    liveOutDb  += (tOut  - liveOutDb)  * (tOut  > liveOutDb  ? 0.48f : 0.16f);
    liveClipDb += (tClip - liveClipDb) * (tClip > liveClipDb ? 0.50f : 0.18f);
    ballInDb   += (tIn   - ballInDb)   * (tIn   > ballInDb   ? 0.44f : 0.22f);
    if (liveClipDb < 0.02f) liveClipDb = 0.0f;

    inHistoryDb [(size_t) writeIdx] = liveInDb;
    outHistoryDb[(size_t) writeIdx] = liveOutDb;
    writeIdx = (writeIdx + 1) % historySize;
}

juce::Rectangle<float> MeowClipperScreen::getGlassArea() const { return getLocalBounds().toFloat().reduced (7.5f); }
juce::Rectangle<float> MeowClipperScreen::getPlotArea()  const { return getGlassArea().withTrimmedTop (22.0f).withTrimmedBottom (40.0f).reduced (10.0f, 5.0f); }
juce::Rectangle<float> MeowClipperScreen::getHudArea()   const { return getGlassArea().removeFromBottom (35.0f).reduced (8.0f, 4.0f); }

juce::Rectangle<float> MeowClipperScreen::getWaveArea() const
{
    auto p = getPlotArea();
    return p.withWidth (p.getWidth() * 0.67f - 4.0f);
}

juce::Rectangle<float> MeowClipperScreen::getCurveArea() const
{
    auto p = getPlotArea();
    return p.withTrimmedLeft (p.getWidth() * 0.67f + 4.0f);
}

juce::Rectangle<float> MeowClipperScreen::getScaleBadgeArea() const
{
    auto header = getGlassArea().withHeight (20.0f).reduced (10.0f, 1.5f);
    return { header.getRight() - 126.0f, header.getY() + 0.5f, 64.0f, header.getHeight() - 1.0f };
}

juce::Rectangle<int> MeowClipperScreen::getScaleBadgeBoundsInParent() const
{
    return getScaleBadgeArea().toNearestInt().translated (getX(), getY());
}

juce::Rectangle<int> MeowClipperScreen::getHudBoundsInParent() const
{
    return getHudArea().toNearestInt().translated (getX(), getY());
}

float MeowClipperScreen::getScaleRangeDb() const noexcept
{
    static constexpr float ranges[4] { 6.0f, 12.0f, 18.0f, 30.0f };
    return ranges[juce::jlimit (0, 3, scalePresetIdx)];
}

int MeowClipperScreen::getScaleStepDb() const noexcept
{
    static constexpr int steps[4] { 2, 3, 3, 6 };
    return steps[juce::jlimit (0, 3, scalePresetIdx)];
}

void MeowClipperScreen::showScaleMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader ("DISPLAY SCALE");
    menu.addItem (1, "6 dB   (2 dB / div)",  true, scalePresetIdx == 0);
    menu.addItem (2, "12 dB  (3 dB / div)",  true, scalePresetIdx == 1);
    menu.addItem (3, "18 dB  (3 dB / div)",  true, scalePresetIdx == 2);
    menu.addItem (4, "30 dB  (6 dB / div)",  true, scalePresetIdx == 3);

    juce::Component::SafePointer<MeowClipperScreen> safeThis (this);
    menu.showMenuAsync (juce::PopupMenu::Options()
                            .withTargetComponent (this)
                            .withTargetScreenArea (localAreaToGlobal (getScaleBadgeArea().toNearestInt())),
        [safeThis] (int chosen)
        {
            if (safeThis == nullptr) return;
            if (chosen >= 1 && chosen <= 4)
            {
                safeThis->scalePresetIdx = chosen - 1;
                safeThis->repaint();
            }
        });
}

void MeowClipperScreen::mouseMove (const juce::MouseEvent& e)
{
    const bool overScale = getScaleBadgeArea().contains (e.position);
    const bool overHud   = getHudArea().contains (e.position);
    const bool overWave  = ! overScale && ! overHud && getWaveArea().contains (e.position);

    if (overScale != hoveringScale || overHud != hoveringHud || overWave != hoveringWave)
    {
        hoveringScale = overScale;
        hoveringHud   = overHud;
        hoveringWave  = overWave;
        repaint();
    }

    if (overScale || overHud) setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else if (overWave)        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    else                      setMouseCursor (juce::MouseCursor::NormalCursor);
}

void MeowClipperScreen::mouseExit (const juce::MouseEvent&)
{
    if (hoveringScale || hoveringHud || hoveringWave)
    {
        hoveringScale = false;
        hoveringHud   = false;
        hoveringWave  = false;
        repaint();
    }
}

void MeowClipperScreen::mouseDown (const juce::MouseEvent& e)
{
    if (getScaleBadgeArea().contains (e.position))
    {
        showScaleMenu();
        return;
    }

    if (getHudArea().contains (e.position))
    {
        processor.requestResetMeters();
        repaint();
        return;
    }

    if (! getWaveArea().contains (e.position)) return;

    draggingCeil = true;
    lastDragPos  = e.position;
    dragCeilDb   = processor.apvts.getRawParameterValue (ClipperParamIDs::clipCeiling)->load();
    if (auto* p = processor.apvts.getParameter (ClipperParamIDs::clipCeiling))
        p->beginChangeGesture();
    repaint();
}

void MeowClipperScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingCeil) return;
    const float dy = e.position.y - lastDragPos.y;
    lastDragPos = e.position;

    const float fineScale = e.mods.isShiftDown() ? 0.25f : 1.0f;
    const auto wave = getWaveArea();
    const float pxPerDb = juce::jmax (3.5f, wave.getHeight() / (getScaleRangeDb() + 4.0f));
    dragCeilDb = juce::jlimit (-12.0f, 0.0f, dragCeilDb + (-dy / pxPerDb) * 0.65f * fineScale);

    if (auto* p = processor.apvts.getParameter (ClipperParamIDs::clipCeiling))
        p->setValueNotifyingHost (p->convertTo0to1 (dragCeilDb));
    repaint();
}

void MeowClipperScreen::mouseUp (const juce::MouseEvent&)
{
    if (! draggingCeil) return;
    if (auto* p = processor.apvts.getParameter (ClipperParamIDs::clipCeiling))
        p->endChangeGesture();
    draggingCeil = false;
    repaint();
}

void MeowClipperScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (getScaleBadgeArea().contains (e.position) && std::abs (wheel.deltaY) > 0.001f)
    {
        scalePresetIdx = juce::jlimit (0, 3, scalePresetIdx + (wheel.deltaY > 0.0f ? -1 : 1));
        repaint();
    }
}

void MeowClipperScreen::paint (juce::Graphics& g)
{
    g.fillAll (MeowTheme::gunpowderMid);
    const auto glass = MeowDraw::drawCrtFrame (g, getLocalBounds());
    const auto wave  = getWaveArea();
    const auto curve = getCurveArea();
    const auto hud   = getHudArea();

    const bool  active   = processor.apvts.getRawParameterValue (ClipperParamIDs::clipIn)->load() > 0.5f;
    const bool  unityOn  = processor.apvts.getRawParameterValue (ClipperParamIDs::clipUnityGain)->load() > 0.5f;
    const bool  deltaOn  = processor.apvts.getRawParameterValue (ClipperParamIDs::clipDelta)->load() > 0.5f;
    const float ceilDb   = processor.apvts.getRawParameterValue (ClipperParamIDs::clipCeiling)->load();
    const float slopePct = processor.apvts.getRawParameterValue (ClipperParamIDs::clipSlope)->load();
    const float slope01  = juce::jlimit (0.0f, 1.0f, slopePct * 0.01f);
    const int   osFactor = processor.getEffectiveOsFactor();

    const juce::Colour pri       = MeowTheme::primary();
    const juce::Colour priBright = MeowTheme::primaryBright();
    const juce::Colour sec       = MeowTheme::secondary();
    const juce::Colour core      = MeowTheme::traceCore();

    // 1) En-tête sobre + badge échelle cliquable
    {
        auto header = glass.withHeight (20.0f).reduced (10.0f, 2.0f);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::bold));

        if (! active)       { g.setColour (sec);       g.drawText ("BYPASSED",    header.toNearestInt(), juce::Justification::centredLeft, false); }
        else if (deltaOn)   { g.setColour (priBright); g.drawText ("DELTA",       header.toNearestInt(), juce::Justification::centredLeft, false); }
        else if (unityOn)   { g.setColour (sec);       g.drawText ("1:1 MONITOR", header.toNearestInt(), juce::Justification::centredLeft, false); }
        else                { g.setColour (priBright); g.drawText ("CLIPPING",    header.toNearestInt(), juce::Justification::centredLeft, false); }

        g.setColour (MeowTheme::silkText.withAlpha (0.86f));
        g.drawText ("CLASSIC SOFT / HARD CLIPPER", header.toNearestInt(), juce::Justification::centred, false);

        const auto sBadge = getScaleBadgeArea();
        g.setColour (hoveringScale ? pri.withAlpha (0.24f) : juce::Colour (0xff121319));
        g.fillRoundedRectangle (sBadge, 3.5f);
        g.setColour (hoveringScale ? pri.withAlpha (0.85f) : MeowTheme::hairlineBright);
        g.drawRoundedRectangle (sBadge.reduced (0.4f), 3.5f, 0.85f);

        g.setColour (hoveringScale ? core : MeowTheme::silkBright);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::bold));
        g.drawText (juce::String (juce::roundToInt (getScaleRangeDb())) + " dB v",
                    sBadge.toNearestInt(), juce::Justification::centred, false);

        g.setColour (osFactor > 1 ? priBright : MeowTheme::silkMuted);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.2f, juce::Font::bold));
        g.drawText ("OS " + juce::String (osFactor) + "x", header.toNearestInt(), juce::Justification::centredRight, false);
    }

    // 2) Partie GAUCHE : Forme d'onde défilante + crêtes coupées surlignées + ligne CEILING glissable
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (wave.toNearestInt());

        const float rangeDb = getScaleRangeDb();
        const int   stepDb  = getScaleStepDb();
        const float topDb   = 4.0f; // Marge visuelle au-dessus de 0 dB pour voir les crêtes poussées !
        const float botDb   = -rangeDb;
        const float spanDb  = topDb - botDb;

        auto dbToY = [&] (float db)
        {
            const float norm = juce::jlimit (0.0f, 1.0f, (db - botDb) / spanDb);
            return wave.getBottom() - norm * wave.getHeight();
        };

        // Grille horizontale dB
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.4f, juce::Font::plain));
        for (int d = 0; d > (int) botDb; d -= stepDb)
        {
            const float y = dbToY ((float) d);
            g.setColour (d == 0 ? MeowTheme::screenGridMain : MeowTheme::screenGrid);
            g.drawHorizontalLine (juce::roundToInt (y), wave.getX(), wave.getRight());
            g.setColour (MeowTheme::silkMuted.withAlpha (0.64f));
            g.drawText (juce::String (d) + " dB",
                        juce::roundToInt (wave.getX()) + 3, juce::roundToInt (y) - 6, 38, 12,
                        juce::Justification::centredLeft);
        }

        // Courbes Entrée (poussée) & Sortie (clippée)
        juce::Path inPath, outPath;
        for (int i = 0; i < historySize; ++i)
        {
            const int   idx  = (writeIdx + i) % historySize;
            const float t    = (float) i / (float) (historySize - 1);
            const float x    = wave.getX() + t * wave.getWidth();
            const float yIn  = dbToY (inHistoryDb [(size_t) idx]);
            const float yOut = dbToY (outHistoryDb[(size_t) idx]);

            if (i == 0) { inPath.startNewSubPath (x, yIn); outPath.startNewSubPath (x, yOut); }
            else        { inPath.lineTo (x, yIn);          outPath.lineTo (x, yOut);          }
        }

        // Zones coupées (entre yIn et yOut) surlignées dans la couleur du thème !
        if (active)
        {
            juce::Path shavedArea;
            bool inSpan = false;
            for (int i = 0; i < historySize; ++i)
            {
                const int idx = (writeIdx + i) % historySize;
                const float inV  = inHistoryDb [(size_t) idx];
                const float outV = outHistoryDb[(size_t) idx];
                const float x    = wave.getX() + ((float) i / (float) (historySize - 1)) * wave.getWidth();
                if (inV > outV + 0.15f)
                {
                    const float yTop = dbToY (inV);
                    const float yBot = dbToY (outV);
                    g.setColour (pri.withAlpha (0.48f));
                    g.fillRect (x, yTop, (wave.getWidth() / (float) historySize) + 0.8f, juce::jmax (1.5f, yBot - yTop));
                    inSpan = true;
                }
            }
            juce::ignoreUnused (inSpan);
        }

        // Remplissage sortie clippée
        juce::Path outFill (outPath);
        outFill.lineTo (wave.getRight(), wave.getBottom());
        outFill.lineTo (wave.getX(),     wave.getBottom());
        outFill.closeSubPath();
        juce::ColourGradient outGrad (MeowTheme::silkText.withAlpha (0.24f), wave.getX(), wave.getY(),
                                      MeowTheme::silkMuted.withAlpha (0.03f), wave.getX(), wave.getBottom(), false);
        g.setGradientFill (outGrad);
        g.fillPath (outFill);

        g.setColour (MeowTheme::silkMuted.withAlpha (0.38f));
        g.strokePath (inPath, juce::PathStrokeType (1.0f));
        g.setColour (core.withAlpha (0.85f));
        g.strokePath (outPath, juce::PathStrokeType (1.35f));

        // Ligne CEILING pointillée glissable à la souris
        const float ceilY = dbToY (ceilDb);
        juce::Path cLine, cDash;
        cLine.startNewSubPath (wave.getX(), ceilY);
        cLine.lineTo (wave.getRight(), ceilY);
        const float dashes[] { 5.0f, 4.0f };
        juce::PathStrokeType (draggingCeil ? 1.6f : 1.2f).createDashedStroke (cDash, cLine, dashes, 2);
        g.setColour (sec.withAlpha (draggingCeil ? 0.98f : 0.84f));
        g.fillPath (cDash);

        g.setColour (sec);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.6f, juce::Font::bold));
        const int lblY = juce::jlimit ((int) wave.getY() + 2, (int) wave.getBottom() - 14, juce::roundToInt (ceilY) - 13);
        g.drawText ("CEILING " + juce::String (ceilDb, 1) + " dB",
                    juce::roundToInt (wave.getRight()) - 118, lblY, 114, 12, juce::Justification::centredRight);
    }

    // 3) Partie DROITE : Courbe de transfert SLOPE (Hard <-> Soft) temps réel + bille lumineuse
    {
        auto sq = curve.reduced (2.0f);
        const float side = juce::jmin (sq.getWidth(), sq.getHeight());
        auto box = sq.withSizeKeepingCentre (side, side);

        g.setColour (juce::Colour (0xff07080c));
        g.fillRoundedRectangle (box, 4.0f);
        g.setColour (MeowTheme::screenGridMain);
        g.drawRoundedRectangle (box, 4.0f, 0.9f);

        for (int i = 1; i < 4; ++i)
        {
            const float f = (float) i / 4.0f;
            g.setColour (MeowTheme::screenGrid);
            g.drawVerticalLine   (juce::roundToInt (box.getX() + f * box.getWidth()),  box.getY(), box.getBottom());
            g.drawHorizontalLine (juce::roundToInt (box.getY() + f * box.getHeight()), box.getX(), box.getRight());
        }

        // Diagonale linéaire 1:1 (référence sans clipping)
        g.setColour (MeowTheme::silkMuted.withAlpha (0.28f));
        g.drawLine (box.getX(), box.getBottom(), box.getRight(), box.getY(), 1.0f);

        // Courbe de transfert réelle (de 0 à 1.5x le ceiling pour bien voir le coude !)
        const float ceilLin = MeowDsp::fastDbToGain (ceilDb);
        const float maxX    = 1.55f;
        const float maxY    = 1.15f;

        juce::Path curvePath;
        constexpr int pts = 96;
        for (int i = 0; i < pts; ++i)
        {
            const float normX = (float) i / (float) (pts - 1);
            const float inLin = normX * maxX * ceilLin;
            const float outLin = active ? MeowClipperAudioProcessor::shapeSample (inLin, ceilLin, slope01) : inLin;
            const float normY = juce::jlimit (0.0f, 1.0f, (outLin / juce::jmax (1.0e-5f, ceilLin)) / maxY);

            const float px = box.getX() + normX * box.getWidth();
            const float py = box.getBottom() - normY * box.getHeight();
            if (i == 0) curvePath.startNewSubPath (px, py);
            else        curvePath.lineTo (px, py);
        }

        // Repère horizontal du plafond sur la courbe
        const float ceilLineY = box.getBottom() - (1.0f / maxY) * box.getHeight();
        g.setColour (sec.withAlpha (0.45f));
        g.drawHorizontalLine (juce::roundToInt (ceilLineY), box.getX() + 2.0f, box.getRight() - 2.0f);

        g.setColour (pri.withAlpha (0.30f));
        g.strokePath (curvePath, juce::PathStrokeType (5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (sec.withAlpha (0.65f));
        g.strokePath (curvePath, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (core);
        g.strokePath (curvePath, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Bille lumineuse temps réel qui suit le niveau d'entrée sur la courbe !
        if (ballInDb > -55.0f)
        {
            const float inLin  = MeowDsp::fastDbToGain (ballInDb);
            const float normX  = juce::jlimit (0.0f, 1.0f, (inLin / juce::jmax (1.0e-5f, ceilLin)) / maxX);
            const float outLin = active ? MeowClipperAudioProcessor::shapeSample (inLin, ceilLin, slope01) : inLin;
            const float normY  = juce::jlimit (0.0f, 1.0f, (outLin / juce::jmax (1.0e-5f, ceilLin)) / maxY);
            const float bx     = box.getX() + normX * box.getWidth();
            const float by     = box.getBottom() - normY * box.getHeight();

            g.setColour (pri.withAlpha (0.38f));
            g.fillEllipse (bx - 7.5f, by - 7.5f, 15.0f, 15.0f);
            g.setColour (core);
            g.fillEllipse (bx - 3.0f, by - 3.0f, 6.0f, 6.0f);
        }

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.0f, juce::Font::bold));
        g.setColour (MeowTheme::silkMuted);
        const juce::String sTxt = (slopePct <= 1.0f) ? "HARD"
                                : (slopePct >= 99.0f ? "SOFT" : juce::String (juce::roundToInt (slopePct)) + "% SOFT");
        g.drawText (sTxt, box.reduced (5.0f, 3.0f).toNearestInt(), juce::Justification::bottomRight, false);
    }

    // 4) Bandeau HUD bas (3 cellules cliquables pour Reset : PEAK IN | PEAK OUT | CLIPPED)
    {
        const float maxIn   = processor.getMaxInHoldDb();
        const float maxOut  = processor.getMaxOutHoldDb();
        const float maxClip = processor.getMaxClipHoldDb();

        const std::array<std::pair<juce::String, juce::String>, 3> cells {{
            { "PEAK IN",  formatPeakDb (maxIn) },
            { "PEAK OUT", formatPeakDb (maxOut) },
            { "CLIPPED",  maxClip > 0.05f ? ("-" + juce::String (maxClip, 1) + " dB") : "0.0 dB" }
        }};

        const float gap = 6.0f;
        const float cellW = (hud.getWidth() - gap * 2.0f) / 3.0f;
        for (int i = 0; i < 3; ++i)
        {
            auto c = juce::Rectangle<float> (hud.getX() + (float) i * (cellW + gap), hud.getY(), cellW, hud.getHeight());
            const bool hi = (i == 2 && maxClip > 0.1f);
            g.setColour (hi ? MeowTheme::hudAccentBg() : MeowTheme::hudCellDark);
            g.fillRoundedRectangle (c, 3.0f);
            g.setColour (hoveringHud ? pri.withAlpha (0.55f) : (hi ? pri.withAlpha (0.45f) : MeowTheme::hairline));
            g.drawRoundedRectangle (c, 3.0f, 0.8f);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.2f, juce::Font::plain));
            g.setColour (MeowTheme::silkMuted);
            g.drawText (cells[(size_t) i].first, c.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, false);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.2f, juce::Font::bold));
            g.setColour (hi ? sec : core);
            g.drawText (cells[(size_t) i].second, c.reduced (8.0f, 0.0f).toNearestInt(), juce::Justification::centredRight, false);
        }
    }

    MeowDraw::drawCrtOverlay (g, glass);
}

//==============================================================================
// 2) PRESETS D'USINE FAÇON CLASSIC CLIPPER+ PAR DOSSIERS
//==============================================================================
std::vector<MeowFactoryPreset> MeowClipperMainView::createFactoryPresets()
{
    return {
        // --- INIT ---
        { "Init", "Init Classic Clipper", {
            { ClipperParamIDs::clipGain, 0.0f },     { ClipperParamIDs::clipSlope, 25.0f },
            { ClipperParamIDs::clipCeiling, -0.3f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 2.0f }
        }},
        { "Init", "Pure Hard Clip (-0.1 dB)", {
            { ClipperParamIDs::clipGain, 0.0f },     { ClipperParamIDs::clipSlope, 0.0f },
            { ClipperParamIDs::clipCeiling, -0.1f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 2.0f }
        }},
        { "Init", "Pure Soft Clip (-0.3 dB)", {
            { ClipperParamIDs::clipGain, 0.0f },     { ClipperParamIDs::clipSlope, 100.0f },
            { ClipperParamIDs::clipCeiling, -0.3f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 2.0f }
        }},

        // --- DRUMS ---
        { "Drums", "Snare Hard Shave", {
            { ClipperParamIDs::clipGain, 4.5f },     { ClipperParamIDs::clipSlope, 10.0f },
            { ClipperParamIDs::clipCeiling, -0.3f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 2.0f }
        }},
        { "Drums", "Kick Punchy Soft Clip", {
            { ClipperParamIDs::clipGain, 5.0f },     { ClipperParamIDs::clipSlope, 60.0f },
            { ClipperParamIDs::clipCeiling, -0.5f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 2.0f }
        }},
        { "Drums", "Drum Bus Loudness", {
            { ClipperParamIDs::clipGain, 3.5f },     { ClipperParamIDs::clipSlope, 35.0f },
            { ClipperParamIDs::clipCeiling, -0.3f }, { ClipperParamIDs::clipMix, 85.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 2.0f }
        }},

        // --- BASS & 808 ---
        { "Bass & 808", "808 Warm Saturation", {
            { ClipperParamIDs::clipGain, 6.0f },     { ClipperParamIDs::clipSlope, 85.0f },
            { ClipperParamIDs::clipCeiling, -0.5f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, -1.5f },  { ClipperParamIDs::clipOversampling, 3.0f }
        }},
        { "Bass & 808", "808 Aggressive Trap", {
            { ClipperParamIDs::clipGain, 8.5f },     { ClipperParamIDs::clipSlope, 45.0f },
            { ClipperParamIDs::clipCeiling, -0.3f }, { ClipperParamIDs::clipMix, 80.0f },
            { ClipperParamIDs::clipOutput, -2.0f },  { ClipperParamIDs::clipOversampling, 3.0f }
        }},

        // --- MIX BUS ---
        { "Mix Bus", "Mix Bus Subtle Glue", {
            { ClipperParamIDs::clipGain, 2.0f },     { ClipperParamIDs::clipSlope, 75.0f },
            { ClipperParamIDs::clipCeiling, -0.5f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 2.0f }
        }},
        { "Mix Bus", "Parallel Crunch (35%)", {
            { ClipperParamIDs::clipGain, 7.0f },     { ClipperParamIDs::clipSlope, 50.0f },
            { ClipperParamIDs::clipCeiling, -0.3f }, { ClipperParamIDs::clipMix, 35.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 2.0f }
        }},

        // --- MASTERING ---
        { "Mastering", "Pre-Limiter Peak Shave", {
            { ClipperParamIDs::clipGain, 2.5f },     { ClipperParamIDs::clipSlope, 15.0f },
            { ClipperParamIDs::clipCeiling, -0.3f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 3.0f }
        }},
        { "Mastering", "Classic Master Loudness", {
            { ClipperParamIDs::clipGain, 4.0f },     { ClipperParamIDs::clipSlope, 40.0f },
            { ClipperParamIDs::clipCeiling, -0.5f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 3.0f }
        }},
        { "Mastering", "Warm Soft Master", {
            { ClipperParamIDs::clipGain, 3.0f },     { ClipperParamIDs::clipSlope, 90.0f },
            { ClipperParamIDs::clipCeiling, -1.0f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 3.0f }
        }},

        // --- LOUD & CLUB ---
        { "Loud & Club", "EDM / Hip-Hop Hot Clip", {
            { ClipperParamIDs::clipGain, 6.5f },     { ClipperParamIDs::clipSlope, 30.0f },
            { ClipperParamIDs::clipCeiling, -0.2f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 3.0f }
        }},
        { "Loud & Club", "Maximum Hard Clip", {
            { ClipperParamIDs::clipGain, 8.0f },     { ClipperParamIDs::clipSlope, 0.0f },
            { ClipperParamIDs::clipCeiling, -0.1f }, { ClipperParamIDs::clipMix, 100.0f },
            { ClipperParamIDs::clipOutput, 0.0f },   { ClipperParamIDs::clipOversampling, 3.0f }
        }}
    };
}

//==============================================================================
// 2.5) INFOBULLES INTERACTIVES FAÇON FABFILTER
//==============================================================================
std::vector<MeowTutorialStep> MeowClipperMainView::createTutorialSteps()
{
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    return {
        { u8 ("PRESETS"),          u8 ("Voici des presets pour démarrer, mais utilisez déjà vos oreilles avant !"), [this] { return presetBar.getBounds(); } },
        { u8 ("BYPASS"),           u8 ("Coupe ou réactive le clipper (sans clic) pour comparer ton son avant/après."), [this] { return bypassBtn.getBounds(); } },
        { u8 ("1:1 MONITOR"),      u8 ("Compense le volume ajouté par GAIN pour entendre la vraie texture du clipping sans être trompé par le volume !"), [this] { return unityBtn.getBounds(); } },
        { u8 ("DELTA"),            u8 ("N'écoute QUE les crêtes coupées par le clipper : idéal pour doser pile avant que ça sature trop."), [this] { return deltaBtn.getBounds(); } },
        { u8 ("Échelle dB"),       u8 ("Clique (ou molette) pour changer l'échelle verticale de la forme d'onde (3 dB/div par défaut)."), [this] { return crtScreen.getScaleBadgeBoundsInParent().expanded (2, 2); } },
        { u8 ("Compteurs Crêtes"), u8 ("Affiche PEAK IN, PEAK OUT et les dB coupés max. Clique dessus pour remettre à zéro."), [this] { return crtScreen.getHudBoundsInParent().expanded (2, 2); } },
        { u8 ("Écran Clipper"),    u8 ("À gauche : waveform + zones coupées (glisse pour régler le Ceiling). À droite : courbe SLOPE Hard <-> Soft en direct."), [this] { return crtScreen.getBounds(); } },
        { u8 ("GAIN"),             u8 ("Pousse le signal dans le plafond (0 à +18 dB) pour gagner en loudness et en punch."), [this] { return gainKnob.getBounds().expanded (6, 12); } },
        { u8 ("SLOPE (Hard/Soft)"),u8 ("Le potard magique façon Classic Clipper : 0% = Hard Clip chirurgical, 100% = Soft Clip chaud et arrondi !"), [this] { return slopeKnob.getBounds().expanded (4, 14); } },
        { u8 ("CEILING"),          u8 ("Plafond exact où le clipper coupe les pics (-12 à 0 dBFS, défaut -0.3 dB)."), [this] { return ceilingKnob.getBounds().expanded (4, 14); } },
        { u8 ("MIX (Parallèle)"),  u8 ("Dose entre le signal brut (0%) et le signal clippé (100%), aligné en phase même en oversampling."), [this] { return mixKnob.getBounds().expanded (4, 14); } },
        { u8 ("OUTPUT"),           u8 ("Trim de volume final en sortie du plugin (-18 à +6 dB, double-clic = 0 dB)."), [this] { return outputKnob.getBounds().expanded (4, 14); } },
        { u8 ("OVERSAMPLING"),     u8 ("Suréchantillonnage OFF / 2x / 4x / 8x : supprime l'aliasing numérique dans les aigus."), [this] { return osBadge.getBounds(); } },
        { u8 ("Aide Interactive"), u8 ("Clique sur le chat pour activer ou désactiver les infobulles au survol."), [this] { return catBtn.getBounds(); } }
    };
}

//==============================================================================
// 3) VUE PRINCIPALE MEOW CLIPPER (CLASSIC CLIPPER+)
//==============================================================================
MeowClipperMainView::MeowClipperMainView (MeowClipperAudioProcessor& p)
    : audioProcessor (p),
      presetManager (p.apvts, "MEOW CLIPPER", createFactoryPresets()),
      presetBrowser (presetManager),
      presetBar (presetManager, presetBrowser),
      crtScreen (p),
      osBadge (p.apvts, ClipperParamIDs::clipOversampling, ClipperParamIDs::osChoices),
      tutorialOverlay ("MeowClipper",
                       juce::String::fromUTF8 ("Bienvenue dans MEOW CLIPPER"),
                       juce::String::fromUTF8 ("Esprit Classic Clipper : pousse GAIN, dose SLOPE entre Hard et Soft, et règle ton CEILING.\nTu peux désactiver les infobulles avec le petit chat en bas à droite."),
                       createTutorialSteps())
{
    setOpaque (true);
    setLookAndFeel (&meowLaf);

    themeListener = [this]
    {
        meowLaf.refreshThemeColours();
        repaint();
        crtScreen.repaint();
        clipMeter.repaint();
        outputMeter.repaint();
        presetBar.repaint();
        presetBrowser.repaint();
        osBadge.repaint();
        catBtn.repaint();
        tutorialOverlay.repaint();
    };
    MeowThemeManager::getInstance().addListener (&themeListener);

    // Barre supérieure
    addAndMakeVisible (presetBar);
    bypassBtn.setToggleState (audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipIn)->load() < 0.5f,
                              juce::dontSendNotification);
    bypassBtn.onClick = [this]
    {
        const bool bypassed = bypassBtn.getToggleState();
        if (auto* param = audioProcessor.apvts.getParameter (ClipperParamIDs::clipIn))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (bypassed ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    };
    addAndMakeVisible (bypassBtn);
    addAndMakeVisible (themeBtn);
    addAndMakeVisible (unityBtn);
    addAndMakeVisible (deltaBtn);

    // Zone haute : Écran + Panneau GAIN & Mètres
    addAndMakeVisible (crtScreen);
    setupKnob (gainKnob, 0, 0.0, false, 1, 195); // HeroWheel 3D
    addAndMakeVisible (clipMeter);
    addAndMakeVisible (outputMeter);

    // Zone basse : 4 gros potards clairs sur une seule rangée
    setupKnob (slopeKnob,   0,  25.0, false, 0, 175); // Le potard signature SLOPE Hard <-> Soft
    setupKnob (ceilingKnob, 1,  -0.3, false, 3, 175); // Gain Studio cannelé 3D
    setupKnob (mixKnob,     0, 100.0, false, 2, 165);
    setupKnob (outputKnob,  1,   0.0, true,  3, 185); // Gain Studio cannelé 3D bipolaire

    addChildComponent (presetBrowser);

    addAndMakeVisible (osBadge);
    tutorialOverlay.onActiveChanged = [this] (bool on) { catBtn.setActive (on); };
    tutorialOverlay.isSuppressed    = [this] { return presetBrowser.isVisible(); };
    catBtn.onClick = [this] { tutorialOverlay.toggleHelp(); };
    addAndMakeVisible (catBtn);
    addChildComponent (tutorialOverlay);

    // Attachments APVTS
    unityAtt   = std::make_unique<ButtonAtt> (audioProcessor.apvts, ClipperParamIDs::clipUnityGain, unityBtn);
    deltaAtt   = std::make_unique<ButtonAtt> (audioProcessor.apvts, ClipperParamIDs::clipDelta,     deltaBtn);
    gainAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, ClipperParamIDs::clipGain,      gainKnob);
    slopeAtt   = std::make_unique<SliderAtt> (audioProcessor.apvts, ClipperParamIDs::clipSlope,     slopeKnob);
    ceilingAtt = std::make_unique<SliderAtt> (audioProcessor.apvts, ClipperParamIDs::clipCeiling,   ceilingKnob);
    mixAtt     = std::make_unique<SliderAtt> (audioProcessor.apvts, ClipperParamIDs::clipMix,       mixKnob);
    outputAtt  = std::make_unique<SliderAtt> (audioProcessor.apvts, ClipperParamIDs::clipOutput,    outputKnob);

    startTimerHz (60);
}

MeowClipperMainView::~MeowClipperMainView()
{
    stopTimer();
    MeowThemeManager::getInstance().removeListener (&themeListener);
    setLookAndFeel (nullptr);
}

void MeowClipperMainView::setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 72, 15);
    s.setDoubleClickReturnValue (true, defaultVal);
    s.setMouseDragSensitivity (dragSensitivity);
    s.getProperties().set (MeowTheme::propAccentRole, accentRole);
    s.getProperties().set (MeowTheme::propBipolar,    bipolar);
    s.getProperties().set (MeowTheme::propKnobStyle,  knobStyle);
    addAndMakeVisible (s);
}

void MeowClipperMainView::timerCallback()
{
    const bool isBypassed = audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipIn)->load() < 0.5f;
    if (bypassBtn.getToggleState() != isBypassed)
        bypassBtn.setToggleState (isBypassed, juce::dontSendNotification);

    const int  slopeInt = juce::roundToInt (audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipSlope)->load());
    const bool unityOn  = audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipUnityGain)->load() > 0.5f;
    const bool deltaOn  = audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipDelta)->load() > 0.5f;
    const int  osFactor = audioProcessor.getEffectiveOsFactor();

    const int footerHash = slopeInt + (unityOn ? 256 : 0) + (deltaOn ? 512 : 0) + osFactor * 1024;
    if (footerHash != lastFooterHash)
    {
        lastFooterHash = footerHash;
        repaint (footerArea);
    }

    const int curOs = (int) audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipOversampling)->load();
    if (curOs != lastOsMode)
    {
        lastOsMode = curOs;
        osBadge.repaint();
    }

    const float smoothIn   = audioProcessor.getSmoothedInDb();
    const float smoothOut  = audioProcessor.getSmoothedOutDb();
    const float smoothClip = audioProcessor.getSmoothedClipDb();
    const auto  blkCnt     = audioProcessor.getAudioBlockCounter();
    const float outL       = audioProcessor.consumeOutputPeak (0);
    const float outR       = audioProcessor.consumeOutputPeak (1);

    const bool screenWasIdle = crtScreen.isIdle();
    const bool clipWasIdle   = clipMeter.isIdle();
    const bool outWasIdle    = outputMeter.isIdle();

    crtScreen.pushFrame (smoothIn, smoothOut, smoothClip, blkCnt);
    clipMeter.setGainReductionDb (smoothClip);
    outputMeter.setLevels (outL, outR);

    const float paramHash = audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipCeiling)->load()
                          + audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipSlope)->load() * 0.71f
                          + audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipGain)->load() * 2.3f
                          + (float) footerHash * 11.0f
                          + (isBypassed ? 10000.0f : 0.0f);
    const bool paramsChanged = (paramHash != lastUiParamHash);
    lastUiParamHash = paramHash;

    if (! clipWasIdle || ! clipMeter.isIdle())
        clipMeter.repaint();
    if (! outWasIdle || ! outputMeter.isIdle())
        outputMeter.repaint();
    if (paramsChanged || ! screenWasIdle || ! crtScreen.isIdle())
        crtScreen.repaint();
}

//==============================================================================
void MeowClipperMainView::resized()
{
    presetBrowser.setBounds (getLocalBounds());
    tutorialOverlay.setBounds (getLocalBounds());

    auto area = getLocalBounds();
    footerArea = area.removeFromBottom (38);
    catBtn .setBounds (footerArea.getRight() - 56, footerArea.getY() + 3, 36, footerArea.getHeight() - 6);
    osBadge.setBounds (catBtn.getX() - 84, footerArea.getCentreY() - 11, 74, 22);

    auto body = area.reduced (16, 10);

    // 1) Barre supérieure épurée
    auto topBar = body.removeFromTop (36);
    presetBar.setBounds (topBar.removeFromLeft (288).reduced (0, 2));
    topBar.removeFromLeft (8);
    bypassBtn.setBounds (topBar.removeFromLeft (86).reduced (0, 2));
    topBar.removeFromLeft (8);
    themeBtn .setBounds (topBar.removeFromLeft (44).withSizeKeepingCentre (44, 24));

    deltaBtn.setBounds (topBar.removeFromRight (88).reduced (0, 2));
    topBar.removeFromRight (6);
    unityBtn.setBounds (topBar.removeFromRight (120).reduced (0, 2));

    body.removeFromTop (10);

    // 2) Zone haute : Grand Écran unifié + Panneau GAIN & Mètres
    auto upperDeck = body.removeFromTop (286);
    gainPanelArea = upperDeck.removeFromRight (216);
    upperDeck.removeFromRight (12);
    crtScreen.setBounds (upperDeck);

    auto gIn = gainPanelArea.reduced (10, 12);
    auto metersCol = gIn.removeFromRight (38);
    auto mInner = metersCol.withTrimmedTop (18).withTrimmedBottom (4);
    clipMeter  .setBounds (mInner.removeFromLeft (14).reduced (1, 0));
    mInner.removeFromLeft (4);
    outputMeter.setBounds (mInner.removeFromLeft (18).reduced (1, 0));
    gIn.removeFromRight (6);
    gainKnob.setBounds (gIn.withTrimmedTop (24).withSizeKeepingCentre (134, 142));

    body.removeFromTop (12);

    // 3) Zone basse : 1 seule rangée propre de 4 gros potards façon Classic Clipper+
    controlsPanelArea = body;
    auto cIn = controlsPanelArea.withTrimmedTop (28).reduced (24, 8);
    const int w4 = cIn.getWidth() / 4;

    slopeKnob  .setBounds (cIn.removeFromLeft (w4).withSizeKeepingCentre (104, 106));
    ceilingKnob.setBounds (cIn.removeFromLeft (w4).withSizeKeepingCentre (98, 102));
    mixKnob    .setBounds (cIn.removeFromLeft (w4).withSizeKeepingCentre (92, 96));
    outputKnob .setBounds (cIn.withSizeKeepingCentre (98, 102));

    if (! tutorialChecked && getWidth() > 0 && getHeight() > 0)
    {
        tutorialChecked = true;
        tutorialOverlay.startIfFirstLaunch();
    }
}

//==============================================================================
void MeowClipperMainView::paint (juce::Graphics& g)
{
    MeowDraw::drawGunpowderChassisFast (g, getWidth(), getHeight());

    MeowDraw::drawScrew (g, 10.0f, 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, 10.0f);
    MeowDraw::drawScrew (g, 10.0f, (float) getHeight() - 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, (float) getHeight() - 10.0f);

    MeowDraw::drawRecessedPanel (g, gainPanelArea);
    MeowDraw::drawRecessedPanel (g, controlsPanelArea);

    MeowDraw::drawSectionHeader (g, gainPanelArea.withHeight (22).reduced (8, 3),     "GAIN");
    MeowDraw::drawSectionHeader (g, controlsPanelArea.withHeight (22).reduced (8, 3), "CLASSIC CLIPPER CONTROLS");

    MeowDraw::drawKnobLabel (g, gainKnob,    "DRIVE",   true);
    MeowDraw::drawKnobLabel (g, slopeKnob,   "SLOPE",   true);
    MeowDraw::drawKnobLabel (g, ceilingKnob, "CEILING", true);
    MeowDraw::drawKnobLabel (g, mixKnob,     "MIX",     true);
    MeowDraw::drawKnobLabel (g, outputKnob,  "OUTPUT",  true);

    // Repères discrets HARD / SOFT autour du potard SLOPE façon Classic Clipper !
    {
        g.setFont (juce::FontOptions (7.6f, juce::Font::bold));
        g.setColour (MeowTheme::silkMuted.withAlpha (0.85f));
        const int sy = slopeKnob.getBottom() - 28;
        g.drawText ("HARD", slopeKnob.getX() - 24, sy, 34, 12, juce::Justification::centredRight);
        g.drawText ("SOFT", slopeKnob.getRight() - 10, sy, 34, 12, juce::Justification::centredLeft);
    }

    g.setColour (MeowTheme::silkMuted);
    g.setFont (juce::FontOptions (8.2f, juce::Font::bold));
    g.drawText ("CLP", clipMeter.getX() - 4,   clipMeter.getY() - 13,   clipMeter.getWidth() + 8,   12, juce::Justification::centred);
    g.drawText ("OUT", outputMeter.getX() - 4, outputMeter.getY() - 13, outputMeter.getWidth() + 8, 12, juce::Justification::centred);

    const int  slopePct = juce::roundToInt (audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipSlope)->load());
    const bool unityOn  = audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipUnityGain)->load() > 0.5f;
    const bool deltaOn  = audioProcessor.apvts.getRawParameterValue (ClipperParamIDs::clipDelta)->load() > 0.5f;
    const int  osFactor = audioProcessor.getEffectiveOsFactor();

    juce::String slopeTxt = (slopePct <= 1) ? "HARD CLIP"
                          : (slopePct >= 99 ? "SOFT CLIP" : ("SLOPE " + juce::String (slopePct) + "% SOFT"));
    if (deltaOn)      slopeTxt = "DELTA LISTEN | " + slopeTxt;
    else if (unityOn) slopeTxt = "1:1 MONITOR | " + slopeTxt;

    MeowDraw::drawCenteredFooter (g, footerArea,
                                  slopeTxt + " | OS " + juce::String (osFactor) + "x",
                                  "MEOW CLIPPER",
                                  false);
}
