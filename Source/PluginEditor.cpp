#include "PluginEditor.h"
#include "Presets.h"

using namespace xclip;

namespace
{
using RF = juce::Rectangle<float>;

// ---- layout (logical coordinates, 1080 x 660) ------------------------------
struct PanelDef { RF r; const char* title; };
const PanelDef panels[] = {
    { { 16, 84, 320, 316 },  "DRIVE" },
    { { 348, 84, 400, 316 }, "CLIP SCOPE" },
    { { 760, 84, 304, 316 }, "METERS" },
    { { 16, 412, 544, 232 }, "MULTIBAND" },
    { { 572, 412, 176, 232 }, "STEREO" },
    { { 760, 412, 304, 232 }, "OUTPUT" },
};

constexpr float titleH = 26.0f;
const RF scopeArea { 366, 122, 364, 172 };

constexpr float mbLeft = 28.0f, mbWidth = 520.0f;
float mbColCentre (int col) { return mbLeft + mbWidth / 7.0f * ((float) col + 0.5f); }

const char* bandNames[] = { "LOW", "LOW-MID", "HIGH-MID", "HIGH" };

constexpr float rotaryStart = juce::MathConstants<float>::pi * 1.22f;
constexpr float rotaryEnd = juce::MathConstants<float>::pi * 2.78f;
} // namespace

//==============================================================================
namespace xclip
{
ChoiceButtons::ChoiceButtons (juce::RangedAudioParameter& p, const juce::StringArray& labels, int columns)
    : attachment (p, [this] (float v) { update (v); }), cols (columns)
{
    for (int i = 0; i < labels.size(); ++i)
    {
        auto* b = buttons.add (new juce::TextButton (labels[i]));
        b->setClickingTogglesState (false);
        b->onClick = [this, i] { attachment.setValueAsCompleteGesture ((float) i); };
        addAndMakeVisible (b);
    }
    attachment.sendInitialUpdate();
}

void ChoiceButtons::update (float index)
{
    const int idx = juce::roundToInt (index);
    for (int i = 0; i < buttons.size(); ++i)
        buttons[i]->setToggleState (i == idx, juce::dontSendNotification);
}

void ChoiceButtons::resized()
{
    const int rows = (buttons.size() + cols - 1) / cols;
    const float w = ((float) getWidth() - gap * (float) (cols - 1)) / (float) cols;
    const float h = ((float) getHeight() - gap * (float) (rows - 1)) / (float) rows;
    for (int i = 0; i < buttons.size(); ++i)
    {
        const int r = i / cols, c = i % cols;
        buttons[i]->setBounds (RF ((float) c * (w + gap), (float) r * (h + gap), w, h).toNearestInt());
    }
}

void LcdButton::paintButton (juce::Graphics& g, bool over, bool)
{
    auto r = getLocalBounds().toFloat().reduced (2.0f * uiScale);
    drawLcdWindow (g, r, uiScale);
    g.setFont (Fonts::lcd (juce::jmin (r.getHeight() * 0.58f, 17.0f * uiScale)));
    g.setColour (over ? colours::accentHot : colours::accent);
    g.drawFittedText (getButtonText(), r.reduced (10.0f * uiScale, 0).toNearestInt(), juce::Justification::centredLeft, 1);
}
} // namespace xclip

//==============================================================================
AlphaXClipEditor::AlphaXClipEditor (AlphaXClipProcessor& p)
    : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    setOpaque (true);

    // DRIVE
    addKnob (ids::input, "INPUT", { 52, 146, 140, 140 }, "Input gain into the clipper. Push it to clip harder.", true);
    addKnob (ids::threshold, "THRESHOLD", { 228, 126, 84, 84 }, "Clipping threshold. Lower = more clipping.");
    addKnob (ids::softness, "SOFTNESS", { 228, 240, 84, 84 }, "Knee softness / character of the clip curve.");
    addToggle (autoGain, ids::autoGain, "AUTO GAIN", { 62, 352, 130, 22 }, "Compensates the output for the threshold setting.");

    // CLIP MODE
    {
        juce::StringArray names;
        for (int i = 0; i < numClipModes; ++i) names.add (clipModeName (i));
        modeButtons = std::make_unique<ChoiceButtons> (*proc.apvts.getParameter (ids::mode), names, 4);
        addAndMakeVisible (*modeButtons);
        placed.push_back ({ modeButtons.get(), RF (366, 306, 364, 80) });
    }
    addAndMakeVisible (scope);
    placed.push_back ({ &scope, scopeArea });

    // METERS
    addAndMakeVisible (grMeter);
    placed.push_back ({ &grMeter, RF (776, 116, 272, 120) });
    addAndMakeVisible (loudness);
    placed.push_back ({ &loudness, RF (776, 242, 196, 80) });
    addAndMakeVisible (resetLufs);
    resetLufs.setTooltip ("Reset integrated loudness");
    resetLufs.onClick = [this] { proc.resetLoudness(); };
    placed.push_back ({ &resetLufs, RF (980, 269, 68, 26) });
    addAndMakeVisible (peaks);
    placed.push_back ({ &peaks, RF (776, 328, 272, 62) });

    // MULTIBAND
    addToggle (mbOn, ids::mbOn, "ACTIVE", { 380, 416, 80, 20 }, "Enable 4-band processing.");
    addToggle (mbFinal, ids::mbFinal, "FINAL CLIP", { 462, 416, 94, 20 }, "Clip the summed bands again with the main mode.");
    for (int b = 0; b < numBands; ++b)
    {
        const float cx = mbColCentre (b * 2);
        addCombo (bandMode[b], ids::bandMode (b), RF (cx - 44, 472, 88, 26), juce::String ("Clip mode for the ") + bandNames[b] + " band.");
        addKnob (ids::bandDrive (b), "DRIVE", RF (cx - 30, 510, 60, 60), "Drives this band into its clipper.");
    }
    const char* xoIds[] = { ids::xover1, ids::xover2, ids::xover3 };
    for (int i = 0; i < 3; ++i)
    {
        const float cx = mbColCentre (i * 2 + 1);
        auto& k = addKnob (xoIds[i], "X-OVER " + juce::String (i + 1), RF (cx - 30, 510, 60, 60), "Crossover frequency.");
        k.slider.getProperties().set ("unipolar", true);
    }

    // STEREO
    stereoButtons = std::make_unique<ChoiceButtons> (*proc.apvts.getParameter (ids::stereoMode), juce::StringArray { "STEREO", "MID / SIDE" }, 1);
    addAndMakeVisible (*stereoButtons);
    placed.push_back ({ stereoButtons.get(), RF (590, 460, 140, 64) });
    addKnob (ids::sideDrive, "SIDE DRIVE", { 620, 530, 80, 80 }, "Mid/Side mode: drives the side signal into the clipper.");

    // OUTPUT
    addKnob (ids::ceiling, "CEILING", { 778, 440, 72, 72 }, "Final output ceiling (safety clip).");
    addKnob (ids::output, "OUTPUT", { 876, 440, 72, 72 }, "Output gain after clipping.");
    addKnob (ids::mix, "MIX", { 974, 440, 72, 72 }, "Dry / wet blend.");
    addToggle (delta, ids::delta, "DELTA", { 780, 560, 80, 22 }, "Listen only to what the clipper removes.");
    addCombo (osRealtime, ids::osRealtime, { 872, 554, 84, 26 }, "Oversampling used for realtime playback.");
    addCombo (osRender, ids::osRender, { 962, 554, 86, 26 }, "Oversampling used when exporting / bouncing.");
    addCombo (osFilter, ids::osFilter, { 872, 600, 176, 26 }, "Linear Phase = cleanest, Low Latency = for live tracking.");

    // HEADER
    addAndMakeVisible (prevPreset); placed.push_back ({ &prevPreset, RF (302, 26, 30, 32) });
    addAndMakeVisible (presetName); placed.push_back ({ &presetName, RF (334, 24, 256, 36) });
    addAndMakeVisible (nextPreset); placed.push_back ({ &nextPreset, RF (592, 26, 30, 32) });
    prevPreset.onClick = [this] { stepPreset (-1); };
    nextPreset.onClick = [this] { stepPreset (1); };
    presetName.onClick = [this] { showPresetMenu(); };
    presetName.setTooltip ("Presets, saving and window size");

    for (auto* b : { &slotA, &slotB, &copySlot })
        addAndMakeVisible (b);
    placed.push_back ({ &slotA, RF (638, 26, 34, 32) });
    placed.push_back ({ &slotB, RF (676, 26, 34, 32) });
    placed.push_back ({ &copySlot, RF (714, 26, 48, 32) });
    slotA.onClick = [this] { proc.switchToSlot (0); updateAbButtons(); };
    slotB.onClick = [this] { proc.switchToSlot (1); updateAbButtons(); };
    copySlot.onClick = [this] { proc.copyActiveToOther(); };
    slotA.setTooltip ("Settings A");
    slotB.setTooltip ("Settings B");
    copySlot.setTooltip ("Copy the current settings to the other slot");
    updateAbButtons();

    addAndMakeVisible (status);
    placed.push_back ({ &status, RF (774, 20, 196, 44) });
    addToggle (bypass, ids::bypass, "BYPASS", { 982, 31, 82, 22 }, "Bypass (latency compensated).");

    scale = proc.uiScale;
    lnf.uiScale = scale;
    setSize (juce::roundToInt (baseWidth * scale), juce::roundToInt (baseHeight * scale));
    refreshPresetName();

    vblank = std::make_unique<juce::VBlankAttachment> (this, [this] (double ts) {
        const double nowMs = ts * 1000.0;
        if (lastFrameMs <= 0.0) lastFrameMs = nowMs;
        const double dt = nowMs - lastFrameMs;
        if (dt < 15.0) return;      // cap at ~60 fps even on 120/144 Hz screens
        lastFrameMs = nowMs;
        onFrame (juce::jmin (dt, 100.0));
    });
}

AlphaXClipEditor::~AlphaXClipEditor()
{
    vblank.reset();
    setLookAndFeel (nullptr);
}

AlphaXClipEditor::Knob& AlphaXClipEditor::addKnob (const juce::String& id, const juce::String& label, RF area,
                                                   const juce::String& tip, bool big)
{
    auto* k = knobs.add (new Knob());
    k->label = label;
    k->area = area;
    k->bigScale = big;
    auto& s = k->slider;
    s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    s.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
    s.setRotaryParameters (rotaryStart, rotaryEnd, true);
    s.setPopupDisplayEnabled (true, true, this);
    s.setVelocityModeParameters (0.8, 1, 0.09, true, juce::ModifierKeys::ctrlAltCommandModifiers);
    s.setTooltip (tip);
    s.setPaintingIsUnclipped (true);
    addAndMakeVisible (s);
    k->attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.apvts, id, s);
    if (auto* p = proc.apvts.getParameter (id))
        s.setDoubleClickReturnValue (true, p->convertFrom0to1 (p->getDefaultValue()));
    placed.push_back ({ &s, area });
    return *k;
}

void AlphaXClipEditor::addToggle (juce::ToggleButton& b, const juce::String& id, const juce::String& text, RF area, const juce::String& tip)
{
    b.setButtonText (text);
    b.setTooltip (tip);
    addAndMakeVisible (b);
    buttonAttachments.add (new juce::AudioProcessorValueTreeState::ButtonAttachment (proc.apvts, id, b));
    placed.push_back ({ &b, area });
}

void AlphaXClipEditor::addCombo (juce::ComboBox& c, const juce::String& id, RF area, const juce::String& tip)
{
    if (auto* p = dynamic_cast<juce::AudioParameterChoice*> (proc.apvts.getParameter (id)))
    {
        auto names = p->choices;
        for (int i = 0; i < names.size(); ++i)
            c.addItem (names[i].toUpperCase(), i + 1);
    }
    c.setTooltip (tip);
    addAndMakeVisible (c);
    comboAttachments.add (new juce::AudioProcessorValueTreeState::ComboBoxAttachment (proc.apvts, id, c));
    placed.push_back ({ &c, area });
}

juce::Rectangle<int> AlphaXClipEditor::sc (RF r) const
{
    return (r * scale).toNearestInt();
}

void AlphaXClipEditor::resized()
{
    scale = (float) getWidth() / (float) baseWidth;
    lnf.uiScale = scale;
    grMeter.uiScale = loudness.uiScale = peaks.uiScale = status.uiScale = presetName.uiScale = scale;
    modeButtons->gap = 6.0f * scale;
    stereoButtons->gap = 8.0f * scale;
    for (auto& [comp, area] : placed)
        comp->setBounds (sc (area));
    background = {};
}

//==============================================================================
void AlphaXClipEditor::paint (juce::Graphics& g)
{
    const float phys = juce::jmax (1.0f, g.getInternalContext().getPhysicalPixelScaleFactor());
    if (! background.isValid() || std::abs (phys - backgroundPhys) > 0.01f || backgroundScale != scale)
        renderBackground (phys);
    g.drawImage (background, getLocalBounds().toFloat());
}

void AlphaXClipEditor::renderBackground (float phys)
{
    background = juce::Image (juce::Image::RGB, juce::jmax (1, juce::roundToInt ((float) getWidth() * phys)),
                              juce::jmax (1, juce::roundToInt ((float) getHeight() * phys)), true);
    juce::Graphics g (background);
    g.addTransform (juce::AffineTransform::scale (phys * scale));
    drawStaticLayer (g);
    backgroundPhys = phys;
    backgroundScale = scale;
}

// Everything that never moves is drawn once into the cached background image.
void AlphaXClipEditor::drawStaticLayer (juce::Graphics& g)
{
    const float W = (float) baseWidth, H = (float) baseHeight;

    // chassis
    g.setGradientFill (juce::ColourGradient (colours::frameLight, 0, 0, colours::outer, 0, H, false));
    g.fillAll();
    {
        juce::Random rng (1337);
        for (int i = 0; i < 900; ++i)
        {
            const float y = rng.nextFloat() * H;
            const float x = rng.nextFloat() * W;
            g.setColour (juce::Colours::white.withAlpha (0.010f + 0.018f * rng.nextFloat()));
            g.fillRect (x, y, 40.0f + 160.0f * rng.nextFloat(), 0.6f);
        }
    }
    g.setColour (juce::Colours::black);
    g.drawRect (RF (0, 0, W, H), 2.0f);

    // header plate
    RF header (10, 10, W - 20, 64);
    g.setColour (juce::Colours::black.withAlpha (0.45f));
    g.fillRoundedRectangle (header.translated (0, 2), 8.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff2c2830), 0, header.getY(), juce::Colour (0xff141216), 0, header.getBottom(), false));
    g.fillRoundedRectangle (header, 8.0f);
    g.setColour (juce::Colours::white.withAlpha (0.06f));
    g.drawHorizontalLine ((int) header.getY() + 1, header.getX() + 8, header.getRight() - 8);

    // logo
    g.setFont (Fonts::display (46.0f));
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.drawText ("ALPHA", RF (26, 16, 140, 52), juce::Justification::centredLeft);
    g.setColour (colours::text);
    g.drawText ("ALPHA", RF (24, 14, 140, 52), juce::Justification::centredLeft);
    const float alphaW = juce::GlyphArrangement::getStringWidth (Fonts::display (46.0f), "ALPHA");
    g.setColour (colours::accent);
    g.drawText ("XCLIP", RF (24 + alphaW + 8, 14, 150, 52), juce::Justification::centredLeft);
    g.setFont (Fonts::label (9.5f));
    g.setColour (colours::textDim);
    g.drawText ("CLIPPER  /  SATURATOR", RF (26, 58, 260, 12), juce::Justification::centredLeft);

    for (auto x : { 18.0f, W - 18.0f })
        for (auto y : { 18.0f, 66.0f })
            drawScrew (g, { x, y }, 4.0f, x * 0.03f + y);

    // panels
    for (const auto& p : panels)
    {
        auto r = p.r;
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillRoundedRectangle (r.translated (0, 3), 9.0f);
        g.setGradientFill (juce::ColourGradient (colours::panelTop, 0, r.getY(), colours::panelBot, 0, r.getBottom(), false));
        g.fillRoundedRectangle (r, 9.0f);
        g.setColour (colours::panelEdge);
        g.drawRoundedRectangle (r.reduced (0.5f), 9.0f, 1.2f);
        g.setColour (juce::Colours::white.withAlpha (0.05f));
        g.drawHorizontalLine ((int) r.getY() + 2, r.getX() + 10, r.getRight() - 10);

        auto title = r.withHeight (titleH).reduced (6, 4);
        g.setColour (colours::titleBar);
        g.fillRoundedRectangle (title, 4.0f);
        g.setColour (colours::accentHot);
        g.setFont (Fonts::display (15.0f));
        auto t = juce::String (p.title);
        juce::String spaced;
        for (auto ch : t) { spaced += juce::String::charToString (ch); spaced += juce::String::charToString (0x200A); }
        g.drawText (spaced.trim(), title, juce::Justification::centred);

        for (auto x : { r.getX() + 9.0f, r.getRight() - 9.0f })
            drawScrew (g, { x, r.getBottom() - 9.0f }, 3.5f, x * 0.1f);
    }

    // knob scales and labels
    for (auto* k : knobs)
    {
        const auto c = k->area.getCentre();
        const float rad = k->area.getWidth() * 0.5f;

        const int ticks = k->bigScale ? 21 : 11;
        for (int i = 0; i < ticks; ++i)
        {
            const float a = rotaryStart + (rotaryEnd - rotaryStart) * (float) i / (float) (ticks - 1);
            const bool major = k->bigScale ? (i % 4 == 0) : (i % 5 == 0);
            const float r0 = rad + (k->bigScale ? 6.0f : 4.0f), r1 = r0 + (major ? 7.0f : 4.0f);
            g.setColour (major ? colours::text.withAlpha (0.8f) : colours::textDim.withAlpha (0.6f));
            g.drawLine (c.x + r0 * std::sin (a), c.y - r0 * std::cos (a), c.x + r1 * std::sin (a), c.y - r1 * std::cos (a), major ? 1.6f : 1.0f);
        }

        if (k->bigScale)
        {
            // numeric scale for the input knob
            g.setFont (Fonts::lcd (11.0f));
            g.setColour (colours::text.withAlpha (0.85f));
            const auto range = k->slider.getRange();
            for (int i = 0; i <= 5; ++i)
            {
                const float frac = (float) i / 5.0f;
                const float a = rotaryStart + (rotaryEnd - rotaryStart) * frac;
                const double v = range.getStart() + frac * range.getLength();
                const auto pt = juce::Point<float> (c.x + (rad + 24.0f) * std::sin (a), c.y - (rad + 24.0f) * std::cos (a));
                const int iv = (int) std::lround (v);
                g.drawText ((iv > 0 ? "+" : "") + juce::String (iv), RF (30, 12).withCentre (pt), juce::Justification::centred);
            }
        }

        g.setFont (Fonts::label (k->bigScale ? 14.0f : 11.5f));
        g.setColour (colours::text.withAlpha (0.9f));
        const float labelY = k->area.getBottom() + (k->bigScale ? 18.0f : 8.0f);
        g.drawText (k->label, RF (c.x - 60, labelY, 120, 14), juce::Justification::centred);
    }

    // scope bezel
    {
        auto b = scopeArea.expanded (7.0f);
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.fillRoundedRectangle (b.translated (0, 2), 7.0f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff3a3540), 0, b.getY(), juce::Colour (0xff121014), 0, b.getBottom(), false));
        g.fillRoundedRectangle (b, 7.0f);
        g.setColour (juce::Colours::black);
        g.fillRect (scopeArea.expanded (1.0f));
    }

    // multiband labels
    g.setFont (Fonts::label (11.5f));
    for (int b = 0; b < numBands; ++b)
    {
        g.setColour (colours::accentHot);
        g.drawText (bandNames[b], RF (mbColCentre (b * 2) - 50, 450, 100, 16), juce::Justification::centred);
    }
    g.setColour (colours::textDim);
    g.setFont (Fonts::label (10.0f));
    g.drawText ("PHASE-COHERENT 4-BAND SPLIT", RF (28, 614, 300, 14), juce::Justification::centredLeft);

    // multiband band diagram (static decoration)
    {
        RF d (300, 606, 250, 26);
        g.setColour (colours::lcdBg.withAlpha (0.8f));
        g.fillRoundedRectangle (d, 4.0f);
        for (int i = 0; i < 4; ++i)
        {
            auto seg = d.reduced (4).withWidth ((d.getWidth() - 8) / 4.0f).translated ((d.getWidth() - 8) / 4.0f * (float) i, 0);
            g.setColour (colours::accent.withAlpha (0.25f + 0.18f * (float) i));
            juce::Path hump;
            hump.startNewSubPath (seg.getX(), seg.getBottom());
            hump.quadraticTo (seg.getX() + 2, seg.getY() + 2, seg.getCentreX(), seg.getY() + 2);
            hump.quadraticTo (seg.getRight() - 2, seg.getY() + 2, seg.getRight(), seg.getBottom());
            hump.closeSubPath();
            g.fillPath (hump);
        }
    }

    // output combo labels
    g.setColour (colours::textDim);
    g.setFont (Fonts::label (10.5f));
    g.drawText ("REALTIME OS", RF (872, 538, 84, 14), juce::Justification::centred);
    g.drawText ("RENDER OS", RF (962, 538, 86, 14), juce::Justification::centred);
    g.drawText ("FILTER", RF (872, 584, 176, 14), juce::Justification::centred);
    g.drawText ("MODE", RF (590, 442, 140, 14), juce::Justification::centred);

    g.setFont (Fonts::lcd (10.0f));
    g.setColour (colours::textDim.withAlpha (0.7f));
    g.drawText ("ALPHA  v" + juce::String (JucePlugin_VersionString), RF (W - 180, H - 14, 166, 12), juce::Justification::centredRight);
}

//==============================================================================
void AlphaXClipEditor::onFrame (double dtMs)
{
    const float dt = (float) dtMs * 0.001f;

    proc.meters.scope.popAll ([this] (const ScopeFrame& f) { scope.pushFrame (f); });
    scope.setThresholdDb (proc.apvts.getRawParameterValue (ids::threshold)->load());
    scope.flush();

    grMeter.update (proc.meters.gainReductionDb.exchange (0.0f), dt);

    const float in[2] = { proc.meters.inPeak[0].exchange (0.0f), proc.meters.inPeak[1].exchange (0.0f) };
    const float out[2] = { proc.meters.outPeak[0].exchange (0.0f), proc.meters.outPeak[1].exchange (0.0f) };
    peaks.update (in, out, dt);

    const auto& l = proc.getLoudness();
    loudness.update (l.getMomentary(), l.getShortTerm(), l.getIntegrated());

    statusTimerMs += dtMs;
    if (statusTimerMs >= 250.0)
    {
        statusTimerMs = 0.0;
        const int lat = proc.meters.latencySamples.load();
        const double sr = proc.getSampleRate() > 0 ? proc.getSampleRate() : 48000.0;
        const auto ms = juce::String ((double) lat * 1000.0 / sr, 1);
        status.setLines ("OS " + juce::String (proc.meters.activeOversampling.load()) + "x"
                             + (proc.meters.renderingOffline.load() ? "  RENDER" : "  LIVE"),
                         "LATENCY " + ms + " ms");
        if (proc.currentPresetName != shownPreset) refreshPresetName();
        updateAbButtons();
    }
}

//==============================================================================
void AlphaXClipEditor::setUiScale (float s)
{
    proc.uiScale = s;
    setSize (juce::roundToInt (baseWidth * s), juce::roundToInt (baseHeight * s));
}

void AlphaXClipEditor::refreshPresetName()
{
    shownPreset = proc.currentPresetName;
    presetName.setButtonText (shownPreset);
    presetName.repaint();
}

void AlphaXClipEditor::updateAbButtons()
{
    slotA.setToggleState (proc.getActiveSlot() == 0, juce::dontSendNotification);
    slotB.setToggleState (proc.getActiveSlot() == 1, juce::dontSendNotification);
}

namespace
{
juce::Array<juce::File> userPresets()
{
    auto files = AlphaXClipProcessor::getUserPresetFolder().findChildFiles (juce::File::findFiles, false, "*.xclip");
    files.sort();
    return files;
}
}

void AlphaXClipEditor::stepPreset (int step)
{
    const auto users = userPresets();
    const int nf = Presets::numFactoryPresets();
    const int total = nf + users.size();
    int current = -1;
    for (int i = 0; i < nf; ++i)
        if (Presets::factoryPresetName (i) == proc.currentPresetName) current = i;
    for (int i = 0; i < users.size(); ++i)
        if (users[i].getFileNameWithoutExtension() == proc.currentPresetName) current = nf + i;

    const int next = ((current < 0 ? 0 : current + step) % total + total) % total;
    if (next < nf) proc.loadFactoryPreset (next);
    else proc.loadUserPreset (users[next - nf]);
    refreshPresetName();
}

void AlphaXClipEditor::showPresetMenu()
{
    juce::PopupMenu m, factory, user, sizes;
    for (int i = 0; i < Presets::numFactoryPresets(); ++i)
        factory.addItem (100 + i, Presets::factoryPresetName (i), true, Presets::factoryPresetName (i) == proc.currentPresetName);
    const auto users = userPresets();
    for (int i = 0; i < users.size(); ++i)
        user.addItem (1000 + i, users[i].getFileNameWithoutExtension(), true, users[i].getFileNameWithoutExtension() == proc.currentPresetName);
    if (users.isEmpty()) user.addItem (-1, "(no user presets yet)", false);

    const float scales[] = { 0.75f, 0.9f, 1.0f, 1.25f, 1.5f, 1.75f, 2.0f };
    for (int i = 0; i < 7; ++i)
        sizes.addItem (50 + i, juce::String (juce::roundToInt (scales[i] * 100)) + " %", true, std::abs (scale - scales[i]) < 0.01f);

    m.addSectionHeader ("PRESETS");
    m.addSubMenu ("Factory", factory);
    m.addSubMenu ("User", user);
    m.addSeparator();
    m.addItem (1, "Save preset...");
    m.addItem (2, "Open presets folder");
    m.addSeparator();
    m.addSubMenu ("Window size", sizes);

    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetName),
        [this, users, scales] (int r) {
            if (r >= 100 && r < 1000) { proc.loadFactoryPreset (r - 100); refreshPresetName(); }
            else if (r >= 1000) { proc.loadUserPreset (users[r - 1000]); refreshPresetName(); }
            else if (r >= 50 && r < 57) setUiScale (scales[r - 50]);
            else if (r == 1) savePresetDialog();
            else if (r == 2)
            {
                auto f = AlphaXClipProcessor::getUserPresetFolder();
                f.createDirectory();
                f.startAsProcess();
            }
        });
}

void AlphaXClipEditor::savePresetDialog()
{
    auto* w = new juce::AlertWindow ("Save preset", "Preset name:", juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", proc.currentPresetName);
    w->addButton ("Save", 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<AlphaXClipEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w] (int result) {
        if (safe != nullptr && result == 1)
        {
            const auto name = w->getTextEditorContents ("name").trim();
            if (name.isNotEmpty() && safe->proc.saveUserPreset (name))
                safe->refreshPresetName();
        }
    }), true);
}
