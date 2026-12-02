#pragma once

#include <cmath>
#include <algorithm>

namespace xclip
{
// Topology-preserving-transform state variable filter in double precision.
// Numerically stable even with very low cutoff / very high sample rates
// (e.g. 100 Hz at 32x oversampling), and safe to retune every block.
struct TptSvf
{
    double g = 0.0, k = 1.41421356237, a1 = 1.0, a2 = 0.0, a3 = 0.0;
    double ic1 = 0.0, ic2 = 0.0;

    void setup (double fc, double fs, double q) noexcept
    {
        fc = std::clamp (fc, 5.0, 0.45 * fs);
        g = std::tan (3.14159265358979323846 * fc / fs);
        k = 1.0 / q;
        a1 = 1.0 / (1.0 + g * (g + k));
        a2 = g * a1;
        a3 = g * a2;
    }

    void reset() noexcept { ic1 = ic2 = 0.0; }

    // returns lp, bp; hp derived by caller
    inline void tick (double x, double& lp, double& bp, double& hp) noexcept
    {
        const double v3 = x - ic2;
        const double v1 = a1 * ic1 + a2 * v3;
        const double v2 = ic2 + a2 * ic1 + a3 * v3;
        ic1 = 2.0 * v1 - ic1;
        ic2 = 2.0 * v2 - ic2;
        lp = v2;
        bp = v1;
        hp = x - k * v1 - v2;
    }

    inline double allpass (double x) noexcept
    {
        double lp, bp, hp;
        tick (x, lp, bp, hp);
        return x - 2.0 * k * bp;
    }
};

// 4th order Linkwitz-Riley split (two cascaded Butterworth stages).
struct LR4Split
{
    TptSvf first, lowStage, highStage;

    void setup (double fc, double fs) noexcept
    {
        constexpr double q = 0.70710678118654752;
        first.setup (fc, fs, q);
        lowStage.setup (fc, fs, q);
        highStage.setup (fc, fs, q);
    }

    void reset() noexcept { first.reset(); lowStage.reset(); highStage.reset(); }

    inline void process (double x, double& low, double& high) noexcept
    {
        double lp, bp, hp, l2, b2, h2;
        first.tick (x, lp, bp, hp);
        lowStage.tick (lp, low, b2, h2);
        highStage.tick (hp, l2, b2, high);
    }
};

// Phase-coherent 4 band crossover: the bands sum back to an allpass response.
struct FourBandCrossover
{
    LR4Split mid, low, high;
    TptSvf apLow, apHigh;   // compensation allpasses

    void setup (double f1, double f2, double f3, double fs) noexcept
    {
        constexpr double q = 0.70710678118654752;
        f1 = std::clamp (f1, 20.0, 0.4 * fs);
        f2 = std::clamp (f2, f1 * 1.2, 0.42 * fs);
        f3 = std::clamp (f3, f2 * 1.2, 0.44 * fs);
        mid.setup (f2, fs);
        low.setup (f1, fs);
        high.setup (f3, fs);
        apLow.setup (f3, fs, q);   // applied to the low branch
        apHigh.setup (f1, fs, q);  // applied to the high branch
    }

    void reset() noexcept { mid.reset(); low.reset(); high.reset(); apLow.reset(); apHigh.reset(); }

    inline void process (double x, double* bands) noexcept
    {
        double l, h;
        mid.process (x, l, h);
        l = apLow.allpass (l);
        h = apHigh.allpass (h);
        low.process (l, bands[0], bands[1]);
        high.process (h, bands[2], bands[3]);
    }
};
} // namespace xclip
