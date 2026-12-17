#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../engine/PluginProcessor.h"
#include "MappableKnob.h"

class ChunkyEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ChunkyEditor (ChunkyProcessor&);
    ~ChunkyEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void timerCallback() override;

    ChunkyProcessor& proc;
    juce::ToggleButton learnButton { "MIDI Learn" };
    juce::TextButton clearAllButton { "Clear all maps" };
    juce::Label status;
    juce::OwnedArray<MappableKnob> knobs;
    int lastChange = -1;
};
