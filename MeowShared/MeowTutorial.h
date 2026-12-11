/*
  ==============================================================================

    MeowTutorial.h  —  AIDE INTERACTIVE FAÇON FABFILTER ("INTERACTIVE HELP HINTS")

    Fonctionnement ultra-léger et élégant :
      - À la toute première ouverture du plugin, une petite carte de bienvenue
        centrée s'affiche avec un bouton "MEOW" : il faut cliquer dessus pour
        commencer à utiliser le plugin.
      - Une fois lancée, l'aide interactive au survol reste active SANS bloquer
        les clics : survole n'importe quel contrôle pour afficher sa mini-bulle
        (titre + courte phrase simple, zéro bloc en 3 points).
      - Se masque automatiquement pendant un clic/glisser pour ne jamais gêner.
      - Clique sur le petit chat lumineux en bas à droite pour activer / désactiver
        les infobulles à tout moment.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "MeowUi.h"
#include <functional>
#include <limits>
#include <vector>

//==============================================================================
struct MeowHelpHint
{
    juce::String title;        // Nom court du contrôle
    juce::String description;  // Toute petite présentation simple (1-2 lignes)
    std::function<juce::Rectangle<int>()> getTargetBounds; // Zone du contrôle
};

using MeowTutorialStep = MeowHelpHint;

//==============================================================================
class MeowTutorialOverlay  : public juce::Component,
                             private juce::Timer
{
public:
    MeowTutorialOverlay (const juce::String& pluginKeyName,
                         const juce::String& introTitleText,
                         const juce::String& introDescText,
                         std::vector<MeowHelpHint> helpHints)
        : pluginKey (pluginKeyName),
          introTitle (introTitleText),
          introDesc (introDescText),
          hints (std::move (helpHints))
    {
        setInterceptsMouseClicks (false, false);
        setWantsKeyboardFocus (false);

        meowBtn.onClick = [this] { dismissWelcome(); };
        addChildComponent (meowBtn);

        setVisible (false);
    }

    ~MeowTutorialOverlay() override { stopTimer(); }

    std::function<void (bool)> onActiveChanged;
    std::function<bool()>      isSuppressed;

    bool isHelpActive() const noexcept { return helpActive; }

    // Au tout premier lancement du plugin : affiche la carte de bienvenue centrée (bouton MEOW requis)
    void startIfFirstLaunch()
    {
        if (! hasBeenSeenOnDisk())
            showWelcomeModal();
    }

    // Bascule ON / OFF les infobulles au clic sur le petit chat
    void toggleHelp()
    {
        if (showingWelcome)
            dismissWelcome();
        else
            setHelpActive (! helpActive);
    }

    void showWelcomeModal()
    {
        showingWelcome = true;
        helpActive     = true;
        hoveredIdx     = -1;
        displayedIdx   = -1;
        alphaAnim      = 1.0f;

        // Bloque les clics tant que l'utilisateur n'a pas cliqué sur "MEOW"
        setInterceptsMouseClicks (true, true);
        meowBtn.setVisible (true);
        setVisible (true);
        toFront (true);
        layoutWelcomeCard();

        if (onActiveChanged)
            onActiveChanged (true);
        repaint();
    }

    void dismissWelcome()
    {
        if (! showingWelcome) return;
        showingWelcome = false;
        markSeenOnDisk();

        meowBtn.setVisible (false);
        // Redevient 100 % transparent aux clics pour utiliser tout le plugin librement !
        setInterceptsMouseClicks (false, false);

        hoveredIdx      = -1;
        displayedIdx    = -1;
        hoverStayFrames = 0;
        alphaAnim       = 0.0f;

        // L'aide interactive au survol reste active juste après avoir cliqué sur MEOW
        helpActive = true;
        setVisible (true);
        toFront (false);
        startTimerHz (30);

        if (onActiveChanged)
            onActiveChanged (true);
        repaint();
    }

    void setHelpActive (bool active)
    {
        showingWelcome = false;
        meowBtn.setVisible (false);
        setInterceptsMouseClicks (false, false);

        helpActive = active;
        if (helpActive)
        {
            hoveredIdx      = -1;
            displayedIdx    = -1;
            hoverStayFrames = 0;
            alphaAnim       = 0.0f;
            setVisible (true);
            toFront (false);
            startTimerHz (30);
        }
        else
        {
            stopTimer();
            hoveredIdx   = -1;
            displayedIdx = -1;
            alphaAnim    = 0.0f;
            setVisible (false);
        }

        if (onActiveChanged)
            onActiveChanged (helpActive);
        repaint();
    }

    void resized() override
    {
        layoutWelcomeCard();
    }

    void paint (juce::Graphics& g) override
    {
        const juce::Colour pri       = MeowTheme::primary();
        const juce::Colour priBright = MeowTheme::primaryBright();
        const juce::Colour core      = MeowTheme::traceCore();

        // 1) Carte de bienvenue centrée au 1er lancement (il faut cliquer sur le bouton MEOW)
        if (showingWelcome)
        {
            g.setColour (juce::Colours::black.withAlpha (0.56f));
            g.fillRect (getLocalBounds());

            auto r = welcomeBounds.toFloat();

            for (int i = 4; i >= 1; --i)
            {
                g.setColour (juce::Colours::black.withAlpha (0.28f));
                g.fillRoundedRectangle (r.expanded ((float) i * 2.4f).translated (0.0f, (float) i * 2.0f), 11.0f);
            }

            juce::ColourGradient cardBg (juce::Colour (0xff1d1f27), r.getX(), r.getY(),
                                         juce::Colour (0xff0e0f14), r.getX(), r.getBottom(), false);
            g.setGradientFill (cardBg);
            g.fillRoundedRectangle (r, 9.0f);

            // Filet lumineux du thème en haut
            g.setColour (pri.withAlpha (0.90f));
            g.fillRoundedRectangle (r.getX() + 18.0f, r.getY() + 1.0f, r.getWidth() - 36.0f, 2.5f, 1.2f);
            g.setColour (pri.withAlpha (0.62f));
            g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.2f);

            // Petit chat lumineux + Titre en haut de la carte
            MeowDraw::drawCatLogo (g, r.getX() + 30.0f, r.getY() + 28.0f, 22.0f, 1.35f);

            g.setColour (core);
            g.setFont (juce::FontOptions (15.0f, juce::Font::bold));
            g.drawText (introTitle,
                        juce::Rectangle<float> (r.getX() + 50.0f, r.getY() + 15.0f, r.getWidth() - 66.0f, 26.0f).toNearestInt(),
                        juce::Justification::centredLeft, true);

            g.setColour (MeowTheme::hairline);
            g.drawHorizontalLine (juce::roundToInt (r.getY() + 48.0f), r.getX() + 18.0f, r.getRight() - 18.0f);

            // Présentation simple et claire
            juce::AttributedString as;
            as.setText (introDesc);
            as.setFont (juce::FontOptions (12.0f, juce::Font::plain));
            as.setColour (MeowTheme::silkBright.withAlpha (0.94f));
            as.setJustification (juce::Justification::centred);
            as.setLineSpacing (3.0f);

            juce::TextLayout tl;
            tl.createLayout (as, r.getWidth() - 40.0f);
            tl.draw (g, juce::Rectangle<float> (r.getX() + 20.0f, r.getY() + 58.0f, r.getWidth() - 40.0f, 54.0f));
            return;
        }

        // 2) Petites infobulles au survol façon FabFilter
        if (! helpActive || alphaAnim <= 0.01f)
            return;

        if (isSuppressed && isSuppressed())
            return;

        if (displayedIdx >= 0 && displayedIdx < (int) hints.size())
        {
            const auto& h = hints[(size_t) displayedIdx];
            const auto target = getHintBounds (displayedIdx);
            if (! target.isEmpty())
            {
                g.setColour (priBright.withAlpha (0.28f * alphaAnim));
                g.drawRoundedRectangle (target.toFloat().expanded (2.0f), 5.0f, 1.25f);

                drawBubble (g, h.title, h.description, target, alphaAnim, pri, priBright);
            }
        }
    }

private:
    void layoutWelcomeCard()
    {
        if (getWidth() <= 0 || getHeight() <= 0) return;

        const int cw = juce::jmin (396, getWidth() - 40);
        const int ch = 166;
        welcomeBounds = getLocalBounds().withSizeKeepingCentre (cw, ch);

        const int btnW = 124;
        const int btnH = 32;
        meowBtn.setBounds (welcomeBounds.getCentreX() - btnW / 2,
                           welcomeBounds.getBottom() - btnH - 14,
                           btnW, btnH);
    }

    void timerCallback() override
    {
        if (showingWelcome || ! helpActive || ! isShowing())
            return;

        if (isSuppressed && isSuppressed())
        {
            if (alphaAnim > 0.0f) { alphaAnim = 0.0f; repaint(); }
            return;
        }

        const bool mouseDown   = juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown();
        const auto mPos        = getMouseXYRelative();
        const bool mouseInside = getLocalBounds().contains (mPos);

        int hit = -1;
        if (! mouseDown && mouseInside)
        {
            int bestArea = std::numeric_limits<int>::max();
            for (int i = 0; i < (int) hints.size(); ++i)
            {
                const auto r = getHintBounds (i);
                if (! r.isEmpty() && r.contains (mPos))
                {
                    const int area = r.getWidth() * r.getHeight();
                    if (area < bestArea)
                    {
                        bestArea = area;
                        hit = i;
                    }
                }
            }
        }

        if (hit != hoveredIdx)
        {
            hoveredIdx = hit;
            hoverStayFrames = 0;
        }
        else if (hit >= 0)
        {
            ++hoverStayFrames;
        }

        if (hit >= 0 && hoverStayFrames >= 3)
        {
            displayedIdx = hit;
            alphaAnim = juce::jmin (1.0f, alphaAnim + 0.22f);
            repaint();
        }
        else
        {
            if (alphaAnim > 0.0f)
            {
                alphaAnim = juce::jmax (0.0f, alphaAnim - 0.24f);
                if (alphaAnim <= 0.01f)
                    displayedIdx = -1;
                repaint();
            }
        }
    }

    juce::Rectangle<int> getHintBounds (int idx) const
    {
        if (idx < 0 || idx >= (int) hints.size()) return {};
        const auto& fn = hints[(size_t) idx].getTargetBounds;
        if (! fn) return {};
        return fn().getIntersection (getLocalBounds());
    }

    void drawBubble (juce::Graphics& g,
                     const juce::String& title,
                     const juce::String& desc,
                     const juce::Rectangle<int>& target,
                     float alpha,
                     juce::Colour pri,
                     juce::Colour priBright) const
    {
        const float maxW  = 274.0f;
        const float padX  = 11.0f;
        const float padY  = 8.0f;

        const juce::Font titleFont (juce::FontOptions (11.6f, juce::Font::bold));
        const juce::Font descFont  (juce::FontOptions (11.0f, juce::Font::plain));

        juce::AttributedString as;
        as.setText (desc);
        as.setFont (descFont);
        as.setColour (MeowTheme::silkBright.withAlpha (0.92f * alpha));
        as.setLineSpacing (2.0f);

        juce::TextLayout tl;
        tl.createLayout (as, maxW - padX * 2.0f);

        const float titleW   = juce::GlyphArrangement::getStringWidth (titleFont, title);
        const float contentW = juce::jmax (titleW + 8.0f, tl.getWidth() + 4.0f);
        const float bubbleW  = juce::jlimit (150.0f, maxW, contentW + padX * 2.0f);
        const float bubbleH  = padY * 2.0f + 16.0f + 3.0f + tl.getHeight();

        const float margin = 10.0f;
        const float gap    = 10.0f;
        float bx = 0.0f, by = 0.0f;
        enum class Side { None, Above, Below, Left, Right };
        Side side = Side::None;

        const auto tf = target.toFloat();
        const float spaceAbove = tf.getY() - margin;
        const float spaceBelow = (float) getHeight() - tf.getBottom() - margin;
        const float spaceRight = (float) getWidth() - tf.getRight() - margin;
        const float spaceLeft  = tf.getX() - margin;

        if (spaceAbove >= bubbleH + gap)
        {
            side = Side::Above;
            bx = tf.getCentreX() - bubbleW * 0.5f;
            by = tf.getY() - gap - bubbleH;
        }
        else if (spaceBelow >= bubbleH + gap)
        {
            side = Side::Below;
            bx = tf.getCentreX() - bubbleW * 0.5f;
            by = tf.getBottom() + gap;
        }
        else if (spaceRight >= bubbleW + gap)
        {
            side = Side::Right;
            bx = tf.getRight() + gap;
            by = tf.getCentreY() - bubbleH * 0.5f;
        }
        else if (spaceLeft >= bubbleW + gap)
        {
            side = Side::Left;
            bx = tf.getX() - gap - bubbleW;
            by = tf.getCentreY() - bubbleH * 0.5f;
        }
        else
        {
            side = Side::None;
            bx = tf.getCentreX() - bubbleW * 0.5f;
            by = tf.getY() + 26.0f;
        }

        bx = juce::jlimit (margin, juce::jmax (margin, (float) getWidth()  - bubbleW - margin), bx);
        by = juce::jlimit (margin, juce::jmax (margin, (float) getHeight() - bubbleH - margin), by);

        const juce::Rectangle<float> r (bx, by, bubbleW, bubbleH);

        for (int i = 3; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.20f * alpha));
            g.fillRoundedRectangle (r.expanded ((float) i * 1.8f).translated (0.0f, (float) i * 1.4f), 8.0f);
        }

        juce::ColourGradient bg (juce::Colour (0xff191b22).withAlpha (0.95f * alpha), r.getX(), r.getY(),
                                 juce::Colour (0xff0e0f14).withAlpha (0.96f * alpha), r.getX(), r.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (r, 6.5f);

        g.setColour (pri.withAlpha (0.65f * alpha));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.5f, 1.0f);

        if (side != Side::None)
        {
            juce::Path arrow;
            const float aw = 5.5f;
            if (side == Side::Above)
            {
                const float ax = juce::jlimit (r.getX() + 14.0f, r.getRight() - 14.0f, tf.getCentreX());
                arrow.addTriangle (ax - aw, r.getBottom() - 0.5f, ax + aw, r.getBottom() - 0.5f, ax, r.getBottom() + 5.5f);
            }
            else if (side == Side::Below)
            {
                const float ax = juce::jlimit (r.getX() + 14.0f, r.getRight() - 14.0f, tf.getCentreX());
                arrow.addTriangle (ax - aw, r.getY() + 0.5f, ax + aw, r.getY() + 0.5f, ax, r.getY() - 5.5f);
            }
            else if (side == Side::Right)
            {
                const float ay = juce::jlimit (r.getY() + 12.0f, r.getBottom() - 12.0f, tf.getCentreY());
                arrow.addTriangle (r.getX() + 0.5f, ay - aw, r.getX() + 0.5f, ay + aw, r.getX() - 5.5f, ay);
            }
            else if (side == Side::Left)
            {
                const float ay = juce::jlimit (r.getY() + 12.0f, r.getBottom() - 12.0f, tf.getCentreY());
                arrow.addTriangle (r.getRight() - 0.5f, ay - aw, r.getRight() - 0.5f, ay + aw, r.getRight() + 5.5f, ay);
            }
            g.setColour (juce::Colour (0xff121319).withAlpha (0.96f * alpha));
            g.fillPath (arrow);
            g.setColour (pri.withAlpha (0.65f * alpha));
            g.strokePath (arrow, juce::PathStrokeType (0.9f));
        }

        g.setColour (priBright.withAlpha (alpha));
        g.setFont (titleFont);
        g.drawText (title,
                    juce::Rectangle<float> (r.getX() + padX, r.getY() + padY - 1.0f, r.getWidth() - padX * 2.0f, 16.0f).toNearestInt(),
                    juce::Justification::centredLeft, true);

        tl.draw (g, juce::Rectangle<float> (r.getX() + padX, r.getY() + padY + 18.0f,
                                            r.getWidth() - padX * 2.0f, tl.getHeight() + 2.0f));
    }

    juce::File getSeenFlagFile() const
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("MEOW Audio")
                   .getChildFile ("help_welcome_v2_" + pluginKey + ".cfg");
    }

    bool hasBeenSeenOnDisk() const { return getSeenFlagFile().existsAsFile(); }

    void markSeenOnDisk() const
    {
        const auto f = getSeenFlagFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText ("1");
    }

    juce::String pluginKey;
    juce::String introTitle;
    juce::String introDesc;
    std::vector<MeowHelpHint> hints;

    bool  showingWelcome  = false;
    bool  helpActive      = false;
    int   hoveredIdx      = -1;
    int   displayedIdx    = -1;
    int   hoverStayFrames = 0;
    float alphaAnim       = 0.0f;

    juce::Rectangle<int> welcomeBounds;
    MeowPushButton meowBtn { "MEOW", MeowPushButton::Style::Momentary3D };
};
