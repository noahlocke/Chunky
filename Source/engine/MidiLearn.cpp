#include "MidiLearn.h"

namespace chunky
{
MidiLearn::MidiLearn() { for (auto& c : ccToParam) c.store (none); }

void MidiLearn::startLearning (int p) noexcept { learning.store (p); ++changeCounter; }
void MidiLearn::cancelLearning() noexcept      { learning.store (none); ++changeCounter; }

void MidiLearn::setLearnModeEnabled (bool on) noexcept
{
    learnMode.store (on);
    if (! on) learning.store (none);
    ++changeCounter;
}

int MidiLearn::getCCForParam (int p) const noexcept
{
    for (int cc = 0; cc < numCCs; ++cc)
        if (ccToParam[(size_t) cc].load() == p) return cc;
    return none;
}

void MidiLearn::clearParam (int p) noexcept
{
    for (auto& c : ccToParam) if (c.load() == p) c.store (none);
    ++changeCounter;
}

void MidiLearn::clearAll() noexcept
{
    for (auto& c : ccToParam) c.store (none);
    ++changeCounter;
}

void MidiLearn::map (int cc, int p) noexcept
{
    if (cc < 0 || cc >= numCCs) return;
    clearParam (p);                       // one CC per parameter
    ccToParam[(size_t) cc].store (p);     // a CC drives one parameter (re-learn steals it)
    ++changeCounter;
}

bool MidiLearn::handleMidi (const juce::MidiMessage& m, int& paramOut, float& valueOut) noexcept
{
    if (! m.isController()) return false;
    const int cc = m.getControllerNumber();
    if (cc < 0 || cc >= numCCs) return false;

    const int target = learning.load();
    if (target != none)
    {
        map (cc, target);
        learning.store (none);
        ++changeCounter;
    }

    const int p = ccToParam[(size_t) cc].load();
    if (p == none) return false;
    paramOut = p;
    valueOut = (float) m.getControllerValue() / 127.0f;
    return true;
}

juce::ValueTree MidiLearn::toValueTree() const
{
    juce::ValueTree t ("MIDIMAP");
    for (int cc = 0; cc < numCCs; ++cc)
    {
        const int p = ccToParam[(size_t) cc].load();
        if (p != none)
        {
            juce::ValueTree e ("MAP");
            e.setProperty ("cc", cc, nullptr);
            e.setProperty ("param", p, nullptr);
            t.appendChild (e, nullptr);
        }
    }
    return t;
}

void MidiLearn::fromValueTree (const juce::ValueTree& t)
{
    clearAll();
    for (auto e : t)
        map ((int) e["cc"], (int) e["param"]);
}
}
