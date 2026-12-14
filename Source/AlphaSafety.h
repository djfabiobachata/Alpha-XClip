// AlphaSafety.h - shared by all Alpha Audio plug-ins.
//
// Why: one NaN / Inf sample (sent by the host or another plug-in, or born inside the DSP)
// gets stored in the state of recursive filters, envelopes and oversamplers and then feeds
// itself forever: the plug-in stays silent (or stops working) until it is removed from the
// track and inserted again. Alpha D-NOX fixed this on 2026-11-28; the same guard is used here.
//
// How:
//   1. sanitizeInput(): NaN -> 0, +-Inf and absurd values -> clamped to +-kMaxSample.
//   2. isClean(): checks the processed block.
//   3. If a block is not clean the caller clears it and resets every DSP state, so the
//      plug-in recovers on the next block (a few ms of silence instead of permanent silence).
//
// Real-time safe: no allocation, no locks.
#pragma once

#include <cmath>

namespace alpha_safety
{
/** About +40 dBFS: far above any real signal, low enough that squaring it stays finite. */
constexpr float kMaxSample = 100.0f;

inline float sanitize (float v) noexcept
{
    if (! (std::abs (v) <= kMaxSample)) // also true for NaN
        return std::isnan (v) ? 0.0f : (v > 0.0f ? kMaxSample : -kMaxSample);
    return v;
}

/** Cleans channels [0, numChannels) in place. Returns true if anything had to be changed. */
inline bool sanitizeInput (float* const* channels, int numChannels, int numSamples) noexcept
{
    bool changed = false;
    for (int c = 0; c < numChannels; ++c)
    {
        float* x = channels[c];
        if (x == nullptr) continue;
        for (int i = 0; i < numSamples; ++i)
        {
            if (! (std::abs (x[i]) <= kMaxSample))
            {
                x[i] = sanitize (x[i]);
                changed = true;
            }
        }
    }
    return changed;
}

/** True when every sample is finite and within +-kMaxSample. */
inline bool isClean (const float* const* channels, int numChannels, int numSamples) noexcept
{
    for (int c = 0; c < numChannels; ++c)
    {
        const float* x = channels[c];
        if (x == nullptr) continue;
        for (int i = 0; i < numSamples; ++i)
            if (! (std::abs (x[i]) <= kMaxSample))
                return false;
    }
    return true;
}

/** True for a finite value (handy for single state variables). */
inline bool isFinite (double v) noexcept { return std::isfinite (v); }
} // namespace alpha_safety
