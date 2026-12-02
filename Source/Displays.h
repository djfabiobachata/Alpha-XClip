#pragma once

#include <juce_gui_basics/juce_gui_basics.h>
#include "PluginProcessor.h"
#include "AlphaLookAndFeel.h"

namespace xclip
{
// All displays are opaque and repaint only themselves, only when their data
// changed. They are driven by one editor-wide display-synced tick.

//------------------------------------------------------------------------------
// Scrolling clip waveform. New columns are written straight into a ring-buffer
// image (no full redraw, no shifting); paint() is just two image blits.
class ScopeDisplay : public juce::Component
{
public:
    ScopeDisplay();
    void pushFrame (const ScopeFrame& f);
    void setThresholdDb (float db);
    void flush();                       // repaint if something changed
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void rebuild();
    int levelToPixels (float linear) const noexcept;

    juce::Image ring;
    int writeX = 0, colsPerFrame = 1, imgW = 0, imgH = 0;
    float physScale = 1.0f;
    std::vector<juce::PixelARGB> bgColumn, outByDy;
    juce::PixelARGB outPx, clipPx, outEdgePx;
    float thresholdDb = 0.0f;
    bool dirty = false;
    static constexpr float minDb = -48.0f, maxDb = 6.0f;
};

//------------------------------------------------------------------------------
// Analog-style gain reduction meter with needle ballistics
class GainReductionMeter : public juce::Component
{
public:
    void update (float grDb, float dtSeconds);
    void paint (juce::Graphics&) override;
    void resized() override { face = {}; }
    float uiScale = 1.0f;

private:
    float angleFor (float db) const noexcept;
    void renderFace (float phys);
    juce::Image face;
    float facePhys = 0.0f;
    float value = 0.0f, shownAngle = -1000.0f, peakHold = 0.0f, peakTimer = 0.0f;
};

//------------------------------------------------------------------------------
class LoudnessReadout : public juce::Component
{
public:
    void update (float m, float s, float i);
    void paint (juce::Graphics&) override;
    float uiScale = 1.0f;

private:
    int vals[3] { -9999, -9999, -9999 };
};

//------------------------------------------------------------------------------
class PeakMeters : public juce::Component
{
public:
    void update (const float in[2], const float out[2], float dtSeconds);
    void paint (juce::Graphics&) override;
    void resized() override { stripsPhys = 0.0f; }
    float uiScale = 1.0f;

private:
    void renderStrips (int w, int h, float phys);
    float level[4] {}, hold[4] {}, holdTimer[4] {};
    int shownPx[4] { -1, -1, -1, -1 }, shownHold[4] { -1, -1, -1, -1 };
    juce::Image litStrip, unlitStrip;
    float stripsPhys = 0.0f;
    static constexpr float minDb = -48.0f;
};

//------------------------------------------------------------------------------
class StatusLcd : public juce::Component
{
public:
    void setLines (const juce::String& a, const juce::String& b);
    void paint (juce::Graphics&) override;
    float uiScale = 1.0f;

private:
    juce::String line1, line2;
};
} // namespace xclip
