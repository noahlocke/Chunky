#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../engine/PluginProcessor.h"
#include "KeyPad.h"
#include "MappableKnob.h"
#include "Encoder.h"
#include "SlotStrip.h"

/** Chunky's own knob look (original design): ringed cap with a tick and a thin guide arc. */
struct ChunkyLookAndFeel : public juce::LookAndFeel_V4
{
    void drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos,
                           float startAngle, float endAngle, juce::Slider& s) override
    {
        auto b = juce::Rectangle<float> ((float) x, (float) y, (float) w, (float) h).reduced (3.0f);
        const float d = juce::jmin (b.getWidth(), b.getHeight());
        auto c = b.withSizeKeepingCentre (d, d);
        const float angle = startAngle + pos * (endAngle - startAngle);

        juce::Path guide;
        guide.addCentredArc (c.getCentreX(), c.getCentreY(), d * 0.5f, d * 0.5f, 0.0f, startAngle, endAngle, true);
        g.setColour (juce::Colours::white.withAlpha (0.45f));
        g.strokePath (guide, juce::PathStrokeType (1.6f));

        auto ring = c.reduced (d * 0.07f);
        g.setColour (juce::Colour (0xff0b0b0d));
        g.fillEllipse (ring);
        auto cap = ring.reduced (d * 0.11f);
        g.setGradientFill (juce::ColourGradient (s.findColour (juce::Slider::rotarySliderFillColourId).brighter (0.25f), cap.getX(), cap.getY(),
                                                 s.findColour (juce::Slider::rotarySliderFillColourId).darker (0.2f), cap.getRight(), cap.getBottom(), false));
        g.fillEllipse (cap);
        juce::Path tick;
        tick.addRoundedRectangle (-d * 0.025f, -cap.getHeight() * 0.48f, d * 0.05f, cap.getHeight() * 0.3f, d * 0.02f);
        g.setColour (s.findColour (juce::Slider::thumbColourId));
        g.fillPath (tick, juce::AffineTransform::rotation (angle).translated (c.getCentreX(), c.getCentreY()));
    }
};

class ChunkyEditor : public juce::AudioProcessorEditor, public juce::FileDragAndDropTarget, private juce::Timer
{
public:
    explicit ChunkyEditor (ChunkyProcessor&);
    ~ChunkyEditor() override { setLookAndFeel (nullptr); }
    void loadFile (const juce::File&);
    void paint (juce::Graphics&) override;
    void resized() override;
    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void filesDropped (const juce::StringArray& files, int, int) override;

private:
    void timerCallback() override;
    void updateView();
    juce::Rectangle<int> panelRect() const;

    ChunkyProcessor& proc;
    ChunkyLookAndFeel lnf;
    juce::TextButton performTab { "Perform" }, editTab { "Edit" };
    juce::ToggleButton learnButton { "MIDI Learn" };
    juce::TextButton clearAllButton { "Clear all maps" };
    juce::TextButton loadButton { "Load WAV..." };
    juce::Label sampleLabel, status;
    std::unique_ptr<juce::FileChooser> chooser;
    juce::OwnedArray<MappableKnob> knobs;      // Edit view: every parameter
    juce::OwnedArray<Encoder> encoders;        // Perform view: six paged encoders
    KeyPad keys;
    MainKey mainKey;
    MappableToggle modePad, loopPad, playPad, recPad, resamplePad, latchPad, fxPosPad;
    SlotStrip slotStrip;
    bool shiftNow() const;
    bool performView = true;
    int lastChange = -1;
};
