/*
  ==============================================================================

    PluginEditor.cpp  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW GATE (Barre verticale kHs Gate)

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// 1) GRANDE BARRE VERTICALE INTERACTIVE FAÇON kHs GATE
//==============================================================================
MeowGateVerticalMeter::MeowGateVerticalMeter (MeowGateAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void MeowGateVerticalMeter::pushFrame (float smoothInDb, float smoothGrDb, float openAmt,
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
    const float tIn    = stopped ? -80.0f : juce::jlimit (-80.0f, 0.0f, smoothInDb);
    const float tGr    = stopped ?   0.0f : juce::jlimit (  0.0f, 80.0f, smoothGrDb);
    const float tOpen  = stopped ?   0.0f : juce::jlimit (  0.0f, 1.0f, openAmt);

    // Balistique très fluide à 60 FPS (attaque vive + descente régulière façon kHs Gate)
    liveInDb += (tIn   - liveInDb) * (tIn  > liveInDb ? 0.50f : 0.18f);
    liveGrDb += (tGr   - liveGrDb) * (tGr  > liveGrDb ? 0.48f : 0.20f);
    liveOpen += (tOpen - liveOpen) * 0.38f;
    if (liveInDb < -79.6f) liveInDb = -80.0f;
    if (liveGrDb < 0.03f)  liveGrDb = 0.0f;

    // Maintien du pic fin en haut de la barre verticale
    if (liveInDb >= peakHoldDb)
    {
        peakHoldDb     = liveInDb;
        peakHoldFrames = 26;
    }
    else if (peakHoldFrames > 0)
    {
        --peakHoldFrames;
    }
    else
    {
        peakHoldDb = juce::jmax (liveInDb, peakHoldDb - 0.85f);
        if (peakHoldDb < -79.6f) peakHoldDb = -80.0f;
    }

    // Mètre stéréo de sortie intégré
    const float dbL = (outPeakL > 1.0e-4f) ? juce::jlimit (-80.0f, 0.0f, MeowDsp::fastGainToDb (outPeakL, -80.0f)) : -80.0f;
    const float dbR = (outPeakR > 1.0e-4f) ? juce::jlimit (-80.0f, 0.0f, MeowDsp::fastGainToDb (outPeakR, -80.0f)) : -80.0f;

    outSmoothL = (dbL > outSmoothL) ? dbL : juce::jmax (-80.0f, outSmoothL - 1.5f);
    outSmoothR = (dbR > outSmoothR) ? dbR : juce::jmax (-80.0f, outSmoothR - 1.5f);

    if (dbL >= outHoldL) { outHoldL = dbL; outHoldFramesL = 24; }
    else if (outHoldFramesL > 0) --outHoldFramesL;
    else outHoldL = juce::jmax (outSmoothL, outHoldL - 0.8f);

    if (dbR >= outHoldR) { outHoldR = dbR; outHoldFramesR = 24; }
    else if (outHoldFramesR > 0) --outHoldFramesR;
    else outHoldR = juce::jmax (outSmoothR, outHoldR - 0.8f);
}

juce::Rectangle<float> MeowGateVerticalMeter::getGlassArea() const
{
    return getLocalBounds().toFloat().reduced (7.5f);
}

juce::Rectangle<float> MeowGateVerticalMeter::getBottomBar() const
{
    return getGlassArea().removeFromBottom (26.0f).reduced (8.0f, 3.0f);
}

juce::Rectangle<float> MeowGateVerticalMeter::getScaleArea() const
{
    auto body = getGlassArea().withTrimmedTop (36.0f).withTrimmedBottom (30.0f).reduced (8.0f, 2.0f);
    return body.withWidth (30.0f);
}

juce::Rectangle<float> MeowGateVerticalMeter::getMainBarArea() const
{
    auto body = getGlassArea().withTrimmedTop (36.0f).withTrimmedBottom (30.0f).reduced (8.0f, 2.0f);
    return juce::Rectangle<float> (body.getX() + 34.0f, body.getY(), 110.0f, body.getHeight());
}

juce::Rectangle<float> MeowGateVerticalMeter::getGrBarArea() const
{
    auto mainR = getMainBarArea();
    return juce::Rectangle<float> (mainR.getRight() + 12.0f, mainR.getY(), 24.0f, mainR.getHeight());
}

juce::Rectangle<float> MeowGateVerticalMeter::getOutBarArea() const
{
    auto grR = getGrBarArea();
    return juce::Rectangle<float> (grR.getRight() + 8.0f, grR.getY(), 24.0f, grR.getHeight());
}

// Mapping vertical fluide -80 dB (bas) -> 0 dB (haut) avec un peu plus de finesse dans le haut (-36..0 dB)
float MeowGateVerticalMeter::dbToY (float db, const juce::Rectangle<float>& bar) noexcept
{
    const float clamped = juce::jlimit (-80.0f, 0.0f, db);
    // Courbe douce inspirée de kHs Gate : donne une lecture super confortable entre -48 dB et 0 dB
    const float linNorm = (clamped + 80.0f) / 80.0f;
    const float shaped  = std::pow (linNorm, 1.35f);
    return bar.getBottom() - shaped * bar.getHeight();
}

float MeowGateVerticalMeter::yToDb (float y, const juce::Rectangle<float>& bar) noexcept
{
    const float shaped  = juce::jlimit (0.0f, 1.0f, (bar.getBottom() - y) / juce::jmax (1.0f, bar.getHeight()));
    const float linNorm = std::pow (shaped, 1.0f / 1.35f);
    return linNorm * 80.0f - 80.0f;
}

void MeowGateVerticalMeter::mouseMove (const juce::MouseEvent& e)
{
    const auto bar = getMainBarArea();
    const bool over = bar.expanded (10.0f, 4.0f).contains (e.position);

    const float threshDb = processor.apvts.getRawParameterValue (GateParamIDs::gateThresh)->load();
    const float tolDb    = processor.apvts.getRawParameterValue (GateParamIDs::gateTolerance)->load();
    const float thY      = dbToY (threshDb, bar);
    const float closeY   = dbToY (threshDb - tolDb, bar);

    // Détecte si la souris survole directement la ligne de fermeture (Tolerance)
    const bool overTol = over && (tolDb >= 0.4f)
                      && (std::abs (e.position.y - closeY) <= 7.0f)
                      && (std::abs (e.position.y - closeY) < std::abs (e.position.y - thY));

    if (over != hoveringBar || overTol != hoveringTolerance)
    {
        hoveringBar       = over;
        hoveringTolerance = overTol;
        setMouseCursor (over ? juce::MouseCursor::UpDownResizeCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }
}

void MeowGateVerticalMeter::mouseExit (const juce::MouseEvent&)
{
    if ((hoveringBar || hoveringTolerance) && ! draggingThresh && ! draggingTolerance)
    {
        hoveringBar       = false;
        hoveringTolerance = false;
        repaint();
    }
}

void MeowGateVerticalMeter::mouseDown (const juce::MouseEvent& e)
{
    const auto bar = getMainBarArea();
    if (! bar.expanded (10.0f, 6.0f).contains (e.position))
        return;

    lastDragPos     = e.position;
    dragThreshDb    = processor.apvts.getRawParameterValue (GateParamIDs::gateThresh)->load();
    dragToleranceDb = processor.apvts.getRawParameterValue (GateParamIDs::gateTolerance)->load();

    const float thY    = dbToY (dragThreshDb, bar);
    const float closeY = dbToY (dragThreshDb - dragToleranceDb, bar);

    // Si on attrape la ligne du bas (Tolerance) -> glisse directement la marge TOLERANCE !
    if (dragToleranceDb >= 0.4f
        && std::abs (e.position.y - closeY) <= 8.0f
        && std::abs (e.position.y - closeY) < std::abs (e.position.y - thY))
    {
        draggingTolerance = true;
        dragOffsetY       = closeY - e.position.y;
        if (auto* p = processor.apvts.getParameter (GateParamIDs::gateTolerance))
            p->beginChangeGesture();
        repaint();
        return;
    }

    draggingThresh = true;

    if (std::abs (e.position.y - thY) > 12.0f)
    {
        dragThreshDb = juce::jlimit (-80.0f, 0.0f, yToDb (e.position.y, bar));
        dragOffsetY  = 0.0f;
    }
    else
    {
        dragOffsetY = thY - e.position.y;
    }

    if (auto* p = processor.apvts.getParameter (GateParamIDs::gateThresh))
    {
        p->beginChangeGesture();
        p->setValueNotifyingHost (p->convertTo0to1 (dragThreshDb));
    }
    repaint();
}

void MeowGateVerticalMeter::mouseDrag (const juce::MouseEvent& e)
{
    const auto bar = getMainBarArea();

    if (draggingTolerance)
    {
        const float fine = e.mods.isShiftDown() ? 0.25f : 1.0f;
        const float targetCloseY = e.mods.isShiftDown()
            ? (dbToY (dragThreshDb - dragToleranceDb, bar) + (e.position.y - lastDragPos.y) * fine)
            : (e.position.y + dragOffsetY);
        lastDragPos = e.position;

        const float closeDb = yToDb (targetCloseY, bar);
        dragToleranceDb = juce::jlimit (0.0f, 12.0f, dragThreshDb - closeDb);
        if (auto* p = processor.apvts.getParameter (GateParamIDs::gateTolerance))
            p->setValueNotifyingHost (p->convertTo0to1 (dragToleranceDb));
        repaint();
        return;
    }

    if (! draggingThresh) return;

    if (e.mods.isShiftDown())
    {
        const float dy = (e.position.y - lastDragPos.y) * 0.25f;
        const float newY = dbToY (dragThreshDb, bar) + dy;
        dragThreshDb = juce::jlimit (-80.0f, 0.0f, yToDb (newY, bar));
    }
    else
    {
        dragThreshDb = juce::jlimit (-80.0f, 0.0f, yToDb (e.position.y + dragOffsetY, bar));
    }
    lastDragPos = e.position;

    if (auto* p = processor.apvts.getParameter (GateParamIDs::gateThresh))
        p->setValueNotifyingHost (p->convertTo0to1 (dragThreshDb));
    repaint();
}

void MeowGateVerticalMeter::mouseUp (const juce::MouseEvent&)
{
    if (draggingTolerance)
    {
        if (auto* p = processor.apvts.getParameter (GateParamIDs::gateTolerance))
            p->endChangeGesture();
        draggingTolerance = false;
        repaint();
        return;
    }

    if (! draggingThresh) return;
    if (auto* p = processor.apvts.getParameter (GateParamIDs::gateThresh))
        p->endChangeGesture();
    draggingThresh = false;
    repaint();
}

void MeowGateVerticalMeter::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    // Molette sur la barre verticale -> ajuste directement TOLERANCE (hystérésis) !
    if (getMainBarArea().expanded (8.0f, 4.0f).contains (e.position) && std::abs (wheel.deltaY) > 0.001f)
    {
        const float curTol = processor.apvts.getRawParameterValue (GateParamIDs::gateTolerance)->load();
        const float newTol = juce::jlimit (0.0f, 12.0f, curTol + (wheel.deltaY > 0.0f ? 0.5f : -0.5f));
        if (auto* p = processor.apvts.getParameter (GateParamIDs::gateTolerance))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 (newTol));
            p->endChangeGesture();
        }
        repaint();
    }
}

void MeowGateVerticalMeter::paint (juce::Graphics& g)
{
    g.fillAll (MeowTheme::gunpowderMid);
    const auto glass   = MeowDraw::drawCrtFrame (g, getLocalBounds());
    const auto scaleR  = getScaleArea();
    const auto mainR   = getMainBarArea();
    const auto grR     = getGrBarArea();
    const auto outR    = getOutBarArea();
    const auto botR    = getBottomBar();

    const bool  active   = processor.apvts.getRawParameterValue (GateParamIDs::gateIn)->load() > 0.5f;
    const float threshDb = processor.apvts.getRawParameterValue (GateParamIDs::gateThresh)->load();
    const float tolDb    = processor.apvts.getRawParameterValue (GateParamIDs::gateTolerance)->load();
    const bool  flipOn   = processor.apvts.getRawParameterValue (GateParamIDs::gateFlip)->load() > 0.5f;
    const int   stateIdx = processor.getLiveStateIndex();

    const juce::Colour pri       = MeowTheme::primary();
    const juce::Colour priBright = MeowTheme::primaryBright();
    const juce::Colour priDeep   = MeowTheme::primaryDeep();
    const juce::Colour sec       = MeowTheme::secondary();
    const juce::Colour core      = MeowTheme::traceCore();

    const bool isGateOpen = ! active || (stateIdx == GateParamIDs::StateOpen) || (stateIdx == GateParamIDs::StateHold);

    // 1) En-tête : Voyant LED d'état OPEN / HOLD / CLOSED + mode NORM/FLIP
    {
        auto header = glass.withHeight (20.0f).reduced (10.0f, 2.0f);
        const juce::String stTxt = ! active ? "BYPASSED"
                                 : (stateIdx == GateParamIDs::StateOpen ? "OPEN"
                                 : (stateIdx == GateParamIDs::StateHold ? "HOLD" : "CLOSED"));

        const bool ledLit = active && isGateOpen;
        MeowDraw::drawLed3D (g, header.getX() + 5.0f, header.getCentreY(), 3.2f, ledLit,
                             stateIdx == GateParamIDs::StateHold ? sec : pri);

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::bold));
        g.setColour (! active ? sec : (stateIdx == GateParamIDs::StateOpen ? priBright
                                     : (stateIdx == GateParamIDs::StateHold ? sec : MeowTheme::silkMuted)));
        g.drawText (stTxt, header.withTrimmedLeft (14.0f).toNearestInt(), juce::Justification::centredLeft, false);

        g.setColour (flipOn ? sec : MeowTheme::silkMuted);
        g.drawText (flipOn ? "FLIP" : "GATE", header.toNearestInt(), juce::Justification::centredRight, false);
    }

    // Petits titres des 3 colonnes verticales
    {
        g.setFont (juce::FontOptions (8.0f, juce::Font::bold));
        g.setColour (MeowTheme::silkMuted);
        g.drawText ("LEVEL", juce::roundToInt (mainR.getX()), juce::roundToInt (mainR.getY()) - 14, juce::roundToInt (mainR.getWidth()), 12, juce::Justification::centred);
        g.drawText ("GR",    juce::roundToInt (grR.getX()) - 4,  juce::roundToInt (grR.getY()) - 14,  juce::roundToInt (grR.getWidth()) + 8,  12, juce::Justification::centred);
        g.drawText ("OUT",   juce::roundToInt (outR.getX()) - 4, juce::roundToInt (outR.getY()) - 14, juce::roundToInt (outR.getWidth()) + 8, 12, juce::Justification::centred);
    }

    // 2) Échelle verticale dB (0 à -80 dB) + graduations
    {
        static constexpr float ticks[] { 0.0f, -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f, -80.0f };
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.2f, juce::Font::plain));

        for (float d : ticks)
        {
            const float y = dbToY (d, mainR);
            g.setColour (MeowTheme::silkMuted.withAlpha (0.72f));
            g.drawText (juce::String ((int) d),
                        juce::roundToInt (scaleR.getX()), juce::roundToInt (y) - 6,
                        juce::roundToInt (scaleR.getWidth()) - 2, 12,
                        juce::Justification::centredRight);
        }
    }

    // 3) GRANDE BARRE VERTICALE PRINCIPALE FAÇON kHs GATE
    {
        // Fond encastré sombre
        g.setColour (juce::Colour (0xff07080c));
        g.fillRoundedRectangle (mainR, 5.0f);

        {
            juce::Graphics::ScopedSaveState ss (g);
            juce::Path clipP;
            clipP.addRoundedRectangle (mainR.reduced (1.0f), 4.0f);
            g.reduceClipRegion (clipP);

            // Grille horizontale dB subtile à l'intérieur de la barre
            static constexpr float gridTicks[] { -6.0f, -12.0f, -18.0f, -24.0f, -36.0f, -48.0f, -60.0f };
            for (float d : gridTicks)
            {
                const float y = dbToY (d, mainR);
                g.setColour (MeowTheme::screenGrid.withAlpha (0.85f));
                g.drawHorizontalLine (juce::roundToInt (y), mainR.getX() + 2.0f, mainR.getRight() - 2.0f);
            }

            // Colonne de niveau audio verticale temps réel !
            // S'illumine vivement dans la couleur du thème quand le gate est OUVERT,
            // et s'assombrit en gris-ardoise quand le gate est FERMÉ !
            if (liveInDb > -79.5f)
            {
                const float levY = dbToY (liveInDb, mainR);
                auto barRect = juce::Rectangle<float> (mainR.getX() + 4.0f, levY,
                                                       mainR.getWidth() - 8.0f, mainR.getBottom() - levY);

                const float openMix = active ? juce::jlimit (0.0f, 1.0f, liveOpen) : 1.0f;
                const juce::Colour topCol = juce::Colour (0xff565b69).interpolatedWith (priBright, openMix);
                const juce::Colour midCol = juce::Colour (0xff3a3e48).interpolatedWith (pri,       openMix);
                const juce::Colour botCol = juce::Colour (0xff1c1f26).interpolatedWith (priDeep,   openMix);

                juce::ColourGradient fillGrad (topCol, barRect.getX(), mainR.getY(),
                                               botCol, barRect.getX(), mainR.getBottom(), false);
                fillGrad.addColour (0.45, midCol);
                g.setGradientFill (fillGrad);
                g.fillRoundedRectangle (barRect, 2.5f);

                // Halo lumineux sur la crête supérieure du niveau quand le gate est ouvert
                if (openMix > 0.15f)
                {
                    g.setColour (core.withAlpha (0.75f * openMix));
                    g.fillRect (barRect.getX(), levY, barRect.getWidth(), 2.0f);
                }

                // Légère texture horizontale façon segments haute résolution
                g.setColour (juce::Colours::black.withAlpha (0.16f));
                for (float sy = mainR.getBottom() - 4.0f; sy > levY; sy -= 4.0f)
                    g.drawHorizontalLine (juce::roundToInt (sy), barRect.getX(), barRect.getRight());
            }

            // Petit trait fin Peak Hold flottant au-dessus du niveau
            if (peakHoldDb > -78.5f)
            {
                const float pkY = dbToY (peakHoldDb, mainR);
                g.setColour (isGateOpen ? core.withAlpha (0.78f) : MeowTheme::silkMuted.withAlpha (0.65f));
                g.fillRect (mainR.getX() + 5.0f, pkY - 1.0f, mainR.getWidth() - 10.0f, 1.8f);
            }

            // Zone TOLERANCE (hystérésis) dessinée AU-DESSUS du niveau pour rester 100 % visible !
            const float thY    = dbToY (threshDb, mainR);
            const float closeY = dbToY (threshDb - tolDb, mainR);
            if (tolDb > 0.1f && closeY > thY + 0.5f)
            {
                const juce::Rectangle<float> tolZone (mainR.getX(), thY, mainR.getWidth(), closeY - thY);
                g.setColour (sec.withAlpha (draggingTolerance || hoveringTolerance ? 0.30f : 0.22f));
                g.fillRect (tolZone);

                // Fines hachures diagonales subtiles dans la zone Tolerance (hyper lisible !)
                g.setColour (core.withAlpha (0.12f));
                for (float hx = tolZone.getX() - tolZone.getHeight(); hx < tolZone.getRight(); hx += 8.0f)
                    g.drawLine (hx, tolZone.getBottom(), hx + tolZone.getHeight(), tolZone.getY(), 1.0f);

                // Ligne de fermeture TOLERANCE très nette (ombre noire + trait lumineux pointillé/plein)
                g.setColour (juce::Colours::black.withAlpha (0.78f));
                g.fillRect (mainR.getX(), closeY - 2.0f, mainR.getWidth(), 4.2f);

                juce::Path cLine, cDash;
                cLine.startNewSubPath (mainR.getX() + 1.0f, closeY);
                cLine.lineTo (mainR.getRight() - 1.0f, closeY);
                const float tolDashes[] { 5.0f, 3.0f };
                juce::PathStrokeType (draggingTolerance || hoveringTolerance ? 2.2f : 1.8f)
                    .createDashedStroke (cDash, cLine, tolDashes, 2);
                g.setColour ((draggingTolerance || hoveringTolerance) ? core : sec.interpolatedWith (core, 0.38f));
                g.fillPath (cDash);

                // Petit texte "TOL" discret si la bande est assez haute
                if (tolZone.getHeight() >= 15.0f)
                {
                    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 7.6f, juce::Font::bold));
                    g.setColour (juce::Colours::black.withAlpha (0.65f));
                    g.drawText ("TOL -" + juce::String (tolDb, 1),
                                tolZone.reduced (4.0f, 0.0f).translated (0.0f, 1.0f).toNearestInt(),
                                juce::Justification::centredLeft, false);
                    g.setColour (core.withAlpha (0.90f));
                    g.drawText ("TOL -" + juce::String (tolDb, 1),
                                tolZone.reduced (4.0f, 0.0f).toNearestInt(),
                                juce::Justification::centredLeft, false);
                }
            }

            // Ligne THRESHOLD brillante traversant toute la barre verticale (toujours au 1er plan)
            const float lineW = (draggingThresh || (hoveringBar && ! hoveringTolerance)) ? 2.5f : 2.0f;
            g.setColour (juce::Colours::black.withAlpha (0.72f));
            g.fillRect (mainR.getX(), thY - 2.6f, mainR.getWidth(), 5.2f);
            g.setColour (sec.withAlpha (draggingThresh ? 0.50f : 0.28f));
            g.fillRect (mainR.getX(), thY - 4.0f, mainR.getWidth(), 8.0f);
            g.setColour (draggingThresh ? core : sec);
            g.fillRect (mainR.getX(), thY - lineW * 0.5f, mainR.getWidth(), lineW);
        }

        // Cadre de la barre principale
        g.setColour ((hoveringBar || draggingThresh || draggingTolerance) ? sec.withAlpha (0.75f) : MeowTheme::hairlineBright);
        g.drawRoundedRectangle (mainR.reduced (0.5f), 5.0f, 1.0f);

        // Poignée triangulaire tactile sur le côté droit de la ligne THRESHOLD (signature kHs Gate !)
        {
            const float thY = dbToY (threshDb, mainR);
            juce::Path handle;
            handle.addTriangle (mainR.getRight() - 1.0f, thY,
                                mainR.getRight() + 7.5f, thY - 5.5f,
                                mainR.getRight() + 7.5f, thY + 5.5f);
            g.setColour (draggingThresh ? core : sec);
            g.fillPath (handle);
            g.setColour (juce::Colours::black.withAlpha (0.55f));
            g.strokePath (handle, juce::PathStrokeType (0.9f));

            // Petit repère symétrique à gauche
            juce::Path leftTri;
            leftTri.addTriangle (mainR.getX() + 1.0f, thY,
                                 mainR.getX() - 4.5f, thY - 4.0f,
                                 mainR.getX() - 4.5f, thY + 4.0f);
            g.setColour (draggingThresh ? core : sec.withAlpha (0.85f));
            g.fillPath (leftTri);

            // Petit repère triangulaire pour la ligne de fermeture TOLERANCE !
            const float closeY = dbToY (threshDb - tolDb, mainR);
            if (tolDb > 0.1f && closeY > thY + 3.0f)
            {
                juce::Path tolTri;
                tolTri.addTriangle (mainR.getRight() - 1.0f, closeY,
                                    mainR.getRight() + 5.5f, closeY - 4.0f,
                                    mainR.getRight() + 5.5f, closeY + 4.0f);
                g.setColour ((draggingTolerance || hoveringTolerance) ? core : sec.interpolatedWith (core, 0.35f));
                g.fillPath (tolTri);
                g.setColour (juce::Colours::black.withAlpha (0.60f));
                g.strokePath (tolTri, juce::PathStrokeType (0.8f));
            }
        }
    }

    // 4) BARRE VERTICALE GR (atténuation qui descend depuis le haut)
    {
        g.setColour (juce::Colour (0xff07080c));
        g.fillRoundedRectangle (grR, 3.5f);
        g.setColour (MeowTheme::hairline);
        g.drawRoundedRectangle (grR.reduced (0.5f), 3.5f, 0.85f);

        auto inner = grR.reduced (3.0f);
        constexpr int numSegs = 34;
        const float segH = (inner.getHeight() - (float) (numSegs - 1) * 1.3f) / (float) numSegs;
        const float normGr = active ? juce::jlimit (0.0f, 1.0f, liveGrDb / 48.0f) : 0.0f;
        const int litCount = juce::roundToInt (normGr * (float) numSegs);

        for (int i = 0; i < numSegs; ++i)
        {
            const float y = inner.getY() + (float) i * (segH + 1.3f);
            const bool lit = (i < litCount);
            const float r = (float) i / (float) (numSegs - 1);
            const juce::Colour col = (r > 0.60f) ? pri : (r > 0.25f ? sec : core);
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
            const float norm = juce::jlimit (0.0f, 1.0f, std::pow ((vals[(size_t) ch] + 80.0f) / 80.0f, 1.35f));
            const float hNorm = juce::jlimit (0.0f, 1.0f, std::pow ((holds[(size_t) ch] + 80.0f) / 80.0f, 1.35f));
            const int litSegs = juce::roundToInt (norm  * (float) numSegs);
            const int holdSeg = juce::jlimit (0, numSegs - 1, juce::roundToInt (hNorm * (float) (numSegs - 1)));

            for (int i = 0; i < numSegs; ++i)
            {
                const float y = inner.getBottom() - (float) (i + 1) * segH - (float) i * 1.3f;
                const bool lit = (i < litSegs) || (i == holdSeg && holds[(size_t) ch] > -78.0f);
                const float ratio = (float) i / (float) (numSegs - 1);
                const juce::Colour col = (ratio > 0.88f) ? pri : (ratio > 0.74f ? sec : MeowTheme::silkBright);
                g.setColour (lit ? col : juce::Colour (0xff15161b));
                g.fillRoundedRectangle (cx, y, colW, segH, 0.8f);
            }
        }
    }

    // 6) Lecture numérique compacte en bas de la tour verticale
    {
        g.setColour (MeowTheme::hudCellDark);
        g.fillRoundedRectangle (botR, 3.0f);
        g.setColour (MeowTheme::hairline);
        g.drawRoundedRectangle (botR, 3.0f, 0.8f);

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.0f, juce::Font::bold));
        g.setColour (sec);
        g.drawText ("TH " + juce::String (threshDb, 1) + " dB",
                    botR.reduced (7.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, false);

        const juce::String grTxt = liveGrDb > 0.05f ? ("-" + juce::String (liveGrDb, 1) + " dB") : "0.0 dB";
        g.setColour (liveGrDb > 0.5f ? priBright : MeowTheme::silkBright);
        g.drawText ("GR " + grTxt,
                    botR.reduced (7.0f, 0.0f).toNearestInt(), juce::Justification::centredRight, false);
    }

    MeowDraw::drawCrtOverlay (g, glass);
}

//==============================================================================
// 2) PRESETS D'USINE SIMPLES & EFFICACES PAR DOSSIERS
//==============================================================================
std::vector<MeowFactoryPreset> MeowGateMainView::createFactoryPresets()
{
    return {
        // --- INIT ---
        { "Init", "Init Clean Gate", {
            { GateParamIDs::gateThresh, -36.0f }, { GateParamIDs::gateRange, 80.0f },
            { GateParamIDs::gateTolerance, 4.0f },{ GateParamIDs::gateAttack, 0.5f },
            { GateParamIDs::gateHold, 40.0f },    { GateParamIDs::gateRelease, 120.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 0.0f }
        }},
        { "Init", "Gentle Noise Floor (-18 dB)", {
            { GateParamIDs::gateThresh, -44.0f }, { GateParamIDs::gateRange, 18.0f },
            { GateParamIDs::gateTolerance, 5.0f },{ GateParamIDs::gateAttack, 2.0f },
            { GateParamIDs::gateHold, 80.0f },    { GateParamIDs::gateRelease, 220.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 0.0f }
        }},

        // --- DRUMS ---
        { "Drums", "Kick Tight Punch", {
            { GateParamIDs::gateThresh, -22.0f }, { GateParamIDs::gateRange, 60.0f },
            { GateParamIDs::gateTolerance, 5.0f },{ GateParamIDs::gateAttack, 0.1f },
            { GateParamIDs::gateHold, 35.0f },    { GateParamIDs::gateRelease, 75.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 1.0f }
        }},
        { "Drums", "Snare Bleed Remover", {
            { GateParamIDs::gateThresh, -20.0f }, { GateParamIDs::gateRange, 32.0f },
            { GateParamIDs::gateTolerance, 4.5f },{ GateParamIDs::gateAttack, 0.1f },
            { GateParamIDs::gateHold, 45.0f },    { GateParamIDs::gateRelease, 110.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 1.0f }
        }},
        { "Drums", "Toms Clean Ring", {
            { GateParamIDs::gateThresh, -26.0f }, { GateParamIDs::gateRange, 50.0f },
            { GateParamIDs::gateTolerance, 6.0f },{ GateParamIDs::gateAttack, 0.2f },
            { GateParamIDs::gateHold, 90.0f },    { GateParamIDs::gateRelease, 260.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 1.0f }
        }},
        { "Drums", "Hi-Hat / Loop Chopper", {
            { GateParamIDs::gateThresh, -18.0f }, { GateParamIDs::gateRange, 80.0f },
            { GateParamIDs::gateTolerance, 2.0f },{ GateParamIDs::gateAttack, 0.2f },
            { GateParamIDs::gateHold, 15.0f },    { GateParamIDs::gateRelease, 45.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 1.0f }
        }},

        // --- VOCALS ---
        { "Vocals", "Vocal Natural Breath Control", {
            { GateParamIDs::gateThresh, -42.0f }, { GateParamIDs::gateRange, 16.0f },
            { GateParamIDs::gateTolerance, 5.0f },{ GateParamIDs::gateAttack, 3.0f },
            { GateParamIDs::gateHold, 100.0f },   { GateParamIDs::gateRelease, 240.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 1.0f }
        }},
        { "Vocals", "Rap / Podcast Silence Cleaner", {
            { GateParamIDs::gateThresh, -38.0f }, { GateParamIDs::gateRange, 45.0f },
            { GateParamIDs::gateTolerance, 5.0f },{ GateParamIDs::gateAttack, 1.5f },
            { GateParamIDs::gateHold, 85.0f },    { GateParamIDs::gateRelease, 170.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 1.0f }
        }},

        // --- GUITARS & BASS ---
        { "Guitars & Bass", "High-Gain Guitar Chug", {
            { GateParamIDs::gateThresh, -28.0f }, { GateParamIDs::gateRange, 80.0f },
            { GateParamIDs::gateTolerance, 3.5f },{ GateParamIDs::gateAttack, 0.2f },
            { GateParamIDs::gateHold, 25.0f },    { GateParamIDs::gateRelease, 55.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 1.0f }
        }},
        { "Guitars & Bass", "Clean Guitar / Amp Hum", {
            { GateParamIDs::gateThresh, -46.0f }, { GateParamIDs::gateRange, 28.0f },
            { GateParamIDs::gateTolerance, 6.0f },{ GateParamIDs::gateAttack, 2.0f },
            { GateParamIDs::gateHold, 120.0f },   { GateParamIDs::gateRelease, 300.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 0.0f }
        }},
        { "Guitars & Bass", "Tight Bass / 808 Tail", {
            { GateParamIDs::gateThresh, -32.0f }, { GateParamIDs::gateRange, 40.0f },
            { GateParamIDs::gateTolerance, 4.0f },{ GateParamIDs::gateAttack, 0.8f },
            { GateParamIDs::gateHold, 60.0f },    { GateParamIDs::gateRelease, 130.0f },
            { GateParamIDs::gateFlip, 0.0f },     { GateParamIDs::gateLookahead, 1.0f }
        }},

        // --- DUCKING (FLIP) ---
        { "Ducking (Flip)", "Music Under Voice (Ext SC)", {
            { GateParamIDs::gateThresh, -30.0f }, { GateParamIDs::gateRange, 10.0f },
            { GateParamIDs::gateTolerance, 4.0f },{ GateParamIDs::gateAttack, 12.0f },
            { GateParamIDs::gateHold, 140.0f },   { GateParamIDs::gateRelease, 320.0f },
            { GateParamIDs::gateFlip, 1.0f },     { GateParamIDs::extSidechain, 1.0f }
        }},
        { "Ducking (Flip)", "Kick Sidechain Pump (Ext SC)", {
            { GateParamIDs::gateThresh, -22.0f }, { GateParamIDs::gateRange, 16.0f },
            { GateParamIDs::gateTolerance, 3.0f },{ GateParamIDs::gateAttack, 1.0f },
            { GateParamIDs::gateHold, 25.0f },    { GateParamIDs::gateRelease, 110.0f },
            { GateParamIDs::gateFlip, 1.0f },     { GateParamIDs::extSidechain, 1.0f }
        }},
        { "Ducking (Flip)", "Audition Gated Noise", {
            { GateParamIDs::gateThresh, -36.0f }, { GateParamIDs::gateRange, 80.0f },
            { GateParamIDs::gateTolerance, 4.0f },{ GateParamIDs::gateAttack, 0.5f },
            { GateParamIDs::gateHold, 40.0f },    { GateParamIDs::gateRelease, 120.0f },
            { GateParamIDs::gateFlip, 1.0f },     { GateParamIDs::extSidechain, 0.0f }
        }}
    };
}

//==============================================================================
// 2.5) INFOBULLES INTERACTIVES FAÇON FABFILTER
//==============================================================================
std::vector<MeowTutorialStep> MeowGateMainView::createTutorialSteps()
{
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    return {
        { u8 ("PRESETS"),           u8 ("Voici des presets pour démarrer, mais utilisez déjà vos oreilles avant !"), [this] { return presetBar.getBounds(); } },
        { u8 ("BYPASS"),            u8 ("Coupe ou réactive le gate (sans clic) pour comparer avant/après."), [this] { return bypassBtn.getBounds(); } },
        { u8 ("FLIP"),              u8 ("Inverse le gate (façon kHs Gate) : laisse passer ce qui est SOUS le seuil (Ducker ou écoute de ce qui est coupé)."), [this] { return flipBtn.getBounds(); } },
        { u8 ("LOOKAHEAD (2 ms)"),  u8 ("Anticipe de 2 ms pour ouvrir juste avant les transitoires sans manger l'attaque."), [this] { return lookaheadBtn.getBounds(); } },
        { u8 ("EXT SC"),            u8 ("Utilise une piste Sidechain externe FL Studio pour déclencher le gate ou le ducker."), [this] { return extScBtn.getBounds(); } },
        { u8 ("Barre Verticale"),   u8 ("Clique ou glisse la poignée pour régler le Threshold (Shift = précis, molette = Tolerance). S'illumine quand OPEN !"), [this] { return verticalMeter.getBounds(); } },
        { u8 ("THRESHOLD"),         u8 ("Niveau au-dessus duquel le gate s'ouvre pour laisser passer le son."), [this] { return threshKnob.getBounds().expanded (6, 12); } },
        { u8 ("TOLERANCE"),         u8 ("Marge ombrée sous le seuil (hystérésis) avant fermeture : évite tout cliquetis nerveux."), [this] { return toleranceKnob.getBounds().expanded (4, 14); } },
        { u8 ("RANGE"),             u8 ("Volume retiré quand le gate est fermé (jusqu'à -inf dB pour un silence total)."), [this] { return rangeKnob.getBounds().expanded (4, 14); } },
        { u8 ("ATTACK"),            u8 ("Vitesse d'ouverture du gate (rapide = punchy, lent = fondu doux)."), [this] { return attackKnob.getBounds().expanded (4, 14); } },
        { u8 ("HOLD"),              u8 ("Durée pendant laquelle le gate reste ouvert après être repassé sous le seuil."), [this] { return holdKnob.getBounds().expanded (4, 14); } },
        { u8 ("RELEASE"),           u8 ("Temps que met le gate à se refermer en douceur après le Hold."), [this] { return releaseKnob.getBounds().expanded (4, 14); } },
        { u8 ("Aide Interactive"),  u8 ("Clique sur le chat pour activer ou désactiver les infobulles au survol."), [this] { return catBtn.getBounds(); } }
    };
}

//==============================================================================
// 3) VUE PRINCIPALE MEOW GATE (DESIGN BARRE VERTICALE kHs GATE)
//==============================================================================
MeowGateMainView::MeowGateMainView (MeowGateAudioProcessor& p)
    : audioProcessor (p),
      presetManager (p.apvts, "MEOW GATE", createFactoryPresets()),
      presetBrowser (presetManager),
      presetBar (presetManager, presetBrowser),
      verticalMeter (p),
      tutorialOverlay ("MeowGate",
                       juce::String::fromUTF8 ("Bienvenue dans MEOW GATE"),
                       juce::String::fromUTF8 ("Glisse directement la poignée sur la grande barre verticale pour caler ton seuil.\nTu peux désactiver les infobulles à tout moment avec le petit chat en bas à droite."),
                       createTutorialSteps())
{
    setOpaque (true);
    setLookAndFeel (&meowLaf);

    themeListener = [this]
    {
        meowLaf.refreshThemeColours();
        repaint();
        verticalMeter.repaint();
        presetBar.repaint();
        presetBrowser.repaint();
        catBtn.repaint();
        tutorialOverlay.repaint();
    };
    MeowThemeManager::getInstance().addListener (&themeListener);

    // Barre supérieure
    addAndMakeVisible (presetBar);
    bypassBtn.setToggleState (audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateIn)->load() < 0.5f,
                              juce::dontSendNotification);
    bypassBtn.onClick = [this]
    {
        const bool bypassed = bypassBtn.getToggleState();
        if (auto* param = audioProcessor.apvts.getParameter (GateParamIDs::gateIn))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (bypassed ? 0.0f : 1.0f);
            param->endChangeGesture();
        }
    };
    addAndMakeVisible (bypassBtn);
    addAndMakeVisible (themeBtn);
    addAndMakeVisible (flipBtn);
    addAndMakeVisible (lookaheadBtn);
    addAndMakeVisible (extScBtn);

    // Grande barre verticale kHs Gate à gauche
    addAndMakeVisible (verticalMeter);

    // 6 potards essentiels en 2 rangées de 3 à droite
    setupKnob (threshKnob,    0, -36.0, 1, 185); // HeroWheel 3D
    setupKnob (toleranceKnob, 1,   4.0, 0, 165);
    setupKnob (rangeKnob,     0,  80.0, 3, 175); // Gain Studio cannelé 3D
    setupKnob (attackKnob,    1,   0.5, 0, 175);
    setupKnob (holdKnob,      1,  40.0, 0, 175);
    setupKnob (releaseKnob,   1, 120.0, 0, 175);

    addChildComponent (presetBrowser);

    tutorialOverlay.onActiveChanged = [this] (bool on) { catBtn.setActive (on); };
    tutorialOverlay.isSuppressed    = [this] { return presetBrowser.isVisible(); };
    catBtn.onClick = [this] { tutorialOverlay.toggleHelp(); };
    addAndMakeVisible (catBtn);
    addChildComponent (tutorialOverlay);

    // Attachments APVTS
    flipAtt      = std::make_unique<ButtonAtt> (audioProcessor.apvts, GateParamIDs::gateFlip,      flipBtn);
    lookaheadAtt = std::make_unique<ButtonAtt> (audioProcessor.apvts, GateParamIDs::gateLookahead, lookaheadBtn);
    extScAtt     = std::make_unique<ButtonAtt> (audioProcessor.apvts, GateParamIDs::extSidechain,  extScBtn);

    threshAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, GateParamIDs::gateThresh,    threshKnob);
    toleranceAtt = std::make_unique<SliderAtt> (audioProcessor.apvts, GateParamIDs::gateTolerance, toleranceKnob);
    rangeAtt     = std::make_unique<SliderAtt> (audioProcessor.apvts, GateParamIDs::gateRange,     rangeKnob);
    attackAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, GateParamIDs::gateAttack,    attackKnob);
    holdAtt      = std::make_unique<SliderAtt> (audioProcessor.apvts, GateParamIDs::gateHold,      holdKnob);
    releaseAtt   = std::make_unique<SliderAtt> (audioProcessor.apvts, GateParamIDs::gateRelease,   releaseKnob);

    startTimerHz (60);
}

MeowGateMainView::~MeowGateMainView()
{
    stopTimer();
    MeowThemeManager::getInstance().removeListener (&themeListener);
    setLookAndFeel (nullptr);
}

void MeowGateMainView::setupKnob (juce::Slider& s, int accentRole, double defaultVal, int knobStyle, int dragSensitivity)
{
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 68, 15);
    s.setDoubleClickReturnValue (true, defaultVal);
    s.setMouseDragSensitivity (dragSensitivity);
    s.getProperties().set (MeowTheme::propAccentRole, accentRole);
    s.getProperties().set (MeowTheme::propBipolar,    false);
    s.getProperties().set (MeowTheme::propKnobStyle,  knobStyle);
    addAndMakeVisible (s);
}

void MeowGateMainView::timerCallback()
{
    const bool isBypassed = audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateIn)->load() < 0.5f;
    if (bypassBtn.getToggleState() != isBypassed)
        bypassBtn.setToggleState (isBypassed, juce::dontSendNotification);

    const bool flipOn  = audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateFlip)->load() > 0.5f;
    const bool laOn    = audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateLookahead)->load() > 0.5f;
    const bool extOn   = audioProcessor.apvts.getRawParameterValue (GateParamIDs::extSidechain)->load() > 0.5f;
    const bool extConn = audioProcessor.isExtScConnected();
    const int  stIdx   = audioProcessor.getLiveStateIndex();

    const int footerHash = (flipOn ? 1 : 0) + (laOn ? 2 : 0) + (extOn ? 4 : 0) + (extConn ? 8 : 0);
    if (footerHash != lastFooterHash)
    {
        lastFooterHash = footerHash;
        repaint (footerArea);
        repaint (statusStripArea);
    }

    const float smoothIn = audioProcessor.getSmoothedInDb();
    const float smoothGr = audioProcessor.getSmoothedGrDb();
    const float openAmt  = audioProcessor.getGateOpenState();
    const auto  blkCnt   = audioProcessor.getAudioBlockCounter();
    const float outL     = audioProcessor.consumeOutputPeak (0);
    const float outR     = audioProcessor.consumeOutputPeak (1);

    const bool wasIdle = verticalMeter.isIdle();
    verticalMeter.pushFrame (smoothIn, smoothGr, openAmt, outL, outR, blkCnt);

    const float paramHash = audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateThresh)->load()
                          + audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateTolerance)->load() * 3.7f
                          + (float) footerHash * 19.0f
                          + (isBypassed ? 1000.0f : 0.0f);
    const bool paramsChanged = (paramHash != lastUiParamHash);
    lastUiParamHash = paramHash;

    if (paramsChanged || ! wasIdle || ! verticalMeter.isIdle())
        verticalMeter.repaint();

    if (stIdx != lastStateIdx || ! wasIdle || ! verticalMeter.isIdle())
    {
        lastStateIdx = stIdx;
        repaint (statusStripArea);
    }
}

//==============================================================================
void MeowGateMainView::resized()
{
    presetBrowser.setBounds (getLocalBounds());
    tutorialOverlay.setBounds (getLocalBounds());

    auto area = getLocalBounds();
    footerArea = area.removeFromBottom (38);
    catBtn.setBounds (footerArea.getRight() - 56, footerArea.getY() + 3, 36, footerArea.getHeight() - 6);

    auto body = area.reduced (16, 10);

    // 1) Barre supérieure épurée
    auto topBar = body.removeFromTop (36);
    presetBar.setBounds (topBar.removeFromLeft (256).reduced (0, 2));
    topBar.removeFromLeft (6);
    bypassBtn.setBounds (topBar.removeFromLeft (78).reduced (0, 2));
    topBar.removeFromLeft (6);
    themeBtn .setBounds (topBar.removeFromLeft (44).withSizeKeepingCentre (44, 24));

    extScBtn    .setBounds (topBar.removeFromRight (76).reduced (0, 2));
    topBar.removeFromRight (6);
    lookaheadBtn.setBounds (topBar.removeFromRight (100).reduced (0, 2));
    topBar.removeFromRight (6);
    flipBtn     .setBounds (topBar.removeFromRight (68).reduced (0, 2));

    body.removeFromTop (10);

    // 2) Tour verticale façon kHs Gate à gauche (244 px) + Panneau Contrôles à droite (492 px)
    auto meterZone = body.removeFromLeft (244);
    verticalMeter.setBounds (meterZone);

    body.removeFromLeft (12);
    controlsPanelArea = body;

    auto cIn = controlsPanelArea.withTrimmedTop (28).reduced (14, 10);
    statusStripArea = cIn.removeFromBottom (34);
    cIn.removeFromBottom (10);

    // 2 rangées ultra-aérées de 3 gros potards 3D
    auto row1 = cIn.removeFromTop (cIn.getHeight() / 2);
    auto row2 = cIn;

    const int w3 = row1.getWidth() / 3;
    threshKnob   .setBounds (row1.removeFromLeft (w3).withSizeKeepingCentre (118, 124));
    toleranceKnob.setBounds (row1.removeFromLeft (w3).withSizeKeepingCentre (100, 106));
    rangeKnob    .setBounds (row1.withSizeKeepingCentre (104, 110));

    attackKnob .setBounds (row2.removeFromLeft (w3).withSizeKeepingCentre (100, 106));
    holdKnob   .setBounds (row2.removeFromLeft (w3).withSizeKeepingCentre (100, 106));
    releaseKnob.setBounds (row2.withSizeKeepingCentre (100, 106));

    if (! tutorialChecked && getWidth() > 0 && getHeight() > 0)
    {
        tutorialChecked = true;
        tutorialOverlay.startIfFirstLaunch();
    }
}

//==============================================================================
void MeowGateMainView::paint (juce::Graphics& g)
{
    MeowDraw::drawGunpowderChassisFast (g, getWidth(), getHeight());

    MeowDraw::drawScrew (g, 10.0f, 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, 10.0f);
    MeowDraw::drawScrew (g, 10.0f, (float) getHeight() - 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, (float) getHeight() - 10.0f);

    MeowDraw::drawRecessedPanel (g, controlsPanelArea);
    MeowDraw::drawSectionHeader (g, controlsPanelArea.withHeight (22).reduced (8, 3), "GATE CONTROLS");

    MeowDraw::drawKnobLabel (g, threshKnob,    "THRESHOLD", true);
    MeowDraw::drawKnobLabel (g, toleranceKnob, "TOLERANCE", true);
    MeowDraw::drawKnobLabel (g, rangeKnob,     "RANGE",     true);
    MeowDraw::drawKnobLabel (g, attackKnob,    "ATTACK",    true);
    MeowDraw::drawKnobLabel (g, holdKnob,      "HOLD",      true);
    MeowDraw::drawKnobLabel (g, releaseKnob,   "RELEASE",   true);

    // Petit bandeau d'état numérique en bas du panneau droit
    {
        const bool  active  = audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateIn)->load() > 0.5f;
        const bool  extOn   = audioProcessor.apvts.getRawParameterValue (GateParamIDs::extSidechain)->load() > 0.5f;
        const bool  extConn = audioProcessor.isExtScConnected();
        const int   stIdx   = audioProcessor.getLiveStateIndex();
        const float grDb    = audioProcessor.getSmoothedGrDb();

        const juce::String stTxt = ! active ? "BYPASSED"
                                 : (stIdx == GateParamIDs::StateOpen ? "OPEN"
                                 : (stIdx == GateParamIDs::StateHold ? "HOLD" : "CLOSED"));
        const juce::String grTxt = grDb > 0.05f ? ("-" + juce::String (grDb, 1) + " dB") : "0.0 dB";
        const juce::String scTxt = extOn ? (extConn ? "EXT ACTIVE" : "EXT (NONE)") : "INTERNAL";

        const std::array<std::pair<juce::String, juce::String>, 3> cells {{
            { "STATE",     stTxt },
            { "REDUCTION", grTxt },
            { "TRIGGER",   scTxt }
        }};

        const juce::Colour pri       = MeowTheme::primary();
        const juce::Colour priBright = MeowTheme::primaryBright();
        const juce::Colour sec       = MeowTheme::secondary();
        const juce::Colour core      = MeowTheme::traceCore();

        const auto strip = statusStripArea.toFloat();
        const float gap  = 6.0f;
        const float cw   = (strip.getWidth() - gap * 2.0f) / 3.0f;

        for (int i = 0; i < 3; ++i)
        {
            auto c = juce::Rectangle<float> (strip.getX() + (float) i * (cw + gap), strip.getY(), cw, strip.getHeight());
            const bool hi = (i == 0 && active && stIdx == GateParamIDs::StateOpen)
                         || (i == 1 && active && grDb > 0.5f);

            g.setColour (hi ? MeowTheme::hudAccentBg() : MeowTheme::hudCellDark);
            g.fillRoundedRectangle (c, 3.5f);
            g.setColour (hi ? pri.withAlpha (0.50f) : MeowTheme::hairline);
            g.drawRoundedRectangle (c, 3.5f, 0.85f);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 7.8f, juce::Font::plain));
            g.setColour (MeowTheme::silkMuted);
            g.drawText (cells[(size_t) i].first, c.reduced (7.0f, 2.0f).removeFromTop (11.0f).toNearestInt(),
                        juce::Justification::centredLeft, false);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.8f, juce::Font::bold));
            g.setColour (i == 0 && stIdx == GateParamIDs::StateOpen ? priBright
                       : (i == 1 && grDb > 0.5f ? sec : core));
            g.drawText (cells[(size_t) i].second, c.reduced (7.0f, 1.0f).removeFromBottom (16.0f).toNearestInt(),
                        juce::Justification::centredRight, false);
        }
    }

    const bool flipOn  = audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateFlip)->load() > 0.5f;
    const bool laOn    = audioProcessor.apvts.getRawParameterValue (GateParamIDs::gateLookahead)->load() > 0.5f;
    const bool extOn   = audioProcessor.apvts.getRawParameterValue (GateParamIDs::extSidechain)->load() > 0.5f;
    const bool extConn = audioProcessor.isExtScConnected();

    juce::String status = flipOn ? "FLIPPED (DUCK)" : "NORMAL GATE";
    if (laOn)  status += " | LA 2MS";
    if (extOn) status += extConn ? " | EXT SC" : " | EXT SC (NO INPUT)";

    MeowDraw::drawCenteredFooter (g, footerArea, status, "MEOW GATE", false);
}
