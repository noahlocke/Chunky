#include "PluginEditor.h"

// Perform view: six paged encoders laid out like a compact hardware faceplate.
struct Slot { const char* name; float cx, cy, w, h; juce::uint32 colour; };
static const Slot slots[] = {
    { "SPEED",  345, 628,  86, 104, 0xffe4e4e6 },
    { "START",  458, 628,  86, 104, 0xffe4e4e6 },
    { "END",    572, 628,  86, 104, 0xffe4e4e6 },
    { "FX",     683, 628,  86, 104, 0xffe4e4e6 },
    { "LOOP",   808, 628, 132, 150, 0xffff6f59 },
    { "LEVEL", 1120, 622,  86, 104, 0xffe4e4e6 },
};
struct Led { float x, y; juce::uint32 c; };
static const Led leds[] = { {258,560,0xffe056ff}, {355,560,0xff5cf29a}, {464,560,0xffffc84a},
                            {574,560,0xffff5a5a}, {683,560,0xff5cc8ff}, {1106,560,0xffffe45c} };

bool ChunkyEditor::shiftNow() const
{
    return mainKey.shiftHeld() || juce::ModifierKeys::currentModifiers.isShiftDown();
}

ChunkyEditor::ChunkyEditor (ChunkyProcessor& p)
    : AudioProcessorEditor (&p), proc (p), keys (p.keyboardState),
      mainKey (p.apvts),
      modePad   (p.apvts, "recMode", "REC MODE", juce::Colour (0xffff5a5a), p.midiLearn, ids::indexOf ("recMode")),
      loopPad   (p.apvts, "loopKey", "LOOP",  juce::Colour (0xffffc84a), p.midiLearn, ids::indexOf ("loopKey")),
      playPad   (p.apvts, "playKey", "PLAY/PAUSE", juce::Colour (0xff4fd8e6), p.midiLearn, ids::indexOf ("playKey")),
      recPad    (p.apvts, "record",  "REC",   juce::Colour (0xffff5a5a), p.midiLearn, ids::indexOf ("record")),
      resamplePad (p.apvts, "resample", "RE-SAMPLE", juce::Colour (0xffe056ff), p.midiLearn, ids::indexOf ("resample")),
      latchPad  (p.apvts, "recLatch", "LATCH", juce::Colour (0xff8fe8ff), p.midiLearn, ids::indexOf ("recLatch")),
      fxPosPad  (p.apvts, "fxPost", "FX POST", juce::Colour (0xffb7ff6a), p.midiLearn, ids::indexOf ("fxPost")),
      slotStrip (p)
{
    setLookAndFeel (&lnf);
    lnf.setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (0xffe4e4e6));
    lnf.setColour (juce::Slider::thumbColourId, juce::Colour (0xff111111));

    for (int i = 0; i < ids::numParams; ++i)
    {
        auto* k = knobs.add (new MappableKnob (p.apvts, ids::all[i].id, ids::all[i].name, p.midiLearn, i));
        addAndMakeVisible (k);
    }
    auto shiftFn = [this] { return shiftNow(); };
    using P = Encoder::Page;
    auto addEnc = [&] (std::vector<P> pages, juce::uint32 colour) -> Encoder*
    {
        auto* e = encoders.add (new Encoder (p.apvts, p.midiLearn, std::move (pages), shiftFn));
        e->getSlider().setColour (juce::Slider::rotarySliderFillColourId, juce::Colour (colour));
        addAndMakeVisible (e);
        return e;
    };
    // Staging: speed (shift = steps of 5ths/octaves) | volume (shift = pan)
    addEnc ({ P { "speed", "Speed", nullptr, nullptr, nullptr, true }, P { "volume", "Volume", "pan", "Pan" } }, slots[0].colour);
    // Start: start (shift = move start+end) | attack (shift = attack+decay). Shift+press = loop on/off
    auto* startEnc = addEnc ({ P { "start", "Start", nullptr, nullptr, "end" }, P { "attack", "Attack", nullptr, nullptr, "decay" } }, slots[1].colour);
    // End: end | decay. Shift+press = key hold on/off
    auto* endEnc = addEnc ({ P { "end", "End", nullptr, nullptr, "start" }, P { "decay", "Decay", nullptr, nullptr, "attack" } }, slots[2].colour);
    // FX wand: delay+reverb (shift = delay time) | tape (shift = wow/flutter) | filter (shift = resonance). Shift+press resets all FX
    auto* fxEnc = addEnc ({ P { "delaySend", "Delay/Reverb", "delayTime", "Delay time" }, P { "tapeDrive", "Tape", "wowFlutter", "Wow/Flutter" },
                            P { "filter", "Filter", "resonance", "Resonance" } }, slots[3].colour);
    // Transport: looper speed (shift = steps). Press resets speed
    addEnc ({ P { "loopSpeed", "Loop speed", nullptr, nullptr, nullptr, true } }, slots[4].colour);
    // Volume: master (shift = compressor) | input gain (shift = compressor). Shift+press cycles the monitor routing
    auto* volEnc = addEnc ({ P { "master", "Volume", "comp", "Compressor" }, P { "inGain", "Input gain", "comp", "Compressor" } }, slots[5].colour);

    auto flip = [&p] (const char* id)
    {
        if (auto* prm = p.apvts.getParameter (id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getValue() >= 0.5f ? 0.0f : 1.0f); prm->endChangeGesture(); }
    };
    startEnc->onShiftPress = [flip] (Encoder&) { flip ("loop"); };
    endEnc->onShiftPress   = [flip] (Encoder&) { flip ("sustain"); };
    fxEnc->onShiftPress = [&p] (Encoder&)
    {
        for (auto* id : { "delaySend", "delayTime", "tapeDrive", "wowFlutter", "filter", "resonance" })
            if (auto* prm = p.apvts.getParameter (id)) { prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->getDefaultValue()); prm->endChangeGesture(); }
    };
    volEnc->onShiftPress = [&p] (Encoder&)
    {
        if (auto* prm = p.apvts.getParameter ("monitorRoute"))
        { const int cur = juce::roundToInt (prm->convertFrom0to1 (prm->getValue()));
          prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) ((cur + 1) % 3))); prm->endChangeGesture(); }
    };

    addAndMakeVisible (keys);
    addAndMakeVisible (mainKey); addAndMakeVisible (modePad); addAndMakeVisible (latchPad); addAndMakeVisible (loopPad);
    // Looper keys are momentary and show the looper state: Loop = red recording / yellow overdubbing / white playing.
    loopPad.momentary = playPad.momentary = true;
    loopPad.litFn = [this] { return proc.looperState.load() >= 2; };
    loopPad.colourFn = [this]
    {
        switch (proc.looperState.load())
        {
            case 1:  return juce::Colour (0xffff9a3c);   // armed (record cue)
            case 2:  return juce::Colour (0xffff4a4a);   // recording
            case 3:  return juce::Colour (0xffffc84a);   // overdubbing
            default: return juce::Colour (0xfff2f2f2);   // playing / paused
        }
    };
    playPad.litFn = [this] { return proc.looperState.load() == 4 || proc.looperState.load() == 3; }; addAndMakeVisible (playPad);
    addAndMakeVisible (recPad); addAndMakeVisible (resamplePad); addAndMakeVisible (latchPad); addAndMakeVisible (fxPosPad); addAndMakeVisible (slotStrip);

    performTab.setClickingTogglesState (true); editTab.setClickingTogglesState (true);
    performTab.setRadioGroupId (7); editTab.setRadioGroupId (7);
    performTab.setToggleState (true, juce::dontSendNotification);
    performTab.onClick = [this] { performView = true;  updateView(); };
    editTab.onClick    = [this] { performView = false; updateView(); };
    addAndMakeVisible (performTab); addAndMakeVisible (editTab);

    loadButton.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Choose a sample", juce::File(), "*.wav;*.aif;*.aiff;*.flac;*.ogg;*.mp3");
        chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles,
                              [this] (const juce::FileChooser& fc) { if (fc.getResult().existsAsFile()) loadFile (fc.getResult()); });
    };
    addAndMakeVisible (loadButton);
    sampleLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    sampleLabel.setText (p.getSelectedSampleName(), juce::dontSendNotification);
    addAndMakeVisible (sampleLabel);

    learnButton.setToggleState (p.midiLearn.isLearnModeEnabled(), juce::dontSendNotification);
    learnButton.onClick = [this] { proc.midiLearn.setLearnModeEnabled (learnButton.getToggleState()); };
    addAndMakeVisible (learnButton);
    clearAllButton.onClick = [this] { proc.midiLearn.clearAll(); };
    addAndMakeVisible (clearAllButton);
    status.setColour (juce::Label::textColourId, juce::Colours::darkgrey);
    addAndMakeVisible (status);

    setResizable (true, true);
    setResizeLimits (760, 380, 1800, 1000);
    setSize (1060, 510);
    startTimerHz (15);
    updateView();
}

juce::Rectangle<int> ChunkyEditor::panelRect() const
{
    auto area = getLocalBounds().withTrimmedTop (44).withTrimmedBottom (34 + 30).reduced (14, 8);
    const float aspect = 1054.0f / 340.0f;
    int w = juce::jmin (area.getWidth(), (int) ((float) area.getHeight() * aspect));
    return juce::Rectangle<int> (w, (int) ((float) w / aspect)).withCentre (area.getCentre());
}

void ChunkyEditor::updateView()
{
    for (int i = 0; i < knobs.size(); ++i)
    {
        const juce::String id (ids::all[i].id);
        const bool isToggle = id == "loop" || id == "sustain" || id == "record" || id == "resample" || id == "recMode" || id == "recLatch"
                              || id == "loopKey" || id == "playKey" || id == "shiftHeld" || id == "fxPost";
        knobs[i]->setVisible (! performView && ! isToggle);
    }
    for (auto* e : encoders) e->setVisible (performView);
    mainKey.setVisible (performView); modePad.setVisible (performView);
    loopPad.setVisible (performView); playPad.setVisible (performView);
    resized();
    repaint();
}

void ChunkyEditor::paint (juce::Graphics& g)
{
    g.fillAll (juce::Colour (0xffcfcfd3));
    g.setColour (juce::Colour (0xff2a2a30));
    g.setFont (juce::FontOptions (22.0f, juce::Font::bold));
    g.drawText ("CHUNKY", 16, 6, 160, 30, juce::Justification::centredLeft);
    if (! performView) return;

    auto pr = panelRect().toFloat();
    const float s = pr.getWidth() / 1054.0f;
    auto pt = [&] (float x, float y) { return juce::Point<float> (pr.getX() + (x - 123.0f) * s, pr.getY() + (y - 520.0f) * s); };

    g.setColour (juce::Colour (0x44000000));
    g.fillRoundedRectangle (pr.translated (0, 5 * s), 6.0f);
    g.setColour (juce::Colour (0xff101012));
    g.fillRoundedRectangle (pr, 5.0f);
    for (auto sc : { pt (148, 544), pt (1152, 544), pt (148, 838), pt (1152, 838) })   // screws
    { g.setColour (juce::Colour (0xff2c2c30)); g.fillEllipse (juce::Rectangle<float> (9 * s, 9 * s).withCentre (sc)); }

    for (auto& l : leds)
    {
        auto c = pt (l.x, l.y);
        const float r = 12.0f * s;
        g.setColour (juce::Colour (l.c).withAlpha (0.25f));
        g.fillEllipse (juce::Rectangle<float> (r * 3, r * 3).withCentre (c));
        g.setColour (juce::Colour (0xffd8b25c));
        g.drawEllipse (juce::Rectangle<float> (r * 2.2f, r * 2.2f).withCentre (c), 1.5f);
        g.setColour (juce::Colour (l.c));
        g.fillEllipse (juce::Rectangle<float> (r * 1.6f, r * 1.6f).withCentre (c));
    }
    g.setColour (juce::Colours::white.withAlpha (0.55f));
    g.setFont (juce::FontOptions (juce::jmax (9.0f, 12.0f * s), juce::Font::bold));
    for (auto& sl : slots)
    {
        auto c = pt (sl.cx, 575.0f);
        g.drawText (sl.name, juce::Rectangle<float> (90 * s, 14 * s).withCentre (c).toNearestInt(), juce::Justification::centred);
    }
}

void ChunkyEditor::resized()
{
    auto top = getLocalBounds().removeFromTop (40);
    top.removeFromLeft (170);
    performTab.setBounds (top.removeFromLeft (80).reduced (2, 6));
    editTab.setBounds (top.removeFromLeft (60).reduced (2, 6));
    learnButton.setBounds (top.removeFromLeft (110));
    clearAllButton.setBounds (top.removeFromLeft (120).reduced (2, 6));
    status.setBounds (top);

    slotStrip.setBounds (getLocalBounds().withTrimmedBottom (34).removeFromBottom (28).reduced (14, 2));
    auto bottom = getLocalBounds().removeFromBottom (32).reduced (14, 2);
    loadButton.setBounds (bottom.removeFromLeft (110).reduced (2));
    resamplePad.setBounds (bottom.removeFromRight (100));
    recPad.setBounds (bottom.removeFromRight (70));
    latchPad.setBounds (bottom.removeFromRight (80));
    fxPosPad.setBounds (bottom.removeFromRight (80));
    sampleLabel.setBounds (bottom);

    if (performView)
    {
        auto pr = panelRect();
        const float s = (float) pr.getWidth() / 1054.0f;
        auto pt = [&] (float x, float y) { return juce::Point<float> ((float) pr.getX() + (x - 123.0f) * s, (float) pr.getY() + (y - 520.0f) * s); };
        auto place = [&] (juce::Component& c, float cx, float cy, float w, float h)
        { c.setBounds (juce::Rectangle<float> (w * s, h * s).withCentre (pt (cx, cy)).toNearestInt()); };

        for (int i = 0; i < encoders.size(); ++i)
            place (*encoders[i], slots[i].cx, slots[i].cy + 16, slots[i].w, slots[i].h);
        place (modePad,    188, 628, 58, 58);
        place (mainKey,    262, 628, 78, 78);
        place (playPad,    910, 628, 62, 62);
        place (loopPad,    975, 628, 62, 62);
        keys.setBounds (juce::Rectangle<float> (1020.0f * s, 165.0f * s).withCentre (pt (650, 770)).toNearestInt());
    }
    else
    {
        auto area = getLocalBounds().withTrimmedTop (44).withTrimmedBottom (34 + 30).reduced (12);
        keys.setBounds (area.removeFromBottom (juce::jmin (150, area.getHeight() / 3)));
        const int cols = 7, rows = (ids::numParams + cols - 1) / cols;
        const int w = area.getWidth() / cols, h = area.getHeight() / rows;
        int slot = 0;
        for (int i = 0; i < knobs.size(); ++i)
        {
            if (! knobs[i]->isVisible()) continue;
            knobs[i]->setBounds (area.getX() + (slot % cols) * w, area.getY() + (slot / cols) * h, w, h);
            ++slot;
        }
    }
}

void ChunkyEditor::timerCallback()
{
    // Tell the engine whether Shift is held (big key in Play mode, or the computer Shift key)
    if (auto* sh = proc.apvts.getParameter ("shiftHeld"))
        if ((sh->getValue() >= 0.5f) != shiftNow()) sh->setValueNotifyingHost (shiftNow() ? 1.0f : 0.0f);

    auto& m = proc.midiLearn;
    const int c = m.getChangeCounter();
    sampleLabel.setText (proc.getSelectedSampleName(), juce::dontSendNotification);
    if (c == lastChange) return;
    lastChange = c;
    learnButton.setToggleState (m.isLearnModeEnabled(), juce::dontSendNotification);
    if (! m.isLearnModeEnabled())
        status.setText ("Right-click any control for MIDI learn, or switch MIDI Learn on.", juce::dontSendNotification);
    else if (m.isLearning())
        status.setText ("Move a knob/fader on your controller to map it...", juce::dontSendNotification);
    else
        status.setText ("Learn mode: click a control, then move a CC on your controller.", juce::dontSendNotification);
}

void ChunkyEditor::loadFile (const juce::File& f)
{
    sampleLabel.setText (proc.loadSample (f) ? proc.getSelectedSampleName() : "Could not load " + f.getFileName(), juce::dontSendNotification);
}

void ChunkyEditor::filesDropped (const juce::StringArray& files, int, int)
{
    if (files.size() > 0) loadFile (juce::File (files[0]));
}
