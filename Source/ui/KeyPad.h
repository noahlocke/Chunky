#pragma once
#include <juce_audio_utils/juce_audio_utils.h>

/** 15 white keys (numbered 1-14) with a separate row of black keys above in 2-3-2-3 groups,
    like a compact hardware pad keyboard. Mouse/touch plays notes via the shared MidiKeyboardState. */
class KeyPad : public juce::Component, private juce::Timer
{
public:
    explicit KeyPad (juce::MidiKeyboardState& s, int base = 48) : state (s), baseNote (base) { startTimerHz (30); }
    ~KeyPad() override { releaseHeld(); }

    void paint (juce::Graphics& g) override
    {
        const float kw = (float) getWidth() / (float) numWhite;
        const auto whites = whiteArea(), blacks = blackArea();
        for (int i = 0; i < numWhite; ++i)
        {
            auto r = juce::Rectangle<float> (kw * (float) i, whites.getY(), kw, whites.getHeight()).reduced (2.5f);
            const bool down = state.isNoteOn (1, whiteNote (i));
            g.setColour (down ? juce::Colour (0xffb59cf0) : juce::Colour (0xfff0f0f0));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (juce::Colour (0x55000000));
            g.fillRoundedRectangle (r.withSizeKeepingCentre (r.getWidth() * 0.32f, r.getHeight() * 0.2f).withY (r.getY() + r.getHeight() * 0.18f), 3.0f);
            if (i < 14)
            {
                g.setColour (juce::Colours::white.withAlpha (0.85f));
                g.setFont (juce::FontOptions (juce::jmax (10.0f, kw * 0.2f), juce::Font::bold));
                g.drawText (juce::String (i + 1), (int) (kw * (float) i), (int) whites.getBottom() + 2, (int) kw, 16, juce::Justification::centred);
            }
        }
        for (int i : blackAfter())
        {
            auto r = blackRect (i, kw, blacks);
            const bool down = state.isNoteOn (1, whiteNote (i) + 1);
            g.setColour (down ? juce::Colour (0xff8062d6) : juce::Colour (0xff2b2b2e));
            g.fillRoundedRectangle (r, 6.0f);
            g.setColour (juce::Colour (0x66ffffff));
            g.fillRoundedRectangle (r.withSizeKeepingCentre (r.getWidth() * 0.3f, r.getHeight() * 0.18f), 3.0f);
        }
    }

    void mouseDown (const juce::MouseEvent& e) override { press (noteAt (e.position)); }
    void mouseDrag (const juce::MouseEvent& e) override { if (const int n = noteAt (e.position); n != held) press (n); }
    void mouseUp (const juce::MouseEvent&) override { releaseHeld(); }

private:
    static constexpr int numWhite = 15;

    int whiteNote (int i) const
    {
        static const int off[7] = { 0, 2, 4, 5, 7, 9, 11 };
        return baseNote + (i / 7) * 12 + off[i % 7];
    }
    static std::vector<int> blackAfter() { return { 0, 1, 3, 4, 5, 7, 8, 10, 11, 12 }; }
    juce::Rectangle<float> blackArea() const { return { 0.0f, 0.0f, (float) getWidth(), (float) getHeight() * 0.38f }; }
    juce::Rectangle<float> whiteArea() const { return { 0.0f, (float) getHeight() * 0.42f, (float) getWidth(), (float) getHeight() * 0.40f }; }
    juce::Rectangle<float> blackRect (int i, float kw, juce::Rectangle<float> area) const
    {
        const float cx = kw * (float) (i + 1);
        return juce::Rectangle<float> (kw * 0.78f, area.getHeight()).withCentre ({ cx, area.getCentreY() }).reduced (2.5f);
    }
    int noteAt (juce::Point<float> p) const
    {
        const float kw = (float) getWidth() / (float) numWhite;
        for (int i : blackAfter()) if (blackRect (i, kw, blackArea()).contains (p)) return whiteNote (i) + 1;
        if (whiteArea().expanded (0, 6).contains (p)) return whiteNote (juce::jlimit (0, numWhite - 1, (int) (p.x / kw)));
        return -1;
    }
    void press (int n)
    {
        releaseHeld();
        if (n >= 0) { state.noteOn (1, n, 0.8f); held = n; }
    }
    void releaseHeld() { if (held >= 0) { state.noteOff (1, held, 0.0f); held = -1; } }
    void timerCallback() override
    {
        uint64_t mask = 0;
        for (int i = 0; i < numWhite; ++i) { if (state.isNoteOn (1, whiteNote (i))) mask |= 1ull << i;
                                             if (state.isNoteOn (1, whiteNote (i) + 1)) mask |= 1ull << (i + 20); }
        if (mask != lastMask) { lastMask = mask; repaint(); }
    }

    juce::MidiKeyboardState& state;
    int baseNote, held = -1;
    uint64_t lastMask = 0;
};
