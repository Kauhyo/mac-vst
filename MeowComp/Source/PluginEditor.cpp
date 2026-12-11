/*
  ==============================================================================

    PluginEditor.cpp  —  FAÇADE PRO PANTONE GUNPOWDER DE MEOW COMP (v3)

    Dimensions de base : 980 × 640 px (redimensionnable fluide par les coins).
      - Barre supérieure : Presets par dossiers + ACTIVE + Thème + SPLIT/HISTORY/CURVE/SC FILTER
      - Grand écran moderne encastré + panneau THRESHOLD (HeroWheel) & GR/OUT Meters
      - Panneau bas gauche : Sélecteur cranté 3D CHARACTER (design conservé, ergonomie corrigée)
      - Panneau bas droite : DYNAMICS & MIX (nouveau design Gain Studio sur MAKEUP & OUTPUT, SC 20 kHz)
      - Barre de pied : statut | "MEOW COMP" centré | tête de chat vectorielle

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
// 1) ÉCRAN MODERNE DYNAMIQUE DE MEOW COMP
//==============================================================================
MeowCompCrtScreen::MeowCompCrtScreen (MeowCompAudioProcessor& p) : processor (p)
{
    setOpaque (true);
    inHistoryDb.fill (-60.0f);
    grHistoryDb.fill (0.0f);
    setMouseCursor (juce::MouseCursor::UpDownResizeCursor);
}

void MeowCompCrtScreen::pushFrame (float smoothInDb, float smoothGrDb, juce::uint32 blockCounter) noexcept
{
    // Détecte si l'audio tourne ou si la lecture est à l'arrêt
    if (blockCounter != lastBlockCounter)
    {
        lastBlockCounter = blockCounter;
        idleFrameCount   = 0;
    }
    else
    {
        ++idleFrameCount;
    }

    const float targetInDb = (idleFrameCount > 8) ? -60.0f : juce::jlimit (-60.0f, 0.0f, smoothInDb);
    const float targetGrDb = (idleFrameCount > 8) ?   0.0f : juce::jlimit (0.0f,  30.0f, smoothGrDb);

    // Historique défilant fluide
    liveInputDb += (targetInDb - liveInputDb) * (targetInDb > liveInputDb ? 0.30f : 0.14f);
    liveInputDb  = juce::jlimit (-60.0f, 0.0f, liveInputDb);

    // Point lumineux sur la courbe : réactif et fluide (équilibre idéal entre vitesse et douceur)
    curveBallDb += (targetInDb - curveBallDb) * (targetInDb > curveBallDb ? 0.38f : 0.22f);
    curveBallDb  = juce::jlimit (-60.0f, 0.0f, curveBallDb);

    liveGrDb += (targetGrDb - liveGrDb) * (targetGrDb > liveGrDb ? 0.40f : 0.18f);
    if (liveGrDb < 0.04f) liveGrDb = 0.0f;

    inHistoryDb[(size_t) writeIdx] = liveInputDb;
    grHistoryDb[(size_t) writeIdx] = liveGrDb;
    writeIdx = (writeIdx + 1) % historySize;
}

juce::Rectangle<float> MeowCompCrtScreen::getGlassArea() const { return getLocalBounds().toFloat().reduced (7.5f); }
juce::Rectangle<float> MeowCompCrtScreen::getPlotArea()  const { return getGlassArea().withTrimmedTop (22.0f).withTrimmedBottom (38.0f).reduced (10.0f, 5.0f); }
juce::Rectangle<float> MeowCompCrtScreen::getHudArea()   const { return getGlassArea().removeFromBottom (34.0f).reduced (8.0f, 4.0f); }

juce::Rectangle<float> MeowCompCrtScreen::getScaleBadgeArea() const
{
    auto header = getGlassArea().withHeight (20.0f).reduced (10.0f, 1.5f);
    return { header.getRight() - 152.0f, header.getY() + 0.5f, 70.0f, header.getHeight() - 1.0f };
}

juce::Rectangle<int> MeowCompCrtScreen::getScaleBadgeBoundsInParent() const
{
    return getScaleBadgeArea().toNearestInt().translated (getX(), getY());
}

float MeowCompCrtScreen::getScaleRangeDb() const noexcept
{
    static constexpr float ranges[4] { 12.0f, 18.0f, 30.0f, 60.0f };
    return ranges[juce::jlimit (0, 3, scalePresetIdx)];
}

int MeowCompCrtScreen::getScaleStepDb() const noexcept
{
    static constexpr int steps[4] { 3, 3, 6, 12 };
    return steps[juce::jlimit (0, 3, scalePresetIdx)];
}

void MeowCompCrtScreen::showScaleMenu()
{
    juce::PopupMenu menu;
    menu.addSectionHeader ("DISPLAY SCALE");
    menu.addItem (1, "12 dB  (3 dB / div)",  true, scalePresetIdx == 0);
    menu.addItem (2, "18 dB  (3 dB / div)",  true, scalePresetIdx == 1);
    menu.addItem (3, "30 dB  (6 dB / div)",  true, scalePresetIdx == 2);
    menu.addItem (4, "60 dB  (12 dB / div)", true, scalePresetIdx == 3);

    menu.setLookAndFeel (&getLookAndFeel());
    juce::Component::SafePointer<MeowCompCrtScreen> safeThis (this);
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

bool MeowCompCrtScreen::isPointInCurveZone (juce::Point<float> pos) const
{
    const auto plot = getPlotArea();
    if (viewMode == ViewMode::Curve) return plot.contains (pos);
    if (viewMode == ViewMode::Split) return plot.withTrimmedLeft (plot.getWidth() * 0.67f).contains (pos);
    return false;
}

void MeowCompCrtScreen::mouseMove (const juce::MouseEvent& e)
{
    const bool overScale = getScaleBadgeArea().contains (e.position);
    const bool overPlot  = ! overScale && getPlotArea().contains (e.position);
    if (overPlot != hoveringPlot || overScale != hoveringScale)
    {
        hoveringPlot  = overPlot;
        hoveringScale = overScale;
        repaint();
    }

    if (overScale)
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
    else if (overPlot)
        setMouseCursor (isPointInCurveZone (e.position) ? juce::MouseCursor::PointingHandCursor
                                                        : juce::MouseCursor::UpDownResizeCursor);
    else
        setMouseCursor (juce::MouseCursor::NormalCursor);
}

void MeowCompCrtScreen::mouseExit (const juce::MouseEvent&)
{
    if (hoveringPlot || hoveringScale)
    {
        hoveringPlot  = false;
        hoveringScale = false;
        repaint();
    }
}

void MeowCompCrtScreen::mouseDown (const juce::MouseEvent& e)
{
    if (getScaleBadgeArea().contains (e.position))
    {
        showScaleMenu();
        return;
    }

    if (! getPlotArea().contains (e.position)) return;

    draggingThresh    = true;
    draggingFromCurve = isPointInCurveZone (e.position);
    lastDragPos       = e.position;
    dragThreshDb      = processor.apvts.getRawParameterValue (CompParamIDs::compThresh)->load();

    // Zéro saut au clic : on démarre exactement depuis la valeur actuelle de Threshold !
    if (auto* p = processor.apvts.getParameter (CompParamIDs::compThresh))
        p->beginChangeGesture();
    repaint();
}

void MeowCompCrtScreen::mouseDrag (const juce::MouseEvent& e)
{
    if (! draggingThresh) return;

    const auto delta = e.position - lastDragPos;
    lastDragPos = e.position;

    // Sensibilité douce et maîtrisée (Shift = réglage ultra-fin 4x plus lent !)
    const float fineScale = e.mods.isShiftDown() ? 0.25f : 1.0f;
    float dBDelta = 0.0f;

    if (draggingFromCurve)
    {
        dBDelta = (-delta.y + delta.x * 0.70f) * 0.18f * fineScale;
    }
    else
    {
        const auto plot = getPlotArea();
        const float pxPerDb = juce::jmax (2.8f, plot.getHeight() / getScaleRangeDb());
        dBDelta = (-delta.y / pxPerDb) * 0.75f * fineScale;
    }

    dragThreshDb = juce::jlimit (-60.0f, 0.0f, dragThreshDb + dBDelta);
    if (auto* p = processor.apvts.getParameter (CompParamIDs::compThresh))
        p->setValueNotifyingHost (p->convertTo0to1 (dragThreshDb));
    repaint();
}

void MeowCompCrtScreen::mouseUp (const juce::MouseEvent&)
{
    if (! draggingThresh) return;
    if (auto* p = processor.apvts.getParameter (CompParamIDs::compThresh))
        p->endChangeGesture();
    draggingThresh    = false;
    draggingFromCurve = false;
    repaint();
}

void MeowCompCrtScreen::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& wheel)
{
    if (getScaleBadgeArea().contains (e.position) && std::abs (wheel.deltaY) > 0.001f)
    {
        scalePresetIdx = juce::jlimit (0, 3, scalePresetIdx + (wheel.deltaY > 0.0f ? -1 : 1));
        repaint();
    }
}

void MeowCompCrtScreen::drawScrollGraph (juce::Graphics& g, juce::Rectangle<float> area,
                                         float threshDb, bool active) const
{
    juce::Graphics::ScopedSaveState ss (g);
    g.reduceClipRegion (area.toNearestInt());

    const juce::Colour pri  = MeowTheme::primary();
    const juce::Colour sec  = MeowTheme::secondary();
    const juce::Colour core = MeowTheme::traceCore();

    const float rangeDb = getScaleRangeDb();
    const int   stepDb  = getScaleStepDb();
    const int   minDb   = -juce::roundToInt (rangeDb);

    // Grille dynamique graduée (par défaut de 3 en 3 dB : 0, -3, -6, -9, -12 dB !)
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.5f, juce::Font::plain));
    for (int d = -stepDb; d > minDb; d -= stepDb)
    {
        const float y = area.getY() + (-(float) d / rangeDb) * area.getHeight();
        g.setColour (MeowTheme::screenGrid);
        g.drawHorizontalLine (juce::roundToInt (y), area.getX(), area.getRight());
        g.setColour (MeowTheme::silkMuted.withAlpha (0.64f));
        g.drawText (juce::String (d) + " dB", juce::roundToInt (area.getX()) + 3, juce::roundToInt (y) - 6, 38, 12, juce::Justification::centredLeft);
    }

    juce::Path inPath;
    for (int i = 0; i < historySize; ++i)
    {
        const int idx = (writeIdx + i) % historySize;
        const float t = (float) i / (float) (historySize - 1);
        const float x = area.getX() + t * area.getWidth();
        const float normIn = juce::jlimit (0.0f, 1.0f, (inHistoryDb[(size_t) idx] + rangeDb) / rangeDb);
        const float y = area.getBottom() - normIn * area.getHeight();
        if (i == 0) inPath.startNewSubPath (x, y);
        else        inPath.lineTo (x, y);
    }

    juce::Path inFill (inPath);
    inFill.lineTo (area.getRight(), area.getBottom());
    inFill.lineTo (area.getX(),     area.getBottom());
    inFill.closeSubPath();

    juce::ColourGradient inGrad (MeowTheme::silkText.withAlpha (0.20f), area.getX(), area.getY(),
                                 MeowTheme::silkMuted.withAlpha (0.02f), area.getX(), area.getBottom(), false);
    g.setGradientFill (inGrad);
    g.fillPath (inFill);

    g.setColour (MeowTheme::silkText.withAlpha (0.42f));
    g.strokePath (inPath, juce::PathStrokeType (1.0f));

    if (active)
    {
        // Courbe de réduction de gain (GR) calée EXACTEMENT sur la même échelle en dB !
        juce::Path grPath;
        for (int i = 0; i < historySize; ++i)
        {
            const int idx = (writeIdx + i) % historySize;
            const float t = (float) i / (float) (historySize - 1);
            const float x = area.getX() + t * area.getWidth();
            const float normGr = juce::jlimit (0.0f, 1.0f, grHistoryDb[(size_t) idx] / rangeDb);
            const float y = area.getY() + normGr * area.getHeight();
            if (i == 0) grPath.startNewSubPath (x, y);
            else        grPath.lineTo (x, y);
        }

        juce::Path grFill (grPath);
        grFill.lineTo (area.getRight(), area.getY());
        grFill.lineTo (area.getX(),     area.getY());
        grFill.closeSubPath();

        juce::ColourGradient grGrad (pri.withAlpha (0.32f), area.getX(), area.getY(),
                                     sec.withAlpha (0.05f), area.getX(), area.getBottom(), false);
        g.setGradientFill (grGrad);
        g.fillPath (grFill);

        g.setColour (pri.withAlpha (0.30f));
        g.strokePath (grPath, juce::PathStrokeType (6.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (sec.withAlpha (0.62f));
        g.strokePath (grPath, juce::PathStrokeType (2.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (core);
        g.strokePath (grPath, juce::PathStrokeType (1.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    // Ligne THRESHOLD (si le seuil est sous le bas de l'échelle affichée, reste visible tout en bas)
    const bool  belowRange = (threshDb < -rangeDb);
    const float thNorm = juce::jlimit (0.0f, 1.0f, (threshDb + rangeDb) / rangeDb);
    const float thY    = belowRange ? (area.getBottom() - 2.0f) : (area.getBottom() - thNorm * area.getHeight());
    juce::Path thLine, thDash;
    thLine.startNewSubPath (area.getX(), thY);
    thLine.lineTo (area.getRight(), thY);
    const float dashes[] { 5.0f, 4.0f };
    juce::PathStrokeType (draggingThresh ? 1.6f : 1.2f).createDashedStroke (thDash, thLine, dashes, 2);
    g.setColour (sec.withAlpha (draggingThresh ? 0.98f : (belowRange ? 0.55f : 0.76f)));
    g.fillPath (thDash);

    g.setColour (sec);
    g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::bold));
    const juce::String thLabel = (belowRange ? "v THRESH " : "THRESH ") + juce::String (threshDb, 1);
    const int thTextY = juce::jlimit ((int) area.getY() + 2, (int) area.getBottom() - 14, juce::roundToInt (thY) - 13);
    g.drawText (thLabel, juce::roundToInt (area.getRight()) - 94, thTextY, 90, 12,
                juce::Justification::centredRight);
}

void MeowCompCrtScreen::drawTransferCurve (juce::Graphics& g, juce::Rectangle<float> area,
                                           float threshDb, float ratio, int style, bool active) const
{
    auto sq = area.reduced (3.0f);
    const float side = juce::jmin (sq.getWidth(), sq.getHeight());
    auto box = sq.withSizeKeepingCentre (side, side);

    const juce::Colour pri  = MeowTheme::primary();
    const juce::Colour sec  = MeowTheme::secondary();
    const juce::Colour core = MeowTheme::traceCore();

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

    g.setColour (MeowTheme::silkMuted.withAlpha (0.28f));
    g.drawLine (box.getX(), box.getBottom(), box.getRight(), box.getY(), 1.0f);

    const float kneeDb = CompParamIDs::getKneeDbForStyle (style);
    const float slope  = (ratio >= 95.0f) ? 1.0f : (1.0f - 1.0f / juce::jmax (1.0f, ratio));

    auto evalOutDb = [threshDb, kneeDb, slope, active] (float inDb) -> float
    {
        if (! active) return inDb;
        const float over = inDb - threshDb;
        float gr = 0.0f;
        if (over > kneeDb * 0.5f)       gr = over * slope;
        else if (over > -kneeDb * 0.5f) { const float x = over + kneeDb * 0.5f; gr = slope * (x * x) / (2.0f * kneeDb); }
        return juce::jlimit (-60.0f, 0.0f, inDb - gr);
    };

    auto dbToPt = [&box] (float inDb, float outDb) -> juce::Point<float>
    {
        const float nx = juce::jlimit (0.0f, 1.0f, (inDb  + 60.0f) / 60.0f);
        const float ny = juce::jlimit (0.0f, 1.0f, (outDb + 60.0f) / 60.0f);
        return { box.getX() + nx * box.getWidth(), box.getBottom() - ny * box.getHeight() };
    };

    juce::Path curve;
    constexpr int steps = 80;
    for (int i = 0; i <= steps; ++i)
    {
        const float inDb = -60.0f + ((float) i / (float) steps) * 60.0f;
        const auto pt = dbToPt (inDb, evalOutDb (inDb));
        if (i == 0) curve.startNewSubPath (pt);
        else        curve.lineTo (pt);
    }

    g.setColour (pri.withAlpha (0.34f));
    g.strokePath (curve, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (active ? core : MeowTheme::silkMuted);
    g.strokePath (curve, juce::PathStrokeType (1.6f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // Repère de seuil (poignée claire et stable)
    const auto thPt = dbToPt (threshDb, evalOutDb (threshDb));
    const float thR = draggingThresh ? 6.0f : (hoveringPlot ? 5.0f : 4.2f);
    if (draggingThresh || hoveringPlot)
    {
        g.setColour (sec.withAlpha (0.28f));
        g.fillEllipse (thPt.x - thR * 1.9f, thPt.y - thR * 1.9f, thR * 3.8f, thR * 3.8f);
    }
    g.setColour (sec);
    g.drawEllipse (thPt.x - thR, thPt.y - thR, thR * 2.0f, thR * 2.0f, draggingThresh ? 2.0f : 1.4f);

    // Point lumineux de niveau en direct (lissé balistiquement -> fluide, zéro jitter !)
    const auto livePt = dbToPt (curveBallDb, evalOutDb (curveBallDb));
    g.setColour (pri.withAlpha (0.38f));
    g.fillEllipse (livePt.x - 8.5f, livePt.y - 8.5f, 17.0f, 17.0f);
    g.setColour (pri);
    g.fillEllipse (livePt.x - 3.8f, livePt.y - 3.8f, 7.6f, 7.6f);
    g.setColour (core);
    g.fillEllipse (livePt.x - 1.6f, livePt.y - 1.6f, 3.2f, 3.2f);
}

void MeowCompCrtScreen::paint (juce::Graphics& g)
{
    g.fillAll (MeowTheme::gunpowderMid);
    const auto glass = MeowDraw::drawCrtFrame (g, getLocalBounds());
    const auto plot  = getPlotArea();
    const auto hud   = getHudArea();

    const bool  active   = processor.apvts.getRawParameterValue (CompParamIDs::compIn)->load() > 0.5f;
    const int   style    = (int) processor.apvts.getRawParameterValue (CompParamIDs::compStyle)->load();
    const float threshDb = processor.apvts.getRawParameterValue (CompParamIDs::compThresh)->load();
    const float ratio    = processor.apvts.getRawParameterValue (CompParamIDs::compRatio)->load();
    const float mixPct   = processor.apvts.getRawParameterValue (CompParamIDs::compMix)->load();
    const juce::String styleName = CompParamIDs::styleChoices[juce::jlimit (0, 5, style)].toUpperCase();

    const juce::Colour pri       = MeowTheme::primary();
    const juce::Colour priBright = MeowTheme::primaryBright();
    const juce::Colour sec       = MeowTheme::secondary();
    const juce::Colour secHot    = MeowTheme::secondaryHot();

    {
        auto header = glass.withHeight (20.0f).reduced (10.0f, 2.0f);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::bold));
        g.setColour (active ? priBright : MeowTheme::silkMuted);
        g.drawText (active ? "ENGAGED" : "BYPASSED", header.toNearestInt(), juce::Justification::centredLeft, false);

        g.setColour (MeowTheme::silkText.withAlpha (0.90f));
        g.drawText ("DYNAMICS // " + styleName, header.toNearestInt(), juce::Justification::centred, false);

        // Sélecteur d'échelle cliquable (12 dB par défaut = graduations de 3 en 3 dB !)
        const auto scBox = getScaleBadgeArea();
        g.setColour (hoveringScale ? pri.withAlpha (0.24f) : juce::Colour (0xff121319));
        g.fillRoundedRectangle (scBox, 3.5f);
        g.setColour (hoveringScale ? priBright.withAlpha (0.85f) : MeowTheme::hairlineBright);
        g.drawRoundedRectangle (scBox, 3.5f, 0.9f);
        g.setColour (hoveringScale ? MeowTheme::traceCore() : MeowTheme::silkBright);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.8f, juce::Font::bold));
        g.drawText (juce::String (juce::roundToInt (getScaleRangeDb())) + " dB v",
                    scBox.toNearestInt(), juce::Justification::centred, false);

        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::bold));
        g.setColour (liveGrDb > 0.2f ? sec : MeowTheme::silkMuted);
        g.drawText (liveGrDb > 0.05f ? ("GR -" + juce::String (liveGrDb, 1) + " dB") : "GR 0.0 dB",
                    header.toNearestInt(), juce::Justification::centredRight, false);
    }

    if (viewMode == ViewMode::History)
        drawScrollGraph (g, plot, threshDb, active);
    else if (viewMode == ViewMode::Curve)
        drawTransferCurve (g, plot, threshDb, ratio, style, active);
    else
    {
        auto leftZone  = plot.withWidth (plot.getWidth() * 0.67f).withTrimmedRight (6.0f);
        auto rightZone = plot.withTrimmedLeft (plot.getWidth() * 0.67f + 4.0f);
        drawScrollGraph   (g, leftZone, threshDb, active);
        drawTransferCurve (g, rightZone, threshDb, ratio, style, active);
    }

    {
        const juce::String ratioTxt = (ratio >= 95.0f) ? "INF:1"
                                    : (ratio >= 10.0f ? juce::String (ratio, 0) + ":1" : juce::String (ratio, 1) + ":1");
        const juce::String grTxt    = (liveGrDb > 0.05f) ? ("-" + juce::String (liveGrDb, 1) + " dB") : "0.0 dB";

        const std::array<std::pair<juce::String, juce::String>, 5> cells {{
            { "STYLE",  styleName },
            { "THRESH", juce::String (threshDb, 1) + " dB" },
            { "RATIO",  ratioTxt },
            { "GR",     grTxt },
            { "MIX",    juce::String (juce::roundToInt (mixPct)) + "%" }
        }};

        const float gap = 5.0f;
        const float cellW = (hud.getWidth() - gap * 4.0f) / 5.0f;
        for (int i = 0; i < 5; ++i)
        {
            auto c = juce::Rectangle<float> (hud.getX() + (float) i * (cellW + gap), hud.getY(), cellW, hud.getHeight());
            const bool hi = (i == 3 && liveGrDb > 0.2f);
            g.setColour (i == 3 ? MeowTheme::hudAccentBg() : MeowTheme::hudCellDark);
            g.fillRoundedRectangle (c, 3.0f);
            g.setColour (hi ? pri.withAlpha (0.58f) : MeowTheme::hairline);
            g.drawRoundedRectangle (c, 3.0f, 0.8f);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 8.6f, juce::Font::plain));
            g.setColour (MeowTheme::silkMuted);
            g.drawText (cells[(size_t) i].first, c.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredLeft, false);

            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::bold));
            g.setColour (i == 3 ? secHot : MeowTheme::silkBright);
            g.drawText (cells[(size_t) i].second, c.reduced (6.0f, 0.0f).toNearestInt(), juce::Justification::centredRight, false);
        }
    }

    MeowDraw::drawCrtOverlay (g, glass);
}

//==============================================================================
// 2) PRESETS D'USINE PRO ORGANISÉS PAR DOSSIERS POUR MEOW COMP
//==============================================================================
std::vector<MeowFactoryPreset> MeowCompMainView::createFactoryPresets()
{
    return {
        // --- INIT ---
        { "Init", "Init (Clean)", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClean },
            { CompParamIDs::compThresh, -16.0f }, { CompParamIDs::compRatio, 3.0f },
            { CompParamIDs::compAttack, 10.0f },  { CompParamIDs::compRelease, 100.0f },
            { CompParamIDs::compMix, 100.0f }
        }},

        // --- VOCALS ---
        { "Vocals", "Vocal Opto Smooth", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleOpto },
            { CompParamIDs::compThresh, -20.0f }, { CompParamIDs::compRatio, 3.5f },
            { CompParamIDs::compAttack, 18.0f },  { CompParamIDs::compRelease, 180.0f },
            { CompParamIDs::compMakeup, 3.0f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Vocals", "Pop Lead Vocal Lock", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClassic },
            { CompParamIDs::compThresh, -22.0f }, { CompParamIDs::compRatio, 4.5f },
            { CompParamIDs::compAttack, 5.0f },   { CompParamIDs::compRelease, 85.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 120.0f },
            { CompParamIDs::compMakeup, 4.0f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Vocals", "Aggressive Rap Vocal", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StylePunch },
            { CompParamIDs::compThresh, -24.0f }, { CompParamIDs::compRatio, 6.5f },
            { CompParamIDs::compAttack, 2.5f },   { CompParamIDs::compRelease, 55.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 140.0f },
            { CompParamIDs::compMakeup, 5.0f },   { CompParamIDs::compMix, 85.0f }
        }},
        { "Vocals", "Backing Vocal Leveler", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleOpto },
            { CompParamIDs::compThresh, -24.0f }, { CompParamIDs::compRatio, 5.0f },
            { CompParamIDs::compAttack, 12.0f },  { CompParamIDs::compRelease, 220.0f },
            { CompParamIDs::compMakeup, 3.5f },   { CompParamIDs::compMix, 100.0f }
        }},

        // --- DRUMS ---
        { "Drums", "Drum Smash Parallel", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StylePunch },
            { CompParamIDs::compThresh, -26.0f }, { CompParamIDs::compRatio, 8.0f },
            { CompParamIDs::compAttack, 6.0f },   { CompParamIDs::compRelease, 75.0f },
            { CompParamIDs::compMakeup, 6.0f },   { CompParamIDs::compMix, 40.0f }
        }},
        { "Drums", "Drum Bus Glue", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClassic },
            { CompParamIDs::compThresh, -16.0f }, { CompParamIDs::compRatio, 4.0f },
            { CompParamIDs::compAttack, 22.0f },  { CompParamIDs::compRelease, 95.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 95.0f },
            { CompParamIDs::compMakeup, 2.5f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Drums", "Kick Punch & Weight", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StylePunch },
            { CompParamIDs::compThresh, -18.0f }, { CompParamIDs::compRatio, 5.0f },
            { CompParamIDs::compAttack, 24.0f },  { CompParamIDs::compRelease, 70.0f },
            { CompParamIDs::compMakeup, 3.0f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Drums", "Snare Snap", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StylePunch },
            { CompParamIDs::compThresh, -19.0f }, { CompParamIDs::compRatio, 4.5f },
            { CompParamIDs::compAttack, 16.0f },  { CompParamIDs::compRelease, 65.0f },
            { CompParamIDs::compMakeup, 3.0f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Drums", "Room Crush", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StylePumping },
            { CompParamIDs::compThresh, -30.0f }, { CompParamIDs::compRatio, 12.0f },
            { CompParamIDs::compAttack, 2.0f },   { CompParamIDs::compRelease, 110.0f },
            { CompParamIDs::compMakeup, 8.0f },   { CompParamIDs::compMix, 65.0f }
        }},

        // --- BASS ---
        { "Bass", "Bass Lock", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClassic },
            { CompParamIDs::compThresh, -18.0f }, { CompParamIDs::compRatio, 5.0f },
            { CompParamIDs::compAttack, 8.0f },   { CompParamIDs::compRelease, 95.0f },
            { CompParamIDs::compMakeup, 2.5f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Bass", "Sub 808 Solid", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClean },
            { CompParamIDs::compThresh, -20.0f }, { CompParamIDs::compRatio, 6.0f },
            { CompParamIDs::compAttack, 14.0f },  { CompParamIDs::compRelease, 130.0f },
            { CompParamIDs::compMakeup, 3.0f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Bass", "Slap Bass Control", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StylePunch },
            { CompParamIDs::compThresh, -19.0f }, { CompParamIDs::compRatio, 6.5f },
            { CompParamIDs::compAttack, 4.0f },   { CompParamIDs::compRelease, 60.0f },
            { CompParamIDs::compMakeup, 3.5f },   { CompParamIDs::compMix, 90.0f }
        }},

        // --- GUITAR ---
        { "Guitar", "Acoustic Guitar Smooth", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleOpto },
            { CompParamIDs::compThresh, -19.0f }, { CompParamIDs::compRatio, 3.2f },
            { CompParamIDs::compAttack, 15.0f },  { CompParamIDs::compRelease, 140.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 110.0f },
            { CompParamIDs::compMakeup, 2.2f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Guitar", "Clean Electric Sustain", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClassic },
            { CompParamIDs::compThresh, -23.0f }, { CompParamIDs::compRatio, 4.5f },
            { CompParamIDs::compAttack, 10.0f },  { CompParamIDs::compRelease, 160.0f },
            { CompParamIDs::compMakeup, 4.0f },   { CompParamIDs::compMix, 85.0f }
        }},
        { "Guitar", "Heavy Rhythm Tight", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StylePunch },
            { CompParamIDs::compThresh, -16.0f }, { CompParamIDs::compRatio, 3.8f },
            { CompParamIDs::compAttack, 18.0f },  { CompParamIDs::compRelease, 80.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 160.0f },
            { CompParamIDs::compMakeup, 1.8f },   { CompParamIDs::compMix, 100.0f }
        }},

        // --- KEYS & SYNTH ---
        { "Keys & Synth", "Piano Gentle Polish", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleOpto },
            { CompParamIDs::compThresh, -17.0f }, { CompParamIDs::compRatio, 2.4f },
            { CompParamIDs::compAttack, 22.0f },  { CompParamIDs::compRelease, 200.0f },
            { CompParamIDs::compMakeup, 1.5f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Keys & Synth", "Synth Pad Leveler", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClean },
            { CompParamIDs::compThresh, -21.0f }, { CompParamIDs::compRatio, 3.0f },
            { CompParamIDs::compAttack, 30.0f },  { CompParamIDs::compRelease, 260.0f },
            { CompParamIDs::compMakeup, 2.5f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Keys & Synth", "Synth Lead Push", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClassic },
            { CompParamIDs::compThresh, -18.0f }, { CompParamIDs::compRatio, 4.0f },
            { CompParamIDs::compAttack, 7.0f },   { CompParamIDs::compRelease, 90.0f },
            { CompParamIDs::compMakeup, 3.0f },   { CompParamIDs::compMix, 100.0f }
        }},

        // --- MIX BUS ---
        { "Mix Bus", "SSL Mix Bus Glue", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClassic },
            { CompParamIDs::compThresh, -14.0f }, { CompParamIDs::compRatio, 2.5f },
            { CompParamIDs::compAttack, 15.0f },  { CompParamIDs::compRelease, 120.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 80.0f },
            { CompParamIDs::compMakeup, 1.5f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Mix Bus", "EDM Bus Pump", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StylePumping },
            { CompParamIDs::compThresh, -22.0f }, { CompParamIDs::compRatio, 6.0f },
            { CompParamIDs::compAttack, 3.0f },   { CompParamIDs::compRelease, 85.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 120.0f },
            { CompParamIDs::compMakeup, 3.5f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Mix Bus", "Parallel Thickener", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClassic },
            { CompParamIDs::compThresh, -26.0f }, { CompParamIDs::compRatio, 6.0f },
            { CompParamIDs::compAttack, 10.0f },  { CompParamIDs::compRelease, 100.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 100.0f },
            { CompParamIDs::compMakeup, 5.0f },   { CompParamIDs::compMix, 30.0f }
        }},

        // --- MASTERING ---
        { "Mastering", "Master Transparent", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleMastering },
            { CompParamIDs::compThresh, -12.0f }, { CompParamIDs::compRatio, 1.8f },
            { CompParamIDs::compAttack, 25.0f },  { CompParamIDs::compRelease, 160.0f },
            { CompParamIDs::compMakeup, 1.0f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Mastering", "Master Glue & Warmth", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleOpto },
            { CompParamIDs::compThresh, -13.0f }, { CompParamIDs::compRatio, 1.6f },
            { CompParamIDs::compAttack, 30.0f },  { CompParamIDs::compRelease, 190.0f },
            { CompParamIDs::scHpfOn, 1.0f },      { CompParamIDs::scHpfFreq, 70.0f },
            { CompParamIDs::compMakeup, 1.2f },   { CompParamIDs::compMix, 100.0f }
        }},
        { "Mastering", "Master Peak Limiter", {
            { CompParamIDs::compStyle, (float) CompParamIDs::StyleClean },
            { CompParamIDs::compThresh, -8.0f },  { CompParamIDs::compRatio, 100.0f },
            { CompParamIDs::compAttack, 0.5f },   { CompParamIDs::compRelease, 65.0f },
            { CompParamIDs::compMakeup, 2.0f },   { CompParamIDs::compMix, 100.0f }
        }}
    };
}

//==============================================================================
// 2.5) INFOBULLES INTERACTIVES FAÇON FABFILTER DE MEOW COMP
//==============================================================================
std::vector<MeowTutorialStep> MeowCompMainView::createTutorialSteps()
{
    auto u8 = [] (const char* s) { return juce::String::fromUTF8 (s); };
    return {
        { u8 ("PRESETS"),          u8 ("Voici des presets pour démarrer, mais utilisez déjà vos oreilles avant !"), [this] { return presetBar.getBounds(); } },
        { u8 ("Échelle dB"),       u8 ("Clique (ou molette) pour changer l'échelle d'affichage en dB (de 3 en 3 dB par défaut)."), [this] { return crtScreen.getScaleBadgeBoundsInParent().expanded (2, 2); } },
        { u8 ("Écran Dynamique"),  u8 ("Affiche la réduction de gain et la courbe en direct. Glisse dessus pour ajuster le seuil (Shift = précis)."), [this] { return crtScreen.getBounds(); } },
        { u8 ("ACTIVE"),           u8 ("Engage ou coupe la compression (sans clic) pour comparer ton son avant/après."), [this] { return activeBtn.getBounds(); } },
        { u8 ("LOOKAHEAD (5 ms)"), u8 ("Anticipe les pics 5 ms en avance pour attraper les transitoires les plus rapides sans distorsion."), [this] { return lookaheadBtn.getBounds(); } },
        { u8 ("OVERSAMPLING"),     u8 ("Suréchantillonnage 2x / 4x : supprime l'aliasing en compression agressive ou saturée."), [this] { return osBadge.getBounds(); } },
        { u8 ("Vues d'affichage"), u8 ("Bascule entre vue partagée (SPLIT), historique défilant (HISTORY) ou courbe de transfert (CURVE)."), [this] { return splitBtn.getBounds().getUnion (curveBtn.getBounds()); } },
        { u8 ("THRESHOLD"),        u8 ("Niveau à partir duquel le compresseur agit. Plus il est bas, plus le son est compressé."), [this] { return threshKnob.getBounds().expanded (6, 12); } },
        { u8 ("Mètres GR & OUT"),  u8 ("GR indique combien de dB sont retirés en direct ; OUT affiche le niveau de sortie stéréo."), [this] { return grMeter.getBounds().getUnion (outputMeter.getBounds()).expanded (4, 14); } },
        { u8 ("CHARACTER"),        u8 ("Choisit le caractère de compression : Clean, Classic, Opto, Punch, Mastering ou Pumping."), [this] { return characterPanelArea; } },
        { u8 ("RATIO"),            u8 ("Intensité de la compression au-dessus du seuil (de 1:1 transparent jusqu'à INF:1 limiteur)."), [this] { return ratioKnob.getBounds().expanded (4, 14); } },
        { u8 ("ATTACK"),           u8 ("Vitesse de déclenchement : rapide = bloque les pics, lente = laisse passer le punch."), [this] { return attackKnob.getBounds().expanded (4, 14); } },
        { u8 ("RELEASE"),          u8 ("Temps que met le compresseur à relâcher le son une fois repassé sous le seuil."), [this] { return releaseKnob.getBounds().expanded (4, 14); } },
        { u8 ("MAKEUP"),           u8 ("Compense la baisse de volume causée par la compression (0 à +24 dB)."), [this] { return makeupKnob.getBounds().expanded (4, 14); } },
        { u8 ("SC HPF"),           u8 ("Filtre coupe-bas interne sur la détection (20 Hz - 20 kHz) : évite que les graves fassent pomper le mix."), [this] { return scHpfFreqKnob.getBounds().expanded (4, 14); } },
        { u8 ("SC HPF ON/OFF"),    u8 ("Active ou désactive le filtre coupe-bas de la détection sidechain."), [this] { return scHpfBtn.getBounds().expanded (2, 2); } },
        { u8 ("MIX (Parallèle)"),  u8 ("Dose entre le signal brut (0%) et le signal compressé (100%) pour une compression parallèle."), [this] { return mixKnob.getBounds().expanded (4, 14); } },
        { u8 ("OUTPUT"),           u8 ("Volume de sortie final du plugin (-24 à +12 dB, double-clic = 0 dB)."), [this] { return outputKnob.getBounds().expanded (4, 14); } },
        { u8 ("Aide Interactive"), u8 ("Clique sur le chat pour activer ou désactiver les infobulles au survol."), [this] { return catBtn.getBounds(); } }
    };
}

//==============================================================================
// 3) VUE PRINCIPALE MEOW COMP (GUNPOWDER PRO v3)
//==============================================================================
MeowCompMainView::MeowCompMainView (MeowCompAudioProcessor& p)
    : audioProcessor (p),
      presetManager (p.apvts, "MEOW COMP", createFactoryPresets()),
      presetBrowser (presetManager),
      presetBar (presetManager, presetBrowser),
      crtScreen (p),
      characterDial (p.apvts, CompParamIDs::compStyle, CompParamIDs::styleChoices),
      osBadge (p.apvts, CompParamIDs::oversampling, CompParamIDs::osChoices),
      tutorialOverlay ("MeowComp",
                       juce::String::fromUTF8 ("Bienvenue dans MEOW COMP"),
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
        characterDial.repaint();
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
    addAndMakeVisible (activeBtn);
    addAndMakeVisible (themeBtn);
    addAndMakeVisible (lookaheadBtn);

    splitBtn  .onClick = [this] { setViewMode (MeowCompCrtScreen::ViewMode::Split);   };
    historyBtn.onClick = [this] { setViewMode (MeowCompCrtScreen::ViewMode::History); };
    curveBtn  .onClick = [this] { setViewMode (MeowCompCrtScreen::ViewMode::Curve);   };
    addAndMakeVisible (splitBtn);
    addAndMakeVisible (historyBtn);
    addAndMakeVisible (curveBtn);
    addAndMakeVisible (scHpfBtn);

    // Écran moderne + panneau Threshold / Meters
    addAndMakeVisible (crtScreen);
    setupKnob (threshKnob, 0, -16.0, false, 1, 185); // HeroWheel 3D
    addAndMakeVisible (grMeter);
    addAndMakeVisible (outputMeter);

    // Panneau bas gauche : gros sélecteur CHARACTER
    addAndMakeVisible (characterDial);

    // Panneau bas droite :
    // MAKEUP & OUTPUT utilisent le NOUVEAU design Gain Studio cannelé 3D (knobStyle = 3) !
    setupKnob (ratioKnob,     0,   4.0, false, 0, 175);
    setupKnob (attackKnob,    1,  10.0, false, 0, 175);
    setupKnob (releaseKnob,   1, 100.0, false, 0, 175);
    setupKnob (makeupKnob,    0,   0.0, false, 3, 175); // Nouveau Gain Studio 3D !
    setupKnob (scHpfFreqKnob, 1,  80.0, false, 2, 240); // Plage 20 Hz - 20 kHz douce !
    setupKnob (mixKnob,       0, 100.0, false, 2, 165);
    setupKnob (outputKnob,    1,   0.0, true,  3, 185); // Nouveau Gain Studio 3D !

    addChildComponent (presetBrowser);

    addAndMakeVisible (osBadge);
    tutorialOverlay.onActiveChanged = [this] (bool on) { catBtn.setActive (on); };
    tutorialOverlay.isSuppressed    = [this] { return presetBrowser.isVisible(); };
    catBtn.onClick = [this] { tutorialOverlay.toggleHelp(); };
    addAndMakeVisible (catBtn);
    addChildComponent (tutorialOverlay);

    // Attachments APVTS
    compInAtt    = std::make_unique<ButtonAtt> (audioProcessor.apvts, CompParamIDs::compIn,      activeBtn);
    scHpfOnAtt   = std::make_unique<ButtonAtt> (audioProcessor.apvts, CompParamIDs::scHpfOn,     scHpfBtn);
    lookaheadAtt = std::make_unique<ButtonAtt> (audioProcessor.apvts, CompParamIDs::lookaheadOn, lookaheadBtn);
    threshAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, CompParamIDs::compThresh,  threshKnob);
    ratioAtt     = std::make_unique<SliderAtt> (audioProcessor.apvts, CompParamIDs::compRatio,   ratioKnob);
    attackAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, CompParamIDs::compAttack,  attackKnob);
    releaseAtt   = std::make_unique<SliderAtt> (audioProcessor.apvts, CompParamIDs::compRelease, releaseKnob);
    makeupAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, CompParamIDs::compMakeup,  makeupKnob);
    mixAtt       = std::make_unique<SliderAtt> (audioProcessor.apvts, CompParamIDs::compMix,     mixKnob);
    scHpfFreqAtt = std::make_unique<SliderAtt> (audioProcessor.apvts, CompParamIDs::scHpfFreq,   scHpfFreqKnob);
    outputAtt    = std::make_unique<SliderAtt> (audioProcessor.apvts, CompParamIDs::outputGain,  outputKnob);

    setViewMode (MeowCompCrtScreen::ViewMode::Split);

    startTimerHz (60);
}

MeowCompMainView::~MeowCompMainView()
{
    stopTimer();
    MeowThemeManager::getInstance().removeListener (&themeListener);
    setLookAndFeel (nullptr);
}

void MeowCompMainView::setupKnob (juce::Slider& s, int accentRole, double defaultVal, bool bipolar, int knobStyle, int dragSensitivity)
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

void MeowCompMainView::setViewMode (MeowCompCrtScreen::ViewMode m)
{
    splitBtn  .setToggleState (m == MeowCompCrtScreen::ViewMode::Split,   juce::dontSendNotification);
    historyBtn.setToggleState (m == MeowCompCrtScreen::ViewMode::History, juce::dontSendNotification);
    curveBtn  .setToggleState (m == MeowCompCrtScreen::ViewMode::Curve,   juce::dontSendNotification);
    crtScreen.setViewMode (m);
}

void MeowCompMainView::timerCallback()
{
    const bool hpfActive = audioProcessor.apvts.getRawParameterValue (CompParamIDs::scHpfOn)->load() > 0.5f;
    if (scHpfFreqKnob.isEnabled() != hpfActive)
    {
        scHpfFreqKnob.setEnabled (hpfActive);
        repaint (dynamicsPanelArea);
    }

    // Mise à jour immédiate du texte en bas à gauche & du badge Oversampling
    const int curStyle = (int) audioProcessor.apvts.getRawParameterValue (CompParamIDs::compStyle)->load();
    if (curStyle != lastFooterStyle)
    {
        lastFooterStyle = curStyle;
        repaint (footerArea);
    }

    const int curOs = (int) audioProcessor.apvts.getRawParameterValue (CompParamIDs::oversampling)->load();
    if (curOs != lastOsMode)
    {
        lastOsMode = curOs;
        osBadge.repaint();
    }

    const float smoothIn = audioProcessor.getSmoothedInputDb();
    const float smoothGr = audioProcessor.getSmoothedGrDb();
    const auto  blkCnt   = audioProcessor.getAudioBlockCounter();
    const float outL     = audioProcessor.consumeOutputPeak (0);
    const float outR     = audioProcessor.consumeOutputPeak (1);

    const bool screenWasIdle = crtScreen.isIdle();
    const bool grWasIdle     = grMeter.isIdle();
    const bool outWasIdle    = outputMeter.isIdle();

    crtScreen.pushFrame (smoothIn, smoothGr, blkCnt);
    grMeter.setGainReductionDb (smoothGr);
    outputMeter.setLevels (outL, outR);

    // Détecte si un paramètre visible sur l'écran a changé (pour repeindre même à l'arrêt)
    const float paramHash = audioProcessor.apvts.getRawParameterValue (CompParamIDs::compThresh)->load()
                          + audioProcessor.apvts.getRawParameterValue (CompParamIDs::compRatio)->load() * 3.1f
                          + audioProcessor.apvts.getRawParameterValue (CompParamIDs::compMix)->load() * 0.13f
                          + (float) curStyle * 17.0f
                          + (audioProcessor.apvts.getRawParameterValue (CompParamIDs::compIn)->load() > 0.5f ? 1000.0f : 0.0f);
    const bool paramsChanged = (paramHash != lastUiParamHash);
    lastUiParamHash = paramHash;

    // 0 % CPU graphique à l'arrêt : on ne repeint que si actif, en transition ou modifié !
    if (! grWasIdle || ! grMeter.isIdle())
        grMeter.repaint();
    if (! outWasIdle || ! outputMeter.isIdle())
        outputMeter.repaint();
    if (paramsChanged || ! screenWasIdle || ! crtScreen.isIdle())
        crtScreen.repaint();
}

//==============================================================================
void MeowCompMainView::resized()
{
    presetBrowser.setBounds (getLocalBounds());
    tutorialOverlay.setBounds (getLocalBounds());

    auto area = getLocalBounds();
    footerArea = area.removeFromBottom (38);
    catBtn .setBounds (footerArea.getRight() - 56, footerArea.getY() + 3, 36, footerArea.getHeight() - 6);
    osBadge.setBounds (catBtn.getX() - 84, footerArea.getCentreY() - 11, 74, 22);

    auto body = area.reduced (16, 10);

    // 1) Barre supérieure + LOOKAHEAD 5 ms + Bouton Thème spectre
    auto topBar = body.removeFromTop (36);
    presetBar.setBounds (topBar.removeFromLeft (306).reduced (0, 2));
    topBar.removeFromLeft (8);
    activeBtn.setBounds (topBar.removeFromLeft (88).reduced (0, 2));
    topBar.removeFromLeft (8);
    themeBtn .setBounds (topBar.removeFromLeft (44).withSizeKeepingCentre (44, 24));
    topBar.removeFromLeft (10);
    lookaheadBtn.setBounds (topBar.removeFromLeft (112).reduced (0, 2));

    curveBtn  .setBounds (topBar.removeFromRight (90).reduced (0, 2));
    topBar.removeFromRight (6);
    historyBtn.setBounds (topBar.removeFromRight (98).reduced (0, 2));
    topBar.removeFromRight (6);
    splitBtn  .setBounds (topBar.removeFromRight (86).reduced (0, 2));

    body.removeFromTop (10);

    // 2) Zone haute : Grand Écran moderne + Panneau Threshold & Meters
    auto upperDeck = body.removeFromTop (286);
    threshPanelArea = upperDeck.removeFromRight (206);
    upperDeck.removeFromRight (12);
    crtScreen.setBounds (upperDeck);

    auto tIn = threshPanelArea.reduced (10, 12);
    auto metersCol = tIn.removeFromRight (38);
    auto mInner = metersCol.withTrimmedTop (18).withTrimmedBottom (4);
    grMeter    .setBounds (mInner.removeFromLeft (14).reduced (1, 0));
    mInner.removeFromLeft (4);
    outputMeter.setBounds (mInner.removeFromLeft (18).reduced (1, 0));
    tIn.removeFromRight (6);
    threshKnob.setBounds (tIn.withTrimmedTop (24).withSizeKeepingCentre (134, 142));

    body.removeFromTop (12);

    // 3) Zone basse : CHARACTER (gauche) + DYNAMICS & MIX (droite)
    characterPanelArea = body.removeFromLeft (378);
    body.removeFromLeft (12);
    dynamicsPanelArea  = body;

    characterDial.setBounds (characterPanelArea.withTrimmedTop (24).reduced (8, 6));

    auto dIn = dynamicsPanelArea.withTrimmedTop (32).reduced (10, 6);
    auto row1 = dIn.removeFromTop (96);
    const int w4 = row1.getWidth() / 4;
    ratioKnob  .setBounds (row1.removeFromLeft (w4).withSizeKeepingCentre (90, 94));
    attackKnob .setBounds (row1.removeFromLeft (w4).withSizeKeepingCentre (90, 94));
    releaseKnob.setBounds (row1.removeFromLeft (w4).withSizeKeepingCentre (90, 94));
    makeupKnob .setBounds (row1.withSizeKeepingCentre (92, 96));

    dIn.removeFromTop (18);
    auto row2 = dIn;
    const int w3 = row2.getWidth() / 3;
    auto scSlot  = row2.removeFromLeft (w3);
    auto scBounds = scSlot.withSizeKeepingCentre (78, 80).translated (-16, 0);
    scHpfFreqKnob.setBounds (scBounds);
    // Petit bouton ON/OFF 3D positionné proprement en bas à droite du potard SC HPF !
    scHpfBtn     .setBounds (scBounds.getRight() + 2, scBounds.getBottom() - 26, 42, 22);
    mixKnob      .setBounds (row2.removeFromLeft (w3).withSizeKeepingCentre (78, 80));
    outputKnob   .setBounds (row2.withSizeKeepingCentre (84, 86));

    if (! tutorialChecked && getWidth() > 0 && getHeight() > 0)
    {
        tutorialChecked = true;
        tutorialOverlay.startIfFirstLaunch();
    }
}

//==============================================================================
void MeowCompMainView::paint (juce::Graphics& g)
{
    MeowDraw::drawGunpowderChassisFast (g, getWidth(), getHeight());

    MeowDraw::drawScrew (g, 10.0f, 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, 10.0f);
    MeowDraw::drawScrew (g, 10.0f, (float) getHeight() - 10.0f);
    MeowDraw::drawScrew (g, (float) getWidth() - 10.0f, (float) getHeight() - 10.0f);

    MeowDraw::drawRecessedPanel (g, threshPanelArea);
    MeowDraw::drawRecessedPanel (g, characterPanelArea);
    MeowDraw::drawRecessedPanel (g, dynamicsPanelArea);

    MeowDraw::drawSectionHeader (g, threshPanelArea.withHeight (22).reduced (8, 3),    "THRESHOLD");
    MeowDraw::drawSectionHeader (g, characterPanelArea.withHeight (22).reduced (8, 3), "CHARACTER");
    MeowDraw::drawSectionHeader (g, dynamicsPanelArea.withHeight (22).reduced (8, 3),  "DYNAMICS & MIX");

    MeowDraw::drawKnobLabel (g, threshKnob,    "LEVEL",   true);
    MeowDraw::drawKnobLabel (g, ratioKnob,     "RATIO",   true);
    MeowDraw::drawKnobLabel (g, attackKnob,    "ATTACK",  true);
    MeowDraw::drawKnobLabel (g, releaseKnob,   "RELEASE", true);
    MeowDraw::drawKnobLabel (g, makeupKnob,    "MAKEUP",  true);
    MeowDraw::drawKnobLabel (g, scHpfFreqKnob, "SC HPF",  true);
    MeowDraw::drawKnobLabel (g, mixKnob,       "MIX",     true);
    MeowDraw::drawKnobLabel (g, outputKnob,    "OUTPUT",  true);

    g.setColour (MeowTheme::silkMuted);
    g.setFont (juce::FontOptions (8.2f, juce::Font::bold));
    g.drawText ("GR",  grMeter.getX() - 4,     grMeter.getY() - 13,     grMeter.getWidth() + 8,     12, juce::Justification::centred);
    g.drawText ("OUT", outputMeter.getX() - 4, outputMeter.getY() - 13, outputMeter.getWidth() + 8, 12, juce::Justification::centred);

    const int style = (int) audioProcessor.apvts.getRawParameterValue (CompParamIDs::compStyle)->load();
    MeowDraw::drawCenteredFooter (g, footerArea,
                                  "CHARACTER: " + CompParamIDs::styleChoices[juce::jlimit (0, 5, style)].toUpperCase(),
                                  "MEOW COMP",
                                  false);
}
