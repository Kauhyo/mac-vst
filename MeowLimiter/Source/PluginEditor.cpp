/*
  ==============================================================================

    PluginEditor.cpp  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW LIMITER (True Peak)

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    juce::String formatLufsText (float lufs)
    {
        if (lufs <= -69.5f) return "-inf LUFS";
        return juce::String (lufs, 1) + " LUFS";
    }

    juce::String formatTpText (float tpDb)
    {
        if (tpDb <= -59.5f) return "-inf dBTP";
        return juce::String (tpDb, 1) + " dBTP";
    }
}

//==============================================================================
// 1) ÉCRAN MODERNE TEMPS RÉEL DE MEOW LIMITER (Waveform + GR + Ceiling + LUFS)
//==============================================================================
MeowLimiterScreen::MeowLimiterScreen (MeowLimiterAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    inHistoryDb.fill (-60.0f);
    outHistoryDb.fill (-60.0f);
    grHistoryDb.fill (0.0f);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void MeowLimiterScreen::pushFrame (float smoothInDb, float smoothOutDb, float smoothGrDb, juce::uint32 blockCounter) noexcept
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

    const float tIn  = (idleFrameCount > 8) ? -60.0f : juce::jlimit (-60.0f, 12.0f, smoothInDb);
    const float tOut = (idleFrameCount > 8) ? -60.0f : juce::jlimit (-60.0f,  6.0f, smoothOutDb);
    const float tGr  = (idleFrameCount > 8) ?   0.0f : juce::jlimit (  0.0f, 36.0f, smoothGrDb);

    liveInDb  += (tIn  - liveInDb)  * (tIn  > liveInDb  ? 0.42f : 0.16f);
    liveOutDb += (tOut - liveOutDb) * (tOut > liveOutDb ? 0.42f : 0.16f);
    liveGrDb  += (tGr  - liveGrDb)  * (tGr  > liveGrDb  ? 0.46f : 0.18f);
    if (liveGrDb < 0.03f) liveGrDb = 0.0f;

    inHistoryDb [(size_t) writeIdx] = liveInDb;
    outHistoryDb[(size_t) writeIdx] = liveOutDb;
    grHistoryDb [(size_t) writeIdx] = liveGrDb;
    writeIdx = (writeIdx + 1) % historySize;
}

juce::Rectangle<float> MeowLimiterScreen::getGlassArea() const { return getLocalBounds().toFloat().reduced (7.5f); }
juce::Rectangle<float> MeowLimiterScreen::getPlotArea()  const { return getGlassArea().withTrimmedTop (22.0f).withTrimmedBottom (40.0f).reduced (10.0f, 5.0f); }
juce::Rectangle<float> MeowLimiterScreen::getHudArea()   const { return getGlassArea().removeFromBottom (36.0f).reduced (8.0f, 4.0f); }

juce::Rectangle<float> MeowLimiterScreen::getScaleBadgeArea() const
{
    auto header = getGlassArea().withHeight (20.0f).reduced (10.0f, 1.5f);
    return { header.getRight() - 140.0f, header.getY() + 0.5f, 68.0f, header.getHeight() - 1.0f };
}

juce::Rectangle<int> MeowLimiterScreen::getScaleBadgeBoundsInParent() const
{
    return getScaleBadgeArea().toNearestInt().translated (getX(), getY());
}

juce::Rectangle<int> MeowLimiterScreen::getHudBoundsInParent() const
{
    return getHudArea().toNearestInt().translated (getX(), getY());
}

float MeowLimiterScreen::getScaleRangeDb() const noexcept
{
    static constexpr float ranges[4] { 6.0f, 12.0f, 18.0f, 30.0f };
    return ranges[juce::jlimit (0, 3, scalePresetIdx)];
}

int MeowLimiterScreen::getScaleStepDb() const noexcept
{
    static constexpr int steps[4] { 2, 3, 3, 6 };
    return steps[juce::jlimit (0, 3, scalePresetIdx)];
}

void MeowLimiterScreen::showScaleMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader ("DISPLAY SCALE");
    menu.addItem (1, "6 dB   (2 dB / div)",  true, scalePresetIdx == 0);
    menu.addItem (2, "12 dB  (3 dB / div)",  true, scalePresetIdx == 1);
    menu.addItem (3, "18 dB  (3 dB / div)",  true, scalePresetIdx == 2);
    menu.addItem (4, "30 dB  (6 dB / div)",  true, scalePresetIdx == 3);

    juce::Component::SafePointer<MeowLimiterScreen> safeThis (this);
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

void MeowLimiterScreen::mouseMove (const juce::MouseEvent& e)
{
    const bool overScale = getScaleBadgeArea().contains (e.position);
    const bool overHud   = getHudArea().contains (e.position);
    const bool overPlot  = ! overScale && ! overHud && getPlotArea().contains (e.position);

    if (overScale != hoveringScale || overHud != hoveringHud || overPlot != hoveringPlot)
    {
        hoveringScale = overScale;
        hoveringHud   = overHud;
        hoveringPlot  = overPlot;
        repaint();
    }

    if (overScale || overHud)
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else if (overPlot)
        setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void MeowLimiterScreen::mouseExit (const juce::MouseEvent&)
{
    if (hoveringScale || hoveringHud || hoveringPlot)
    {
        hoveringScale = false;
        hoveringHud   = false;
        hoveringPlot  = false;
        repaint();
    }
}

void MeowLimiterScreen::mouseDown (const juce::MouseEvent& e)
{
    if (getScaleBadgeArea().contains (e.position))
    {
        showScaleMenu();
        return;
    }

    // Clic sur le bandeau LUFS / True Peak -> Reset rapide des compteurs Integrated / Max Hold !
    if (getHudArea().contains (e.position))
    {
        processor.requestLoudnessReset();
        repaint();
        return;
    }

    if (! getPlotArea().contains (e.position)) return;

    draggingCeil = true;
    lastDragPos  = e.position;
    dragCeilDb   = processor.apvts.getRawParameterValue (LimiterParamIDs::limCeiling)->load();
    if (auto* p = processor.apvts.getParameter (LimiterParamIDs::limCeiling))
        p->beginChangeGesture();
    repaint();
}

void MeowLimiterScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingCeil) return;
    const float dy = e.position.y - lastDragPos.y;
    lastDragPos = e.position;

    const float fineScale = e.mods.isShiftDown() ? 0.25f : 1.0f;
    const auto plot = getPlotArea();
    const float pxPerDb = juce::jmax (4.0f, plot.getHeight() / getScaleRangeDb());
    dragCeilDb = juce::jlimit (-6.0f, 0.0f, dragCeilDb + (-dy / pxPerDb) * 0.60f * fineScale);

    if (auto* p = processor.apvts.getParameter (LimiterParamIDs::limCeiling))
        p->setValueNotifyingHost (p->convertTo0to1 (dragCeilDb));
    repaint();
}

void MeowLimiterScreen::mouseUp (const juce::MouseEvent&)
{
    if (! draggingCeil) return;
    if (auto* p = processor.apvts.getParameter (LimiterParamIDs::limCeiling))
        p->endChangeGesture();
    draggingCeil = false;
    repaint();
}

void MeowLimiterScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (getScaleBadgeArea().contains (e.position) && std::abs (wheel.deltaY) > 0.001f)
    {
        scalePresetIdx = juce::jlimit (0, 3, scalePresetIdx + (wheel.deltaY > 0.0f ? -1 : 1));
        repaint();
    }
}

void MeowLimiterScreen::paint (juce::Graphics& g)
{
    g.fillAll (MeowTheme::gunpowderMid);
    const auto glass = MeowDraw::drawCrtFrame (g, getLocalBounds());
    const auto plot  = getPlotArea();
    const auto hud   = getHudArea();

    const bool  active   = processor.apvts.getRawParameterValue (LimiterParamIDs::limIn)->load() > 0.5f;
    const bool  unityOn  = processor.apvts.getRawParameterValue (LimiterParamIDs::limUnityGain)->load() > 0.5f;
    const bool  tpOn     = processor.apvts.getRawParameterValue (LimiterParamIDs::limTruePeak)->load() > 0.5f;
    const float ceilDb   = processor.apvts.getRawParameterValue (LimiterParamIDs::limCeiling)->load();
    const int   osFactor = processor.getEffectiveOsFactor();

    const juce::Colour pri       = MeowTheme::primary();
    const juce::Colour priBright = MeowTheme::primaryBright();
    const juce::Colour sec       = MeowTheme::secondary();
    const juce::Colour core      = MeowTheme::traceCore();

    // 1) En-tête sobre + badge échelle dB cliquable + statut Oversampling
    {
        auto header = glass.withHeight (20.0f).reduced (10.0f, 2.0f);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::bold));

        if (! active)
        {
            g.setColour (sec);
            g.drawText ("BYPASSED", header.toNearestInt(), juce::Justification::centredLeft, false);
        }
        else if (unityOn)
        {
            g.setColour (sec);
            g.drawText ("1:1 MONITOR", header.toNearestInt(), juce::Justification::centredLeft, false);
        }
        else
        {
            g.setColour (priBright);
            g.drawText ("LIMITING", header.toNearestInt(), juce::Justification::centredLeft, false);
        }

        g.setColour (MeowTheme::silkText.withAlpha (0.86f));
        g.drawText ("TRUE PEAK BRICKWALL", header.toNearestInt(), juce::Justification::centred, false);

        // Badge Échelle cliquable (ex: "12 dB v")
        const auto sBadge = getScaleBadgeArea();
        g.setColour (hoveringScale ? pri.withAlpha (0.24f) : juce::Colour (0xff121319));
        g.fillRoundedRectangle (sBadge, 3.5f);
        g.setColour (hoveringScale ? pri.withAlpha (0.85f) : MeowTheme::hairlineBright);
        g.drawRoundedRectangle (sBadge.reduced (0.4f), 3.5f, 0.85f);

        g.setColour (hoveringScale ? core : MeowTheme::silkBright);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::bold));
        g.drawText (juce::String (juce::roundToInt (getScaleRangeDb())) + " dB v",
                    sBadge.toNearestInt(), juce::Justification::centred, false);

        g.setColour (tpOn ? priBright : MeowTheme::silkMuted);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.2f, juce::Font::bold));
        g.drawText ((tpOn ? "TP " : "OS ") + juce::String (osFactor) + "x",
                    header.toNearestInt(), juce::Justification::centredRight, false);
    }

    // 2) Graphe défilant temps réel (Waveform + Ruban GR + Ligne CEILING)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.toNearestInt());

        const float rangeDb = getScaleRangeDb();
        const int   stepDb  = getScaleStepDb();
        const int   minDb   = -juce::roundToInt (rangeDb);

        // Grille horizontale graduée (par défaut de 3 en 3 dB : -3, -6, -9, -12 dB)
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.5f, juce::Font::plain));
        for (int d = -stepDb; d > minDb; d -= stepDb)
        {
            const float y = plot.getY() + (-(float) d / rangeDb) * plot.getHeight();
            g.setColour (MeowTheme::screenGrid);
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            g.setColour (MeowTheme::silkMuted.withAlpha (0.64f));
            g.drawText (juce::String (d) + " dB",
                        juce::roundToInt (plot.getX()) + 3, juce::roundToInt (y) - 6, 40, 12,
                        juce::Justification::centredLeft);
        }

        // Silhouette entrée (avant limitation, poussée par GAIN) -> montre ce qui dépasse le Ceiling !
        juce::Path inPath, outPath;
        for (int i = 0; i < historySize; ++i)
        {
            const int   idx = (writeIdx + i) % historySize;
            const float t   = (float) i / (float) (historySize - 1);
            const float x   = plot.getX() + t * plot.getWidth();

            const float normIn  = juce::jlimit (0.0f, 1.0f, (inHistoryDb [(size_t) idx] + rangeDb) / rangeDb);
            const float normOut = juce::jlimit (0.0f, 1.0f, (outHistoryDb[(size_t) idx] + rangeDb) / rangeDb);
            const float yIn     = plot.getBottom() - normIn  * plot.getHeight();
            const float yOut    = plot.getBottom() - normOut * plot.getHeight();

            if (i == 0)
            {
                inPath .startNewSubPath (x, yIn);
                outPath.startNewSubPath (x, yOut);
            }
            else
            {
                inPath .lineTo (x, yIn);
                outPath.lineTo (x, yOut);
            }
        }

        // Remplissage discret du signal entrant (pics poussés)
        juce::Path inFill (inPath);
        inFill.lineTo (plot.getRight(), plot.getBottom());
        inFill.lineTo (plot.getX(),     plot.getBottom());
        inFill.closeSubPath();
        g.setColour (MeowTheme::silkMuted.withAlpha (0.14f));
        g.fillPath (inFill);

        // Remplissage plus net du signal de sortie limité
        juce::Path outFill (outPath);
        outFill.lineTo (plot.getRight(), plot.getBottom());
        outFill.lineTo (plot.getX(),     plot.getBottom());
        outFill.closeSubPath();
        juce::ColourGradient outGrad (MeowTheme::silkText.withAlpha (0.24f), plot.getX(), plot.getY(),
                                      MeowTheme::silkMuted.withAlpha (0.03f), plot.getX(), plot.getBottom(), false);
        g.setGradientFill (outGrad);
        g.fillPath (outFill);
        g.setColour (MeowTheme::silkText.withAlpha (0.46f));
        g.strokePath (outPath, juce::PathStrokeType (1.0f));

        // Ruban Gain Reduction (GR) incandescent qui descend depuis le haut !
        if (active)
        {
            juce::Path grPath;
            for (int i = 0; i < historySize; ++i)
            {
                const int   idx = (writeIdx + i) % historySize;
                const float t   = (float) i / (float) (historySize - 1);
                const float x   = plot.getX() + t * plot.getWidth();
                const float normGr = juce::jlimit (0.0f, 1.0f, grHistoryDb[(size_t) idx] / rangeDb);
                const float y   = plot.getY() + normGr * plot.getHeight();
                if (i == 0) grPath.startNewSubPath (x, y);
                else        grPath.lineTo (x, y);
            }

            juce::Path grFill (grPath);
            grFill.lineTo (plot.getRight(), plot.getY());
            grFill.lineTo (plot.getX(),     plot.getY());
            grFill.closeSubPath();

            juce::ColourGradient grGrad (pri.withAlpha (0.36f), plot.getX(), plot.getY(),
                                         sec.withAlpha (0.05f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill (grGrad);
            g.fillPath (grFill);

            g.setColour (pri.withAlpha (0.30f));
            g.strokePath (grPath, juce::PathStrokeType (6.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (sec.withAlpha (0.65f));
            g.strokePath (grPath, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (core);
            g.strokePath (grPath, juce::PathStrokeType (1.45f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Ligne CEILING pointillée glissable à la souris
        const float ceilNorm = juce::jlimit (0.0f, 1.0f, (ceilDb + rangeDb) / rangeDb);
        const float ceilY    = plot.getBottom() - ceilNorm * plot.getHeight();
        juce::Path cLine, cDash;
        cLine.startNewSubPath (plot.getX(), ceilY);
        cLine.lineTo (plot.getRight(), ceilY);
        const float dashes[] { 5.0f, 4.0f };
        juce::PathStrokeType (draggingCeil ? 1.6f : 1.15f).createDashedStroke (cDash, cLine, dashes, 2);
        g.setColour (sec.withAlpha (draggingCeil ? 0.98f : 0.78f));
        g.fillPath (cDash);

        g.setColour (sec);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::bold));
        const int labelY = juce::jlimit ((int) plot.getY() + 2, (int) plot.getBottom() - 14, juce::roundToInt (ceilY) + 3);
        g.drawText ("CEILING " + juce::String (ceilDb, 1) + " dBTP",
                    juce::roundToInt (plot.getRight()) - 134, labelY, 130, 12,
                    juce::Justification::centredRight);
    }

    // 3) Bandeau HUD LUFS & True Peak (5 cellules studio cliquables pour Reset)
    {
        // Si l'hôte a totalement coupé processBlock (Smart Disable / arrêt), M et S retombent à -inf !
        const bool  hostSuspended = (idleFrameCount > 24);
        const float mLufs = hostSuspended ? -70.0f : processor.getMomentaryLufs();
        const float sLufs = hostSuspended ? -70.0f : processor.getShortTermLufs();
        const float iLufs = processor.getIntegratedLufs();
        const float maxTp = processor.getMaxTruePeakDb();
        const float maxGr = processor.getMaxGrDb();

        const std::array<std::pair<juce::String, juce::String>, 5> cells {{
            { "MOMENTARY",  formatLufsText (mLufs) },
            { "SHORT-TERM", formatLufsText (sLufs) },
            { "INTEGRATED", formatLufsText (iLufs) },
            { "TRUE PEAK",  formatTpText   (maxTp) },
            { "MAX GR",     maxGr > 0.05f ? ("-" + juce::String (maxGr, 1) + " dB") : "0.0 dB" }
        }};

        const float gap = 5.0f;
        const float cellW = (hud.getWidth() - gap * 4.0f) / 5.0f;
        for (int i = 0; i < 5; ++i)
        {
            auto c = juce::Rectangle<float> (hud.getX() + (float) i * (cellW + gap), hud.getY(), cellW, hud.getHeight());
            const bool isTpHot = (i == 3 && maxTp > ceilDb + 0.08f);
            const bool isGr    = (i == 4 && maxGr > 0.2f);
            const bool accent  = (i == 2 || isTpHot || isGr);

            g.setColour (accent ? MeowTheme::hudAccentBg() : MeowTheme::hudCellDark);
            g.fillRoundedRectangle (c, 3.0f);
            g.setColour (hoveringHud ? pri.withAlpha (0.55f) : (accent ? pri.withAlpha (0.45f) : MeowTheme::hairline));
            g.drawRoundedRectangle (c, 3.0f, 0.8f);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 7.8f, juce::Font::plain));
            g.setColour (MeowTheme::silkMuted);
            g.drawText (cells[(size_t) i].first, c.reduced (6.0f, 2.0f).removeFromTop (11.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.2f, juce::Font::bold));
            g.setColour (isTpHot ? priBright : (i == 4 ? sec : (i == 2 ? core : MeowTheme::silkBright)));
            g.drawText (cells[(size_t) i].second, c.reduced (6.0f, 1.0f).removeFromBottom (16.0f).toNearestInt(),
                        juce::Justification::centredRight, false);
        }
    }

    MeowDraw::drawCrtOverlay (g, glass);
}

//==============================================================================
// 2) PRESETS D'USINE PRO ORGANISÉS PAR DOSSIERS POUR MEOW LIMITER
//==============================================================================
std::vector<MeowFactoryPreset> MeowLimiterMainView::createFactoryPresets()
{
    return {
        // --- INIT ---
        { "Init", "Init Mastering (-1.0 dBTP)", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleTransparent },
            { LimiterParamIDs::limGain, 0.0f },       { LimiterParamIDs::limCeiling, -1.0f },
            { LimiterParamIDs::limLookahead, 1.5f },  { LimiterParamIDs::limAttack, 1.5f },
            { LimiterParamIDs::limRelease, 120.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f },{ LimiterParamIDs::limDither, 0.0f }
        }},
        { "Init", "Safe Ceiling Only (-0.3 dBTP)", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleTransparent },
            { LimiterParamIDs::limGain, 0.0f },       { LimiterParamIDs::limCeiling, -0.3f },
            { LimiterParamIDs::limLookahead, 2.0f },  { LimiterParamIDs::limAttack, 1.0f },
            { LimiterParamIDs::limRelease, 100.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }},

        // --- STREAMING ---
        { "Streaming", "Spotify / YouTube (-1.0 dBTP)", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleTransparent },
            { LimiterParamIDs::limGain, 4.0f },       { LimiterParamIDs::limCeiling, -1.0f },
            { LimiterParamIDs::limLookahead, 2.0f },  { LimiterParamIDs::limAttack, 2.0f },
            { LimiterParamIDs::limRelease, 150.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }},
        { "Streaming", "Apple Music Master (-1.0 dBTP)", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleDynamic },
            { LimiterParamIDs::limGain, 3.0f },       { LimiterParamIDs::limCeiling, -1.0f },
            { LimiterParamIDs::limLookahead, 2.5f },  { LimiterParamIDs::limAttack, 3.5f },
            { LimiterParamIDs::limRelease, 180.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }},
        { "Streaming", "SoundCloud Hot (-0.5 dBTP)", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleModernLoud },
            { LimiterParamIDs::limGain, 7.5f },       { LimiterParamIDs::limCeiling, -0.5f },
            { LimiterParamIDs::limLookahead, 1.2f },  { LimiterParamIDs::limAttack, 1.0f },
            { LimiterParamIDs::limRelease, 70.0f },   { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 85.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }},

        // --- MASTERING ---
        { "Mastering", "Transparent Master", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleTransparent },
            { LimiterParamIDs::limGain, 5.0f },       { LimiterParamIDs::limCeiling, -1.0f },
            { LimiterParamIDs::limLookahead, 2.5f },  { LimiterParamIDs::limAttack, 2.0f },
            { LimiterParamIDs::limRelease, 160.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 3.0f }
        }},
        { "Mastering", "Dynamic Acoustic / Jazz", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleDynamic },
            { LimiterParamIDs::limGain, 2.5f },       { LimiterParamIDs::limCeiling, -1.0f },
            { LimiterParamIDs::limLookahead, 3.5f },  { LimiterParamIDs::limAttack, 6.0f },
            { LimiterParamIDs::limRelease, 260.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 3.0f }
        }},
        { "Mastering", "Pop / Indie Punchy Master", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StylePunchy },
            { LimiterParamIDs::limGain, 6.5f },       { LimiterParamIDs::limCeiling, -0.8f },
            { LimiterParamIDs::limLookahead, 1.2f },  { LimiterParamIDs::limAttack, 2.8f },
            { LimiterParamIDs::limRelease, 95.0f },   { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 92.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }},
        { "Mastering", "CD Export (16-bit Dither)", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleTransparent },
            { LimiterParamIDs::limGain, 5.5f },       { LimiterParamIDs::limCeiling, -0.3f },
            { LimiterParamIDs::limLookahead, 2.0f },  { LimiterParamIDs::limAttack, 1.8f },
            { LimiterParamIDs::limRelease, 140.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 3.0f },{ LimiterParamIDs::limDither, 1.0f }
        }},

        // --- MIX BUS ---
        { "Mix Bus", "Mix Bus Peak Catcher", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleTransparent },
            { LimiterParamIDs::limGain, 2.0f },       { LimiterParamIDs::limCeiling, -0.5f },
            { LimiterParamIDs::limLookahead, 1.0f },  { LimiterParamIDs::limAttack, 1.0f },
            { LimiterParamIDs::limRelease, 80.0f },   { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f }
        }},
        { "Mix Bus", "Mix Bus Glue & Punch", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StylePunchy },
            { LimiterParamIDs::limGain, 3.5f },       { LimiterParamIDs::limCeiling, -0.5f },
            { LimiterParamIDs::limLookahead, 0.8f },  { LimiterParamIDs::limAttack, 3.5f },
            { LimiterParamIDs::limRelease, 110.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 90.0f }
        }},
        { "Mix Bus", "Vocal Bus Tamer", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleDynamic },
            { LimiterParamIDs::limGain, 4.0f },       { LimiterParamIDs::limCeiling, -1.0f },
            { LimiterParamIDs::limLookahead, 2.0f },  { LimiterParamIDs::limAttack, 2.5f },
            { LimiterParamIDs::limRelease, 150.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f }
        }},

        // --- DRUMS & BASS ---
        { "Drums & Bass", "Drum Bus Snap & Ceiling", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StylePunchy },
            { LimiterParamIDs::limGain, 5.0f },       { LimiterParamIDs::limCeiling, -0.3f },
            { LimiterParamIDs::limLookahead, 0.6f },  { LimiterParamIDs::limAttack, 4.5f },
            { LimiterParamIDs::limRelease, 65.0f },   { LimiterParamIDs::limAutoRel, 0.0f },
            { LimiterParamIDs::limStereoLink, 80.0f }
        }},
        { "Drums & Bass", "808 & Sub Brickwall", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleModernLoud },
            { LimiterParamIDs::limGain, 6.0f },       { LimiterParamIDs::limCeiling, -0.5f },
            { LimiterParamIDs::limLookahead, 1.5f },  { LimiterParamIDs::limAttack, 1.2f },
            { LimiterParamIDs::limRelease, 140.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f }
        }},

        // --- LOUD & CLUB ---
        { "Loud & Club", "EDM / House Competitive", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleModernLoud },
            { LimiterParamIDs::limGain, 9.0f },       { LimiterParamIDs::limCeiling, -0.3f },
            { LimiterParamIDs::limLookahead, 1.0f },  { LimiterParamIDs::limAttack, 0.8f },
            { LimiterParamIDs::limRelease, 55.0f },   { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 80.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }},
        { "Loud & Club", "Hip-Hop / Trap Loud", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StylePunchy },
            { LimiterParamIDs::limGain, 8.5f },       { LimiterParamIDs::limCeiling, -0.5f },
            { LimiterParamIDs::limLookahead, 0.9f },  { LimiterParamIDs::limAttack, 2.2f },
            { LimiterParamIDs::limRelease, 75.0f },   { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 90.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }},
        { "Loud & Club", "DnB / Dubstep Max Loud", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleModernLoud },
            { LimiterParamIDs::limGain, 11.0f },      { LimiterParamIDs::limCeiling, -0.2f },
            { LimiterParamIDs::limLookahead, 0.7f },  { LimiterParamIDs::limAttack, 0.5f },
            { LimiterParamIDs::limRelease, 45.0f },   { LimiterParamIDs::limAutoRel, 0.0f },
            { LimiterParamIDs::limStereoLink, 70.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }},

        // --- BROADCAST ---
        { "Broadcast", "Podcast / Voice (-1.0 dBTP)", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleTransparent },
            { LimiterParamIDs::limGain, 6.0f },       { LimiterParamIDs::limCeiling, -1.0f },
            { LimiterParamIDs::limLookahead, 2.5f },  { LimiterParamIDs::limAttack, 2.0f },
            { LimiterParamIDs::limRelease, 180.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f }
        }},
        { "Broadcast", "EBU R128 Safe (-1.0 dBTP)", {
            { LimiterParamIDs::limStyle, (float) LimiterParamIDs::StyleDynamic },
            { LimiterParamIDs::limGain, 3.0f },       { LimiterParamIDs::limCeiling, -1.0f },
            { LimiterParamIDs::limLookahead, 3.0f },  { LimiterParamIDs::limAttack, 3.0f },
            { LimiterParamIDs::limRelease, 220.0f },  { LimiterParamIDs::limAutoRel, 1.0f },
            { LimiterParamIDs::limStereoLink, 100.0f },{ LimiterParamIDs::limTruePeak, 1.0f },
            { LimiterParamIDs::limOversampling, 2.0f }
        }}
    };
}

//==============================================================================
// 2.5) INFOBULLES INTERACTIVES FAÇON FABFILTER DE MEOW LIMITER
//==============================================================================
std::vector<MeowTutorialStep> MeowLimiterMainView::createTutorialSteps()
{
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    return {
        { u8 ("PRESETS"),          u8 ("Voici des presets pour démarrer, mais utilisez déjà vos oreilles avant !"), [this] { return presetBar.getBounds(); } },
        { u8 ("BYPASS"),           u8 ("Coupe ou réactive le limiteur (sans clic) pour comparer ton son avant/après."), [this] { return bypassBtn.getBounds(); } },
        { u8 ("TRUE PEAK"),        u8 ("Active la détection True Peak (4x minimum) pour bloquer 100% des pics inter-échantillons (streaming/MP3)."), [this] { return truePeakBtn.getBounds(); } },
        { u8 ("1:1 MONITOR"),      u8 ("Compense le volume ajouté par GAIN pour entendre si la limitation écrase ton mix, sans être trompé par le volume !"), [this] { return unityBtn.getBounds(); } },
        { u8 ("AUTO REL"),         u8 ("Adapte automatiquement le Release au contenu : rapide sur les transitoires, doux sur les basses longues."), [this] { return autoRelBtn.getBounds(); } },
        { u8 ("Échelle dB"),       u8 ("Clique (ou molette) pour ajuster l'échelle d'affichage de la réduction de gain (3 dB/div par défaut)."), [this] { return crtScreen.getScaleBadgeBoundsInParent().expanded (2, 2); } },
        { u8 ("Compteurs LUFS"),   u8 ("Affiche Momentary, Short-Term, Integrated (BS.1770-4), True Peak et Max GR. Clique dessus pour remettre à zéro."), [this] { return crtScreen.getHudBoundsInParent().expanded (2, 2); } },
        { u8 ("Écran Limiteur"),   u8 ("Montre le signal entrant, la sortie limitée et le ruban GR. Glisse verticalement pour régler le Ceiling."), [this] { return crtScreen.getBounds(); } },
        { u8 ("GAIN (Loudness)"),  u8 ("Pousse le niveau dans le limiteur (0 à +18 dB) pour augmenter le volume sonore (LUFS)."), [this] { return gainKnob.getBounds().expanded (6, 12); } },
        { u8 ("Mètres GR & OUT"),  u8 ("GR indique combien de dB sont limités en direct ; OUT affiche le niveau de sortie stéréo."), [this] { return grMeter.getBounds().getUnion (outputMeter.getBounds()).expanded (4, 14); } },
        { u8 ("STYLE"),            u8 ("Choisit le caractère : Transparent (mastering pur), Punchy (batteries), Dynamic (naturel) ou Modern Loud (fort)."), [this] { return stylePanelArea; } },
        { u8 ("CEILING (dBTP)"),   u8 ("Plafond absolu que le son ne dépassera jamais (-1.0 dBTP recommandé pour Spotify / Apple Music)."), [this] { return ceilingKnob.getBounds().expanded (4, 14); } },
        { u8 ("LOOKAHEAD"),        u8 ("Temps d'anticipation (0.1 - 5 ms) : court = punchy, long = plus transparent. Bouton ON pour activer/couper."), [this] { return lookaheadKnob.getBounds().expanded (4, 14); } },
        { u8 ("LOOKAHEAD ON/OFF"), u8 ("Active ou coupe totalement l'anticipation Lookahead (OFF = 0 ms de latence lookahead)."), [this] { return lookaheadOnBtn.getBounds().expanded (2, 2); } },
        { u8 ("ATTACK"),           u8 ("Rapidité d'action sur les pics : lent laisse passer l'impact, rapide contrôle strictement les crêtes."), [this] { return attackKnob.getBounds().expanded (4, 14); } },
        { u8 ("RELEASE"),          u8 ("Vitesse de retour après un pic (actif uniquement quand AUTO REL est désactivé)."), [this] { return releaseKnob.getBounds().expanded (4, 14); } },
        { u8 ("STEREO LINK"),      u8 ("Le son reste toujours 100% stéréo ! 100% = baisse L et R ensemble (image centrée) ; 0% = limite L et R séparément."), [this] { return stereoLinkKnob.getBounds().expanded (4, 14); } },
        { u8 ("DITHER"),           u8 ("Ajoute un dither TPDF propre en fin de mastering (16-bit pour CD, 24-bit pour export studio)."), [this] { return ditherBox.getBounds().expanded (6, 14); } },
        { u8 ("RESET LUFS"),       u8 ("Remet à zéro le compteur LUFS Integrated, le pic max True Peak et le Max GR."), [this] { return resetMetersBtn.getBounds(); } },
        { u8 ("OVERSAMPLING"),     u8 ("Suréchantillonnage True Peak (OFF / 2x / 4x / 8x) : 4x ou 8x élimine tout aliasing et pic inter-échantillon."), [this] { return osBadge.getBounds(); } },
        { u8 ("Aide Interactive"), u8 ("Clique sur le chat pour activer ou désactiver les infobulles au survol."), [this] { return catBtn.getBounds(); } }
    };
}

//==============================================================================
// 3) VUE PRINCIPALE MEOW LIMITER (GUNPOWDER PRO)
//==============================================================================
MeowLimiterMainView::MeowLimiterMainView (MeowLimiterAudioProcessor& p)
    : audioProcessor (p),
      presetManager (p.apvts, "MEOW LIMITER", createFactoryPresets()),
      presetBrowser (presetManager),
      presetBar (presetManager, presetBrowser),
      crtScreen (p),
      styleDial (p.apvts, LimiterParamIDs::limStyle, LimiterParamIDs::styleChoices),
      osBadge (p.apvts, LimiterParamIDs::limOversampling, LimiterParamIDs::osChoices),
      tutorialOverlay ("MeowLimiter",
                       juce::String::fromUTF8 ("Bienvenue dans MEOW LIMITER"),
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
        styleDial.repaint();
        grMeter.repaint();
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

    bypassBtn.setToggleState (audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limIn)->load() < 0.5f,
                              juce::dontSendNotification);
    bypassBtn.onClick = [this]
    {
        const bool bypassed = bypassBtn.getToggleState();
        if (auto* param = audioProcessor.apvts.getParameter (LimiterParamIDs::limIn))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (bypassed ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    };
    addAndMakeVisible (bypassBtn);
    addAndMakeVisible (themeBtn);
    addAndMakeVisible (truePeakBtn);
    addAndMakeVisible (unityBtn);
    addAndMakeVisible (autoRelBtn);

    // Grand écran + Panneau GAIN & Mètres
    addAndMakeVisible (crtScreen);
    setupKnob (gainKnob, 0, 0.0, false, 1, 200); // Grosse roue HeroWheel 3D !
    addAndMakeVisible (grMeter);
    addAndMakeVisible (outputMeter);

    // Panneau bas gauche : sélecteur cranté 3D STYLE
    addAndMakeVisible (styleDial);

    // Panneau bas droite : Contrôles Limiteur
    setupKnob (ceilingKnob,    0,  -1.0, false, 3, 175); // Gain Studio 3D cannelé
    setupKnob (lookaheadKnob,  1,   1.5, false, 0, 175);
    addAndMakeVisible (lookaheadOnBtn);
    setupKnob (attackKnob,     1,   1.5, false, 0, 175);
    setupKnob (releaseKnob,    1, 120.0, false, 0, 175);
    setupKnob (stereoLinkKnob, 0, 100.0, false, 2, 165);

    ditherBox.addItemList (LimiterParamIDs::ditherChoices, 1);
    ditherBox.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (ditherBox);

    resetMetersBtn.setClickingTogglesState (false);
    resetMetersBtn.onClick = [this]
    {
        audioProcessor.requestLoudnessReset();
        crtScreen.repaint();
    };
    addAndMakeVisible (resetMetersBtn);

    addChildComponent (presetBrowser);

    addAndMakeVisible (osBadge);
    tutorialOverlay.onActiveChanged = [this] (bool on) { catBtn.setActive (on); };
    tutorialOverlay.isSuppressed    = [this] { return presetBrowser.isVisible(); };
    catBtn.onClick = [this] { tutorialOverlay.toggleHelp(); };
    addAndMakeVisible (catBtn);
    addChildComponent (tutorialOverlay);

    // Attachments APVTS
    truePeakAtt    = std::make_unique<ButtonAtt> (audioProcessor.apvts, LimiterParamIDs::limTruePeak,    truePeakBtn);
    unityAtt       = std::make_unique<ButtonAtt> (audioProcessor.apvts, LimiterParamIDs::limUnityGain,   unityBtn);
    autoRelAtt     = std::make_unique<ButtonAtt> (audioProcessor.apvts, LimiterParamIDs::limAutoRel,     autoRelBtn);
    lookaheadOnAtt = std::make_unique<ButtonAtt> (audioProcessor.apvts, LimiterParamIDs::limLookaheadOn, lookaheadOnBtn);
    gainAtt        = std::make_unique<SliderAtt> (audioProcessor.apvts, LimiterParamIDs::limGain,        gainKnob);
    ceilingAtt     = std::make_unique<SliderAtt> (audioProcessor.apvts, LimiterParamIDs::limCeiling,     ceilingKnob);
    lookaheadAtt   = std::make_unique<SliderAtt> (audioProcessor.apvts, LimiterParamIDs::limLookahead,   lookaheadKnob);
    attackAtt      = std::make_unique<SliderAtt> (audioProcessor.apvts, LimiterParamIDs::limAttack,      attackKnob);
    releaseAtt     = std::make_unique<SliderAtt> (audioProcessor.apvts, LimiterParamIDs::limRelease,     releaseKnob);
    stereoLinkAtt  = std::make_unique<SliderAtt> (audioProcessor.apvts, LimiterParamIDs::limStereoLink,  stereoLinkKnob);
    ditherAtt      = std::make_unique<ComboAtt>  (audioProcessor.apvts, LimiterParamIDs::limDither,      ditherBox);

    const bool initAutoRel = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limAutoRel)->load() > 0.5f;
    releaseKnob.setEnabled (! initAutoRel);
    const bool initLaOn = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limLookaheadOn)->load() > 0.5f;
    lookaheadKnob.setEnabled (initLaOn);

    startTimerHz (60);
}

MeowLimiterMainView::~MeowLimiterMainView()
{
    stopTimer();
    MeowThemeManager::getInstance().removeListener (&themeListener);
    setLookAndFeel (nullptr);
}

void MeowLimiterMainView::setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 15);
    s.setDoubleClickReturnValue (true, defaultVal);
    s.setMouseDragSensitivity (dragSensitivity);
    s.getProperties().set (MeowTheme::propAccentRole, accentRole);
    s.getProperties().set (MeowTheme::propBipolar,    bipolar);
    s.getProperties().set (MeowTheme::propKnobStyle,  knobStyle);
    addAndMakeVisible (s);
}

void MeowLimiterMainView::timerCallback()
{
    const bool isBypassed = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limIn)->load() < 0.5f;
    if (bypassBtn.getToggleState() != isBypassed)
        bypassBtn.setToggleState (isBypassed, juce::dontSendNotification);

    const bool autoRelOn = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limAutoRel)->load() > 0.5f;
    if (releaseKnob.isEnabled() == autoRelOn)
    {
        releaseKnob.setEnabled (! autoRelOn);
        repaint (controlsPanelArea);
    }

    const bool laOn = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limLookaheadOn)->load() > 0.5f;
    if (lookaheadKnob.isEnabled() != laOn)
    {
        lookaheadKnob.setEnabled (laOn);
        repaint (controlsPanelArea);
    }

    const int  curStyle = (int) audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limStyle)->load();
    const bool tpOn     = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limTruePeak)->load() > 0.5f;
    const bool unityOn  = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limUnityGain)->load() > 0.5f;
    const int  osFactor = audioProcessor.getEffectiveOsFactor();

    const int footerHash = curStyle + (tpOn ? 16 : 0) + (unityOn ? 32 : 0) + osFactor * 64;
    if (footerHash != lastFooterHash)
    {
        lastFooterHash = footerHash;
        repaint (footerArea);
    }

    const int curOs = (int) audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limOversampling)->load();
    if (curOs != lastOsMode)
    {
        lastOsMode = curOs;
        osBadge.repaint();
    }

    const float smoothIn  = audioProcessor.getSmoothedInputDb();
    const float smoothOut = audioProcessor.getSmoothedOutputDb();
    const float smoothGr  = audioProcessor.getSmoothedGrDb();
    const auto  blkCnt    = audioProcessor.getAudioBlockCounter();
    const float outL      = audioProcessor.consumeOutputPeak (0);
    const float outR      = audioProcessor.consumeOutputPeak (1);

    const bool screenWasIdle = crtScreen.isIdle();
    const bool grWasIdle     = grMeter.isIdle();
    const bool outWasIdle    = outputMeter.isIdle();

    crtScreen.pushFrame (smoothIn, smoothOut, smoothGr, blkCnt);
    grMeter.setGainReductionDb (smoothGr);
    outputMeter.setLevels (outL, outR);

    const float paramHash = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limCeiling)->load()
                          + audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limGain)->load() * 2.3f
                          + (float) footerHash * 11.0f
                          + (isBypassed ? 1000.0f : 0.0f);
    const bool paramsChanged = (paramHash != lastUiParamHash);
    lastUiParamHash = paramHash;

    // Détecte tout changement de 0.1 dB sur M / S / I / TP / Max GR même quand la forme d'onde est déjà en idle !
    const int hudHash = juce::roundToInt (audioProcessor.getMomentaryLufs()  * 10.0f) * 31
                      + juce::roundToInt (audioProcessor.getShortTermLufs()  * 10.0f) * 131
                      + juce::roundToInt (audioProcessor.getIntegratedLufs() * 10.0f) * 521
                      + juce::roundToInt (audioProcessor.getMaxTruePeakDb()  * 10.0f) * 2053
                      + juce::roundToInt (audioProcessor.getMaxGrDb()        * 10.0f) * 8209;
    const bool hudChanged = (hudHash != lastHudHash);
    lastHudHash = hudHash;

    // 0 % CPU graphique à l'arrêt, MAIS rafraîchissement garanti des compteurs LUFS / True Peak & RESET !
    if (! grWasIdle || ! grMeter.isIdle())
        grMeter.repaint();
    if (! outWasIdle || ! outputMeter.isIdle())
        outputMeter.repaint();
    if (paramsChanged || hudChanged || ! screenWasIdle || ! crtScreen.isIdle())
        crtScreen.repaint();
}

//==============================================================================
void MeowLimiterMainView::resized()
{
    presetBrowser.setBounds (getLocalBounds());
    tutorialOverlay.setBounds (getLocalBounds());

    auto area = getLocalBounds();
    footerArea = area.removeFromBottom (38);
    catBtn .setBounds (footerArea.getRight() - 56, footerArea.getY() + 3, 36, footerArea.getHeight() - 6);
    osBadge.setBounds (catBtn.getX() - 84, footerArea.getCentreY() - 11, 74, 22);

    auto body = area.reduced (16, 10);

    // 1) Barre supérieure claire et aérée
    auto topBar = body.removeFromTop (36);
    presetBar  .setBounds (topBar.removeFromLeft (304).reduced (0, 2));
    topBar.removeFromLeft (8);
    bypassBtn  .setBounds (topBar.removeFromLeft (90).reduced (0, 2));
    topBar.removeFromLeft (8);
    themeBtn   .setBounds (topBar.removeFromLeft (44).withSizeKeepingCentre (44, 24));

    autoRelBtn .setBounds (topBar.removeFromRight (104).reduced (0, 2));
    topBar.removeFromRight (6);
    unityBtn   .setBounds (topBar.removeFromRight (122).reduced (0, 2));
    topBar.removeFromRight (6);
    truePeakBtn.setBounds (topBar.removeFromRight (114).reduced (0, 2));

    body.removeFromTop (10);

    // 2) Zone haute : Grand Écran moderne + Panneau GAIN & Mètres
    auto upperDeck = body.removeFromTop (292);
    gainPanelArea = upperDeck.removeFromRight (218);
    upperDeck.removeFromRight (12);
    crtScreen.setBounds (upperDeck);

    auto gIn = gainPanelArea.reduced (10, 12);
    auto metersCol = gIn.removeFromRight (38);
    auto mInner = metersCol.withTrimmedTop (18).withTrimmedBottom (4);
    grMeter    .setBounds (mInner.removeFromLeft (14).reduced (1, 0));
    mInner.removeFromLeft (4);
    outputMeter.setBounds (mInner.removeFromLeft (18).reduced (1, 0));
    gIn.removeFromRight (6);
    gainKnob.setBounds (gIn.withTrimmedTop (24).withSizeKeepingCentre (136, 146));

    body.removeFromTop (12);

    // 3) Zone basse : STYLE (gauche) + LIMITER CONTROLS (droite)
    stylePanelArea = body.removeFromLeft (378);
    body.removeFromLeft (12);
    controlsPanelArea = body;

    styleDial.setBounds (stylePanelArea.withTrimmedTop (24).reduced (8, 6));

    auto cIn = controlsPanelArea.withTrimmedTop (32).reduced (10, 6);
    auto row1 = cIn.removeFromTop (98);
    const int w4 = row1.getWidth() / 4;
    ceilingKnob  .setBounds (row1.removeFromLeft (w4).withSizeKeepingCentre (94, 96));

    auto laSlot   = row1.removeFromLeft (w4);
    auto laBounds = laSlot.withSizeKeepingCentre (84, 92).translated (-16, 0);
    lookaheadKnob .setBounds (laBounds);
    lookaheadOnBtn.setBounds (laBounds.getRight() + 2, laBounds.getBottom() - 25, 40, 21);

    attackKnob   .setBounds (row1.removeFromLeft (w4).withSizeKeepingCentre (90, 94));
    releaseKnob  .setBounds (row1.withSizeKeepingCentre (90, 94));

    cIn.removeFromTop (16);
    auto row2 = cIn;
    const int w3 = row2.getWidth() / 3;
    stereoLinkKnob.setBounds (row2.removeFromLeft (w3).withSizeKeepingCentre (80, 82));

    auto ditherSlot = row2.removeFromLeft (w3);
    ditherBox.setBounds (ditherSlot.withSizeKeepingCentre (112, 26).translated (0, 6));

    auto resetSlot = row2;
    resetMetersBtn.setBounds (resetSlot.withSizeKeepingCentre (118, 30).translated (0, 6));

    if (! tutorialChecked && getWidth() > 0 && getHeight() > 0)
    {
        tutorialChecked = true;
        tutorialOverlay.startIfFirstLaunch();
    }
}

//==============================================================================
void MeowLimiterMainView::paint (juce::Graphics& g)
{
    MeowDraw::drawGunpowderChassisFast (g, getWidth(), getHeight());

    MeowDraw::drawScrew (g, 10.0f, 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, 10.0f);
    MeowDraw::drawScrew (g, 10.0f, (float) getHeight() - 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, (float) getHeight() - 10.0f);

    MeowDraw::drawRecessedPanel (g, gainPanelArea);
    MeowDraw::drawRecessedPanel (g, stylePanelArea);
    MeowDraw::drawRecessedPanel (g, controlsPanelArea);

    MeowDraw::drawSectionHeader (g, gainPanelArea.withHeight (22).reduced (8, 3),     "GAIN");
    MeowDraw::drawSectionHeader (g, stylePanelArea.withHeight (22).reduced (8, 3),    "STYLE");
    MeowDraw::drawSectionHeader (g, controlsPanelArea.withHeight (22).reduced (8, 3), "LIMITER CONTROLS");

    MeowDraw::drawKnobLabel (g, gainKnob,       "DRIVE",       true);
    MeowDraw::drawKnobLabel (g, ceilingKnob,    "CEILING",     true);
    MeowDraw::drawKnobLabel (g, lookaheadKnob,  "LOOKAHEAD",   true);
    MeowDraw::drawKnobLabel (g, attackKnob,     "ATTACK",      true);
    MeowDraw::drawKnobLabel (g, releaseKnob,    "RELEASE",     true);
    MeowDraw::drawKnobLabel (g, stereoLinkKnob, "STEREO LINK", true);

    // Label DITHER au-dessus du sélecteur Dither
    g.setColour (MeowTheme::silkMuted);
    g.setFont (juce::FontOptions (8.6f, juce::Font::bold));
    g.drawText ("DITHER", ditherBox.getX(), ditherBox.getY() - 16, ditherBox.getWidth(), 13, juce::Justification::centred);

    g.setFont (juce::FontOptions (8.2f, juce::Font::bold));
    g.drawText ("GR",  grMeter.getX() - 4,     grMeter.getY() - 13,     grMeter.getWidth() + 8,     12, juce::Justification::centred);
    g.drawText ("OUT", outputMeter.getX() - 4, outputMeter.getY() - 13, outputMeter.getWidth() + 8, 12, juce::Justification::centred);

    const int  style    = (int) audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limStyle)->load();
    const bool tpOn     = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limTruePeak)->load() > 0.5f;
    const bool unityOn  = audioProcessor.apvts.getRawParameterValue (LimiterParamIDs::limUnityGain)->load() > 0.5f;
    const int  osFactor = audioProcessor.getEffectiveOsFactor();

    const juce::String statusTxt = unityOn
        ? "1:1 MONITOR ACTIVE | " + LimiterParamIDs::styleChoices[juce::jlimit (0, 3, style)].toUpperCase()
        : ((tpOn ? ("TRUE PEAK " + juce::String (osFactor) + "x | ") : ("OS " + juce::String (osFactor) + "x | "))
           + LimiterParamIDs::styleChoices[juce::jlimit (0, 3, style)].toUpperCase());

    MeowDraw::drawCenteredFooter (g, footerArea, statusTxt, "MEOW LIMITER", false);
}
