#include "PluginEditor.h"

// Performance view: four encoders (staging, volume, envelope, effect wand), each with a shift layer.
static const char* performIds[2][4] = {
    { "speed",  "volume", "attack",  "delaySend" },
    { "pitch",  "pan",    "release", "delayTime" } };
static const char* performNames[4] = { "STAGING", "VOLUME", "ENVELOPE", "WAND" };

int ChunkyEditor::indexOf (const char* id)
{
    for (int i = 0; i < ids::numParams; ++i) if (juce::String (ids::all[i].id) == id) return i;
    return 0;
}

void ChunkyEditor::updateView()
{
    const bool shift = shiftButton.getToggleState();
    for (auto* k : knobs) k->setVisible (! performView);
    if (performView)
        for (int col = 0; col < 4; ++col)
        {
            knobs[indexOf (performIds[0][col])]->setVisible (! shift);
            knobs[indexOf (performIds[1][col])]->setVisible (shift);
        }
    shiftButton.setVisible (performView);
    resized();
    repaint();
}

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

    setLookAndFeel (&lnf);
    performTab.setClickingTogglesState (true); editTab.setClickingTogglesState (true);
    performTab.setRadioGroupId (7); editTab.setRadioGroupId (7);
    performTab.setToggleState (true, juce::dontSendNotification);
    performTab.onClick = [this] { performView = true;  updateView(); };
    editTab.onClick    = [this] { performView = false; updateView(); };
    shiftButton.onClick = [this] { updateView(); };
    addAndMakeVisible (performTab); addAndMakeVisible (editTab); addAndMakeVisible (shiftButton);

    setResizable (true, true);
    setResizeLimits (480, 420, 1400, 900);
    setSize (760, 560);
    startTimerHz (15);
    updateView();
}

void ChunkyEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xff1f2a30));
    if (performView)
    {
        auto face = getLocalBounds().toFloat().reduced (10.0f);
        g.setColour (juce::Colour (0xff2f6f73));
        g.fillRoundedRectangle (face, 18.0f);
        g.setColour (juce::Colour (0xff1a3d40));
        g.drawRoundedRectangle (face, 18.0f, 3.0f);
    }
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("CHUNKY", 16, 8, 200, 30, juce::Justification::centredLeft);
    if (performView)
    {
        g.setFont (11.0f);
        g.setColour (juce::Colours::white.withAlpha (0.7f));
        auto grid = getLocalBounds().reduced (42, 0).withTop (84).withBottom (getHeight() - 150);
        const int w = grid.getWidth() / 4;
        for (int col = 0; col < 4; ++col)
            g.drawText (performNames[col], grid.getX() + col * w, 70, w, 16, juce::Justification::centred);
    }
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

    performTab.setBounds (top.removeFromLeft (80).reduced (2));
    editTab.setBounds (top.removeFromLeft (60).reduced (2));
    shiftButton.setBounds (top.removeFromLeft (80));
    if (performView)
    {
        auto grid = area.reduced (30, 10);
        const int w = grid.getWidth() / 4;
        for (int col = 0; col < 4; ++col)
        {
            auto cell = grid.removeFromLeft (w);
            knobs[indexOf (performIds[0][col])]->setBounds (cell);
            knobs[indexOf (performIds[1][col])]->setBounds (cell);
        }
    }
    else
    {
        const int cols = 7;
        const int rows = (ids::numParams + cols - 1) / cols;
        const int w = area.getWidth() / cols, h = area.getHeight() / rows;
        for (int i = 0; i < knobs.size(); ++i)
            knobs[i]->setBounds (area.getX() + (i % cols) * w, area.getY() + (i / cols) * h, w, h);
    }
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
