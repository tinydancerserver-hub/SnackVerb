#pragma once

#include "Display.h"
#include "PresetBar.h"
#include "Widgets.h"

namespace sv
{
// The faceplate is laid out once at a fixed base size and scaled as a whole,
// so every zoom level looks identical.
class SnackVerbEditor final : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    static constexpr int baseWidth = 900, baseHeight = 600;
    static constexpr float minScale = 0.75f, maxScale = 2.0f;

    explicit SnackVerbEditor (SnackVerbProcessor&);
    ~SnackVerbEditor() override;

    void paint (juce::Graphics&) override {}
    void resized() override;

    // Exposed for tests.
    float getScale() const { return scale; }
    void setScale (float newScale);
    gui::Display& getDisplay() { return *display; }
    void openPresetBrowser();
    gui::PresetBrowser* getPresetBrowser() { return browser.get(); }
    juce::Component& getContent() { return content; }
    juce::HyperlinkButton& getLogo() { return logo; }
    static constexpr int websiteItemId = 2;
    juce::PopupMenu createZoomMenu() const;

private:
    class Content final : public juce::Component
    {
    public:
        explicit Content (SnackVerbEditor& e) : owner (e) {}
        void paint (juce::Graphics&) override;
        void mouseDown (const juce::MouseEvent&) override;

    private:
        SnackVerbEditor& owner;
    };

    // The header logo: a link to the Snack Pack website. Right-clicks still
    // open the zoom menu, like everywhere else on the background.
    class LogoLink final : public juce::HyperlinkButton
    {
    public:
        explicit LogoLink (SnackVerbEditor&);
        void paintButton (juce::Graphics&, bool highlighted, bool down) override;
        void mouseDown (const juce::MouseEvent&) override;
        void mouseDrag (const juce::MouseEvent&) override;
        void mouseUp (const juce::MouseEvent&) override;

    private:
        SnackVerbEditor& owner;
        juce::Image image;
    };

    void timerCallback() override;
    void layout();
    void showZoomMenu();
    void closePresetBrowser();

    SnackVerbProcessor& processor;
    gui::SnackLookAndFeel lnf;
    Content content { *this };
    juce::TooltipWindow tooltips { this, 600 };
    LogoLink logo { *this };
    float scale = 1.0f;

    std::unique_ptr<gui::PresetBar> presetBar;
    std::unique_ptr<gui::FlavourSelector> flavours;
    std::unique_ptr<gui::Display> display;

    gui::Panel mainPanel { "MAIN" }, tonePanel { "TONE" }, motionPanel { "MOTION" }, shapePanel { "SHAPE" };
    std::unique_ptr<gui::Knob> mix, decay, size, preDelay, bass, treble, lowCut, highCut, modulation, diffusion, width, duck,
        shapeTime, output;
    std::unique_ptr<gui::ToggleChip> preDelaySync, shapeSync, freeze;
    std::unique_ptr<gui::ChoiceBox> preDelayNote, shapeNote;
    std::unique_ptr<gui::ChoiceButtons> shape;
    juce::Label shapeInfo;

    std::unique_ptr<gui::PresetBrowser> browser;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (SnackVerbEditor)
};
} // namespace sv
