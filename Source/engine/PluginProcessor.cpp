#include "PluginProcessor.h"
#include "../ui/PluginEditor.h"

juce::AudioProcessorValueTreeState::ParameterLayout ChunkyProcessor::createLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;
    for (auto& d : ids::all)
        layout.add (std::make_unique<juce::AudioParameterFloat> (
            juce::ParameterID { d.id, 1 }, d.name,
            juce::NormalisableRange<float> (d.min, d.max), d.def));
    return layout;
}

ChunkyProcessor::ChunkyProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true)),
      apvts (*this, nullptr, "STATE", createLayout())
{
    for (int i = 0; i < ids::numParams; ++i)
        paramByIndex[i] = apvts.getParameter (ids::all[i].id);
}

bool ChunkyProcessor::isBusesLayoutSupported (const BusesLayout& l) const
{
    return l.getMainOutputChannelSet() == juce::AudioChannelSet::stereo();
}

void ChunkyProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;

    // MIDI controllers: learn + drive mapped parameters (sample engine comes in milestone 2)
    for (const auto meta : midi)
    {
        int p; float v;
        if (midiLearn.handleMidi (meta.getMessage(), p, v))
            if (auto* param = paramByIndex[p])
                param->setValueNotifyingHost (v);
    }

    // Milestone 1 skeleton: audio passes through untouched.
    juce::ignoreUnused (buffer);
}

void ChunkyProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    auto state = apvts.copyState();
    state.appendChild (midiLearn.toValueTree(), nullptr);
    if (auto xml = state.createXml())
        copyXmlToBinary (*xml, dest);
}

void ChunkyProcessor::setStateInformation (const void* data, int size)
{
    if (auto xml = getXmlFromBinary (data, size))
    {
        auto state = juce::ValueTree::fromXml (*xml);
        if (auto map = state.getChildWithName ("MIDIMAP"); map.isValid())
        {
            midiLearn.fromValueTree (map);
            state.removeChild (map, nullptr);
        }
        apvts.replaceState (state);
    }
}

juce::AudioProcessorEditor* ChunkyProcessor::createEditor() { return new ChunkyEditor (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new ChunkyProcessor(); }
