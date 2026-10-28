#pragma once

#include "Controls.h"
#include "PresetBar.h"
#include "ScopeDisplay.h"

class SnackVerbProcessor;

namespace snackverb::gui
{
// The whole rack unit, laid out at the mockup's 960 x 600 coordinates. The
// editor scales it with an AffineTransform.
class Faceplate final : public juce::Component, private juce::Timer
{
public:
    static constexpr int width = 960, height = 600;

    explicit Faceplate (SnackVerbProcessor&);
    ~Faceplate() override;

    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;

    std::function<void (float)> onScaleChosen;
    std::function<float()> getScale;

    void showToast (const juce::String& text) { toast.show (text); }
    // Opens the save or load dialog (also used by the GUI snapshot tool).
    void openSaveDialog();
    void openLoadDialog();
    void closeDialog();
    // Runs one UI refresh tick immediately.
    void refreshNow() { timerCallback(); }
    ScopeDisplay& getScope() noexcept { return scope; }

private:
    class Background;
    class LatencyLcd;
    class MiniLabel;
    class Badge;

    void timerCallback() override;
    void showDialog (std::unique_ptr<ModalOverlay>);

    SnackVerbProcessor& processor;
    juce::AudioProcessorValueTreeState& state;

    std::unique_ptr<Background> background;
    PresetBar presetBar;
    ChoiceButtons quality;
    ScopeDisplay scope;
    ChoiceButtons reverseMode;
    std::unique_ptr<Badge> badge;
    std::unique_ptr<MiniLabel> windowLabel;
    WindowSelector window;
    Knob windowKnob;
    std::unique_ptr<LatencyLcd> latency;
    Knob size, decay, preDelay, mix;
    Knob damping, lowCut, highCut, stereoWidth, modulation;
    Toast toast;
    std::unique_ptr<ModalOverlay> dialog;
    juce::TooltipWindow tooltips { this, 700 };

    int lastBpm = -1;
};
} // namespace snackverb::gui
