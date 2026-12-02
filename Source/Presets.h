#pragma once

#include <juce_audio_processors/juce_audio_processors.h>

namespace Presets
{
int numFactoryPresets();
juce::String factoryPresetName (int index);
void applyFactoryPreset (juce::AudioProcessorValueTreeState& apvts, int index);

// parameter snapshots (only parameter values, no UI/state extras)
juce::ValueTree parametersTree (juce::AudioProcessorValueTreeState& apvts);
void applyTree (juce::AudioProcessorValueTreeState& apvts, const juce::ValueTree& tree);
std::unique_ptr<juce::XmlElement> parametersToXml (juce::AudioProcessorValueTreeState& apvts);
void applyXml (juce::AudioProcessorValueTreeState& apvts, const juce::XmlElement& xml);
}
