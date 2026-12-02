#include "Presets.h"
#include "PluginProcessor.h"

namespace
{
struct Setting { const char* id; float value; };   // value in real units / choice index

struct FactoryPreset
{
    const char* name;
    std::vector<Setting> settings;
};

// Choice indices: mode 0 Smooth 1 Crisp 2 Tube 3 Tape 4 Germanium 5 Silicon 6 Broken 7 Amp
// band modes are +1 (0 = Off). Oversampling: 0 1x 1 2x 2 4x 3 8x 4 16x 5 32x
const std::vector<FactoryPreset>& factory()
{
    static const std::vector<FactoryPreset> list = {
        { "Default", {} },
        { "Master | Transparent Loud", { { "mode", 0 }, { "softness", 25 }, { "input", 4 }, { "osRealtime", 3 }, { "osRender", 5 } } },
        { "Master | Crisp Edge", { { "mode", 1 }, { "input", 3 }, { "osRealtime", 3 }, { "osRender", 5 } } },
        { "Master | Multiband Glue", { { "mbOn", 1 }, { "input", 3 }, { "softness", 35 },
                                        { "band1Mode", 4 }, { "band2Mode", 1 }, { "band3Mode", 1 }, { "band4Mode", 2 },
                                        { "band1Drive", 1.5f }, { "band4Drive", -1.5f }, { "osRealtime", 3 } } },
        { "Master | Wide M/S", { { "stereoMode", 1 }, { "sideDrive", -4 }, { "input", 3 }, { "softness", 30 }, { "osRealtime", 3 } } },
        { "Drum Bus | Punch", { { "mode", 1 }, { "input", 6 }, { "softness", 10 } } },
        { "Drum Bus | Tape Squash", { { "mode", 3 }, { "input", 8 }, { "softness", 60 }, { "threshold", -6 }, { "autoGain", 1 } } },
        { "808 | Tube Warmth", { { "mode", 2 }, { "input", 6 }, { "softness", 60 } } },
        { "Bass | Germanium Grit", { { "mode", 4 }, { "input", 8 }, { "softness", 55 }, { "mix", 70 } } },
        { "Vocal | Silicon Presence", { { "mode", 5 }, { "input", 4 }, { "softness", 40 }, { "mix", 60 } } },
        { "Guitar | Amp Crunch", { { "mode", 7 }, { "input", 4 }, { "softness", 50 }, { "mix", 80 } } },
        { "FX | Broken Speaker", { { "mode", 6 }, { "input", 10 }, { "softness", 30 } } },
        { "Video | Dialogue Safe", { { "mode", 0 }, { "softness", 45 }, { "input", 2 }, { "ceiling", -1 } } },
        { "Video | Broadcast Ceiling", { { "mode", 1 }, { "ceiling", -1 }, { "osRealtime", 3 } } },
        { "Low Latency | Live", { { "mode", 0 }, { "softness", 30 }, { "osRealtime", 1 }, { "osFilter", 1 } } },
    };
    return list;
}

void setReal (juce::AudioProcessorValueTreeState& apvts, const juce::String& id, float value)
{
    if (auto* p = dynamic_cast<juce::RangedAudioParameter*> (apvts.getParameter (id)))
        p->setValueNotifyingHost (p->convertTo0to1 (value));
}
} // namespace

namespace Presets
{
int numFactoryPresets() { return (int) factory().size(); }

juce::String factoryPresetName (int index)
{
    return juce::isPositiveAndBelow (index, numFactoryPresets()) ? juce::String (factory()[(size_t) index].name) : juce::String();
}

void applyFactoryPreset (juce::AudioProcessorValueTreeState& apvts, int index)
{
    if (! juce::isPositiveAndBelow (index, numFactoryPresets())) return;

    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->getParameterID() != xclip::ids::bypass)
                rp->setValueNotifyingHost (rp->getDefaultValue());

    for (const auto& s : factory()[(size_t) index].settings)
        setReal (apvts, s.id, s.value);
}

juce::ValueTree parametersTree (juce::AudioProcessorValueTreeState& apvts)
{
    juce::ValueTree t ("Params");
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            t.setProperty (rp->getParameterID(), rp->getValue(), nullptr);
    return t;
}

void applyTree (juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& tree)
{
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (tree.hasProperty (rp->getParameterID()) && rp->getParameterID() != xclip::ids::bypass)
                rp->setValueNotifyingHost ((float) (double) tree.getProperty (rp->getParameterID()));
}

std::unique_ptr<juce::XmlElement> parametersToXml (juce::AudioProcessorValueTreeState& apvts)
{
    auto xml = std::make_unique<juce::XmlElement> ("AlphaXClipPreset");
    xml->setAttribute ("version", 1);
    for (auto* p : apvts.processor.getParameters())
        if (auto* rp = dynamic_cast<juce::RangedAudioParameter*> (p))
            if (rp->getParameterID() != xclip::ids::bypass)
            {
                auto* e = xml->createNewChildElement ("Param");
                e->setAttribute ("id", rp->getParameterID());
                e->setAttribute ("value", (double) rp->convertFrom0to1 (rp->getValue()));
            }
    return xml;
}

void applyXml (juce::AudioProcessorValueTreeState& apvts, const juce::XmlElement& xml)
{
    for (auto* e : xml.getChildWithTagNameIterator ("Param"))
        setReal (apvts, e->getStringAttribute ("id"), (float) e->getDoubleAttribute ("value"));
}
} // namespace Presets
