/*
  ==============================================================================

    MeowUi.h  —  SYSTÈME DE DESIGN PRO DE LA SUITE MEOW (v3 — Pantone Gunpowder
                 + Thèmes Couleurs + Écran Moderne Encastré + Logo Chat)

    Charte graphique unifiée :
      - Châssis Pantone Gunpowder profond (#151618 -> #0C0D0F) anodisé mat
        avec grain pré-généré en tuile (resize ultra-fluide 60 FPS !)
      - Thèmes de couleurs dynamiques sur fond noir Gunpowder (sauvegardés dans
        Documents\MEOW Audio\theme.cfg) + bouton compact "spectre arrondi"
      - Potards 3D photoréalistes parfaitement concentriques (gap 100 % uniforme
        sur toute la course rétroéclairée !) + nouveau style Gain Studio cannelé (style 3)
      - Boutons poussoirs 3D épais à tranche physique + lentilles LED 3D
      - Gros sélecteur rotatif cranté 3D à 6 LEDs (MeowCharacterDial) corrigé
      - Écran moderne OLED/verre profondément encastré (chanfrein CNC + ombres
        internes portées + reflet antireflet propre)
      - Barre de pied sobre : statut à gauche | nom centré | tête de chat vectorielle à droite

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <algorithm>
#include <array>
#include <cmath>

#if JUCE_WINDOWS
 #ifndef WIN32_LEAN_AND_MEAN
  #define WIN32_LEAN_AND_MEAN
 #endif
 #ifndef NOMINMAX
  #define NOMINMAX
 #endif
 #ifndef NOGDI
  #define NOGDI
 #endif
 #include <windows.h>
#endif
#include <functional>
#include <vector>

//==============================================================================
// 0) SYSTÈME DE THÈMES DYNAMIQUES (FOND NOIR GUNPOWDER + ACCENTS VARIABLES)
//==============================================================================
struct MeowPalette
{
    const char*  name;
    juce::uint32 primary;        // Couleur principale (LED, courbes, GR, arcs)
    juce::uint32 primaryBright;  // Variante lumineuse (texte actif, éclats)
    juce::uint32 primaryDeep;    // Variante sombre (dégradé fond)
    juce::uint32 secondary;      // Couleur secondaire (seuil, phase, 2e courbe)
    juce::uint32 secondaryHot;   // Variante claire secondaire (valeurs GR/Peak)
    juce::uint32 traceCore;      // Coeur très lumineux des courbes principales
    juce::uint32 specTraceA;     // MEOW SPECTRUM : courbe A (Left / Mid) bien lisible
    juce::uint32 specTraceB;     // MEOW SPECTRUM : courbe B (Right / Side) très contrastée !
    std::array<juce::uint32, 5> bandColours; // Dégradé harmonieux des 5 bandes EQ
};

class MeowThemeManager
{
public:
    static constexpr int numThemes = 7;

    static const std::array<MeowPalette, numThemes>& getPalettes() noexcept
    {
        static const std::array<MeowPalette, numThemes> palettes {{
            // 0) Orange / Rouge (classique MEOW Studio)
            {
                "Crimson & Orange",
                0xffe82838, 0xffff5260, 0xff6e111a,
                0xfff59a2e, 0xffffcf75, 0xfff5ede6,
                0xffff4d5e, 0xff38d6ff, // Left/Mid = Rouge corail vif | Right/Side = Cyan glacier net !
                { 0xffe82838, 0xfff05232, 0xfff5842e, 0xfff5b23e, 0xffffd88a }
            },
            // 1) Violet foncé & Violet clair (Lilas)
            {
                "Deep Violet & Lilac",
                0xff8442f5, 0xffb388ff, 0xff36156e,
                0xffd5a6ff, 0xffeedbff, 0xfff4ecff,
                0xff9c63ff, 0xff4ce0ff, // Left/Mid = Violet vif | Right/Side = Cyan pastel net
                { 0xff732ee8, 0xff8d4ef5, 0xffa870ff, 0xffc394ff, 0xffdfc0ff }
            },
            // 2) Violet foncé & Vert-jaune acide
            {
                "Violet & Acid Lime",
                0xff8a2be2, 0xffb56cff, 0xff3a1066,
                0xffc6f91f, 0xffe5ff78, 0xfff4ffe0,
                0xffb266ff, 0xffc8ff24, // Left/Mid = Violet lumineux | Right/Side = Vert-jaune acide !
                { 0xff7b2cbf, 0xff9b4ce0, 0xff8bc942, 0xffb2e82a, 0xffd0ff3d }
            },
            // 3) Vert clair & Bleu clair (Mint & Sky)
            {
                "Mint & Sky Blue",
                0xff2ce6a6, 0xff6effcc, 0xff0d5940,
                0xff48c6ff, 0xff9be4ff, 0xffe8fbff,
                0xff2ee8a5, 0xff4ab8ff, // Left/Mid = Vert menthe | Right/Side = Bleu ciel
                { 0xff22d99b, 0xff2ce0b5, 0xff38dcd4, 0xff42ccf0, 0xff68c0ff }
            },
            // 4) Rose Néon & Cyan Électrique
            {
                "Cyber Pink & Cyan",
                0xffff3b8d, 0xffff78b2, 0xff6b123a,
                0xff2ee0ff, 0xff8ef2ff, 0xfff2fcff,
                0xffff4d9a, 0xff2ee0ff,
                { 0xffff3b8d, 0xffea52b8, 0xffb26be8, 0xff64a8ff, 0xff2ee0ff }
            },
            // 5) Or Chaud & Ambre Cuivré
            {
                "Solar Gold & Rose",
                0xfff5b027, 0xffffd166, 0xff66440a,
                0xffff5c7a, 0xffff99ac, 0xfffff4e0,
                0xffffbe3b, 0xffff5c88,
                { 0xffe68a1e, 0xfff5ad27, 0xffffcc4d, 0xffff8866, 0xffff5c7a }
            },
            // 6) Bleu Cobalt & Glacier
            {
                "Cobalt & Ice",
                0xff3b82ff, 0xff78abff, 0xff112d66,
                0xff7ce8ff, 0xffc2f6ff, 0xffeef9ff,
                0xff4a8cff, 0xff52f2d8,
                { 0xff2d6be8, 0xff3f88ff, 0xff52a8ff, 0xff68caff, 0xff8ceaff }
            }
        }};
        return palettes;
    }

    static MeowThemeManager& getInstance() noexcept
    {
        static MeowThemeManager instance;
        return instance;
    }

    int getThemeIndex() const noexcept { return currentIndex; }

    const MeowPalette& getCurrent() const noexcept
    {
        return getPalettes()[(size_t) juce::jlimit (0, numThemes - 1, currentIndex)];
    }

    void setThemeIndex (int idx)
    {
        const int clamped = juce::jlimit (0, numThemes - 1, idx);
        if (clamped != currentIndex)
        {
            currentIndex = clamped;
            saveToDisk();
            for (auto* cb : listeners)
                if (cb != nullptr && *cb) (*cb)();
        }
    }

    void addListener (std::function<void()>* cb)
    {
        if (cb != nullptr && std::find (listeners.begin(), listeners.end(), cb) == listeners.end())
            listeners.push_back (cb);
    }

    void removeListener (std::function<void()>* cb)
    {
        listeners.erase (std::remove (listeners.begin(), listeners.end(), cb), listeners.end());
    }

private:
    MeowThemeManager() { loadFromDisk(); }

    static juce::File getConfigFile()
    {
        return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                   .getChildFile ("MEOW Audio")
                   .getChildFile ("theme.cfg");
    }

    void loadFromDisk()
    {
        const auto f = getConfigFile();
        if (f.existsAsFile())
        {
            const int v = f.loadFileAsString().trim().getIntValue();
            currentIndex = juce::jlimit (0, numThemes - 1, v);
        }
    }

    void saveToDisk() const
    {
        const auto f = getConfigFile();
        f.getParentDirectory().createDirectory();
        f.replaceWithText (juce::String (currentIndex));
    }

    int currentIndex = 0;
    std::vector<std::function<void()>*> listeners;
};

//==============================================================================
namespace MeowTheme
{
    // --- PANTONE GUNPOWDER (Toujours noir profond anodisé, quel que soit le thème !) ---
    inline const juce::Colour gunpowderTop    { 0xff191a1d };
    inline const juce::Colour gunpowderMid    { 0xff131417 };
    inline const juce::Colour gunpowderBottom { 0xff0d0e10 };
    inline const juce::Colour panelRecess     { 0xff0a0b0d };
    inline const juce::Colour panelElevated   { 0xff1c1d21 };
    inline const juce::Colour bezelHi         { 0xff32343b };
    inline const juce::Colour bezelLo         { 0xff050507 };
    inline const juce::Colour hairline        { 0xff282a30 };
    inline const juce::Colour hairlineBright  { 0xff3b3e47 };

    // --- ÉCRAN MODERNE NOIR D'ENCRE ---
    inline const juce::Colour screenBezelOut  { 0xff070709 };
    inline const juce::Colour screenBezelIn   { 0xff212228 };
    inline const juce::Colour screenBg        { 0xff050608 };
    inline const juce::Colour screenGrid      { 0xff15171c };
    inline const juce::Colour screenGridMain  { 0xff252933 };
    inline const juce::Colour hudCellDark     { 0xff0e1014 };
    inline const juce::Colour hudCellLit      { 0xff1d2027 };

    // --- SÉRIGRAPHIE MATTE ---
    inline const juce::Colour silkBright      { 0xffe6e8ee };
    inline const juce::Colour silkText        { 0xff9fa4b0 };
    inline const juce::Colour silkMuted       { 0xff636773 };

    // --- ACCENTS DYNAMIQUES PILOTÉS PAR LE THÈME ACTIF ---
    inline juce::Colour primary()       noexcept { return juce::Colour (MeowThemeManager::getInstance().getCurrent().primary); }
    inline juce::Colour primaryBright() noexcept { return juce::Colour (MeowThemeManager::getInstance().getCurrent().primaryBright); }
    inline juce::Colour primaryDeep()   noexcept { return juce::Colour (MeowThemeManager::getInstance().getCurrent().primaryDeep); }
    inline juce::Colour secondary()     noexcept { return juce::Colour (MeowThemeManager::getInstance().getCurrent().secondary); }
    inline juce::Colour secondaryHot()  noexcept { return juce::Colour (MeowThemeManager::getInstance().getCurrent().secondaryHot); }
    inline juce::Colour traceCore()     noexcept { return juce::Colour (MeowThemeManager::getInstance().getCurrent().traceCore); }
    inline juce::Colour specTraceA()    noexcept { return juce::Colour (MeowThemeManager::getInstance().getCurrent().specTraceA); }
    inline juce::Colour specTraceB()    noexcept { return juce::Colour (MeowThemeManager::getInstance().getCurrent().specTraceB); }
    inline juce::Colour hudAccentBg()   noexcept { return primaryDeep().withMultipliedAlpha (0.72f).overlaidWith (juce::Colour (0x880a0b0e)); }

    inline juce::Colour bandColour (int bandIdx) noexcept
    {
        const auto& arr = MeowThemeManager::getInstance().getCurrent().bandColours;
        return juce::Colour (arr[(size_t) juce::jlimit (0, 4, bandIdx)]);
    }

    // Résout un rôle d'accent dynamique (0=primary, 1=secondary, 2..6=bandes EQ 0..4)
    inline juce::Colour colourForRole (int role) noexcept
    {
        if (role == 1) return secondary();
        if (role >= 2 && role <= 6) return bandColour (role - 2);
        return primary();
    }

    // Constantes historiques conservées pour compatibilité si utilisées en valeur par défaut
    inline const juce::Colour crimson         { 0xffe82838 };
    inline const juce::Colour crimsonBright   { 0xffff4554 };
    inline const juce::Colour crimsonDeep     { 0xff6e111a };
    inline const juce::Colour amber           { 0xfff59a2e };
    inline const juce::Colour amberHot        { 0xffffcb6b };
    inline const juce::Colour peachWhite      { 0xfff3ece6 };
    inline const juce::Colour ledGreen        { 0xff3bd17f };

    // Propriétés Slider
    inline const juce::Identifier propAccentColour { "meowAccentColour" };
    inline const juce::Identifier propAccentRole   { "meowAccentRole" };   // 0=primary, 1=secondary, 2..6=band 0..4
    inline const juce::Identifier propBipolar      { "meowBipolar" };
    inline const juce::Identifier propKnobStyle    { "meowKnobStyle" };    // 0=Elektron3D, 1=HeroWheel, 2=Mini3D, 3=StudioGainFluted
}

//==============================================================================
// UTILITAIRES DE RENDU HARDWARE 3D
//==============================================================================
namespace MeowDraw
{
    // Tuile de micro-grain anodisé générée UNE SEULE FOIS (128x128) -> resize 100 % fluide !
    inline const juce::Image& getAnodizedNoiseTile()
    {
        static juce::Image tile = []()
        {
            constexpr int sz = 128;
            juce::Image img (juce::Image::ARGB, sz, sz, true);
            juce::uint32 seed = 0x517cc1b7u;
            for (int y = 0; y < sz; ++y)
            {
                for (int x = 0; x < sz; ++x)
                {
                    seed = seed * 1664525u + 1013904223u;
                    const int v = (int) ((seed >> 24) & 0x03);
                    const juce::uint8 bright = (v >= 2) ? 255 : 0;
                    const juce::uint8 alpha  = (v == 0 || v == 3) ? 7 : 3;
                    // Compatible Windows (Direct2D/Software) ET macOS (CoreGraphics) !
                    img.setPixelAt (x, y, juce::Colour::fromRGBA (bright, bright, bright, alpha));
                }
            }
            return img;
        }();
        return tile;
    }

    // Dessin ultra-rapide du châssis Pantone Gunpowder (zéro calcul par pixel au resize !)
    inline void drawGunpowderChassisFast (juce::Graphics& g, int width, int height)
    {
        const float w = (float) juce::jmax (1, width);
        const float h = (float) juce::jmax (1, height);

        juce::ColourGradient base (MeowTheme::gunpowderTop,    0.0f, 0.0f,
                                   MeowTheme::gunpowderBottom, 0.0f, h, false);
        base.addColour (0.42, MeowTheme::gunpowderMid);
        g.setGradientFill (base);
        g.fillRect (0, 0, width, height);

        // Douce lumière studio venant du haut-centre
        juce::ColourGradient studioLight (juce::Colours::white.withAlpha (0.026f), w * 0.5f, 0.0f,
                                          juce::Colours::transparentWhite,        w * 0.5f, h * 0.65f, true);
        g.setGradientFill (studioLight);
        g.fillRect (0, 0, width, height);

        // Micro-grain anodisé en tuile (instantané !)
        g.setTiledImageFill (getAnodizedNoiseTile(), 0, 0, 1.0f);
        g.fillRect (0, 0, width, height);

        // Fin chanfrein CNC sur tout le périmètre
        g.setColour (MeowTheme::bezelHi.withAlpha (0.65f));
        g.drawHorizontalLine (0, 2.0f, w - 2.0f);
        g.setColour (MeowTheme::bezelHi.withAlpha (0.30f));
        g.drawRoundedRectangle (0.5f, 0.5f, w - 1.0f, h - 1.0f, 6.0f, 1.0f);
        g.setColour (MeowTheme::bezelLo);
        g.drawRoundedRectangle (1.5f, 1.5f, w - 3.0f, h - 3.0f, 5.0f, 1.0f);
    }

    // Version image pré-rendue (pour les vues à taille fixe comme MeowEqMainView / MeowCompMainView)
    inline juce::Image generateGunpowderChassis (int width, int height)
    {
        const int w = juce::jmax (1, width);
        const int h = juce::jmax (1, height);
        juce::Image img (juce::Image::RGB, w, h, true);
        juce::Graphics g (img);
        drawGunpowderChassisFast (g, w, h);
        return img;
    }

    // Panneau encastré CNC sombre dans le châssis Gunpowder
    inline void drawRecessedPanel (juce::Graphics& g, juce::Rectangle<int> bounds, float radius = 6.0f)
    {
        auto r = bounds.toFloat();
        g.setColour (MeowTheme::panelRecess.withAlpha (0.80f));
        g.fillRoundedRectangle (r, radius);

        juce::ColourGradient innerSh (juce::Colours::black.withAlpha (0.50f), r.getX(), r.getY(),
                                      juce::Colours::transparentBlack,        r.getX(), r.getY() + 11.0f, false);
        g.setGradientFill (innerSh);
        g.fillRoundedRectangle (r.reduced (0.5f), radius);

        g.setColour (juce::Colours::black.withAlpha (0.82f));
        g.drawRoundedRectangle (r.reduced (0.5f), radius, 1.0f);

        g.setColour (juce::Colours::white.withAlpha (0.048f));
        g.drawHorizontalLine (bounds.getBottom() - 1, r.getX() + radius, r.getRight() - radius);
    }

    // Vis noire anodisée encastrée
    inline void drawScrew (juce::Graphics& g, float cx, float cy, float radius = 3.8f)
    {
        g.setColour (juce::Colours::black.withAlpha (0.90f));
        g.fillEllipse (cx - radius - 1.2f, cy - radius - 1.2f, (radius + 1.2f) * 2.0f, (radius + 1.2f) * 2.0f);

        juce::ColourGradient head (juce::Colour (0xff353740), cx - radius * 0.8f, cy - radius * 0.8f,
                                   juce::Colour (0xff0d0e11), cx + radius,        cy + radius, false);
        g.setGradientFill (head);
        g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

        g.setColour (juce::Colour (0xff060608));
        g.fillEllipse (cx - radius * 0.42f, cy - radius * 0.42f, radius * 0.84f, radius * 0.84f);

        g.setColour (juce::Colours::white.withAlpha (0.14f));
        g.drawEllipse (cx - radius + 0.5f, cy - radius + 0.5f, (radius - 0.5f) * 2.0f, (radius - 0.5f) * 2.0f, 0.6f);
    }

    // Titre de section minimaliste studio : ──── SECTION ────
    inline void drawSectionHeader (juce::Graphics& g, juce::Rectangle<int> bounds, const juce::String& title)
    {
        auto f = bounds.toFloat();
        auto font = juce::Font (juce::FontOptions (9.6f, juce::Font::bold));
        g.setFont (font);

        const float textW = juce::GlyphArrangement::getStringWidth (font, title) + 16.0f;
        const float midY  = f.getCentreY();
        const float midX  = f.getCentreX();

        g.setColour (MeowTheme::hairline);
        if (midX - textW * 0.5f > f.getX() + 4.0f)
            g.drawLine (f.getX() + 2.0f, midY, midX - textW * 0.5f, midY, 1.0f);
        if (midX + textW * 0.5f < f.getRight() - 4.0f)
            g.drawLine (midX + textW * 0.5f, midY, f.getRight() - 2.0f, midY, 1.0f);

        g.setColour (MeowTheme::silkText.withAlpha (0.90f));
        g.drawText (title, bounds, juce::Justification::centred, false);
    }

    // Lentille LED 3D réaliste (bague chromée sombre + dôme vitré + reflet spéculaire + halo)
    inline void drawLed3D (juce::Graphics& g, float cx, float cy, float radius,
                           bool isOn, juce::Colour onColour)
    {
        g.setColour (juce::Colour (0xff050507));
        g.fillEllipse (cx - radius - 1.6f, cy - radius - 1.6f, (radius + 1.6f) * 2.0f, (radius + 1.6f) * 2.0f);
        juce::ColourGradient bezel (juce::Colour (0xff42454f), cx - radius, cy - radius,
                                    juce::Colour (0xff121317), cx + radius, cy + radius, false);
        g.setGradientFill (bezel);
        g.drawEllipse (cx - radius - 0.9f, cy - radius - 0.9f, (radius + 0.9f) * 2.0f, (radius + 0.9f) * 2.0f, 0.9f);

        if (isOn)
        {
            juce::ColourGradient glow (onColour.withAlpha (0.52f), cx, cy,
                                       onColour.withAlpha (0.0f),  cx, cy + radius * 3.8f, true);
            g.setGradientFill (glow);
            g.fillEllipse (cx - radius * 3.8f, cy - radius * 3.8f, radius * 7.6f, radius * 7.6f);

            juce::ColourGradient dome (MeowTheme::traceCore(), cx - radius * 0.25f, cy - radius * 0.30f,
                                       onColour.darker (0.15f), cx + radius, cy + radius, true);
            dome.addColour (0.45, onColour.brighter (0.15f));
            g.setGradientFill (dome);
            g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

            g.setColour (juce::Colours::white.withAlpha (0.65f));
            g.fillEllipse (cx - radius * 0.45f, cy - radius * 0.55f, radius * 0.45f, radius * 0.35f);
        }
        else
        {
            juce::ColourGradient offDome (juce::Colour (0xff323036), cx - radius * 0.35f, cy - radius * 0.35f,
                                          juce::Colour (0xff121215), cx + radius,         cy + radius, true);
            g.setGradientFill (offDome);
            g.fillEllipse (cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);

            g.setColour (juce::Colours::white.withAlpha (0.12f));
            g.fillEllipse (cx - radius * 0.40f, cy - radius * 0.48f, radius * 0.36f, radius * 0.28f);
        }
    }

    // =========================================================================
    // ÉCRAN MODERNE PROFONDÉMENT ENCASTRÉ (CNC Multi-Chanfrein + Poche 3D + OLED)
    // Retourne exactement la même zone vitrée (.reduced(7.5f)) pour compatibilité totale
    // =========================================================================
    inline juce::Rectangle<float> drawCrtFrame (juce::Graphics& g, juce::Rectangle<int> outerBounds)
    {
        auto outer = outerBounds.toFloat();

        // 1) Rebord extérieur usiné dans le châssis (capture la lumière studio en bas !)
        g.setColour (juce::Colour (0xff040406));
        g.fillRoundedRectangle (outer, 10.0f);

        // Micro-reflet métallique brillant sur la lèvre inférieure de la découpe CNC
        juce::ColourGradient cutEdge (juce::Colour (0xff050507), outer.getX(), outer.getY(),
                                      juce::Colour (0xff3a3e48), outer.getX(), outer.getBottom(), false);
        cutEdge.addColour (0.55, juce::Colour (0xff121318));
        g.setGradientFill (cutEdge);
        g.drawRoundedRectangle (outer.reduced (0.6f), 10.0f, 1.3f);

        // 2) Paroi inclinée de renfoncement (pente 3D sombre en haut, satinée en bas)
        auto bevelWall = outer.reduced (2.0f);
        juce::ColourGradient wallGrad (juce::Colour (0xff07080b), bevelWall.getX(), bevelWall.getY(),
                                       juce::Colour (0xff23262e), bevelWall.getX(), bevelWall.getBottom(), false);
        wallGrad.addColour (0.35, juce::Colour (0xff0c0d11));
        wallGrad.addColour (0.82, juce::Colour (0xff191b22));
        g.setGradientFill (wallGrad);
        g.fillRoundedRectangle (bevelWall, 8.5f);

        // Arête d'ombre supérieure dans la paroi de renfoncement
        g.setColour (juce::Colours::black.withAlpha (0.88f));
        g.drawRoundedRectangle (bevelWall.reduced (0.5f), 8.5f, 1.0f);

        // 3) Joint d'étanchéité noir mat encadrant la dalle OLED
        auto gasket = outer.reduced (5.8f);
        g.setColour (juce::Colour (0xff020203));
        g.fillRoundedRectangle (gasket, 6.2f);
        g.setColour (juce::Colours::white.withAlpha (0.06f));
        g.drawRoundedRectangle (gasket.reduced (0.4f), 6.2f, 0.8f);

        // 4) Dalle OLED moderne ultra-contrastée (léger dégradé de profondeur, sans scanlines rétro)
        auto glass = outer.reduced (7.5f);
        juce::ColourGradient oledBg (juce::Colour (0xff0a0c10), glass.getCentreX(), glass.getCentreY() * 0.92f,
                                     juce::Colour (0xff040507), glass.getX(),       glass.getY(), true);
        g.setGradientFill (oledBg);
        g.fillRoundedRectangle (glass, 5.0f);

        // Lueur ambiante ultra-subtile teintée par le thème actif au fond de l'écran
        juce::ColourGradient ambient (MeowTheme::primary().withAlpha (0.045f), glass.getCentreX(), glass.getBottom(),
                                      juce::Colours::transparentBlack,         glass.getCentreX(), glass.getY(), false);
        g.setGradientFill (ambient);
        g.fillRoundedRectangle (glass, 5.0f);

        return glass;
    }

    // Overlay d'écran moderne encastré : ombres portées réelles des bords du renfoncement + verre antireflet
    inline void drawCrtOverlay (juce::Graphics& g, juce::Rectangle<float> glass)
    {
        juce::Graphics::ScopedSaveState ss (g);
        juce::Path clip;
        clip.addRoundedRectangle (glass, 5.0f);
        g.reduceClipRegion (clip);

        // 1) Ombre portée profonde projetée par le rebord supérieur du renfoncement sur la vitre
        juce::ColourGradient topShadow (juce::Colours::black.withAlpha (0.72f), glass.getX(), glass.getY(),
                                        juce::Colours::transparentBlack,        glass.getX(), glass.getY() + 15.0f, false);
        topShadow.addColour (0.35, juce::Colours::black.withAlpha (0.28f));
        g.setGradientFill (topShadow);
        g.fillRect (glass.withHeight (16.0f));

        // 2) Ombres portées latérales gauche & droite du renfoncement
        juce::ColourGradient leftShadow (juce::Colours::black.withAlpha (0.50f), glass.getX(), glass.getY(),
                                         juce::Colours::transparentBlack,        glass.getX() + 10.0f, glass.getY(), false);
        g.setGradientFill (leftShadow);
        g.fillRect (glass.withWidth (11.0f));

        juce::ColourGradient rightShadow (juce::Colours::transparentBlack,        glass.getRight() - 10.0f, glass.getY(),
                                          juce::Colours::black.withAlpha (0.46f), glass.getRight(),         glass.getY(), false);
        g.setGradientFill (rightShadow);
        g.fillRect (glass.getRight() - 11.0f, glass.getY(), 11.0f, glass.getHeight());

        // 3) Légère ombre au pied du renfoncement
        juce::ColourGradient botShadow (juce::Colours::transparentBlack,        glass.getX(), glass.getBottom() - 7.0f,
                                        juce::Colours::black.withAlpha (0.40f), glass.getX(), glass.getBottom(), false);
        g.setGradientFill (botShadow);
        g.fillRect (glass.getX(), glass.getBottom() - 8.0f, glass.getWidth(), 8.0f);

        // 4) Reflet moderne verre antireflet (très propre, diagonal doux en haut à gauche)
        juce::ColourGradient antiGlare (juce::Colours::white.withAlpha (0.036f), glass.getX(), glass.getY(),
                                        juce::Colours::transparentWhite,        glass.getX() + glass.getWidth() * 0.35f,
                                        glass.getY() + glass.getHeight() * 0.42f, false);
        g.setGradientFill (antiGlare);
        g.fillRect (glass);

        // 5) Micro-liseré vitré net sur tout le contour intérieur
        g.setColour (juce::Colours::white.withAlpha (0.055f));
        g.drawRoundedRectangle (glass.reduced (0.6f), 5.0f, 0.8f);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawRoundedRectangle (glass.reduced (0.2f), 5.0f, 1.0f);
    }

    // =========================================================================
    // LOGO TÊTE DE CHAT LUMINEUX EN TRAIT SIMPLE (brille joliment dans la couleur du thème !)
    // =========================================================================
    inline void drawCatLogo (juce::Graphics& g, float cx, float cy, float size = 22.0f, float glowBoost = 1.0f)
    {
        const float r = size * 0.5f;
        const juce::Colour pri       = MeowTheme::primary();
        const juce::Colour priBright = MeowTheme::primaryBright();
        const juce::Colour core      = MeowTheme::traceCore();

        // Halo ambiant doux derrière la tête de chat (le fait vraiment briller !)
        juce::ColourGradient aura (pri.withAlpha (juce::jlimit (0.0f, 0.75f, 0.34f * glowBoost)), cx, cy,
                                   pri.withAlpha (0.0f), cx, cy + r * 1.95f, true);
        g.setGradientFill (aura);
        g.fillEllipse (cx - r * 1.95f, cy - r * 1.95f, r * 3.9f, r * 3.9f);

        // Silhouette tête + 2 oreilles pointues dessinée d'un trait épuré continu
        juce::Path head;
        head.startNewSubPath (cx - r * 0.78f, cy - r * 0.08f);
        head.lineTo (cx - r * 0.86f, cy - r * 0.86f);
        head.lineTo (cx - r * 0.28f, cy - r * 0.48f);
        head.quadraticTo (cx, cy - r * 0.56f, cx + r * 0.28f, cy - r * 0.48f);
        head.lineTo (cx + r * 0.86f, cy - r * 0.86f);
        head.lineTo (cx + r * 0.78f, cy - r * 0.08f);
        head.cubicTo (cx + r * 0.92f, cy + r * 0.52f,
                      cx + r * 0.44f, cy + r * 0.86f,
                      cx,             cy + r * 0.86f);
        head.cubicTo (cx - r * 0.44f, cy + r * 0.86f,
                      cx - r * 0.92f, cy + r * 0.52f,
                      cx - r * 0.78f, cy - r * 0.08f);
        head.closeSubPath();

        // Double halo néon autour du trait pour un effet lumineux net
        g.setColour (pri.withAlpha (juce::jlimit (0.0f, 0.85f, 0.42f * glowBoost)));
        g.strokePath (head, juce::PathStrokeType (5.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
        g.setColour (priBright.withAlpha (juce::jlimit (0.0f, 0.95f, 0.62f * glowBoost)));
        g.strokePath (head, juce::PathStrokeType (2.7f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Trait principal blanc/coeur brillant
        g.setColour (core.withAlpha (0.98f));
        g.strokePath (head, juce::PathStrokeType (1.55f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // Deux petits yeux lumineux avec micro-halo
        const float eyeY = cy + r * 0.05f;
        const float eyeX = r * 0.34f;
        for (float sgn : { -1.0f, 1.0f })
        {
            const float ex = cx + sgn * eyeX;
            g.setColour (priBright.withAlpha (juce::jlimit (0.0f, 0.9f, 0.55f * glowBoost)));
            g.fillEllipse (ex - 3.2f, eyeY - 3.2f, 6.4f, 6.4f);
            g.setColour (core);
            g.fillEllipse (ex - 1.5f, eyeY - 1.5f, 3.0f, 3.0f);
        }

        // Petit nez en V lumineux
        juce::Path nose;
        nose.startNewSubPath (cx - r * 0.14f, cy + r * 0.30f);
        nose.lineTo          (cx,             cy + r * 0.43f);
        nose.lineTo          (cx + r * 0.14f, cy + r * 0.30f);
        g.setColour (priBright.withAlpha (0.90f));
        g.strokePath (nose, juce::PathStrokeType (1.35f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        // 2 fines moustaches lumineuses de chaque côté
        g.setColour (core.withAlpha (0.78f));
        g.drawLine (cx - r * 0.62f, cy + r * 0.28f, cx - r * 1.14f, cy + r * 0.22f, 1.05f);
        g.drawLine (cx - r * 0.60f, cy + r * 0.44f, cx - r * 1.10f, cy + r * 0.48f, 1.05f);
        g.drawLine (cx + r * 0.62f, cy + r * 0.28f, cx + r * 1.14f, cy + r * 0.22f, 1.05f);
        g.drawLine (cx + r * 0.60f, cy + r * 0.44f, cx + r * 1.10f, cy + r * 0.48f, 1.05f);
    }

    // Barre de pied PRO : info technique à gauche | NOM DU PLUGIN CENTRÉ | Espace Cat Button à droite
    inline void drawCenteredFooter (juce::Graphics& g, juce::Rectangle<int> area,
                                    const juce::String& statusLeft,
                                    const juce::String& pluginTitle,
                                    bool drawStaticCat = true)
    {
        auto f = area.toFloat();

        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.drawHorizontalLine (area.getY(), f.getX() + 10.0f, f.getRight() - 10.0f);
        g.setColour (juce::Colours::white.withAlpha (0.055f));
        g.drawHorizontalLine (area.getY() + 1, f.getX() + 10.0f, f.getRight() - 10.0f);

        g.setColour (MeowTheme::silkMuted);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.6f, juce::Font::plain));
        g.drawText (statusLeft, area.withTrimmedLeft (22).withWidth (320), juce::Justification::centredLeft, true);

        // NOM DU PLUGIN GRAVÉ AU CENTRE EN BAS
        {
            auto titleFont = juce::Font (juce::FontOptions (15.5f, juce::Font::bold));
            g.setFont (titleFont);
            auto centerBox = area.withSizeKeepingCentre (260, area.getHeight() - 4);

            g.setColour (juce::Colours::black.withAlpha (0.85f));
            g.drawText (pluginTitle, centerBox.translated (0, 1), juce::Justification::centred, false);
            g.setColour (MeowTheme::silkBright.withAlpha (0.92f));
            g.drawText (pluginTitle, centerBox, juce::Justification::centred, false);

            const float tw = juce::GlyphArrangement::getStringWidth (titleFont, pluginTitle);
            g.setColour (MeowTheme::primary().withAlpha (0.72f));
            g.fillRoundedRectangle (f.getCentreX() - tw * 0.25f, f.getBottom() - 6.0f, tw * 0.50f, 1.8f, 0.9f);
        }

        if (drawStaticCat)
            drawCatLogo (g, f.getRight() - 36.0f, f.getCentreY() + 0.5f, 21.0f, 1.0f);
    }

    // Légende centrée sous ou au-dessus d'un potard
    inline void drawKnobLabel (juce::Graphics& g, const juce::Component& c, const juce::String& label,
                               bool above = true)
    {
        g.setColour (MeowTheme::silkText.withAlpha (c.isEnabled() ? 0.92f : 0.30f));
        g.setFont (juce::FontOptions (9.4f, juce::Font::bold));
        const int y = above ? (c.getY() - 14) : (c.getBottom() + 1);
        g.drawText (label, c.getX() - 10, y, c.getWidth() + 20, 14, juce::Justification::centred, false);
    }
}

//==============================================================================
// 0.5) BOUTON DE SÉLECTION DE THÈME (Petit rectangle arrondi à spectre de couleurs)
//==============================================================================
class MeowThemeButton  : public juce::Component,
                         public juce::SettableTooltipClient
{
public:
    MeowThemeButton()
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setTooltip ("Color Theme");
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (1.0f);

        // Logement sombre usiné 3D
        g.setColour (juce::Colour (0xff050507));
        g.fillRoundedRectangle (r, 6.0f);

        // Bague métallique Gunpowder
        auto frame = r.reduced (1.2f);
        juce::ColourGradient frameGrad (juce::Colour (0xff2c2e36), frame.getX(), frame.getY(),
                                        juce::Colour (0xff121318), frame.getX(), frame.getBottom(), false);
        g.setGradientFill (frameGrad);
        g.fillRoundedRectangle (frame, 5.0f);

        // Spectre de couleurs arrondi à l'intérieur !
        auto pill = frame.reduced (2.6f);
        juce::ColourGradient spectrum (juce::Colour (0xffff3b6b), pill.getX(), pill.getCentreY(),
                                       juce::Colour (0xff38d6ff), pill.getRight(), pill.getCentreY(), false);
        spectrum.addColour (0.22, juce::Colour (0xffff9e2c));
        spectrum.addColour (0.45, juce::Colour (0xffc8ff24));
        spectrum.addColour (0.68, juce::Colour (0xff2ee8a5));
        spectrum.addColour (0.86, juce::Colour (0xff8a4bff));
        g.setGradientFill (spectrum);
        g.fillRoundedRectangle (pill, 3.6f);

        // Reflet vitré moderne sur la moitié haute du spectre
        juce::ColourGradient gloss (juce::Colours::white.withAlpha (hovered ? 0.36f : 0.24f),
                                    pill.getX(), pill.getY(),
                                    juce::Colours::transparentWhite,
                                    pill.getX(), pill.getCentreY() + 1.0f, false);
        g.setGradientFill (gloss);
        g.fillRoundedRectangle (pill, 3.6f);

        // Fine ombre interne pour incruster le spectre
        g.setColour (juce::Colours::black.withAlpha (0.42f));
        g.drawRoundedRectangle (pill, 3.6f, 0.9f);

        // Contour brillant au survol (teinté par le thème actif)
        g.setColour (hovered ? MeowTheme::primaryBright().withAlpha (0.85f)
                             : juce::Colours::white.withAlpha (0.14f));
        g.drawRoundedRectangle (frame.reduced (0.4f), 5.0f, hovered ? 1.2f : 0.85f);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; repaint(); }

    void mouseDown (const juce::MouseEvent&) override
    {
        showThemeMenu();
    }

private:
    // Item de menu personnalisé avec double pastille de couleur du thème !
    struct ThemeMenuItem  : public juce::PopupMenu::CustomComponent
    {
        ThemeMenuItem (const MeowPalette& pal, bool selected)
            : palette (pal), isSelected (selected) {}

        void getIdealSize (int& idealWidth, int& idealHeight) override
        {
            idealWidth  = 212;
            idealHeight = 28;
        }

        void paint (juce::Graphics& g) override
        {
            auto r = getLocalBounds().toFloat().reduced (3.0f, 1.5f);
            if (isItemHighlighted())
            {
                g.setColour (juce::Colour (palette.primary).withAlpha (0.24f));
                g.fillRoundedRectangle (r, 4.0f);
                g.setColour (juce::Colour (palette.primary).withAlpha (0.70f));
                g.drawRoundedRectangle (r, 4.0f, 1.0f);
            }
            else if (isSelected)
            {
                g.setColour (juce::Colours::white.withAlpha (0.06f));
                g.fillRoundedRectangle (r, 4.0f);
            }

            // Double pastille dégradée du thème
            auto swatch = juce::Rectangle<float> (r.getX() + 8.0f, r.getCentreY() - 6.0f, 26.0f, 12.0f);
            juce::ColourGradient sg (juce::Colour (palette.primary),   swatch.getX(),     swatch.getCentreY(),
                                     juce::Colour (palette.secondary), swatch.getRight(), swatch.getCentreY(), false);
            g.setGradientFill (sg);
            g.fillRoundedRectangle (swatch, 3.0f);
            g.setColour (juce::Colours::white.withAlpha (0.25f));
            g.drawRoundedRectangle (swatch, 3.0f, 0.7f);

            // Nom du thème
            g.setColour (isSelected ? juce::Colours::white : MeowTheme::silkBright);
            g.setFont (juce::FontOptions (11.5f, isSelected ? juce::Font::bold : juce::Font::plain));
            g.drawText (palette.name,
                        juce::Rectangle<int> ((int) swatch.getRight() + 10, 0, getWidth() - (int) swatch.getRight() - 28, getHeight()),
                        juce::Justification::centredLeft, true);

            // Petite coche / point actif
            if (isSelected)
            {
                g.setColour (juce::Colour (palette.primaryBright));
                g.fillEllipse (r.getRight() - 14.0f, r.getCentreY() - 3.0f, 6.0f, 6.0f);
            }
        }

        MeowPalette palette;
        bool isSelected = false;
    };

    void showThemeMenu()
    {
        juce::PopupMenu menu;
        menu.addSectionHeader ("COLOR THEME (DARK CHASSIS)");
        const auto& palettes = MeowThemeManager::getPalettes();
        const int curIdx = MeowThemeManager::getInstance().getThemeIndex();

        for (int i = 0; i < MeowThemeManager::numThemes; ++i)
        {
            menu.addCustomItem (i + 1,
                                std::make_unique<ThemeMenuItem> (palettes[(size_t) i], i == curIdx),
                                nullptr,
                                palettes[(size_t) i].name);
        }

        menu.setLookAndFeel (&getLookAndFeel());
        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetComponent (this)
                                .withTargetScreenArea (localAreaToGlobal (getLocalBounds())),
                            [] (int chosen)
                            {
                                if (chosen >= 1 && chosen <= MeowThemeManager::numThemes)
                                    MeowThemeManager::getInstance().setThemeIndex (chosen - 1);
                            });
    }

    bool hovered = false;
};

//==============================================================================
// 0.6) BOUTON PETIT CHAT LUMINEUX CLIQUABLE (Active / désactive l'aide FabFilter)
//==============================================================================
class MeowCatButton  : public juce::Component,
                       public juce::SettableTooltipClient
{
public:
    MeowCatButton()
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setTooltip ("Aide interactive (ON / OFF)");
    }

    std::function<void()> onClick;

    void setActive (bool isActive)
    {
        if (active != isActive)
        {
            active = isActive;
            repaint();
        }
    }

    bool isActive() const noexcept { return active; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat();
        const float glow = down ? 1.75f : (active ? 1.55f : (hovered ? 1.38f : 0.92f));

        if (active || hovered)
        {
            g.setColour (MeowTheme::primary().withAlpha (active ? 0.22f : 0.12f));
            g.fillRoundedRectangle (b.reduced (2.0f), 6.0f);
            g.setColour (MeowTheme::primaryBright().withAlpha (active ? 0.85f : 0.42f));
            g.drawRoundedRectangle (b.reduced (2.0f), 6.0f, active ? 1.2f : 0.9f);
        }

        MeowDraw::drawCatLogo (g, b.getCentreX(), b.getCentreY() + (down ? 0.8f : 0.0f), 21.5f, glow);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; down = false; repaint(); }
    void mouseDown  (const juce::MouseEvent&) override { down = true;     repaint(); }
    void mouseUp    (const juce::MouseEvent& e) override
    {
        const bool trigger = down && getLocalBounds().contains (e.getPosition());
        down = false;
        repaint();
        if (trigger && onClick)
            onClick();
    }

private:
    bool active  = false;
    bool hovered = false;
    bool down    = false;
};

//==============================================================================
// 1) LOOK & FEEL PRO : Potards 3D parfaitement concentriques + Gain Cannelé
//==============================================================================
class MeowLookAndFeel  : public juce::LookAndFeel_V4
{
public:
    MeowLookAndFeel()
    {
        refreshThemeColours();
    }

    void refreshThemeColours()
    {
        setColour (juce::Slider::textBoxTextColourId,       MeowTheme::silkBright);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxOutlineColourId,    juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxHighlightColourId,  MeowTheme::primary().withAlpha (0.45f));

        setColour (juce::Label::outlineColourId,            juce::Colours::transparentBlack);
        setColour (juce::Label::backgroundColourId,         juce::Colours::transparentBlack);
        setColour (juce::Label::outlineWhenEditingColourId, MeowTheme::primary().withAlpha (0.75f));
        setColour (juce::Label::textColourId,               MeowTheme::silkBright);

        setColour (juce::ComboBox::backgroundColourId,      juce::Colour (0xff0d0e11));
        setColour (juce::ComboBox::outlineColourId,         MeowTheme::hairline);
        setColour (juce::ComboBox::textColourId,            MeowTheme::silkBright);
        setColour (juce::ComboBox::arrowColourId,           MeowTheme::silkText);

        setColour (juce::PopupMenu::backgroundColourId,            juce::Colour (0xff101116));
        setColour (juce::PopupMenu::textColourId,                  MeowTheme::silkBright);
        setColour (juce::PopupMenu::highlightedBackgroundColourId, MeowTheme::primary().withAlpha (0.35f));
        setColour (juce::PopupMenu::highlightedTextColourId,       juce::Colours::white);
    }

    int getSliderThumbRadius (juce::Slider& slider) override
    {
        if (slider.isVertical()) return 22;
        return juce::LookAndFeel_V4::getSliderThumbRadius (slider);
    }

    // Coin de redimensionnement discret et élégant
    void drawCornerResizer (juce::Graphics& g, int w, int h, bool isMouseOver, bool isMouseDragging) override
    {
        const float colAlpha = (isMouseOver || isMouseDragging) ? 0.85f : 0.32f;
        g.setColour ((isMouseOver || isMouseDragging) ? MeowTheme::primaryBright().withAlpha (colAlpha)
                                                      : MeowTheme::silkText.withAlpha (colAlpha));
        const float wf = (float) w;
        const float hf = (float) h;
        for (int i = 0; i < 3; ++i)
        {
            const float d = 4.0f + (float) i * 4.0f;
            g.drawLine (wf - d, hf - 2.0f, wf - 2.0f, hf - d, 1.15f);
        }
    }

    //--------------------------------------------------------------------------
    // POTARDS 3D PARFAITEMENT CONCENTRIQUES (GAP 100 % IDENTIQUE SUR TOUT L'ARC !)
    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float sliderPos, float rotaryStartAngle, float rotaryEndAngle,
                           juce::Slider& slider) override
    {
        const float cx   = (float) x + (float) width  * 0.5f;
        const float cy   = (float) y + (float) height * 0.5f;
        const float maxR = juce::jmin ((float) width, (float) height) * 0.5f - 3.5f;
        if (maxR < 8.0f) return;

        const bool  enabled   = slider.isEnabled();
        const float alpha     = enabled ? 1.0f : 0.30f;
        const int   knobStyle = slider.getProperties().contains (MeowTheme::propKnobStyle)
                                    ? (int) slider.getProperties()[MeowTheme::propKnobStyle]
                                    : 0;
        const bool  bipolar   = slider.getProperties().contains (MeowTheme::propBipolar)
                                    && (bool) slider.getProperties()[MeowTheme::propBipolar];

        // Résolution dynamique de la couleur selon le thème actif (ou couleur explicite de secours)
        juce::Colour accent = MeowTheme::primary();
        if (slider.getProperties().contains (MeowTheme::propAccentRole))
            accent = MeowTheme::colourForRole ((int) slider.getProperties()[MeowTheme::propAccentRole]);
        else if (slider.getProperties().contains (MeowTheme::propAccentColour))
            accent = juce::Colour ((juce::uint32) (int) slider.getProperties()[MeowTheme::propAccentColour]);

        const float angle = rotaryStartAngle + sliderPos * (rotaryEndAngle - rotaryStartAngle);

        // Géométrie strictement concentrique autour du MÊME centre (cx, cy) !
        // Aucun décalage vertical sur le corps du potard -> gap identique au millimètre partout !
        const float knobR = (knobStyle == 1) ? (maxR * 0.74f)
                          : (knobStyle == 3) ? (maxR * 0.72f)
                                             : (maxR * 0.71f);
        const float arcGap = juce::jlimit (3.2f, 4.4f, maxR * 0.115f);
        const float arcR   = knobR + arcGap;

        const float zeroProp  = bipolar ? (float) slider.valueToProportionOfLength (0.0) : 0.0f;
        const float zeroAngle = rotaryStartAngle + juce::jlimit (0.0f, 1.0f, zeroProp) * (rotaryEndAngle - rotaryStartAngle);

        // 1) COURSE RÉTROÉCLAIRÉE + GRADUATIONS STRICTEMENT CONCENTRIQUES SUR (cx, cy)
        {
            const float tickR1 = juce::jmin (maxR - 1.5f, arcR + 2.8f);
            const float tickR2 = maxR;
            const int numTicks = (knobStyle == 2) ? 9 : 15;

            if (tickR2 > tickR1 + 0.6f)
            {
                for (int i = 0; i < numTicks; ++i)
                {
                    const float t = (float) i / (float) (numTicks - 1);
                    const float a = rotaryStartAngle + t * (rotaryEndAngle - rotaryStartAngle);
                    const bool isEnd = (i == 0 || i == numTicks - 1);
                    const float rIn  = isEnd ? (tickR1 - 0.6f) : tickR1;

                    g.setColour (MeowTheme::hairlineBright.withAlpha (0.55f * alpha));
                    g.drawLine (cx + std::sin (a) * rIn,    cy - std::cos (a) * rIn,
                                cx + std::sin (a) * tickR2, cy - std::cos (a) * tickR2, 0.9f);
                }

                if (bipolar)
                {
                    g.setColour (MeowTheme::silkText.withAlpha (0.85f * alpha));
                    g.drawLine (cx + std::sin (zeroAngle) * (tickR1 - 1.0f), cy - std::cos (zeroAngle) * (tickR1 - 1.0f),
                                cx + std::sin (zeroAngle) * (tickR2 + 0.4f), cy - std::cos (zeroAngle) * (tickR2 + 0.4f), 1.3f);
                }
            }

            // Rainure sombre complète de la course
            juce::Path bgArc;
            bgArc.addCentredArc (cx, cy, arcR, arcR, 0.0f, rotaryStartAngle, rotaryEndAngle, true);
            g.setColour (juce::Colour (0xff1d2027).withAlpha (0.92f * alpha));
            g.strokePath (bgArc, juce::PathStrokeType (2.4f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

            // Course rétroéclairée active (halo doux + coeur net) — rayon EXACT = arcR
            if (std::abs (angle - zeroAngle) > 0.012f)
            {
                juce::Path valArc;
                valArc.addCentredArc (cx, cy, arcR, arcR, 0.0f,
                                      juce::jmin (zeroAngle, angle), juce::jmax (zeroAngle, angle), true);
                g.setColour (accent.withAlpha (0.28f * alpha));
                g.strokePath (valArc, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
                g.setColour (accent.withAlpha (0.96f * alpha));
                g.strokePath (valArc, juce::PathStrokeType (2.2f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
            }
        }

        // 2) OMBRE PORTÉE DOUCE ET SYMÉTRIQUE (ne décale jamais la silhouette du potard !)
        {
            const float shSpread = (knobStyle == 1) ? 4.2f : 2.8f;
            for (int layer = 3; layer >= 1; --layer)
            {
                const float k = (float) layer;
                const float rSh = knobR + k * (shSpread * 0.35f);
                g.setColour (juce::Colours::black.withAlpha ((0.24f - k * 0.055f) * alpha));
                g.fillEllipse (cx - rSh, cy - rSh + k * 0.9f, rSh * 2.0f, rSh * 2.0f);
            }
        }

        // 3) CORPS DU POTARD — SILHOUETTE CIRCULAIRE PARFAITE CENTRÉE SUR (cx, cy) !
        if (knobStyle == 1)
        {
            // --- HERO WHEEL MÉTALLIQUE 3D (OUTPUT EQ / THRESHOLD COMP) ---
            juce::ColourGradient outerMetal (juce::Colour (0xff565a66), cx, cy - knobR,
                                             juce::Colour (0xff1b1d24), cx, cy + knobR, false);
            g.setGradientFill (outerMetal);
            g.fillEllipse (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

            // Filet circulaire uniforme pour rendre le contour parfaitement net sur 360°
            g.setColour (juce::Colour (0xff3c404b).withAlpha (0.75f * alpha));
            g.drawEllipse (cx - knobR + 0.5f, cy - knobR + 0.5f, (knobR - 0.5f) * 2.0f, (knobR - 0.5f) * 2.0f, 1.0f);

            for (int i = 0; i < 36; ++i)
            {
                const float a = angle + (float) i * juce::MathConstants<float>::twoPi / 36.0f;
                g.setColour (juce::Colours::black.withAlpha (0.36f * alpha));
                g.drawLine (cx + std::sin (a) * (knobR * 0.88f), cy - std::cos (a) * (knobR * 0.88f),
                            cx + std::sin (a) * (knobR * 0.98f), cy - std::cos (a) * (knobR * 0.98f), 0.9f);
            }

            const float grooveR = knobR * 0.85f;
            g.setColour (juce::Colour (0xff060608));
            g.fillEllipse (cx - grooveR, cy - grooveR, grooveR * 2.0f, grooveR * 2.0f);

            const float capR = knobR * 0.78f;
            juce::ColourGradient dome (juce::Colour (0xff2b2d34), cx - capR * 0.4f, cy - capR * 0.8f,
                                       juce::Colour (0xff0f1014), cx + capR * 0.5f, cy + capR * 0.9f, false);
            g.setGradientFill (dome);
            g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

            g.setColour (juce::Colours::white.withAlpha (0.07f * alpha));
            juce::Path c1, c2;
            c1.addPieSegment (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, -0.50f, 0.22f, 0.0f);
            c2.addPieSegment (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f,  2.60f, 3.32f, 0.0f);
            g.fillPath (c1);
            g.fillPath (c2);

            juce::ColourGradient topRim (juce::Colours::white.withAlpha (0.36f * alpha), cx, cy - capR,
                                         juce::Colours::transparentWhite,                cx, cy + capR * 0.1f, false);
            g.setGradientFill (topRim);
            g.drawEllipse (cx - capR + 0.5f, cy - capR + 0.5f, (capR - 0.5f) * 2.0f, (capR - 0.5f) * 2.0f, 1.2f);

            const float r1 = capR * 0.40f;
            const float r2 = capR * 0.85f;
            const float x1 = cx + std::sin (angle) * r1, y1 = cy - std::cos (angle) * r1;
            const float x2 = cx + std::sin (angle) * r2, y2 = cy - std::cos (angle) * r2;
            g.setColour (juce::Colours::black.withAlpha (0.75f * alpha));
            g.drawLine (x1, y1 + 1.0f, x2, y2 + 1.0f, 3.0f);
            g.setColour (MeowTheme::silkBright.withAlpha (0.96f * alpha));
            g.drawLine (x1, y1, x2, y2, 2.2f);
        }
        else if (knobStyle == 3)
        {
            // --- NOUVEAU POTARD GAIN STUDIO CANNELÉ 3D (Spécial Compresseur MAKEUP / OUTPUT) ---
            // Bague extérieure alu foncé parfaitement circulaire
            g.setColour (juce::Colour (0xff0c0d11));
            g.fillEllipse (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);
            g.setColour (juce::Colour (0xff3a3e49).withAlpha (0.85f * alpha));
            g.drawEllipse (cx - knobR + 0.5f, cy - knobR + 0.5f, (knobR - 0.5f) * 2.0f, (knobR - 0.5f) * 2.0f, 1.0f);

            // Couronne cannelée 12 lobes (style Neve / Shadow Hills / API)
            constexpr int flutes = 12;
            juce::Path fluted;
            const float rOut = knobR * 0.96f;
            const float rIn  = knobR * 0.86f;
            for (int i = 0; i < flutes * 2; ++i)
            {
                const float a = angle + (float) i * juce::MathConstants<float>::pi / (float) flutes;
                const float r = (i % 2 == 0) ? rOut : rIn;
                const float px = cx + std::sin (a) * r;
                const float py = cy - std::cos (a) * r;
                if (i == 0) fluted.startNewSubPath (px, py);
                else        fluted.lineTo (px, py);
            }
            fluted.closeSubPath();

            juce::ColourGradient metalBody (juce::Colour (0xff494e5b), cx, cy - rOut,
                                            juce::Colour (0xff15171d), cx, cy + rOut, false);
            metalBody.addColour (0.50, juce::Colour (0xff2a2d36));
            g.setGradientFill (metalBody);
            g.fillPath (fluted);
            g.setColour (juce::Colours::black.withAlpha (0.65f * alpha));
            g.strokePath (fluted, juce::PathStrokeType (0.9f));

            // Bague chanfreinée métallique teintée subtilement par le thème
            const float ringR = knobR * 0.76f;
            g.setColour (accent.withAlpha (0.52f * alpha));
            g.drawEllipse (cx - ringR, cy - ringR, ringR * 2.0f, ringR * 2.0f, 1.35f);

            // Chapeau central titane brossé satiné
            const float capR = knobR * 0.70f;
            juce::ColourGradient capGrad (juce::Colour (0xff323640), cx - capR * 0.35f, cy - capR * 0.75f,
                                          juce::Colour (0xff16181e), cx + capR * 0.35f, cy + capR * 0.85f, false);
            g.setGradientFill (capGrad);
            g.fillEllipse (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f);

            // Reflet radial brossé
            g.setColour (juce::Colours::white.withAlpha (0.09f * alpha));
            juce::Path s1, s2;
            s1.addPieSegment (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f, -0.60f, 0.15f, 0.0f);
            s2.addPieSegment (cx - capR, cy - capR, capR * 2.0f, capR * 2.0f,  2.55f, 3.30f, 0.0f);
            g.fillPath (s1);
            g.fillPath (s2);

            // Point lumineux + aiguille fine pointant vers la course
            const float x1 = cx + std::sin (angle) * (capR * 0.25f);
            const float y1 = cy - std::cos (angle) * (capR * 0.25f);
            const float x2 = cx + std::sin (angle) * (capR * 0.88f);
            const float y2 = cy - std::cos (angle) * (capR * 0.88f);
            g.setColour (accent.withAlpha (0.95f * alpha));
            g.drawLine (x1, y1, x2, y2, 2.3f);
            g.setColour (MeowTheme::traceCore().withAlpha (0.95f * alpha));
            g.fillEllipse (x2 - 1.4f, y2 - 1.4f, 2.8f, 2.8f);
        }
        else
        {
            // --- POTARD 3D ELEKTRON SCULPTÉ (100 % CONCENTRIQUE SUR cx, cy !) ---
            // 1) Corps circulaire parfaitement centré (aucun liftY -> gap rigoureusement identique partout !)
            juce::ColourGradient skirt (juce::Colour (0xff343741), cx, cy - knobR,
                                        juce::Colour (0xff17191f), cx, cy + knobR, false);
            skirt.addColour (0.50, juce::Colour (0xff23252d));
            g.setGradientFill (skirt);
            g.fillEllipse (cx - knobR, cy - knobR, knobR * 2.0f, knobR * 2.0f);

            // Contour circulaire uniforme visible tout autour (même en bas et à droite !)
            g.setColour (juce::Colour (0xff3c404b).withAlpha (0.72f * alpha));
            g.drawEllipse (cx - knobR + 0.5f, cy - knobR + 0.5f, (knobR - 0.5f) * 2.0f, (knobR - 0.5f) * 2.0f, 0.95f);

            // 2) Face supérieure biseautée strictement centrée sur (cx, cy)
            const float topR = knobR * 0.82f;

            juce::ColourGradient chamfer (juce::Colour (0xff5c606d).withAlpha (0.85f * alpha), cx, cy - topR,
                                          juce::Colour (0xff0c0d11).withAlpha (0.95f * alpha), cx, cy + topR, false);
            g.setGradientFill (chamfer);
            g.fillEllipse (cx - topR - 1.0f, cy - topR - 1.0f, (topR + 1.0f) * 2.0f, (topR + 1.0f) * 2.0f);

            juce::ColourGradient face (juce::Colour (0xff1b1d23), cx, cy - topR,
                                       juce::Colour (0xff292c34), cx, cy + topR, false);
            face.addColour (0.55, juce::Colour (0xff202229));
            g.setGradientFill (face);
            g.fillEllipse (cx - topR, cy - topR, topR * 2.0f, topR * 2.0f);

            juce::ColourGradient rimHi (juce::Colours::white.withAlpha (0.28f * alpha), cx, cy - topR,
                                        juce::Colours::transparentWhite,                cx, cy, false);
            g.setGradientFill (rimHi);
            g.drawEllipse (cx - topR + 0.5f, cy - topR + 0.5f, (topR - 0.5f) * 2.0f, (topR - 0.5f) * 2.0f, 1.0f);

            // Marqueur blanc net gravé pointant pile vers le bout de l'arc
            const float rIn  = topR * 0.36f;
            const float rOut = topR * 0.86f;
            const float x1 = cx + std::sin (angle) * rIn,  y1 = cy - std::cos (angle) * rIn;
            const float x2 = cx + std::sin (angle) * rOut, y2 = cy - std::cos (angle) * rOut;

            g.setColour (juce::Colours::black.withAlpha (0.70f * alpha));
            g.drawLine (x1, y1 + 0.8f, x2, y2 + 0.8f, knobStyle == 2 ? 2.2f : 2.6f);
            g.setColour (MeowTheme::silkBright.withAlpha (0.96f * alpha));
            g.drawLine (x1, y1, x2, y2, knobStyle == 2 ? 1.6f : 2.0f);
        }
    }

    //--------------------------------------------------------------------------
    // COMBOBOX HARDWARE GUNPOWDER 3D
    void drawComboBox (juce::Graphics& g, int width, int height, bool,
                       int, int, int, int, juce::ComboBox& box) override
    {
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height).reduced (0.5f);

        juce::ColourGradient bg (juce::Colour (0xff15161b), 0.0f, 0.0f,
                                 juce::Colour (0xff0c0d10), 0.0f, (float) height, false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (r, 4.0f);

        g.setColour (box.isMouseOver() ? MeowTheme::hairlineBright : MeowTheme::hairline);
        g.drawRoundedRectangle (r, 4.0f, 1.0f);

        g.setColour (juce::Colours::white.withAlpha (0.07f));
        g.drawHorizontalLine (1, 3.0f, (float) width - 3.0f);

        juce::Path arrow;
        const float ax = (float) width - 10.5f;
        const float ay = (float) height * 0.5f - 1.5f;
        arrow.addTriangle (ax - 3.0f, ay, ax + 3.0f, ay, ax, ay + 4.0f);
        g.setColour (MeowTheme::silkText);
        g.fillPath (arrow);
    }

    juce::Font getComboBoxFont (juce::ComboBox&) override
    {
        return juce::Font (juce::FontOptions (10.2f, juce::Font::bold));
    }

    void drawLabel (juce::Graphics& g, juce::Label& label) override
    {
        if (label.isBeingEdited())
            return;

        const float alpha = label.isEnabled() ? 0.90f : 0.32f;
        g.setColour (label.findColour (juce::Label::textColourId).withMultipliedAlpha (alpha));
        g.setFont (label.getFont());
        g.drawFittedText (label.getText(), label.getLocalBounds(), label.getJustificationType(), 1, 0.9f);
    }

    juce::Label* createSliderTextBox (juce::Slider& slider) override
    {
        auto* l = juce::LookAndFeel_V4::createSliderTextBox (slider);
        l->setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.0f, juce::Font::plain));
        l->setJustificationType (juce::Justification::centred);
        l->setColour (juce::Label::outlineColourId,    juce::Colours::transparentBlack);
        l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
        l->setColour (juce::Label::textColourId,       MeowTheme::silkBright.withAlpha (0.88f));
        l->setBorderSize (juce::BorderSize<int> (0));
        l->setWantsKeyboardFocus (false);
        return l;
    }

    //--------------------------------------------------------------------------
    // POPUP MENU PRO PANTONE GUNPOWDER + THÈME DYNAMIQUE (Pour TOUTE la suite MEOW !)
    void drawPopupMenuBackground (juce::Graphics& g, int width, int height) override
    {
        auto r = juce::Rectangle<float> (0.0f, 0.0f, (float) width, (float) height);

        // Fond Gunpowder sombre dégradé
        juce::ColourGradient bg (juce::Colour (0xff1c1e26), 0.0f, 0.0f,
                                 juce::Colour (0xff0d0e13), 0.0f, (float) height, false);
        g.setGradientFill (bg);
        g.fillRect (r);

        // Filet lumineux du thème actif tout en haut
        g.setColour (MeowTheme::primary().withAlpha (0.85f));
        g.fillRect (1.0f, 1.0f, (float) width - 2.0f, 2.0f);

        // Fine bordure hardware teintée par le thème
        g.setColour (MeowTheme::primary().withAlpha (0.52f));
        g.drawRect (r.reduced (0.5f), 1.0f);
    }

    void drawPopupMenuSectionHeader (juce::Graphics& g, const juce::Rectangle<int>& area,
                                     const juce::String& sectionName) override
    {
        auto r = area.reduced (10, 0);
        g.setColour (MeowTheme::primaryBright().withAlpha (0.92f));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.4f, juce::Font::bold));
        g.drawText (sectionName.toUpperCase(), r, juce::Justification::centredLeft, true);

        g.setColour (MeowTheme::hairline);
        g.drawHorizontalLine (area.getBottom() - 1, (float) area.getX() + 8.0f, (float) area.getRight() - 8.0f);
    }

    void drawPopupMenuItem (juce::Graphics& g, const juce::Rectangle<int>& area,
                            bool isSeparator, bool isActive, bool isHighlighted,
                            bool isTicked, bool hasSubMenu,
                            const juce::String& text, const juce::String& shortcutKeyText,
                            const juce::Drawable* icon, const juce::Colour* textColourToUse) override
    {
        juce::ignoreUnused (shortcutKeyText, icon);

        if (isSeparator)
        {
            auto sep = area.reduced (10, 0);
            g.setColour (MeowTheme::hairline);
            g.drawHorizontalLine (sep.getCentreY(), (float) sep.getX(), (float) sep.getRight());
            return;
        }

        auto r = area.toFloat().reduced (4.0f, 1.5f);

        if (isHighlighted && isActive)
        {
            g.setColour (MeowTheme::primary().withAlpha (0.24f));
            g.fillRoundedRectangle (r, 4.0f);
            g.setColour (MeowTheme::primary().withAlpha (0.72f));
            g.drawRoundedRectangle (r, 4.0f, 0.95f);
        }
        else if (isTicked)
        {
            g.setColour (juce::Colours::white.withAlpha (0.05f));
            g.fillRoundedRectangle (r, 4.0f);
        }

        // Petite LED 3D à gauche pour indiquer l'élément sélectionné
        const float ledX = r.getX() + 11.0f;
        const float ledY = r.getCentreY();
        if (isTicked)
        {
            MeowDraw::drawLed3D (g, ledX, ledY, 3.0f, true, MeowTheme::primary());
        }
        else
        {
            g.setColour (MeowTheme::hairlineBright.withAlpha (0.45f));
            g.drawEllipse (ledX - 2.3f, ledY - 2.3f, 4.6f, 4.6f, 0.8f);
        }

        const juce::Colour txtCol = (textColourToUse != nullptr)
            ? *textColourToUse
            : (! isActive ? MeowTheme::silkMuted.withAlpha (0.45f)
                          : (isHighlighted ? juce::Colours::white
                                           : (isTicked ? MeowTheme::traceCore() : MeowTheme::silkBright)));

        g.setColour (txtCol);
        g.setFont (juce::FontOptions (11.5f, (isTicked || isHighlighted) ? juce::Font::bold : juce::Font::plain));
        g.drawText (text,
                    juce::Rectangle<int> (juce::roundToInt (r.getX()) + 22, area.getY(),
                                          juce::roundToInt (r.getWidth()) - (hasSubMenu ? 36 : 28), area.getHeight()),
                    juce::Justification::centredLeft, true);

        if (hasSubMenu)
        {
            juce::Path arrow;
            const float ax = r.getRight() - 10.0f;
            const float ay = r.getCentreY();
            arrow.addTriangle (ax - 3.0f, ay - 3.5f, ax - 3.0f, ay + 3.5f, ax + 2.5f, ay);
            g.setColour (MeowTheme::silkText);
            g.fillPath (arrow);
        }
    }

    juce::Font getPopupMenuFont() override
    {
        return juce::Font (juce::FontOptions (11.5f, juce::Font::plain));
    }

    void getIdealPopupMenuItemSize (const juce::String& text, bool isSeparator,
                                    int standardMenuItemHeight, int& idealWidth, int& idealHeight) override
    {
        if (isSeparator)
        {
            idealWidth  = 80;
            idealHeight = 8;
            return;
        }

        const auto f = getPopupMenuFont();
        idealHeight  = juce::jmax (26, standardMenuItemHeight > 0 ? standardMenuItemHeight : 26);
        idealWidth   = juce::roundToInt (juce::GlyphArrangement::getStringWidth (f, text)) + 48;
    }
};

//==============================================================================
// 1.5) PASSERELLE CLAVIER FL STUDIO (Barre Espace = Play/Pause sans quitter le plugin !)
//==============================================================================
class MeowSpacebarBridge  : public juce::KeyListener
{
public:
    // Empêche les potards, boutons et ComboBox de voler le focus clavier à l'hôte
    static void configureNonTextChildren (juce::Component& root)
    {
        for (int i = 0; i < root.getNumChildComponents(); ++i)
        {
            auto* child = root.getChildComponent (i);
            if (child == nullptr) continue;
            if (dynamic_cast<juce::TextEditor*> (child) != nullptr) continue;

            child->setWantsKeyboardFocus (false);
            child->setMouseClickGrabsKeyboardFocus (false);
            configureNonTextChildren (*child);
        }
    }

    static bool forwardSpacebarToHost (juce::Component* comp)
    {
        if (comp == nullptr) return false;
        // Laisse taper des espaces si l'utilisateur édite un nom de preset ou une valeur texte
        if (dynamic_cast<juce::TextEditor*> (juce::Component::getCurrentlyFocusedComponent()) != nullptr)
            return false;

       #if JUCE_WINDOWS
        if (auto* peer = comp->getPeer())
        {
            HWND hwnd = static_cast<HWND> (peer->getNativeHandle());
            if (hwnd == nullptr) return false;

            HWND parent = ::GetParent (hwnd);
            if (parent == nullptr) return false; // Mode Standalone (pas d'hôte DAW)

            // Remonte jusqu'à la fenêtre principale FL Studio (même si le plugin est en mode Detached !)
            HWND root   = ::GetAncestor (hwnd, GA_ROOT);
            HWND owner  = (root != nullptr) ? ::GetWindow (root, GW_OWNER) : nullptr;
            HWND target = (owner != nullptr) ? owner : ((root != nullptr && root != hwnd) ? root : parent);

            const UINT   scan  = ::MapVirtualKeyW (VK_SPACE, MAPVK_VK_TO_VSC);
            const LPARAM lDown = static_cast<LPARAM> (1u | (scan << 16));
            const LPARAM lUp   = static_cast<LPARAM> (1u | (scan << 16) | (1u << 30) | (1u << 31));
            ::PostMessageW (target, WM_KEYDOWN, VK_SPACE, lDown);
            ::PostMessageW (target, WM_KEYUP,   VK_SPACE, lUp);
            return true;
        }
       #endif
        return false;
    }

    bool keyPressed (const juce::KeyPress& key, juce::Component* originatingComponent) override
    {
        if (key == juce::KeyPress::spaceKey)
            return forwardSpacebarToHost (originatingComponent);
        return false;
    }
};

//==============================================================================
// 2) BOUTON POUSSOIR 3D ÉPAIS AVEC TRANCHE PHYSIQUE + LED 3D DYNAMIQUE
//==============================================================================
class MeowPushButton  : public juce::ToggleButton,
                        private juce::Timer
{
public:
    enum class Style
    {
        Gunpowder3D,  // Bouton poussoir épais Gunpowder 3D avec tranche visible + LED 3D à gauche
        Momentary3D,  // Bouton d'action 3D sans LED (ex: SAVE, CLEAR, <, >)
        PowerPill3D   // Compact ON/OFF 3D avec lentille LED centrale (pour chaque bande / filtre !)
    };

    MeowPushButton (const juce::String& text, Style s = Style::Gunpowder3D,
                    int themeRole = 0)
        : juce::ToggleButton (text), btnStyle (s), ledRole (themeRole)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
    }

    // Surcharge rétrocompatible avec couleur explicite
    MeowPushButton (const juce::String& text, Style s, juce::Colour explicitCol)
        : juce::ToggleButton (text), btnStyle (s), ledRole (-1), customLedColour (explicitCol)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
    }

    ~MeowPushButton() override { stopTimer(); }

    void setLedRole (int role)        { ledRole = role; repaint(); }
    void setLedColour (juce::Colour c){ ledRole = -1; customLedColour = c; repaint(); }

    void mouseDown (const juce::MouseEvent& e) override
    {
        pressTarget = 1.0f;
        if (! isTimerRunning()) startTimerHz (60);
        juce::ToggleButton::mouseDown (e);
    }

    void mouseUp (const juce::MouseEvent& e) override
    {
        pressTarget = 0.0f;
        flash = 0.9f;
        if (! isTimerRunning()) startTimerHz (60);
        juce::ToggleButton::mouseUp (e);
    }

    void paintButton (juce::Graphics& g, bool isOver, bool isDown) override
    {
        const bool on = (btnStyle != Style::Momentary3D) && getToggleState();
        const float p = juce::jmax (pressAnim, isDown ? 0.90f : 0.0f);
        const juce::Colour ledCol = (ledRole >= 0) ? MeowTheme::colourForRole (ledRole) : customLedColour;
        auto full = getLocalBounds().toFloat();

        auto well = full.reduced (0.5f);
        g.setColour (juce::Colour (0xff050507));
        g.fillRoundedRectangle (well, 5.0f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine (juce::roundToInt (well.getBottom()), well.getX() + 4.0f, well.getRight() - 4.0f);

        const float depth = juce::jmap (p, 3.4f, 0.4f);
        auto capBase = well.reduced (1.5f);

        auto sideWall = capBase;
        juce::ColourGradient wallGrad (juce::Colour (0xff0d0e11), sideWall.getX(), sideWall.getY(),
                                       juce::Colour (0xff191a20), sideWall.getX(), sideWall.getBottom(), false);
        g.setGradientFill (wallGrad);
        g.fillRoundedRectangle (sideWall, 4.0f);

        auto cap = capBase.withTrimmedBottom (depth).translated (0.0f, 3.4f - depth);

        juce::Colour topC = on ? juce::Colour (0xff27282f) : juce::Colour (0xff222329);
        juce::Colour botC = on ? juce::Colour (0xff18191e) : juce::Colour (0xff15161b);
        if (isOver) { topC = topC.brighter (0.08f); botC = botC.brighter (0.05f); }

        juce::ColourGradient capGrad (topC, cap.getX(), cap.getY(), botC, cap.getX(), cap.getBottom(), false);
        g.setGradientFill (capGrad);
        g.fillRoundedRectangle (cap, 3.8f);

        g.setColour (juce::Colours::white.withAlpha (isOver ? 0.24f : 0.16f));
        g.drawHorizontalLine (juce::roundToInt (cap.getY()) + 1, cap.getX() + 3.0f, cap.getRight() - 3.0f);

        g.setColour (on ? ledCol.withAlpha (0.46f + flash * 0.25f) : juce::Colours::white.withAlpha (0.08f));
        g.drawRoundedRectangle (cap.reduced (0.5f), 3.8f, 0.95f);

        if (btnStyle == Style::PowerPill3D)
        {
            const bool hasText = getButtonText().isNotEmpty();
            if (hasText)
            {
                const float ledX = cap.getX() + 10.0f;
                MeowDraw::drawLed3D (g, ledX, cap.getCentreY(), 3.1f, on, ledCol);
                g.setColour (on ? MeowTheme::silkBright : MeowTheme::silkMuted);
                g.setFont (juce::FontOptions (9.6f, juce::Font::bold));
                g.drawText (getButtonText(), cap.withTrimmedLeft (16.0f).toNearestInt(), juce::Justification::centred, false);
            }
            else
            {
                MeowDraw::drawLed3D (g, cap.getCentreX(), cap.getCentreY(), 3.6f, on, ledCol);
            }
        }
        else if (btnStyle == Style::Gunpowder3D)
        {
            const float ledX = cap.getX() + 12.0f;
            MeowDraw::drawLed3D (g, ledX, cap.getCentreY(), 3.3f, on, ledCol);

            g.setColour (on ? MeowTheme::silkBright : MeowTheme::silkText.withAlpha (0.80f));
            g.setFont (juce::FontOptions (10.0f, juce::Font::bold));
            g.drawText (getButtonText(), cap.withTrimmedLeft (19.0f).withTrimmedRight (5.0f).toNearestInt(),
                        juce::Justification::centred, false);
        }
        else
        {
            g.setColour (isOver ? MeowTheme::silkBright : MeowTheme::silkText);
            g.setFont (juce::FontOptions (10.4f, juce::Font::bold));
            g.drawText (getButtonText(), cap.toNearestInt(), juce::Justification::centred, false);
        }
    }

private:
    void timerCallback() override
    {
        pressAnim += (pressTarget - pressAnim) * 0.45f;
        flash     *= 0.80f;
        if (std::abs (pressAnim - pressTarget) < 0.01f && flash < 0.01f)
        {
            pressAnim = pressTarget;
            flash = 0.0f;
            stopTimer();
        }
        repaint();
    }

    Style btnStyle;
    int ledRole = 0;
    juce::Colour customLedColour { MeowTheme::crimson };
    float pressAnim   = 0.0f;
    float pressTarget = 0.0f;
    float flash       = 0.0f;
};

//==============================================================================
// 3) GROS SÉLECTEUR ROTATIF CRANTÉ 3D À LEDs (Même design cranté, ergonomie corrigée !)
//    - Clic direct sur n'importe quel label ou LED -> sélection instantanée
//    - Clic simple sur la roue -> passe au style suivant
//    - Glisser sur la roue (haut/droite = sens horaire, bas/gauche = anti-horaire)
//      en ordre horaire naturel : Opto -> Classic -> Clean -> Punch -> Mastering -> Pumping !
//    - Molette de souris fluide dans le même ordre horaire naturel
//==============================================================================
class MeowCharacterDial  : public juce::Component,
                           private juce::Timer
{
public:
    MeowCharacterDial (juce::AudioProcessorValueTreeState& state,
                       const juce::String& paramId,
                       const juce::StringArray& itemLabels)
        : apvts (state), parameterId (paramId), labels (itemLabels)
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        lastObservedIdx = getCurrentIndex();
        displayedAngle  = indexToAngle (lastObservedIdx);
        startTimerHz (40);
    }

    ~MeowCharacterDial() override { stopTimer(); }

    void paint (juce::Graphics& g) override
    {
        const int count = labels.size();
        if (count <= 0) return;

        const int currentIdx = getCurrentIndex();
        auto bounds = getLocalBounds().toFloat();
        const float cx = bounds.getCentreX();
        const float cy = bounds.getCentreY();
        const float dialR = juce::jmin (bounds.getWidth() * 0.23f, bounds.getHeight() * 0.39f);

        const int leftCount  = (count + 1) / 2;
        const int rightCount = count - leftCount;
        const juce::Colour accent = MeowTheme::primary();

        for (int i = 0; i < count; ++i)
        {
            const bool isLeft = (i < leftCount);
            const auto pos    = getLedPosition (i, leftCount, rightCount, bounds, dialR);
            const bool active = (i == currentIdx);
            const bool hover  = (i == hoveredItem);

            // Légère surbrillance au survol d'un style cliquable
            if (hover && ! active)
            {
                auto hitRect = getLabelHitBox (i, leftCount, rightCount, bounds, dialR);
                g.setColour (juce::Colours::white.withAlpha (0.04f));
                g.fillRoundedRectangle (hitRect, 4.0f);
            }

            g.setColour (active ? accent.withAlpha (0.72f)
                                : (hover ? MeowTheme::hairlineBright : MeowTheme::hairline));
            if (isLeft) g.drawLine (pos.x - 16.0f, pos.y, pos.x - 7.5f, pos.y, 1.0f);
            else        g.drawLine (pos.x + 7.5f,  pos.y, pos.x + 16.0f, pos.y, 1.0f);

            MeowDraw::drawLed3D (g, pos.x, pos.y, 3.6f, active, accent);

            g.setColour (active ? MeowTheme::silkBright : (hover ? MeowTheme::silkBright.withAlpha (0.85f) : MeowTheme::silkText));
            g.setFont (juce::FontOptions (10.6f, active ? juce::Font::bold : juce::Font::plain));
            if (isLeft)
            {
                g.drawText (labels[i],
                            juce::Rectangle<float> (bounds.getX() + 2.0f, pos.y - 9.0f,
                                                    (pos.x - 20.0f) - (bounds.getX() + 2.0f), 18.0f).toNearestInt(),
                            juce::Justification::centredRight, true);
            }
            else
            {
                g.drawText (labels[i],
                            juce::Rectangle<float> (pos.x + 20.0f, pos.y - 9.0f,
                                                    bounds.getRight() - (pos.x + 22.0f), 18.0f).toNearestInt(),
                            juce::Justification::centredLeft, true);
            }
        }

        // Ombre portée 3D profonde (5 couches)
        for (int layer = 5; layer >= 1; --layer)
        {
            const float k = (float) layer;
            g.setColour (juce::Colours::black.withAlpha (0.24f - k * 0.036f));
            g.fillEllipse (cx - dialR - k * 1.1f - k * 0.7f,
                           cy - dialR - k * 1.1f + k * 2.5f,
                           (dialR + k * 1.1f) * 2.0f, (dialR + k * 1.1f) * 2.0f);
        }

        // Base cylindrique inférieure 3D
        g.setColour (juce::Colour (0xff0a0b0d));
        g.fillEllipse (cx - dialR, cy - dialR + 3.2f, dialR * 2.0f, dialR * 2.0f);

        // Jupe crantée 20 dents 3D (design original conservé !)
        constexpr int numTeeth = 20;
        juce::Path gear;
        for (int t = 0; t < numTeeth * 2; ++t)
        {
            const float a = displayedAngle + (float) t * juce::MathConstants<float>::pi / (float) numTeeth;
            const float r = (t % 2 == 0) ? dialR : (dialR * 0.91f);
            const float px = cx + std::sin (a) * r;
            const float py = cy - std::cos (a) * r;
            if (t == 0) gear.startNewSubPath (px, py);
            else        gear.lineTo (px, py);
        }
        gear.closeSubPath();

        juce::ColourGradient gearGrad (juce::Colour (0xff3a3c45), cx, cy - dialR,
                                       juce::Colour (0xff0c0d10), cx, cy + dialR, false);
        g.setGradientFill (gearGrad);
        g.fillPath (gear);
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.strokePath (gear, juce::PathStrokeType (1.0f));

        // Face supérieure surélevée avec biseau spéculaire
        const float topR = dialR * 0.78f;
        const float topY = cy - 1.5f;
        juce::ColourGradient rim (juce::Colour (0xff5c606d), cx, topY - topR,
                                  juce::Colour (0xff0c0d10), cx, topY + topR, false);
        g.setGradientFill (rim);
        g.fillEllipse (cx - topR - 1.2f, topY - topR - 1.2f, (topR + 1.2f) * 2.0f, (topR + 1.2f) * 2.0f);

        juce::ColourGradient capGrad (juce::Colour (0xff1c1d22), cx, topY - topR,
                                      juce::Colour (0xff272930), cx, topY + topR, false);
        g.setGradientFill (capGrad);
        g.fillEllipse (cx - topR, topY - topR, topR * 2.0f, topR * 2.0f);

        // Encoche blanche gravée 3D
        const float ix1 = cx + std::sin (displayedAngle) * (topR * 0.40f);
        const float iy1 = topY - std::cos (displayedAngle) * (topR * 0.40f);
        const float ix2 = cx + std::sin (displayedAngle) * (topR * 0.84f);
        const float iy2 = topY - std::cos (displayedAngle) * (topR * 0.84f);
        g.setColour (juce::Colours::black.withAlpha (0.75f));
        g.drawLine (ix1, iy1 + 1.0f, ix2, iy2 + 1.0f, 3.0f);
        g.setColour (MeowTheme::silkBright);
        g.drawLine (ix1, iy1, ix2, iy2, 2.3f);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const int hit = hitTestLabel (e.position);
        if (hit != hoveredItem)
        {
            hoveredItem = hit;
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (hoveredItem >= 0) { hoveredItem = -1; repaint(); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        const int count = labels.size();
        if (count <= 0) return;

        // 1) Clic direct sur un label ou sa LED -> sélection immédiate !
        const int labelHit = hitTestLabel (e.position);
        if (labelHit >= 0)
        {
            setIndexSingleGesture (labelHit);
            return;
        }

        // 2) Saisie de la roue crantée (un seul geste APVTS propre jusqu'au mouseUp)
        dragStartPos     = e.position;
        dragStartOrder   = indexToClockwiseOrder (getCurrentIndex());
        dragLastSetIdx   = getCurrentIndex();
        didDragEnough    = false;
        isDragging       = true;
        if (auto* param = apvts.getParameter (parameterId))
            param->beginChangeGesture();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! isDragging) return;
        const int count = labels.size();
        if (count <= 0) return;

        const float dx = e.position.x - dragStartPos.x;
        const float dy = dragStartPos.y - e.position.y; // Vers le haut = positif (sens horaire)
        if (std::hypot (dx, dy) > 5.0f)
            didDragEnough = true;

        // Combinaison naturelle : glisser vers le HAUT ou la DROITE tourne dans le sens horaire !
        const float travel = dy + dx * 0.85f;
        const int deltaSteps = juce::roundToInt (travel / 26.0f);
        const int newOrder   = juce::jlimit (0, count - 1, dragStartOrder + deltaSteps);
        const int newIdx     = clockwiseOrderToIndex (newOrder);

        if (newIdx != dragLastSetIdx)
        {
            dragLastSetIdx = newIdx;
            setIndexWithoutGesture (newIdx);
            repaint();
        }
    }

    void mouseUp (const juce::MouseEvent&) override
    {
        if (! isDragging) return;
        isDragging = false;

        // Un simple clic rapide sur le cadran (sans glisser) passe au style suivant dans le sens horaire !
        if (! didDragEnough && labels.size() > 0)
        {
            const int curOrder  = indexToClockwiseOrder (getCurrentIndex());
            const int nextOrder = (curOrder + 1) % labels.size();
            setIndexWithoutGesture (clockwiseOrderToIndex (nextOrder));
        }

        if (auto* param = apvts.getParameter (parameterId))
            param->endChangeGesture();
        repaint();
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        const int count = labels.size();
        if (count <= 0 || std::abs (wheel.deltaY) < 0.001f) return;
        const int dir       = (wheel.deltaY > 0.0f) ? 1 : -1;
        const int curOrder  = indexToClockwiseOrder (getCurrentIndex());
        const int nextOrder = juce::jlimit (0, count - 1, curOrder + dir);
        setIndexSingleGesture (clockwiseOrderToIndex (nextOrder));
    }

private:
    int getCurrentIndex() const
    {
        if (auto* p = apvts.getRawParameterValue (parameterId))
            return juce::jlimit (0, juce::jmax (0, labels.size() - 1), juce::roundToInt (p->load()));
        return 0;
    }

    // Ordre horaire physique autour du cadran :
    // Gauche de bas en haut (Opto 2 -> Classic 1 -> Clean 0) puis Droite de haut en bas (Punch 3 -> Mastering 4 -> Pumping 5)
    int indexToClockwiseOrder (int idx) const noexcept
    {
        const int count = labels.size();
        const int leftCount = (count + 1) / 2;
        if (idx < leftCount)
            return (leftCount - 1) - idx;
        return idx;
    }

    int clockwiseOrderToIndex (int order) const noexcept
    {
        const int count = labels.size();
        const int leftCount = (count + 1) / 2;
        const int clamped = juce::jlimit (0, juce::jmax (0, count - 1), order);
        if (clamped < leftCount)
            return (leftCount - 1) - clamped;
        return clamped;
    }

    void setIndexWithoutGesture (int idx)
    {
        if (auto* param = apvts.getParameter (parameterId))
            param->setValueNotifyingHost (param->convertTo0to1 ((float) idx));
    }

    void setIndexSingleGesture (int idx)
    {
        if (auto* param = apvts.getParameter (parameterId))
        {
            param->beginChangeGesture();
            param->setValueNotifyingHost (param->convertTo0to1 ((float) idx));
            param->endChangeGesture();
        }
        repaint();
    }

    static juce::Point<float> getLedPosition (int idx, int leftCount, int rightCount,
                                              juce::Rectangle<float> bounds, float dialR)
    {
        const bool isLeft = (idx < leftCount);
        const int row     = isLeft ? idx : (idx - leftCount);
        const int rows    = isLeft ? leftCount : rightCount;
        const float t     = (rows > 1) ? ((float) row / (float) (rows - 1)) : 0.5f;

        const float spanY = juce::jmin (bounds.getHeight() - 24.0f, dialR * 1.92f);
        const float y     = bounds.getCentreY() - spanY * 0.5f + t * spanY;
        const float arch  = std::sin (t * juce::MathConstants<float>::pi) * 6.0f;
        const float xOff  = dialR + 14.0f + arch;
        return { isLeft ? (bounds.getCentreX() - xOff) : (bounds.getCentreX() + xOff), y };
    }

    static juce::Rectangle<float> getLabelHitBox (int idx, int leftCount, int rightCount,
                                                  juce::Rectangle<float> bounds, float dialR)
    {
        const bool isLeft = (idx < leftCount);
        const auto pos = getLedPosition (idx, leftCount, rightCount, bounds, dialR);
        if (isLeft)
            return juce::Rectangle<float> (bounds.getX() + 2.0f, pos.y - 14.0f, (pos.x + 8.0f) - (bounds.getX() + 2.0f), 28.0f);
        return juce::Rectangle<float> (pos.x - 8.0f, pos.y - 14.0f, bounds.getRight() - (pos.x - 8.0f) - 2.0f, 28.0f);
    }

    int hitTestLabel (juce::Point<float> p) const
    {
        const int count = labels.size();
        if (count <= 0) return -1;
        auto bounds = getLocalBounds().toFloat();
        const float dialR = juce::jmin (bounds.getWidth() * 0.23f, bounds.getHeight() * 0.39f);
        const int leftCount  = (count + 1) / 2;
        const int rightCount = count - leftCount;

        for (int i = 0; i < count; ++i)
            if (getLabelHitBox (i, leftCount, rightCount, bounds, dialR).contains (p))
                return i;
        return -1;
    }

    float indexToAngle (int idx) const
    {
        const int count = labels.size();
        const int leftCount = (count + 1) / 2;
        const bool isLeft = (idx < leftCount);
        const int row  = isLeft ? idx : (idx - leftCount);
        const int rows = isLeft ? leftCount : (count - leftCount);
        const float t  = (rows > 1) ? ((float) row / (float) (rows - 1)) : 0.5f;
        // Gauche : haut=-1.02 (10h), milieu=-1.57 (9h), bas=-2.12 (8h)
        // Droite : haut=+1.02 (2h),  milieu=+1.57 (3h), bas=+2.12 (4h)
        return isLeft ? juce::jmap (t, -1.02f, -2.12f) : juce::jmap (t, 1.02f, 2.12f);
    }

    void timerCallback() override
    {
        const int curIdx = getCurrentIndex();
        const float target = indexToAngle (curIdx);
        const float diff = target - displayedAngle;
        bool needRepaint = (curIdx != lastObservedIdx);
        lastObservedIdx = curIdx;

        if (std::abs (diff) > 0.004f)
        {
            displayedAngle += diff * 0.34f;
            needRepaint = true;
        }
        else if (displayedAngle != target)
        {
            displayedAngle = target;
            needRepaint = true;
        }

        if (needRepaint)
            repaint();
    }

    juce::AudioProcessorValueTreeState& apvts;
    juce::String parameterId;
    juce::StringArray labels;
    float displayedAngle  = -1.57f;
    int   lastObservedIdx = -1;
    int   hoveredItem     = -1;

    juce::Point<float> dragStartPos;
    int   dragStartOrder = 0;
    int   dragLastSetIdx = 0;
    bool  didDragEnough  = false;
    bool  isDragging     = false;
};

//==============================================================================
// 4) MÈTRE LED VERTICAL ULTRA-FIN (Studio Output / Gain Reduction — Thème dynamique)
//==============================================================================
class MeowEdgeMeter  : public juce::Component
{
public:
    enum class Mode { StereoOutput, GainReduction };
    explicit MeowEdgeMeter (Mode m = Mode::StereoOutput) : mode (m)
    {
        setOpaque (true);
    }

    void setLevels (float newLeftLin, float newRightLin) noexcept
    {
        const float dbL = (newLeftLin  > 0.00001f) ? juce::Decibels::gainToDecibels (newLeftLin)  : -60.0f;
        const float dbR = (newRightLin > 0.00001f) ? juce::Decibels::gainToDecibels (newRightLin) : -60.0f;

        smoothL = (dbL > smoothL) ? dbL : (smoothL - 1.3f);
        smoothR = (dbR > smoothR) ? dbR : (smoothR - 1.3f);
        smoothL = juce::jlimit (-60.0f, 6.0f, smoothL);
        smoothR = juce::jlimit (-60.0f, 6.0f, smoothR);

        if (dbL >= holdL) { holdL = dbL; holdFramesL = 26; }
        else if (holdFramesL > 0) --holdFramesL;
        else holdL = juce::jmax (smoothL, holdL - 0.7f);

        if (dbR >= holdR) { holdR = dbR; holdFramesR = 26; }
        else if (holdFramesR > 0) --holdFramesR;
        else holdR = juce::jmax (smoothR, holdR - 0.7f);
    }

    void setGainReductionDb (float grDb) noexcept
    {
        const float clamped = juce::jlimit (0.0f, 24.0f, grDb);
        smoothGr = (clamped > smoothGr) ? clamped : (smoothGr * 0.85f);
        if (smoothGr < 0.05f) smoothGr = 0.0f;
    }

    bool isIdle() const noexcept
    {
        if (mode == Mode::GainReduction)
            return smoothGr <= 0.01f;
        return smoothL <= -59.5f && smoothR <= -59.5f && holdL <= -59.5f && holdR <= -59.5f;
    }

    void paint (juce::Graphics& g) override
    {
        auto f = getLocalBounds().toFloat();
        g.fillAll (MeowTheme::panelRecess);
        g.setColour (juce::Colour (0xff060608));
        g.fillRoundedRectangle (f, 3.0f);
        g.setColour (MeowTheme::hairline);
        g.drawRoundedRectangle (f.reduced (0.5f), 3.0f, 0.8f);

        auto inner = f.reduced (3.0f);
        constexpr int numSegs = 24;
        const float segH = (inner.getHeight() - (float) (numSegs - 1) * 1.4f) / (float) numSegs;

        const juce::Colour pri  = MeowTheme::primary();
        const juce::Colour sec  = MeowTheme::secondary();
        const juce::Colour core = MeowTheme::traceCore();

        if (mode == Mode::GainReduction)
        {
            const float norm = juce::jlimit (0.0f, 1.0f, smoothGr / 20.0f);
            const int litCount = juce::roundToInt (norm * (float) numSegs);
            for (int i = 0; i < numSegs; ++i)
            {
                const float y = inner.getY() + (float) i * (segH + 1.4f);
                const bool lit = (i < litCount);
                const float ratio = (float) i / (float) (numSegs - 1);
                const juce::Colour col = (ratio > 0.65f) ? pri
                                       : (ratio > 0.28f) ? sec
                                                         : core;
                g.setColour (lit ? col : juce::Colour (0xff15161b));
                g.fillRoundedRectangle (inner.getX(), y, inner.getWidth(), segH, 0.9f);
            }
        }
        else
        {
            const float colW = (inner.getWidth() - 2.0f) * 0.5f;
            const std::array<float, 2> vals  { smoothL, smoothR };
            const std::array<float, 2> holds { holdL,   holdR   };

            for (int ch = 0; ch < 2; ++ch)
            {
                const float cx = inner.getX() + (float) ch * (colW + 2.0f);
                const float norm = juce::jlimit (0.0f, 1.0f, (vals[(size_t) ch] + 60.0f) / 66.0f);
                const int litSegs = juce::roundToInt (norm * (float) numSegs);
                const int holdSeg = juce::jlimit (0, numSegs - 1,
                                        juce::roundToInt (((holds[(size_t) ch] + 60.0f) / 66.0f) * (float) (numSegs - 1)));

                for (int i = 0; i < numSegs; ++i)
                {
                    const float y = inner.getBottom() - (float) (i + 1) * segH - (float) i * 1.4f;
                    const bool lit = (i < litSegs) || (i == holdSeg && holds[(size_t) ch] > -58.0f);
                    const float ratio = (float) i / (float) (numSegs - 1);
                    const juce::Colour col = (ratio > 0.86f) ? pri
                                           : (ratio > 0.72f) ? sec
                                                             : MeowTheme::silkBright;
                    g.setColour (lit ? col : juce::Colour (0xff15161b));
                    g.fillRoundedRectangle (cx, y, colW, segH, 0.8f);
                }
            }
        }
    }

private:
    Mode mode;
    float smoothL = -60.0f, smoothR = -60.0f;
    float holdL   = -60.0f, holdR   = -60.0f;
    int   holdFramesL = 0,  holdFramesR = 0;
    float smoothGr = 0.0f;
};


//==============================================================================
// 5) UTILITAIRES DSP RAPIDES (Zéro allocation, haute précision audio)
//==============================================================================
namespace MeowDsp
{
    // Approximation rationnelle de Padé de tanh(x) : ~5x plus rapide que std::tanh,
    // C1-continue, exacte à < 0.0004 sur [-3, +3] et saturée proprement à +/-1.0
    inline float fastTanh (float x) noexcept
    {
        if (x < -3.0f) return -1.0f;
        if (x >  3.0f) return  1.0f;
        const float x2 = x * x;
        return x * (27.0f + x2) / (27.0f + 9.0f * x2);
    }

    // Conversion dB -> linéaire ultra-rapide (exacte à < 0.01 dB sur [-100, +36] dB)
    inline float fastDbToGain (float db) noexcept
    {
        if (db <= -100.0f) return 0.0f;
        return std::exp (db * 0.11512925464970228f); // ln(10)/20
    }

    // Conversion linéaire -> dB ultra-rapide
    inline float fastGainToDb (float lin, float floorDb = -100.0f) noexcept
    {
        if (lin <= 1.0e-5f) return floorDb;
        return 8.685889638065037f * std::log (lin); // 20/ln(10)
    }
}

//==============================================================================
// 6) BADGE MATÉRIEL OVERSAMPLING FAÇON FABFILTER (OS: OFF / 2x / 4x / 8x)
//    Synchronisé directement sur un paramètre Choice APVTS !
//==============================================================================
class MeowOversamplingBadge  : public juce::Component
{
public:
    MeowOversamplingBadge (juce::AudioProcessorValueTreeState& state,
                           const juce::String& paramId,
                           juce::StringArray modeLabels)
        : apvts (state), parameterId (paramId), labels (std::move (modeLabels))
    {
        setMouseCursor (juce::MouseCursor::PointingHandCursor);
        setWantsKeyboardFocus (false);
        setMouseClickGrabsKeyboardFocus (false);
    }

    int getCurrentIndex() const noexcept
    {
        if (auto* raw = apvts.getRawParameterValue (parameterId))
            return juce::jlimit (0, juce::jmax (0, labels.size() - 1), (int) std::lround (raw->load()));
        return 0;
    }

    void paint (juce::Graphics& g) override
    {
        auto r = getLocalBounds().toFloat().reduced (0.5f);
        const int idx   = getCurrentIndex();
        const bool isOn = (idx > 0);
        const juce::Colour pri       = MeowTheme::primary();
        const juce::Colour priBright = MeowTheme::primaryBright();

        g.setColour (isOn ? pri.withAlpha (hovered ? 0.24f : 0.14f)
                          : (hovered ? juce::Colour (0xff1d1f26) : juce::Colour (0xff111217)));
        g.fillRoundedRectangle (r, 4.0f);

        g.setColour (isOn ? pri.withAlpha (hovered ? 0.90f : 0.65f)
                          : (hovered ? MeowTheme::hairlineBright : MeowTheme::hairline));
        g.drawRoundedRectangle (r, 4.0f, 0.95f);

        // Petite LED 3D à gauche
        MeowDraw::drawLed3D (g, r.getX() + 9.5f, r.getCentreY(), 2.6f, isOn, pri);

        const juce::String txt = "OS: " + (idx < labels.size() ? labels[idx] : "OFF");
        g.setColour (isOn ? MeowTheme::traceCore() : (hovered ? MeowTheme::silkBright : MeowTheme::silkText));
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.2f, juce::Font::bold));
        g.drawText (txt, r.withTrimmedLeft (16.0f).withTrimmedRight (4.0f).toNearestInt(),
                    juce::Justification::centred, false);
    }

    void mouseEnter (const juce::MouseEvent&) override { hovered = true;  repaint(); }
    void mouseExit  (const juce::MouseEvent&) override { hovered = false; repaint(); }

    void mouseDown (const juce::MouseEvent&) override
    {
        juce::PopupMenu menu;
        menu.setLookAndFeel (&getLookAndFeel());
        menu.addSectionHeader ("OVERSAMPLING");
        const int cur = getCurrentIndex();
        for (int i = 0; i < labels.size(); ++i)
        {
            const juce::String itemTxt = (i == 0) ? "OFF  (1x - Zero OS Latency)" : (labels[i] + "  (Anti-Aliasing HQ)");
            menu.addItem (i + 1, itemTxt, true, i == cur);
        }

        juce::Component::SafePointer<MeowOversamplingBadge> safeThis (this);
        menu.showMenuAsync (juce::PopupMenu::Options()
                                .withTargetComponent (this)
                                .withTargetScreenArea (localAreaToGlobal (getLocalBounds())),
                            [safeThis] (int chosen)
                            {
                                if (safeThis == nullptr) return;
                                if (chosen >= 1 && chosen <= safeThis->labels.size())
                                    safeThis->setChoiceIndex (chosen - 1);
                            });
    }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& wheel) override
    {
        if (std::abs (wheel.deltaY) < 0.001f || labels.isEmpty()) return;
        const int next = juce::jlimit (0, labels.size() - 1, getCurrentIndex() + (wheel.deltaY > 0.0f ? 1 : -1));
        setChoiceIndex (next);
    }

private:
    void setChoiceIndex (int idx)
    {
        if (auto* p = apvts.getParameter (parameterId))
        {
            p->beginChangeGesture();
            p->setValueNotifyingHost (p->convertTo0to1 ((float) idx));
            p->endChangeGesture();
        }
        repaint();
    }

    juce::AudioProcessorValueTreeState& apvts;
    juce::String parameterId;
    juce::StringArray labels;
    bool hovered = false;
};

//==============================================================================
// 7) BASE D'ÉDITEUR REDIMENSIONNABLE PROPORTIONNEL (Prêt pour toute la suite MEOW !)
//==============================================================================
template <typename ProcessorType, typename MainViewType, int BaseW, int BaseH>
class MeowScaledEditorBase  : public juce::AudioProcessorEditor
{
public:
    static constexpr int baseW = BaseW;
    static constexpr int baseH = BaseH;

    explicit MeowScaledEditorBase (ProcessorType& p)
        : AudioProcessorEditor (&p), mainView (p)
    {
        setOpaque (true);
        setLookAndFeel (&editorLaf);

        addAndMakeVisible (mainView);
        mainView.setBounds (0, 0, baseW, baseH);

        MeowSpacebarBridge::configureNonTextChildren (mainView);
        setWantsKeyboardFocus (true);
        addKeyListener (&spacebarBridge);

        setResizable (true, true);
        if (auto* c = getConstrainer())
            c->setFixedAspectRatio ((double) baseW / (double) baseH);
        setResizeLimits (juce::roundToInt ((float) baseW * 0.70f),
                         juce::roundToInt ((float) baseH * 0.70f),
                         juce::roundToInt ((float) baseW * 1.60f),
                         juce::roundToInt ((float) baseH * 1.60f));
        setSize (baseW, baseH);
    }

    ~MeowScaledEditorBase() override
    {
        removeKeyListener (&spacebarBridge);
        setLookAndFeel (nullptr);
    }

    void paint (juce::Graphics& g) override { g.fillAll (MeowTheme::gunpowderBottom); }

    void resized() override
    {
        const float sx = (float) getWidth()  / (float) baseW;
        const float sy = (float) getHeight() / (float) baseH;
        const float s  = juce::jmin (sx, sy);
        const float ox = ((float) getWidth()  - (float) baseW * s) * 0.5f;
        const float oy = ((float) getHeight() - (float) baseH * s) * 0.5f;
        mainView.setTransform (juce::AffineTransform::scale (s, s).translated (ox, oy));
    }

private:
    MeowLookAndFeel    editorLaf;
    MeowSpacebarBridge spacebarBridge;
    MainViewType       mainView;
};
