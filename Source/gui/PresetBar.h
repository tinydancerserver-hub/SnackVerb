#pragma once

#include "Theme.h"
#include "plugin/PluginProcessor.h"

namespace sv::gui
{
class PresetBrowser;

// ◀ [ Preset name * ] ▶  SAVE  MIX LOCK
class PresetBar final : public juce::Component, private juce::Timer
{
public:
    PresetBar (SnackVerbProcessor& processor, std::function<void()> openBrowser);
    ~PresetBar() override;

    void resized() override;
    void refresh();
    void showSaveDialog();

    juce::TextButton prev { juce::String (juce::CharPointer_UTF8 ("\xe2\x97\x80")) };
    juce::TextButton next { juce::String (juce::CharPointer_UTF8 ("\xe2\x96\xb6")) };
    juce::TextButton name;
    juce::TextButton save { "SAVE" };
    juce::TextButton mixLock { "MIX LOCK" };

private:
    void timerCallback() override { refresh(); }

    SnackVerbProcessor& processor;
    std::unique_ptr<juce::AlertWindow> saveDialog;
};

// Overlay listing presets with search and Factory / User tabs.
class PresetBrowser final : public juce::Component, private juce::ListBoxModel
{
public:
    PresetBrowser (SnackVerbProcessor& processor, std::function<void()> onClose);
    ~PresetBrowser() override;

    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override; // click outside the card closes
    bool keyPressed (const juce::KeyPress&) override;

    void rebuild();
    int getNumVisible() const { return int (visible.size()); }

    juce::TextEditor search;

private:
    int getNumRows() override { return int (visible.size()); }
    void paintListBoxItem (int row, juce::Graphics&, int w, int h, bool selected) override;
    void listBoxItemClicked (int row, const juce::MouseEvent&) override;
    void listBoxItemDoubleClicked (int row, const juce::MouseEvent&) override;
    void returnKeyPressed (int row) override { loadRow (row); }

    void loadRow (int row);
    void setTab (int t);
    juce::Rectangle<int> card() const;

    SnackVerbProcessor& processor;
    std::function<void()> close;
    juce::TextButton tabAll { "ALL" }, tabFactory { "FACTORY" }, tabUser { "USER" };
    juce::TextButton deleteButton { "DELETE" }, importButton { "IMPORT..." }, folderButton { "OPEN FOLDER" }, closeButton { "CLOSE" };
    juce::ListBox list;
    std::vector<int> visible; // indices into PresetManager::getPresets()
    int tab = 0;
    std::unique_ptr<juce::FileChooser> chooser;
};
} // namespace sv::gui
