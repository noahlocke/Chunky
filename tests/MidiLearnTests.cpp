#include "engine/MidiLearn.h"
#include "engine/DefaultMidiMap.h"
#include <cstdio>
#include <cstdlib>

static int failures = 0;
#define CHECK(c) do { if (! (c)) { std::printf ("FAIL line %d: %s\n", __LINE__, #c); ++failures; } } while (0)

int main()
{
    chunky::MidiLearn ml;
    int p = -1; float v = 0;

    // unmapped CC does nothing
    CHECK (! ml.handleMidi (juce::MidiMessage::controllerEvent (1, 74, 64), p, v));

    // learn: select param 5, next CC binds and also drives it
    ml.setLearnModeEnabled (true);
    ml.startLearning (5);
    CHECK (ml.isLearning());
    CHECK (ml.handleMidi (juce::MidiMessage::controllerEvent (1, 74, 127), p, v));
    CHECK (p == 5 && v == 1.0f);
    CHECK (! ml.isLearning());
    CHECK (ml.getCCForParam (5) == 74);

    // subsequent CC drives the param
    CHECK (ml.handleMidi (juce::MidiMessage::controllerEvent (3, 74, 0), p, v) && p == 5 && v == 0.0f);

    // one CC per param: re-learn param 5 on another CC frees the old one
    ml.startLearning (5);
    ml.handleMidi (juce::MidiMessage::controllerEvent (1, 20, 10), p, v);
    CHECK (ml.getCCForParam (5) == 20);
    CHECK (! ml.handleMidi (juce::MidiMessage::controllerEvent (1, 74, 10), p, v));

    // a CC steals from the previous param
    ml.startLearning (9);
    ml.handleMidi (juce::MidiMessage::controllerEvent (1, 20, 10), p, v);
    CHECK (ml.getCCForParam (9) == 20 && ml.getCCForParam (5) == -1);

    // non-CC messages ignored
    CHECK (! ml.handleMidi (juce::MidiMessage::noteOn (1, 60, 1.0f), p, v));

    // persistence round trip
    auto tree = ml.toValueTree();
    chunky::MidiLearn ml2;
    ml2.fromValueTree (tree);
    CHECK (ml2.getCCForParam (9) == 20);

    ml.clearParam (9);
    CHECK (ml.getCCForParam (9) == -1);

    // default map: unique CCs, every id is a real parameter, and mapping them drives the right parameter
    {
        chunky::MidiLearn dm;
        for (auto& d : chunky::defaultMidiMap) dm.map (d.cc, ids::indexOf (d.paramID));
        int seen = 0;
        for (auto& d : chunky::defaultMidiMap)
        {
            ++seen;
            CHECK (std::string (ids::all[ids::indexOf (d.paramID)].id) == d.paramID);
            CHECK (dm.getCCForParam (ids::indexOf (d.paramID)) == d.cc);
        }
        CHECK (seen == 14);
        int pp = -1; float vv = 0;
        CHECK (dm.handleMidi (juce::MidiMessage::controllerEvent (1, 20, 127), pp, vv) && pp == ids::indexOf ("speed") && vv == 1.0f);
    }

    std::printf (failures ? "%d FAILURES\n" : "All MidiLearn tests passed\n", failures);
    return failures ? 1 : 0;
}
