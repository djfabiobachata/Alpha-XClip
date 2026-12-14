// AlphaSafety.h - shared by all Alpha Audio plug-ins.
//
// Why: one NaN / Inf sample (sent by the host or another plug-in, or born inside the DSP)
// gets stored in the state of recursive filters, envelopes and oversamplers and then feeds
// itself forever: the plug-in stays silent (or stops working) until it is removed from the
// track and inserted again. Alpha D-NOX fixed this on 2026-11-28; the same guard is used here.
//
// How:
//   1. sanitizeInput(): NaN, +-Inf and absurd values (beyond +-kMaxSample, about +40 dBFS)
//      become 0. They are broken data, not signal: clamping them would hit compressors and
//      limiters with a +40 dB spike and make them pump for seconds.
//   2. isClean(): checks the processed block.
//   3. If a block is not clean the caller clears it and resets every DSP state, so the
//      plug-in recovers on the next block (a few ms of silence instead of permanent silence).
//
// The checks look at the bits of the numbers, so they keep working even when a file is
// compiled with fast-math options (/fp:fast, -ffast-math) that let the compiler assume
// NaN / Inf never happen and silently remove std::isnan / std::isfinite tests.
//
// Real-time safe: no allocation, no locks.
#pragma once

#include <cstdint>
#include <cstring>

namespace alpha_safety
{
/** About +40 dBFS: far above any real signal, low enough that squaring it stays finite. */
constexpr float kMaxSample = 100.0f;

namespace detail
{
    inline uint32_t bits (float v) noexcept   { uint32_t b; std::memcpy (&b, &v, sizeof b); return b; }
    inline uint64_t bits (double v) noexcept  { uint64_t b; std::memcpy (&b, &v, sizeof b); return b; }
    constexpr uint32_t kAbsMask   = 0x7fffffffu;
    constexpr uint32_t kExpMask   = 0x7f800000u;   // all ones: Inf or NaN
    constexpr uint32_t kMaxBits   = 0x42c80000u;   // bit pattern of 100.0f
}

/** True for a finite number (works under fast-math too). */
inline bool isFinite (float v) noexcept  { return (detail::bits (v) & detail::kExpMask) != detail::kExpMask; }
inline bool isFinite (double v) noexcept
{
    return (detail::bits (v) & 0x7ff0000000000000ull) != 0x7ff0000000000000ull;
}

/** True when |v| <= kMaxSample (false for NaN / Inf). For positive floats the bit patterns
    sort like the values, so this is a plain integer compare. */
inline bool inRange (float v) noexcept   { return (detail::bits (v) & detail::kAbsMask) <= detail::kMaxBits; }

/** NaN, +-Inf and absurd values -> 0; everything else unchanged. */
inline float sanitize (float v) noexcept
{
    return inRange (v) ? v : 0.0f;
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
            if (! inRange (x[i]))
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
            if (! inRange (x[i]))
                return false;
    }
    return true;
}
} // namespace alpha_safety
