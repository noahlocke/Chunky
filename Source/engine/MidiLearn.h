#pragma once
#include <array>
#include <atomic>
#include <juce_audio_basics/juce_audio_basics.h>
#include <juce_data_structures/juce_data_structures.h>

namespace chunky
{
/** Maps MIDI CC numbers to parameter indices. Thread-safe: the editor arms learn
    mode / reads mappings, the audio thread feeds incoming MIDI. No allocation or
    locking on the audio path.

    Flow: UI calls startLearning(paramIndex). The next CC seen by handleMidi()
    is bound to that parameter. Any CC bound to a parameter is returned from
    handleMidi() as a (paramIndex, normalisedValue) pair for the caller to apply. */
class MidiLearn
{
public:
    static constexpr int numCCs = 128;
    static constexpr int none = -1;

    MidiLearn();

    // UI side
    void startLearning (int paramIndex) noexcept;
    void cancelLearning() noexcept;
    int  getLearningParam() const noexcept          { return learning.load(); }
    bool isLearning() const noexcept                { return learning.load() != none; }
    void setLearnModeEnabled (bool on) noexcept;
    bool isLearnModeEnabled() const noexcept        { return learnMode.load(); }
    int  getCCForParam (int paramIndex) const noexcept;   // -1 if unmapped
    void clearParam (int paramIndex) noexcept;
    void clearAll() noexcept;
    void map (int cc, int paramIndex) noexcept;           // explicit mapping (also used by tests / state load)
    int  getChangeCounter() const noexcept          { return changeCounter.load(); }

    // Audio side. Returns true if the message drove a parameter.
    bool handleMidi (const juce::MidiMessage& m, int& paramIndexOut, float& normalisedOut) noexcept;

    // Persistence
    juce::ValueTree toValueTree() const;
    void fromValueTree (const juce::ValueTree&);

private:
    std::array<std::atomic<int>, numCCs> ccToParam;
    std::atomic<int> learning { none };
    std::atomic<bool> learnMode { false };
    std::atomic<int> changeCounter { 0 };
};
}
