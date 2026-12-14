// Offline test + benchmark tool for Alpha XClip (not part of the plugin)
#include "../Source/PluginProcessor.h"
#include "../Source/PluginEditor.h"
#include "AlphaSafetyTest.h"
#include <chrono>
#include <iostream>

using namespace xclip;

static int failures = 0;
#define CHECK(cond, msg) do { if (! (cond)) { ++failures; std::cout << "  FAIL: " << msg << "\n"; } else std::cout << "  ok:   " << msg << "\n"; } while (0)

static void setParam (AlphaXClipProcessor& p, const juce::String& id, float real)
{
    auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p.apvts.getParameter (id));
    rp->setValueNotifyingHost (rp->convertTo0to1 (real));
}

static std::unique_ptr<AlphaXClipProcessor> make (int ch = 2, double sr = 48000.0, int block = 512)
{
    auto p = std::make_unique<AlphaXClipProcessor>();
    juce::AudioProcessor::BusesLayout l;
    auto set = ch == 1 ? juce::AudioChannelSet::mono() : ch == 2 ? juce::AudioChannelSet::stereo() : juce::AudioChannelSet::discreteChannels (ch);
    l.inputBuses.add (set);
    l.outputBuses.add (set);
    if (! p->setBusesLayout (l)) std::cout << "layout rejected for " << ch << " channels\n";
    p->setPlayConfigDetails (ch, ch, sr, block);
    p->prepareToPlay (sr, block);
    return p;
}

static juce::AudioBuffer<float> sine (int ch, int n, float freq, float amp, double sr = 48000.0)
{
    juce::AudioBuffer<float> b (ch, n);
    for (int c = 0; c < ch; ++c)
        for (int i = 0; i < n; ++i)
            b.setSample (c, i, amp * (float) std::sin (2.0 * juce::MathConstants<double>::pi * freq * i / sr));
    return b;
}

static void run (AlphaXClipProcessor& p, juce::AudioBuffer<float>& buf, int block)
{
    juce::MidiBuffer m;
    for (int pos = 0; pos < buf.getNumSamples(); pos += block)
    {
        const int n = juce::jmin (block, buf.getNumSamples() - pos);
        juce::AudioBuffer<float> view (buf.getArrayOfWritePointers(), buf.getNumChannels(), pos, n);
        p.processBlock (view, m);
    }
}

static float peakOf (const juce::AudioBuffer<float>& b, int start)
{
    float pk = 0;
    for (int c = 0; c < b.getNumChannels(); ++c)
        pk = juce::jmax (pk, b.getMagnitude (c, start, b.getNumSamples() - start));
    return pk;
}

static float rmsOf (const juce::AudioBuffer<float>& b, int start)
{
    return b.getRMSLevel (0, start, b.getNumSamples() - start);
}

static bool finite (const juce::AudioBuffer<float>& b)
{
    for (int c = 0; c < b.getNumChannels(); ++c)
        for (int i = 0; i < b.getNumSamples(); ++i)
            if (! std::isfinite (b.getSample (c, i))) return false;
    return true;
}

static int impulsePeakIndex (AlphaXClipProcessor& p)
{
    juce::AudioBuffer<float> b (2, 8192);
    b.clear();
    b.setSample (0, 100, 0.25f);
    b.setSample (1, 100, 0.25f);
    run (p, b, 512);
    int idx = 0; float best = 0;
    for (int i = 0; i < b.getNumSamples(); ++i)
        if (std::abs (b.getSample (0, i)) > best) { best = std::abs (b.getSample (0, i)); idx = i; }
    return idx - 100;
}

int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI gui;
    const juce::String shotPath = argc > 1 ? argv[1] : "screenshot.png";

    std::cout << "== Transparency below threshold\n";
    {
        auto p = make();
        auto b = sine (2, 48000, 1000, 0.25f);
        const float inRms = rmsOf (b, 0);
        run (*p, b, 512);
        const float ratioDb = juce::Decibels::gainToDecibels (rmsOf (b, 4800) / inRms);
        CHECK (std::abs (ratioDb) < 0.05f, "-12 dBFS sine passes untouched (" << ratioDb << " dB)");
    }

    std::cout << "== Ceiling holds in every mode\n";
    for (int mode = 0; mode < numClipModes; ++mode)
    {
        auto p = make();
        setParam (*p, ids::mode, (float) mode);
        setParam (*p, ids::input, 18.0f);
        setParam (*p, ids::softness, 70.0f);
        auto b = sine (2, 48000, 220, 0.9f);
        run (*p, b, 512);
        const float pk = juce::Decibels::gainToDecibels (peakOf (b, 4800));
        CHECK (finite (b) && pk <= -0.1f + 0.001f, clipModeName (mode) << " peak " << pk << " dBFS");
    }

    std::cout << "== Multiband split sums flat (bands off, final clip off)\n";
    {
        float worst = 0;
        for (float f : { 40.0f, 120.0f, 400.0f, 1000.0f, 3000.0f, 6000.0f, 12000.0f })
        {
            auto p = make();
            setParam (*p, ids::mbOn, 1);
            setParam (*p, ids::mbFinal, 0);
            for (int b = 0; b < numBands; ++b) setParam (*p, ids::bandMode (b), 0);
            auto b = sine (2, 48000, f, 0.1f);
            const float in = rmsOf (b, 9600);
            run (*p, b, 512);
            worst = juce::jmax (worst, std::abs (juce::Decibels::gainToDecibels (rmsOf (b, 9600) / in)));
        }
        CHECK (worst < 0.1f, "max deviation " << worst << " dB");
    }

    std::cout << "== Latency reporting\n";
    for (int filt = 0; filt < 2; ++filt)
        for (int os = 0; os <= 5; ++os)
        {
            auto p = make();
            setParam (*p, ids::osFilter, (float) filt);
            setParam (*p, ids::osRealtime, (float) os);
            p->prepareToPlay (48000, 512);
            const int measured = impulsePeakIndex (*p);
            const int reported = p->getLatencySamples();
            CHECK (std::abs (measured - reported) <= (filt == 0 ? 0 : 3),
                   (filt ? "LowLat " : "Linear ") << (1 << os) << "x reported " << reported << " measured " << measured);
        }

    std::cout << "== Same latency realtime vs offline render\n";
    {
        auto p = make();
        setParam (*p, ids::osRealtime, 2);
        setParam (*p, ids::osRender, 5);
        p->prepareToPlay (48000, 512);
        const int rt = impulsePeakIndex (*p);
        p->setNonRealtime (true);
        const int off = impulsePeakIndex (*p);
        CHECK (rt == off && rt == p->getLatencySamples(), "realtime " << rt << " offline " << off << " reported " << p->getLatencySamples());
    }

    std::cout << "== Odd host block sizes give identical output\n";
    {
        auto ref = make();
        setParam (*ref, ids::input, 12); setParam (*ref, ids::mbOn, 1);
        auto a = sine (2, 30000, 330, 0.8f);
        run (*ref, a, 512);
        bool same = true;
        for (int bs : { 1, 37, 4096, 30000 })
        {
            auto p = make (2, 48000, bs);
            setParam (*p, ids::input, 12); setParam (*p, ids::mbOn, 1);
            auto b = sine (2, 30000, 330, 0.8f);
            run (*p, b, bs);
            for (int i = 0; i < 30000; ++i)
                if (std::abs (a.getSample (0, i) - b.getSample (0, i)) > 1.0e-4f) { same = false; break; }
        }
        CHECK (same, "block sizes 1 / 37 / 4096 / 30000");
    }

    std::cout << "== Mono, M/S, 6 channels, delta, bypass\n";
    {
        auto m = make (1);
        auto b = sine (1, 48000, 100, 0.9f);
        setParam (*m, ids::input, 12);
        run (*m, b, 256);
        CHECK (finite (b) && peakOf (b, 4800) <= 0.99f, "mono");

        auto s = make (2);
        setParam (*s, ids::stereoMode, 1); setParam (*s, ids::sideDrive, 6); setParam (*s, ids::input, 10);
        auto b2 = sine (2, 48000, 100, 0.9f);
        run (*s, b2, 256);
        CHECK (finite (b2) && peakOf (b2, 4800) <= 0.99f, "mid/side");

        auto six = make (6);
        auto b6 = sine (6, 48000, 100, 0.9f);
        setParam (*six, ids::input, 12);
        run (*six, b6, 256);
        CHECK (finite (b6) && peakOf (b6, 4800) <= 0.99f, "6 channels (surround in video editors)");

        auto d = make();
        setParam (*d, ids::delta, 1);
        auto bd = sine (2, 48000, 1000, 0.25f);
        run (*d, bd, 512);
        CHECK (peakOf (bd, 4800) < 1.0e-3f, "delta is silent when nothing is clipped");

        auto by = make();
        setParam (*by, ids::bypass, 1); setParam (*by, ids::input, 24);
        auto bb = sine (2, 48000, 1000, 0.5f);
        run (*by, bb, 512);
        CHECK (std::abs (juce::Decibels::gainToDecibels (rmsOf (bb, 4800) / (0.5f / std::sqrt (2.0f)))) < 0.05f, "bypass is transparent");
    }

    std::cout << "== State save / restore (host session recall)\n";
    {
        auto p = make();
        juce::Random rng (99);
        auto params = p->getParameters();
        std::vector<float> expected;
        for (auto* prm : params) prm->setValueNotifyingHost (rng.nextFloat());
        for (auto* prm : params) expected.push_back (prm->getValue());
        juce::MemoryBlock mb;
        p->getStateInformation (mb);
        for (auto* prm : params) prm->setValueNotifyingHost (rng.nextFloat());
        p->setStateInformation (mb.getData(), (int) mb.getSize());
        bool ok = true;
        for (int i = 0; i < params.size(); ++i)
        {
            auto* rp = dynamic_cast<juce::RangedAudioParameter*> (params[i]);
            const float want = rp->convertTo0to1 (rp->convertFrom0to1 (expected[(size_t) i]));
            if (std::abs (params[i]->getValue() - want) > 0.01f)
            {
                ok = false;
                std::cout << "    " << rp->getParameterID() << " got " << params[i]->getValue() << " want " << want << "\n";
            }
        }
        CHECK (ok, "all " << params.size() << " parameters restored exactly");
    }

    std::cout << "== Loudness meter (EBU R128)\n";
    {
        auto p = make();
        setParam (*p, ids::ceiling, 0);
        auto b = sine (2, 48000 * 5, 1000, 0.1f);
        run (*p, b, 512);
        const float i = p->getLoudness().getIntegrated();
        const float m = p->getLoudness().getMomentary();
        CHECK (std::abs (i - (-20.0f)) < 0.2f && std::abs (m - (-20.0f)) < 0.2f,
               "1 kHz -20 dBFS stereo -> I " << i << " M " << m << " LUFS (expected -20.0, EBU 3341)");
    }

    std::cout << "== DSP CPU load (48 kHz stereo, % of one core in realtime)\n";
    struct Cfg { const char* name; int os; bool mb; bool ms; int filt; };
    const Cfg cfgs[] = {
        { "1x", 0, false, false, 0 }, { "4x (default)", 2, false, false, 0 }, { "8x", 3, false, false, 0 },
        { "16x", 4, false, false, 0 }, { "32x", 5, false, false, 0 }, { "4x multiband", 2, true, false, 0 },
        { "8x multiband + M/S", 3, true, true, 0 }, { "32x multiband", 5, true, false, 0 }, { "4x low latency", 2, false, false, 1 },
    };
    for (auto& c : cfgs)
    {
        auto p = make (2, 48000, 512);
        setParam (*p, ids::osRealtime, (float) c.os);
        setParam (*p, ids::osFilter, (float) c.filt);
        setParam (*p, ids::mbOn, c.mb ? 1.0f : 0.0f);
        setParam (*p, ids::stereoMode, c.ms ? 1.0f : 0.0f);
        setParam (*p, ids::input, 9.0f);
        p->prepareToPlay (48000, 512);
        const int seconds = 10;
        auto b = sine (2, 48000 * seconds, 97, 0.8f);
        auto t0 = std::chrono::steady_clock::now();
        run (*p, b, 512);
        const double el = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
        std::cout << "  " << c.name << ": " << juce::String (100.0 * el / seconds, 2) << " %\n";
    }

    std::cout << "== Recovery from NaN / Inf (the plug-in must not stay silent)\n";
    {
        for (int block : { 64, 512 })
        {
            AlphaXClipProcessor ref, p;
            const auto clean = alpha_safety_test::runCleanReference (ref, 48000, block, 2);
            const auto r = alpha_safety_test::runPoisonTest (p, 48000, block, 2);
            CHECK (r.finite, "output stays finite after a NaN/Inf input block (block " << block << ")");
            CHECK (alpha_safety_test::backToNormal (r, clean), "level back to normal after a NaN/Inf input block (block "
                   << block << ", after " << r.peakAfter << ", clean run " << clean.peakAfter << ")");
        }
        {
            AlphaXClipProcessor ref, p;
            const auto clean = alpha_safety_test::runCleanReference (ref, 48000, 256, 2);
            const auto r = alpha_safety_test::runPoisonTest (p, 48000, 256, 2, nullptr, [&p] { p.debugPoisonDspState(); });
            CHECK (r.finite, "output stays finite with a NaN inside the DSP state");
            CHECK (alpha_safety_test::backToNormal (r, clean), "level back to normal after a NaN inside the DSP state (after "
                   << r.peakAfter << ", clean run " << clean.peakAfter << ")");
        }
    }

    std::cout << "== GUI\n";
    {
        auto p = make();
        setParam (*p, ids::input, 6);
        setParam (*p, ids::threshold, -2);
        std::unique_ptr<juce::AudioProcessorEditor> ed (p->createEditor());
        auto* e = dynamic_cast<AlphaXClipEditor*> (ed.get());
        e->setVisible (true);

        // feed some audio so displays have content
        juce::Random rng (3);
        for (int k = 0; k < 360; ++k)
        {
            const float env = 0.12f + 0.9f * std::exp (-(float) (k % 16) / 2.5f) + 0.1f * rng.nextFloat();
            auto b = sine (2, 512, 55.0f + 30.0f * (float) (k % 3), env);
            run (*p, b, 512);
            if (k % 4 == 0) e->tickForTesting (16.0);
        }
        e->tickForTesting (300.0);

        auto t0 = std::chrono::steady_clock::now();
        auto first = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
        const double firstMs = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count();

        const int frames = 120;
        t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < frames; ++k)
        {
            auto b = sine (2, 800, 80.0f, 0.9f);
            run (*p, b, 800);
            e->tickForTesting (16.7);
            // what the OS repaints each frame: the dirty displays over the cached background
            for (auto* c : e->getChildren())
                if (dynamic_cast<ScopeDisplay*> (c) || dynamic_cast<GainReductionMeter*> (c)
                    || dynamic_cast<PeakMeters*> (c) || dynamic_cast<LoudnessReadout*> (c))
                {
                    juce::Image img (juce::Image::ARGB, c->getWidth(), c->getHeight(), true);
                    juce::Graphics g (img);
                    e->paintEntireComponent (g, false);   // worst case: whole editor, cached background
                    break;
                }
        }
        const double perFrame = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / frames;

        t0 = std::chrono::steady_clock::now();
        for (int k = 0; k < frames; ++k)
        {
            e->tickForTesting (16.7);
            for (auto* c : e->getChildren())
                if (dynamic_cast<ScopeDisplay*> (c) || dynamic_cast<GainReductionMeter*> (c) || dynamic_cast<PeakMeters*> (c) || dynamic_cast<LoudnessReadout*> (c))
                {
                    juce::Image img (juce::Image::ARGB, c->getWidth(), c->getHeight(), true);
                    juce::Graphics g (img);
                    c->paintEntireComponent (g, false);
                }
        }
        const double displaysOnly = std::chrono::duration<double, std::milli> (std::chrono::steady_clock::now() - t0).count() / frames;

        std::cout << "  first paint (builds cached background): " << juce::String (firstMs, 2) << " ms\n";
        std::cout << "  full-window repaint with cache:          " << juce::String (perFrame, 2) << " ms\n";
        std::cout << "  per-frame repaint of live displays:       " << juce::String (displaysOnly, 3) << " ms  (budget 16.7 ms)\n";
        CHECK (displaysOnly < 4.0, "live display repaint well within a 60 fps frame");

        for (float s : { 1.0f })
        {
            auto shot = e->createComponentSnapshot (e->getLocalBounds(), true, 2.0f * s);
            juce::File out (shotPath);
            out.deleteFile();
            juce::FileOutputStream os (out);
            juce::PNGImageFormat().writeImageToStream (shot, os);
            std::cout << "  screenshot -> " << out.getFullPathName() << "\n";
        }
        ed.reset();
    }

    std::cout << (failures == 0 ? "\nALL TESTS PASSED\n" : "\nSOME TESTS FAILED\n");
    return failures == 0 ? 0 : 1;
}
