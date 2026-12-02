#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include <map>

namespace xclip
{
namespace colours
{
    inline const juce::Colour outer      { 0xff0b090d };
    inline const juce::Colour frame      { 0xff17141a };
    inline const juce::Colour frameLight { 0xff26222a };
    inline const juce::Colour panelTop   { 0xff3d1031 };
    inline const juce::Colour panelBot   { 0xff280a21 };
    inline const juce::Colour panelEdge  { 0xff6a1d55 };
    inline const juce::Colour titleBar   { 0xff160612 };
    inline const juce::Colour accent     { 0xffff2ea6 };
    inline const juce::Colour accentHot  { 0xffff7ccc };
    inline const juce::Colour accentDim  { 0xff7a2262 };
    inline const juce::Colour lcdBg      { 0xff09040a };
    inline const juce::Colour lcdGhost   { 0xff2a0d22 };
    inline const juce::Colour text       { 0xfff1e6ee };
    inline const juce::Colour textDim    { 0xffb79aaf };
}

class Fonts
{
public:
    static juce::Font display (float h);   // condensed heavy titles
    static juce::Font label (float h);     // panel labels
    static juce::Font lcd (float h);       // monospace LED text
};

class AlphaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    AlphaLookAndFeel();

    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override;

    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;

    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getPopupMenuFont() override;
    void drawPopupMenuBackground (juce::Graphics&, int w, int h) override;

    juce::Font getLabelFont (juce::Label&) override;
    void drawTooltip (juce::Graphics&, const juce::String&, int w, int h) override;
    juce::Rectangle<int> getTooltipBounds (const juce::String&, juce::Point<int>, juce::Rectangle<int>) override;

    juce::Slider::SliderLayout getSliderLayout (juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;

    float uiScale = 1.0f;

private:
    const juce::Image& knobBody (int pixelDiameter);
    std::map<int, juce::Image> knobCache;
};

// Draws a recessed LCD/LED window
void drawLcdWindow (juce::Graphics&, juce::Rectangle<float> r, float scale);
// Screw head decoration
void drawScrew (juce::Graphics&, juce::Point<float> c, float radius, float angle);
} // namespace xclip
