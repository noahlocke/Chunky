#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../engine/PluginProcessor.h"
#include "MappableKnob.h"

class ChunkyEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit ChunkyEditor (ChunkyProcessor&);
    void loadFile (const juce::File&);
    ~ChunkyEditor() override = default;
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;

    ChunkyProcessor& proc;
    juce::ToggleButton learnButton { "MIDI Learn" };
    juce::TextButton clearAllButton { "Clear all maps" };
    juce::TextButton loadButton { "Load WAV..." };
    juce::Label sampleLabel;
    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label status;
    juce::OwnedArray<MappableKnob> knobs;
    int lastChange = -1;
};
