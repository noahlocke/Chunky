#pragma once
// The preset bank: 2 engines (JAMMI, CUBBI) x 5 banks (A-E) x 14 slots, plus one shared Buffer.
// Samples are published to the audio thread through atomic pointers; owners stay on the message thread.
#include "../dsp/Sampler.h"
#include <memory>

namespace chunky
{
class SlotStore
{
public:
    static constexpr int numEngines = 2, numBanks = 5, numSlots = 14, bufferSlot = 14;
    enum Engine { Jammi = 0, Cubbi = 1 };

    struct Slot
    {
        std::atomic<const dsp::SampleData*> sample { nullptr };
        dsp::AtomicSlotSettings settings;
        std::shared_ptr<dsp::SampleData> owner;     // message thread only
    };

    /** slot 14 (bufferSlot) is the shared Buffer regardless of engine/bank. */
    Slot& at (int engine, int bank, int slot) noexcept
    {
        if (slot >= bufferSlot) return buffer;
        return slots[clampi (engine, 0, numEngines - 1)][clampi (bank, 0, numBanks - 1)][clampi (slot, 0, numSlots - 1)];
    }
    const Slot& at (int e, int b, int s) const noexcept { return const_cast<SlotStore*> (this)->at (e, b, s); }

    /** Message thread. Replaces a slot's sample (old buffers are kept alive briefly for in-flight audio blocks). */
    void setSample (int e, int b, int s, std::shared_ptr<dsp::SampleData> data)
    {
        auto& slot = at (e, b, s);
        if (slot.owner) { retired.push_back (slot.owner); if (retired.size() > 16) retired.erase (retired.begin()); }
        slot.owner = std::move (data);
        slot.sample.store (slot.owner.get());
    }
    void erase (int e, int b, int s)
    {
        auto& slot = at (e, b, s);
        slot.sample.store (nullptr);
        if (slot.owner) { retired.push_back (slot.owner); slot.owner.reset(); }
        slot.settings.store ({});
    }
    bool hasSample (int e, int b, int s) const noexcept { return at (e, b, s).sample.load() != nullptr; }

private:
    static int clampi (int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
    Slot slots[numEngines][numBanks][numSlots];
    Slot buffer;
    std::vector<std::shared_ptr<dsp::SampleData>> retired;
};
}
