#include "PresetBar.h"

namespace snackverb::gui
{
namespace
{
juce::String quoted (const juce::String& s) { return juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9c")) + s + juce::String (juce::CharPointer_UTF8 ("\xe2\x80\x9d")); }

juce::String displayDir (const PresetManager& presets)
{
    const auto dir = presets.getUserDirectory();
    return dir == PresetManager::defaultUserDirectory() ? juce::String ("Documents/SnackVerb/Presets") : dir.getFullPathName();
}

juce::String displayPath (const PresetManager& presets, const juce::String& fileName)
{
    const auto separator = presets.getUserDirectory() == PresetManager::defaultUserDirectory() ? juce::String ("/")
                                                                                              : juce::String (juce::File::getSeparatorString());
    return displayDir (presets) + separator + fileName;
}
} // namespace

//==============================================================================
void PresetLcd::set (const juce::String& n, bool isFactory, bool modified)
{
    if (n == name && isFactory == factory && modified == dirty)
        return;
    name = n;
    factory = isFactory;
    dirty = modified;
    repaint();
}

void PresetLcd::paintButton (juce::Graphics& g, bool highlighted, bool)
{
    const auto b = getLocalBounds().toFloat();
    drawLcd (g, b, highlighted ? 0.45f : 0.25f);
    const auto& fonts = Fonts::get();

    g.setColour (colours::lcdText);
    g.setFont (fonts.body (8.0f, true, 1.5f));
    g.drawText (factory ? "FACTORY" : "USER", juce::Rectangle<float> (10.0f, 4.0f, b.getWidth() - 30.0f, 10.0f), juce::Justification::centredLeft,
                false);

    const auto nameFont = fonts.body (15.0f);
    const auto shown = name.isEmpty() ? juce::String ("Default") : name;
    const auto nameArea = juce::Rectangle<float> (10.0f, 14.0f, b.getWidth() - 34.0f, 20.0f);
    g.setFont (nameFont);
    g.setColour (juce::Colour (0x5996beff));
    g.drawText (shown, nameArea.translated (0.0f, 0.5f), juce::Justification::centredLeft, true);
    g.setColour (colours::white);
    g.drawText (shown, nameArea, juce::Justification::centredLeft, true);
    if (dirty)
    {
        const auto w = std::min (nameArea.getWidth(), juce::GlyphArrangement::getStringWidth (nameFont, shown));
        g.setColour (colours::redHi);
        g.drawText ("*", juce::Rectangle<float> (nameArea.getX() + w + 2.0f, nameArea.getY(), 12.0f, nameArea.getHeight()),
                    juce::Justification::centredLeft, false);
    }

    juce::Path caret;
    const auto cx = b.getRight() - 14.0f, cy = b.getCentreY();
    caret.addTriangle (cx - 4.0f, cy - 2.5f, cx + 4.0f, cy - 2.5f, cx, cy + 2.5f);
    g.setColour (colours::lcdText);
    g.fillPath (caret);
}

//==============================================================================
PresetBar::PresetBar (PresetManager& pm) : presets (pm)
{
    for (auto* b : std::initializer_list<juce::Component*> { &previous, &lcd, &next, &save, &load })
        addAndMakeVisible (b);

    previous.setTooltip ("Previous preset");
    next.setTooltip ("Next preset");
    lcd.setTooltip ("Choose a preset");
    save.setTooltip ("Save the current settings as a user preset");
    load.setTooltip ("Browse, import or delete presets");

    previous.onClick = [this] {
        presets.loadPrevious();
        refresh();
    };
    next.onClick = [this] {
        presets.loadNext();
        refresh();
    };
    lcd.onClick = [this] { showMenu(); };
    save.onClick = [this] {
        if (onSave)
            onSave();
    };
    load.onClick = [this] {
        if (onLoad)
            onLoad();
    };
    refresh();
}

void PresetBar::refresh()
{
    lcd.set (presets.getCurrentPresetName(), presets.isCurrentPresetFactory(), presets.isCurrentPresetModified());
}

void PresetBar::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colours::white.withAlpha (0.18f));
    g.fillRoundedRectangle (b.translated (0.0f, 1.0f), 10.0f);
    g.setColour (colours::navy);
    g.fillRoundedRectangle (b, 10.0f);
    g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (0.35f), b.getY(), juce::Colours::transparentBlack, b.getY() + 6.0f));
    g.fillRoundedRectangle (b, 10.0f);
}

void PresetBar::resized()
{
    auto r = getLocalBounds().reduced (8);
    constexpr int gap = 6;
    auto place = [&] (juce::Component& c, int w, int h) {
        c.setBounds (r.removeFromLeft (w).withSizeKeepingCentre (w, h));
        r.removeFromLeft (gap);
    };
    const auto lcdWidth = juce::jmax (110, r.getWidth() - (30 + 30 + 50 + 54 + 4 * gap));
    place (previous, 30, 32);
    place (lcd, lcdWidth, 38);
    place (next, 30, 32);
    place (save, 50, 32);
    place (load, 54, 32);
}

void PresetBar::showMenu()
{
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    const auto factory = presets.getFactoryPresets();
    const auto user = presets.getUserPresets();
    const auto current = presets.getCurrentPresetName();
    const auto currentFactory = presets.isCurrentPresetFactory();

    menu.addSectionHeader ("Factory");
    for (int i = 0; i < factory.size(); ++i)
        menu.addItem (i + 1, factory[i].name, true, currentFactory && factory[i].name == current);
    menu.addSectionHeader ("User");
    if (user.isEmpty())
        menu.addItem (-1, "No user presets yet. Press Save.", false);
    for (int i = 0; i < user.size(); ++i)
        menu.addItem (1000 + i, user[i].name, true, ! currentFactory && user[i].name == current);

    auto options = juce::PopupMenu::Options().withTargetComponent (&lcd).withMinimumWidth (220).withMaximumNumColumns (1);
    if (menuParent != nullptr)
        options = options.withParentComponent (menuParent);

    menu.showMenuAsync (options, [safe = juce::Component::SafePointer<PresetBar> (this), factory, user] (int id) {
        if (safe == nullptr || id <= 0)
            return;
        const auto& info = id >= 1000 ? user[id - 1000] : factory[id - 1];
        safe->presets.loadPreset (info);
        safe->refresh();
    });
}

//==============================================================================
ModalOverlay::ModalOverlay (const juce::String& t, int w, int h) : title (t), cardW (w), cardH (h)
{
    setWantsKeyboardFocus (true);
}

void ModalOverlay::resized()
{
    card = getLocalBounds().withSizeKeepingCentre (cardW, cardH);
    layoutContent (getContentArea());
}

juce::Rectangle<int> ModalOverlay::getContentArea() const { return card.reduced (18).withTrimmedTop (26 + 12); }

void ModalOverlay::paint (juce::Graphics& g)
{
    g.setColour (juce::Colour (0x99080b1c));
    g.fillRoundedRectangle (getLocalBounds().toFloat(), 10.0f);

    const auto c = card.toFloat();
    for (int i = 1; i <= 5; ++i)
    {
        g.setColour (juce::Colours::black.withAlpha (0.08f));
        g.fillRoundedRectangle (c.translated (0.0f, 4.0f * static_cast<float> (i)).expanded (static_cast<float> (i) * 2.0f), 14.0f);
    }
    g.setGradientFill (juce::ColourGradient::vertical (colours::panelTop, c.getY(), colours::navy, c.getBottom()));
    g.fillRoundedRectangle (c, 12.0f);
    g.setColour (colours::red);
    g.drawRoundedRectangle (c.reduced (1.0f), 11.0f, 2.0f);

    g.setColour (colours::white);
    g.setFont (Fonts::get().display (22.0f, 1.0f));
    g.drawText (title, c.reduced (18.0f).withHeight (26.0f), juce::Justification::centredLeft, false);
}

void ModalOverlay::mouseDown (const juce::MouseEvent& e)
{
    if (! card.contains (e.getPosition()))
        close();
}

bool ModalOverlay::keyPressed (const juce::KeyPress& key)
{
    if (key == juce::KeyPress::escapeKey)
    {
        close();
        return true;
    }
    return false;
}

void ModalOverlay::close()
{
    if (onClose)
        juce::MessageManager::callAsync ([cb = onClose] { cb(); });
}

//==============================================================================
SaveDialog::SaveDialog (PresetManager& pm, std::function<void (const juce::String&)> onMessage)
    : ModalOverlay ("Save Preset", 340, 214), presets (pm), message (std::move (onMessage))
{
    const auto current = presets.getCurrentPresetName();
    const auto initial = current.isEmpty() ? juce::String ("My Preset") : presets.isCurrentPresetFactory() ? current + " Copy" : current;

    nameEditor.setFont (Fonts::get().body (15.0f, false));
    nameEditor.setInputRestrictions (32);
    nameEditor.setText (initial, false);
    nameEditor.setIndents (10, 8);
    nameEditor.setSelectAllWhenFocused (true);
    nameEditor.setColour (juce::TextEditor::textColourId, colours::white);
    nameEditor.setColour (juce::TextEditor::highlightColourId, colours::royal);
    nameEditor.setColour (juce::CaretComponent::caretColourId, colours::white);
    nameEditor.addListener (this);
    addAndMakeVisible (nameEditor);

    cancel.onClick = [this] { close(); };
    saveButton.onClick = [this] { commit(); };
    addAndMakeVisible (cancel);
    addAndMakeVisible (saveButton);
}

void SaveDialog::layoutContent (juce::Rectangle<int> r)
{
    labelArea = r.removeFromTop (14);
    r.removeFromTop (4);
    nameEditor.setBounds (r.removeFromTop (34));
    r.removeFromTop (12);
    pathArea = r.removeFromTop (28);
    auto actions = r.removeFromBottom (32);
    saveButton.setBounds (actions.removeFromRight (72));
    actions.removeFromRight (8);
    cancel.setBounds (actions.removeFromRight (84));
}

void SaveDialog::paint (juce::Graphics& g)
{
    ModalOverlay::paint (g);
    const auto& fonts = Fonts::get();
    g.setColour (colours::white);
    g.setFont (fonts.body (11.0f, true, 1.0f));
    g.drawText ("NAME", labelArea, juce::Justification::centredLeft, false);

    const auto name = nameEditor.getText().trim();
    auto path = displayPath (presets, (name.isEmpty() ? juce::String (juce::CharPointer_UTF8 ("\xe2\x80\xa6")) : juce::File::createLegalFileName (name))
                                          + PresetManager::fileExtension);
    if (name.isNotEmpty() && presets.userPresetExists (name))
        path << "  (replaces existing)";
    g.setColour (colours::lcdText);
    g.setFont (fonts.body (11.0f, false));
    g.drawFittedText (path, pathArea, juce::Justification::topLeft, 2, 1.0f);
}

void SaveDialog::textEditorTextChanged (juce::TextEditor&)
{
    saveButton.setEnabled (nameEditor.getText().trim().isNotEmpty());
    repaint (pathArea);
}

void SaveDialog::commit()
{
    const auto name = nameEditor.getText().trim();
    if (name.isEmpty())
        return;
    if (const auto result = presets.saveUserPreset (name); result.failed())
    {
        if (message)
            message (result.getErrorMessage());
        return;
    }
    if (message)
        message ("Saved " + quoted (name) + " to " + displayDir (presets));
    close();
}

//==============================================================================
class LoadDialog::PresetList final : public juce::Component
{
public:
    static constexpr int rowHeight = 28;

    std::function<void (const PresetInfo&)> onLoad, onDelete;

    void setItems (juce::Array<PresetInfo> newItems, juce::String emptyText)
    {
        items = std::move (newItems);
        empty = std::move (emptyText);
        setSize (getWidth(), juce::jmax (rowHeight, items.size() * rowHeight));
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto& fonts = Fonts::get();
        if (items.isEmpty())
        {
            g.setColour (colours::white.withAlpha (0.55f));
            g.setFont (fonts.body (12.0f, false));
            g.drawText (empty, getLocalBounds().withTrimmedLeft (10), juce::Justification::centredLeft, false);
            return;
        }
        for (int i = 0; i < items.size(); ++i)
        {
            const auto row = juce::Rectangle<int> (0, i * rowHeight, getWidth(), rowHeight).toFloat();
            const auto& item = items.getReference (i);
            if (i == hover && ! hoverDelete)
            {
                g.setColour (colours::glow.withAlpha (0.25f));
                g.fillRoundedRectangle (row.reduced (0.0f, 1.0f).withTrimmedRight (item.isFactory ? 0.0f : 24.0f), 5.0f);
            }
            g.setColour (colours::white);
            g.setFont (fonts.body (13.0f, false));
            g.drawText (item.name, row.withTrimmedLeft (10.0f).withTrimmedRight (28.0f), juce::Justification::centredLeft, true);
            if (! item.isFactory)
            {
                const auto c = deleteArea (i).toFloat().getCentre();
                g.setColour (i == hover && hoverDelete ? colours::redHi : colours::white.withAlpha (0.5f));
                g.drawLine ({ c.translated (-3.5f, -3.5f), c.translated (3.5f, 3.5f) }, 1.5f);
                g.drawLine ({ c.translated (-3.5f, 3.5f), c.translated (3.5f, -3.5f) }, 1.5f);
            }
        }
    }

    void mouseMove (const juce::MouseEvent& e) override { setHover (e.getPosition()); }
    void mouseExit (const juce::MouseEvent&) override { setHover ({ -1, -1 }); }

    void mouseUp (const juce::MouseEvent& e) override
    {
        const auto i = e.y / rowHeight;
        if (! juce::isPositiveAndBelow (i, items.size()) || e.mouseWasDraggedSinceMouseDown())
            return;
        const auto item = items[i];
        if (! item.isFactory && deleteArea (i).contains (e.getPosition()))
        {
            if (onDelete)
                onDelete (item);
        }
        else if (onLoad)
        {
            onLoad (item);
        }
    }

private:
    juce::Rectangle<int> deleteArea (int i) const { return { getWidth() - 24, i * rowHeight, 24, rowHeight }; }

    void setHover (juce::Point<int> p)
    {
        const auto i = p.y >= 0 ? p.y / rowHeight : -1;
        const auto overDelete = juce::isPositiveAndBelow (i, items.size()) && ! items[i].isFactory && deleteArea (i).contains (p);
        if (i == hover && overDelete == hoverDelete)
            return;
        hover = i;
        hoverDelete = overDelete;
        setMouseCursor (juce::isPositiveAndBelow (i, items.size()) ? juce::MouseCursor::PointingHandCursor : juce::MouseCursor::NormalCursor);
        repaint();
    }

    juce::Array<PresetInfo> items;
    juce::String empty;
    int hover = -1;
    bool hoverDelete = false;
};

LoadDialog::LoadDialog (PresetManager& pm, std::function<void (const juce::String&)> onMessage)
    : ModalOverlay ("Load Preset", 420, 400), presets (pm), message (std::move (onMessage)),
      factoryList (std::make_unique<PresetList>()), userList (std::make_unique<PresetList>())
{
    for (auto* v : { &factoryView, &userView })
    {
        v->setScrollBarsShown (true, false);
        v->setScrollBarThickness (6);
        addAndMakeVisible (v);
    }
    factoryView.setViewedComponent (factoryList.get(), false);
    userView.setViewedComponent (userList.get(), false);

    auto load = [this] (const PresetInfo& info) {
        if (presets.loadPreset (info) && message)
            message ("Loaded " + quoted (info.name));
        close();
    };
    factoryList->onLoad = load;
    userList->onLoad = load;
    userList->onDelete = [this] (const PresetInfo& info) {
        if (presets.deleteUserPreset (info.name) && message)
            message ("Deleted " + quoted (info.name));
        rebuild();
    };

    importButton.setTooltip ("Copy a SnackVerb .xml preset into your user presets and load it");
    importButton.onClick = [this] { importPreset(); };
    closeButton.onClick = [this] { close(); };
    addAndMakeVisible (importButton);
    addAndMakeVisible (closeButton);
    rebuild();
}

LoadDialog::~LoadDialog()
{
    factoryView.setViewedComponent (nullptr, false);
    userView.setViewedComponent (nullptr, false);
}

void LoadDialog::rebuild()
{
    factoryList->setItems (presets.getFactoryPresets(), {});
    userList->setItems (presets.getUserPresets(), "Nothing saved yet.");
}

void LoadDialog::layoutContent (juce::Rectangle<int> r)
{
    auto actions = r.removeFromBottom (32);
    r.removeFromBottom (12);
    closeButton.setBounds (actions.removeFromRight (78));
    actions.removeFromRight (8);
    importButton.setBounds (actions.removeFromRight (128));

    auto left = r.removeFromLeft ((r.getWidth() - 10) / 2);
    r.removeFromLeft (10);
    factoryHeader = left.removeFromTop (22);
    userHeader = r.removeFromTop (22);
    factoryView.setBounds (left);
    userView.setBounds (r);
    factoryList->setSize (left.getWidth() - 8, factoryList->getHeight());
    userList->setSize (r.getWidth() - 8, userList->getHeight());
}

void LoadDialog::paint (juce::Graphics& g)
{
    ModalOverlay::paint (g);
    g.setColour (colours::redHi);
    g.setFont (Fonts::get().display (13.0f, 1.0f));
    g.drawText ("Factory", factoryHeader.withTrimmedLeft (8), juce::Justification::bottomLeft, false);
    g.drawText ("User", userHeader.withTrimmedLeft (8), juce::Justification::bottomLeft, false);
}

void LoadDialog::importPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Import a SnackVerb preset", presets.getUserDirectory(), "*.xml");
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                          [safe = juce::Component::SafePointer<LoadDialog> (this)] (const juce::FileChooser& fc) {
                              if (safe == nullptr || fc.getResult() == juce::File())
                                  return;
                              const auto file = fc.getResult();
                              auto xml = juce::parseXML (file);
                              if (xml == nullptr || ! xml->hasTagName (PresetManager::rootTag) || ! safe->presets.applyPresetXml (*xml))
                              {
                                  if (safe->message)
                                      safe->message ("That file is not a SnackVerb preset");
                                  return;
                              }
                              const auto name = xml->getStringAttribute ("name", file.getFileNameWithoutExtension()).trim();
                              const auto result = safe->presets.saveUserPreset (name.isEmpty() ? file.getFileNameWithoutExtension() : name);
                              if (safe->message)
                                  safe->message (result.wasOk() ? "Imported " + quoted (name) : result.getErrorMessage());
                              safe->close();
                          });
}

//==============================================================================
void Toast::show (const juce::String& t)
{
    text = t;
    if (auto* parent = getParentComponent())
    {
        const auto w = juce::roundToInt (juce::GlyphArrangement::getStringWidth (Fonts::get().body (13.0f), text)) + 32;
        setBounds (parent->getLocalBounds().removeFromBottom (18 + 34).removeFromTop (34).withSizeKeepingCentre (juce::jmin (w, parent->getWidth() - 40), 34));
    }
    setVisible (true);
    toFront (false);
    repaint();
    startTimer (2200);
}

void Toast::timerCallback()
{
    stopTimer();
    setVisible (false);
}

void Toast::paint (juce::Graphics& g)
{
    const auto b = getLocalBounds().toFloat().withTrimmedBottom (4.0f);
    g.setColour (colours::navyDeep);
    g.fillRoundedRectangle (b.translated (0.0f, 4.0f), 8.0f);
    g.setColour (colours::white);
    g.fillRoundedRectangle (b, 8.0f);
    g.setColour (colours::navy);
    g.setFont (Fonts::get().body (13.0f));
    g.drawText (text, b, juce::Justification::centred, true);
}
} // namespace snackverb::gui
