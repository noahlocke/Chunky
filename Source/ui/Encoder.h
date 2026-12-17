#pragma once
#include <juce_audio_utils/juce_audio_utils.h>
#include "../engine/MidiLearn.h"
#include "../engine/ParameterIDs.h"

/** A multi-page push-encoder.
    - Drag/turn: changes the parameter of the current page.
    - Click (press): next page.
    - Shift + drag: the page's shift function (a second parameter, a stepped/quantised value, or
      moving two linked parameters together).
    - Shift + click: the encoder's shift-press action (default: reset the current page).
    Every parameter an encoder can reach is MIDI-learnable from its right-click menu, and in learn
    mode a click arms whichever parameter is currently shown. */
class Encoder : public juce::Component, private juce::Timer, private juce::Slider::Listener
{
public:
    struct Page
    {
        const char* id;                 // parameter turned on this page
        const char* label;
        const char* shiftId = nullptr;  // parameter turned while Shift is held (null = same one, see below)
        const char* shiftLabel = nullptr;
        const char* link = nullptr;     // Shift: also move this parameter by the same amount
        bool quantize = false;          // Shift: step in 5ths / octaves
    };

    Encoder (juce::AudioProcessorValueTreeState& a, chunky::MidiLearn& ml, std::vector<Page> p, std::function<bool()> shift)
        : apvts (a), midi (ml), pages (std::move (p)), isShift (std::move (shift))
    {
        slider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
        slider.setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
        slider.setPopupDisplayEnabled (true, true, nullptr);
        slider.setPopupMenuEnabled (false);
        slider.addListener (this);
        slider.addMouseListener (this, false);
        addAndMakeVisible (slider);
        rebind (true);
        startTimerHz (20);
    }
    ~Encoder() override { slider.removeListener (this); }

    juce::Slider& getSlider() { return slider; }
    std::function<void (Encoder&)> onShiftPress;
    int getPage() const { return pageIdx; }
    juce::RangedAudioParameter* current() const { return apvts.getParameter (boundId); }
    int currentIndex() const { return ids::indexOf (boundId.toRawUTF8()); }

    void resized() override { slider.setBounds (getLocalBounds().withTrimmedBottom (32).withTrimmedTop (10).reduced (4)); }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds();
        const int idx = currentIndex();
        const bool learn = midi.isLearnModeEnabled(), armed = midi.getLearningParam() == idx;
        if (learn)
        {
            g.setColour (armed ? juce::Colours::orange.withAlpha (0.25f + 0.2f * pulse) : juce::Colours::white.withAlpha (0.05f));
            g.fillRoundedRectangle (b.toFloat().reduced (2), 6.0f);
            g.setColour (armed ? juce::Colours::orange : juce::Colours::grey);
            g.drawRoundedRectangle (b.toFloat().reduced (2), 6.0f, armed ? 2.0f : 1.0f);
        }
        // page dots
        if (pages.size() > 1)
        {
            const float d = 6.0f, gap = 4.0f, total = (float) pages.size() * d + (float) (pages.size() - 1) * gap;
            float x = (float) b.getCentreX() - total * 0.5f;
            for (int i = 0; i < (int) pages.size(); ++i, x += d + gap)
            {
                g.setColour (i == pageIdx ? juce::Colours::white : juce::Colours::white.withAlpha (0.25f));
                g.fillEllipse (x, 2.0f, d, d);
            }
        }
        g.setColour (shiftActive ? juce::Colour (0xff5ee0c4) : juce::Colours::white);
        g.setFont (11.5f);
        g.drawText (shownLabel, b.removeFromBottom (16), juce::Justification::centred);
        auto badge = b.removeFromBottom (16);
        g.setFont (10.5f);
        const int cc = midi.getCCForParam (idx);
        if (armed)        { g.setColour (juce::Colours::orange); g.drawText ("move a CC...", badge, juce::Justification::centred); }
        else if (cc >= 0) { g.setColour (juce::Colours::lightgreen); g.drawText ("CC " + juce::String (cc), badge, juce::Justification::centred); }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        downPos = e.getEventRelativeTo (this).getPosition();
        moved = false;
        if (e.mods.isPopupMenu()) { showMenu(); return; }
        if (midi.isLearnModeEnabled()) midi.startLearning (currentIndex());
    }
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (e.getEventRelativeTo (this).getPosition().getDistanceFrom (downPos) > 3) moved = true;
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        if (e.mods.isPopupMenu() || moved || midi.isLearnModeEnabled()) return;
        press();
    }

private:
    const Page& page() const { return pages[(size_t) pageIdx]; }

    void press()
    {
        if (isShift())
        {
            if (onShiftPress) onShiftPress (*this);
            else resetCurrent();
        }
        else if (pages.size() > 1)
        {
            pageIdx = (pageIdx + 1) % (int) pages.size();
            rebind (false);
        }
        repaint();
    }

    void resetCurrent()
    {
        if (auto* p = current()) { p->beginChangeGesture(); p->setValueNotifyingHost (p->getDefaultValue()); p->endChangeGesture(); }
    }

    void rebind (bool force)
    {
        const bool shift = isShift();
        const auto& pg = page();
        const bool useShiftId = shift && pg.shiftId != nullptr;
        const juce::String id = useShiftId ? pg.shiftId : pg.id;
        const bool q = shift && ! useShiftId && pg.quantize;
        const char* lnk = (shift && ! useShiftId) ? pg.link : nullptr;

        shownLabel = useShiftId ? (pg.shiftLabel ? pg.shiftLabel : pg.shiftId) : pg.label;
        if (shift && ! useShiftId && pg.link) shownLabel = juce::String (pg.label) + " + " + pg.link;
        if (q) shownLabel = juce::String (pg.label) + " (steps)";
        shiftActive = shift;

        if (! force && id == boundId && q == quantize && lnk == linkId) return;
        boundId = id; quantize = q; linkId = lnk;
        attachment.reset();
        attachment = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (apvts, boundId, slider);
        if (auto* p = apvts.getParameter (boundId))
            slider.setDoubleClickReturnValue (true, (double) p->convertFrom0to1 (p->getDefaultValue()));
        lastValue = slider.getValue();
        repaint();
    }

    void sliderValueChanged (juce::Slider*) override
    {
        double v = slider.getValue();
        if (quantize)
        {
            static const double steps[] = { -2.0, -1.5, -1.0, -0.667, -0.5, 0.5, 0.667, 1.0, 1.5, 2.0 };
            double best = steps[0];
            for (double s : steps) if (std::abs (s - v) < std::abs (best - v)) best = s;
            if (std::abs (best - v) > 1.0e-9) { slider.setValue (best, juce::sendNotificationSync); return; }
        }
        if (linkId != nullptr)
        {
            if (auto* partner = apvts.getParameter (linkId))
            {
                const double delta = v - lastValue;   // both linked parameters are 0..1
                partner->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, partner->getValue() + (float) delta));
            }
        }
        lastValue = v;
    }

    void showMenu()
    {
        juce::PopupMenu m;
        std::vector<std::string> names;
        auto add = [&] (const char* id)
        {
            if (id == nullptr || std::find (names.begin(), names.end(), id) != names.end()) return;
            names.push_back (id);
        };
        for (auto& pg : pages) { add (pg.id); add (pg.shiftId); add (pg.link); }
        int n = 0;
        for (auto& id : names)
        {
            const int idx = ids::indexOf (id.c_str());
            m.addItem (100 + n, juce::String ("MIDI learn: ") + ids::all[idx].name);
            ++n;
        }
        m.addSeparator();
        n = 0;
        for (auto& id : names)
        {
            const int idx = ids::indexOf (id.c_str());
            m.addItem (200 + n, juce::String ("Clear mapping: ") + ids::all[idx].name, midi.getCCForParam (idx) >= 0);
            ++n;
        }
        m.showMenuAsync ({}, [this, safe = juce::Component::SafePointer<Encoder> (this), names] (int r)
        {
            if (safe == nullptr || r == 0) return;
            const int which = (r >= 200 ? r - 200 : r - 100);
            if (which < 0 || which >= (int) names.size()) return;
            const int idx = ids::indexOf (names[(size_t) which].c_str());
            if (r >= 200) midi.clearParam (idx);
            else { midi.setLearnModeEnabled (true); midi.startLearning (idx); }
        });
    }

    void timerCallback() override
    {
        rebind (false);                         // follows the Shift state
        slider.setInterceptsMouseClicks (! midi.isLearnModeEnabled(), false);
        pulse = 0.5f + 0.5f * std::sin ((float) juce::Time::getMillisecondCounter() * 0.008f);
        const int c = midi.getChangeCounter();
        if (c != lastChange || midi.getLearningParam() == currentIndex()) { lastChange = c; repaint(); }
    }

    // juce::Slider doesn't expose a snap hook we need; quantising is done in sliderValueChanged.
    juce::AudioProcessorValueTreeState& apvts;
    chunky::MidiLearn& midi;
    std::vector<Page> pages;
    std::function<bool()> isShift;
    juce::Slider slider;
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> attachment;
    juce::String boundId, shownLabel;
    const char* linkId = nullptr;
    bool quantize = false, shiftActive = false, moved = false;
    int pageIdx = 0, lastChange = -1;
    double lastValue = 0.0;
    float pulse = 0.0f;
    juce::Point<int> downPos;
};

/** The big faceplate key. In Record mode it records (hold, or latch toggle); in Play mode it is Shift. */
class MainKey : public juce::Component, private juce::Timer
{
public:
    MainKey (juce::AudioProcessorValueTreeState& a) : apvts (a) { startTimerHz (20); }
    bool shiftHeld() const { return ! recordMode() && down; }

    void paint (juce::Graphics& g) override
    {
        auto b = getLocalBounds().toFloat().reduced (3.0f);
        const bool rec = recordMode();
        const juce::Colour col = rec ? juce::Colour (0xffff5a5a) : juce::Colour (0xff5ee0c4);
        const bool lit = rec ? apvts.getRawParameterValue ("record")->load() >= 0.5f : down;
        g.setColour (juce::Colour (0x88000000)); g.fillRoundedRectangle (b.translated (0, 2), 9.0f);
        g.setColour (lit ? col : col.withMultipliedBrightness (0.5f).withMultipliedSaturation (0.7f));
        g.fillRoundedRectangle (b, 9.0f);
        g.setColour (juce::Colours::black.withAlpha (0.7f)); g.drawRoundedRectangle (b, 9.0f, 2.0f);
        g.setColour (juce::Colours::black.withAlpha (0.85f));
        g.setFont (juce::FontOptions (juce::jmin (14.0f, b.getHeight() * 0.22f), juce::Font::bold));
        g.drawText (rec ? "REC" : "SHIFT", b.toNearestInt(), juce::Justification::centred);
    }

    void mouseDown (const juce::MouseEvent&) override
    {
        down = true;
        if (recordMode())
        {
            const bool latch = apvts.getRawParameterValue ("recLatch")->load() >= 0.5f;
            const bool on = apvts.getRawParameterValue ("record")->load() >= 0.5f;
            setRecord (latch ? ! on : true);
        }
        repaint();
    }
    void mouseUp (const juce::MouseEvent&) override
    {
        down = false;
        if (recordMode() && apvts.getRawParameterValue ("recLatch")->load() < 0.5f) setRecord (false);
        repaint();
    }

private:
    bool recordMode() const { return apvts.getRawParameterValue ("recMode")->load() >= 0.5f; }
    void setRecord (bool on)
    {
        if (auto* p = apvts.getParameter ("record")) { p->beginChangeGesture(); p->setValueNotifyingHost (on ? 1.0f : 0.0f); p->endChangeGesture(); }
    }
    void timerCallback() override { repaint(); }
    juce::AudioProcessorValueTreeState& apvts;
    bool down = false;
};
