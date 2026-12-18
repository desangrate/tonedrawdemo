// Waveform üzerinde bölge boyama arayüzü
#pragma once
#include "PluginProcessor.h"
#include "Look.h"

class ToneDrawEditor : public juce::AudioProcessorEditor, private juce::Timer
{
public:
    explicit ToneDrawEditor (ToneDrawLikeProcessor& p) : AudioProcessorEditor (&p), proc (p)
    {
        setLookAndFeel (&look);
        setSize (940, 470);
        setWantsKeyboardFocus (true);

        for (int i = 0; i < td::kNumFx; ++i)
        {
            auto& b = fxButtons[i];
            b.setButtonText (fxName (i));
            b.setColour (juce::TextButton::buttonColourId,   fxColour (i));
            b.setColour (juce::TextButton::buttonOnColourId, fxColour (i));
            b.setColour (juce::TextButton::textColourOffId,  juce::Colours::white.withAlpha (0.75f));
            b.setColour (juce::TextButton::textColourOnId,   juce::Colours::white);
            b.setAlpha (implemented (i) ? 1.0f : 0.5f);
            b.setClickingTogglesState (true);
            b.setRadioGroupId (1);
            b.onClick = [this, i]
            {
                selectedFx = (td::FxType) i;
                if (auto* r = selRegion()) { r->fx = selectedFx; commit(); }
            };
            addAndMakeVisible (b);
        }
        fxButtons[(int) selectedFx].setToggleState (true, juce::dontSendNotification);

        snapBtn.setButtonText ("SNAP 1/16"); snapBtn.setClickingTogglesState (true);
        snapBtn.setToggleState (true, juce::dontSendNotification);
        clearBtn.setButtonText ("CLEAR");
        clearBtn.setColour (juce::TextButton::buttonColourId, theme::magenta);
        clearBtn.setColour (juce::TextButton::textColourOffId, juce::Colours::white.withAlpha (0.85f));
        clearBtn.onClick = [this] { proc.model.count = 0; selectedId = 0; commit(); };
        addAndMakeVisible (snapBtn); addAndMakeVisible (clearBtn);

        auto setup = [this] (juce::Slider& s, double def)
        {
            s.setSliderStyle (juce::Slider::LinearHorizontal);
            s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 20);
            s.setTextBoxIsEditable (false);
            s.setColour (juce::Slider::textBoxTextColourId, juce::Colours::white);
            s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
            s.setRange (0.0, 1.0, 0.01); s.setValue (def, juce::dontSendNotification);
            addAndMakeVisible (s);
        };
        setup (mixS, 1.0); setup (p1S, 0.5); setup (p2S, 0.5);
        mixS.textFromValueFunction = [] (double v) { return juce::String ((int) std::round (v * 100)) + "%"; };
        p1S.textFromValueFunction  = [] (double v)
        {
            static const char* n[] = { "1/4", "1/8", "1/16", "1/8T", "1/32" };
            return juce::String (n[juce::jlimit (0, 4, (int) (v * 4.999))]);
        };
        mixS.onValueChange = [this] { pushSliders(); };
        p1S.onValueChange  = [this] { pushSliders(); };
        p2S.onValueChange  = [this] { pushSliders(); };
        mixS.setColour (juce::Slider::thumbColourId, theme::cyan);
        p1S.setColour  (juce::Slider::thumbColourId, theme::violet);
        p2S.setColour  (juce::Slider::thumbColourId, theme::magenta);
        mixS.updateText(); p1S.updateText();

        for (int i = 0; i < proc.model.count; ++i) lastId = std::max (lastId, proc.model.items[(size_t) i].id);
        startTimerHz (30);
    }
    ~ToneDrawEditor() override { stopTimer(); setLookAndFeel (nullptr); }

    void resized() override
    {
        snapBtn.setBounds (236, 12, 112, 28); clearBtn.setBounds (356, 12, 84, 28);
        const int w = (getWidth() - 32) / td::kNumFx;
        for (int i = 0; i < td::kNumFx; ++i) fxButtons[i].setBounds (16 + i * w, 316, w - 6, 48);
        const int sw = (getWidth() - 32) / 3;
        mixS.setBounds (16, 402, sw - 16, 24); p1S.setBounds (16 + sw, 402, sw - 16, 24); p2S.setBounds (16 + 2 * sw, 402, sw - 16, 24);
    }

    void paint (juce::Graphics& g) override
    {
        g.setGradientFill (juce::ColourGradient (juce::Colour (0xff0d1028), 0, 0, juce::Colour (0xff04040a), 0, (float) getHeight(), false));
        g.fillAll();

        // başlık
        g.setFont (juce::FontOptions (24.0f, juce::Font::bold));
        g.setColour (theme::cyan);   g.drawText ("TONEDRAW", 16, 8, 130, 32, juce::Justification::centredLeft);
        g.setColour (theme::violet); g.drawText ("LIKE", 140, 8, 80, 32, juce::Justification::centredLeft);
        g.setFont (12.0f); g.setColour (theme::dim);
        const bool pl = proc.uiPlaying.load();
        g.drawText (juce::String (proc.uiBpm.load(), 1) + " BPM / HOST", getWidth() - 220, 12, 130, 24, juce::Justification::centredRight);
        auto chip = juce::Rectangle<float> ((float) getWidth() - 80, 14.0f, 64.0f, 22.0f);
        g.setColour (pl ? theme::cyan.withAlpha (0.25f) : theme::panel); g.fillRoundedRectangle (chip, 11.0f);
        g.setColour (pl ? theme::cyan : theme::dim);                     g.drawRoundedRectangle (chip, 11.0f, 1.0f);
        g.drawText (pl ? "PLAY" : "READY", chip, juce::Justification::centred);

        // dalga formu paneli
        auto r = wave();
        auto rf = r.toFloat();
        g.setColour (theme::well); g.fillRoundedRectangle (rf, 14.0f);
        g.setColour (theme::cyan.withAlpha (0.18f)); g.drawRoundedRectangle (rf.expanded (2.0f), 16.0f, 3.0f);
        g.setColour (theme::cyan.withAlpha (0.55f)); g.drawRoundedRectangle (rf, 14.0f, 1.2f);

        g.saveState(); g.reduceClipRegion (r.reduced (2));

        for (int b = (int) std::ceil (viewStart); b < viewStart + visibleBeats; ++b)
        {
            const int x = (int) ppqToX (b);
            g.setColour (juce::Colours::white.withAlpha (b % 4 == 0 ? 0.16f : 0.05f));
            g.drawVerticalLine (x, (float) r.getY(), (float) r.getBottom());
            if (b % 4 == 0) { g.setColour (theme::dim); g.setFont (11.0f);
                              g.drawText (juce::String (b / 4 + 1), x + 4, r.getY() + 4, 30, 12, juce::Justification::left); }
        }

        const float midY = (float) r.getCentreY(), half = r.getHeight() * 0.5f - 8.0f;
        for (int pass = 0; pass < 2; ++pass)
        {
            g.setColour (pass == 0 ? theme::cyan.withAlpha (0.22f) : juce::Colour (0xffb8f6ff));
            const float th = pass == 0 ? 3.0f : 1.0f;
            for (int x = 0; x < r.getWidth(); ++x)
            {
                const int b0 = (int) (xToPpq ((float) (r.getX() + x)) * td::PeakCache::kBucketsPerBeat);
                const int b1 = std::max (b0, (int) (xToPpq ((float) (r.getX() + x + 1)) * td::PeakCache::kBucketsPerBeat));
                float lo = 0.f, hi = 0.f;
                for (int b = b0; b <= b1; ++b)
                {
                    if (b < 0 || b >= td::PeakCache::kBucketsPerBeat * td::PeakCache::kMaxBeats) continue;
                    float l, h; proc.peaks.read (b, l, h); lo = std::min (lo, l); hi = std::max (hi, h);
                }
                if (hi - lo > 0.0005f)
                {
                    const float fx = (float) (r.getX() + x) + 0.5f;
                    g.drawLine (fx, midY - juce::jlimit (0.f, 1.f, hi) * half, fx, midY - juce::jlimit (-1.f, 0.f, lo) * half, th);
                }
            }
        }

        for (int i = 0; i < proc.model.count; ++i)
        {
            auto& rg = proc.model.items[(size_t) i];
            const float x0 = ppqToX (rg.startPpq), x1 = ppqToX (rg.endPpq);
            auto rect = juce::Rectangle<float> (x0, (float) r.getY(), x1 - x0, (float) r.getHeight());
            auto c = fxColour ((int) rg.fx);
            const bool sel = rg.id == selectedId;
            g.setColour (c.withAlpha (rg.muted ? 0.07f : 0.26f)); g.fillRect (rect);
            g.setColour (c.withAlpha (rg.muted ? 0.35f : 1.0f));  g.fillRect (rect.withHeight (4.0f));
            g.setColour (c.withAlpha (sel ? 1.0f : 0.55f));       g.drawRect (rect, sel ? 2.0f : 1.0f);
            g.setColour (juce::Colours::white.withAlpha (0.92f)); g.setFont (juce::FontOptions (11.0f, juce::Font::bold));
            g.drawText (juce::String (fxName ((int) rg.fx)) + (rg.muted ? "  MUTE" : ""), rect.reduced (6, 8), juce::Justification::topLeft, true);
        }

        const float px = ppqToX (proc.uiPpq.load());
        g.setColour (juce::Colours::white.withAlpha (pl ? 1.0f : 0.45f));
        g.drawVerticalLine ((int) px, (float) r.getY(), (float) r.getBottom());
        juce::Path tri; tri.addTriangle (px - 6, (float) r.getY(), px + 6, (float) r.getY(), px, (float) r.getY() + 9);
        g.fillPath (tri);
        g.restoreState();

        g.setColour (theme::dim); g.setFont (12.0f);
        g.drawText ("Surukle: bolge ciz   |   Kenar: boyutlandir   |   Govde: tasi   |   Sag tik / Del: sil   |   Shift+tik: mute   |   Tekerlek: kaydir",
                    16, 294, getWidth() - 32, 16, juce::Justification::left);

        const int sw = (getWidth() - 32) / 3;
        g.setColour (theme::cyan);    g.drawText ("MIX", 16, 380, sw, 16, juce::Justification::left);
        g.setColour (theme::violet);  g.drawText ("PARAM 1  (bolme)", 16 + sw, 380, sw, 16, juce::Justification::left);
        g.setColour (theme::magenta); g.drawText ("PARAM 2  (gate: acik kalma)", 16 + 2 * sw, 380, sw, 16, juce::Justification::left);
        g.setColour (theme::dim);
        g.drawText ("Aktif efektler: STUTTER, GATE   |   soluk butonlar sonraki surumde", 16, 442, getWidth() - 32, 16, juce::Justification::left);
    }

    void mouseDown (const juce::MouseEvent& e) override
    {
        grabKeyboardFocus();
        if (! wave().contains (e.getPosition())) return;
        auto& m = proc.model;
        const double ppq = xToPpq ((float) e.x);
        const int hit = hitRegion (e.x);

        if (e.mods.isPopupMenu()) { if (hit >= 0) remove (hit); return; }
        if (hit >= 0 && e.mods.isShiftDown()) { m.items[(size_t) hit].muted = ! m.items[(size_t) hit].muted; commit(); return; }

        if (hit >= 0)
        {
            auto& rg = m.items[(size_t) hit];
            selectedId = rg.id; syncFromRegion (rg);
            dragMode = std::abs (e.x - ppqToX (rg.startPpq)) < 6 ? ResizeL : std::abs (e.x - ppqToX (rg.endPpq)) < 6 ? ResizeR : Move;
            dragGrab = ppq - rg.startPpq;
        }
        else if (m.count < td::kMaxRegions)
        {
            td::Region rg; rg.id = ++lastId; rg.fx = selectedFx;
            rg.startPpq = snapPpq (ppq); rg.endPpq = rg.startPpq + minLen();
            rg.mix = (float) mixS.getValue(); rg.p1 = (float) p1S.getValue(); rg.p2 = (float) p2S.getValue();
            m.items[(size_t) m.count++] = rg;
            selectedId = rg.id; dragMode = ResizeR;
        }
        commit();
    }

    void mouseDrag (const juce::MouseEvent& e) override
    {
        auto* rg = selRegion();
        if (rg == nullptr || dragMode == None) return;
        const double ppq = std::max (0.0, xToPpq ((float) e.x));
        switch (dragMode)
        {
            case Move:    { const double len = rg->endPpq - rg->startPpq;
                            rg->startPpq = std::max (0.0, snapPpq (ppq - dragGrab)); rg->endPpq = rg->startPpq + len; break; }
            case ResizeL: rg->startPpq = std::min (snapPpq (ppq), rg->endPpq - minLen()); break;
            case ResizeR: rg->endPpq   = std::max (snapPpq (ppq), rg->startPpq + minLen()); break;
            default: break;
        }
        commit();
    }
    void mouseUp (const juce::MouseEvent&) override { dragMode = None; }

    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w) override
    { viewStart = std::max (0.0, viewStart - w.deltaY * 16.0); repaint(); }

    bool keyPressed (const juce::KeyPress& k) override
    {
        if (k == juce::KeyPress::deleteKey || k == juce::KeyPress::backspaceKey)
        { for (int i = 0; i < proc.model.count; ++i) if (proc.model.items[(size_t) i].id == selectedId) { remove (i); return true; } }
        return false;
    }

private:
    enum Drag { None, Move, ResizeL, ResizeR };

    static const char* fxName (int i)
    { static const char* n[] = { "THROW", "REVERSE", "STUTTER", "TAPE", "GATE", "DOUBLER", "PITCH", "CRUSH", "FREEZE", "PHASER" }; return n[i]; }
    static bool implemented (int i) { return i == (int) td::FxType::Stutter || i == (int) td::FxType::Gate; }
    static juce::Colour fxColour (int i)
    {
        static const juce::uint32 c[] = { 0xff38bdf8, 0xffa78bfa, 0xffff4d8d, 0xffffb020, 0xff2dffb3,
                                          0xff22e3ff, 0xffff3df2, 0xffff7a3d, 0xff7c9cff, 0xffc6ff3d };
        return juce::Colour (c[i]);
    }

    juce::Rectangle<int> wave() const { return { 16, 52, getWidth() - 32, 232 }; }
    double xToPpq (float x) const { auto r = wave(); return viewStart + (x - r.getX()) / (double) r.getWidth() * visibleBeats; }
    float  ppqToX (double p) const { auto r = wave(); return (float) (r.getX() + (p - viewStart) / visibleBeats * r.getWidth()); }
    double snapPpq (double p) const { p = std::max (0.0, p); return snapBtn.getToggleState() ? td::RegionList::snap (p, 0.25) : p; }
    double minLen() const { return snapBtn.getToggleState() ? 0.25 : 0.05; }

    int hitRegion (int x) const
    {
        for (int i = proc.model.count - 1; i >= 0; --i)
        { auto& r = proc.model.items[(size_t) i]; if (x >= ppqToX (r.startPpq) && x <= ppqToX (r.endPpq)) return i; }
        return -1;
    }
    td::Region* selRegion()
    { for (int i = 0; i < proc.model.count; ++i) if (proc.model.items[(size_t) i].id == selectedId) return &proc.model.items[(size_t) i]; return nullptr; }

    void remove (int idx)
    {
        auto& m = proc.model;
        for (int i = idx; i < m.count - 1; ++i) m.items[(size_t) i] = m.items[(size_t) i + 1];
        --m.count; selectedId = 0; commit();
    }
    void commit() { proc.commitModel(); repaint(); }

    void syncFromRegion (const td::Region& r)
    {
        mixS.setValue (r.mix, juce::dontSendNotification); p1S.setValue (r.p1, juce::dontSendNotification); p2S.setValue (r.p2, juce::dontSendNotification);
        mixS.updateText(); p1S.updateText(); p2S.updateText();
        selectedFx = r.fx; fxButtons[(int) r.fx].setToggleState (true, juce::dontSendNotification);
    }
    void pushSliders()
    { if (auto* r = selRegion()) { r->mix = (float) mixS.getValue(); r->p1 = (float) p1S.getValue(); r->p2 = (float) p2S.getValue(); commit(); } }

    void timerCallback() override
    {
        if (proc.uiPlaying.load())
        {
            const double p = proc.uiPpq.load();
            if (p < viewStart || p >= viewStart + visibleBeats) viewStart = std::floor (p / visibleBeats) * visibleBeats;
        }
        repaint (wave());
    }

    ToneDrawLikeProcessor& proc;
    NeonLook look;
    juce::TextButton fxButtons[td::kNumFx], clearBtn;
    juce::ToggleButton snapBtn;
    juce::Slider mixS, p1S, p2S;
    td::FxType selectedFx = td::FxType::Stutter;
    uint32_t selectedId = 0, lastId = 0;
    Drag dragMode = None; double dragGrab = 0.0;
    double viewStart = 0.0; static constexpr double visibleBeats = 32.0;
};
