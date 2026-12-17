#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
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

    juce::Slider& getSlider() { return slider; }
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


/** A lit push-pad. With a parameter ID it toggles that (0/1) parameter and takes part in MIDI learn;
    with an empty ID it is a plain UI toggle (e.g. Shift). */
class MappableToggle : public juce::Component, private juce::Timer
{
public:
    std::function<void (bool)> onChange;
    bool momentary = false;                          // press = 1, release = 0 (looper keys)
    std::function<juce::Colour()> colourFn;           // optional: colour follows state
    std::function<bool()> litFn;                      // optional: lit state (default: parameter value)

    MappableToggle (juce::AudioProcessorValueTreeState& a, const juce::String& paramID, const juce::String& label,
                    juce::Colour colour, chunky::MidiLearn& ml, int paramIndex)
        : apvts (a), id (paramID), text (label), col (colour), midi (ml), index (paramIndex)
    { startTimerHz (20); }

    bool isOn() const
    {
        if (id.isEmpty()) return plainState;
        return apvts.getRawParameterValue (id)->load() >= 0.5f;
    }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (3.0f);
        const bool on = litFn ? litFn() : isOn();
        const juce::Colour tint = colourFn ? colourFn() : col;
        const bool learn = midi.isLearnModeEnabled() && id.isNotEmpty();
        const bool armed = id.isNotEmpty() && midi.getLearningParam() == index;
        g.setColour (juce::Colour (0x88000000));
        g.fillRoundedRectangle (b.translated (0, 2), 8.0f);
        g.setColour (on ? tint : tint.withMultipliedBrightness (0.45f).withMultipliedSaturation (0.7f));
        g.fillRoundedRectangle (b, 8.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f));
        g.drawRoundedRectangle (b, 8.0f, 2.0f);
        if (learn || armed)
        {
            g.setColour (armed ? juce::Colours::orange : juce::Colours::white.withAlpha (0.6f));
            g.drawRoundedRectangle (b.reduced (-2), 10.0f, armed ? 3.0f : 1.5f);
        }
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.setFont (juce::FontOptions (juce::jmin (13.0f, b.getHeight() * 0.28f), juce::Font::bold));
        g.drawFittedText (text, b.reduced (3.0f, 0.0f).toNearestInt(), juce::Justification::centred, 2, 0.7f);
        const int cc = id.isNotEmpty() ? midi.getCCForParam (index) : -1;
        if (armed || cc >= 0)
        {
            g.setColour (armed ? juce::Colours::orange : juce::Colours::lightgreen);
            g.setFont (10.0f);
            g.drawText (armed ? "move a CC" : "CC " + juce::String (cc), getLocalBounds().removeFromBottom (13), juce::Justification::centred);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() && id.isNotEmpty())
        {
            juce::PopupMenu m;
            m.addItem (1, "MIDI learn this button");
            m.addItem (2, "Clear MIDI mapping", midi.getCCForParam (index) >= 0);
            m.showMenuAsync ({}, [this, safe = juce::Component::SafePointer<MappableToggle> (this)] (int r)
            {
                if (safe == nullptr) return;
                if (r == 1) { midi.setLearnModeEnabled (true); midi.startLearning (index); }
                if (r == 2) midi.clearParam (index);
            });
            return;
        }
        if (id.isNotEmpty() && midi.isLearnModeEnabled()) { midi.startLearning (index); return; }

        if (id.isEmpty()) plainState = ! plainState;
        else if (auto* p = apvts.getParameter (id)) { p->beginChangeGesture(); p->setValueNotifyingHost (momentary ? 1.0f : (isOn() ? 0.0f : 1.0f)); if (! momentary) p->endChangeGesture(); }
        if (onChange) onChange (isOn());
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        if (momentary && id.isNotEmpty())
            if (auto* p = apvts.getParameter (id)) { p->setValueNotifyingHost (0.0f); p->endChangeGesture(); }
        repaint();
    }

private:
    void timerCallback() override { repaint(); }

    juce::AudioProcessorValueTreeState& apvts;
    juce::String id, text;
    juce::Colour col;
    chunky::MidiLearn& midi;
    int index;
    bool plainState = false;
};
