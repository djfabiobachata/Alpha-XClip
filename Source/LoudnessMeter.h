#pragma once

#include <array>
#include <atomic>
#include <cmath>
#include <algorithm>

namespace xclip
{
// ITU-R BS.1770 / EBU R128 loudness meter (momentary, short-term, integrated).
// Allocation-free and lock-free: runs on the audio thread, publishes atomics.
class LoudnessMeter
{
public:
    void prepare (double sampleRate) noexcept
    {
        fs = sampleRate;
        designKWeighting();
        subBlockLength = std::max (1, (int) std::lround (fs * 0.1));
        resetAll();
    }

    void requestReset() noexcept { resetRequested.store (true, std::memory_order_release); }

    // Called once per audio block with up to two channels.
    void process (const float* const* ch, int numChannels, int numSamples) noexcept
    {
        if (resetRequested.exchange (false, std::memory_order_acq_rel))
            resetAll();

        numChannels = std::min (numChannels, 2);
        for (int i = 0; i < numSamples; ++i)
        {
            double sum = 0.0;
            for (int c = 0; c < numChannels; ++c)
            {
                double v = (double) ch[c][i];
                v = pre[c].tick (v);
                v = rlb[c].tick (v);
                sum += v * v;
            }
            if (numChannels == 1)
                sum *= 2.0; // mono is played on both speakers

            accum += sum;
            if (++accumCount >= subBlockLength)
                finishSubBlock();
        }
    }

    float getMomentary()  const noexcept { return momentary.load (std::memory_order_relaxed); }
    float getShortTerm()  const noexcept { return shortTerm.load (std::memory_order_relaxed); }
    float getIntegrated() const noexcept { return integrated.load (std::memory_order_relaxed); }

    static constexpr float floorLufs = -70.0f;

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
        inline double tick (double x) noexcept
        {
            const double y = b0 * x + z1;
            z1 = b1 * x - a1 * y + z2;
            z2 = b2 * x - a2 * y;
            return y;
        }
        void reset() noexcept { z1 = z2 = 0; }
    };

    void designKWeighting() noexcept
    {
        constexpr double pi = 3.14159265358979323846;
        for (int c = 0; c < 2; ++c)
        {
            // high shelf (pre-filter)
            {
                const double f0 = 1681.974450955533, G = 3.999843853973347, Q = 0.7071752369554196;
                const double K = std::tan (pi * f0 / fs);
                const double Vh = std::pow (10.0, G / 20.0);
                const double Vb = std::pow (Vh, 0.4996667741545416);
                const double a0 = 1.0 + K / Q + K * K;
                auto& b = pre[c];
                b.b0 = (Vh + Vb * K / Q + K * K) / a0;
                b.b1 = 2.0 * (K * K - Vh) / a0;
                b.b2 = (Vh - Vb * K / Q + K * K) / a0;
                b.a1 = 2.0 * (K * K - 1.0) / a0;
                b.a2 = (1.0 - K / Q + K * K) / a0;
            }
            // RLB high pass
            {
                const double f0 = 38.13547087602444, Q = 0.5003270373238773;
                const double K = std::tan (pi * f0 / fs);
                const double a0 = 1.0 + K / Q + K * K;
                auto& b = rlb[c];
                b.b0 = 1.0; b.b1 = -2.0; b.b2 = 1.0;
                b.a1 = 2.0 * (K * K - 1.0) / a0;
                b.a2 = (1.0 - K / Q + K * K) / a0;
            }
        }
    }

    void resetAll() noexcept
    {
        for (auto& b : pre) b.reset();
        for (auto& b : rlb) b.reset();
        accum = 0.0; accumCount = 0;
        subBlocks.fill (0.0); subIndex = 0; subFilled = 0;
        histCount.fill (0); histEnergy.fill (0.0);
        momentary.store (floorLufs); shortTerm.store (floorLufs); integrated.store (floorLufs);
    }

    static float toLufs (double meanSquare) noexcept
    {
        if (meanSquare <= 1.0e-12) return floorLufs;
        return std::max (floorLufs, (float) (-0.691 + 10.0 * std::log10 (meanSquare)));
    }

    void finishSubBlock() noexcept
    {
        subBlocks[(size_t) subIndex] = accum / (double) subBlockLength;
        subIndex = (subIndex + 1) % numSub;
        subFilled = std::min (subFilled + 1, numSub);
        accum = 0.0; accumCount = 0;

        auto meanOfLast = [this] (int n) {
            n = std::min (n, subFilled);
            if (n <= 0) return 0.0;
            double s = 0.0;
            for (int i = 1; i <= n; ++i)
                s += subBlocks[(size_t) ((subIndex - i + numSub) % numSub)];
            return s / (double) n;
        };

        const double m = meanOfLast (4);
        const float mL = toLufs (m);
        momentary.store (mL, std::memory_order_relaxed);
        shortTerm.store (toLufs (meanOfLast (30)), std::memory_order_relaxed);

        if (subFilled >= 4 && mL > -70.0f)
        {
            const int bin = std::clamp ((int) ((mL + 70.0f) * 10.0f), 0, numBins - 1);
            histCount[(size_t) bin] += 1;
            histEnergy[(size_t) bin] += m;
            updateIntegrated();
        }
    }

    void updateIntegrated() noexcept
    {
        double e = 0.0; long long n = 0;
        for (int i = 0; i < numBins; ++i) { e += histEnergy[(size_t) i]; n += histCount[(size_t) i]; }
        if (n == 0) return;
        const float gate = toLufs (e / (double) n) - 10.0f;
        const int startBin = std::clamp ((int) std::ceil ((gate + 70.0f) * 10.0f), 0, numBins);
        double e2 = 0.0; long long n2 = 0;
        for (int i = startBin; i < numBins; ++i) { e2 += histEnergy[(size_t) i]; n2 += histCount[(size_t) i]; }
        if (n2 > 0)
            integrated.store (toLufs (e2 / (double) n2), std::memory_order_relaxed);
    }

    static constexpr int numSub = 30;
    static constexpr int numBins = 1000; // -70 .. +30 LUFS in 0.1 LU steps

    double fs = 48000.0;
    Biquad pre[2], rlb[2];
    double accum = 0.0;
    int accumCount = 0, subBlockLength = 4800;
    std::array<double, numSub> subBlocks {};
    int subIndex = 0, subFilled = 0;
    std::array<long long, numBins> histCount {};
    std::array<double, numBins> histEnergy {};

    std::atomic<float> momentary { floorLufs }, shortTerm { floorLufs }, integrated { floorLufs };
    std::atomic<bool> resetRequested { false };
};
} // namespace xclip
