#pragma once
// Default CC assignments, so a hardware controller (or a DAW) that speaks the same CC numbers as the
// original instrument works with Chunky out of the box. The numbers come from the instrument's MIT-licensed
// open-source firmware (CHOMPI-Club/CHOMPI, TAPE 2.0). Any of them can be re-learned or cleared.
#include "ParameterIDs.h"

namespace chunky
{
struct DefaultCC { int cc; const char* paramID; };

inline const DefaultCC defaultMidiMap[] = {
    { 20, "speed" },     // encoder 1, page 1
    { 21, "start" },     // encoder 2, page 1
    { 22, "end" },       // encoder 3, page 1
    { 23, "delaySend" }, // encoder 4 (FX wand), page 1
    { 24, "loopSpeed" }, // encoder 5 (transport); the hardware ignores it unless the looper is playing
    { 25, "master" },    // encoder 6 (volume), page 1
    { 26, "playKey" },   // Play/Pause key (high above ~2/3, low below ~1/3)
    { 27, "loopKey" },   // Loop key
    { 28, "volume" },    // encoder 1, page 2 (sample volume)
    { 29, "attack" },    // encoder 2, page 2
    { 30, "decay" },     // encoder 3, page 2
    { 31, "tapeDrive" }, // encoder 4, page 2
    { 32, "inGain" },    // encoder 6, page 2
    { 33, "filter" },    // encoder 4, page 3
};
}
