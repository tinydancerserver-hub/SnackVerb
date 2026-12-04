#include "PresetBar.h"

namespace sv::gui
{
namespace
{
const juce::StringArray categories { "Vocals", "Drums", "Keys & Pads", "Guitars", "Ambient", "FX", "User" };
} // namespace

PresetBar::PresetBar (SnackVerbProcessor& p, std::function<void()> openBrowser) : processor (p)
{
    for (auto* b : { &prev, &next, &name, &save, &mixLock })
        addAndMakeVisible (b);

    prev.setTooltip ("Previous preset");
    next.setTooltip ("Next preset");
    name.setTooltip ("Browse presets");
    save.setTooltip ("Save the current settings as a user preset");
    mixLock.setTooltip ("Mix Lock: keep the current Mix when you change presets. Handy on a return track at 100 % wet.");
    mixLock.setClickingTogglesState (true);

    prev.onClick = [this] { processor.getPresets().step (-1); refresh(); };
    next.onClick = [this] { processor.getPresets().step (1); refresh(); };
    name.onClick = std::move (openBrowser);
    save.onClick = [this] { showSaveDialog(); };
    mixLock.onClick = [this] { processor.setMixLocked (mixLock.getToggleState()); };

    refresh();
    startTimerHz (5);
}

PresetBar::~PresetBar()
{
    if (saveDialog != nullptr)
        saveDialog->exitModalState (0);
}

void PresetBar::resized()
{
    auto r = getLocalBounds();
    mixLock.setBounds (r.removeFromRight (96));
    r.removeFromRight (8);
    save.setBounds (r.removeFromRight (64));
    r.removeFromRight (8);
    prev.setBounds (r.removeFromLeft (34));
    next.setBounds (r.removeFromRight (34));
    name.setBounds (r.reduced (4, 0));
}

void PresetBar::refresh()
{
    auto& presets = processor.getPresets();
    auto text = presets.getCurrentName();
    if (text.isEmpty())
        text = "Init";
    if (presets.isDirty())
        text << " *";
    name.setButtonText (text);
    mixLock.setToggleState (processor.isMixLocked(), juce::dontSendNotification);
}

void PresetBar::showSaveDialog()
{
    saveDialog = std::make_unique<juce::AlertWindow> ("Save preset", "Name your preset. Saving with an existing user preset's name replaces it.",
                                                      juce::MessageBoxIconType::NoIcon, this);
    saveDialog->addTextEditor ("name", processor.getPresets().getCurrentName(), "Name");
    saveDialog->addComboBox ("category", categories, "Category");
    if (auto* box = saveDialog->getComboBoxComponent ("category"))
        box->setSelectedItemIndex (categories.size() - 1);
    saveDialog->addButton ("SAVE", 1, juce::KeyPress (juce::KeyPress::returnKey));
    saveDialog->addButton ("CANCEL", 0, juce::KeyPress (juce::KeyPress::escapeKey));

    saveDialog->enterModalState (true, juce::ModalCallbackFunction::create ([safe = juce::Component::SafePointer (this)] (int result) {
        if (safe == nullptr || safe->saveDialog == nullptr)
            return;
        auto& self = *safe;
        if (result == 1)
        {
            const auto presetName = self.saveDialog->getTextEditorContents ("name");
            const auto* box = self.saveDialog->getComboBoxComponent ("category");
            const auto error = self.processor.getPresets().save (presetName, box != nullptr ? box->getText() : "User");
            if (error.isNotEmpty())
                juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                  .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                  .withTitle ("Couldn't save")
                                                  .withMessage (error)
                                                  .withButton ("OK")
                                                  .withAssociatedComponent (safe.getComponent()),
                                              nullptr);
        }
        self.saveDialog.reset();
        self.refresh();
    }));
}

//==============================================================================
PresetBrowser::PresetBrowser (SnackVerbProcessor& p, std::function<void()> onClose) : processor (p), close (std::move (onClose))
{
    setWantsKeyboardFocus (true);
    for (auto* b : { &tabAll, &tabFactory, &tabUser, &deleteButton, &importButton, &folderButton, &closeButton })
        addAndMakeVisible (b);
    addAndMakeVisible (search);
    addAndMakeVisible (list);

    search.setTextToShowWhenEmpty ("Search presets...", colours::muted);
    search.setFont (Fonts::body (16.0f));
    search.onTextChange = [this] { rebuild(); };
    search.onEscapeKey = [this] { close(); };
    search.onReturnKey = [this] { if (! visible.empty()) loadRow (juce::jmax (0, list.getSelectedRow())); };

    tabAll.onClick = [this] { setTab (0); };
    tabFactory.onClick = [this] { setTab (1); };
    tabUser.onClick = [this] { setTab (2); };
    tabAll.setConnectedEdges (juce::Button::ConnectedOnRight);
    tabFactory.setConnectedEdges (juce::Button::ConnectedOnLeft | juce::Button::ConnectedOnRight);
    tabUser.setConnectedEdges (juce::Button::ConnectedOnLeft);

    list.setModel (this);
    list.setRowHeight (30);
    list.setColour (juce::ListBox::backgroundColourId, colours::ink);

    deleteButton.setTooltip ("Delete the selected user preset");
    deleteButton.onClick = [this] {
        const int row = list.getSelectedRow();
        if (! juce::isPositiveAndBelow (row, int (visible.size())))
            return;
        const auto index = visible[size_t (row)];
        const auto& preset = processor.getPresets().getPresets()[size_t (index)];
        if (preset.factory)
            return;
        juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                          .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                          .withTitle ("Delete preset")
                                          .withMessage ("Delete \"" + preset.name + "\"? This can't be undone.")
                                          .withButton ("DELETE")
                                          .withButton ("CANCEL")
                                          .withAssociatedComponent (this),
                                      [safe = juce::Component::SafePointer (this), index] (int result) {
                                          if (safe != nullptr && result == 1)
                                          {
                                              safe->processor.getPresets().remove (index);
                                              safe->rebuild();
                                          }
                                      });
    };

    importButton.setTooltip ("Copy a SnackVerb preset file into your user presets");
    importButton.onClick = [this] {
        chooser = std::make_unique<juce::FileChooser> ("Import a SnackVerb preset", juce::File(),
                                                       juce::String ("*") + PresetManager::fileExtension + ";*.xml");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [safe = juce::Component::SafePointer (this)] (const juce::FileChooser& fc) {
                                  if (safe == nullptr || fc.getResult() == juce::File())
                                      return;
                                  const auto error = safe->processor.getPresets().import (fc.getResult());
                                  if (error.isNotEmpty())
                                      juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                                                        .withIconType (juce::MessageBoxIconType::WarningIcon)
                                                                        .withTitle ("Couldn't import")
                                                                        .withMessage (error)
                                                                        .withButton ("OK")
                                                                        .withAssociatedComponent (safe.getComponent()),
                                                                    nullptr);
                                  safe->rebuild();
                              });
    };

    folderButton.setTooltip ("Show the user preset folder");
    folderButton.onClick = [this] {
        auto folder = processor.getPresets().getUserFolder();
        folder.createDirectory();
        folder.revealToUser();
    };

    closeButton.onClick = [this] { close(); };

    setTab (0);
}

PresetBrowser::~PresetBrowser() { list.setModel (nullptr); }

void PresetBrowser::setTab (int t)
{
    tab = t;
    tabAll.setToggleState (t == 0, juce::dontSendNotification);
    tabFactory.setToggleState (t == 1, juce::dontSendNotification);
    tabUser.setToggleState (t == 2, juce::dontSendNotification);
    rebuild();
}

void PresetBrowser::rebuild()
{
    auto& pm = processor.getPresets();
    pm.refresh();
    const auto& all = pm.getPresets();
    const auto words = juce::StringArray::fromTokens (search.getText().trim(), true);

    visible.clear();
    int selectedRow = -1;
    for (size_t i = 0; i < all.size(); ++i)
    {
        const auto& p = all[i];
        if ((tab == 1 && ! p.factory) || (tab == 2 && p.factory))
            continue;
        const auto haystack = p.name + " " + p.category;
        bool match = true;
        for (const auto& w : words)
            match = match && haystack.containsIgnoreCase (w);
        if (! match)
            continue;
        if (int (i) == pm.getCurrentIndex())
            selectedRow = int (visible.size());
        visible.push_back (int (i));
    }

    list.updateContent();
    const int row = selectedRow >= 0 ? selectedRow : 0;
    list.selectRow (row);
    list.repaint();
    deleteButton.setEnabled (juce::isPositiveAndBelow (row, int (visible.size())) && ! all[size_t (visible[size_t (row)])].factory);
}

juce::Rectangle<int> PresetBrowser::card() const { return getLocalBounds().withSizeKeepingCentre (520, juce::jmin (480, getHeight() - 40)); }

void PresetBrowser::resized()
{
    auto r = card().reduced (16);
    r.removeFromTop (34); // title
    search.setBounds (r.removeFromTop (32));
    r.removeFromTop (8);
    auto tabs = r.removeFromTop (30);
    const int w = tabs.getWidth() / 3;
    tabAll.setBounds (tabs.removeFromLeft (w));
    tabFactory.setBounds (tabs.removeFromLeft (w));
    tabUser.setBounds (tabs);
    r.removeFromTop (8);
    auto buttons = r.removeFromBottom (32);
    r.removeFromBottom (8);
    list.setBounds (r);
    closeButton.setBounds (buttons.removeFromRight (90));
    buttons.removeFromRight (8);
    deleteButton.setBounds (buttons.removeFromLeft (90));
    buttons.removeFromLeft (8);
    importButton.setBounds (buttons.removeFromLeft (110));
    buttons.removeFromLeft (8);
    folderButton.setBounds (buttons.removeFromLeft (130));
}

void PresetBrowser::paint (juce::Graphics& g)
{
    g.fillAll (colours::ink.withAlpha (0.7f));
    const auto c = card().toFloat();
    g.setColour (colours::navy);
    g.fillRoundedRectangle (c, 14.0f);
    g.setColour (colours::royal);
    g.drawRoundedRectangle (c.reduced (1.0f), 14.0f, 2.0f);
    g.setColour (colours::white);
    g.setFont (Fonts::title (24.0f));
    g.drawText ("PRESETS", c.reduced (18.0f, 12.0f).removeFromTop (28.0f), juce::Justification::centredLeft);
}

void PresetBrowser::mouseDown (const juce::MouseEvent& e)
{
    if (! card().contains (e.getPosition()))
        close();
}

bool PresetBrowser::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return false;
}

void PresetBrowser::paintListBoxItem (int row, juce::Graphics& g, int w, int h, bool selected)
{
    if (! juce::isPositiveAndBelow (row, int (visible.size())))
        return;
    const auto& pm = processor.getPresets();
    const auto index = visible[size_t (row)];
    const auto& p = pm.getPresets()[size_t (index)];

    if (selected)
    {
        g.setColour (colours::red);
        g.fillRoundedRectangle (juce::Rectangle<float> (2.0f, 1.0f, float (w) - 4.0f, float (h) - 2.0f), 6.0f);
    }
    g.setColour (colours::white);
    g.setFont (index == pm.getCurrentIndex() ? Fonts::bold (16.0f) : Fonts::body (16.0f));
    g.drawText (p.name, 12, 0, w - 180, h, juce::Justification::centredLeft, true);
    g.setColour (selected ? colours::white : colours::muted);
    g.setFont (Fonts::body (13.0f));
    g.drawText (p.category + (p.factory ? "" : juce::String (juce::CharPointer_UTF8 (" \xc2\xb7 user"))), w - 170, 0, 160, h,
                juce::Justification::centredRight);
}

void PresetBrowser::listBoxItemClicked (int row, const juce::MouseEvent&)
{
    const bool isUser = juce::isPositiveAndBelow (row, int (visible.size()))
                        && ! processor.getPresets().getPresets()[size_t (visible[size_t (row)])].factory;
    deleteButton.setEnabled (isUser);
    loadRow (row); // single click auditions the preset; the browser stays open
}

void PresetBrowser::listBoxItemDoubleClicked (int row, const juce::MouseEvent&)
{
    loadRow (row);
    close();
}

void PresetBrowser::loadRow (int row)
{
    if (juce::isPositiveAndBelow (row, int (visible.size())))
    {
        processor.getPresets().load (visible[size_t (row)]);
        list.repaint();
    }
}
} // namespace sv::gui
