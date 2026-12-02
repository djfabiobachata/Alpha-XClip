#include "AlphaLookAndFeel.h"
#include "BinaryData.h"

namespace xclip
{
namespace
{
juce::Typeface::Ptr loadTypeface (const void* data, size_t size)
{
    return juce::Typeface::createSystemTypefaceFor (data, size);
}

juce::Typeface::Ptr displayFace()
{
    static auto t = loadTypeface (BinaryData::AntonRegular_ttf, BinaryData::AntonRegular_ttfSize);
    return t;
}
juce::Typeface::Ptr labelFace()
{
    static auto t = loadTypeface (BinaryData::FiraSansSemiBold_ttf, BinaryData::FiraSansSemiBold_ttfSize);
    return t;
}
juce::Typeface::Ptr lcdFace()
{
    static auto t = loadTypeface (BinaryData::AnonymousProBold_ttf, BinaryData::AnonymousProBold_ttfSize);
    return t;
}
} // namespace

juce::Font Fonts::display (float h) { return juce::Font (juce::FontOptions (displayFace()).withHeight (h)); }
juce::Font Fonts::label (float h)   { return juce::Font (juce::FontOptions (labelFace()).withHeight (h)); }
juce::Font Fonts::lcd (float h)     { return juce::Font (juce::FontOptions (lcdFace()).withHeight (h)); }

//==============================================================================
void drawLcdWindow (juce::Graphics& g, juce::Rectangle<float> r, float scale)
{
    const float corner = 4.0f * scale;
    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.expanded (2.0f * scale), corner + 2.0f * scale);
    g.setColour (colours::lcdBg);
    g.fillRoundedRectangle (r, corner);
    g.setGradientFill (juce::ColourGradient (juce::Colours::white.withAlpha (0.05f), r.getX(), r.getY(),
                                             juce::Colours::transparentWhite, r.getX(), r.getCentreY(), false));
    g.fillRoundedRectangle (r, corner);
    g.setColour (colours::accentDim.withAlpha (0.55f));
    g.drawRoundedRectangle (r, corner, 1.0f * scale);
}

void drawScrew (juce::Graphics& g, juce::Point<float> c, float radius, float angle)
{
    juce::Rectangle<float> r (c.x - radius, c.y - radius, radius * 2.0f, radius * 2.0f);
    g.setGradientFill (juce::ColourGradient (juce::Colour (0xff8a8590), r.getX(), r.getY(),
                                             juce::Colour (0xff2b282f), r.getRight(), r.getBottom(), false));
    g.fillEllipse (r);
    g.setColour (juce::Colours::black.withAlpha (0.7f));
    g.drawEllipse (r, radius * 0.18f);
    juce::Path slot;
    slot.addRectangle (-radius * 0.75f, -radius * 0.13f, radius * 1.5f, radius * 0.26f);
    g.setColour (juce::Colour (0xff17151a));
    g.fillPath (slot, juce::AffineTransform::rotation (angle).translated (c));
}

//==============================================================================
AlphaLookAndFeel::AlphaLookAndFeel()
{
    using namespace colours;
    setColour (juce::PopupMenu::backgroundColourId, lcdBg);
    setColour (juce::PopupMenu::textColourId, text);
    setColour (juce::PopupMenu::highlightedBackgroundColourId, accentDim);
    setColour (juce::PopupMenu::highlightedTextColourId, juce::Colours::white);
    setColour (juce::PopupMenu::headerTextColourId, accentHot);
    setColour (juce::ComboBox::textColourId, accent);
    setColour (juce::Label::textColourId, text);
    setColour (juce::TooltipWindow::textColourId, text);
    setColour (juce::BubbleComponent::backgroundColourId, lcdBg);
    setColour (juce::BubbleComponent::outlineColourId, accentDim);
    setColour (juce::TextEditor::backgroundColourId, lcdBg);
    setColour (juce::TextEditor::textColourId, accent);
    setColour (juce::TextEditor::outlineColourId, accentDim);
    setColour (juce::TextEditor::focusedOutlineColourId, accent);
    setColour (juce::AlertWindow::backgroundColourId, frame);
    setColour (juce::AlertWindow::textColourId, text);
    setColour (juce::AlertWindow::outlineColourId, accentDim);
    setColour (juce::TextButton::buttonColourId, frameLight);
    setColour (juce::TextButton::textColourOffId, text);
    setColour (juce::TextButton::textColourOnId, juce::Colours::white);
    setColour (juce::Slider::textBoxTextColourId, accent);
}

const juce::Image& AlphaLookAndFeel::knobBody (int px)
{
    px = juce::jmax (8, px);
    auto it = knobCache.find (px);
    if (it != knobCache.end())
        return it->second;

    juce::Image img (juce::Image::ARGB, px, px, true);
    {
        juce::Graphics g (img);
        const float d = (float) px;
        const float c = d * 0.5f;
        auto full = juce::Rectangle<float> (0, 0, d, d);

        // drop shadow
        g.setColour (juce::Colours::black.withAlpha (0.55f));
        g.fillEllipse (full.reduced (d * 0.02f).translated (0, d * 0.025f));

        // outer knurled skirt
        auto skirt = full.reduced (d * 0.04f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff4a4550), c, skirt.getY(),
                                                 juce::Colour (0xff141216), c, skirt.getBottom(), false));
        g.fillEllipse (skirt);
        g.setColour (juce::Colours::black.withAlpha (0.35f));
        const int ridges = 36;
        for (int i = 0; i < ridges; ++i)
        {
            const float a = juce::MathConstants<float>::twoPi * (float) i / (float) ridges;
            const float r1 = skirt.getWidth() * 0.5f, r0 = r1 * 0.86f;
            g.drawLine (c + r0 * std::sin (a), c - r0 * std::cos (a), c + r1 * std::sin (a), c - r1 * std::cos (a), juce::jmax (1.0f, d * 0.012f));
        }

        // cap
        auto cap = full.reduced (d * 0.17f);
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff5d5764), cap.getX(), cap.getY(),
                                                 juce::Colour (0xff1b181e), cap.getRight(), cap.getBottom(), false));
        g.fillEllipse (cap);
        juce::ColourGradient sheen (juce::Colours::white.withAlpha (0.18f), cap.getCentreX(), cap.getY(),
                                    juce::Colours::transparentWhite, cap.getCentreX(), cap.getCentreY(), false);
        g.setGradientFill (sheen);
        g.fillEllipse (cap.reduced (d * 0.02f));
        g.setColour (juce::Colours::black.withAlpha (0.6f));
        g.drawEllipse (cap, juce::jmax (1.0f, d * 0.012f));
    }
    return knobCache.emplace (px, std::move (img)).first->second;
}

void AlphaLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                                         float startAngle, float endAngle, juce::Slider& s)
{
    const float d = (float) juce::jmin (w, h);
    auto r = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).withSizeKeepingCentre (d, d);
    const float phys = g.getInternalContext().getPhysicalPixelScaleFactor();

    // value arc (fuchsia) outside the knob
    const float arcR = d * 0.5f - d * 0.015f;
    const float angle = startAngle + pos * (endAngle - startAngle);
    const bool bipolar = s.getMinimum() < 0.0 && s.getMaximum() > 0.0 && ! s.getProperties().contains ("unipolar");
    const float zeroAngle = bipolar ? startAngle + (float) s.valueToProportionOfLength (0.0) * (endAngle - startAngle) : startAngle;

    juce::Path track;
    track.addCentredArc (r.getCentreX(), r.getCentreY(), arcR, arcR, 0.0f, startAngle, endAngle, true);
    g.setColour (colours::lcdBg.withAlpha (0.9f));
    g.strokePath (track, juce::PathStrokeType (d * 0.035f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    juce::Path value;
    value.addCentredArc (r.getCentreX(), r.getCentreY(), arcR, arcR, 0.0f,
                         juce::jmin (zeroAngle, angle), juce::jmax (zeroAngle, angle), true);
    g.setColour (s.isEnabled() ? colours::accent : colours::accentDim);
    g.strokePath (value, juce::PathStrokeType (d * 0.035f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));

    // cached body
    auto body = r.reduced (d * 0.06f);
    g.drawImage (knobBody (juce::roundToInt (body.getWidth() * phys)), body);

    // pointer
    const float c = body.getWidth() * 0.5f;
    juce::Path p;
    p.addRoundedRectangle (-d * 0.022f, -c * 0.80f, d * 0.044f, c * 0.48f, d * 0.02f);
    g.setColour (juce::Colour (0xfff4eef3));
    g.fillPath (p, juce::AffineTransform::rotation (angle).translated (body.getCentre()));
}

//==============================================================================
void AlphaLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (1.0f);
    const float corner = juce::jmin (r.getHeight() * 0.25f, 5.0f * uiScale);
    const bool on = b.getToggleState();

    g.setColour (juce::Colours::black.withAlpha (0.6f));
    g.fillRoundedRectangle (r.translated (0, 1.5f * uiScale), corner);

    juce::Colour top = on ? juce::Colour (0xff4a1640) : juce::Colour (0xff36313b);
    juce::Colour bot = on ? juce::Colour (0xff250a20) : juce::Colour (0xff1c191f);
    if (over) { top = top.brighter (0.12f); bot = bot.brighter (0.08f); }
    if (down) std::swap (top, bot);
    g.setGradientFill (juce::ColourGradient (top, 0, r.getY(), bot, 0, r.getBottom(), false));
    g.fillRoundedRectangle (r, corner);
    g.setColour (on ? colours::accent.withAlpha (0.9f) : juce::Colours::black.withAlpha (0.8f));
    g.drawRoundedRectangle (r, corner, (on ? 1.4f : 1.0f) * uiScale);
}

void AlphaLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool, bool)
{
    const bool on = b.getToggleState();
    g.setFont (Fonts::label (juce::jmin ((float) b.getHeight() * 0.48f, 13.0f * uiScale)));
    g.setColour (on ? colours::accentHot : (b.isEnabled() ? colours::textDim : colours::textDim.withAlpha (0.4f)));
    g.drawFittedText (b.getButtonText(), b.getLocalBounds().reduced (2), juce::Justification::centred, 1);
}

// Hardware style toggle with an LED
void AlphaLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    auto r = b.getLocalBounds().toFloat();
    const bool on = b.getToggleState();
    const float led = juce::jmin (r.getHeight() * 0.45f, 11.0f * uiScale);
    auto ledR = juce::Rectangle<float> (r.getX() + 2.0f * uiScale, r.getCentreY() - led * 0.5f, led, led);

    if (on)
    {
        g.setColour (colours::accent.withAlpha (0.35f));
        g.fillEllipse (ledR.expanded (led * 0.45f));
    }
    g.setColour (on ? colours::accent : juce::Colour (0xff3a1030));
    g.fillEllipse (ledR);
    g.setColour (juce::Colours::white.withAlpha (on ? 0.6f : 0.15f));
    g.fillEllipse (ledR.reduced (led * 0.3f).translated (-led * 0.1f, -led * 0.12f));
    g.setColour (juce::Colours::black.withAlpha (0.8f));
    g.drawEllipse (ledR, 1.0f);

    g.setFont (Fonts::label (juce::jmin (r.getHeight() * 0.6f, 12.5f * uiScale)));
    g.setColour (on ? colours::text : (over ? colours::text.withAlpha (0.8f) : colours::textDim));
    g.drawFittedText (b.getButtonText(), r.withTrimmedLeft (led + 7.0f * uiScale).toNearestInt(),
                      juce::Justification::centredLeft, 1);
}

//==============================================================================
void AlphaLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    auto r = juce::Rectangle<float> (0, 0, (float) w, (float) h).reduced (1.0f);
    drawLcdWindow (g, r, uiScale);
    // arrow
    const float a = juce::jmin (6.0f * uiScale, h * 0.22f);
    juce::Path tri;
    tri.addTriangle ((float) w - 12.0f * uiScale - a, h * 0.5f - a * 0.5f,
                     (float) w - 12.0f * uiScale + a, h * 0.5f - a * 0.5f,
                     (float) w - 12.0f * uiScale, h * 0.5f + a * 0.6f);
    g.setColour (box.isEnabled() ? colours::accent : colours::accentDim);
    g.fillPath (tri);
}

void AlphaLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& label)
{
    label.setBounds (juce::roundToInt (6 * uiScale), 1, box.getWidth() - juce::roundToInt (26 * uiScale), box.getHeight() - 2);
    label.setFont (getComboBoxFont (box));
    label.setJustificationType (juce::Justification::centredLeft);
}

juce::Font AlphaLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return Fonts::lcd (juce::jmin ((float) box.getHeight() * 0.62f, 15.0f * uiScale));
}

juce::Font AlphaLookAndFeel::getPopupMenuFont() { return Fonts::label (15.0f * uiScale); }

void AlphaLookAndFeel::drawPopupMenuBackground (juce::Graphics& g, int w, int h)
{
    g.fillAll (colours::lcdBg);
    g.setColour (colours::accentDim);
    g.drawRect (0, 0, w, h, 1);
}

juce::Font AlphaLookAndFeel::getLabelFont (juce::Label& l)
{
    return Fonts::label (juce::jmin ((float) l.getHeight() * 0.7f, 14.0f * uiScale));
}

void AlphaLookAndFeel::drawTooltip (juce::Graphics& g, const juce::String& t, int w, int h)
{
    g.fillAll (colours::lcdBg);
    g.setColour (colours::accentDim);
    g.drawRect (0, 0, w, h, 1);
    g.setColour (colours::text);
    g.setFont (Fonts::label (13.0f * uiScale));
    g.drawFittedText (t, juce::Rectangle<int> (w, h).reduced (6, 3), juce::Justification::centredLeft, 3);
}

juce::Rectangle<int> AlphaLookAndFeel::getTooltipBounds (const juce::String& t, juce::Point<int> pos, juce::Rectangle<int> parent)
{
    juce::GlyphArrangement ga;
    ga.addLineOfText (Fonts::label (13.0f * uiScale), t, 0, 0);
    const int w = juce::jmin (420, (int) ga.getBoundingBox (0, -1, true).getWidth() + 16);
    const int h = juce::roundToInt (24 * uiScale);
    return juce::Rectangle<int> (pos.x > parent.getCentreX() ? pos.x - (w + 12) : pos.x + 18,
                                 pos.y > parent.getCentreY() ? pos.y - (h + 6) : pos.y + 6, w, h)
        .constrainedWithin (parent);
}

juce::Slider::SliderLayout AlphaLookAndFeel::getSliderLayout (juce::Slider& s)
{
    juce::Slider::SliderLayout l;
    l.sliderBounds = s.getLocalBounds();
    return l;
}

juce::Label* AlphaLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (juce::Label::textColourId, colours::accent);
    l->setColour (juce::Label::backgroundColourId, colours::lcdBg);
    l->setColour (juce::Label::outlineColourId, colours::accentDim);
    return l;
}
} // namespace xclip
