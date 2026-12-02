#pragma once

#include <juce_gui_extra/juce_gui_extra.h>
#include "PluginProcessor.h"
#include "AlphaLookAndFeel.h"
#include "Displays.h"

namespace xclip
{
// Row of radio buttons bound to a choice parameter
class ChoiceButtons : public juce::Component
{
public:
    ChoiceButtons (juce::RangedAudioParameter& p, const juce::StringArray& labels, int columns);
    void resized() override;
    float gap = 6.0f;

private:
    void update (float index);
    juce::OwnedArray<juce::TextButton> buttons;
    juce::ParameterAttachment attachment;
    int cols;
};

// LCD-looking clickable text (preset name)
class LcdButton : public juce::Button
{
public:
    LcdButton() : juce::Button ({}) {}
    void paintButton (juce::Graphics&, bool over, bool down) override;
    float uiScale = 1.0f;
};
} // namespace xclip

class AlphaXClipEditor : public juce::AudioProcessorEditor
{
public:
    explicit AlphaXClipEditor (AlphaXClipProcessor&);
    ~AlphaXClipEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    static constexpr int baseWidth = 1080;
    static constexpr int baseHeight = 660;

    // exposed for the offline test tool
    void tickForTesting (double dtMs) { onFrame (dtMs); }

private:
    struct Knob
    {
        juce::Slider slider;
        std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
        juce::Rectangle<float> area;   // logical coordinates
        juce::String label;
        bool bigScale = false;
    };

    Knob& addKnob (const juce::String& paramId, const juce::String& label, juce::Rectangle<float> area,
                   const juce::String& tooltip, bool big = false);
    void addToggle (juce::ToggleButton& b, const juce::String& paramId, const juce::String& text,
                    juce::Rectangle<float> area, const juce::String& tooltip);
    void addCombo (juce::ComboBox& c, const juce::String& paramId, juce::Rectangle<float> area, const juce::String& tooltip);

    void renderBackground (float physScale);
    void drawStaticLayer (juce::Graphics&);
    void onFrame (double dtMs);
    void setUiScale (float s);
    void showPresetMenu();
    void stepPreset (int delta);
    void refreshPresetName();
    void savePresetDialog();
    void updateAbButtons();

    juce::Rectangle<int> sc (juce::Rectangle<float> r) const;

    AlphaXClipProcessor& proc;
    xclip::AlphaLookAndFeel lnf;
    float scale = 1.0f;

    juce::OwnedArray<Knob> knobs;
    std::vector<std::pair<juce::Component*, juce::Rectangle<float>>> placed;

    juce::ToggleButton autoGain, delta, mbOn, mbFinal, bypass;
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ButtonAttachment> buttonAttachments;
    juce::ComboBox osRealtime, osRender, osFilter, bandMode[xclip::numBands];
    juce::OwnedArray<juce::AudioProcessorValueTreeState::ComboBoxAttachment> comboAttachments;

    std::unique_ptr<xclip::ChoiceButtons> modeButtons, stereoButtons;

    xclip::LcdButton presetName;
    juce::TextButton prevPreset { "<" }, nextPreset { ">" };
    juce::TextButton slotA { "A" }, slotB { "B" }, copySlot { "COPY" }, resetLufs { "RESET" };

    xclip::ScopeDisplay scope;
    xclip::GainReductionMeter grMeter;
    xclip::LoudnessReadout loudness;
    xclip::PeakMeters peaks;
    xclip::StatusLcd status;

    juce::TooltipWindow tooltips { this, 600 };

    juce::Image background;
    float backgroundPhys = 0.0f;
    float backgroundScale = 0.0f;

    double lastFrameMs = 0.0, statusTimerMs = 0.0;
    juce::String shownPreset;
    std::unique_ptr<juce::VBlankAttachment> vblank;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlphaXClipEditor)
};
