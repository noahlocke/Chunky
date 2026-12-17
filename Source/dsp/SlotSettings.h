#pragma once
#include <atomic>

namespace chunky::dsp
{
/** Settings stored with every preset slot. Plain values; see AtomicSlotSettings for the shared form. */
struct SlotSettings
{
    float speed = 1.0f;      // negative = reverse
    float volume = 1.0f;     // 0..2 (0-200 %)
    float pan = 0.0f;        // -1..1
    float start = 0.0f;      // 0..1
    float end = 1.0f;        // 0..1
    float attack = 0.0f;     // 0..1 (squared -> up to 2 s)
    float decay = 0.3f;      // 0..1 (squared -> up to 4 s)
    bool  loop = true;
    bool  sustain = true;    // key hold
};

/** Lock-free shared form so the UI/message thread and audio thread can both touch a slot's settings. */
class AtomicSlotSettings
{
public:
    SlotSettings load() const noexcept
    {
        SlotSettings s;
        s.speed = speed.load (std::memory_order_relaxed);   s.volume = volume.load (std::memory_order_relaxed);
        s.pan = pan.load (std::memory_order_relaxed);       s.start = start.load (std::memory_order_relaxed);
        s.end = end.load (std::memory_order_relaxed);       s.attack = attack.load (std::memory_order_relaxed);
        s.decay = decay.load (std::memory_order_relaxed);   s.loop = loop.load (std::memory_order_relaxed);
        s.sustain = sustain.load (std::memory_order_relaxed);
        return s;
    }
    void store (const SlotSettings& s) noexcept
    {
        speed = s.speed; volume = s.volume; pan = s.pan; start = s.start; end = s.end;
        attack = s.attack; decay = s.decay; loop = s.loop; sustain = s.sustain;
    }

    std::atomic<float> speed { 1.0f }, volume { 1.0f }, pan { 0.0f }, start { 0.0f }, end { 1.0f },
                       attack { 0.0f }, decay { 0.3f };
    std::atomic<bool> loop { true }, sustain { true };
};
}
