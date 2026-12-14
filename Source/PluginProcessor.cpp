#include "PluginProcessor.h"
#include "AlphaSafety.h"
#include "PluginEditor.h"
#include "Presets.h"

using namespace xclip;

namespace
{
juce::String dbText (float v, int) { return juce::String (v, 1) + " dB"; }
juce::String pctText (float v, int) { return juce::String (juce::roundToInt (v)) + " %"; }
juce::String hzText (float v, int)
{
    return v >= 1000.0f ? juce::String (v / 1000.0f, 2) + " kHz" : juce::String (juce::roundToInt (v)) + " Hz";
}

std::unique_ptr<juce::AudioParameterFloat> dbParam (const char* id, const char* name, float lo, float hi, float def)
{
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, juce::NormalisableRange<float> (lo, hi, 0.01f), def,
        juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText));
}

std::unique_ptr<juce::AudioParameterFloat> hzParam (const char* id, const char* name, float lo, float hi, float def)
{
    juce::NormalisableRange<float> r (lo, hi, 1.0f);
    r.setSkewForCentre (std::sqrt (lo * hi));
    return std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { id, 1 }, name, r, def,
        juce::AudioParameterFloatAttributes().withLabel ("Hz").withStringFromValueFunction (hzText));
}

juce::StringArray modeNames()
{
    juce::StringArray s;
    for (int i = 0; i < numClipModes; ++i)
        s.add (juce::String (clipModeName (i)).toLowerCase().replaceSection (0, 1, juce::String (clipModeName (i)).substring (0, 1)));
    return s;
}

inline float fastDbToGain (float db) noexcept { return std::pow (10.0f, db * 0.05f); }
} // namespace

juce::AudioProcessorValueTreeState::ParameterLayout AlphaXClipProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout l;

    l.add (dbParam (ids::input, "Input", -24.0f, 36.0f, 0.0f));
    l.add (dbParam (ids::threshold, "Threshold", -36.0f, 0.0f, 0.0f));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::autoGain, 1 }, "Auto Gain", false));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids::softness, 1 }, "Softness",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 40.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (pctText)));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::mode, 1 }, "Clip Mode", modeNames(), 0));
    l.add (dbParam (ids::ceiling, "Ceiling", -24.0f, 0.0f, -0.1f));
    l.add (dbParam (ids::output, "Output", -24.0f, 24.0f, 0.0f));
    l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids::mix, 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 100.0f, 0.1f), 100.0f,
        juce::AudioParameterFloatAttributes().withLabel ("%").withStringFromValueFunction (pctText)));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::delta, 1 }, "Delta", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::bypass, 1 }, "Bypass", false));

    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::osRealtime, 1 }, "Oversampling",
        juce::StringArray { "1x", "2x", "4x", "8x", "16x", "32x" }, 2));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::osRender, 1 }, "Render Oversampling",
        juce::StringArray { "Same", "2x", "4x", "8x", "16x", "32x" }, 0));
    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::osFilter, 1 }, "Oversampling Filter",
        juce::StringArray { "Linear Phase", "Low Latency" }, 0));

    l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::stereoMode, 1 }, "Stereo Mode",
        juce::StringArray { "Stereo", "Mid/Side" }, 0));
    l.add (dbParam (ids::sideDrive, "Side Drive", -12.0f, 12.0f, 0.0f));

    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::mbOn, 1 }, "Multiband", false));
    l.add (std::make_unique<juce::AudioParameterBool> (juce::ParameterID { ids::mbFinal, 1 }, "Final Clip", true));
    l.add (hzParam (ids::xover1, "Crossover Low", 20.0f, 500.0f, 120.0f));
    l.add (hzParam (ids::xover2, "Crossover Mid", 200.0f, 5000.0f, 1000.0f));
    l.add (hzParam (ids::xover3, "Crossover High", 1000.0f, 16000.0f, 6000.0f));

    auto bandChoices = juce::StringArray { "Off" };
    bandChoices.addArray (modeNames());
    for (int b = 0; b < numBands; ++b)
    {
        const auto n = juce::String (b + 1);
        l.add (std::make_unique<juce::AudioParameterChoice> (juce::ParameterID { ids::bandMode (b), 1 },
            "Band " + n + " Mode", bandChoices, 1));
        l.add (std::make_unique<juce::AudioParameterFloat> (juce::ParameterID { ids::bandDrive (b), 1 },
            "Band " + n + " Drive", juce::NormalisableRange<float> (-12.0f, 12.0f, 0.01f), 0.0f,
            juce::AudioParameterFloatAttributes().withLabel ("dB").withStringFromValueFunction (dbText)));
    }
    return l;
}

AlphaXClipProcessor::AlphaXClipProcessor()
    : AudioProcessor (BusesProperties()
                          .withInput ("Input", juce::AudioChannelSet::stereo(), true)
                          .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "AlphaXClip", createLayout())
{
    auto get = [this] (const juce::String& id) { return apvts.getRawParameterValue (id); };
    pInput = get (ids::input);        pThreshold = get (ids::threshold);
    pAutoGain = get (ids::autoGain);  pSoftness = get (ids::softness);
    pMode = get (ids::mode);          pCeiling = get (ids::ceiling);
    pOutput = get (ids::output);      pMix = get (ids::mix);
    pDelta = get (ids::delta);        pBypass = get (ids::bypass);
    pOsRealtime = get (ids::osRealtime); pOsRender = get (ids::osRender);
    pOsFilter = get (ids::osFilter);  pStereoMode = get (ids::stereoMode);
    pSideDrive = get (ids::sideDrive); pMbOn = get (ids::mbOn);
    pMbFinal = get (ids::mbFinal);
    pXover[0] = get (ids::xover1); pXover[1] = get (ids::xover2); pXover[2] = get (ids::xover3);
    for (int b = 0; b < numBands; ++b)
    {
        pBandMode[b] = get (ids::bandMode (b));
        pBandDrive[b] = get (ids::bandDrive (b));
    }
}

AlphaXClipProcessor::~AlphaXClipProcessor() { cancelPendingUpdate(); }

bool AlphaXClipProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    const auto in = layouts.getMainInputChannelSet();
    const auto out = layouts.getMainOutputChannelSet();
    if (in != out || in.isDisabled())
        return false;
    // mono, stereo and discrete/surround layouts up to 8 channels (video editors)
    return in.size() >= 1 && in.size() <= maxChannels;
}

//==============================================================================
void AlphaXClipProcessor::setupOversamplers (int numChannels)
{
    using OS = juce::dsp::Oversampling<float>;
    for (int f = 0; f < 2; ++f)
    {
        latencyTable[f][0] = 0;
        const auto type = f == 0 ? OS::filterHalfBandFIREquiripple : OS::filterHalfBandPolyphaseIIR;
        for (int s = 1; s <= maxOsStages; ++s)
        {
            auto os = std::make_unique<OS> ((size_t) numChannels, (size_t) s, type, true, true);
            os->initProcessing ((size_t) chunkSize);
            latencyTable[f][s] = juce::roundToInt (os->getLatencyInSamples());
            oversamplers[f][s - 1] = std::move (os);
        }
    }
}

int AlphaXClipProcessor::computeLatency (int stages, int filterType) const
{
    return latencyTable[juce::jlimit (0, 1, filterType)][juce::jlimit (0, maxOsStages, stages)];
}

int AlphaXClipProcessor::stagesForCurrentMode() const
{
    const int rt = juce::roundToInt (pOsRealtime->load());
    const int render = juce::roundToInt (pOsRender->load());
    if (isNonRealtime() && render > 0)
        return render;
    return rt;
}

void AlphaXClipProcessor::prepareToPlay (double sr, int samplesPerBlock)
{
    juce::ignoreUnused (samplesPerBlock);
    sampleRate = sr;
    preparedChannels = juce::jlimit (1, maxChannels, juce::jmax (getTotalNumInputChannels(), getTotalNumOutputChannels()));

    setupOversamplers (preparedChannels);

    ctl.allocate ((size_t) (numCtl * chunkSize), true);
    padBuffer.setSize (preparedChannels, 16384);
    padBuffer.clear();
    padWritePos = 0;

    for (auto* s : { &sInGain, &sThresh, &sOutGain, &sMix, &sSide, &sBypass, &sSoft })
        s->reset (sr, 0.03);
    for (auto& s : sBandDrive) s.reset (sr, 0.03);
    sBypass.reset (sr, 0.01);

    sInGain.setCurrentAndTargetValue (fastDbToGain (pInput->load()));
    sThresh.setCurrentAndTargetValue (fastDbToGain (pThreshold->load()));
    sOutGain.setCurrentAndTargetValue (1.0f);
    sMix.setCurrentAndTargetValue (pMix->load() * 0.01f);
    sSide.setCurrentAndTargetValue (fastDbToGain (pSideDrive->load()));
    sBypass.setCurrentAndTargetValue (pBypass->load() > 0.5f ? 1.0f : 0.0f);
    sSoft.setCurrentAndTargetValue (pSoftness->load() * 0.01f);
    for (int b = 0; b < numBands; ++b)
        sBandDrive[b].setCurrentAndTargetValue (fastDbToGain (pBandDrive[b]->load()));

    loudness.prepare (sr);
    scopeSamplesPerFrame = juce::jmax (1, (int) (sr / 120.0));
    scopeCounter = 0; scopeIn = scopeOut = 0.0f;
    dcCoeff = (float) std::exp (-2.0 * juce::MathConstants<double>::pi * 3.0 / sr);

    activeStages = -1;
    activeFilter = -1;
    lastXoverRate = 0.0;
    resetDsp();

    // report the worst-case latency of realtime/render settings (kept constant)
    const int filt = juce::roundToInt (pOsFilter->load());
    const int rt = juce::roundToInt (pOsRealtime->load());
    const int render = juce::roundToInt (pOsRender->load());
    reportedLatency = juce::jmax (computeLatency (rt, filt), render > 0 ? computeLatency (render, filt) : 0);
    pendingLatency.store (reportedLatency);
    setLatencySamples (reportedLatency);
    meters.latencySamples.store (reportedLatency);
}

void AlphaXClipProcessor::resetDsp()
{
    for (auto& f : oversamplers)
        for (auto& o : f)
            if (o) o->reset();
    for (auto& c : crossover) c.reset();
    for (int c = 0; c < maxChannels; ++c) dcX1[c] = dcY1[c] = 0.0f;
    padBuffer.clear();
}

void AlphaXClipProcessor::releaseResources() {}

void AlphaXClipProcessor::handleAsyncUpdate()
{
    setLatencySamples (pendingLatency.load());
}

//==============================================================================
void AlphaXClipProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn = getTotalNumInputChannels();
    const int numSamples = buffer.getNumSamples();
    for (int c = numIn; c < buffer.getNumChannels(); ++c)
        buffer.clear (c, 0, numSamples);

    const int numCh = juce::jmin (numIn, buffer.getNumChannels(), preparedChannels);
    if (numSamples == 0 || numCh == 0 || ctl.get() == nullptr)
        return;

    // --- oversampling configuration --------------------------------------
    const int filt = juce::roundToInt (pOsFilter->load());
    const int rt = juce::roundToInt (pOsRealtime->load());
    const int render = juce::roundToInt (pOsRender->load());
    const bool offline = isNonRealtime();
    const int stages = (offline && render > 0) ? render : rt;

    const int targetLatency = juce::jmax (computeLatency (rt, filt), render > 0 ? computeLatency (render, filt) : 0);
    if (targetLatency != reportedLatency)
    {
        reportedLatency = targetLatency;
        pendingLatency.store (targetLatency);
        triggerAsyncUpdate();
    }

    if (stages != activeStages || filt != activeFilter)
    {
        activeStages = stages;
        activeFilter = filt;
        if (stages > 0) oversamplers[filt][stages - 1]->reset();
        for (auto& c : crossover) c.reset();
        lastXoverRate = 0.0;
        const int newPad = juce::jmax (0, reportedLatency - computeLatency (stages, filt));
        if (newPad != padDelay) { padDelay = newPad; padBuffer.clear(); }
    }
    {
        const int newPad = juce::jmax (0, reportedLatency - computeLatency (stages, filt));
        if (newPad != padDelay) { padDelay = newPad; padBuffer.clear(); }
    }

    meters.latencySamples.store (reportedLatency, std::memory_order_relaxed);
    meters.activeOversampling.store (1 << stages, std::memory_order_relaxed);
    meters.renderingOffline.store (offline, std::memory_order_relaxed);

    // --- crossover tuning (only when changed) ----------------------------
    const double osRate = sampleRate * (double) (1 << stages);
    {
        float xo[3] = { pXover[0]->load(), pXover[1]->load(), pXover[2]->load() };
        if (xo[0] != lastXover[0] || xo[1] != lastXover[1] || xo[2] != lastXover[2] || osRate != lastXoverRate)
        {
            for (auto& c : crossover) c.setup (xo[0], xo[1], xo[2], osRate);
            std::copy (xo, xo + 3, lastXover);
            lastXoverRate = osRate;
        }
    }

    // --- smoothed targets --------------------------------------------------
    const float thrDb = pThreshold->load();
    const bool autoGain = pAutoGain->load() > 0.5f;
    sInGain.setTargetValue (fastDbToGain (pInput->load()));
    sThresh.setTargetValue (fastDbToGain (thrDb));
    sOutGain.setTargetValue (fastDbToGain (pOutput->load() + (autoGain ? -thrDb : 0.0f)));
    sMix.setTargetValue (pMix->load() * 0.01f);
    sSide.setTargetValue (fastDbToGain (pSideDrive->load()));
    sBypass.setTargetValue (pBypass->load() > 0.5f ? 1.0f : 0.0f);
    sSoft.setTargetValue (pSoftness->load() * 0.01f);
    for (int b = 0; b < numBands; ++b)
        sBandDrive[b].setTargetValue (fastDbToGain (pBandDrive[b]->load()));

    // --- input safety: hosts and other plug-ins can send NaN / Inf / absurd values
    alpha_safety::sanitizeInput (buffer.getArrayOfWritePointers(), numCh, numSamples);

    // --- input meters --------------------------------------------------------
    for (int c = 0; c < numCh; ++c)
        MeterData::storeMax (meters.inPeak[juce::jmin (c, 1)], buffer.getMagnitude (c, 0, numSamples));

    // --- process in fixed-size chunks (robust to any host block size) -----
    float* chans[maxChannels];
    for (int pos = 0; pos < numSamples; pos += chunkSize)
    {
        const int n = juce::jmin (chunkSize, numSamples - pos);
        for (int c = 0; c < numCh; ++c)
            chans[c] = buffer.getWritePointer (c, pos);
        processChunk (chans, numCh, n);
    }

    // --- latency padding -----------------------------------------------------
    if (padDelay > 0)
    {
        const int len = padBuffer.getNumSamples();
        int w = padWritePos;
        for (int c = 0; c < numCh; ++c)
        {
            auto* d = buffer.getWritePointer (c);
            auto* p = padBuffer.getWritePointer (c);
            w = padWritePos;
            for (int i = 0; i < numSamples; ++i)
            {
                p[w] = d[i];
                int r = w - padDelay; if (r < 0) r += len;
                d[i] = p[r];
                if (++w == len) w = 0;
            }
        }
        padWritePos = w;
    }

    // --- self-healing ---------------------------------------------------------
    // A non-finite value inside a filter / oversampler state would feed itself forever
    // and the plug-in would stay silent until re-inserted: clear the block, reset the DSP.
    if (! alpha_safety::isClean (buffer.getArrayOfReadPointers(), numCh, numSamples))
    {
        for (int c = 0; c < numCh; ++c)
            buffer.clear (c, 0, numSamples);
        resetDsp();
        loudness.requestReset();
    }

    // --- output meters + loudness -------------------------------------------
    for (int c = 0; c < numCh; ++c)
        MeterData::storeMax (meters.outPeak[juce::jmin (c, 1)], buffer.getMagnitude (c, 0, numSamples));

    const float* lc[2] = { buffer.getReadPointer (0), buffer.getReadPointer (juce::jmin (1, numCh - 1)) };
    loudness.process (lc, juce::jmin (numCh, 2), numSamples);
}

void AlphaXClipProcessor::processChunk (float* const* channels, int numCh, int n)
{
    // per-sample control values at base rate
    float* c[numCtl];
    for (int k = 0; k < numCtl; ++k) c[k] = ctl.get() + k * chunkSize;
    for (int i = 0; i < n; ++i)
    {
        c[cIn][i] = sInGain.getNextValue();
        c[cThr][i] = sThresh.getNextValue();
        c[cOut][i] = sOutGain.getNextValue();
        c[cMix][i] = sMix.getNextValue();
        c[cSide][i] = sSide.getNextValue();
        c[cByp][i] = sBypass.getNextValue();
        c[cSoft][i] = sSoft.getNextValue();
        for (int b = 0; b < numBands; ++b)
            c[cB0 + b][i] = sBandDrive[b].getNextValue();
    }

    const bool delta = pDelta->load() > 0.5f;
    const bool msMode = numCh == 2 && pStereoMode->load() > 0.5f;
    const bool mb = pMbOn->load() > 0.5f;
    const bool mbFinal = pMbFinal->load() > 0.5f;
    const auto mainCurve = curves::get (juce::roundToInt (pMode->load()));
    curves::CurveFn bandCurve[numBands];
    bool bandOn[numBands];
    for (int b = 0; b < numBands; ++b)
    {
        const int m = juce::roundToInt (pBandMode[b]->load());
        bandOn[b] = m > 0;
        bandCurve[b] = curves::get (juce::jmax (0, m - 1));
    }

    const int stages = activeStages;
    const int factor = 1 << stages;
    juce::dsp::AudioBlock<float> block (channels, (size_t) numCh, (size_t) n);
    juce::dsp::AudioBlock<float> osBlock = block;
    juce::dsp::Oversampling<float>* os = stages > 0 ? oversamplers[activeFilter][stages - 1].get() : nullptr;
    if (os != nullptr)
        osBlock = os->processSamplesUp (block);

    float* d[maxChannels];
    for (int ch = 0; ch < numCh; ++ch) d[ch] = osBlock.getChannelPointer ((size_t) ch);

    const int osN = n * factor;
    float peakX = 0.0f, peakY = 0.0f;   // for gain reduction
    float frameIn = scopeIn, frameOut = scopeOut;

    // clip one (already driven) signal of channel/slot "slot"
    auto clipSignal = [&] (float v, int slot, int bi, float soft, float thr) noexcept -> float
    {
        const float u = v / thr;
        float y;
        if (! mb)
        {
            y = mainCurve (u, soft);
        }
        else
        {
            double bands[numBands];
            crossover[slot].process ((double) u, bands);
            float acc = 0.0f;
            for (int b = 0; b < numBands; ++b)
            {
                const float bv = (float) bands[b];
                if (bandOn[b])
                {
                    const float g = c[cB0 + b][bi];
                    acc += bandCurve[b] (bv * g, soft) / g;
                }
                else
                {
                    acc += bv;
                }
            }
            y = mbFinal ? mainCurve (acc, soft) : acc;
        }
        return y * thr;
    };

    for (int i = 0; i < osN; ++i)
    {
        const int bi = i >> stages;
        const float inG = c[cIn][bi], thr = c[cThr][bi], outG = c[cOut][bi];
        const float mix = delta ? 1.0f : c[cMix][bi];
        const float byp = c[cByp][bi], soft = c[cSoft][bi];

        float x[maxChannels], y[maxChannels];
        for (int ch = 0; ch < numCh; ++ch)
            x[ch] = d[ch][i] * inG;

        if (msMode)
        {
            const float side = c[cSide][bi];
            const float m = (x[0] + x[1]) * 0.5f;
            const float s = (x[0] - x[1]) * 0.5f * side;
            const float ym = clipSignal (m, 0, bi, soft, thr);
            const float ys = clipSignal (s, 1, bi, soft, thr) / side;
            y[0] = ym + ys;
            y[1] = ym - ys;
        }
        else
        {
            for (int ch = 0; ch < numCh; ++ch)
                y[ch] = clipSignal (x[ch], ch, bi, soft, thr);
        }

        for (int ch = 0; ch < numCh; ++ch)
        {
            const float dry = d[ch][i];
            const float ax = std::abs (x[ch]), ay = std::abs (y[ch]);
            peakX = juce::jmax (peakX, ax);
            peakY = juce::jmax (peakY, ay);
            frameIn = juce::jmax (frameIn, ax);
            frameOut = juce::jmax (frameOut, ay);

            const float wet = delta ? (y[ch] - x[ch]) * outG : y[ch] * outG;
            const float mixed = dry + (wet - dry) * mix;
            d[ch][i] = mixed + (dry - mixed) * byp;
        }

        if ((i & (factor - 1)) == factor - 1 && ++scopeCounter >= scopeSamplesPerFrame)
        {
            meters.scope.push ({ frameIn, frameOut });
            scopeCounter = 0;
            frameIn = frameOut = 0.0f;
        }
    }
    scopeIn = frameIn;
    scopeOut = frameOut;

    if (peakX > 1.0e-6f)
    {
        const float grDb = juce::jmax (0.0f, -20.0f * std::log10 (juce::jmax (peakY, 1.0e-9f) / peakX));
        MeterData::storeMax (meters.gainReductionDb, grDb);
    }

    if (os != nullptr)
        os->processSamplesDown (block);

    // DC blocker + ceiling at base rate (skipped when fully bypassed)
    const bool fullyBypassed = ! sBypass.isSmoothing() && sBypass.getTargetValue() >= 1.0f;
    if (! fullyBypassed)
    {
        const float ceil = fastDbToGain (pCeiling->load());
        for (int ch = 0; ch < numCh; ++ch)
        {
            float* p = channels[ch];
            float x1 = dcX1[ch], y1 = dcY1[ch];
            for (int i = 0; i < n; ++i)
            {
                const float in = p[i];
                const float out = in - x1 + dcCoeff * y1;
                x1 = in; y1 = out;
                const float byp = c[cByp][i];
                const float v = out + (in - out) * byp;
                p[i] = juce::jlimit (-ceil, ceil, v);
            }
            dcX1[ch] = x1; dcY1[ch] = y1;
        }
    }
}

//==============================================================================
juce::AudioProcessorParameter* AlphaXClipProcessor::getBypassParameter() const
{
    return apvts.getParameter (ids::bypass);
}

juce::AudioProcessorEditor* AlphaXClipProcessor::createEditor()
{
    return new AlphaXClipEditor (*this);
}

//==============================================================================
int AlphaXClipProcessor::getNumPrograms() { return juce::jmax (1, Presets::numFactoryPresets()); }
int AlphaXClipProcessor::getCurrentProgram() { return currentProgram; }
void AlphaXClipProcessor::setCurrentProgram (int index)
{
    if (juce::isPositiveAndBelow (index, Presets::numFactoryPresets()))
        loadFactoryPreset (index);
}
const juce::String AlphaXClipProcessor::getProgramName (int index) { return Presets::factoryPresetName (index); }

void AlphaXClipProcessor::loadFactoryPreset (int index)
{
    currentProgram = index;
    Presets::applyFactoryPreset (apvts, index);
    currentPresetName = Presets::factoryPresetName (index);
}

juce::File AlphaXClipProcessor::getUserPresetFolder()
{
    return juce::File::getSpecialLocation (juce::File::userDocumentsDirectory)
        .getChildFile ("Alpha XClip").getChildFile ("Presets");
}

bool AlphaXClipProcessor::saveUserPreset (const juce::String& name)
{
    auto folder = getUserPresetFolder();
    if (! folder.createDirectory()) return false;
    auto xml = Presets::parametersToXml (apvts);
    xml->setAttribute ("presetName", name);
    const auto file = folder.getChildFile (juce::File::createLegalFileName (name) + ".xclip");
    if (! xml->writeTo (file)) return false;
    currentPresetName = name;
    return true;
}

bool AlphaXClipProcessor::loadUserPreset (const juce::File& file)
{
    auto xml = juce::XmlDocument::parse (file);
    if (xml == nullptr) return false;
    Presets::applyXml (apvts, *xml);
    currentPresetName = xml->getStringAttribute ("presetName", file.getFileNameWithoutExtension());
    return true;
}

//==============================================================================
void AlphaXClipProcessor::switchToSlot (int slot)
{
    slot = juce::jlimit (0, 1, slot);
    if (slot == activeSlot) return;
    slots[activeSlot] = Presets::parametersTree (apvts);
    if (slots[slot].isValid())
        Presets::applyTree (apvts, slots[slot]);
    activeSlot = slot;
}

void AlphaXClipProcessor::copyActiveToOther()
{
    slots[1 - activeSlot] = Presets::parametersTree (apvts);
}

void AlphaXClipProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    state.setProperty ("presetName", currentPresetName, nullptr);
    state.setProperty ("uiScale", uiScale, nullptr);
    state.setProperty ("activeSlot", activeSlot, nullptr);
    state.removeChild (state.getChildWithName ("ABSlots"), nullptr);
    juce::ValueTree ab ("ABSlots");
    for (int s = 0; s < 2; ++s)
        if (slots[s].isValid())
        {
            auto t = slots[s].createCopy();
            t.setProperty ("slot", s, nullptr);
            ab.appendChild (t, nullptr);
        }
    state.appendChild (ab, nullptr);

    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, destData);
}

void AlphaXClipProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    auto xml = getXmlFromBinary (data, sizeInBytes);
    if (xml == nullptr || ! xml->hasTagName (apvts.state.getType()))
        return;

    auto tree = juce::ValueTree::fromXml (*xml);
    auto ab = tree.getChildWithName ("ABSlots");
    slots[0] = slots[1] = juce::ValueTree();
    for (auto child : ab)
    {
        const int s = (int) child.getProperty ("slot", 0);
        if (s == 0 || s == 1) slots[s] = child.createCopy();
    }
    tree.removeChild (ab, nullptr);

    currentPresetName = tree.getProperty ("presetName", "Default").toString();
    uiScale = juce::jlimit (0.6f, 2.0f, (float) (double) tree.getProperty ("uiScale", 1.0));
    activeSlot = juce::jlimit (0, 1, (int) tree.getProperty ("activeSlot", 0));
    apvts.replaceState (tree);

    // Push every stored value into its parameter explicitly. replaceState skips
    // parameters whose snapped value looks unchanged, which can leave a raw
    // in-between value (e.g. 0.29 on a switch) after a host restores a session.
    for (auto child : apvts.state)
        if (child.hasType ("PARAM"))
            if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (child.getProperty ("id").toString())))
                p->setValueNotifyingHost (p->convertTo0to1 ((float) (double) child.getProperty ("value")));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new AlphaXClipProcessor();
}
