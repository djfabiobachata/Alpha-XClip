#pragma once

#include <cmath>
#include <algorithm>

// Static clipping curves. Every curve receives a signal normalised to the
// threshold (|u| = 1 is the threshold) and returns a value in [-1, 1].
// All curves are branch-light and avoid exp/pow so they stay cheap at 32x
// oversampling.
namespace xclip
{
enum class ClipMode : int
{
    Smooth = 0,
    Crisp,
    Tube,
    Tape,
    Germanium,
    Silicon,
    Broken,
    Amp,
    NumModes
};

inline constexpr int numClipModes = (int) ClipMode::NumModes;

inline const char* clipModeName (int m) noexcept
{
    static const char* names[] = { "SMOOTH", "CRISP", "TUBE", "TAPE", "GERMANIUM", "SILICON", "BROKEN", "AMP" };
    return (m >= 0 && m < numClipModes) ? names[m] : "OFF";
}

namespace curves
{
inline float clamp1 (float v) noexcept { return std::clamp (v, -1.0f, 1.0f); }

// Quadratic soft knee: linear below 1-k, flat at 1 above 1+k, C1 continuous.
inline float knee (float u, float k) noexcept
{
    const float a = std::abs (u);
    const float lo = 1.0f - k;
    if (a <= lo) return u;
    const float s = u < 0.0f ? -1.0f : 1.0f;
    if (a >= 1.0f + k) return s;
    const float d = a - lo;
    return s * (a - d * d / (4.0f * k));
}

// p-norm sigmoids: slope 1 at the origin, approach 1 asymptotically
inline float pnorm2 (float u) noexcept { return u / std::sqrt (1.0f + u * u); }
inline float pnorm4 (float u) noexcept { const float u2 = u * u; return u / std::sqrt (std::sqrt (1.0f + u2 * u2)); }
inline float pnorm8 (float u) noexcept
{
    const float u2 = u * u, u4 = u2 * u2;
    return u / std::sqrt (std::sqrt (std::sqrt (1.0f + u4 * u4)));
}

inline float lerp (float a, float b, float t) noexcept { return a + (b - a) * t; }

// --- the eight modes. s = softness / character 0..1 ----------------------

inline float smooth (float u, float s) noexcept { return knee (u, 0.01f + 0.89f * s); }

inline float crisp (float u, float) noexcept { return knee (u, 0.015f); }

inline float tube (float u, float s) noexcept
{
    // gentle 2nd harmonic, softer positive half, firmer negative half
    const float h = 0.10f * (u * u) / (1.0f + u * u);
    const float v = u + h;
    const float y = v >= 0.0f ? knee (v, 0.15f + 0.70f * s)
                              : knee (v, 0.05f + 0.35f * s);
    return clamp1 (y);
}

inline float tape (float u, float s) noexcept
{
    return lerp (pnorm8 (u), pnorm2 (u), s);
}

inline float germanium (float u, float s) noexcept
{
    float y;
    if (u >= 0.0f)
        y = lerp (knee (u, 0.3f), u / (1.0f + u), s);      // soft, early
    else
        y = lerp (knee (u, 0.05f), pnorm4 (u), s);         // firmer
    return clamp1 (y);
}

inline float silicon (float u, float s) noexcept
{
    return lerp (knee (u, 0.02f), lerp (pnorm8 (u), pnorm4 (u), s), 0.35f + 0.65f * s);
}

inline float broken (float u, float s) noexcept
{
    const float v = knee (u, 0.05f + 0.35f * s);
    const float y = (v + 0.15f * v * v - 0.30f * v * v * v) * (1.0f / 0.85f);
    return clamp1 (y);
}

inline float amp (float u, float s) noexcept
{
    // two asymmetric gain stages, "s" acts as drive
    const float drive = 1.4f + 2.6f * s;
    const float bias = 0.22f;
    const float a = pnorm2 (drive * u + bias) - pnorm2 (bias);   // in (-1.21, 0.79)
    const float b = pnorm4 (1.6f * a);
    return clamp1 (b * (1.0f / 0.86f));
}

using CurveFn = float (*) (float, float) noexcept;

inline CurveFn get (int mode) noexcept
{
    switch ((ClipMode) mode)
    {
        case ClipMode::Smooth:    return smooth;
        case ClipMode::Crisp:     return crisp;
        case ClipMode::Tube:      return tube;
        case ClipMode::Tape:      return tape;
        case ClipMode::Germanium: return germanium;
        case ClipMode::Silicon:   return silicon;
        case ClipMode::Broken:    return broken;
        case ClipMode::Amp:       return amp;
        default:                  return smooth;
    }
}
} // namespace curves
} // namespace xclip
