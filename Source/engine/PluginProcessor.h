#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "MidiLearn.h"
#include "ParameterIDs.h"
#include "../dsp/Sampler.h"
#include "../dsp/Recorder.h"
#include "../dsp/Effects.h"
#include "../dsp/Looper.h"
#include "../state/SlotStore.h"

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

    struct Selection { int engine, bank, slot; };
    Selection getSelection() const;
    void setSelection (int engine, int bank, int slot);     // message thread (UI)
    /** Message thread: decode a WAV into the currently selected slot. */
    bool loadSample (const juce::File&);
    juce::String getSelectedSampleName() const;

    /** For the UI: looper state (see chunky::dsp::Looper::State) and playhead 0..1. */
    std::atomic<int> looperState { 0 };
    std::atomic<float> looperPos { 0.0f };

    chunky::SlotStore store;
    juce::MidiKeyboardState keyboardState;
    juce::AudioProcessorValueTreeState apvts;
    chunky::MidiLearn midiLearn;

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void handleAsyncUpdate() override;   // message thread: selection changed / take finished
    float raw (const char* id) const { return apvts.getRawParameterValue (id)->load(); }
    void setParam (const char* id, float plainValue);
    static int cubbiSlotForNote (int note);

    juce::RangedAudioParameter* paramByIndex[ids::numParams] {};
    chunky::dsp::Sampler sampler;
    chunky::dsp::Recorder recorder;
    chunky::dsp::FxChain fx;
    chunky::dsp::Looper looper;
    bool prevLoopKey = false, prevPlayKey = false, eraseDone = false, wasPaused = false;
    int bothHeldSamples = 0;
    float lastLoopSpeed = 1.0f, speedAtPause = 1.0f;
    chunky::dsp::Compressor masterComp;
    juce::AudioBuffer<float> inputCopy;
    juce::AudioFormatManager audioFormats;
    juce::File slotFiles[chunky::SlotStore::numEngines][chunky::SlotStore::numBanks][chunky::SlotStore::numSlots + 1];

    std::atomic<int> lastSelKey { -1 };
    std::atomic<bool> loadPending { true };
    std::atomic<bool> takeReady { false }, autoStopped { false };
    bool wasRecording = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (ChunkyProcessor)
};
