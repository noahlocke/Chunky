#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Every automatable control in Chunky. All of them are MIDI-mappable.
namespace ids
{
    struct Def { const char* id; const char* name; float min, max, def; };

    inline const Def all[] = {
        // Sampler
        { "speed",      "Speed",        -2.0f,  2.0f,   1.0f },
        { "pitch",      "Pitch (st)",  -24.0f, 24.0f,   0.0f },
        { "volume",     "Sample Vol",    0.0f,  1.0f,   0.8f },
        { "pan",        "Pan",          -1.0f,  1.0f,   0.0f },
        { "start",      "Start",         0.0f,  1.0f,   0.0f },
        { "end",        "End",           0.0f,  1.0f,   1.0f },
        { "attack",     "Attack",        0.0f,  1.0f,   0.0f },
        { "release",    "Release",       0.0f,  1.0f,   0.2f },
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
        { "loop",       "Loop",          0.0f,  1.0f,   0.0f },
        { "sustain",    "Sustain",       0.0f,  1.0f,   1.0f },
        { "record",     "Record",        0.0f,  1.0f,   0.0f },
        { "resample",   "Re-Sample",     0.0f,  1.0f,   0.0f },
        { "padMode",    "Pad Mode",      0.0f,  1.0f,   0.0f },
    };
    inline constexpr int numParams = (int) (sizeof (all) / sizeof (all[0]));
}
