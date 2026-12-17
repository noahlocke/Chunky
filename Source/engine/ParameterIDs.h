#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include <string_view>

// Every automatable control in Chunky. All of them are MIDI-mappable.
namespace ids
{
    struct Def { const char* id; const char* name; float min, max, def; float step = 0.0f; };

    inline const Def all[] = {
        // Sampler
        { "speed",      "Speed",        -2.0f,  2.0f,   1.0f },
        { "volume",     "Sample Vol",    0.0f,  2.0f,   1.0f },
        { "pan",        "Pan",          -1.0f,  1.0f,   0.0f },
        { "start",      "Start",         0.0f,  1.0f,   0.0f },
        { "end",        "End",           0.0f,  1.0f,   1.0f },
        { "attack",     "Attack",        0.0f,  1.0f,   0.0f },
        { "decay",      "Decay",         0.0f,  1.0f,   0.3f },
        // Multi-FX
        { "delaySend",  "Delay/Reverb",  0.0f,  1.0f,   0.0f },
        { "delayTime",  "Delay Time",    0.0f,  1.0f,   0.4f },
        { "tapeDrive",  "Tape Drive",    0.0f,  1.0f,   0.0f },
        { "wowFlutter", "Wow/Flutter",   0.0f,  1.0f,   0.0f },
        { "filter",     "Filter",       -1.0f,  1.0f,   0.0f },
        { "resonance",  "Resonance",     0.0f,  1.0f,   0.1f },
        // Looper
        { "loopSpeed",  "Loop Speed",   -2.0f,  2.0f,   1.0f },
        { "loopDecay",  "Loop Decay",    0.0f,  1.0f,   1.0f },
        // Master
        { "inGain",     "Input Gain",    0.0f,  2.0f,   1.0f },
        { "comp",       "Compressor",    0.0f,  1.0f,   0.0f },
        { "master",     "Master",        0.0f,  1.0f,   0.8f },
        // Switches (>= 0.5 is on); kept as floats so every control is MIDI-mappable
        { "loop",       "Loop",          0.0f,  1.0f,   1.0f },
        { "sustain",    "Sustain",       0.0f,  1.0f,   1.0f },
        { "record",     "Record",        0.0f,  1.0f,   0.0f },
        { "resample",   "Re-Sample",     0.0f,  1.0f,   0.0f },
        // Looper keys (momentary: a 0 -> 1 edge is a key press, so a CC or the on-screen pad both work)
        { "loopKey",    "Loop Key",      0.0f,  1.0f,   0.0f },
        { "playKey",    "Play/Pause Key",0.0f,  1.0f,   0.0f },
        { "shiftHeld",  "Shift Held",    0.0f,  1.0f,   0.0f },
        { "fxPost",     "FX Post-Looper",0.0f,  1.0f,   0.0f },
        // Mode / options
        { "recMode",    "Record Mode",   0.0f,  1.0f,   0.0f },
        { "recLatch",   "Record Latch",  0.0f,  1.0f,   0.0f },
        { "monitorRoute","Monitor Route",0.0f,  2.0f,   0.0f, 1.0f },
        // Preset selection (stepped, so a CC can pick engine / bank / slot)
        { "engine",     "Engine",        0.0f,  1.0f,   0.0f, 1.0f },
        { "bank",       "Bank",          0.0f,  4.0f,   0.0f, 1.0f },
        { "slot",       "Slot",          0.0f, 14.0f,  14.0f, 1.0f },
    };
    inline constexpr int numParams = (int) (sizeof (all) / sizeof (all[0]));

    inline int indexOf (const char* id)
    {
        for (int i = 0; i < numParams; ++i)
            if (std::string_view (all[i].id) == id) return i;
        return 0;
    }
}

// The nine controls that live inside each preset slot (they follow the selected slot).
inline const char* const slotParamIDs[] = { "speed", "volume", "pan", "start", "end", "attack", "decay", "loop", "sustain" };

