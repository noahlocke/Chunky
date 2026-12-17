#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../engine/PluginProcessor.h"
#include "MappableKnob.h"

/** Chunky's own hardware-style knob look (original design). */
struct ChunkyLookAndFeel : public juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider&) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (4.0f);
        const float d = juce::jmin (b.getWidth(), b.getHeight());
        auto c = b.withSizeKeepingCentre (d, d);
        const float angle = startAngle + pos * (endAngle - startAngle);
        g.setColour (juce::Colour (0x66000000));
        g.fillEllipse (c.translated (0, d * 0.04f));
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xfff2c14e), c.getX(), c.getY(),
                                                 juce::Colour (0xffd9902f), c.getRight(), c.getBottom(), false));
        g.fillEllipse (c);
        g.setColour (juce::Colour (0xff2a1d10));
        g.drawEllipse (c, 2.0f);
        juce::Path tick;
        tick.addRoundedRectangle (-d * 0.03f, -d * 0.45f, d * 0.06f, d * 0.22f, d * 0.02f);
        g.fillPath (tick, juce::AffineTransform::rotation (angle).translated (c.getCentreX(), c.getCentreY()));
    }
};

class ChunkyEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit ChunkyEditor (ChunkyProcessor&);
    void loadFile (const juce::File&);
    ~ChunkyEditor() override { setLookAndFeel (nullptr); }
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;

    ChunkyProcessor& proc;
    juce::ToggleButton learnButton { "MIDI Learn" };
    juce::TextButton clearAllButton { "Clear all maps" };
    ChunkyLookAndFeel lnf;
    juce::TextButton performTab { "Perform" }, editTab { "Edit" };
    juce::ToggleButton shiftButton { "Shift" };
    bool performView = true;
    void updateView();
    static int indexOf (const char* id);
    juce::TextButton loadButton { "Load WAV..." };
    juce::Label sampleLabel;
    juce::MidiKeyboardComponent keyboard;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::Label status;
    juce::OwnedArray<MappableKnob> knobs;
    int lastChange = -1;
};
