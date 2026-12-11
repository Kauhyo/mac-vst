/*
  ==============================================================================

    MeowPresetManager.h  —  GESTIONNAIRE & NAVIGATEUR DE PRESETS PAR DOSSIERS
                            DE LA SUITE MEOW (v3)

    Fonctionnalités :
      - Presets d'usine (FACTORY) organisés en DOSSIERS (Init, Vocals, Drums,
        Bass, Guitar, Keys & Synth, Mix Bus, Mastering, FX...)
      - Presets utilisateur (USER) sauvegardés en vrais fichiers .xml dans :
          Documents\MEOW Audio\Presets\<PluginName>\
        (les sous-dossiers utilisateur créés sur le disque sont aussi scannés !)
      - Navigateur modal à 2 colonnes : Dossiers à gauche | Presets à droite
      - Couleurs 100 % synchronisées avec le thème de couleur actif

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "MeowUi.h"
#include <functional>
#include <map>
#include <vector>

//==============================================================================
struct MeowFactoryPreset
{
    juce::String category;                // Dossier (ex: "Drums", "Vocals", "Guitar"...)
    juce::String name;                    // Nom du preset
    std::map<juce::String, float> params; // paramId -> valeur réelle (Hz, dB, 0/1...)
};

struct MeowPresetItem
{
    juce::String category;
    juce::String name;
    bool isFactory = true;
    std::map<juce::String, float> factoryParams;
    juce::File userFile;
};

//==============================================================================
class MeowPresetManager
{
public:
    MeowPresetManager (juce::AudioProcessorValueTreeState& state,
                       const juce::String& pluginFolderName,
                       std::vector<MeowFactoryPreset> factoryList)
        : apvts (state),
          pluginName (pluginFolderName),
          factoryPresets (std::move (factoryList))
    {
        presetDir = juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                        .getChildFile ("MEOW Audio")
                        .getChildFile ("Presets")
                        .getChildFile (pluginName);
        presetDir.createDirectory();
        refreshList();
    }

    void refreshList()
    {
        items.clear();
        categories.clear();

        auto addCategoryOnce = [this] (const juce::String& cat)
        {
            if (cat.isNotEmpty() && ! categories.contains (cat))
                categories.add (cat);
        };

        for (const auto& fp : factoryPresets)
        {
            MeowPresetItem item;
            item.category      = fp.category.isNotEmpty() ? fp.category : "Factory";
            item.name          = fp.name;
            item.isFactory     = true;
            item.factoryParams = fp.params;
            addCategoryOnce (item.category);
            items.push_back (std::move (item));
        }

        if (presetDir.isDirectory())
        {
            auto files = presetDir.findChildFiles (juce::File::findFiles, true, "*.xml");
            files.sort();
            for (const auto& f : files)
            {
                MeowPresetItem item;
                const auto relParent = f.getParentDirectory().getRelativePathFrom (presetDir);
                item.category  = (relParent.isNotEmpty() && relParent != ".") ? relParent : "User";
                item.name      = f.getFileNameWithoutExtension();
                item.isFactory = false;
                item.userFile  = f;
                items.push_back (std::move (item));
            }
        }

        if (currentIndex >= (int) items.size())
            currentIndex = items.empty() ? -1 : 0;
        if (currentIndex < 0 && ! items.empty())
            currentIndex = 0;

        if (currentIndex >= 0 && currentIndex < (int) items.size())
            currentPresetName = items[(size_t) currentIndex].name;
    }

    const std::vector<MeowPresetItem>& getItems() const noexcept { return items; }
    const juce::StringArray& getCategories() const noexcept      { return categories; }
    int getCurrentIndex() const noexcept                         { return currentIndex; }
    juce::String getCurrentPresetName() const                    { return currentPresetName; }
    juce::File getPresetDirectory() const                        { return presetDir; }

    void resetAllParametersToDefault()
    {
        for (auto* p : apvts.processor.getParameters())
        {
            if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
            {
                ranged->beginChangeGesture();
                ranged->setValueNotifyingHost (ranged->getDefaultValue());
                ranged->endChangeGesture();
            }
        }
        currentIndex = items.empty() ? -1 : 0;
        currentPresetName = "Init (Default)";
        if (onPresetChanged) onPresetChanged();
    }

    bool loadPreset (int idx)
    {
        if (idx < 0 || idx >= (int) items.size())
            return false;

        const auto& item = items[(size_t) idx];
        if (item.isFactory)
        {
            for (auto* p : apvts.processor.getParameters())
                if (auto* ranged = dynamic_cast<juce::RangedAudioParameter*> (p))
                    ranged->setValueNotifyingHost (ranged->getDefaultValue());

            for (const auto& kv : item.factoryParams)
            {
                if (auto* ranged = apvts.getParameter (kv.first))
                {
                    ranged->beginChangeGesture();
                    ranged->setValueNotifyingHost (ranged->convertTo0to1 (kv.second));
                    ranged->endChangeGesture();
                }
            }
        }
        else
        {
            if (! item.userFile.existsAsFile())
                return false;
            std::unique_ptr<juce::XmlElement> xml (juce::XmlDocument::parse (item.userFile));
            if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
                return false;
            apvts.replaceState (juce::ValueTree::fromXml (*xml));
        }

        currentIndex = idx;
        currentPresetName = item.name;
        if (onPresetChanged) onPresetChanged();
        return true;
    }

    void loadNextPreset()
    {
        if (items.empty()) return;
        loadPreset ((currentIndex + 1) % (int) items.size());
    }

    void loadPrevPreset()
    {
        if (items.empty()) return;
        loadPreset ((currentIndex - 1 + (int) items.size()) % (int) items.size());
    }

    bool saveUserPreset (const juce::String& rawName)
    {
        const juce::String clean = juce::File::createLegalFileName (rawName.trim());
        if (clean.isEmpty())
            return false;

        presetDir.createDirectory();
        const juce::File target = presetDir.getChildFile (clean + ".xml");
        auto state = apvts.copyState();
        std::unique_ptr<juce::XmlElement> xml (state.createXml());
        if (xml == nullptr || ! xml->writeTo (target))
            return false;

        refreshList();
        for (int i = 0; i < (int) items.size(); ++i)
        {
            if (! items[(size_t) i].isFactory && items[(size_t) i].name.equalsIgnoreCase (clean))
            {
                currentIndex = i;
                currentPresetName = items[(size_t) i].name;
                break;
            }
        }

        if (onPresetChanged) onPresetChanged();
        return true;
    }

    bool deleteUserPreset (int idx)
    {
        if (idx < 0 || idx >= (int) items.size())
            return false;
        if (items[(size_t) idx].isFactory)
            return false;

        items[(size_t) idx].userFile.deleteFile();
        refreshList();
        if (onPresetChanged) onPresetChanged();
        return true;
    }

    std::function<void()> onPresetChanged;

private:
    juce::AudioProcessorValueTreeState& apvts;
    juce::String pluginName;
    std::vector<MeowFactoryPreset> factoryPresets;
    std::vector<MeowPresetItem>    items;
    juce::StringArray              categories;
    juce::File presetDir;
    int currentIndex = 0;
    juce::String currentPresetName { "Init" };
};

//==============================================================================
// FENÊTRE MODALE PRESET BROWSER À 2 COLONNES (Dossiers à gauche | Presets à droite)
//==============================================================================
class MeowPresetBrowserOverlay  : public juce::Component
{
public:
    explicit MeowPresetBrowserOverlay (MeowPresetManager& mgr)
        : manager (mgr),
          folderModel (*this),
          presetModel (*this)
    {
        setInterceptsMouseClicks (true, true);

        closeBtn.onClick = [this] { closeBrowser(); };
        addAndMakeVisible (closeBtn);

        initBtn.onClick = [this]
        {
            manager.resetAllParametersToDefault();
            refreshPresetRows();
        };
        addAndMakeVisible (initBtn);

        folderList.setModel (&folderModel);
        folderList.setRowHeight (28);
        folderList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff08090c));
        folderList.setColour (juce::ListBox::outlineColourId,    MeowTheme::hairline);
        folderList.setOutlineThickness (1);
        addAndMakeVisible (folderList);

        presetList.setModel (&presetModel);
        presetList.setRowHeight (29);
        presetList.setColour (juce::ListBox::backgroundColourId, juce::Colour (0xff0a0b0e));
        presetList.setColour (juce::ListBox::outlineColourId,    MeowTheme::hairline);
        presetList.setOutlineThickness (1);
        addAndMakeVisible (presetList);

        nameEditor.setTextToShowWhenEmpty ("New user preset name...", MeowTheme::silkMuted);
        nameEditor.setColour (juce::TextEditor::backgroundColourId,     juce::Colour (0xff0a0b0d));
        nameEditor.setColour (juce::TextEditor::textColourId,           MeowTheme::silkBright);
        nameEditor.setColour (juce::TextEditor::outlineColourId,        MeowTheme::hairline);
        nameEditor.setColour (juce::TextEditor::focusedOutlineColourId, MeowTheme::primary());
        nameEditor.setFont (juce::FontOptions (12.2f, juce::Font::plain));
        nameEditor.onReturnKey = [this] { handleSave(); };
        addAndMakeVisible (nameEditor);

        saveBtn  .onClick = [this] { handleSave();   };
        deleteBtn.onClick = [this] { handleDelete(); };
        addAndMakeVisible (saveBtn);
        addAndMakeVisible (deleteBtn);

        rebuildFolderList();
        setVisible (false);
    }

    void openBrowser (bool focusSaveField = false)
    {
        manager.refreshList();
        nameEditor.setColour (juce::TextEditor::focusedOutlineColourId, MeowTheme::primary());
        rebuildFolderList();
        refreshPresetRows();
        statusMessage = "User folder: Documents\\MEOW Audio\\Presets";
        setVisible (true);
        toFront (true);
        if (focusSaveField)
        {
            nameEditor.setText ("", false);
            nameEditor.grabKeyboardFocus();
        }
        repaint();
    }

    void closeBrowser()
    {
        setVisible (false);
        if (onClosed) onClosed();
    }

    std::function<void()> onClosed;

    void resized() override
    {
        const int boxW = juce::jmin (620, getWidth() - 48);
        const int boxH = juce::jmin (456, getHeight() - 48);
        dialogBox = getLocalBounds().withSizeKeepingCentre (boxW, boxH);

        auto inner = dialogBox.reduced (16, 14);
        auto topBar = inner.removeFromTop (30);
        closeBtn.setBounds (topBar.removeFromRight (74));
        topBar.removeFromRight (8);
        initBtn .setBounds (topBar.removeFromRight (66));

        inner.removeFromTop (12);
        auto bottomRow = inner.removeFromBottom (32);
        inner.removeFromBottom (18); // place pour statusMessage

        deleteBtn .setBounds (bottomRow.removeFromRight (74));
        bottomRow.removeFromRight (6);
        saveBtn   .setBounds (bottomRow.removeFromRight (78));
        bottomRow.removeFromRight (8);
        nameEditor.setBounds (bottomRow);

        // 2 colonnes : Dossiers à gauche (168 px) | Presets à droite
        auto leftCol = inner.removeFromLeft (168);
        inner.removeFromLeft (10);

        folderList.setBounds (leftCol.withTrimmedTop (18));
        presetList.setBounds (inner.withTrimmedTop (18));
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colours::black.withAlpha (0.74f));

        auto r = dialogBox.toFloat();

        for (int i = 4; i >= 1; --i)
        {
            g.setColour (juce::Colours::black.withAlpha (0.24f));
            g.fillRoundedRectangle (r.expanded ((float) i * 3.0f).translated (0.0f, (float) i * 2.0f), 10.0f);
        }

        juce::ColourGradient bg (MeowTheme::panelElevated,   r.getX(), r.getY(),
                                 MeowTheme::gunpowderBottom, r.getX(), r.getBottom(), false);
        g.setGradientFill (bg);
        g.fillRoundedRectangle (r, 8.0f);

        g.setColour (MeowTheme::bezelHi.withAlpha (0.85f));
        g.drawRoundedRectangle (r.reduced (0.5f), 8.0f, 1.2f);

        // Titre + liseré accent du thème
        g.setColour (MeowTheme::silkBright);
        g.setFont (juce::FontOptions (13.5f, juce::Font::bold));
        g.drawText ("PRESET BROWSER", dialogBox.getX() + 18, dialogBox.getY() + 14, 240, 28, juce::Justification::centredLeft);

        g.setColour (MeowTheme::primary().withAlpha (0.65f));
        g.fillRoundedRectangle ((float) dialogBox.getX() + 18.0f, (float) dialogBox.getY() + 42.0f, 96.0f, 1.8f, 0.9f);

        // En-têtes des 2 colonnes
        g.setColour (MeowTheme::silkMuted);
        g.setFont (juce::FontOptions (9.2f, juce::Font::bold));
        g.drawText ("FOLDERS", folderList.getX() + 2, folderList.getY() - 16, folderList.getWidth(), 14, juce::Justification::centredLeft);
        g.drawText ("PRESETS (" + juce::String ((int) filteredIndices.size()) + ")",
                    presetList.getX() + 2, presetList.getY() - 16, presetList.getWidth(), 14, juce::Justification::centredLeft);

        // Statut discret en bas
        g.setColour (MeowTheme::silkMuted);
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.3f, juce::Font::plain));
        g.drawText (statusMessage, dialogBox.getX() + 18, presetList.getBottom() + 3, dialogBox.getWidth() - 36, 14,
                    juce::Justification::centredLeft, true);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (! dialogBox.contains (e.getPosition()))
            closeBrowser();
    }

private:
    struct FolderEntry
    {
        juce::String label;
        juce::String matchCategory; // vide = All, "__USER__" = User presets
        int count = 0;
        bool isSpecial = false;
    };

    // Modèle de la liste des DOSSIERS (colonne gauche)
    struct FolderListModel  : public juce::ListBoxModel
    {
        explicit FolderListModel (MeowPresetBrowserOverlay& o) : owner (o) {}

        int getNumRows() override { return (int) owner.folders.size(); }

        void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
        {
            if (row < 0 || row >= (int) owner.folders.size()) return;
            const auto& f = owner.folders[(size_t) row];

            if (selected)
            {
                g.setColour (MeowTheme::primary().withAlpha (0.24f));
                g.fillRect (0, 0, width, height);
                g.setColour (MeowTheme::primary());
                g.fillRect (0, 0, 3, height);
            }

            // Petite icône de dossier vectorielle minimaliste
            const float ix = 11.0f;
            const float iy = (float) height * 0.5f - 4.5f;
            juce::Path icon;
            icon.startNewSubPath (ix, iy + 1.5f);
            icon.lineTo (ix + 4.5f, iy + 1.5f);
            icon.lineTo (ix + 6.0f, iy + 3.0f);
            icon.lineTo (ix + 11.5f, iy + 3.0f);
            icon.lineTo (ix + 11.5f, iy + 9.5f);
            icon.lineTo (ix, iy + 9.5f);
            icon.closeSubPath();

            g.setColour (selected ? MeowTheme::primaryBright()
                                  : (f.matchCategory == "__USER__" ? MeowTheme::secondary() : MeowTheme::silkMuted));
            g.strokePath (icon, juce::PathStrokeType (1.15f));

            g.setColour (selected ? MeowTheme::traceCore() : MeowTheme::silkBright.withAlpha (0.86f));
            g.setFont (juce::FontOptions (11.2f, selected ? juce::Font::bold : juce::Font::plain));
            g.drawText (f.label, 28, 0, width - 58, height, juce::Justification::centredLeft, true);

            // Badge compteur discret
            g.setColour (selected ? MeowTheme::primaryBright() : MeowTheme::silkMuted);
            g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 9.2f, juce::Font::plain));
            g.drawText (juce::String (f.count), width - 30, 0, 24, height, juce::Justification::centredRight, false);
        }

        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            owner.selectFolder (row);
        }

        MeowPresetBrowserOverlay& owner;
    };

    // Modèle de la liste des PRESETS (colonne droite)
    struct PresetListModel  : public juce::ListBoxModel
    {
        explicit PresetListModel (MeowPresetBrowserOverlay& o) : owner (o) {}

        int getNumRows() override { return (int) owner.filteredIndices.size(); }

        void paintListBoxItem (int row, juce::Graphics& g, int width, int height, bool selected) override
        {
            if (row < 0 || row >= (int) owner.filteredIndices.size()) return;
            const auto& item = owner.manager.getItems()[(size_t) owner.filteredIndices[(size_t) row]];

            if (selected)
            {
                g.setColour (MeowTheme::primary().withAlpha (0.24f));
                g.fillRect (0, 0, width, height);
                g.setColour (MeowTheme::primary());
                g.fillRect (0, 0, 3, height);
            }
            else if (row % 2 == 1)
            {
                g.setColour (juce::Colours::white.withAlpha (0.02f));
                g.fillRect (0, 0, width, height);
            }

            // Badge Dossier / USER à droite
            const juce::String tag = item.isFactory ? item.category.toUpperCase() : "USER";
            auto badge = juce::Rectangle<float> ((float) width - 86.0f, 6.0f, 76.0f, (float) height - 12.0f);
            g.setColour (item.isFactory ? juce::Colour (0xff191b22) : MeowTheme::hudAccentBg());
            g.fillRoundedRectangle (badge, 3.0f);
            g.setColour (item.isFactory ? MeowTheme::silkMuted : MeowTheme::primaryBright());
            g.setFont (juce::FontOptions (8.4f, juce::Font::bold));
            g.drawText (tag, badge.toNearestInt(), juce::Justification::centred, true);

            g.setColour (selected ? MeowTheme::traceCore() : MeowTheme::silkBright);
            g.setFont (juce::FontOptions (11.8f, selected ? juce::Font::bold : juce::Font::plain));
            g.drawText (item.name, 12, 0, width - 104, height, juce::Justification::centredLeft, true);
        }

        void listBoxItemClicked (int row, const juce::MouseEvent&) override
        {
            owner.onPresetRowClicked (row, false);
        }

        void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override
        {
            owner.onPresetRowClicked (row, true);
        }

        MeowPresetBrowserOverlay& owner;
    };

    void rebuildFolderList()
    {
        folders.clear();
        const auto& all = manager.getItems();

        int userCount = 0;
        for (const auto& it : all)
            if (! it.isFactory) ++userCount;

        folders.push_back ({ "All Presets", "", (int) all.size(), true });
        folders.push_back ({ "User", "__USER__", userCount, true });

        for (const auto& cat : manager.getCategories())
        {
            int c = 0;
            for (const auto& it : all)
                if (it.isFactory && it.category == cat) ++c;
            folders.push_back ({ cat, cat, c, false });
        }

        if (selectedFolderIdx >= (int) folders.size())
            selectedFolderIdx = 0;

        folderList.updateContent();
        folderList.selectRow (selectedFolderIdx, false, true);
    }

    void selectFolder (int row)
    {
        if (row < 0 || row >= (int) folders.size()) return;
        selectedFolderIdx = row;
        folderList.selectRow (row, false, true);
        refreshPresetRows();
    }

    void refreshPresetRows()
    {
        filteredIndices.clear();
        const auto& all = manager.getItems();
        const juce::String filterCat = (selectedFolderIdx >= 0 && selectedFolderIdx < (int) folders.size())
                                           ? folders[(size_t) selectedFolderIdx].matchCategory
                                           : juce::String();

        for (int i = 0; i < (int) all.size(); ++i)
        {
            const auto& it = all[(size_t) i];
            if (filterCat == "__USER__")
            {
                if (it.isFactory) continue;
            }
            else if (filterCat.isNotEmpty())
            {
                if (! it.isFactory || it.category != filterCat) continue;
            }
            filteredIndices.push_back (i);
        }

        presetList.updateContent();

        int rowToSelect = -1;
        for (int r = 0; r < (int) filteredIndices.size(); ++r)
            if (filteredIndices[(size_t) r] == manager.getCurrentIndex())
                rowToSelect = r;

        if (rowToSelect >= 0)
            presetList.selectRow (rowToSelect, false, true);
        else
            presetList.deselectAllRows();

        updateDeleteButtonState();
        repaint();
    }

    void onPresetRowClicked (int row, bool closeAfter)
    {
        if (row < 0 || row >= (int) filteredIndices.size()) return;
        const int realIdx = filteredIndices[(size_t) row];
        manager.loadPreset (realIdx);
        updateDeleteButtonState();
        statusMessage = "Loaded: " + manager.getCurrentPresetName();
        repaint();
        if (closeAfter)
            closeBrowser();
    }

    void updateDeleteButtonState()
    {
        const int row = presetList.getSelectedRow();
        bool canDelete = false;
        if (row >= 0 && row < (int) filteredIndices.size())
        {
            const int realIdx = filteredIndices[(size_t) row];
            canDelete = ! manager.getItems()[(size_t) realIdx].isFactory;
        }
        deleteBtn.setEnabled (canDelete);
    }

    void handleSave()
    {
        const juce::String typed = nameEditor.getText().trim();
        if (typed.isEmpty())
        {
            statusMessage = "Enter a preset name first.";
            repaint();
            return;
        }

        if (manager.saveUserPreset (typed))
        {
            statusMessage = "Saved user preset: " + typed;
            nameEditor.clear();
            rebuildFolderList();
            refreshPresetRows();
        }
        else
        {
            statusMessage = "Error saving preset file.";
            repaint();
        }
    }

    void handleDelete()
    {
        const int row = presetList.getSelectedRow();
        if (row < 0 || row >= (int) filteredIndices.size()) return;
        const int realIdx = filteredIndices[(size_t) row];
        if (manager.deleteUserPreset (realIdx))
        {
            statusMessage = "Deleted user preset.";
            rebuildFolderList();
            refreshPresetRows();
        }
    }

    MeowPresetManager& manager;
    FolderListModel    folderModel;
    PresetListModel    presetModel;

    std::vector<FolderEntry> folders;
    int selectedFolderIdx = 0;
    std::vector<int> filteredIndices;
    juce::Rectangle<int> dialogBox;
    juce::String statusMessage;

    MeowPushButton closeBtn  { "CLOSE",  MeowPushButton::Style::Momentary3D };
    MeowPushButton initBtn   { "INIT",   MeowPushButton::Style::Momentary3D };
    MeowPushButton saveBtn   { "SAVE",   MeowPushButton::Style::Momentary3D };
    MeowPushButton deleteBtn { "DELETE", MeowPushButton::Style::Momentary3D };

    juce::ListBox    folderList;
    juce::ListBox    presetList;
    juce::TextEditor nameEditor;
};

//==============================================================================
// BARRE DE PRESET COMPACTE ( <  [ Nom du Preset ▾ ]  >  SAVE )
//==============================================================================
class MeowPresetBar  : public juce::Component
{
public:
    MeowPresetBar (MeowPresetManager& mgr, MeowPresetBrowserOverlay& overlay)
        : manager (mgr), browser (overlay)
    {
        prevBtn.onClick = [this] { manager.loadPrevPreset(); refreshName(); };
        nextBtn.onClick = [this] { manager.loadNextPreset(); refreshName(); };
        saveBtn.onClick = [this] { browser.openBrowser (true); };

        addAndMakeVisible (prevBtn);
        addAndMakeVisible (nextBtn);
        addAndMakeVisible (saveBtn);

        manager.onPresetChanged = [this] { refreshName(); };
        refreshName();
    }

    void refreshName() { repaint(); }

    void resized() override
    {
        auto r = getLocalBounds();
        prevBtn.setBounds (r.removeFromLeft (28));
        r.removeFromLeft (3);
        saveBtn.setBounds (r.removeFromRight (54));
        r.removeFromRight (4);
        nextBtn.setBounds (r.removeFromRight (28));
        r.removeFromRight (3);
        displayArea = r;
    }

    void paint (juce::Graphics& g) override
    {
        auto f = displayArea.toFloat().reduced (0.5f);

        g.setColour (juce::Colour (0xff070709));
        g.fillRoundedRectangle (f, 4.5f);
        g.setColour (hoveredDisplay ? MeowTheme::primary().withAlpha (0.72f) : MeowTheme::hairline);
        g.drawRoundedRectangle (f, 4.5f, 1.0f);

        g.setColour (MeowTheme::traceCore());
        g.setFont (juce::FontOptions (juce::Font::getDefaultMonospacedFontName(), 10.6f, juce::Font::bold));
        g.drawText (manager.getCurrentPresetName(), displayArea.reduced (10, 0).withTrimmedRight (16),
                    juce::Justification::centredLeft, true);

        juce::Path tri;
        const float ax = f.getRight() - 12.0f;
        const float ay = f.getCentreY() - 2.0f;
        tri.addTriangle (ax - 3.5f, ay, ax + 3.5f, ay, ax, ay + 4.5f);
        g.setColour (MeowTheme::silkText);
        g.fillPath (tri);
    }

    void mouseMove (const juce::MouseEvent& e) override
    {
        const bool over = displayArea.contains (e.getPosition());
        if (over != hoveredDisplay)
        {
            hoveredDisplay = over;
            setMouseCursor (over ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
            repaint();
        }
    }

    void mouseExit (const juce::MouseEvent&) override
    {
        if (hoveredDisplay) { hoveredDisplay = false; repaint(); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (displayArea.contains (e.getPosition()))
            browser.openBrowser (false);
    }

private:
    MeowPresetManager&        manager;
    MeowPresetBrowserOverlay& browser;
    juce::Rectangle<int>      displayArea;
    bool hoveredDisplay = false;

    MeowPushButton prevBtn { "<",    MeowPushButton::Style::Momentary3D };
    MeowPushButton nextBtn { ">",    MeowPushButton::Style::Momentary3D };
    MeowPushButton saveBtn { "SAVE", MeowPushButton::Style::Momentary3D };
};
