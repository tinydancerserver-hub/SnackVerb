#include "Faceplate.h"

#include "Parameters.h"
#include "PluginProcessor.h"

#include <SnackAssets.h>

namespace snackverb::gui
{
namespace
{
// Mockup layout (CSS px). Faceplate content box is x 48..912, y 17..583.
const juce::Rectangle<int> kLogo { 38, 13, 92, 92 };
constexpr int kBrandX = 132;
const juce::Rectangle<int> kPresetBar { 424, 32, 352, 54 };
const juce::Rectangle<int> kQualityLabel { 786, 36, 126, 11 };
const juce::Rectangle<int> kQuality { 786, 51, 126, 31 };
const juce::Rectangle<int> kBezel { 48, 111, 550, 236 };
const juce::Rectangle<int> kGlass { 63, 126, 520, 206 };
const juce::Rectangle<int> kReversePanel { 608, 111, 304, 236 };
const juce::Rectangle<int> kMainPanel { 48, 357, 460, 226 };
const juce::Rectangle<int> kTonePanel { 518, 357, 394, 226 };

juce::String formatRate (double sr)
{
    const auto k = sr / 1000.0;
    return std::abs (k - std::round (k)) < 0.05 ? juce::String (juce::roundToInt (k)) + "k" : juce::String (k, 1) + "k";
}

juce::String withThousands (int n)
{
    auto s = juce::String (n);
    for (int i = s.length() - 3; i > 0; i -= 3)
        s = s.substring (0, i) + "," + s.substring (i);
    return s;
}

const char* const kExperimentalTip = "Experimental: the reverse modes are still being tuned and may feel laggy. "
                                     "Their sound may change in a future version.";
} // namespace

//==============================================================================
// Everything static: ears, faceplate, panels, bezel, logo and titles. Buffered
// to an image so knob and display repaints only blit it.
class Faceplate::Background final : public juce::Component
{
public:
    Background()
    {
        setInterceptsMouseClicks (false, false);
        setBufferedToImage (true);
        logo = juce::ImageCache::getFromMemory (SnackAssets::snackpacklogo_png, SnackAssets::snackpacklogo_pngSize);
    }

    void paint (juce::Graphics& g) override
    {
        paintEars (g);
        paintFaceplate (g);
        paintTopbar (g);
        paintBezel (g);
        drawPanel (g, kReversePanel.toFloat(), "Reverse");
        drawPanel (g, kMainPanel.toFloat(), "Main");
        drawPanel (g, kTonePanel.toFloat(), "Tone");
    }

private:
    static void paintEar (juce::Graphics& g, float x, bool left)
    {
        const juce::Rectangle<float> r { x, 0.0f, 34.0f, static_cast<float> (height) };
        juce::ColourGradient grad (juce::Colour (0xff8b93a7), r.getX(), 0.0f, juce::Colour (0xff6f778b), r.getRight(), 0.0f, false);
        grad.addColour (0.4, juce::Colour (0xffc9cfdb));
        grad.addColour (0.7, juce::Colour (0xff9aa2b5));
        juce::Path p;
        p.addRoundedRectangle (r.getX(), r.getY(), r.getWidth(), r.getHeight(), 10.0f, 10.0f, left, ! left, left, ! left);
        g.setGradientFill (grad);
        g.fillPath (p);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (left ? r.getRight() - 2.0f : r.getX(), 0.0f, 2.0f, r.getHeight());

        for (auto y : { 36.0f, static_cast<float> (height) - 36.0f - 26.0f })
        {
            const juce::Rectangle<float> hole { r.getCentreX() - 7.0f, y, 14.0f, 26.0f };
            g.setColour (juce::Colours::white.withAlpha (0.5f));
            g.fillRoundedRectangle (hole.translated (0.0f, 1.0f), 7.0f);
            g.setColour (juce::Colour (0xff0d1124));
            g.fillRoundedRectangle (hole, 7.0f);
            g.setGradientFill (juce::ColourGradient::vertical (juce::Colours::black.withAlpha (0.8f), hole.getY(), juce::Colours::transparentBlack,
                                                               hole.getY() + 5.0f));
            g.fillRoundedRectangle (hole, 7.0f);
        }
    }

    void paintEars (juce::Graphics& g)
    {
        paintEar (g, 0.0f, true);
        paintEar (g, static_cast<float> (width) - 34.0f, false);
    }

    static void paintFaceplate (juce::Graphics& g)
    {
        const juce::Rectangle<float> f { 34.0f, 0.0f, 892.0f, static_cast<float> (height) };
        juce::ColourGradient grad = juce::ColourGradient::vertical (colours::royalHi, f.getY(), colours::royalLo, f.getBottom());
        grad.addColour (0.45, colours::royal);
        g.setGradientFill (grad);
        g.fillRect (f);

        g.setColour (juce::Colours::white.withAlpha (0.025f));
        for (auto x = f.getX(); x < f.getRight(); x += 3.0f)
            g.fillRect (x, f.getY(), 1.0f, f.getHeight());

        // Inner vignette and navy keyline inside the red top/bottom borders.
        const auto inner = f.withTrimmedTop (3.0f).withTrimmedBottom (3.0f);
        for (int i = 0; i < 10; ++i)
        {
            const auto t = static_cast<float> (i) / 10.0f;
            g.setColour (colours::navyDeep.withAlpha (0.1f * (1.0f - t) * (1.0f - t)));
            g.drawRect (inner.reduced (2.0f + 4.0f * static_cast<float> (i)), 4.0f);
        }
        g.setColour (colours::navy);
        g.drawRect (inner, 2.0f);
        g.setColour (colours::red);
        g.fillRect (f.withHeight (3.0f));
        g.fillRect (f.withTop (f.getBottom() - 3.0f));
    }

    void paintTopbar (juce::Graphics& g)
    {
        const auto& fonts = Fonts::get();
        if (logo.isValid())
        {
            g.setColour (colours::navy);
            g.drawImage (logo, kLogo.toFloat().translated (0.0f, 2.0f), juce::RectanglePlacement::stretchToFit, true);
            g.setOpacity (1.0f);
            g.drawImage (logo, kLogo.toFloat(), juce::RectanglePlacement::stretchToFit);
        }

        // Title: white fill over a navy keyline and hard navy shadows.
        juce::GlyphArrangement glyphs;
        glyphs.addLineOfText (fonts.display (44.0f, 1.0f), "SnackVerb", static_cast<float> (kBrandX), 66.0f);
        juce::Path title;
        glyphs.createPath (title);
        const juce::PathStrokeType stroke (2.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded);
        g.setColour (colours::navy);
        for (auto offset : { juce::Point<float> (0.0f, 3.0f), juce::Point<float> (3.0f, 3.0f) })
        {
            const auto t = juce::AffineTransform::translation (offset);
            g.fillPath (title, t);
            g.strokePath (title, stroke, t);
        }
        g.setColour (colours::navy);
        g.strokePath (title, stroke);
        g.setColour (colours::white);
        g.fillPath (title);

        drawShadowedText (g, "REVERBERATION UNIT " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + " MODEL SV-1",
                          { static_cast<float> (kBrandX), 77.0f, 280.0f, 13.0f }, fonts.body (10.0f, true, 2.2f), juce::Justification::centredLeft,
                          colours::white.withAlpha (0.75f), colours::navy);

        drawShadowedText (g, "QUALITY", kQualityLabel.toFloat(), fonts.body (9.0f, true, 1.6f), juce::Justification::centred,
                          colours::white.withAlpha (0.8f), colours::navy);
    }

    static void paintBezel (juce::Graphics& g)
    {
        const auto b = kBezel.toFloat();
        g.setColour (juce::Colours::black.withAlpha (0.3f));
        g.fillRoundedRectangle (b.translated (0.0f, 2.0f), 12.0f);
        g.setGradientFill (juce::ColourGradient::vertical (juce::Colour (0xffc9cfdb), b.getY(), juce::Colour (0xff8b93a7), b.getBottom()));
        g.fillRoundedRectangle (b, 12.0f);
        g.setColour (juce::Colours::white);
        g.drawHorizontalLine (juce::roundToInt (b.getY()), b.getX() + 10.0f, b.getRight() - 10.0f);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        g.fillRect (b.getX() + 10.0f, b.getBottom() - 2.0f, b.getWidth() - 20.0f, 2.0f);
        for (auto p : { juce::Point<float> (b.getX() + 13.0f, b.getY() + 13.0f), juce::Point<float> (b.getRight() - 13.0f, b.getY() + 13.0f),
                        juce::Point<float> (b.getX() + 13.0f, b.getBottom() - 13.0f), juce::Point<float> (b.getRight() - 13.0f, b.getBottom() - 13.0f) })
            drawScrew (g, p, true);

        const auto glass = kGlass.toFloat();
        drawGlowRect (g, glass, 8.0f, colours::glow, 9.0f, 0.45f);
        g.setColour (juce::Colour (0xff4f5a7a));
        g.fillRoundedRectangle (glass.expanded (1.0f), 9.0f);
        g.setColour (colours::navyDeep);
        g.fillRoundedRectangle (glass, 8.0f);
    }

    juce::Image logo;
};

//==============================================================================
class Faceplate::LatencyLcd final : public juce::Component, public juce::SettableTooltipClient
{
public:
    LatencyLcd() { setTooltip ("Latency the plug-in reports to the host. Only True Reverse adds latency; Ableton compensates for it."); }

    void set (const juce::String& v, const juce::String& s)
    {
        if (v == value && s == sub)
            return;
        value = v;
        sub = s;
        repaint();
    }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        drawLcd (g, b);
        const auto& fonts = Fonts::get();
        auto r = b.reduced (10.0f, 6.0f);
        g.setColour (colours::lcdText);
        g.setFont (fonts.body (8.0f, true, 1.5f));
        g.drawText ("LATENCY", r.removeFromTop (10.0f), juce::Justification::centredLeft, false);
        const auto valueArea = r.removeFromTop (22.0f);
        g.setFont (fonts.body (20.0f));
        g.setColour (juce::Colour (0x6696beff));
        g.drawText (value, valueArea.translated (0.0f, 0.5f), juce::Justification::centredLeft, false);
        g.setColour (colours::white);
        g.drawText (value, valueArea, juce::Justification::centredLeft, false);
        g.setColour (colours::lcdText.withAlpha (0.8f));
        g.setFont (fonts.body (10.0f, false));
        g.drawText (sub, r, juce::Justification::centredLeft, true);
    }

private:
    juce::String value, sub;
};

class Faceplate::MiniLabel final : public juce::Component
{
public:
    MiniLabel() { setInterceptsMouseClicks (false, false); }
    void setText (const juce::String& t)
    {
        if (t != text)
        {
            text = t;
            repaint();
        }
    }
    void paint (juce::Graphics& g) override
    {
        drawShadowedText (g, text, getLocalBounds().toFloat(), Fonts::get().body (9.0f, true, 1.6f), juce::Justification::centredLeft,
                          colours::white.withAlpha (0.8f), colours::navy);
    }

private:
    juce::String text;
};

class Faceplate::Badge final : public juce::Component, public juce::SettableTooltipClient
{
public:
    Badge() { setTooltip (kExperimentalTip); }
    static constexpr const char* text = "EXPERIMENTAL";
    static juce::Font font() { return Fonts::get().body (8.0f, true, 1.2f); }
    static int preferredWidth() { return juce::roundToInt (juce::GlyphArrangement::getStringWidth (font(), text)) + 12; }

    void paint (juce::Graphics& g) override
    {
        const auto b = getLocalBounds().toFloat();
        drawGlowRect (g, b, 3.0f, colours::red, 3.0f, 0.25f);
        g.setColour (colours::red);
        g.fillRoundedRectangle (b, 3.0f);
        g.setColour (colours::redHi);
        g.drawRoundedRectangle (b.reduced (0.5f), 3.0f, 1.0f);
        g.setColour (colours::white);
        g.setFont (font());
        g.drawText (text, b.translated (0.5f, 0.0f), juce::Justification::centred, false);
    }
};

//==============================================================================
Faceplate::Faceplate (SnackVerbProcessor& p)
    : processor (p), state (p.getValueTreeState()), background (std::make_unique<Background>()), presetBar (p.getPresetManager()),
      quality (state, params::quality, { "Eco", "High" }, LedButton::Style::toggle, 3.0f), scope (p),
      reverseMode (state, params::reverseMode, { "Off", "Swell", "True Rev" }, LedButton::Style::mode, 5.0f), badge (std::make_unique<Badge>()),
      windowLabel (std::make_unique<MiniLabel>()), window (state), windowKnob (state, params::reverseWindowMs, "Window", Knob::Size::extraSmall),
      latency (std::make_unique<LatencyLcd>()), size (state, params::size, "Size", Knob::Size::large),
      decay (state, params::decay, "Decay", Knob::Size::large), preDelay (state, params::preDelay, "Pre-delay", Knob::Size::large),
      mix (state, params::mix, "Mix", Knob::Size::large), damping (state, params::damping, "Damping", Knob::Size::small),
      lowCut (state, params::lowCut, "Low Cut", Knob::Size::small), highCut (state, params::highCut, "High Cut", Knob::Size::small),
      stereoWidth (state, params::width, "Width", Knob::Size::small), modulation (state, params::modulation, "Mod", Knob::Size::small)
{
    setSize (width, height);
    addAndMakeVisible (*background);
    for (auto* c : std::initializer_list<juce::Component*> { &presetBar, &quality, &scope, &reverseMode, badge.get(), windowLabel.get(), &window,
                                                             &windowKnob, latency.get(), &size, &decay, &preDelay, &mix, &damping, &lowCut,
                                                             &highCut, &stereoWidth, &modulation })
        addAndMakeVisible (c);
    addChildComponent (toast);

    quality.setButtonTooltips ({ "Eco: 4 delay lines, lighter on CPU", "High: 8 delay lines with smoother modulation" });
    reverseMode.setButtonTooltips ({ "Normal forward reverb",
                                     "Swell (experimental): the tail fades in over the window length. No added latency.",
                                     "True Reverse (experimental): plays the tail backwards in windows. Adds latency equal to the "
                                     "window, reported to the host." });
    window.setButtonTooltip ("Reverse window: a tempo-synced division, or MS to set the length with the Window knob");

    const std::pair<Knob*, const char*> tips[] {
        { &size, "Room size: scales the delay network and early reflections" },
        { &decay, "Decay time (RT60): how long the tail takes to fall by 60 dB" },
        { &preDelay, "Gap between the dry sound and the start of the reverb" },
        { &mix, "Dry/wet balance" },
        { &damping, "High-frequency absorption in the tail" },
        { &lowCut, "High-pass filter on the reverb input" },
        { &highCut, "Low-pass filter on the reverb input" },
        { &stereoWidth, "Stereo width of the reverb: 0 % is mono, above 100 % is extra wide" },
        { &modulation, "Delay modulation: gentle movement that smooths metallic ringing" },
        { &windowKnob, "Reverse window length, used when MS is selected" },
    };
    for (const auto& [knob, tip] : tips)
    {
        knob->getSlider().setTooltip (juce::String (tip) + "\nDrag to adjust, Shift for fine, double-click to reset.");
        knob->setPopupParent (this);
    }

    presetBar.menuParent = this;
    presetBar.onSave = [this] { openSaveDialog(); };
    presetBar.onLoad = [this] { openLoadDialog(); };
    presetBar.onMessage = [this] (const juce::String& m) { showToast (m); };

    timerCallback();
    startTimerHz (10);
}

Faceplate::~Faceplate()
{
    stopTimer();
    dialog.reset();
}

void Faceplate::resized()
{
    background->setBounds (getLocalBounds());
    presetBar.setBounds (kPresetBar);
    quality.setBounds (kQuality);
    scope.setBounds (kGlass.reduced (2));

    // Reverse panel: padding 30 / 16 / 12, gap 7.
    const auto inner = kReversePanel.withTrimmedTop (30).reduced (16, 0).withTrimmedBottom (12);
    reverseMode.setBounds (inner.getX(), inner.getY(), inner.getWidth(), 42);
    windowLabel->setBounds (inner.getX(), inner.getY() + 49, inner.getWidth(), 12);
    window.setBounds (inner.getX(), inner.getY() + 67, inner.getWidth(), 24);
    const auto knobW = Knob::widthFor (Knob::Size::extraSmall) + 8;
    const auto knobH = Knob::heightFor (Knob::Size::extraSmall);
    const auto bottomY = inner.getY() + 100;
    windowKnob.setBounds (inner.getX(), bottomY, knobW, knobH);
    latency->setBounds (inner.getX() + knobW + 12, bottomY + (knobH - 60) / 2 - 4, inner.getWidth() - knobW - 12, 60);

    const auto titleW = juce::roundToInt (juce::GlyphArrangement::getStringWidth (Fonts::get().display (17.0f, 2.0f), "Reverse"));
    badge->setBounds (kReversePanel.getCentreX() + titleW / 2 + 8, kReversePanel.getY() + 9, Badge::preferredWidth(), 14);

    auto layoutRow = [] (juce::Rectangle<int> panel, std::initializer_list<Knob*> knobs, Knob::Size s) {
        const auto row = panel.withTrimmedTop (26).reduced (16, 0).withTrimmedBottom (12);
        const auto w = Knob::widthFor (s), h = Knob::heightFor (s);
        const auto n = static_cast<int> (knobs.size());
        const auto gap = static_cast<float> (row.getWidth() - n * w) / static_cast<float> (n + 1);
        int i = 0;
        for (auto* k : knobs)
        {
            const auto x = static_cast<float> (row.getX()) + gap * static_cast<float> (i + 1) + static_cast<float> (i * w);
            k->setBounds (juce::roundToInt (x), row.getY() + (row.getHeight() - h) / 2, w, h);
            ++i;
        }
    };
    layoutRow (kMainPanel, { &size, &decay, &preDelay, &mix }, Knob::Size::large);
    layoutRow (kTonePanel, { &damping, &lowCut, &highCut, &stereoWidth, &modulation }, Knob::Size::small);

    if (dialog != nullptr)
        dialog->setBounds (getLocalBounds());
}

void Faceplate::timerCallback()
{
    scope.wake();
    if (! isShowing() && isTimerRunning())
        return;
    presetBar.refresh();

    const auto mode = reverseMode.getSelectedIndex();
    const auto bpm = juce::roundToInt (processor.getHostBpm());
    if (bpm != lastBpm)
    {
        lastBpm = bpm;
        windowLabel->setText ("WINDOW " + juce::String (juce::CharPointer_UTF8 ("\xc2\xb7")) + " HOST " + juce::String (bpm) + " BPM");
    }
    window.setAlpha (mode == 0 ? 0.45f : 1.0f);
    windowKnob.setEnabled (mode != 0 && window.isMsMode());

    double windowMs = 0.0;
    if (window.isMsMode())
    {
        windowMs = state.getRawParameterValue (params::reverseWindowMs)->load();
    }
    else
    {
        static constexpr double beats[] { 0.5, 1.0, 2.0, 4.0 };
        const auto division = juce::jlimit (0, 3, juce::roundToInt (state.getRawParameterValue (params::reverseDivision)->load()));
        windowMs = 60000.0 / processor.getHostBpm() * beats[division];
    }

    if (mode == 2)
    {
        const auto sr = processor.getSampleRate() > 0.0 ? processor.getSampleRate() : 48000.0;
        auto samples = processor.getReportedLatencySamples();
        if (samples <= 0)
            samples = juce::roundToInt (windowMs * 0.001 * sr);
        latency->set (juce::String (juce::roundToInt (samples * 1000.0 / sr)) + " ms", withThousands (samples) + " smp @ " + formatRate (sr));
    }
    else
    {
        latency->set ("0 ms", mode == 1 ? "swell rise " + juce::String (juce::roundToInt (windowMs)) + " ms" : juce::String ("reverse off"));
    }
}

void Faceplate::mouseDown (const juce::MouseEvent& e)
{
    if (! e.mods.isPopupMenu() || onScaleChosen == nullptr)
        return;
    juce::PopupMenu menu;
    menu.setLookAndFeel (&getLookAndFeel());
    menu.addSectionHeader ("Editor size");
    const auto current = getScale ? getScale() : 1.0f;
    const float scales[] { 1.0f, 1.25f, 1.5f, 2.0f };
    for (int i = 0; i < 4; ++i)
        menu.addItem (i + 1, juce::String (juce::roundToInt (scales[i] * 100.0f)) + " %", true, std::abs (current - scales[i]) < 0.01f);
    menu.showMenuAsync (juce::PopupMenu::Options().withParentComponent (this).withMousePosition(),
                        [safe = juce::Component::SafePointer<Faceplate> (this), scales] (int id) {
                            if (safe != nullptr && id > 0 && safe->onScaleChosen)
                                safe->onScaleChosen (scales[id - 1]);
                        });
}

void Faceplate::showDialog (std::unique_ptr<ModalOverlay> d)
{
    dialog = std::move (d);
    dialog->onClose = [safe = juce::Component::SafePointer<Faceplate> (this)] {
        if (safe != nullptr)
            safe->closeDialog();
    };
    addAndMakeVisible (*dialog);
    dialog->setBounds (getLocalBounds());
    toast.toFront (false);
}

void Faceplate::openSaveDialog()
{
    auto d = std::make_unique<SaveDialog> (processor.getPresetManager(), [this] (const juce::String& m) { showToast (m); });
    auto* raw = d.get();
    showDialog (std::move (d));
    if (isShowing())
        raw->grabFocus();
}

void Faceplate::openLoadDialog()
{
    showDialog (std::make_unique<LoadDialog> (processor.getPresetManager(), [this] (const juce::String& m) { showToast (m); }));
    if (isShowing())
        dialog->grabKeyboardFocus();
}

void Faceplate::closeDialog()
{
    if (dialog != nullptr)
    {
        removeChildComponent (dialog.get());
        dialog.reset();
    }
    presetBar.refresh();
}
} // namespace snackverb::gui
