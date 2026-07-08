#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <vector>
#include "PluginProcessor.h"

//==============================================================================
namespace Palette
{
    const juce::Colour navyTop { 0xff2a3c63 };
    const juce::Colour navyBot { 0xff1a2540 };
    const juce::Colour panel   { 0xff2f4470 };
    const juce::Colour panelHi { 0xff3a5285 };
    const juce::Colour cream   { 0xfff4f0e6 };
    const juce::Colour butter  { 0xfff2cf4a };
    const juce::Colour red     { 0xffc04a44 };
    const juce::Colour green   { 0xff7ab85a };
    const juce::Colour ink     { 0xff141b2e };
}

//==============================================================================
class GujjioLookAndFeel : public juce::LookAndFeel_V4
{
public:
    GujjioLookAndFeel()
    {
        setColour (juce::Label::textColourId, Palette::cream);
        setColour (juce::Slider::textBoxTextColourId, Palette::cream);
        setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
        setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
        setColour (juce::TooltipWindow::backgroundColourId, Palette::ink);
        setColour (juce::TooltipWindow::textColourId, Palette::cream);
        setColour (juce::TextButton::buttonColourId, Palette::panelHi);
        setColour (juce::TextButton::textColourOffId, Palette::cream);
        setColour (juce::TextButton::textColourOnId, Palette::ink);
    }

    void setFontScale (float s) { fontScale = juce::jmax (0.5f, s); }

    // Slider value boxes and any label without an explicit font flow through here,
    // so a single scale controls all of that text. Per-label size/bold come from
    // component properties ("fontH" / "bold").
    juce::Font getLabelFont (juce::Label& l) override
    {
        const float base = (float) l.getProperties().getWithDefault ("fontH", 14.0);
        const bool  bold = (bool)  l.getProperties().getWithDefault ("bold", false);
        return juce::Font (juce::FontOptions().withHeight (base * fontScale)
                                              .withStyle (bold ? "Bold" : "Regular"));
    }

    // Draw every label (knob names AND slider value boxes) with the scaled font,
    // regardless of any font the Slider set internally. drawFittedText auto-fits
    // so text never clips even in the large view.
    void drawLabel (juce::Graphics& g, juce::Label& l) override
    {
        if (l.isBeingEdited())
            return;   // a TextEditor child is shown while editing

        const auto f = getLabelFont (l);
        g.setColour (l.findColour (juce::Label::textColourId)
                         .withMultipliedAlpha (l.isEnabled() ? 1.0f : 0.5f));
        g.setFont (f);
        const auto area = l.getBorderSize().subtractedFrom (l.getLocalBounds());
        g.drawFittedText (l.getText(), area, l.getJustificationType(),
                          juce::jmax (1, (int) ((float) area.getHeight() / f.getHeight())),
                          l.getMinimumHorizontalScale());
    }

    void drawRotarySlider (juce::Graphics& g, int x, int y, int width, int height,
                           float pos, float startAngle, float endAngle, juce::Slider&) override
    {
        auto bounds = juce::Rectangle<float> ((float) x, (float) y, (float) width, (float) height).reduced (8.0f);
        const float radius = juce::jmin (bounds.getWidth(), bounds.getHeight()) * 0.5f;
        const auto  c      = bounds.getCentre();
        const float angle  = startAngle + pos * (endAngle - startAngle);

        juce::Path track;
        track.addCentredArc (c.x, c.y, radius, radius, 0.0f, startAngle, endAngle, true);
        g.setColour (Palette::ink.withAlpha (0.45f));
        g.strokePath (track, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        juce::Path value;
        value.addCentredArc (c.x, c.y, radius, radius, 0.0f, startAngle, angle, true);
        g.setColour (Palette::butter);
        g.strokePath (value, juce::PathStrokeType (5.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

        const float kr = radius - 9.0f;
        juce::ColourGradient grad (Palette::cream.brighter (0.15f), c.x, c.y - kr,
                                   Palette::cream.darker (0.28f),   c.x, c.y + kr, false);
        g.setGradientFill (grad);
        g.fillEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f);
        g.setColour (Palette::ink.withAlpha (0.55f));
        g.drawEllipse (c.x - kr, c.y - kr, kr * 2.0f, kr * 2.0f, 1.5f);

        juce::Path pointer;
        const float pOut = kr * 0.78f, pIn = kr * 0.28f;
        pointer.startNewSubPath (c.x + pIn  * std::sin (angle), c.y - pIn  * std::cos (angle));
        pointer.lineTo          (c.x + pOut * std::sin (angle), c.y - pOut * std::cos (angle));
        g.setColour (Palette::red);
        g.strokePath (pointer, juce::PathStrokeType (3.0f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    }

    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                               bool over, bool down) override
    {
        auto r = b.getLocalBounds().toFloat();
        auto col = bg;
        if (down || b.getToggleState()) col = col.brighter (0.0f);
        else if (over) col = col.brighter (0.12f);
        g.setColour (col);
        g.fillRoundedRectangle (r, 6.0f);
        g.setColour (Palette::ink.withAlpha (0.4f));
        g.drawRoundedRectangle (r.reduced (0.5f), 6.0f, 1.0f);
    }

private:
    float fontScale { 1.0f };
};

//==============================================================================
// Zero-latency chromatic tuner display. Reads the processor's analysis ring on
// a GUI timer (audio itself is never delayed).
class TunerComponent : public juce::Component, private juce::Timer
{
public:
    explicit TunerComponent (AcoGujjioProcessor& p) : proc (p)
    {
        buffer.resize ((size_t) AcoGujjioProcessor::tunerSize);
        for (int hz = 415; hz <= 445; ++hz)
            refPitchBox.addItem (juce::String (hz) + " Hz", hz);
        refPitchBox.setSelectedId (440, juce::dontSendNotification);
        refPitchBox.setJustificationType (juce::Justification::centred);
        refPitchBox.onChange = [this]
        {
            if (auto* prm = proc.apvts.getParameter ("refpitch"))
                prm->setValueNotifyingHost (
                    proc.apvts.getParameterRange ("refpitch")
                        .convertTo0to1 ((float) refPitchBox.getSelectedId()));
        };
        addAndMakeVisible (refPitchBox);
        startTimerHz (30);
    }

    void paint   (juce::Graphics& g) override;
    void resized ()                  override;

private:
    void timerCallback() override;
    void analyse();

    AcoGujjioProcessor& proc;
    std::vector<float>  buffer;
    juce::ComboBox      refPitchBox;

    juce::String noteName  { "--" };
    float cents    { 0.0f }, freq     { 0.0f };
    bool  hasPitch { false };
    float dispCents { 0.0f }, dispFreq { 0.0f };
    int   hold { 0 };

    // smoothed meter display values
    float dispIn { 0.0f }, dispOut { 0.0f }, dispGR { 0.0f };
};

//==============================================================================
// All controls live here, laid out at a fixed "design" size (720 x 824).
// The editor scales this whole component up for the large/accessible view.
class AcoGujjioContent : public juce::Component
{
public:
    explicit AcoGujjioContent (AcoGujjioProcessor&);

    void paint (juce::Graphics&) override;
    void resized() override;

    void setFontScale (float s);                 // enlarge text only (window stays same size)

    std::function<void (bool)> onZoomToggle;   // true = large view

private:
    struct Knob
    {
        juce::Slider slider;
        juce::Label  label;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attach;
    };

    void addKnob (Knob& k, const juce::String& paramID, const juce::String& text,
                  const juce::String& tooltip, const juce::String& suffix);
    void placeRow (juce::Rectangle<int> area, std::initializer_list<Knob*> ks);
    void styleButton (juce::TextButton& b, juce::Colour col);
    juce::Font cfont (float h, bool bold = false) const;   // scaled font for paint()
    void applyVoicingScene();
    void switchSlot (int target);
    void updateABButtons();
    void savePreset();
    void loadPreset();

    AcoGujjioProcessor& processor;
    juce::Image         mascot;
    juce::TooltipWindow tooltipWindow { this, 450 };
    TunerComponent      tuner;

    Knob lowCut, gate, mudFreq, mudGain, presence, air, enhance,
         thresh, ratio, attack, release, warmth,
         makeup, mix, width, revSize, revMix;

    // Voicing (instrument tone) and Scene (context) are independent and combine.
    juce::TextButton voiceNatural { "Natural" }, voiceD45 { "D-45" };
    juce::TextButton sceneSolo, sceneBand { "Band" }, sceneStudio { "Studio" };
    int currentVoicing { 0 };   // 0 = Natural, 1 = D-45
    int currentScene   { 2 };   // 0 = Solo,    1 = Band, 2 = Studio

    juce::TextButton resetButton { "RESET" };
    juce::TextButton abA { "A" }, abB { "B" }, abCopy { "A>B" }, saveButton { "SAVE" }, loadButton { "LOAD" };
    juce::TextButton zoomButton;   // large/normal view toggle

    juce::ValueTree stateA, stateB;
    int             currentSlot { 0 };
    std::unique_ptr<juce::FileChooser> chooser;

    juce::Rectangle<int> eqArea, dynArea, outArea;
    float fontScale { 1.0f };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcoGujjioContent)
};

//==============================================================================
class AcoGujjioEditor : public juce::AudioProcessorEditor
{
public:
    explicit AcoGujjioEditor (AcoGujjioProcessor&);
    ~AcoGujjioEditor() override;

    void resized() override;

private:
    static constexpr int baseW = 720;
    static constexpr int baseH = 824;

    AcoGujjioProcessor& processor;
    GujjioLookAndFeel   lnf;
    AcoGujjioContent    content;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AcoGujjioEditor)
};
