#pragma once
#include "../engine/PluginProcessor.h"

/** Engine (JAMMI/CUBBI), bank (A-E) and slot (1-14 + Buffer) selector. Clicking sets the stepped
    parameters, so a MIDI CC can drive the same selection. Dots show which slots hold a sample. */
class SlotStrip : public juce::Component, private juce::Timer
{
public:
    explicit SlotStrip (ChunkyProcessor& p) : proc (p) { startTimerHz (15); }

    void paint (juce::Graphics& g) override
    {
        const auto sel = proc.getSelection();
        const juce::Colour bankCols[5] = { juce::Colour (0xffb06bff), juce::Colour (0xffe6b43a), juce::Colour (0xff3ec9b6),
                                           juce::Colour (0xffe0742e), juce::Colour (0xffc6e64a) };
        for (int i = 0; i < numCells(); ++i)
        {
            auto r = cell (i).toFloat().reduced (2.0f);
            bool on = false; juce::String text; juce::Colour col = juce::Colour (0xff3a3a40); bool dot = false;
            if (i < 2)            { on = sel.engine == i; text = i == 0 ? "JAMMI" : "CUBBI"; col = juce::Colour (0xff5ee0c4); }
            else if (i < 7)       { const int b = i - 2; on = sel.bank == b; text = juce::String::charToString ((juce::juce_wchar) ('A' + b)); col = bankCols[b]; }
            else                  { const int s = i - 7; on = sel.slot == s; text = s == 14 ? "BUF" : juce::String (s + 1); col = bankCols[sel.bank];
                                    dot = proc.store.hasSample (sel.engine, sel.bank, s); }
            g.setColour (on ? col : col.withMultipliedBrightness (0.35f).withMultipliedSaturation (0.6f));
            g.fillRoundedRectangle (r, 5.0f);
            g.setColour (on ? juce::Colours::black : juce::Colours::white.withAlpha (0.8f));
            g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (text, r.toNearestInt(), juce::Justification::centred);
            if (dot) { g.setColour (on ? juce::Colours::black : col); g.fillEllipse (r.getRight() - 8, r.getY() + 3, 4, 4); }
        }
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        for (int i = 0; i < numCells(); ++i)
            if (cell (i).contains (e.getPosition()))
            {
                auto s = proc.getSelection();
                if (i < 2) s.engine = i; else if (i < 7) s.bank = i - 2; else s.slot = i - 7;
                proc.setSelection (s.engine, s.bank, s.slot);
                repaint();
                return;
            }
    }

private:
    static constexpr int numCells() { return 2 + 5 + 15; }
    juce::Rectangle<int> cell (int i) const
    {
        // [JAMMI][CUBBI] gap [A..E] gap [1..14][BUF]
        const float w = (float) getWidth() / ((float) numCells() + 3.2f);
        float x = (float) i * w + (i >= 2 ? w * 0.5f : 0.0f) + (i >= 7 ? w * 0.5f : 0.0f);
        const float cw = (i < 2) ? w * 1.4f : w;
        if (i == 1) x += w * 0.4f;
        if (i >= 2) x += w * 0.8f;
        return { (int) x, 0, (int) cw, getHeight() };
    }
    void timerCallback() override { repaint(); }
    ChunkyProcessor& proc;
};
