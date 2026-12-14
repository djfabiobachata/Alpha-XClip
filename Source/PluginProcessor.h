#pragma once

#include <juce_audio_processors/juce_audio_processors.h>
#include <juce_dsp/juce_dsp.h>
#include "ClipCurves.h"
#include "Crossover.h"
#include "LoudnessMeter.h"

namespace xclip
{
namespace ids
{
    inline constexpr const char* input       = "input";
    inline constexpr const char* threshold   = "threshold";
    inline constexpr const char* autoGain    = "autoGain";
    inline constexpr const char* softness    = "softness";
    inline constexpr const char* mode        = "mode";
    inline constexpr const char* ceiling     = "ceiling";
    inline constexpr const char* output      = "output";
    inline constexpr const char* mix         = "mix";
    inline constexpr const char* delta       = "delta";
    inline constexpr const char* bypass      = "bypass";
    inline constexpr const char* osRealtime  = "osRealtime";
    inline constexpr const char* osRender    = "osRender";
    inline constexpr const char* osFilter    = "osFilter";
    inline constexpr const char* stereoMode  = "stereoMode";
    inline constexpr const char* sideDrive   = "sideDrive";
    inline constexpr const char* mbOn        = "mbOn";
    inline constexpr const char* mbFinal     = "mbFinal";
    inline constexpr const char* xover1      = "xover1";
    inline constexpr const char* xover2      = "xover2";
    inline constexpr const char* xover3      = "xover3";
    inline juce::String bandMode (int b)  { return "band" + juce::String (b + 1) + "Mode"; }
    inline juce::String bandDrive (int b) { return "band" + juce::String (b + 1) + "Drive"; }
}

inline constexpr int numBands = 4;
inline constexpr int maxOsStages = 5;          // 32x

// One column of the scrolling waveform display
struct ScopeFrame
{
    float inPeak = 0.0f;   // driven input, linear
    float outPeak = 0.0f;  // clipped output (pre output gain), linear
};

// Lock-free single-producer / single-consumer queue of scope frames
class ScopeFifo
{
public:
    void push (const ScopeFrame& f) noexcept
    {
        int s1, n1, s2, n2;
        fifo.prepareToWrite (1, s1, n1, s2, n2);
        if (n1 > 0) buffer[(size_t) s1] = f;
        else if (n2 > 0) buffer[(size_t) s2] = f;
        fifo.finishedWrite (n1 + n2);
    }

    template <typename Fn>
    void popAll (Fn&& fn) noexcept
    {
        const int ready = fifo.getNumReady();
        if (ready <= 0) return;
        int s1, n1, s2, n2;
        fifo.prepareToRead (ready, s1, n1, s2, n2);
        for (int i = 0; i < n1; ++i) fn (buffer[(size_t) (s1 + i)]);
        for (int i = 0; i < n2; ++i) fn (buffer[(size_t) (s2 + i)]);
        fifo.finishedRead (n1 + n2);
    }

private:
    static constexpr int capacity = 2048;
    juce::AbstractFifo fifo { capacity };
    std::array<ScopeFrame, capacity> buffer {};
};

// Values published by the audio thread for the GUI (all lock-free)
struct MeterData
{
    std::atomic<float> inPeak[2]  { { 0.0f }, { 0.0f } };
    std::atomic<float> outPeak[2] { { 0.0f }, { 0.0f } };
    std::atomic<float> gainReductionDb { 0.0f };
    std::atomic<int> latencySamples { 0 };
    std::atomic<int> activeOversampling { 1 };
    std::atomic<bool> renderingOffline { false };
    ScopeFifo scope;

    static void storeMax (std::atomic<float>& a, float v) noexcept
    {
        float cur = a.load (std::memory_order_relaxed);
        while (v > cur && ! a.compare_exchange_weak (cur, v, std::memory_order_relaxed)) {}
    }
};
} // namespace xclip

class AlphaXClipProcessor : public juce::AudioProcessor,
                            private juce::AsyncUpdater
{
public:
    AlphaXClipProcessor();
    ~AlphaXClipProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;
    using AudioProcessor::processBlock;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Alpha XClip"; }
    bool acceptsMidi() const override { return false; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    juce::AudioProcessorParameter* getBypassParameter() const override;

   #if ALPHA_TEST_BUILD
    /** Tests only: puts a NaN straight into the DSP state, as a numerical accident would. */
    void debugPoisonDspState() noexcept
    {
        for (int c = 0; c < maxChannels; ++c)
            dcY1[c] = std::numeric_limits<float>::quiet_NaN();
    }
   #endif

    // --- message-thread helpers used by the editor -----------------------
    juce::AudioProcessorValueTreeState apvts;
    xclip::MeterData meters;

    void resetLoudness() noexcept { loudness.requestReset(); }
    const xclip::LoudnessMeter& getLoudness() const noexcept { return loudness; }

    // A/B comparison
    int getActiveSlot() const noexcept { return activeSlot; }
    void switchToSlot (int slot);
    void copyActiveToOther();

    // Presets
    juce::String currentPresetName { "Default" };
    void loadFactoryPreset (int index);
    bool loadUserPreset (const juce::File& file);
    bool saveUserPreset (const juce::String& name);
    static juce::File getUserPresetFolder();

    float uiScale = 1.0f;

    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    static int osFactorForChoice (int choice) noexcept { return 1 << choice; }

private:
    void handleAsyncUpdate() override;
    void setupOversamplers (int numChannels);
    int computeLatency (int stages, int filterType) const;
    int stagesForCurrentMode() const;
    void processChunk (float* const* channels, int numChannels, int numSamples);
    void resetDsp();

    // raw parameter pointers (atomic reads, no locks)
    std::atomic<float>* pInput = nullptr;
    std::atomic<float>* pThreshold = nullptr;
    std::atomic<float>* pAutoGain = nullptr;
    std::atomic<float>* pSoftness = nullptr;
    std::atomic<float>* pMode = nullptr;
    std::atomic<float>* pCeiling = nullptr;
    std::atomic<float>* pOutput = nullptr;
    std::atomic<float>* pMix = nullptr;
    std::atomic<float>* pDelta = nullptr;
    std::atomic<float>* pBypass = nullptr;
    std::atomic<float>* pOsRealtime = nullptr;
    std::atomic<float>* pOsRender = nullptr;
    std::atomic<float>* pOsFilter = nullptr;
    std::atomic<float>* pStereoMode = nullptr;
    std::atomic<float>* pSideDrive = nullptr;
    std::atomic<float>* pMbOn = nullptr;
    std::atomic<float>* pMbFinal = nullptr;
    std::atomic<float>* pXover[3] {};
    std::atomic<float>* pBandMode[xclip::numBands] {};
    std::atomic<float>* pBandDrive[xclip::numBands] {};

    static constexpr int chunkSize = 512;

    double sampleRate = 48000.0;
    int preparedChannels = 0;

    // [filterType][stages-1]
    std::unique_ptr<juce::dsp::Oversampling<float>> oversamplers[2][xclip::maxOsStages];
    int latencyTable[2][xclip::maxOsStages + 1] {};
    int activeStages = -1, activeFilter = -1;
    int reportedLatency = 0;
    std::atomic<int> pendingLatency { 0 };

    // latency padding (keeps latency constant between realtime and offline)
    juce::AudioBuffer<float> padBuffer;
    int padWritePos = 0, padDelay = 0;

    // smoothed controls (base rate)
    juce::SmoothedValue<float> sInGain, sThresh, sOutGain, sMix, sSide, sBypass, sSoft;
    juce::SmoothedValue<float> sBandDrive[xclip::numBands];
    juce::HeapBlock<float> ctl;   // per-sample control buffers
    enum { cIn, cThr, cOut, cMix, cSide, cByp, cSoft, cB0, cB1, cB2, cB3, numCtl };

    static constexpr int maxChannels = 8;
    xclip::FourBandCrossover crossover[maxChannels];
    float lastXover[3] { -1.0f, -1.0f, -1.0f };
    double lastXoverRate = 0.0;

    // DC blockers (asymmetric curves), base rate
    float dcX1[maxChannels] {}, dcY1[maxChannels] {};
    float dcCoeff = 0.9995f;

    xclip::LoudnessMeter loudness;

    // scope decimation
    int scopeSamplesPerFrame = 400, scopeCounter = 0;
    float scopeIn = 0.0f, scopeOut = 0.0f;

    // A/B
    juce::ValueTree slots[2];
    int activeSlot = 0;

    int currentProgram = 0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AlphaXClipProcessor)
};
