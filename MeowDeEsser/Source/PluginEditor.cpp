/*
  ==============================================================================

    PluginEditor.cpp  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW DE-ESSER (Waves DeEsser)

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// 1) TOUR VERTICALE SIDECHAIN + THRESHOLD + ATTEN + OUT (FAÇON WAVES DEESSER)
//==============================================================================
MeowDeEsserVerticalBar::MeowDeEsserVerticalBar (MeowDeEsserAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void MeowDeEsserVerticalBar::pushFrame (float smoothScDb, float smoothGrDb,
                                        float outPeakL, float outPeakR, juce::uint32 blockCounter) noexcept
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
    const float tSc    = stopped ? -60.0f : juce::jlimit (-60.0f, 0.0f, smoothScDb);
    const float tGr    = stopped ?   0.0f : juce::jlimit (  0.0f, 24.0f, smoothGrDb);

    liveScDb += (tSc - liveScDb) * (tSc > liveScDb ? 0.54f : 0.20f);
    liveGrDb += (tGr - liveGrDb) * (tGr > liveGrDb ? 0.54f : 0.22f);
    if (liveScDb < -59.6f) liveScDb = -60.0f;
    if (liveGrDb < 0.02f)  liveGrDb = 0.0f;

    if (liveScDb >= peakHoldScDb)
    {
        peakHoldScDb = liveScDb;
        scHoldFrames = 26;
    }
    else if (scHoldFrames > 0)
    {
        --scHoldFrames;
    }
    else
    {
        peakHoldScDb = juce::jmax (liveScDb, peakHoldScDb - 0.75f);
        if (peakHoldScDb < -59.6f) peakHoldScDb = -60.0f;
    }

    const float dbL = (outPeakL > 1.0e-4f) ? juce::jlimit (-60.0f, 0.0f, MeowDsp::fastGainToDb (outPeakL, -60.0f)) : -60.0f;
    const float dbR = (outPeakR > 1.0e-4f) ? juce::jlimit (-60.0f, 0.0f, MeowDsp::fastGainToDb (outPeakR, -60.0f)) : -60.0f;

    outSmoothL = (dbL > outSmoothL) ? dbL : juce::jmax (-60.0f, outSmoothL - 1.35f);
    outSmoothR = (dbR > outSmoothR) ? dbR : juce::jmax (-60.0f, outSmoothR - 1.35f);

    if (dbL >= outHoldL) { outHoldL = dbL; outHoldFramesL = 24; }
    else if (outHoldFramesL > 0) --outHoldFramesL;
    else outHoldL = juce::jmax (outSmoothL, outHoldL - 0.75f);

    if (dbR >= outHoldR) { outHoldR = dbR; outHoldFramesR = 24; }
    else if (outHoldFramesR > 0) --outHoldFramesR;
    else outHoldR = juce::jmax (outSmoothR, outHoldR - 0.75f);
}

juce::Rectangle<float> MeowDeEsserVerticalBar::getGlassArea()  const { return getLocalBounds().toFloat().reduced (7.5f); }
juce::Rectangle<float> MeowDeEsserVerticalBar::getBottomBar()  const { return getGlassArea().removeFromBottom (26.0f).reduced (8.0f, 3.0f); }

juce::Rectangle<float> MeowDeEsserVerticalBar::getScaleArea() const
{
    auto body = getGlassArea().withTrimmedTop (36.0f).withTrimmedBottom (30.0f).reduced (8.0f, 2.0f);
    return body.withWidth (30.0f);
}

juce::Rectangle<float> MeowDeEsserVerticalBar::getScBarArea() const
{
    auto body = getGlassArea().withTrimmedTop (36.0f).withTrimmedBottom (30.0f).reduced (8.0f, 2.0f);
    return juce::Rectangle<float> (body.getX() + 34.0f, body.getY(), 108.0f, body.getHeight());
}

juce::Rectangle<float> MeowDeEsserVerticalBar::getGrBarArea() const
{
    auto scR = getScBarArea();
    return juce::Rectangle<float> (scR.getRight() + 14.0f, scR.getY(), 28.0f, scR.getHeight());
}

juce::Rectangle<float> MeowDeEsserVerticalBar::getOutBarArea() const
{
    auto grR = getGrBarArea();
    return juce::Rectangle<float> (grR.getRight() + 8.0f, grR.getY(), 24.0f, grR.getHeight());
}

float MeowDeEsserVerticalBar::dbToY (float db, const juce::Rectangle<float>& bar) noexcept
{
    const float clamped = juce::jlimit (-60.0f, 0.0f, db);
    const float norm    = (clamped + 60.0f) / 60.0f;
    return bar.getBottom() - norm * bar.getHeight();
}

float MeowDeEsserVerticalBar::yToDb (float y, const juce::Rectangle<float>& bar) noexcept
{
    const float norm = juce::jlimit (0.0f, 1.0f, (bar.getBottom() - y) / juce::jmax (1.0f, bar.getHeight()));
    return norm * 60.0f - 60.0f;
}

void MeowDeEsserVerticalBar::mouseMove (const juce::MouseEvent& e)
{
    const bool overBar = getScBarArea().expanded (10.0f, 4.0f).contains (e.position);
    const bool overBot = getBottomBar().contains (e.position);

    if (overBar != hoveringBar || overBot != hoveringBottom)
    {
        hoveringBar    = overBar;
        hoveringBottom = overBot;
        setMouseCursor (overBar ? juce::MouseCursor::UpDownResizeCursor
                                : (overBot ? juce::MouseCursor::PointingHandCursor
                                           : juce::MouseCursor::NormalCursor));
        repaint();
    }
}

void MeowDeEsserVerticalBar::mouseExit (const juce::MouseEvent&)
{
    if ((hoveringBar || hoveringBottom) && ! draggingThresh)
    {
        hoveringBar    = false;
        hoveringBottom = false;
        repaint();
    }
}

void MeowDeEsserVerticalBar::mouseDown (const juce::MouseEvent& e)
{
    if (getBottomBar().contains (e.position))
    {
        processor.requestResetMaxGr();
        repaint();
        return;
    }

    const auto bar = getScBarArea();
    if (! bar.expanded (10.0f, 6.0f).contains (e.position))
        return;

    draggingThresh = true;
    lastDragPos    = e.position;
    dragThreshDb   = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsThresh)->load();

    const float curY = dbToY (dragThreshDb, bar);
    if (std::abs (e.position.y - curY) > 12.0f)
    {
        dragThreshDb = juce::jlimit (-60.0f, 0.0f, yToDb (e.position.y, bar));
        dragOffsetY  = 0.0f;
    }
    else
    {
        dragOffsetY = curY - e.position.y;
    }

    if (auto* p = processor.apvts.getParameter (DeEsserParamIDs::dsThresh))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (dragThreshDb));
    }
    repaint();
}

void MeowDeEsserVerticalBar::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingThresh) return;
    const auto bar = getScBarArea();

    if (e.mods.isShiftDown())
    {
        const float dy   = (e.position.y - lastDragPos.y) * 0.25f;
        const float newY = dbToY (dragThreshDb, bar) + dy;
        dragThreshDb = juce::jlimit (-60.0f, 0.0f, yToDb (newY, bar));
    }
    else
    {
        dragThreshDb = juce::jlimit (-60.0f, 0.0f, yToDb (e.position.y + dragOffsetY, bar));
    }
    lastDragPos = e.position;

    if (auto* p = processor.apvts.getParameter (DeEsserParamIDs::dsThresh))
        p->setValueNotifyingHost (p->convertTo0to1 (dragThreshDb));
    repaint();
}

void MeowDeEsserVerticalBar::mouseUp (const juce::MouseEvent&)
{
    if (! draggingThresh) return;
    if (auto* p = processor.apvts.getParameter (DeEsserParamIDs::dsThresh))
        p->endChangeGesture();
    draggingThresh = false;
    repaint();
}

void MeowDeEsserVerticalBar::paint (juce::Graphics& g)
{
    g.fillAll (MeowTheme::gunpowderMid);
    const auto glass  = MeowDraw::drawCrtFrame (g, getLocalBounds());
    const auto scaleR = getScaleArea();
    const auto scR    = getScBarArea();
    const auto grR    = getGrBarArea();
    const auto outR   = getOutBarArea();
    const auto botR   = getBottomBar();

    const bool  active     = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsIn)->load() > 0.5f;
    const bool  auditionOn = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsAudition)->load() > 0.5f;
    const bool  splitBand  = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsSplitBand)->load() > 0.5f;
    const float threshDb   = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsThresh)->load();

    const juce::Colour pri       = MeowTheme::primary();
    const juce::Colour priBright = MeowTheme::primaryBright();
    const juce::Colour priDeep   = MeowTheme::primaryDeep();
    const juce::Colour sec       = MeowTheme::secondary();
    const juce::Colour core      = MeowTheme::traceCore();

    const bool isAttenuating = active && (liveGrDb > 0.15f);

    // 1) En-tête : voyant LED + statut
    {
        auto header = glass.withHeight (20.0f).reduced (10.0f, 2.0f);
        MeowDraw::drawLed3D (g, header.getX() + 5.0f, header.getCentreY(), 3.2f,
                             active && (isAttenuating || auditionOn), auditionOn ? sec : pri);

        const juce::String stTxt = ! active ? "BYPASSED"
                                 : (auditionOn ? "AUDITION"
                                 : (isAttenuating ? "DE-ESSING" : "READY"));

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.4f, juce::Font::bold));
        g.setColour (! active ? sec : (auditionOn ? sec : (isAttenuating ? priBright : MeowTheme::silkText)));
        g.drawText (stTxt, header.withTrimmedLeft (14.0f).toNearestInt(), juce::Justification::centredLeft, false);

        g.setColour (MeowTheme::silkMuted);
        g.drawText (splitBand ? "SPLIT" : "WIDE", header.toNearestInt(), juce::Justification::centredRight, false);
    }

    // Titres des 3 colonnes verticales
    {
        g.setFont (juce::FontOptions (7.8f, juce::Font::bold));
        g.setColour (MeowTheme::silkMuted);
        g.drawText ("THRESHOLD / SC", juce::roundToInt (scR.getX()), juce::roundToInt (scR.getY()) - 14, juce::roundToInt (scR.getWidth()), 12, juce::Justification::centred);
        g.drawText ("ATTEN",          juce::roundToInt (grR.getX()) - 6,  juce::roundToInt (grR.getY()) - 14,  juce::roundToInt (grR.getWidth()) + 12, 12, juce::Justification::centred);
        g.drawText ("OUT",            juce::roundToInt (outR.getX()) - 4, juce::roundToInt (outR.getY()) - 14, juce::roundToInt (outR.getWidth()) + 8,  12, juce::Justification::centred);
    }

    // 2) Échelle verticale dB (0 à -60 dB)
    {
        static constexpr float ticks[] { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f };
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.2f, juce::Font::plain));
        for (float d : ticks)
        {
            const float y = dbToY (d, scR);
            g.setColour (MeowTheme::silkMuted.withAlpha (0.72f));
            g.drawText (juce::String ((int) d),
                        juce::roundToInt (scaleR.getX()), juce::roundToInt (y) - 6,
                        juce::roundToInt (scaleR.getWidth()) - 2, 12,
                        juce::Justification::centredRight);
        }
    }

    // 3) GRANDE BARRE VERTICALE SIDECHAIN + POIGNÉE THRESHOLD FAÇON WAVES DEESSER
    {
        g.setColour (juce::Colour (0xff07080c));
        g.fillRoundedRectangle (scR, 5.0f);

        const float thY = dbToY (threshDb, scR);
        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clipP;
            clipP.addRoundedRectangle (scR.reduced (1.0f), 4.0f);
            g.reduceClipRegion (clipP);

            // Grille dB subtile
            static constexpr float gridTicks[] { -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f };
            for (float d : gridTicks)
            {
                const float y = dbToY (d, scR);
                g.setColour (MeowTheme::screenGrid.withAlpha (0.85f));
                g.drawHorizontalLine (juce::roundToInt (y), scR.getX() + 2.0f, scR.getRight() - 2.0f);
            }

            // Zone au-dessus du seuil légèrement teintée (zone active de détection des "S")
            if (thY > scR.getY() + 1.0f)
            {
                g.setColour (pri.withAlpha (0.09f));
                g.fillRect (juce::Rectangle<float> (scR.getX(), scR.getY(), scR.getWidth(), thY - scR.getY()));
            }

            // Niveau vertical Sidechain (énergie des sifflantes en direct !)
            if (liveScDb > -59.5f)
            {
                const float levY = dbToY (liveScDb, scR);
                auto barRect = juce::Rectangle<float> (scR.getX() + 4.0f, levY,
                                                       scR.getWidth() - 8.0f, scR.getBottom() - levY);

                // Partie SOUS le seuil : sobre (gris-ardoise lumineux)
                const float splitY = juce::jmax (levY, thY);
                if (splitY < scR.getBottom())
                {
                    auto lowerR = juce::Rectangle<float> (barRect.getX(), splitY, barRect.getWidth(), scR.getBottom() - splitY);
                    juce::ColourGradient loGrad (juce::Colour (0xff5c6272), lowerR.getX(), scR.getY(),
                                                 juce::Colour (0xff20232b), lowerR.getX(), scR.getBottom(), false);
                    g.setGradientFill (loGrad);
                    g.fillRoundedRectangle (lowerR, 2.0f);
                }

                // Partie AU-DESSUS du seuil (détection active !) : s'illumine vivement dans le thème !
                if (levY < thY)
                {
                    auto upperR = juce::Rectangle<float> (barRect.getX(), levY, barRect.getWidth(), thY - levY);
                    juce::ColourGradient hiGrad (priBright, upperR.getX(), scR.getY(),
                                                 pri,       upperR.getX(), thY, false);
                    g.setGradientFill (hiGrad);
                    g.fillRect (upperR);

                    g.setColour (core.withAlpha (0.85f));
                    g.fillRect (upperR.getX(), levY, upperR.getWidth(), 2.0f);
                }

                // Micro-segments horizontaux façon barre pro Waves
                g.setColour (juce::Colours::black.withAlpha (0.18f));
                for (float sy = scR.getBottom() - 4.0f; sy > levY; sy -= 4.0f)
                    g.drawHorizontalLine (juce::roundToInt (sy), barRect.getX(), barRect.getRight());
            }

            // Peak hold fin
            if (peakHoldScDb > -58.5f)
            {
                const float pkY = dbToY (peakHoldScDb, scR);
                g.setColour ((peakHoldScDb >= threshDb) ? core : MeowTheme::silkMuted.withAlpha (0.72f));
                g.fillRect (scR.getX() + 5.0f, pkY - 1.0f, scR.getWidth() - 10.0f, 1.8f);
            }

            // Ligne THRESHOLD brillante au 1er plan
            const float lineW = (draggingThresh || hoveringBar) ? 2.6f : 2.0f;
            g.setColour (juce::Colours::black.withAlpha (0.76f));
            g.fillRect (scR.getX(), thY - 2.8f, scR.getWidth(), 5.6f);
            g.setColour (sec.withAlpha (draggingThresh ? 0.50f : 0.28f));
            g.fillRect (scR.getX(), thY - 4.2f, scR.getWidth(), 8.4f);
            g.setColour (draggingThresh ? core : sec);
            g.fillRect (scR.getX(), thY - lineW * 0.5f, scR.getWidth(), lineW);
        }

        // Cadre + Poignée triangulaire tactile façon Waves DeEsser !
        g.setColour ((hoveringBar || draggingThresh) ? sec.withAlpha (0.80f) : MeowTheme::hairlineBright);
        g.drawRoundedRectangle (scR.reduced (0.5f), 5.0f, 1.0f);

        juce::Path rTri, lTri;
        rTri.addTriangle (scR.getRight() - 1.0f, thY, scR.getRight() + 8.0f, thY - 6.0f, scR.getRight() + 8.0f, thY + 6.0f);
        lTri.addTriangle (scR.getX() + 1.0f,     thY, scR.getX() - 5.0f,     thY - 4.5f, scR.getX() - 5.0f,     thY + 4.5f);
        g.setColour (draggingThresh ? core : sec);
        g.fillPath (rTri);
        g.fillPath (lTri);
        g.setColour (juce::Colours::black.withAlpha (0.58f));
        g.strokePath (rTri, juce::PathStrokeType (0.9f));
    }

    // 4) BARRE VERTICALE ATTENUATION (GR : 0 à -24 dB qui descend du haut !)
    {
        g.setColour (juce::Colour (0xff07080c));
        g.fillRoundedRectangle (grR, 3.5f);
        g.setColour (MeowTheme::hairline);
        g.drawRoundedRectangle (grR.reduced (0.5f), 3.5f, 0.85f);

        auto inner = grR.reduced (3.0f);
        constexpr int numSegs = 34;
        const float segH = (inner.getHeight() - (float) (numSegs - 1) * 1.3f) / (float) numSegs;
        const float normGr = active ? juce::jlimit (0.0f, 1.0f, liveGrDb / 24.0f) : 0.0f;
        const int litCount = juce::roundToInt (normGr * (float) numSegs);

        for (int i = 0; i < numSegs; ++i)
        {
            const float y = inner.getY() + (float) i * (segH + 1.3f);
            const bool lit = (i < litCount);
            const float r = (float) i / (float) (numSegs - 1);
            const juce::Colour col = (r > 0.62f) ? pri : (r > 0.25f ? sec : core);
            g.setColour (lit ? col : juce::Colour (0xff15161b));
            g.fillRoundedRectangle (inner.getX(), y, inner.getWidth(), segH, 0.8f);
        }
    }

    // 5) BARRE VERTICALE STÉRÉO OUT (L / R)
    {
        g.setColour (juce::Colour (0xff07080c));
        g.fillRoundedRectangle (outR, 3.5f);
        g.setColour (MeowTheme::hairline);
        g.drawRoundedRectangle (outR.reduced (0.5f), 3.5f, 0.85f);

        auto inner = outR.reduced (3.0f);
        constexpr int numSegs = 34;
        const float segH = (inner.getHeight() - (float) (numSegs - 1) * 1.3f) / (float) numSegs;
        const float colW = (inner.getWidth() - 2.0f) * 0.5f;
        const std::array<float, 2> vals  { outSmoothL, outSmoothR };
        const std::array<float, 2> holds { outHoldL,   outHoldR   };

        for (int ch = 0; ch < 2; ++ch)
        {
            const float cx = inner.getX() + (float) ch * (colW + 2.0f);
            const float norm  = juce::jlimit (0.0f, 1.0f, (vals[(size_t) ch]  + 60.0f) / 60.0f);
            const float hNorm = juce::jlimit (0.0f, 1.0f, (holds[(size_t) ch] + 60.0f) / 60.0f);
            const int litSegs = juce::roundToInt (norm  * (float) numSegs);
            const int holdSeg = juce::jlimit (0, numSegs - 1, juce::roundToInt (hNorm * (float) (numSegs - 1)));

            for (int i = 0; i < numSegs; ++i)
            {
                const float y = inner.getBottom() - (float) (i + 1) * segH - (float) i * 1.3f;
                const bool lit = (i < litSegs) || (i == holdSeg && holds[(size_t) ch] > -58.0f);
                const float ratio = (float) i / (float) (numSegs - 1);
                const juce::Colour col = (ratio > 0.88f) ? pri : (ratio > 0.74f ? sec : MeowTheme::silkBright);
                g.setColour (lit ? col : juce::Colour (0xff15161b));
                g.fillRoundedRectangle (cx, y, colW, segH, 0.8f);
            }
        }
    }

    // 6) Lecture numérique bas (cliquable pour Reset MAX GR)
    {
        g.setColour (MeowTheme::hudCellDark);
        g.fillRoundedRectangle (botR, 3.0f);
        g.setColour (hoveringBottom ? pri.withAlpha (0.72f) : MeowTheme::hairline);
        g.drawRoundedRectangle (botR, 3.0f, 0.85f);

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::bold));
        g.setColour (sec);
        g.drawText ("TH " + juce::String (threshDb, 1) + " dB",
                    botR.reduced (7.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, false);

        const float maxGr = processor.getMaxGrDb();
        const juce::String grTxt = maxGr > 0.05f ? ("MAX -" + juce::String (maxGr, 1)) : "MAX 0.0";
        g.setColour (maxGr > 0.2f ? priBright : MeowTheme::silkBright);
        g.drawText (grTxt, botR.reduced (7.0f, 0.0f).toNearestInt(), juce::Justification::centredRight, false);
    }

    MeowDraw::drawCrtOverlay (g, glass);
}

//==============================================================================
// 2) ÉCRAN COURBE DE FILTRE DYNAMIQUE 1-20 kHz + SPECTRE FFT TEMPS RÉEL
//==============================================================================
MeowDeEsserFilterScreen::MeowDeEsserFilterScreen (MeowDeEsserAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    rtaTargetDb.fill (-110.0f);
    rtaSmoothed.fill (-110.0f);
    setMouseCursor (juce::MouseCursor::CrosshairCursor);
}

juce::Rectangle<float> MeowDeEsserFilterScreen::getGlassArea() const { return getLocalBounds().toFloat().reduced (7.5f); }
juce::Rectangle<float> MeowDeEsserFilterScreen::getPlotArea()  const { return getGlassArea().withTrimmedTop (22.0f).withTrimmedBottom (10.0f).reduced (10.0f, 4.0f); }

float MeowDeEsserFilterScreen::freqToX (float freq, const juce::Rectangle<float>& plot) noexcept
{
    const float clamped = juce::jlimit (1000.0f, 20000.0f, freq);
    const float norm    = std::log10 (clamped / 1000.0f) / std::log10 (20.0f);
    return plot.getX() + norm * plot.getWidth();
}

float MeowDeEsserFilterScreen::xToFreq (float x, const juce::Rectangle<float>& plot) noexcept
{
    const float norm = juce::jlimit (0.0f, 1.0f, (x - plot.getX()) / juce::jmax (1.0f, plot.getWidth()));
    return 1000.0f * std::pow (20.0f, norm);
}

float MeowDeEsserFilterScreen::dbToY (float db, const juce::Rectangle<float>& plot) noexcept
{
    // Échelle de réponse filtre : +3 dB (haut) à -24 dB (bas) -> 0 dB bien visible tout en haut !
    const float clamped = juce::jlimit (-24.0f, 3.0f, db);
    const float norm    = (clamped + 24.0f) / 27.0f;
    return plot.getBottom() - norm * plot.getHeight();
}

bool MeowDeEsserFilterScreen::feedAudioAndGr (const float* monoSamples, int count, float liveGr)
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

    const float prevGr = liveGrDb;
    const float tGr    = (rtaIdleFrames >= 12) ? 0.0f : juce::jlimit (0.0f, 24.0f, liveGr);
    liveGrDb += (tGr - liveGrDb) * (tGr > liveGrDb ? 0.55f : 0.24f);
    if (liveGrDb < 0.02f) liveGrDb = 0.0f;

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
        rtaTargetDb.fill (-110.0f);
    }

    bool anyActive = (std::abs (liveGrDb - prevGr) > 0.01f) || (liveGrDb > 0.02f);
    for (int k = 1; k < rtaBins; ++k)
    {
        const float target = rtaTargetDb[(size_t) k];
        const float prev   = rtaSmoothed[(size_t) k];
        float next = (target > prev) ? (prev + (target - prev) * 0.52f)
                                     : juce::jmax (target, prev - 0.45f);
        if (next < -109.5f) next = -110.0f;
        rtaSmoothed[(size_t) k] = next;
        if (next > -108.0f || std::abs (next - prev) > 0.01f)
            anyActive = true;
    }

    rtaMoving = anyActive;
    return anyActive;
}

void MeowDeEsserFilterScreen::mouseMove (const juce::MouseEvent& e)
{
    const auto plot = getPlotArea();
    const float freq = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsFreq)->load();
    const float hx   = freqToX (freq, plot);
    const float hy   = dbToY (-liveGrDb, plot);
    const bool over  = (e.position.getDistanceFrom ({ hx, hy }) <= 22.0f) || (std::abs (e.position.x - hx) <= 14.0f && plot.contains (e.position));

    if (over != hoveringHandle)
    {
        hoveringHandle = over;
        setMouseCursor (over ? juce::MouseCursor::LeftRightResizeCursor : juce::MouseCursor::CrosshairCursor);
        repaint();
    }
}

void MeowDeEsserFilterScreen::mouseExit (const juce::MouseEvent&)
{
    if (hoveringHandle && ! draggingFreq) { hoveringHandle = false; repaint(); }
}

void MeowDeEsserFilterScreen::mouseDown (const juce::MouseEvent& e)
{
    const auto plot = getPlotArea();
    if (! plot.contains (e.position)) return;

    draggingFreq = true;
    lastDragPos  = e.position;
    dragFreqHz   = juce::jlimit (2000.0f, 16000.0f, xToFreq (e.position.x, plot));

    if (auto* p = processor.apvts.getParameter (DeEsserParamIDs::dsFreq))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (dragFreqHz));
    }
    repaint();
}

void MeowDeEsserFilterScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingFreq) return;
    const auto plot = getPlotArea();

    if (e.mods.isShiftDown())
    {
        const float dx = (e.position.x - lastDragPos.x) * 0.25f;
        dragFreqHz = juce::jlimit (2000.0f, 16000.0f, xToFreq (freqToX (dragFreqHz, plot) + dx, plot));
    }
    else
    {
        dragFreqHz = juce::jlimit (2000.0f, 16000.0f, xToFreq (e.position.x, plot));
    }
    lastDragPos = e.position;

    if (auto* p = processor.apvts.getParameter (DeEsserParamIDs::dsFreq))
        p->setValueNotifyingHost (p->convertTo0to1 (dragFreqHz));
    repaint();
}

void MeowDeEsserFilterScreen::mouseUp (const juce::MouseEvent&)
{
    if (! draggingFreq) return;
    if (auto* p = processor.apvts.getParameter (DeEsserParamIDs::dsFreq))
        p->endChangeGesture();
    draggingFreq = false;
    repaint();
}

void MeowDeEsserFilterScreen::mouseDoubleClick (const juce::MouseEvent& e)
{
    if (! getPlotArea().contains (e.position)) return;
    if (auto* p = processor.apvts.getParameter (DeEsserParamIDs::dsFreq))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (6500.0f));
        p->endChangeGesture();
    }
}

void MeowDeEsserFilterScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (! getPlotArea().contains (e.position) || std::abs (wheel.deltaY) < 0.001f) return;
    const int filterType = (int) processor.apvts.getRawParameterValue (DeEsserParamIDs::dsFilterType)->load();
    if (filterType != DeEsserParamIDs::FilterBandPass) return;

    const float curQ = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsWidth)->load();
    const float newQ = juce::jlimit (0.5f, 6.0f, curQ * std::pow (1.14f, wheel.deltaY * 3.0f));
    if (auto* p = processor.apvts.getParameter (DeEsserParamIDs::dsWidth))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (newQ));
        p->endChangeGesture();
    }
    repaint();
}

void MeowDeEsserFilterScreen::paint (juce::Graphics& g)
{
    g.fillAll (MeowTheme::gunpowderMid);
    const auto glass = MeowDraw::drawCrtFrame (g, getLocalBounds());
    const auto plot  = getPlotArea();

    const bool  active     = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsIn)->load() > 0.5f;
    const float freqHz     = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsFreq)->load();
    const float rangeDb    = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsRange)->load();
    const float widthQ     = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsWidth)->load();
    const int   filterType = (int) processor.apvts.getRawParameterValue (DeEsserParamIDs::dsFilterType)->load();
    const bool  splitBand  = processor.apvts.getRawParameterValue (DeEsserParamIDs::dsSplitBand)->load() > 0.5f;
    const double sr        = juce::jmax (44100.0, processor.getCurrentSampleRate());

    const juce::Colour pri       = MeowTheme::primary();
    const juce::Colour priBright = MeowTheme::primaryBright();
    const juce::Colour priDeep   = MeowTheme::primaryDeep();
    const juce::Colour sec       = MeowTheme::secondary();
    const juce::Colour core      = MeowTheme::traceCore();

    // 1) En-tête
    {
        auto header = glass.withHeight (20.0f).reduced (10.0f, 2.0f);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.2f, juce::Font::bold));
        g.setColour (MeowTheme::silkText.withAlpha (0.88f));
        g.drawText ("SIBILANCE FILTER (1k - 20k)", header.toNearestInt(), juce::Justification::centredLeft, false);

        const juce::String fStr = (freqHz >= 10000.0f) ? (juce::String (freqHz / 1000.0f, 1) + " kHz")
                                                       : (juce::String (freqHz / 1000.0f, 2) + " kHz");
        g.setColour (sec);
        g.drawText ((filterType == DeEsserParamIDs::FilterHighPass ? "HIGH-PASS | " : "BAND-PASS | ") + fStr,
                    header.toNearestInt(), juce::Justification::centredRight, false);
    }

    // 2) Grille 1 kHz - 20 kHz & dB (0 à -24 dB)
    {
        juce::Graphics::ScopedSaveState ss (g);
        g.reduceClipRegion (plot.toNearestInt());

        static constexpr float freqs[] { 1500.0f, 2000.0f, 3000.0f, 4000.0f, 6000.0f, 8000.0f, 10000.0f, 12000.0f, 16000.0f };
        static const char*     names[] { "1.5k",  "2k",    "3k",    "4k",    "6k",    "8k",    "10k",    "12k",    "16k"    };
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.2f, juce::Font::plain));
        for (int i = 0; i < 9; ++i)
        {
            const float x = freqToX (freqs[i], plot);
            g.setColour (MeowTheme::screenGrid);
            g.drawVerticalLine (juce::roundToInt (x), plot.getY(), plot.getBottom());
            g.setColour (MeowTheme::silkMuted.withAlpha (0.68f));
            g.drawText (names[i], juce::roundToInt (x) - 16, juce::roundToInt (plot.getBottom()) - 12, 32, 11, juce::Justification::centred);
        }

        static constexpr float dbs[] { 0.0f, -6.0f, -12.0f, -18.0f };
        for (float d : dbs)
        {
            const float y = dbToY (d, plot);
            g.setColour (d == 0.0f ? MeowTheme::screenGridMain : MeowTheme::screenGrid);
            g.drawHorizontalLine (juce::roundToInt (y), plot.getX(), plot.getRight());
            g.setColour (MeowTheme::silkMuted.withAlpha (0.60f));
            g.drawText (juce::String ((int) d), juce::roundToInt (plot.getX()) + 3, juce::roundToInt (y) - 6, 26, 12, juce::Justification::centredLeft);
        }

        // 3) Spectre FFT 4096 pts en arrière-plan (table LUT statique 240 pts, zéro std::pow par frame !)
        {
            static constexpr int numPts = 240;
            struct LutPt { float f, fLo, fHi, tilt; };
            static const auto lut = [] ()
            {
                std::array<LutPt, numPts> a {};
                for (int i = 0; i < numPts; ++i)
                {
                    const float t0 = juce::jmax (0.0f, ((float) i - 0.5f) / (float) (numPts - 1));
                    const float t  = (float) i / (float) (numPts - 1);
                    const float t1 = juce::jmin (1.0f, ((float) i + 0.5f) / (float) (numPts - 1));
                    const float f  = 1000.0f * std::pow (20.0f, t);
                    a[(size_t) i] = { f, 1000.0f * std::pow (20.0f, t0), 1000.0f * std::pow (20.0f, t1),
                                      4.5f * std::log2 (f / 1000.0f) };
                }
                return a;
            }();

            const float binsPerHz = (float) rtaSize / (float) sr;
            juce::Path rtaLine;
            for (int i = 0; i < numPts; ++i)
            {
                const auto& e = lut[(size_t) i];
                const int bLo = juce::jlimit (1, rtaBins - 2, (int) std::floor (e.fLo * binsPerHz));
                const int bHi = juce::jlimit (bLo, rtaBins - 1, (int) std::ceil  (e.fHi * binsPerHz));
                float db = -110.0f;
                for (int b = bLo; b <= bHi; ++b)
                    if (rtaSmoothed[(size_t) b] > db) db = rtaSmoothed[(size_t) b];
                db += e.tilt;

                const float normY = juce::jlimit (0.0f, 1.0f, (db + 88.0f) / 88.0f);
                const float px = plot.getX() + ((float) i / (float) (numPts - 1)) * plot.getWidth();
                const float py = plot.getBottom() - normY * plot.getHeight();
                if (i == 0) rtaLine.startNewSubPath (px, py);
                else        rtaLine.lineTo (px, py);
            }

            juce::Path rtaFill (rtaLine);
            rtaFill.lineTo (plot.getRight(), plot.getBottom());
            rtaFill.lineTo (plot.getX(),     plot.getBottom());
            rtaFill.closeSubPath();
            juce::ColourGradient rtaGrad (MeowTheme::silkText.withAlpha (0.16f), plot.getX(), plot.getY(),
                                          MeowTheme::silkMuted.withAlpha (0.01f), plot.getX(), plot.getBottom(), false);
            g.setGradientFill (rtaGrad);
            g.fillPath (rtaFill);
            g.setColour (MeowTheme::silkText.withAlpha (0.28f));
            g.strokePath (rtaLine, juce::PathStrokeType (1.0f));
        }

        // 4) Courbe de réponse DYNAMIQUE façon Waves DeEsser (montre le RANGE max en pointillés + le dip réel en direct !)
        const float fx = freqToX (freqHz, plot);
        const float zeroY = dbToY (0.0f, plot);

        auto evalResponseDb = [&] (float f, float grAmountDb) -> float
        {
            if (grAmountDb <= 0.01f) return 0.0f;
            if (! splitBand) return -grAmountDb; // Wideband = baisse uniforme

            if (filterType == DeEsserParamIDs::FilterHighPass)
            {
                // Réponse LR4 High-Pass mélangée : transition nette à freqHz
                const float r  = f / juce::jmax (200.0f, freqHz);
                const float r4 = r * r * r * r;
                const float hpWeight = r4 / (1.0f + r4);
                const float gLin = MeowDsp::fastDbToGain (-grAmountDb);
                const float mag  = (1.0f - hpWeight) + hpWeight * gLin;
                return MeowDsp::fastGainToDb (juce::jmax (1.0e-4f, mag), -24.0f);
            }

            // Band-Pass : cloche dynamique centrée sur freqHz avec largeur widthQ
            const float oct = std::log2 (f / juce::jmax (200.0f, freqHz));
            const float bw  = 0.72f / juce::jlimit (0.5f, 6.0f, widthQ);
            const float bell = std::exp (-(oct * oct) / (2.0f * bw * bw));
            return -grAmountDb * bell;
        };

        // Zone de détection ombrée subtile
        if (filterType == DeEsserParamIDs::FilterHighPass)
        {
            g.setColour (pri.withAlpha (0.09f));
            g.fillRect (plot.withLeft (fx));
        }
        else
        {
            const float halfOct = 0.55f / juce::jlimit (0.5f, 6.0f, widthQ);
            const float xLo = freqToX (freqHz / std::pow (2.0f, halfOct), plot);
            const float xHi = freqToX (freqHz * std::pow (2.0f, halfOct), plot);
            g.setColour (pri.withAlpha (0.10f));
            g.fillRect (juce::Rectangle<float> (xLo, plot.getY(), xHi - xLo, plot.getHeight()));
        }

        // Courbe guide RANGE max (en pointillés fins pour visualiser le creux maximum possible)
        {
            juce::Path maxCurve;
            constexpr int pts = 140;
            for (int i = 0; i < pts; ++i)
            {
                const float t = (float) i / (float) (pts - 1);
                const float f = 1000.0f * std::pow (20.0f, t);
                const float x = plot.getX() + t * plot.getWidth();
                const float y = dbToY (evalResponseDb (f, rangeDb), plot);
                if (i == 0) maxCurve.startNewSubPath (x, y);
                else        maxCurve.lineTo (x, y);
            }
            juce::Path dashed;
            const float dashes[] { 4.0f, 4.0f };
            juce::PathStrokeType (1.0f).createDashedStroke (dashed, maxCurve, dashes, 2);
            g.setColour (sec.withAlpha (0.36f));
            g.fillPath (dashed);
        }

        // Courbe DYNAMIQUE VIVANTE qui s'enfonce à chaque "S" !
        {
            const float curGr = active ? liveGrDb : 0.0f;
            juce::Path dynCurve;
            constexpr int pts = 140;
            for (int i = 0; i < pts; ++i)
            {
                const float t = (float) i / (float) (pts - 1);
                const float f = 1000.0f * std::pow (20.0f, t);
                const float x = plot.getX() + t * plot.getWidth();
                const float y = dbToY (evalResponseDb (f, curGr), plot);
                if (i == 0) dynCurve.startNewSubPath (x, y);
                else        dynCurve.lineTo (x, y);
            }

            if (curGr > 0.08f)
            {
                juce::Path fill (dynCurve);
                fill.lineTo (plot.getRight(), zeroY);
                fill.lineTo (plot.getX(),     zeroY);
                fill.closeSubPath();
                juce::ColourGradient grad (pri.withAlpha (0.34f), plot.getX(), zeroY,
                                           priDeep.withAlpha (0.05f), plot.getX(), plot.getBottom(), false);
                g.setGradientFill (grad);
                g.fillPath (fill);
            }

            g.setColour (active ? pri.withAlpha (0.32f) : MeowTheme::silkMuted.withAlpha (0.20f));
            g.strokePath (dynCurve, juce::PathStrokeType (5.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (active ? sec.withAlpha (0.65f) : MeowTheme::silkMuted.withAlpha (0.40f));
            g.strokePath (dynCurve, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            g.setColour (active ? core : MeowTheme::silkMuted.withAlpha (0.65f));
            g.strokePath (dynCurve, juce::PathStrokeType (1.5f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        }

        // Repère vertical + point FREQ glissable à la souris
        const float handleY = dbToY (active ? evalResponseDb (freqHz, liveGrDb) : 0.0f, plot);
        g.setColour (sec.withAlpha (draggingFreq || hoveringHandle ? 0.65f : 0.32f));
        g.drawVerticalLine (juce::roundToInt (fx), plot.getY(), plot.getBottom());

        const float r = draggingFreq ? 8.5f : (hoveringHandle ? 7.8f : 6.8f);
        g.setColour (pri.withAlpha (0.34f));
        g.fillEllipse (fx - r * 1.9f, handleY - r * 1.9f, r * 3.8f, r * 3.8f);
        g.setColour (juce::Colour (0xff070709));
        g.fillEllipse (fx - r, handleY - r, r * 2.0f, r * 2.0f);
        g.setColour ((draggingFreq || hoveringHandle) ? core : sec);
        g.drawEllipse (fx - r, handleY - r, r * 2.0f, r * 2.0f, 1.8f);
    }

    MeowDraw::drawCrtOverlay (g, glass);
}

//==============================================================================
// 3) PRESETS D'USINE PAR DOSSIERS POUR MEOW DE-ESSER
//==============================================================================
std::vector<MeowFactoryPreset> MeowDeEsserMainView::createFactoryPresets()
{
    return {
        // --- INIT ---
        { "Init", "Init Vocal De-Esser", {
            { DeEsserParamIDs::dsThresh, -24.0f },     { DeEsserParamIDs::dsRange, 10.0f },
            { DeEsserParamIDs::dsFreq, 6500.0f },      { DeEsserParamIDs::dsFilterType, 1.0f },
            { DeEsserParamIDs::dsWidth, 1.6f },        { DeEsserParamIDs::dsSplitBand, 1.0f },
            { DeEsserParamIDs::dsLookahead, 1.0f },    { DeEsserParamIDs::dsOutput, 0.0f }
        }},
        { "Init", "Gentle High-Pass Split", {
            { DeEsserParamIDs::dsThresh, -22.0f },     { DeEsserParamIDs::dsRange, 8.0f },
            { DeEsserParamIDs::dsFreq, 5500.0f },      { DeEsserParamIDs::dsFilterType, 0.0f },
            { DeEsserParamIDs::dsSplitBand, 1.0f },    { DeEsserParamIDs::dsLookahead, 1.0f }
        }},

        // --- VOCALS MALE ---
        { "Vocals Male", "Male Lead Natural", {
            { DeEsserParamIDs::dsThresh, -26.0f },     { DeEsserParamIDs::dsRange, 9.0f },
            { DeEsserParamIDs::dsFreq, 5500.0f },      { DeEsserParamIDs::dsFilterType, 1.0f },
            { DeEsserParamIDs::dsWidth, 1.5f },        { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},
        { "Vocals Male", "Male Harsh Sibilance", {
            { DeEsserParamIDs::dsThresh, -30.0f },     { DeEsserParamIDs::dsRange, 14.0f },
            { DeEsserParamIDs::dsFreq, 6000.0f },      { DeEsserParamIDs::dsFilterType, 1.0f },
            { DeEsserParamIDs::dsWidth, 2.0f },        { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},
        { "Vocals Male", "Male Wideband Waves Classic", {
            { DeEsserParamIDs::dsThresh, -24.0f },     { DeEsserParamIDs::dsRange, 10.0f },
            { DeEsserParamIDs::dsFreq, 5500.0f },      { DeEsserParamIDs::dsFilterType, 0.0f },
            { DeEsserParamIDs::dsSplitBand, 0.0f }
        }},

        // --- VOCALS FEMALE ---
        { "Vocals Female", "Female Airy Polish", {
            { DeEsserParamIDs::dsThresh, -25.0f },     { DeEsserParamIDs::dsRange, 8.5f },
            { DeEsserParamIDs::dsFreq, 7500.0f },      { DeEsserParamIDs::dsFilterType, 1.0f },
            { DeEsserParamIDs::dsWidth, 1.8f },        { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},
        { "Vocals Female", "Female Bright Pop Tamer", {
            { DeEsserParamIDs::dsThresh, -29.0f },     { DeEsserParamIDs::dsRange, 13.0f },
            { DeEsserParamIDs::dsFreq, 8200.0f },      { DeEsserParamIDs::dsFilterType, 0.0f },
            { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},

        // --- RAP & SPOKEN ---
        { "Rap & Spoken", "Rap Tight S-Control", {
            { DeEsserParamIDs::dsThresh, -28.0f },     { DeEsserParamIDs::dsRange, 14.0f },
            { DeEsserParamIDs::dsFreq, 6800.0f },      { DeEsserParamIDs::dsFilterType, 1.0f },
            { DeEsserParamIDs::dsWidth, 1.9f },        { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},
        { "Rap & Spoken", "Podcast / Voiceover Smooth", {
            { DeEsserParamIDs::dsThresh, -27.0f },     { DeEsserParamIDs::dsRange, 11.0f },
            { DeEsserParamIDs::dsFreq, 6200.0f },      { DeEsserParamIDs::dsFilterType, 1.0f },
            { DeEsserParamIDs::dsWidth, 1.4f },        { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},

        // --- BACKING VOCALS ---
        { "Backing Vocals", "Doubles & Adlibs Softener", {
            { DeEsserParamIDs::dsThresh, -32.0f },     { DeEsserParamIDs::dsRange, 16.0f },
            { DeEsserParamIDs::dsFreq, 5800.0f },      { DeEsserParamIDs::dsFilterType, 0.0f },
            { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},

        // --- MIX BUS & CYMBALS ---
        { "Mix Bus & Drums", "Master High-End Tamer", {
            { DeEsserParamIDs::dsThresh, -20.0f },     { DeEsserParamIDs::dsRange, 4.5f },
            { DeEsserParamIDs::dsFreq, 7500.0f },      { DeEsserParamIDs::dsFilterType, 0.0f },
            { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},
        { "Mix Bus & Drums", "Hi-Hats & Overheads Smooth", {
            { DeEsserParamIDs::dsThresh, -23.0f },     { DeEsserParamIDs::dsRange, 9.0f },
            { DeEsserParamIDs::dsFreq, 9000.0f },      { DeEsserParamIDs::dsFilterType, 0.0f },
            { DeEsserParamIDs::dsSplitBand, 1.0f }
        }},
        { "Mix Bus & Drums", "Harsh 4 kHz Guitar / Synth", {
            { DeEsserParamIDs::dsThresh, -25.0f },     { DeEsserParamIDs::dsRange, 7.0f },
            { DeEsserParamIDs::dsFreq, 4000.0f },      { DeEsserParamIDs::dsFilterType, 1.0f },
            { DeEsserParamIDs::dsWidth, 2.2f },        { DeEsserParamIDs::dsSplitBand, 1.0f }
        }}
    };
}

//==============================================================================
// 4) INFOBULLES INTERACTIVES FAÇON FABFILTER
//==============================================================================
std::vector<MeowTutorialStep> MeowDeEsserMainView::createTutorialSteps()
{
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    return {
        { u8 ("PRESETS"),           u8 ("Voici des presets pour démarrer, mais utilisez déjà vos oreilles avant !"), [this] { return presetBar.getBounds(); } },
        { u8 ("BYPASS"),            u8 ("Coupe ou réactive le De-Esser (sans clic) pour comparer avant/après."), [this] { return bypassBtn.getBounds(); } },
        { u8 ("SPLIT / WIDE"),      u8 ("SPLIT ne baisse que les aigus sifflants (transparent) ; WIDE baisse tout le signal façon Waves classique."), [this] { return splitBtn.getBounds().getUnion (wideBtn.getBounds()); } },
        { u8 ("AUDITION"),          u8 ("Écoute en solo uniquement la zone sifflante détectée pour trouver la fréquence exacte des « S »."), [this] { return auditionBtn.getBounds(); } },
        { u8 ("LOOKAHEAD (2 ms)"),  u8 ("Anticipe les sifflantes de 2 ms pour attraper le tout début des « S » et « T »."), [this] { return lookaheadBtn.getBounds(); } },
        { u8 ("Barre Threshold"),   u8 ("Glisse la poignée sur la barre Sidechain (Shift = précis) jusqu'à ne déclencher que sur les « S ». Clique en bas pour Reset MAX GR."), [this] { return verticalBar.getBounds(); } },
        { u8 ("Écran Filtre"),      u8 ("Affiche le spectre et la courbe dynamique qui s'enfonce en direct sur chaque « S ». Glisse le point pour FREQ, molette = WIDTH."), [this] { return filterScreen.getBounds(); } },
        { u8 ("HIGH-PASS / BAND"),  u8 ("HIGH-PASS traite tout au-dessus de FREQ ; BAND-PASS cible une cloche précise autour de FREQ."), [this] { return highPassBtn.getBounds().getUnion (bandPassBtn.getBounds()); } },
        { u8 ("FREQ"),              u8 ("Fréquence cible des sifflantes (souvent 5–7 kHz voix homme, 7–9 kHz voix femme)."), [this] { return freqKnob.getBounds().expanded (4, 14); } },
        { u8 ("RANGE"),             u8 ("Limite maximale de réduction en dB pour garder une voix naturelle sans zozotement."), [this] { return rangeKnob.getBounds().expanded (4, 14); } },
        { u8 ("WIDTH (Q)"),         u8 ("Largeur de la bande détectée (actif en mode BAND-PASS, grisé en HIGH-PASS)."), [this] { return widthKnob.getBounds().expanded (4, 14); } },
        { u8 ("OUTPUT"),            u8 ("Volume de sortie final (-12 à +12 dB, double-clic = 0 dB)."), [this] { return outputKnob.getBounds().expanded (4, 14); } },
        { u8 ("Aide Interactive"),  u8 ("Clique sur le chat pour activer ou désactiver les infobulles au survol."), [this] { return catBtn.getBounds(); } }
    };
}

//==============================================================================
// 5) VUE PRINCIPALE MEOW DE-ESSER (ESPRIT WAVES DEESSER)
//==============================================================================
MeowDeEsserMainView::MeowDeEsserMainView (MeowDeEsserAudioProcessor& p)
    : audioProcessor (p),
      presetManager (p.apvts, "MEOW DE-ESSER", createFactoryPresets()),
      presetBrowser (presetManager),
      presetBar (presetManager, presetBrowser),
      verticalBar (p),
      filterScreen (p),
      tutorialOverlay ("MeowDeEsser",
                       juce::String::fromUTF8 ("Bienvenue dans MEOW DE-ESSER"),
                       juce::String::fromUTF8 ("Glisse la poignée sur la barre verticale à gauche pour attraper les « S » et observe le filtre agir à droite.\nDésactive les infobulles avec le petit chat en bas à droite."),
                       createTutorialSteps())
{
    setOpaque (true);
    setLookAndFeel (&meowLaf);

    themeListener = [this]
    {
        meowLaf.refreshThemeColours();
        repaint();
        verticalBar.repaint();
        filterScreen.repaint();
        presetBar.repaint();
        presetBrowser.repaint();
        catBtn.repaint();
        tutorialOverlay.repaint();
    };
    MeowThemeManager::getInstance().addListener (&themeListener);

    // Barre supérieure
    addAndMakeVisible (presetBar);
    bypassBtn.setToggleState (audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsIn)->load() < 0.5f,
                              juce::dontSendNotification);
    bypassBtn.onClick = [this]
    {
        const bool bypassed = bypassBtn.getToggleState();
        if (auto* param = audioProcessor.apvts.getParameter (DeEsserParamIDs::dsIn))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (bypassed ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    };
    addAndMakeVisible (bypassBtn);
    addAndMakeVisible (themeBtn);

    splitBtn.onClick = [this] { setSplitMode (true);  };
    wideBtn .onClick = [this] { setSplitMode (false); };
    addAndMakeVisible (splitBtn);
    addAndMakeVisible (wideBtn);
    addAndMakeVisible (auditionBtn);
    addAndMakeVisible (lookaheadBtn);

    // Tour verticale gauche + Écran filtre droite
    addAndMakeVisible (verticalBar);
    addAndMakeVisible (filterScreen);

    // Sélecteur 3D instantané HIGH-PASS / BAND-PASS
    highPassBtn.onClick = [this] { setFilterType (DeEsserParamIDs::FilterHighPass); };
    bandPassBtn.onClick = [this] { setFilterType (DeEsserParamIDs::FilterBandPass); };
    addAndMakeVisible (highPassBtn);
    addAndMakeVisible (bandPassBtn);

    // 4 gros potards 3D propres
    setupKnob (freqKnob,   0, 6500.0, false, 0, 220);
    setupKnob (rangeKnob,  0,   10.0, false, 0, 175);
    setupKnob (widthKnob,  1,    1.6, false, 2, 175);
    setupKnob (outputKnob, 1,    0.0, true,  3, 185); // Gain Studio cannelé bipolaire

    addChildComponent (presetBrowser);

    tutorialOverlay.onActiveChanged = [this] (bool on) { catBtn.setActive (on); };
    tutorialOverlay.isSuppressed    = [this] { return presetBrowser.isVisible(); };
    catBtn.onClick = [this] { tutorialOverlay.toggleHelp(); };
    addAndMakeVisible (catBtn);
    addChildComponent (tutorialOverlay);

    // Attachments APVTS
    auditionAtt  = std::make_unique<ButtonAtt> (audioProcessor.apvts, DeEsserParamIDs::dsAudition,  auditionBtn);
    lookaheadAtt = std::make_unique<ButtonAtt> (audioProcessor.apvts, DeEsserParamIDs::dsLookahead, lookaheadBtn);
    freqAtt      = std::make_unique<SliderAtt> (audioProcessor.apvts, DeEsserParamIDs::dsFreq,      freqKnob);
    rangeAtt     = std::make_unique<SliderAtt> (audioProcessor.apvts, DeEsserParamIDs::dsRange,     rangeKnob);
    widthAtt     = std::make_unique<SliderAtt> (audioProcessor.apvts, DeEsserParamIDs::dsWidth,     widthKnob);
    outputAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, DeEsserParamIDs::dsOutput,    outputKnob);

    const bool initSplit = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsSplitBand)->load() > 0.5f;
    splitBtn.setToggleState (initSplit,  juce::dontSendNotification);
    wideBtn .setToggleState (! initSplit, juce::dontSendNotification);

    const int initFilter = (int) audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsFilterType)->load();
    highPassBtn.setToggleState (initFilter == DeEsserParamIDs::FilterHighPass, juce::dontSendNotification);
    bandPassBtn.setToggleState (initFilter == DeEsserParamIDs::FilterBandPass, juce::dontSendNotification);
    widthKnob.setEnabled (initFilter == DeEsserParamIDs::FilterBandPass);

    startTimerHz (60);
}

MeowDeEsserMainView::~MeowDeEsserMainView()
{
    stopTimer();
    MeowThemeManager::getInstance().removeListener (&themeListener);
    setLookAndFeel (nullptr);
}

void MeowDeEsserMainView::setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 15);
    s.setDoubleClickReturnValue (true, defaultVal);
    s.setMouseDragSensitivity (dragSensitivity);
    s.getProperties().set (MeowTheme::propAccentRole, accentRole);
    s.getProperties().set (MeowTheme::propBipolar,    bipolar);
    s.getProperties().set (MeowTheme::propKnobStyle,  knobStyle);
    addAndMakeVisible (s);
}

void MeowDeEsserMainView::setSplitMode (bool split)
{
    splitBtn.setToggleState (split,   juce::dontSendNotification);
    wideBtn .setToggleState (! split, juce::dontSendNotification);
    if (auto* p = audioProcessor.apvts.getParameter (DeEsserParamIDs::dsSplitBand))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (split ? 1.0f : 0.0f);
        p->endChangeGesture();
    }
}

void MeowDeEsserMainView::setFilterType (int filterIdx)
{
    highPassBtn.setToggleState (filterIdx == DeEsserParamIDs::FilterHighPass, juce::dontSendNotification);
    bandPassBtn.setToggleState (filterIdx == DeEsserParamIDs::FilterBandPass, juce::dontSendNotification);
    if (auto* p = audioProcessor.apvts.getParameter (DeEsserParamIDs::dsFilterType))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 ((float) filterIdx));
        p->endChangeGesture();
    }
}

void MeowDeEsserMainView::timerCallback()
{
    const bool isBypassed = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsIn)->load() < 0.5f;
    if (bypassBtn.getToggleState() != isBypassed)
        bypassBtn.setToggleState (isBypassed, juce::dontSendNotification);

    const bool splitOn = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsSplitBand)->load() > 0.5f;
    if (splitBtn.getToggleState() != splitOn)
    {
        splitBtn.setToggleState (splitOn,   juce::dontSendNotification);
        wideBtn .setToggleState (! splitOn, juce::dontSendNotification);
    }

    const int filterIdx = (int) audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsFilterType)->load();
    const bool isBp = (filterIdx == DeEsserParamIDs::FilterBandPass);
    if (bandPassBtn.getToggleState() != isBp)
    {
        highPassBtn.setToggleState (! isBp, juce::dontSendNotification);
        bandPassBtn.setToggleState (isBp,   juce::dontSendNotification);
    }
    if (widthKnob.isEnabled() != isBp)
    {
        widthKnob.setEnabled (isBp);
        repaint (controlsPanelArea);
    }

    const float freqHz = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsFreq)->load();
    const bool  audOn  = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsAudition)->load() > 0.5f;
    const bool  laOn   = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsLookahead)->load() > 0.5f;

    const int footerHash = (splitOn ? 1 : 0) + (isBp ? 2 : 0) + (audOn ? 4 : 0) + (laOn ? 8 : 0)
                         + juce::roundToInt (freqHz * 0.1f) * 16;
    if (footerHash != lastFooterHash)
    {
        lastFooterHash = footerHash;
        repaint (footerArea);
    }

    const float scDb  = audioProcessor.getSmoothedSidechainDb();
    const float grDb  = audioProcessor.getSmoothedGrDb();
    const auto  blk   = audioProcessor.getAudioBlockCounter();
    const float outL  = audioProcessor.consumeOutputPeak (0);
    const float outR  = audioProcessor.consumeOutputPeak (1);

    const bool barWasIdle = verticalBar.isIdle();
    verticalBar.pushFrame (scDb, grDb, outL, outR, blk);

    const int n = audioProcessor.pullMonitorSamples (pullBuf.data(), (int) pullBuf.size());
    const bool filterActive = filterScreen.feedAudioAndGr (n > 0 ? pullBuf.data() : nullptr, n, grDb);

    const float paramHash = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsThresh)->load()
                          + audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsRange)->load() * 2.1f
                          + audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsWidth)->load() * 13.0f
                          + (float) footerHash * 0.37f
                          + (isBypassed ? 10000.0f : 0.0f);
    const bool paramsChanged = (paramHash != lastUiParamHash);
    lastUiParamHash = paramHash;

    if (paramsChanged || ! barWasIdle || ! verticalBar.isIdle())
        verticalBar.repaint();
    if (paramsChanged || filterActive || n > 0)
        filterScreen.repaint();
}

//==============================================================================
void MeowDeEsserMainView::resized()
{
    presetBrowser.setBounds (getLocalBounds());
    tutorialOverlay.setBounds (getLocalBounds());

    auto area = getLocalBounds();
    footerArea = area.removeFromBottom (38);
    catBtn.setBounds (footerArea.getRight() - 56, footerArea.getY() + 3, 36, footerArea.getHeight() - 6);

    auto body = area.reduced (16, 10);

    // 1) Barre supérieure épurée
    auto topBar = body.removeFromTop (36);
    presetBar.setBounds (topBar.removeFromLeft (262).reduced (0, 2));
    topBar.removeFromLeft (6);
    bypassBtn.setBounds (topBar.removeFromLeft (78).reduced (0, 2));
    topBar.removeFromLeft (6);
    themeBtn .setBounds (topBar.removeFromLeft (44).withSizeKeepingCentre (44, 24));

    lookaheadBtn.setBounds (topBar.removeFromRight (104).reduced (0, 2));
    topBar.removeFromRight (6);
    auditionBtn .setBounds (topBar.removeFromRight (96).reduced (0, 2));
    topBar.removeFromRight (6);
    wideBtn     .setBounds (topBar.removeFromRight (70).reduced (0, 2));
    topBar.removeFromRight (4);
    splitBtn    .setBounds (topBar.removeFromRight (72).reduced (0, 2));

    body.removeFromTop (10);

    // 2) Gauche : Tour verticale Waves DeEsser (252 px) | Droite : Filtre + 4 potards (524 px)
    verticalBar.setBounds (body.removeFromLeft (252));
    body.removeFromLeft (12);

    auto rightCol = body;
    filterScreen.setBounds (rightCol.removeFromTop (224));
    rightCol.removeFromTop (10);
    controlsPanelArea = rightCol;

    auto cIn = controlsPanelArea.withTrimmedTop (26).reduced (14, 8);
    auto filterRow = cIn.removeFromTop (26);
    const int btnW = 108;
    const int totalBtnW = btnW * 2 + 10;
    auto btnGroup = filterRow.withSizeKeepingCentre (totalBtnW, 24);
    highPassBtn.setBounds (btnGroup.removeFromLeft (btnW));
    btnGroup.removeFromLeft (10);
    bandPassBtn.setBounds (btnGroup);

    cIn.removeFromTop (10);
    const int w4 = cIn.getWidth() / 4;
    freqKnob  .setBounds (cIn.removeFromLeft (w4).withSizeKeepingCentre (96, 100));
    rangeKnob .setBounds (cIn.removeFromLeft (w4).withSizeKeepingCentre (96, 100));
    widthKnob .setBounds (cIn.removeFromLeft (w4).withSizeKeepingCentre (90, 94));
    outputKnob.setBounds (cIn.withSizeKeepingCentre (96, 100));

    if (! tutorialChecked && getWidth() > 0 && getHeight() > 0)
    {
        tutorialChecked = true;
        tutorialOverlay.startIfFirstLaunch();
    }
}

//==============================================================================
void MeowDeEsserMainView::paint (juce::Graphics& g)
{
    MeowDraw::drawGunpowderChassisFast (g, getWidth(), getHeight());

    MeowDraw::drawScrew (g, 10.0f, 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, 10.0f);
    MeowDraw::drawScrew (g, 10.0f, (float) getHeight() - 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, (float) getHeight() - 10.0f);

    MeowDraw::drawRecessedPanel (g, controlsPanelArea);
    MeowDraw::drawSectionHeader (g, controlsPanelArea.withHeight (22).reduced (8, 3), "FILTER & CONTROLS");

    MeowDraw::drawKnobLabel (g, freqKnob,   "FREQ",   true);
    MeowDraw::drawKnobLabel (g, rangeKnob,  "RANGE",  true);
    MeowDraw::drawKnobLabel (g, widthKnob,  "WIDTH",  true);
    MeowDraw::drawKnobLabel (g, outputKnob, "OUTPUT", true);

    const bool  splitOn    = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsSplitBand)->load() > 0.5f;
    const int   filterType = (int) audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsFilterType)->load();
    const float freqHz     = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsFreq)->load();
    const bool  audOn      = audioProcessor.apvts.getRawParameterValue (DeEsserParamIDs::dsAudition)->load() > 0.5f;

    const juce::String fStr = (freqHz >= 10000.0f) ? (juce::String (freqHz / 1000.0f, 1) + " kHz")
                                                   : (juce::String (freqHz / 1000.0f, 2) + " kHz");
    juce::String status = juce::String (splitOn ? "SPLIT-BAND" : "WIDEBAND")
                        + " | " + (filterType == DeEsserParamIDs::FilterHighPass ? "HIGH-PASS" : "BAND-PASS")
                        + " | " + fStr;
    if (audOn) status = "AUDITION | " + status;

    MeowDraw::drawCenteredFooter (g, footerArea, status, "MEOW DE-ESSER", false);
}
