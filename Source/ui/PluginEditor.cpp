#include "PluginEditor.h"

ChunkyEditor::ChunkyEditor (ChunkyProcessor& p)
    : AudioProcessorEditor (&p), proc (p),
      keyboard (p.keyboardState, juce::MidiKeyboardComponent::horizontalKeyboard)
{
    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadFile (fc.getResult()); });
    };
    addAndMakeVisible (loadButton);
    sampleLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    sampleLabel.setText (p.getSampleName().isEmpty() ? "No sample - load a WAV or drop one here" : p.getSampleName(), juce::dontSendNotification);
    addAndMakeVisible (sampleLabel);
    keyboard.setKeyWidth (28.0f);
    addAndMakeVisible (keyboard);

    for (int i = 0; i < ids::numParams; ++i)
        addAndMakeVisible (knobs.add (new MappableKnob (p.apvts, ids::all[i].id, ids::all[i].name, p.midiLearn, i)));

    learnButton.setToggleState (p.midiLearn.isLearnModeEnabled(), juce::dontSendNotification);
    learnButton.onClick = [this] { proc.midiLearn.setLearnModeEnabled (learnButton.getToggleState()); };
    addAndMakeVisible (learnButton);

    clearAllButton.onClick = [this] { proc.midiLearn.clearAll(); };
    addAndMakeVisible (clearAllButton);

    status.setJustificationType (juce::Justification::centredLeft);
    status.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (status);

    setResizable (true, true);
    setResizeLimits (480, 420, 1400, 900);
    setSize (760, 560);
    startTimerHz (15);
}

void ChunkyEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1c1c22));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("CHUNKY", 16, 8, 200, 30, juce::Justification::centredLeft);
}

void ChunkyEditor::resized()
{
    auto area = getLocalBounds().reduced (12);
    keyboard.setBounds (area.removeFromBottom (80));
    auto sampleRow = area.removeFromBottom (28);
    loadButton.setBounds (sampleRow.removeFromLeft (110).reduced (2));
    sampleLabel.setBounds (sampleRow);
    auto top = area.removeFromTop (36);
    top.removeFromLeft (180);
    learnButton.setBounds (top.removeFromLeft (120));
    clearAllButton.setBounds (top.removeFromLeft (130).reduced (2));
    status.setBounds (top);

    const int cols = 7;
    const int rows = (ids::numParams + cols - 1) / cols;
    const int w = area.getWidth() / cols, h = area.getHeight() / rows;
    for (int i = 0; i < knobs.size(); ++i)
        knobs[i]->setBounds (area.getX() + (i % cols) * w, area.getY() + (i / cols) * h, w, h);
}

void ChunkyEditor::timerCallback()
{
    auto& m = proc.midiLearn;
    const int c = m.getChangeCounter();
    if (c == lastChange) return;
    lastChange = c;
    learnButton.setToggleState (m.isLearnModeEnabled(), juce::dontSendNotification);
    if (! m.isLearnModeEnabled())
        status.setText ("Right-click any knob for MIDI learn, or switch MIDI Learn on.", juce::dontSendNotification);
    else if (m.isLearning())
        status.setText ("Move a knob/fader on your controller to map it...", juce::dontSendNotification);
    else
        status.setText ("Learn mode: click a knob, then move a CC on your controller.", juce::dontSendNotification);
}

void ChunkyEditor::loadFile (const juce::File& f)
{
    sampleLabel.setText (proc.loadSample (f) ? f.getFileName() : "Could not load " + f.getFileName(), juce::dontSendNotification);
}

void ChunkyEditor::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.size() > 0) loadFile (juce::File (files[0]));
}
