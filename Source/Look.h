// Look.h — futuristik neon tema (koyu cam panel + neon çerçeve/LED)
#pragma once
#include <juce_gui_basics/juce_gui_basics.h>

namespace theme
{
    const juce::Colour cyan    { 0xff22e3ff };
    const juce::Colour violet  { 0xff8b5cf6 };
    const juce::Colour magenta { 0xffff3df2 };
    const juce::Colour panel   { 0xff10122a };
    const juce::Colour well    { 0xff07080f };
    const juce::Colour dim     { 0xff8a8fb5 };
}

class NeonLook : public juce::LookAndFeel_V4
{
public:
    void drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& bg,
                               bool hover, bool down) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const bool on = b.getToggleState();
        g.setColour (on ? bg.withAlpha (0.28f) : theme::panel);
        g.fillRoundedRectangle (r, 9.0f);
        if (hover || down) { g.setColour (juce::Colours::white.withAlpha (down ? 0.10f : 0.05f)); g.fillRoundedRectangle (r, 9.0f); }
        if (on) { g.setColour (bg.withAlpha (0.22f)); g.drawRoundedRectangle (r.expanded (1.5f), 10.0f, 3.0f); }   // neon glow
        g.setColour (bg.withAlpha (on ? 1.0f : 0.45f));
        g.drawRoundedRectangle (r, 9.0f, on ? 1.8f : 1.0f);
        g.setColour (on ? bg : bg.withAlpha (0.35f));                                   // LED
        g.fillEllipse (r.getRight() - 13.0f, r.getY() + 7.0f, 6.0f, 6.0f);
    }

    void drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool, bool) override
    {
        auto r = b.getLocalBounds().toFloat().reduced (1.5f);
        const bool on = b.getToggleState();
        g.setColour (theme::panel); g.fillRoundedRectangle (r, r.getHeight() * 0.5f);
        g.setColour (theme::cyan.withAlpha (on ? 1.0f : 0.35f)); g.drawRoundedRectangle (r, r.getHeight() * 0.5f, 1.2f);
        g.setColour (on ? theme::cyan : theme::dim); g.fillEllipse (r.getX() + 10, r.getCentreY() - 3.5f, 7, 7);
        g.setColour (juce::Colours::white.withAlpha (0.9f)); g.setFont (12.0f);
        g.drawText (b.getButtonText(), r.withTrimmedLeft (24), juce::Justification::centredLeft);
    }

    void drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float, float,
                           juce::Slider::SliderStyle, juce::Slider& s) override
    {
        const float cy = y + h * 0.5f;
        const auto c = s.findColour (juce::Slider::thumbColourId);
        g.setColour (juce::Colour (0xff23263f)); g.fillRoundedRectangle ((float) x, cy - 2.5f, (float) w, 5.0f, 2.5f);
        g.setColour (c);                         g.fillRoundedRectangle ((float) x, cy - 2.5f, pos - x, 5.0f, 2.5f);
        g.setColour (c.withAlpha (0.25f));       g.fillEllipse (pos - 11, cy - 11, 22, 22);
        g.setColour (juce::Colours::white);      g.fillEllipse (pos - 6, cy - 6, 12, 12);
    }
};
