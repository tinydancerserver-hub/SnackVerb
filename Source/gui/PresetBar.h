#pragma once

#include "Controls.h"
#include "presets/PresetManager.h"

namespace snackverb::gui
{
// Preset name display: FACTORY/USER, the name, a red * when edited. Click for the menu.
class PresetLcd final : public juce::Button
{
public:
    PresetLcd() : juce::Button ("Preset") { setMouseCursor (juce::MouseCursor::PointingHandCursor); }
    void set (const juce::String& name, bool isFactory, bool modified);
    void paintButton (juce::Graphics&, bool highlighted, bool down) override;

private:
    juce::String name;
    bool factory = true, dirty = false;
};

// ◀ [preset LCD ▾] ▶ SAVE LOAD, wired to PresetManager. Save and Load open
// dialogs owned by the editor via the callbacks.
class PresetBar final : public juce::Component
{
public:
    explicit PresetBar (PresetManager&);

    void resized() override;
    void paint (juce::Graphics&) override;
    // Polls the preset name and modified state (cheap; called from the editor timer).
    void refresh();

    std::function<void()> onSave, onLoad;
    std::function<void (const juce::String&)> onMessage;
    // Parent for the preset menu so it scales with the editor.
    juce::Component* menuParent = nullptr;

private:
    void showMenu();

    PresetManager& presets;
    HwButton previous { "Previous preset", false, HwButton::Icon::previous };
    HwButton next { "Next preset", false, HwButton::Icon::next };
    HwButton save { "Save" }, load { "Load" };
    PresetLcd lcd;
};

// Darkened backdrop with a centred, red-bordered dialog card. Clicking the
// backdrop or pressing Escape cancels.
class ModalOverlay : public juce::Component
{
public:
    ModalOverlay (const juce::String& title, int cardWidth, int cardHeight);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    bool keyPressed (const juce::KeyPress&) override;

    std::function<void()> onClose;

protected:
    // Area inside the card below the title.
    juce::Rectangle<int> getContentArea() const;
    virtual void layoutContent (juce::Rectangle<int>) = 0;
    void close();

private:
    juce::Rectangle<int> card;
    juce::String title;
    int cardW, cardH;
};

class SaveDialog final : public ModalOverlay, private juce::TextEditor::Listener
{
public:
    SaveDialog (PresetManager&, std::function<void (const juce::String&)> onMessage);
    void paint (juce::Graphics&) override;
    void grabFocus() { nameEditor.grabKeyboardFocus(); }

private:
    void layoutContent (juce::Rectangle<int>) override;
    void textEditorTextChanged (juce::TextEditor&) override;
    void textEditorReturnKeyPressed (juce::TextEditor&) override { commit(); }
    void textEditorEscapeKeyPressed (juce::TextEditor&) override { close(); }
    void commit();

    PresetManager& presets;
    std::function<void (const juce::String&)> message;
    juce::TextEditor nameEditor;
    HwButton cancel { "Cancel" }, saveButton { "Save", true };
    juce::Rectangle<int> labelArea, pathArea;
};

class LoadDialog final : public ModalOverlay
{
public:
    LoadDialog (PresetManager&, std::function<void (const juce::String&)> onMessage);
    ~LoadDialog() override;
    void paint (juce::Graphics&) override;

private:
    class PresetList;

    void layoutContent (juce::Rectangle<int>) override;
    void rebuild();
    void importPreset();

    PresetManager& presets;
    std::function<void (const juce::String&)> message;
    std::unique_ptr<PresetList> factoryList, userList;
    juce::Viewport factoryView, userView;
    HwButton importButton { "Import .xml..." }, closeButton { "Close" };
    juce::Rectangle<int> factoryHeader, userHeader;
    std::unique_ptr<juce::FileChooser> chooser;
};

// White pill message near the bottom edge that hides itself after a moment.
class Toast final : public juce::Component, private juce::Timer
{
public:
    Toast() { setInterceptsMouseClicks (false, false); }
    void show (const juce::String& text);
    void paint (juce::Graphics&) override;

private:
    void timerCallback() override;
    juce::String text;
};
} // namespace snackverb::gui
