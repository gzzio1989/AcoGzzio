#include "PluginEditor.h"
#include "BinaryData.h"
#include "Tooltips.h"
#include <cmath>

namespace
{
    juce::Font makeFont (float h, bool bold = false)
    {
        return juce::Font (juce::FontOptions().withHeight (h).withStyle (bold ? "Bold" : "Regular"));
    }
    const char* kNoteNames[12] = { "C","C#","D","D#","E","F","F#","G","G#","A","A#","B" };
}

//==============================================================================
// Tuner
//==============================================================================
void TunerComponent::analyse()
{
    proc.readTunerBuffer (buffer);
    const int    N  = (int) buffer.size();
    const double sr = proc.getTunerSampleRate();
    if (N < 256 || sr < 8000.0) { hasPitch = false; return; }

    double sum = 0.0, mean = 0.0;
    for (int i = 0; i < N; ++i) mean += buffer[(size_t) i];
    mean /= N;
    for (int i = 0; i < N; ++i) { double v = buffer[(size_t) i] - mean; sum += v * v; }
    const double rms = std::sqrt (sum / N);
    if (rms < 0.0012) { hasPitch = false; return; }   // gate (low, so soft playing registers)

    const int minLag = juce::jmax (2, (int) (sr / 1000.0));   // up to 1000 Hz
    const int maxLag = juce::jmin (N - 2, (int) (sr / 70.0)); // down to 70 Hz
    if (maxLag <= minLag) { hasPitch = false; return; }

    std::vector<double> corr ((size_t) (maxLag + 1), 0.0);
    double best = 0.0; int bestLag = -1;
    for (int lag = minLag; lag <= maxLag; ++lag)
    {
        double ac = 0.0;
        for (int i = 0; i < N - lag; ++i)
            ac += (buffer[(size_t) i] - mean) * (buffer[(size_t) (i + lag)] - mean);
        corr[(size_t) lag] = ac;
        if (ac > best) { best = ac; bestLag = lag; }
    }
    if (bestLag <= 0 || best <= 0.0) { hasPitch = false; return; }

    // parabolic interpolation for sub-sample period (better cents accuracy)
    double period = bestLag;
    if (bestLag > minLag && bestLag < maxLag)
    {
        const double a = corr[(size_t) (bestLag - 1)];
        const double b = corr[(size_t) bestLag];
        const double c = corr[(size_t) (bestLag + 1)];
        const double denom = (a - 2.0 * b + c);
        if (std::abs (denom) > 1e-12)
            period = bestLag + 0.5 * (a - c) / denom;
    }

    freq = (float) (sr / period);
    const float refHz = proc.apvts.getRawParameterValue ("refpitch")->load();
    const double midi = 69.0 + 12.0 * std::log2 (freq / refHz);
    const int nearest = (int) std::lround (midi);
    cents = (float) ((midi - nearest) * 100.0);
    const int n  = ((nearest % 12) + 12) % 12;
    const int oct = nearest / 12 - 1;
    noteName = juce::String (kNoteNames[n]) + juce::String (oct);
    hasPitch = true;
}

void TunerComponent::timerCallback()
{
    analyse();

    if (hasPitch)
    {
        hold = 18;
        const float sm = 0.12f;
        dispCents += (cents - dispCents) * sm;
        dispFreq  += (freq  - dispFreq)  * sm;
        if (dispFreq <= 0.0f) dispFreq = freq;
    }
    else if (hold > 0)
    {
        --hold;
        dispCents += (0.0f - dispCents) * 0.06f;
    }

    // smooth meter readouts (proc values are already ballistic; ease here for extra smoothness)
    dispIn  += (proc.getInputLevel()         - dispIn)  * 0.25f;
    dispOut += (proc.getOutputLevel()        - dispOut) * 0.25f;
    dispGR  += (proc.getGainReductionDb()    - dispGR)  * 0.25f;

    // keep the ref-pitch combo in sync with the APVTS (e.g. after preset load)
    const int apvtsHz = (int) std::round (
        proc.apvts.getRawParameterValue ("refpitch")->load());
    if (refPitchBox.getSelectedId() != apvtsHz)
        refPitchBox.setSelectedId (apvtsHz, juce::dontSendNotification);

    repaint();
}

void TunerComponent::paint (juce::Graphics& g)
{
    auto r = getLocalBounds().toFloat();
    g.setColour (Palette::ink.withAlpha (0.35f));
    g.fillRoundedRectangle (r, 12.0f);
    g.setColour (Palette::panelHi.withAlpha (0.7f));
    g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.2f);

    g.setColour (Palette::butter.withAlpha (0.9f));
    g.setFont (makeFont (11.0f, true));
    g.drawText ("TUNER", r.withTrimmedLeft (14).withHeight (22).translated (0, 4),
                juce::Justification::centredLeft);

    auto body = getLocalBounds().reduced (16, 8).withTrimmedTop (16);
    const bool show = (hold > 0);   // show note (and keep it briefly after the note stops)

    // note name (big, left)
    auto noteBox = body.removeFromLeft (110);
    g.setColour (show ? Palette::cream : Palette::cream.withAlpha (0.4f));
    g.setFont (makeFont (40.0f, true));
    g.drawText (show ? noteName : juce::String ("--"), noteBox, juce::Justification::centred);

    // cents meter (right)
    auto meter = body.reduced (8, 14).toFloat();
    const float midX = meter.getCentreX();
    g.setColour (Palette::ink.withAlpha (0.4f));
    g.fillRoundedRectangle (meter, 5.0f);
    // centre line
    g.setColour (Palette::cream.withAlpha (0.6f));
    g.fillRect (midX - 1.0f, meter.getY(), 2.0f, meter.getHeight());

    if (show)
    {
        const float norm = juce::jlimit (-1.0f, 1.0f, dispCents / 50.0f);
        const float px = midX + norm * (meter.getWidth() * 0.5f - 6.0f);
        const bool inTune = std::abs (dispCents) < 5.0f;
        g.setColour (inTune ? Palette::green : Palette::butter);
        g.fillRoundedRectangle (px - 4.0f, meter.getY() + 2.0f, 8.0f, meter.getHeight() - 4.0f, 3.0f);

        g.setColour (inTune ? Palette::green : Palette::cream.withAlpha (0.85f));
        g.setFont (makeFont (12.0f, true));
        g.drawText ((dispCents >= 0 ? "+" : "") + juce::String (juce::roundToInt (dispCents)) + " cent  /  "
                        + juce::String (dispFreq, 1) + " Hz",
                    getLocalBounds().reduced (16, 6).withTrimmedTop (44),
                    juce::Justification::centredRight);
    }

    // ---- level meters (IN / OUT / GR) ----
    {
        auto mArea = getLocalBounds().reduced (14, 4).withTop (getHeight() - 36).toFloat();
        const float bH = 8.0f, bGap = 3.0f;
        auto toNorm = [] (float lin) {
            float db = 20.0f * std::log10 (juce::jmax (lin, 1e-6f));
            return juce::jlimit (0.0f, 1.0f, (db + 60.0f) / 60.0f);
        };

        struct Bar { float val; juce::String label; juce::Colour col; };
        Bar bars[3] = {
            { toNorm (dispIn),  "IN",  Palette::green  },
            { toNorm (dispOut), "OUT", Palette::butter },
            { juce::jlimit (0.0f, 1.0f, -dispGR / 18.0f), "GR", Palette::red }
        };

        for (auto& bar : bars)
        {
            g.setColour (Palette::ink.withAlpha (0.45f));
            g.fillRoundedRectangle (mArea.withHeight (bH), 3.0f);
            g.setColour (bar.col);
            g.fillRoundedRectangle (mArea.withWidth (mArea.getWidth() * bar.val).withHeight (bH), 3.0f);
            g.setColour (Palette::cream.withAlpha (0.7f));
            g.setFont (makeFont (9.5f, true));
            g.drawText (bar.label, mArea.withHeight (bH), juce::Justification::centredLeft);
            mArea.setY (mArea.getY() + bH + bGap);
        }
    }
}

void TunerComponent::resized()
{
    // ref-pitch combo top-right of the panel
    refPitchBox.setBounds (getWidth() - 96, 3, 90, 20);
}

//==============================================================================
// Editor
//==============================================================================
AcoGujjioContent::AcoGujjioContent (AcoGujjioProcessor& p)
    : processor (p), tuner (p)
{
    mascot = juce::ImageCache::getFromMemory (BinaryData::character_jpg, BinaryData::character_jpgSize);

    addKnob (lowCut,   "lowcut",   "LOW CUT",   tip::lowcut(),   "Hz");
    addKnob (gate,     "gate",     "GATE",      tip::gate_tip(), "dB");
    addKnob (mudFreq,  "mudfreq",  tip::lbl_mudfreq(), tip::mudfreq(),  "Hz");
    addKnob (mudGain,  "mudgain",  tip::lbl_mudgain(), tip::mudgain(),  "dB");
    addKnob (presence, "presence", "PRESENCE",  tip::presence(), "dB");
    addKnob (air,      "air",      "AIR",       tip::air(),      "dB");
    addKnob (enhance,  "enhance",  "ENHANCE",   tip::enhance(),  "%");
    addKnob (thresh,   "thresh",   "THRESHOLD", tip::thresh(),   "dB");
    addKnob (ratio,    "ratio",    "RATIO",     tip::ratio(),    "");
    addKnob (attack,   "attack",   "ATTACK",    tip::attack(),   "ms");
    addKnob (release,  "release",  "RELEASE",   tip::release(),  "ms");
    addKnob (warmth,   "drive",    "WARMTH",    tip::warmth(),   "%");
    addKnob (makeup,   "makeup",   "MAKEUP",    tip::makeup(),   "dB");
    addKnob (mix,      "mix",      "MIX",       tip::mix(),      "%");
    addKnob (width,    "width",    "WIDTH",     tip::width(),    "%");
    addKnob (revSize,  "revsize",  "REV SIZE",  tip::revsize(),  "%");
    addKnob (revMix,   "revmix",   "REVERB",    tip::revmix(),   "%");

    sceneSolo.setButtonText (tip::song_mode());

    auto setupRadio = [this] (juce::TextButton& b, int group, bool on)
    {
        b.setClickingTogglesState (true);
        b.setRadioGroupId (group);
        b.setToggleState (on, juce::dontSendNotification);
        styleButton (b, Palette::panelHi);
        b.setColour (juce::TextButton::buttonOnColourId, Palette::butter);  // selected = butter bg + ink text
    };
    setupRadio (voiceNatural, 1001, true);
    setupRadio (voiceD45,     1001, false);
    setupRadio (sceneSolo,    1002, false);
    setupRadio (sceneBand,    1002, false);
    setupRadio (sceneStudio,  1002, true);

    voiceNatural.onClick = [this] { currentVoicing = 0; applyVoicingScene(); };
    voiceD45    .onClick = [this] { currentVoicing = 1; applyVoicingScene(); };
    sceneSolo   .onClick = [this] { currentScene   = 0; applyVoicingScene(); };
    sceneBand   .onClick = [this] { currentScene   = 1; applyVoicingScene(); };
    sceneStudio .onClick = [this] { currentScene   = 2; applyVoicingScene(); };

    styleButton (resetButton, Palette::red);
    resetButton.setTooltip ("All knobs back to default");
    resetButton.onClick = [this]
    {
        for (auto* param : processor.getParameters())
            param->setValueNotifyingHost (param->getDefaultValue());
    };

    styleButton (abA, Palette::panel);
    styleButton (abB, Palette::panel);
    styleButton (abCopy, Palette::panel);
    styleButton (saveButton, Palette::panel);
    styleButton (loadButton, Palette::panel);
    abA.setTooltip ("Recall snapshot A"); abB.setTooltip ("Recall snapshot B");
    abCopy.setTooltip ("Copy current settings to the other slot");
    saveButton.setTooltip ("Save current settings to a file");
    loadButton.setTooltip ("Load settings from a file");
    abA.onClick    = [this] { switchSlot (0); };
    abB.onClick    = [this] { switchSlot (1); };
    abCopy.onClick = [this]
    {
        (currentSlot == 0 ? stateB : stateA) = processor.apvts.copyState();
    };
    saveButton.onClick = [this] { savePreset(); };
    loadButton.onClick = [this] { loadPreset(); };

    addAndMakeVisible (tuner);

    zoomButton.setClickingTogglesState (true);
    zoomButton.setTooltip (tip::zoom_tip());
    zoomButton.setButtonText (tip::zoom_big());
    zoomButton.onClick = [this]
    {
        const bool large = zoomButton.getToggleState();
        zoomButton.setButtonText (large ? tip::zoom_normal() : tip::zoom_big());
        if (onZoomToggle) onZoomToggle (large);
    };
    styleButton (zoomButton, Palette::panel);

    // initialise A/B snapshots from the current state
    stateA = processor.apvts.copyState();
    stateB = stateA.createCopy();
    updateABButtons();

    setSize (720, 824);
}

void AcoGujjioContent::styleButton (juce::TextButton& b, juce::Colour col)
{
    b.setColour (juce::TextButton::buttonColourId, col);
    addAndMakeVisible (b);
}

juce::Font AcoGujjioContent::cfont (float h, bool bold) const
{
    return juce::Font (juce::FontOptions().withHeight (h * fontScale)
                                          .withStyle (bold ? "Bold" : "Regular"));
}

void AcoGujjioContent::setFontScale (float s)
{
    fontScale = juce::jmax (0.5f, s);
    sendLookAndFeelChange();   // make labels & slider value boxes re-query the scaled font
    resized();
    repaint();
}

void AcoGujjioContent::addKnob (Knob& k, const juce::String& paramID, const juce::String& text,
                               const juce::String& tooltip, const juce::String& suffix)
{
    k.slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k.slider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 76, 22);
    if (suffix.isNotEmpty())
        k.slider.setTextValueSuffix (" " + suffix);
    k.slider.setTooltip (tooltip);
    addAndMakeVisible (k.slider);

    k.label.setText (text, juce::dontSendNotification);
    k.label.setJustificationType (juce::Justification::centred);
    k.label.getProperties().set ("fontH", 12.5);   // base size; LnF scales it for large view
    k.label.getProperties().set ("bold", true);
    k.label.setColour (juce::Label::textColourId, Palette::butter);
    k.label.setTooltip (tooltip);
    addAndMakeVisible (k.label);

    k.attach = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment>
                   (processor.apvts, paramID, k.slider);
}

void AcoGujjioContent::applyVoicingScene()
{
    auto setP = [this] (const juce::String& id, float v)
    {
        if (auto* prm = processor.apvts.getParameter (id))
            prm->setValueNotifyingHost (processor.apvts.getParameterRange (id).convertTo0to1 (v));
    };

    // --- 1. Voicing = instrument tone character ---
    float lc, mf, mg, pr, ai, en, dr, rs, rm;
    if (currentVoicing == 1) // D-45 (Martin): scooped low-mids, deep body, sparkling top
    {
        lc = 60; mf = 320; mg = -5; pr = 2; ai = 5; en = 18; dr = 28; rs = 35; rm = 14;
    }
    else                     // Natural
    {
        lc = 75; mf = 220; mg = -4; pr = 0; ai = 3; en = 12; dr = 20; rs = 25; rm = 8;
    }

    // --- 2. Scene = context; sets dynamics/space and nudges the voicing ---
    float th, ra, at, re, mk, wd;
    switch (currentScene)
    {
        case 0: // Solo / 弾き語り : intimate, wide, room for the voice
            th = -24; ra = 3.5f; at = 12; re = 180; mk = 4; wd = 35;
            pr -= 2;            // pull back where vocals sit
            rm += 4;            // a touch more air/space
            break;
        case 1: // Band : tight, centred, cuts through a mix
            th = -26; ra = 4.0f; at = 5; re = 120; mk = 5; wd = 10;
            lc += 25;           // clear room for bass/kick
            pr += 3;            // presence to cut through
            en  = juce::jmax (0.0f, en - 6);   // less exciter (avoid harshness in mix)
            rm  = juce::jmax (0.0f, rm - 6);   // drier to stay upfront
            break;
        default: // Studio : neutral reference
            th = -20; ra = 3.0f; at = 10; re = 150; mk = 3; wd = 0;
            break;
    }

    setP ("lowcut", lc);   setP ("mudfreq", mf); setP ("mudgain", mg); setP ("presence", pr);
    setP ("air", ai);      setP ("enhance", en); setP ("thresh", th);  setP ("ratio", ra);
    setP ("attack", at);   setP ("release", re); setP ("drive", dr);   setP ("makeup", mk);
    setP ("mix", 100);     setP ("width", wd);   setP ("revsize", rs); setP ("revmix", rm);

    // gate: off(-80) for Natural/Studio, light for D-45, tighter for Solo & Band
    float gt = -80.0f;
    if (currentScene == 0) gt = -62.0f;   // Solo: moderate gating
    if (currentScene == 1) gt = -56.0f;   // Band: tighter (cleaner between phrases)
    if (currentVoicing == 1 && currentScene == 2) gt = -72.0f;  // D-45 Studio: light touch
    setP ("gate", gt);
}

void AcoGujjioContent::switchSlot (int target)
{
    if (target == currentSlot) return;
    (currentSlot == 0 ? stateA : stateB) = processor.apvts.copyState();   // save edits
    const auto& t = (target == 0 ? stateA : stateB);
    if (t.isValid())
        processor.apvts.replaceState (t.createCopy());                    // recall target
    currentSlot = target;
    updateABButtons();
}

void AcoGujjioContent::updateABButtons()
{
    abA.setToggleState (currentSlot == 0, juce::dontSendNotification);
    abB.setToggleState (currentSlot == 1, juce::dontSendNotification);
    const auto colA = currentSlot == 0 ? Palette::butter : Palette::panel;
    const auto colB = currentSlot == 1 ? Palette::butter : Palette::panel;
    abA.setColour (juce::TextButton::buttonColourId,   colA);
    abA.setColour (juce::TextButton::buttonOnColourId, colA);
    abB.setColour (juce::TextButton::buttonColourId,   colB);
    abB.setColour (juce::TextButton::buttonOnColourId, colB);
}

void AcoGujjioContent::savePreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Save AcoGzzio preset",
                  juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
                      .getChildFile ("AcoGzzio.xml"),
                  "*.xml");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode
                          | juce::FileBrowserComponent::warnAboutOverwriting,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f != juce::File())
                if (auto xml = processor.apvts.copyState().createXml())
                    xml->writeTo (f);
        });
}

void AcoGujjioContent::loadPreset()
{
    chooser = std::make_unique<juce::FileChooser> ("Load AcoGzzio preset",
                  juce::File::getSpecialLocation (juce::File::userDocumentsDirectory),
                  "*.xml");
    chooser->launchAsync (juce::FileBrowserComponent::openMode
                          | juce::FileBrowserComponent::canSelectFiles,
        [this] (const juce::FileChooser& fc)
        {
            auto f = fc.getResult();
            if (f.existsAsFile())
                if (auto xml = juce::XmlDocument::parse (f))
                    if (xml->hasTagName (processor.apvts.state.getType()))
                        processor.apvts.replaceState (juce::ValueTree::fromXml (*xml));
        });
}

//==============================================================================
void AcoGujjioContent::paint (juce::Graphics& g)
{
    g.setGradientFill (juce::ColourGradient (Palette::navyTop, 0, 0,
                                             Palette::navyBot, 0, (float) getHeight(), false));
    g.fillRect (getLocalBounds());

    // header: mascot + title
    if (mascot.isValid())
    {
        const float side = 120.0f;
        juce::Rectangle<float> dst (0, 0, side, side);
        dst.setCentre ((float) getWidth() * 0.5f, 70.0f);
        g.setColour (Palette::ink.withAlpha (0.18f));
        g.fillRoundedRectangle (dst.expanded (6.0f), 16.0f);
        g.drawImage (mascot, dst, juce::RectanglePlacement::centred, false);
    }

    g.setColour (Palette::butter);
    g.setFont (makeFont (28.0f, true));
    g.drawText (tip::title(), juce::Rectangle<int> (0, 128, getWidth(), 30), juce::Justification::centred);

    g.setColour (Palette::cream.withAlpha (0.75f));
    g.setFont (makeFont (10.5f));
    g.drawText ("G'zzio  /  ACOUSTIC ENHANCER", juce::Rectangle<int> (0, 156, getWidth(), 14),
                juce::Justification::centred);

    auto drawPanel = [&g, this] (juce::Rectangle<int> area, const juce::String& title)
    {
        auto r = area.toFloat();
        g.setColour (Palette::panel.withAlpha (0.55f));
        g.fillRoundedRectangle (r, 12.0f);
        g.setColour (Palette::panelHi.withAlpha (0.7f));
        g.drawRoundedRectangle (r.reduced (0.5f), 12.0f, 1.2f);
        g.setColour (Palette::butter.withAlpha (0.9f));
        g.setFont (cfont (12.0f, true));
        g.drawText (title, area.withTrimmedLeft (14).withHeight (24).translated (0, 4),
                    juce::Justification::centredLeft);
    };
    drawPanel (eqArea,  "EQ");
    drawPanel (dynArea, "DYNAMICS");
    drawPanel (outArea, "OUTPUT  /  SPACE  /  REVERB");

    g.setColour (Palette::cream.withAlpha (0.55f));
    g.setFont (cfont (10.5f));
    g.drawText (tip::hint(), juce::Rectangle<int> (0, getHeight() - 20, getWidth(), 16),
                juce::Justification::centred);
}

void AcoGujjioContent::placeRow (juce::Rectangle<int> area, std::initializer_list<Knob*> ks)
{
    area.removeFromTop (28);
    area.reduce (10, 6);
    const int n  = (int) ks.size();
    const int cw = area.getWidth() / n;
    int i = 0;
    for (auto* k : ks)
    {
        juce::Rectangle<int> cell (area.getX() + i * cw, area.getY(), cw, area.getHeight());
        k->label.setBounds (cell.removeFromTop (22));
        k->slider.setBounds (cell.reduced (4));
        ++i;
    }
}

void AcoGujjioContent::resized()
{
    const int pad = 12;
    const int w   = getWidth() - 2 * pad;
    const int bh  = 24;

    // voicing row (instrument tone)
    int y = 174;
    const int vw = (w - 6) / 2;
    voiceNatural.setBounds (pad,          y, vw, bh);
    voiceD45    .setBounds (pad + vw + 6, y, vw, bh);

    // scene row (context) - combines with the voicing above
    y = 202;
    const int sw = (w - 2 * 6) / 3;
    sceneSolo  .setBounds (pad,                y, sw, bh);
    sceneBand  .setBounds (pad + sw + 6,       y, sw, bh);
    sceneStudio.setBounds (pad + 2 * (sw + 6), y, sw, bh);

    // A/B + preset + reset row
    y = 230;
    resetButton.setBounds (getWidth() - pad - 72, y, 72, bh);
    int bx = pad;
    auto place = [&] (juce::TextButton& b, int bw) { b.setBounds (bx, y, bw, bh); bx += bw + 6; };
    place (abA, 42); place (abB, 42); place (abCopy, 52); place (saveButton, 62); place (loadButton, 62);
    place (zoomButton, 104);

    // tuner
    tuner.setBounds (pad, 262, w, 96);    // taller to fit meter bars

    // sections
    const int top = 366, secH = 140, gap = 6;
    eqArea  = { pad, top,                    w, secH };
    dynArea = { pad, top + (secH + gap),     w, secH };
    outArea = { pad, top + 2 * (secH + gap), w, secH };

    placeRow (eqArea,  { &lowCut, &mudFreq, &mudGain, &presence, &air, &enhance });
    placeRow (dynArea, { &gate, &thresh, &ratio, &attack, &release, &warmth });
    placeRow (outArea, { &makeup, &mix, &width, &revSize, &revMix });
}

//==============================================================================
// Thin editor: owns the look-and-feel and scales the content for the large view.
//==============================================================================
AcoGujjioEditor::AcoGujjioEditor (AcoGujjioProcessor& p)
    : AudioProcessorEditor (&p), processor (p), content (p)
{
    setLookAndFeel (&lnf);
    addAndMakeVisible (content);
    content.onZoomToggle = [this] (bool large)
    {
        const float s = large ? 1.35f : 1.0f;
        lnf.setFontScale (s);     // scales slider value boxes & labels via the LookAndFeel
        content.setFontScale (s); // scales the painted titles / section headers / hint
    };
    setSize (baseW, baseH);       // window size never changes; only fonts grow
}

AcoGujjioEditor::~AcoGujjioEditor()
{
    setLookAndFeel (nullptr);
}

void AcoGujjioEditor::resized()
{
    content.setBounds (getLocalBounds());
}
