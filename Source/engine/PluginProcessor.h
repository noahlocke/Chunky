#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "MidiLearn.h"
#include "ParameterIDs.h"
#include "../dsp/Sampler.h"
#include "../dsp/Recorder.h"

class ChunkyProcessor : public juce::AudioProcessor, private juce::AsyncUpdater
{
public:
    ChunkyProcessor();
    ~ChunkyProcessor() override { cancelPendingUpdate(); }

    void prepareToPlay (double, int) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout&) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Chunky"; }
    bool acceptsMidi() const override  { return true; }
    bool producesMidi() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }
    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override;
    void setStateInformation (const void*, int) override;

    /** Message-thread: decode a WAV and hand it to the audio thread. */
    bool loadSample (const juce::File&);
    juce::String getSampleName() const { return sampleFile.getFileName(); }

    juce::MidiKeyboardState keyboardState;
    juce::AudioProcessorValueTreeState apvts;
    chunky::MidiLearn midiLearn;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    juce::RangedAudioParameter* paramByIndex[ids::numParams] {};
    float raw (const char* id) const { return apvts.getRawParameterValue (id)->load(); }

    void handleAsyncUpdate() override;   // message thread: turn a finished take into the current sample
    void publish (std::shared_ptr<chunky::dsp::SampleData>);

    chunky::dsp::Recorder recorder;
    juce::AudioBuffer<float> inputCopy;
    bool wasRecording = false;
    std::atomic<bool> autoStopped { false };

    chunky::dsp::Sampler sampler;
    std::atomic<const chunky::dsp::SampleData*> currentSample { nullptr };
    std::vector<std::shared_ptr<chunky::dsp::SampleData>> keepAlive;   // message thread only
    juce::File sampleFile;
    juce::AudioFormatManager formats;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChunkyProcessor)
};
