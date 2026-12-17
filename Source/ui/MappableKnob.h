#pragma once
#include <juce_audio_processors/juce_audio_processors.h>
#include "../engine/MidiLearn.h"

/** A rotary knob that takes part in MIDI learn.
    - Learn mode on: clicking selects the knob (it pulses); the next CC maps to it.
    - Right-click: "Clear MIDI mapping" / "MIDI learn this".
    - Double-click: reset to default (normal mode).
    A small badge under the knob shows the mapped CC. */
class MappableKnob : public juce::Component, private juce::Timer
{
public:
    MappableKnob (juce::AudioProcessorValueTreeState& apvts, const juce::String& paramID,
                  const juce::String& label, chunky::MidiLearn& ml, int paramIndex)
        : midi (ml), index (paramIndex), name (label)
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        slider.setDoubleClickReturnValue (true, 0.0);
        slider.setPopupMenuEnabled (false);
        slider.addMouseListener (this, false);   // so right-click on the slider reaches us
        addAndMakeVisible (slider);
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, paramID, slider);
        slider.setDoubleClickReturnValue (true, (double) apvts.getParameter (paramID)->convertFrom0to1 (apvts.getParameter (paramID)->getDefaultValue()));
        startTimerHz (20);
    }

    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (32).reduced (4)); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        const bool learnMode = midi.isLearnModeEnabled();
        const bool armed = midi.getLearningParam() == index;
        const int cc = midi.getCCForParam (index);

        if (learnMode)
        {
            g.setColour (armed ? juce::Colours::orange.withAlpha (0.25f + 0.2f * pulse)
                               : juce::Colours::white.withAlpha (0.05f));
            g.fillRoundedRectangle (b.toFloat().reduced (2), 6.0f);
            g.setColour (armed ? juce::Colours::orange : juce::Colours::grey);
            g.drawRoundedRectangle (b.toFloat().reduced (2), 6.0f, armed ? 2.0f : 1.0f);
        }

        g.setColour (juce::Colours::white);
        g.setFont (12.0f);
        g.drawText (name, b.removeFromBottom (16), juce::Justification::centred);

        auto badge = b.removeFromBottom (16);
        g.setFont (11.0f);
        if (armed)      { g.setColour (juce::Colours::orange); g.drawText ("move a CC...", badge, juce::Justification::centred); }
        else if (cc >= 0) { g.setColour (juce::Colours::lightgreen); g.drawText ("CC " + juce::String (cc), badge, juce::Justification::centred); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu())            { showMenu(); return; }
        if (midi.isLearnModeEnabled())       midi.startLearning (index);
    }

private:
    void showMenu()
    {
        juce::PopupMenu m;
        m.addItem (1, "MIDI learn this knob");
        m.addItem (2, "Clear MIDI mapping", midi.getCCForParam (index) >= 0);
        m.showMenuAsync ({}, [this, safe = juce::Component::SafePointer<MappableKnob> (this)] (int r)
        {
            if (safe == nullptr) return;
            if (r == 1) { midi.setLearnModeEnabled (true); midi.startLearning (index); }
            if (r == 2) midi.clearParam (index);
        });
    }

    void timerCallback() override
    {
        // In learn mode the knob (not the slider) receives clicks, so dragging never changes values.
        slider.setInterceptsMouseClicks (! midi.isLearnModeEnabled(), false);
        pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.008f);
        const int c = midi.getChangeCounter();
        if (c != lastChange || midi.getLearningParam() == index) { lastChange = c; repaint(); }
    }

    chunky::MidiLearn& midi;
    int index;
    juce::String name;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    int lastChange = -1;
    float pulse = 0.f;
};
