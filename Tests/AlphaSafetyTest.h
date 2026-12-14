// AlphaSafetyTest.h - shared test for Alpha Audio plug-ins.
//
// Reproduces "the plug-in stops working after a few minutes and must be re-inserted":
// one block full of NaN / Inf / huge values is sent in the middle of normal audio.
// A healthy plug-in keeps its output finite and makes sound again right after it.
#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <cmath>
#include <functional>
#include <limits>

namespace alpha_safety_test
{
struct Result
{
    bool finite = true;      // no NaN / Inf ever reached the output
    float peakBefore = 0.0f; // output peak before the bad block
    float peakAfter = 0.0f;  // output peak from 0.5 s after the bad block to the end

    /** Output stayed finite and the plug-in still makes sound after the bad block. */
    bool recovered (float minRatio = 0.1f) const noexcept
    {
        return finite && peakBefore > 1.0e-4f && peakAfter >= peakBefore * minRatio;
    }
};

/** Runs 1.5 s of a 220 Hz sine, one poisoned block, then 1.5 s more.
    `notes` (optional) is sent in the first block, for instruments.
    `poisonState` (optional) is called right before the poisoned block: use it to put a NaN
    straight into an internal filter state, to test recovery from values born inside the DSP. */
inline Result runPoisonTest (juce::AudioProcessor& p, double fs, int block, int channels,
                             const juce::MidiBuffer* notes = nullptr,
                             std::function<void()> poisonState = {},
                             bool poison = true)
{
    p.setPlayConfigDetails (channels, channels, fs, block);
    p.prepareToPlay (fs, block);

    juce::AudioBuffer<float> buf (juce::jmax (channels, p.getTotalNumOutputChannels()), block);
    juce::MidiBuffer midi;
    const int totalBlocks = (int) (fs * 3.0) / block;
    const int poisonBlock = (int) (fs * 1.5) / block;
    const int afterBlock  = (int) (fs * 2.0) / block;
    const float nan = std::numeric_limits<float>::quiet_NaN();
    const float inf = std::numeric_limits<float>::infinity();

    Result r;
    double phase = 0.0;
    const double inc = juce::MathConstants<double>::twoPi * 220.0 / fs;

    for (int b = 0; b < totalBlocks; ++b)
    {
        midi.clear();
        if (b == 0 && notes != nullptr)
            midi.addEvents (*notes, 0, block, 0);

        for (int i = 0; i < block; ++i)
        {
            const float s = 0.3f * (float) std::sin (phase);
            phase += inc;
            for (int c = 0; c < buf.getNumChannels(); ++c)
                buf.setSample (c, i, s);
        }

        if (b == poisonBlock && poison)
            for (int c = 0; c < buf.getNumChannels(); ++c)
            {
                buf.setSample (c, 0, nan);
                buf.setSample (c, juce::jmin (1, block - 1), inf);
                buf.setSample (c, juce::jmin (2, block - 1), -inf);
                buf.setSample (c, juce::jmin (3, block - 1), 1.0e30f);
                buf.setSample (c, block / 2, nan);
            }

        if (b == poisonBlock && poison && poisonState)
            poisonState();

        p.processBlock (buf, midi);

        for (int c = 0; c < juce::jmin (channels, buf.getNumChannels()); ++c)
            for (int i = 0; i < block; ++i)
            {
                const float v = buf.getSample (c, i);
                if (! std::isfinite (v)) { r.finite = false; continue; }
                if (b < poisonBlock)  r.peakBefore = juce::jmax (r.peakBefore, std::abs (v));
                if (b >= afterBlock)  r.peakAfter  = juce::jmax (r.peakAfter,  std::abs (v));
            }
    }

    p.releaseResources();
    return r;
}

/** Same run without the bad block: the reference level the plug-in must return to. */
inline Result runCleanReference (juce::AudioProcessor& p, double fs, int block, int channels,
                                 const juce::MidiBuffer* notes = nullptr)
{
    return runPoisonTest (p, fs, block, channels, notes, {}, false);
}

/** After the bad block the level must be back to (almost) what a clean run gives. */
inline bool backToNormal (const Result& poisoned, const Result& clean, float toleranceDb = 1.0f) noexcept
{
    if (! poisoned.finite || clean.peakAfter <= 1.0e-4f || poisoned.peakAfter <= 0.0f)
        return false;
    const float db = 20.0f * std::log10 (poisoned.peakAfter / clean.peakAfter);
    return std::abs (db) <= toleranceDb;
}
} // namespace alpha_safety_test
