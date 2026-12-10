#include "PluginEditor.h"
#include "../engine/PatternTools.h"

using namespace ps;

// Non-ASCII text must go through fromUTF8: juce::String (const char*) only accepts ASCII.
static juce::String U8 (const char* t) { return juce::String::fromUTF8 (t); }
/** Descriptive terms and techniques have a lineage rather than people who popularised them. */
static juce::String byLabel (const ps::PresetDef& d)
{
    const juce::String o (d.origin);
    return o.startsWith ("Descriptive term") || o.startsWith ("Technique") ? "Background: " : "Popularised by ";
}
static const juce::String dot1 = U8 (" \xc2\xb7 "), dot2 = U8 ("  \xc2\xb7  ");

//==============================================================================
SelectaLookAndFeel::SelectaLookAndFeel()
{
    setColour (juce::ResizableWindow::backgroundColourId, Col::bg);
    setColour (juce::TextButton::buttonColourId, Col::panel);
    setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff3a2f18));
    setColour (juce::TextButton::textColourOffId, Col::ink);
    setColour (juce::TextButton::textColourOnId, Col::gold2);
    setColour (juce::ComboBox::backgroundColourId, Col::panel);
    setColour (juce::ComboBox::outlineColourId, Col::edge);
    setColour (juce::ComboBox::textColourId, Col::ink);
    setColour (juce::ComboBox::arrowColourId, Col::mute);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff161616));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff3a2f18));
    setColour (juce::PopupMenu::highlightedTextColourId, Col::gold2);
    setColour (juce::PopupMenu::textColourId, Col::ink);
    setColour (juce::PopupMenu::headerTextColourId, Col::mute);
    setColour (juce::Label::textColourId, Col::ink);
    setColour (juce::Slider::thumbColourId, Col::gold);
    setColour (juce::Slider::trackColourId, Col::gold);
    setColour (juce::Slider::backgroundColourId, Col::off);
    setColour (juce::Slider::rotarySliderFillColourId, Col::gold);
    setColour (juce::Slider::rotarySliderOutlineColourId, Col::off);
    setColour (juce::Slider::textBoxTextColourId, Col::ink);
    setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    setColour (juce::Slider::textBoxBackgroundColourId, juce::Colours::transparentBlack);
    setColour (juce::ToggleButton::textColourId, Col::ink);
    setColour (juce::ToggleButton::tickColourId, Col::gold);
    setColour (juce::ToggleButton::tickDisabledColourId, Col::mute);
    setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff161616));
    setColour (juce::AlertWindow::textColourId, Col::ink);
    setColour (juce::AlertWindow::outlineColourId, Col::edge);
    setColour (juce::TextEditor::backgroundColourId, Col::panel);
    setColour (juce::TextEditor::textColourId, Col::ink);
    setColour (juce::TextEditor::outlineColourId, Col::edge);
    setColour (juce::TextEditor::focusedOutlineColourId, Col::gold);
    setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff3a2f18));
}

void SelectaLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    const auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (3);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) / 2, cx = b.getCentreX(), cy = b.getCentreY();
    const float ang = a0 + pos * (a1 - a0);
    juce::Path bgArc, valArc;
    bgArc.addCentredArc (cx, cy, r - 2, r - 2, 0, a0, a1, true);
    valArc.addCentredArc (cx, cy, r - 2, r - 2, 0, a0, ang, true);
    g.setColour (Col::off);
    g.strokePath (bgArc, juce::PathStrokeType (3.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
    g.strokePath (valArc, juce::PathStrokeType (3.f, juce::PathStrokeType::curved, juce::PathStrokeType::rounded));
    g.setColour (Col::ink);
    g.drawLine (cx, cy, cx + (r - 6) * std::sin (ang), cy - (r - 6) * std::cos (ang), 2.f);
}

void SelectaLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour& base, bool over, bool down)
{
    auto r = b.getLocalBounds().toFloat().reduced (0.5f);
    auto c = b.getToggleState() ? findColour (juce::TextButton::buttonOnColourId) : base;
    if (down) c = c.brighter (0.1f);
    g.setColour (c);
    g.fillRoundedRectangle (r, 5.f);
    g.setColour (b.getToggleState() ? juce::Colour (0xff5a4520) : (over ? juce::Colour (0xff4a4a4a) : Col::edge));
    g.drawRoundedRectangle (r, 5.f, 1.f);
}

juce::Font SelectaLookAndFeel::getTextButtonFont (juce::TextButton&, int h)
{
    return juce::Font (juce::FontOptions (juce::jmin (14.f, h * 0.55f)));
}

//==============================================================================
static float stepAlpha (const Step& s)
{
    return s.accent ? 1.f : (float) (0.22 + 0.74 * std::pow (s.velocity / 127.0, 1.3));
}

GridView::GridView (PullupSelectaEditor& e) : ed (e)
{
    for (int r = 0; r < kPads; ++r)
    {
        for (int k = 0; k < (int) Res::Count; ++k) res[(size_t) r].addItem (resLabel ((Res) k), k + 1);
        res[(size_t) r].onChange = [this, r]
        {
            const auto nr = (Res) (res[(size_t) r].getSelectedId() - 1);
            ed.proc.edit ([&] { if (ed.pattern().rows[(size_t) r].res != nr) ed.pattern().setResolution (r, nr); });
            if (r == ed.selPad) ed.selStep = -1;
            ed.refreshPanel();
            repaint();
        };
        addAndMakeVisible (res[(size_t) r]);

        for (auto* b : { &muteB[(size_t) r], &soloB[(size_t) r] })
        {
            b->setClickingTogglesState (true);
            addAndMakeVisible (b);
        }
        muteB[(size_t) r].setButtonText ("M");
        soloB[(size_t) r].setButtonText ("S");
        muteB[(size_t) r].onClick = [this, r] { ed.proc.edit ([&] { ed.proc.sampler.params[(size_t) r].mute = muteB[(size_t) r].getToggleState(); }); };
        soloB[(size_t) r].onClick = [this, r] { ed.proc.edit ([&] { ed.proc.sampler.params[(size_t) r].solo = soloB[(size_t) r].getToggleState(); }); };
    }
}

void GridView::refreshControls()
{
    for (int r = 0; r < kPads; ++r)
    {
        const bool shown = r < 8 || ed.bankBOpen;
        res[(size_t) r].setVisible (shown); muteB[(size_t) r].setVisible (shown); soloB[(size_t) r].setVisible (shown);
        res[(size_t) r].setSelectedId ((int) ed.pattern().rows[(size_t) r].res + 1, juce::dontSendNotification);
        muteB[(size_t) r].setToggleState (ed.proc.sampler.params[(size_t) r].mute, juce::dontSendNotification);
        soloB[(size_t) r].setToggleState (ed.proc.sampler.params[(size_t) r].solo, juce::dontSendNotification);
    }
    repaint();
}

void GridView::resized()
{
    for (int r = 0; r < kPads; ++r)
    {
        const int y = rowTop (r) + 2;
        res[(size_t) r].setBounds (nameW, y, resW - 8, rowH - 4);
        muteB[(size_t) r].setBounds (nameW + resW, y, 26, rowH - 4);
        soloB[(size_t) r].setBounds (nameW + resW + 30, y, 26, rowH - 4);
    }
}

juce::Rectangle<int> GridView::stepsArea (int r) const
{
    const int x = nameW + resW + msW + 8;
    return { x, rowTop (r) + 2, getWidth() - x - 4, rowH - 4 };
}

int GridView::rowAt (int y) const
{
    for (int r = 0; r < (ed.bankBOpen ? kPads : 8); ++r)
        if (y >= rowTop (r) && y < rowTop (r) + rowH) return r;
    return -1;
}

void GridView::paint (juce::Graphics& g)
{
    const auto& P = ed.pattern();
    g.setColour (Col::mute);
    g.setFont (juce::FontOptions (12.f));
    g.drawText ("Bank A" + dot2 + "pads 1-8", 4, 0, 300, headH, juce::Justification::centredLeft);
    {
        // Bank B header doubles as its open/close toggle.
        bool used = false;
        for (int r = 8; r < kPads && ! used; ++r)
            for (auto& [i, st] : P.rows[(size_t) r].steps) if (i < P.stepCount (r)) { used = true; break; }
        g.setColour (ed.bankBOpen ? Col::mute : Col::gold2);
        g.drawText (juce::String::fromUTF8 (ed.bankBOpen ? "\xe2\x96\xbe  " : "\xe2\x96\xb8  ") + "Bank B" + dot2 + "pads 9-16"
                        + (ed.bankBOpen ? juce::String() : dot2 + (used ? "used in this pattern: click to show" : "not used in this pattern: click to show")),
                    4, rowTop (8) - headH, 600, headH, juce::Justification::centredLeft);
        g.setColour (Col::mute);
    }

    for (int r = 0; r < (ed.bankBOpen ? kPads : 8); ++r)
    {
        const auto& pp = ed.proc.sampler.params[(size_t) r];
        const auto fam = Col::family (pp.family);
        const int y = rowTop (r);
        if (r == ed.selPad)
        {
            g.setColour (Col::panel);
            g.fillRoundedRectangle (0, (float) y, (float) getWidth(), (float) rowH, 5.f);
        }
        g.setColour (fam);
        g.fillRoundedRectangle (6, y + rowH / 2.f - 5, 10, 10, 3);
        g.setColour (r == ed.selPad ? Col::gold2 : Col::ink);
        g.setFont (juce::FontOptions (14.f, r == ed.selPad ? juce::Font::bold : juce::Font::plain));
        g.drawText (juce::String (pp.name), 24, y, nameW - 28, rowH, juce::Justification::centredLeft, true);

        const auto& row = P.rows[(size_t) r];
        const int rt = resTicks (row.res), per = kTicksBar / rt, i0 = ed.page * per, cnt = P.stepCount (r);
        const auto area = stepsArea (r);
        const int quarterGap = 5, gap = 3;
        const int beats = 4;
        const float cellW = (area.getWidth() - (beats - 1) * quarterGap - (per - 1) * gap) / (float) per;
        const int ph = ed.proc.sequencer.playhead[(size_t) r].load();
        float x = (float) area.getX();
        for (int k = 0; k < per; ++k)
        {
            if (k > 0 && (k * rt) % kPPQ == 0) x += quarterGap;
            const int idx = i0 + k;
            juce::Rectangle<float> cell (x, (float) area.getY(), cellW, (float) area.getHeight());
            x += cellW + gap;
            const bool disabled = idx >= cnt;
            auto it = row.steps.find (idx);
            const Step* st = it != row.steps.end() ? &it->second : nullptr;
            juce::Colour c = st ? fam.withAlpha (stepAlpha (*st)) : Col::off;
            if (disabled) c = Col::off.withAlpha (0.25f);
            if (idx == ph && ! disabled) c = st ? c.brighter (0.45f) : juce::Colour (0xff3e3e3e);
            g.setColour (c);
            if (st && ! disabled)
            {
                // Size follows velocity as well as brightness, so drags read at a glance.
                const float v = st->accent ? 1.f : (float) st->velocity / 127.f;
                const float sc = 0.5f + 0.5f * v;
                auto inner = cell.withSizeKeepingCentre (cell.getWidth() * sc, cell.getHeight() * sc);
                g.setColour (Col::off);
                g.fillRoundedRectangle (cell, 3.5f);
                g.setColour (c);
                g.fillRoundedRectangle (inner, 3.5f * sc);
            }
            else
                g.fillRoundedRectangle (cell, 3.5f);
            if (st && st->accent)
            {
                g.setColour (juce::Colours::white.withAlpha (0.4f));
                g.fillRect (cell.removeFromBottom (3).reduced (2, 0));
            }
            if (idx == ph && ! disabled)
            {
                g.setColour (Col::ink.withAlpha (0.6f));
                g.drawRoundedRectangle (cell.reduced (0.75f), 3.5f, 1.5f);
            }
            if (r == ed.selPad && idx == ed.selStep)
            {
                g.setColour (Col::ink);
                g.drawRoundedRectangle (cell.expanded (1.5f), 4.f, 1.5f);
            }
            if (st && r == dragRow && idx == dragIdx && dragMoved)
            {
                g.setColour (Col::ink);
                g.setFont (juce::FontOptions (11.f, juce::Font::bold));
                g.drawText (juce::String (st->velocity), cell.expanded (0, 14).withTrimmedBottom ((int) cell.getHeight() + 14), juce::Justification::centred);
            }
            if (st)
            {
                g.setColour (Col::bg);
                if (st->hasDetail()) g.fillEllipse (cell.getCentreX() - 2.5f, cell.getCentreY() - 2.5f, 5, 5);
                if (st->ratchet > 1)
                {
                    g.setFont (juce::FontOptions (10.f, juce::Font::bold));
                    g.drawText (juce::String::fromUTF8 ("\xc3\x97") + juce::String (st->ratchet), cell, juce::Justification::centred);
                }
            }
        }
    }
}

void GridView::mouseDown (const juce::MouseEvent& e)
{
    if (e.y >= rowTop (8) - headH && e.y < rowTop (8) && e.x < 600) { ed.setBankBOpen (! ed.bankBOpen); return; }
    const int r = rowAt (e.y);
    if (r < 0) return;
    if (e.x < nameW) { ed.selectPad (r, true); return; }
    const auto area = stepsArea (r);
    if (! area.contains (e.getPosition())) return;

    const auto& P = ed.pattern();
    const int rt = resTicks (P.rows[(size_t) r].res), per = kTicksBar / rt;
    const int k = juce::jlimit (0, per - 1, (int) ((e.x - area.getX()) * per / (float) area.getWidth()));
    const int idx = ed.page * per + k;
    if (idx >= P.stepCount (r)) return;

    if (e.mods.isPopupMenu() || e.mods.isAltDown()) { ed.selectStep (r, idx); return; }

    // New hits appear straight away (so a drag can shape them); existing hits are removed on release only if not dragged.
    auto& steps = ed.pattern().rows[(size_t) r].steps;
    dragRow = r; dragIdx = idx; dragMoved = false;
    dragCreated = steps.count (idx) == 0;
    if (dragCreated) ed.toggleStep (r, idx);
    dragStartVel = steps.count (idx) ? steps.at (idx).velocity : 100;
}

void GridView::mouseDrag (const juce::MouseEvent& e)
{
    if (dragRow < 0) return;
    const int dy = -e.getDistanceFromDragStartY();
    if (! dragMoved && std::abs (dy) < 4) return;
    dragMoved = true;
    // About 1 velocity per pixel; hold Shift for fine control.
    const float perPx = e.mods.isShiftDown() ? 0.25f : 1.f;
    const int v = juce::jlimit (1, 127, dragStartVel + (int) std::lround (dy * perPx));
    ed.proc.edit ([&]
    {
        auto& steps = ed.pattern().rows[(size_t) dragRow].steps;
        if (auto it = steps.find (dragIdx); it != steps.end()) it->second.velocity = v;
    });
    repaint();
}

void GridView::mouseUp (const juce::MouseEvent&)
{
    if (dragRow < 0) return;
    const int r = dragRow, idx = dragIdx;
    dragRow = dragIdx = -1;
    if (! dragMoved && ! dragCreated) ed.toggleStep (r, idx); // plain click on a hit: remove it
    if (dragMoved && r == ed.selPad && idx == ed.selStep) ed.refreshPanel();
    repaint();
}

//==============================================================================
void WaveView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    g.setColour (juce::Colour (0xff141414));
    g.fillRoundedRectangle (b, 6.f);
    const auto set = ed.proc.sampler.samples[(size_t) ed.selPad];
    if (! set) return;
    const auto& p = ed.proc.sampler.params[(size_t) ed.selPad];
    const auto& d = set->original;
    const int W = getWidth(), H = getHeight(), n = d.frames();
    if (n < 2 || W < 2) return;
    // Colour follows intensity: quiet parts sage, mid bone, loud peaks coral.
    float peak = 1e-6f;
    for (float v : d.left) peak = juce::jmax (peak, std::abs (v));
    auto heat = [] (float t)
    {
        // Higher contrast: deep sage for the quiet tail, through sage and gold, to bright coral at the peaks.
        const juce::Colour c[] { juce::Colour (0xff2f4a2a), juce::Colour (0xff8fb07a), juce::Colour (0xffd9a441), juce::Colour (0xffff6b3d) };
        t = std::pow (juce::jlimit (0.f, 1.f, t), 0.75f) * 3.f;
        const int k = juce::jmin (2, (int) t);
        return c[k].interpolatedWith (c[k + 1], t - (float) k);
    };
    for (int x = 0; x < W; ++x)
    {
        const int a = (int) ((double) x / W * n), z = juce::jmin (n, (int) ((double) (x + 1) / W * n));
        float mx = 0;
        for (int i = a; i < z; ++i) mx = juce::jmax (mx, std::abs (d.left[(size_t) i]));
        const float fx = (float) x / W;
        g.setColour (p.sliceOn || (fx >= p.start && fx <= p.end) ? heat (juce::jlimit (0.f, 1.f, mx / peak)) : juce::Colour (0xff3a3a3a));
        const float h = juce::jmax (1.f, mx * H * 0.46f);
        g.fillRect ((float) x, H / 2.f - h, 1.f, h * 2);
    }
    if (p.sliceOn)
    {
        const auto pts = slicePoints (p, *set);
        g.setFont (juce::FontOptions (10.f));
        for (size_t i = 0; i < pts.size(); ++i)
        {
            const float x = (float) pts[i] * W;
            g.setColour (Col::mute);
            g.fillRect (x, 0.f, 1.f, (float) H);
            if (pts.size() <= 32) { g.setColour (Col::ink); g.drawText (juce::String ((int) i + 1), (int) x + 3, 2, 20, 12, juce::Justification::left); }
        }
    }
    else
    {
        g.setColour (Col::ink);
        g.fillRect (p.start * W, 0.f, 1.5f, (float) H);
        g.fillRect (p.end * W - 1.5f, 0.f, 1.5f, (float) H);
    }
}

//==============================================================================
PullupSelectaEditor::PullupSelectaEditor (PullupSelectaProcessor& p) : AudioProcessorEditor (p), proc (p)
{
    setLookAndFeel (&lnf);
    buildTopBar();
    addAndMakeVisible (grid);
    addAndMakeVisible (wave);
    buildPanel();

    proc.onStateRestored = [this] { rebuildPresetMenu(); autoBankB(); refreshAll(); };

    setResizable (true, true);
    setResizeLimits (1180, 600, 2000, 1400);
    setSize (1240, 860);
    autoBankB();
    refreshAll();
    startTimerHz (30);
}

PullupSelectaEditor::~PullupSelectaEditor()
{
    proc.onStateRestored = nullptr;
    setLookAndFeel (nullptr);
}

void PullupSelectaEditor::buildTopBar()
{
    playB.setColour (juce::TextButton::buttonColourId, Col::gold);
    playB.setColour (juce::TextButton::textColourOffId, Col::bg);
    playB.onClick = [this]
    {
        proc.internalPlaying = ! proc.internalPlaying.load();
        if (! proc.internalPlaying) selStep = selStep; // keep selection
    };
    addAndMakeVisible (playB);

    auto setupBar = [this] (juce::Slider& s, juce::Label& l, const juce::String& name)
    {
        s.setSliderStyle (juce::Slider::LinearBar);
        s.setTextBoxStyle (juce::Slider::TextBoxRight, false, 0, 0);
        s.setColour (juce::Slider::trackColourId, Col::gold.withAlpha (0.55f));
        l.setText (name, juce::dontSendNotification);
        l.setColour (juce::Label::textColourId, Col::mute);
        l.setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (s);
        addAndMakeVisible (l);
    };
    setupBar (bpm, bpmL, "BPM");
    bpm.setRange (60, 200, 1);
    bpm.setValue (proc.internalBpm.load(), juce::dontSendNotification);
    bpm.onValueChange = [this] { proc.internalBpm = bpm.getValue(); };
    setupBar (grooveAmt, grooveAmtL, "Amount");
    setupBar (humanize, humanizeL, "Humanize");
    setupBar (skip, skipL, "Skip");
    setupBar (master, masterL, "Master");
    grooveAmt.setTextValueSuffix ("%");
    humanize.setTextValueSuffix ("%");
    grooveAmtA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "grooveAmount", grooveAmt);
    humanizeA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "humanize", humanize);
    skipA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "skip", skip);
    masterA = std::make_unique<juce::AudioProcessorValueTreeState::SliderAttachment> (proc.params, "master", master);
    master.textFromValueFunction = [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; };
    master.updateText();
    skip.textFromValueFunction = [] (double v) { return juce::String (v < 33 ? "4x4" : v < 50 ? "drop beat 4" : v < 66 ? "skipping" : "2-step"); };
    skip.updateText();

    hostL.setColour (juce::Label::textColourId, Col::mute);
    hostL.setFont (juce::FontOptions (12.f));
    addAndMakeVisible (hostL);

    for (int i = 0; i < kSlots; ++i)
    {
        auto& b = slots[(size_t) i];
        b.setButtonText (juce::String::charToString ((juce::juce_wchar) ('A' + i)));
        b.setTooltip ("Pattern " + juce::String::charToString ((juce::juce_wchar) ('A' + i)) + ". While playing, the switch waits for the end of the current pattern. MIDI C3-G3 also switch.");
        b.onClick = [this, i]
        {
            const bool running = proc.sequencer.running.load();
            proc.edit ([&] { proc.sequencer.selectSlot (i, ! running); });
            if (! running) { selStep = -1; page = 0; refreshAll(); }
        };
        addAndMakeVisible (b);
    }
    for (int i = 0; i < 4; ++i)
    {
        auto& b = pages[(size_t) i];
        b.setButtonText (juce::String (i + 1));
        b.setTooltip ("Show and edit bar " + juce::String (i + 1) + " of this pattern");
        b.onClick = [this, i]
        {
            page = i;
            if (proc.sequencer.running.load()) followT.setToggleState (false, juce::dontSendNotification); // editing another bar while playing
            grid.repaint();
            refreshAll();
        };
        addChildComponent (b);
    }
    for (auto* l : { &patternL, &barL })
    {
        l->setColour (juce::Label::textColourId, Col::mute);
        l->setJustificationType (juce::Justification::centredRight);
        addAndMakeVisible (l);
    }
    patternL.setText ("Pattern", juce::dontSendNotification);
    barL.setText ("Bar", juce::dontSendNotification);
    followT.setToggleState (true, juce::dontSendNotification);
    followT.setTooltip ("While playing, show the bar under the playhead");
    addAndMakeVisible (followT);

    for (int n : { 4, 8, 12, 16, 24, 32, 48, 64 }) lengthBox.addItem (juce::String (n) + " steps", n);
    lengthBox.onChange = [this]
    {
        const int n = lengthBox.getSelectedId();
        if (n > 0) proc.edit ([&] { extendPattern (pattern(), n); }); // longer patterns repeat the beat into the new bars
        page = 0;
        refreshAll();
    };
    addAndMakeVisible (lengthBox);

    grooveBox.addItemList (proc.params.getParameter ("groove")->getAllValueStrings(), 1);
    grooveA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.params, "groove", grooveBox);
    addAndMakeVisible (grooveBox);

    reseedB.setButtonText ("Re-roll");
    reseedB.setTooltip ("Humanize nudges each hit by a small, fixed random amount, so the loop feels the same every time round. Re-roll picks a new set of nudges: same amount, different feel.");
    reseedB.onClick = [this] { proc.humanizeSeed = proc.humanizeSeed.load() * 16807u + 11u; showMessage ("Humanize re-rolled: same amount, a new set of timing and velocity nudges."); };
    addAndMakeVisible (reseedB);

    fillB.onClick = [this]
    {
        proc.fillArmRequest = true;
        if (! proc.sequencer.running.load()) showMessage ("Fill armed. It plays once the pattern is running and lands on the next bar line.");
    };
    fillB.setTooltip ("Tap to arm a fill. It plays so it ends on the next bar line (longer fills start at the next bar). MIDI C4 also arms a fill.");
    addAndMakeVisible (fillB);

    // Fill type: random modes, the pattern's own Fill steps, then every fill grouped by style.
    {
        const auto names = fillChoiceNames();
        // Random modes at the top level; every fill in Style > Level submenus. The order must match the
        // fillChoice parameter (the attachment maps by item index, counted depth-first through submenus).
        auto* root = fillBox.getRootMenu();
        root->addSectionHeader ("Random");
        for (int i = 0; i < FirstFill; ++i) root->addItem (i + 1, juce::String::fromUTF8 (names[(size_t) i].c_str()));
        root->addSectionHeader ("Choose a fill");
        for (size_t i = 0; i < fills().size();)
        {
            const auto style = fills()[i].style;
            juce::PopupMenu styleMenu;
            while (i < fills().size() && fills()[i].style == style)
            {
                const auto level = fills()[i].level;
                juce::PopupMenu levelMenu;
                for (; i < fills().size() && fills()[i].style == style && fills()[i].level == level; ++i)
                    levelMenu.addItem (FirstFill + (int) i + 1, juce::String (fills()[i].name));
                styleMenu.addSubMenu (juce::String (level), levelMenu);
            }
            root->addSubMenu (juce::String (style), styleMenu);
        }
        fillA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.params, "fillChoice", fillBox);
        fillBox.setTooltip ("Which fill plays when you tap Fill or when an auto fill comes round");
        addAndMakeVisible (fillBox);

        autoFillBox.addItemList (proc.params.getParameter ("autoFill")->getAllValueStrings(), 1);
        autoFillA = std::make_unique<juce::AudioProcessorValueTreeState::ComboBoxAttachment> (proc.params, "autoFill", autoFillBox);
        autoFillBox.setTooltip ("Play a fill automatically so it ends every 4, 8 or 16 bars");
        addAndMakeVisible (autoFillBox);
    }

    // Presets, grouped by family
    {
        rebuildPresetMenu();
        presetBox.setTextWhenNothingSelected ("Preset: none");
        presetBox.onChange = [this] { loadPresetFromCombo(); };
        addAndMakeVisible (presetBox);
        prevPreset.onClick = [this] { stepPreset (-1); };
        nextPreset.onClick = [this] { stepPreset (1); };
        prevPreset.setTooltip ("Previous preset");
        nextPreset.setTooltip ("Next preset");
        addAndMakeVisible (prevPreset);
        addAndMakeVisible (nextPreset);
        presetBox.addMouseListener (this, true); // right-click the preset name for Write, Duplicate, Rename, Delete
        writeB.setTooltip ("Save the current pattern to your User presets. Factory presets are never overwritten.");
        writeB.onClick = [this] { writePreset(); };
        mutateB.setTooltip ("Make a few small, genre-safe changes: velocities, ghost notes, hat moves, chance and the odd roll. The kick on the beat and the backbeat never move.");
        mutateB.onClick = [this] { mutate(); };
        addAndMakeVisible (writeB);
        addAndMakeVisible (mutateB);
        feelT.setToggleState (true, juce::dontSendNotification);
        addAndMakeVisible (feelT);
    }
    compA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.params, "busComp", compT);
    addAndMakeVisible (compT);
}

// Menu IDs: factory presets 1..N, Init and the user actions in the 9000s, user presets from 10000.
namespace MenuId { enum : int { Init = 9000, Write, Duplicate, Rename, Delete, FirstUser = 10000 }; }

void PullupSelectaEditor::rebuildPresetMenu()
{
    refreshing = true;
    presetBox.clear (juce::dontSendNotification);
    userNames = proc.userPresetNames();
    auto* root = presetBox.getRootMenu();

    const bool isUser = ! pattern().userPreset.empty();
    juce::PopupMenu user;
    user.addItem (MenuId::Init, "Init (empty pattern)");
    if (! userNames.isEmpty()) user.addSeparator();
    for (int i = 0; i < userNames.size(); ++i) user.addItem (MenuId::FirstUser + i, userNames[i]);
    user.addSeparator();
    user.addItem (MenuId::Write, isUser ? "Write (save over this user preset)..." : "Write to User...");
    user.addItem (MenuId::Duplicate, "Duplicate to User...");
    user.addItem (MenuId::Rename, "Rename this user preset...", isUser);
    user.addItem (MenuId::Delete, "Delete this user preset...", isUser);
    root->addSubMenu ("User  (" + juce::String (userNames.size()) + ")", user);
    root->addSeparator();

    for (auto& fam : presetFamilies())
    {
        juce::PopupMenu sub;
        int count = 0;
        for (size_t i = 0; i < presets().size(); ++i)
            if (fam == presets()[i].def.family)
            {
                const auto& pr = presets()[i];
                sub.addItem ((int) i + 1, U8 (pr.def.name) + "   " + juce::String (pr.def.bpm) + " BPM" + dot1 + "D" + juce::String (pr.density));
                ++count;
            }
        root->addSubMenu (juce::String (fam) + "  (" + juce::String (count) + ")", sub);
    }
    refreshing = false;
    updatePresetCombo();
}

void PullupSelectaEditor::loadPresetFromCombo()
{
    const int id = presetBox.getSelectedId();
    if (id <= 0 || refreshing) return;
    const bool feel = feelT.getToggleState();

    if (id == MenuId::Write)     { updatePresetCombo(); writePreset(); return; }
    if (id == MenuId::Duplicate) { updatePresetCombo(); duplicatePreset(); return; }
    if (id == MenuId::Rename)    { updatePresetCombo(); renamePreset(); return; }
    if (id == MenuId::Delete)    { updatePresetCombo(); deletePreset(); return; }

    if (id == MenuId::Init)
    {
        proc.loadInit();
        showMessage ("Init: an empty pattern. Program it, then Write it to your User presets.");
    }
    else if (id >= MenuId::FirstUser)
    {
        const auto name = userNames[id - MenuId::FirstUser];
        if (! proc.loadUserPreset (name, feel)) showMessage ("Couldn't read the user preset \"" + name + "\".");
        else showMessage ("User preset: " + name);
    }
    else if (id <= (int) presets().size())
    {
        proc.loadPreset (id - 1, feel);
        const auto& pr = presets()[(size_t) id - 1].def;
        juce::String info = U8 (pr.name) + dot2 + U8 (pr.origin);
        if (*pr.popularisedBy) info << dot2 << byLabel (pr) << U8 (pr.popularisedBy);
        else info << dot2 << U8 (pr.description);
        showMessage (info);
        messageTicks = 30 * 9;
    }
    if (feel) bpm.setValue (proc.internalBpm.load(), juce::dontSendNotification);
    selStep = -1;
    page = 0;
    autoBankB();
    rebuildPresetMenu();
    refreshAll();
}

void PullupSelectaEditor::stepPreset (int d)
{
    const int n = (int) presets().size(), cur = pattern().userPreset.empty() ? pattern().preset : -1;
    const int next = cur < 0 ? (d > 0 ? 0 : n - 1) : (cur + d + n) % n;
    presetBox.setSelectedId (next + 1, juce::sendNotificationSync);
}

void PullupSelectaEditor::updatePresetCombo()
{
    refreshing = true;
    const int slot = proc.sequencer.currentSlot();
    presetBox.setText (proc.presetDisplayName (slot), juce::dontSendNotification);
    refreshing = false;
    lastShownName = presetBox.getText();
    const auto& P = pattern();
    juce::String tip ("Browse presets. Right-click for Write, Duplicate, Rename and Delete.");
    if (! P.userPreset.empty()) tip = "User preset: " + U8 (P.userPreset.c_str()) + "\nRight-click to write, duplicate, rename or delete it.";
    else if (P.preset >= 0)
    {
        const auto& d = presets()[(size_t) P.preset].def;
        tip = U8 (d.name) + "\n" + U8 (d.origin) + "\n" + U8 (d.description);
        if (*d.popularisedBy) tip << "\n" << byLabel (d) << U8 (d.popularisedBy);
        if (*d.keyRecord) tip << "\nKey record: " << U8 (d.keyRecord);
        tip << "\nSources: docs/PRESETS.md\nRight-click to duplicate it to your User presets.";
    }
    if (proc.isModified (slot)) tip << "\n* Changed since it was loaded: Write to keep the changes.";
    presetBox.setTooltip (tip);
}

//==============================================================================
// User presets. Factory presets are read-only: writing one always makes a new user preset.

juce::String PullupSelectaEditor::defaultSaveName() const
{
    const auto& P = proc.patterns[(size_t) proc.sequencer.currentSlot()];
    juce::String base = ! P.userPreset.empty() ? U8 (P.userPreset.c_str())
                      : P.preset >= 0 ? U8 (presets()[(size_t) P.preset].def.name)
                      : juce::String ("My pattern");
    return base + "*";
}

void PullupSelectaEditor::askName (const juce::String& title, const juce::String& message, const juce::String& initial,
                                   const juce::String& okText, std::function<void (const juce::String&)> onOk)
{
    auto* w = new juce::AlertWindow (title, message, juce::MessageBoxIconType::NoIcon, this);
    w->addTextEditor ("name", initial, "Name");
    w->addButton (okText, 1, juce::KeyPress (juce::KeyPress::returnKey));
    w->addButton ("Cancel", 0, juce::KeyPress (juce::KeyPress::escapeKey));
    juce::Component::SafePointer<PullupSelectaEditor> safe (this);
    w->enterModalState (true, juce::ModalCallbackFunction::create ([safe, w, onOk] (int result)
    {
        std::unique_ptr<juce::AlertWindow> owner (w);
        const auto name = w->getTextEditorContents ("name").trim();
        if (safe != nullptr && result == 1 && name.isNotEmpty()) onOk (name);
    }), false);
}

void PullupSelectaEditor::confirm (const juce::String& title, const juce::String& message, const juce::String& okText,
                                   std::function<void()> onOk)
{
    juce::Component::SafePointer<PullupSelectaEditor> safe (this);
    juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                      .withIconType (juce::MessageBoxIconType::WarningIcon)
                                      .withTitle (title)
                                      .withMessage (message)
                                      .withButton (okText, 1)
                                      .withButton ("Cancel", 0)
                                      .withAssociatedComponent (this),
                                  [safe, onOk] (int result) { if (safe != nullptr && result == 1) onOk(); });
}

void PullupSelectaEditor::saveAs (const juce::String& name)
{
    auto doSave = [this, name]
    {
        const auto err = proc.saveUserPreset (name);
        showMessage (err.isEmpty() ? "Saved \"" + name + "\" to your User presets." : err);
        rebuildPresetMenu();
    };
    if (proc.userPresetExists (name))
        confirm ("Overwrite \"" + name + "\"?", "A user preset with this name already exists. Replace it with the current pattern?", "Overwrite", doSave);
    else doSave();
}

void PullupSelectaEditor::writePreset()
{
    const auto& P = pattern();
    if (! P.userPreset.empty())
    {
        const auto name = U8 (P.userPreset.c_str());
        confirm ("Write \"" + name + "\"?", "This saves over your user preset \"" + name + "\" with the current pattern. This can't be undone.",
                 "Write", [this, name] { saveAs (name); });
        return;
    }
    askName ("Write to User", "Factory presets can't be changed, so this saves a new user preset.", defaultSaveName(), "Save",
             [this] (const juce::String& n) { saveAs (n); });
}

void PullupSelectaEditor::duplicatePreset()
{
    const auto& P = pattern();
    const auto base = ! P.userPreset.empty() ? U8 (P.userPreset.c_str()) : P.preset >= 0 ? U8 (presets()[(size_t) P.preset].def.name) : juce::String ("My pattern");
    askName ("Duplicate to User", "Save a copy of the current pattern as a new user preset.", base + " copy", "Duplicate",
             [this] (const juce::String& n) { saveAs (n); });
}

void PullupSelectaEditor::renamePreset()
{
    const auto& P = pattern();
    if (P.userPreset.empty()) { showMessage ("Only user presets can be renamed. Duplicate a factory preset to User first."); return; }
    const auto from = U8 (P.userPreset.c_str());
    askName ("Rename user preset", "New name for \"" + from + "\":", from, "Rename", [this, from] (const juce::String& to)
    {
        const auto err = proc.renameUserPreset (from, to);
        showMessage (err.isEmpty() ? "Renamed to \"" + to + "\"." : err);
        rebuildPresetMenu();
    });
}

void PullupSelectaEditor::deletePreset()
{
    const auto& P = pattern();
    if (P.userPreset.empty()) { showMessage ("Factory presets can't be deleted."); return; }
    const auto name = U8 (P.userPreset.c_str());
    confirm ("Delete \"" + name + "\"?", "This removes the user preset file. The pattern stays in this slot until you change it.", "Delete", [this, name]
    {
        proc.deleteUserPreset (name);
        showMessage ("Deleted \"" + name + "\".");
        rebuildPresetMenu();
    });
}

void PullupSelectaEditor::showPresetContextMenu()
{
    const bool isUser = ! pattern().userPreset.empty();
    juce::PopupMenu m;
    m.addSectionHeader (proc.presetDisplayName (proc.sequencer.currentSlot()));
    m.addItem (1, isUser ? "Write (save over this preset)..." : "Write to User...");
    m.addItem (2, "Duplicate to User...");
    m.addItem (3, "Rename...", isUser);
    m.addItem (4, "Delete...", isUser);
    juce::Component::SafePointer<PullupSelectaEditor> safe (this);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (&presetBox), [safe] (int r)
    {
        if (safe == nullptr) return;
        if (r == 1) safe->writePreset();
        else if (r == 2) safe->duplicatePreset();
        else if (r == 3) safe->renamePreset();
        else if (r == 4) safe->deletePreset();
    });
}

void PullupSelectaEditor::mouseDown (const juce::MouseEvent& e)
{
    if (e.mods.isPopupMenu() && (e.eventComponent == &presetBox || presetBox.isParentOf (e.eventComponent)))
        showPresetContextMenu();
}

void PullupSelectaEditor::setBankBOpen (bool open)
{
    if (open == bankBOpen) return;
    bankBOpen = open;
    const int delta = GridView::rowH * 8 * (open ? 1 : -1);
    grid.refreshControls();
    setSize (getWidth(), juce::jlimit (600, 1400, getHeight() + delta));
    resized();
    repaint();
}

void PullupSelectaEditor::autoBankB()
{
    // Bank B opens when the pattern uses it and folds away when it doesn't.
    const auto& P = pattern();
    bool used = false;
    for (int r = 8; r < kPads && ! used; ++r)
        for (auto& [i, st] : P.rows[(size_t) r].steps)
            if (i < P.stepCount (r)) { used = true; break; }
    if (selPad >= 8 && ! used) selPad = 0;
    setBankBOpen (used);
}

void PullupSelectaEditor::mutate()
{
    int n = 0;
    proc.edit ([&] { n = mutatePattern (pattern(), (uint32_t) juce::Random::getSystemRandom().nextInt()); });
    selStep = -1;
    refreshAll();
    showMessage ("Mutated: " + juce::String (n) + " small changes. The kick on the beat and the backbeat stay put. Write to keep it.");
}

PullupSelectaEditor::Knob* PullupSelectaEditor::addKnob (std::vector<std::unique_ptr<Knob>>& group, const juce::String& name, double lo, double hi, double step, double mid)
{
    auto k = std::make_unique<Knob>();
    k->s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    k->s.setRange (lo, hi, step);
    if (mid > lo && mid < hi) k->s.setSkewFactorFromMidPoint (mid);
    k->l.setText (name, juce::dontSendNotification);
    k->l.setJustificationType (juce::Justification::centred);
    k->l.setColour (juce::Label::textColourId, Col::mute);
    k->l.setFont (juce::FontOptions (12.f));
    addChildComponent (k->s);
    addChildComponent (k->l);
    group.push_back (std::move (k));
    return group.back().get();
}

void PullupSelectaEditor::buildPanel()
{
    const char* names[] { "Pad", "Step", "Mix", "Core" };
    tabs[3].setTooltip ("Core recording: build a kit from a long recording (a walk, the kitchen, a bath...). Every sound in it is found and sorted by type.");
    for (int i = 0; i < 4; ++i)
    {
        tabs[(size_t) i].setButtonText (names[i]);
        tabs[(size_t) i].onClick = [this, i] { setTab (i); };
        addAndMakeVisible (tabs[(size_t) i]);
    }
    panelTitle.setColour (juce::Label::textColourId, Col::gold2);
    panelTitle.setFont (juce::FontOptions (15.f, juce::Font::bold));
    addAndMakeVisible (panelTitle);
    message.setColour (juce::Label::textColourId, Col::gold2);
    message.setFont (juce::FontOptions (13.f));
    message.setMinimumHorizontalScale (0.6f); // long load summaries squeeze rather than truncate
    message.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (message);
    lockInfo.setColour (juce::Label::textColourId, Col::mute);
    lockInfo.setFont (juce::FontOptions (12.f));
    addChildComponent (lockInfo);

    // Pad tab: knobs write to the pad, or lock to the selected step when one is selected.
    struct PadKnobDef { const char* name; double lo, hi, step, mid; int lock; };
    const PadKnobDef defs[] {
        { "Tune", -24, 24, 0.1, 0, (int) LockParam::Tune },       { "Start", 0, 0.99, 0.001, 0, (int) LockParam::Start },
        { "End", 0.01, 1, 0.001, 0, -1 },                         { "Attack", 0, 200, 1, 20, -1 },
        { "Decay", 10, 4000, 1, 500, (int) LockParam::Decay },    { "Cutoff", 40, 20000, 1, 1000, (int) LockParam::Cutoff },
        { "Resonance", 0.1, 18, 0.1, 2, (int) LockParam::Resonance }, { "Drive", 0, 1, 0.01, 0, (int) LockParam::Drive },
    };
    for (int i = 0; i < 8; ++i)
    {
        auto* k = addKnob (padKnobs, defs[i].name, defs[i].lo, defs[i].hi, defs[i].step, defs[i].mid);
        const int lock = defs[i].lock;
        k->s.onValueChange = [this, i, k, lock]
        {
            if (refreshing) return;
            const float v = (float) k->s.getValue();
            proc.edit ([&]
            {
                auto& row = pattern().rows[(size_t) selPad];
                auto it = selStep >= 0 ? row.steps.find (selStep) : row.steps.end();
                if (lock >= 0 && it != row.steps.end()) { it->second.setLock ((LockParam) lock, v); return; }
                auto& p = proc.sampler.params[(size_t) selPad];
                float* fields[] { &p.tune, &p.start, &p.end, &p.attackMs, &p.decayMs, &p.cutoff, &p.resonance, &p.drive };
                *fields[i] = v;
            });
            if (lock >= 0 && selStep >= 0) { k->l.setColour (juce::Label::textColourId, Col::gold2); grid.repaint(); }
            if (i <= 2) wave.repaint();
        };
    }
    for (auto* c : std::initializer_list<juce::ComboBox*> { &filterBox, &vintageBox, &modeBox, &slicesBox, &condBox, &sliceSelBox, &chokeBox, &familyBox })
        addChildComponent (c);
    filterBox.addItemList ({ "Low-pass", "High-pass", "Band-pass" }, 1);
    filterBox.onChange = [this]
    {
        if (refreshing) return;
        const auto ft = (FilterType) (filterBox.getSelectedId() - 1);
        proc.edit ([&] { auto& p = proc.sampler.params[(size_t) selPad]; p.filter = ft; p.cutoff = ft == FilterType::LowPass ? 20000.f : ft == FilterType::HighPass ? 40.f : 1000.f; });
        refreshPanel();
    };
    vintageBox.addItemList ({ "Vintage: off", "MPC60 style", "SP-1200 style", "S950 style" }, 1);
    vintageBox.onChange = [this] { if (! refreshing) proc.setVintage (selPad, (Vintage) (vintageBox.getSelectedId() - 1)); };
    modeBox.addItemList ({ "One-shot", "Gated" }, 1);
    modeBox.onChange = [this] { if (! refreshing) proc.edit ([&] { proc.sampler.params[(size_t) selPad].gated = modeBox.getSelectedId() == 2; }); };
    slicesBox.addItem ("4 slices", 4); slicesBox.addItem ("8 slices", 8); slicesBox.addItem ("16 slices", 16); slicesBox.addItem ("32 slices", 32); slicesBox.addItem ("Auto slices", 100);
    slicesBox.onChange = [this]
    {
        if (refreshing) return;
        const int id = slicesBox.getSelectedId();
        proc.edit ([&] { proc.sampler.params[(size_t) selPad].sliceCount = id == 100 ? 0 : id; });
        wave.repaint();
    };
    for (auto* t : { &reverseT, &sliceT, &accentT, &grooveT }) addChildComponent (t);
    reverseT.onClick = [this] { if (! refreshing) proc.edit ([&] { proc.sampler.params[(size_t) selPad].reverse = reverseT.getToggleState(); }); };
    sliceT.onClick = [this] { if (! refreshing) proc.edit ([&] { proc.sampler.params[(size_t) selPad].sliceOn = sliceT.getToggleState(); }); wave.repaint(); };
    sliceFade.setSliderStyle (juce::Slider::LinearBar);
    sliceFade.setRange (0, 50, 1);
    sliceFade.setColour (juce::Slider::trackColourId, Col::gold.withAlpha (0.55f));
    sliceFade.textFromValueFunction = [] (double v) { return "Fade " + juce::String ((int) v) + " ms"; };
    sliceFade.setTooltip ("Fades the end of every hit wherever it gets cut short (end point, slice edge, decay, gate or choke), and the start of slices, so nothing clicks. Around 5-15 ms keeps the punch; 0 is a hard cut.");
    sliceFade.onValueChange = [this] { if (! refreshing) proc.edit ([&] { proc.sampler.params[(size_t) selPad].sliceFadeMs = (float) sliceFade.getValue(); }); };
    addChildComponent (sliceFade);
    for (auto* b : { &loadB, &resetB, &clearLocksB, &deleteB }) addChildComponent (b);
    loadB.onClick = [this]
    {
        chooser = std::make_unique<juce::FileChooser> ("Load samples starting at " + juce::String (proc.sampler.params[(size_t) selPad].name)
                                                           + " (pick several files or a folder to fill the following pads)",
                                                       juce::File(), proc.formats.getWildcardForAllFormats());
        const int flags = juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles
                        | juce::FileBrowserComponent::canSelectDirectories | juce::FileBrowserComponent::canSelectMultipleItems;
        chooser->launchAsync (flags, [this] (const juce::FileChooser& fc)
        {
            const auto picked = fc.getResults();
            if (picked.isEmpty()) return;
            loadFiles (selPad, picked);
        });
    };
    resetB.onClick = [this] { proc.restorePlaceholder (selPad); refreshAll(); };

    // Step tab
    struct StepKnobDef { const char* name; double lo, hi; };
    const StepKnobDef sdefs[] { { "Velocity", 1, 127 }, { "Probability", 0, 100 }, { "Ratchet", 1, 8 }, { "Pitch", -24, 24 }, { "Gate", 1, 100 }, { "Nudge ms", -30, 30 } };
    for (int i = 0; i < 6; ++i)
    {
        auto* k = addKnob (stepKnobs, sdefs[i].name, sdefs[i].lo, sdefs[i].hi, 1);
        k->s.onValueChange = [this, i, k]
        {
            if (refreshing) return;
            const int v = (int) k->s.getValue();
            proc.edit ([&]
            {
                auto& row = pattern().rows[(size_t) selPad];
                auto it = row.steps.find (selStep);
                if (it == row.steps.end()) return;
                int* f[] { &it->second.velocity, &it->second.probability, &it->second.ratchet, &it->second.pitch, &it->second.gate, &it->second.nudgeMs };
                *f[i] = v;
            });
            grid.repaint();
        };
    }
    condBox.addItem ("Always", 1);
    const std::pair<int, int> ab[] { { 1, 2 }, { 2, 2 }, { 1, 4 }, { 2, 4 }, { 3, 4 }, { 4, 4 }, { 1, 8 }, { 8, 8 } };
    for (int i = 0; i < 8; ++i) condBox.addItem (juce::String (ab[i].first) + ":" + juce::String (ab[i].second), 10 + i);
    condBox.addItem ("Fill", 2); condBox.addItem ("Not fill", 3); condBox.addItem ("First", 4); condBox.addItem ("Not first", 5);
    condBox.onChange = [this, ab]
    {
        if (refreshing) return;
        const int id = condBox.getSelectedId();
        proc.edit ([&]
        {
            auto& row = pattern().rows[(size_t) selPad];
            auto it = row.steps.find (selStep);
            if (it == row.steps.end()) return;
            auto& c = it->second.cond;
            if (id >= 10) { c.type = CondType::AofB; c.a = ab[id - 10].first; c.b = ab[id - 10].second; }
            else c.type = (CondType) (id == 1 ? 0 : id);
        });
        grid.repaint();
    };
    sliceSelBox.onChange = [this]
    {
        if (refreshing) return;
        const int id = sliceSelBox.getSelectedId();
        proc.edit ([&] { auto& row = pattern().rows[(size_t) selPad]; if (auto it = row.steps.find (selStep); it != row.steps.end()) it->second.slice = id <= 1 ? -1 : id - 2; });
        grid.repaint();
        wave.repaint();
    };
    accentT.onClick = [this]
    {
        if (refreshing) return;
        proc.edit ([&] { auto& row = pattern().rows[(size_t) selPad]; if (auto it = row.steps.find (selStep); it != row.steps.end()) it->second.accent = accentT.getToggleState(); });
        grid.repaint();
    };
    clearLocksB.onClick = [this]
    {
        proc.edit ([&] { auto& row = pattern().rows[(size_t) selPad]; if (auto it = row.steps.find (selStep); it != row.steps.end()) it->second.clearLocks(); });
        refreshPanel();
        grid.repaint();
    };
    deleteB.onClick = [this]
    {
        proc.edit ([&] { pattern().rows[(size_t) selPad].steps.erase (selStep); });
        selStep = -1;
        refreshPanel();
        grid.repaint();
    };

    // Mix tab
    addKnob (mixKnobs, "Level", 0, 1, 0.01);
    addKnob (mixKnobs, "Pan", -1, 1, 0.01);
    addKnob (mixKnobs, "Accent boost", 0, 0.6, 0.01);
    addKnob (mixKnobs, "Row loop", 0, 64, 1);
    for (int i = 0; i < 4; ++i)
    {
        auto* k = mixKnobs[(size_t) i].get();
        k->s.onValueChange = [this, i, k]
        {
            if (refreshing) return;
            const float v = (float) k->s.getValue();
            proc.edit ([&]
            {
                auto& p = proc.sampler.params[(size_t) selPad];
                if (i == 0) p.level = v; else if (i == 1) p.pan = v; else if (i == 2) p.accent = v;
                else pattern().rows[(size_t) selPad].loopLength = (int) v;
            });
            if (i == 3) grid.repaint();
        };
    }
    mixKnobs[3]->s.textFromValueFunction = [] (double v) { return v < 1 ? juce::String ("Pattern") : juce::String ((int) v) + " steps"; };
    chokeBox.addItem ("Choke: off", 1);
    for (int i = 1; i <= 4; ++i) chokeBox.addItem ("Choke group " + juce::String (i), i + 1);
    chokeBox.onChange = [this] { if (! refreshing) proc.edit ([&] { proc.sampler.params[(size_t) selPad].choke = chokeBox.getSelectedId() - 1; }); };
    familyBox.addItemList ({ "Kicks and snares", "Hats and cymbals", "Hand percussion", "Toms" }, 1);
    familyBox.onChange = [this] { if (! refreshing) proc.edit ([&] { proc.sampler.params[(size_t) selPad].family = familyBox.getSelectedId() - 1; }); grid.repaint(); wave.repaint(); };
    grooveT.onClick = [this] { if (! refreshing) proc.edit ([&] { proc.sampler.params[(size_t) selPad].followGroove = grooveT.getToggleState(); }); };

    // Core tab
    addChildComponent (coreMap);
    for (auto* l : { &coreInfo, &corePadInfo, &coreSensL, &coreVarL })
    {
        l->setColour (juce::Label::textColourId, Col::mute);
        l->setFont (juce::FontOptions (13.f));
        addChildComponent (*l);
    }
    corePadInfo.setColour (juce::Label::textColourId, Col::ink);
    coreSensL.setText ("Sensitivity", juce::dontSendNotification);
    coreVarL.setText ("Variety", juce::dontSendNotification);
    for (auto* sl : { &coreSens, &coreVar })
    {
        sl->setSliderStyle (juce::Slider::LinearBar);
        sl->setRange (0, 100, 1);
        sl->setColour (juce::Slider::trackColourId, Col::gold.withAlpha (0.55f));
        sl->textFromValueFunction = [] (double v) { return juce::String ((int) v) + "%"; };
        addChildComponent (*sl);
    }
    coreSens.setValue (proc.coreSensitivity * 100, juce::dontSendNotification);
    coreVar.setValue (proc.coreVariety * 100, juce::dontSendNotification);
    coreSens.setTooltip ("Higher finds quieter and softer sounds. Applies when the recording is analysed (Analyse again).");
    coreVar.setTooltip ("Higher keeps the pads from sounding alike. Applies the next time pads are filled.");
    coreSens.onValueChange = [this] { proc.coreSensitivity = (float) coreSens.getValue() / 100.f; };
    coreVar.onValueChange = [this] { proc.coreVariety = (float) coreVar.getValue() / 100.f; };
    coreLoadB.setTooltip ("Choose a long recording (WAV, AIFF, FLAC, MP3, OGG; up to 30 minutes or more). You can also drop one onto the plugin.");
    coreLoadB.onClick = [this] { if (proc.isCoreAnalysing()) proc.cancelCoreAnalysis(); else chooseCoreRecording(); };
    coreReB.setTooltip ("Scan the recording again, using the current Sensitivity.");
    coreReB.onClick = [this] { if (proc.core) startCoreAnalysis (proc.core->getSourceFile(), false); };
    corePrevB.setTooltip ("Previous choice for this pad");
    coreNextB.setTooltip ("Next choice for this pad: the next-best sound of its type in the recording");
    auto stepAlt = [this] (int d)
    {
        // A pad that isn't from the recording yet gets its current best pick first.
        const auto msg = proc.padFromCore[(size_t) selPad] ? proc.stepCoreAlternative (selPad, d) : proc.applyCorePad (selPad);
        refreshAll();
        showMessage (msg.isNotEmpty() ? msg : "Pad " + juce::String (selPad + 1) + ": " + proc.coreSliceLabel (proc.core->getResult().kit[(size_t) selPad].sliceIndex()) + ".");
    };
    corePrevB.onClick = [stepAlt] { stepAlt (-1); };
    coreNextB.onClick = [stepAlt] { stepAlt (+1); };
    coreRetakeB.setTooltip ("Pick this pad again from the recording as a different type, e.g. a texture instead of a shaker.");
    coreRetakeB.onClick = [this] { showRetakeMenu(); };
    auto fill = [this] (int which, const juce::String& what)
    {
        confirm ("Fill " + what + " from the recording?", "This replaces the sounds on " + what + ". Your patterns and pad settings stay as they are.", "Fill",
                 [this, which] { showMessage (proc.buildKitFromCore (which)); if (which != 1) setBankBOpen (true); refreshAll(); });
    };
    coreFillAllB.onClick = [fill] { fill (0, "all 16 pads"); };
    coreFillAB.onClick = [fill] { fill (1, "Bank A (pads 1-8)"); };
    coreFillBB.onClick = [fill] { fill (2, "Bank B (pads 9-16)"); };
    for (auto* b : { &coreLoadB, &coreReB, &corePrevB, &coreNextB, &coreRetakeB, &coreFillAllB, &coreFillAB, &coreFillBB }) addChildComponent (*b);

    setTab (0);
}

void PullupSelectaEditor::setTab (int t)
{
    tab = t;
    for (int i = 0; i < 4; ++i) tabs[(size_t) i].setToggleState (i == t, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &coreMap, &coreInfo, &corePadInfo, &coreSensL, &coreVarL, &coreSens, &coreVar, &coreLoadB, &coreReB,
                                                            &corePrevB, &coreNextB, &coreRetakeB, &coreFillAllB, &coreFillAB, &coreFillBB })
        c->setVisible (t == 3);
    for (auto& k : padKnobs) { k->s.setVisible (t == 0); k->l.setVisible (t == 0); }
    for (auto& k : stepKnobs) { k->s.setVisible (t == 1 && selStep >= 0); k->l.setVisible (t == 1 && selStep >= 0); }
    for (auto& k : mixKnobs) { k->s.setVisible (t == 2); k->l.setVisible (t == 2); }
    for (auto* c : std::initializer_list<juce::Component*> { &filterBox, &vintageBox, &modeBox, &slicesBox, &reverseT, &sliceT, &loadB, &resetB, &wave, &sliceFade })
        c->setVisible (t == 0);
    for (auto* c : std::initializer_list<juce::Component*> { &condBox, &sliceSelBox, &accentT, &clearLocksB, &deleteB })
        c->setVisible (t == 1 && selStep >= 0);
    lockInfo.setVisible (t == 1);
    for (auto* c : std::initializer_list<juce::Component*> { &chokeBox, &familyBox, &grooveT }) c->setVisible (t == 2);
    resized();
    refreshPanel();
}

void PullupSelectaEditor::selectPad (int pad, bool hear)
{
    selPad = pad;
    selStep = -1;
    if (hear) proc.audition (pad);
    if (tab == 1) setTab (0); else refreshPanel();
    grid.repaint();
}

void PullupSelectaEditor::selectStep (int pad, int idx)
{
    proc.edit ([&] { auto& row = pattern().rows[(size_t) pad]; if (! row.steps.count (idx)) row.steps[idx] = Step {}; });
    selPad = pad;
    selStep = idx;
    setTab (1);
    grid.repaint();
}

void PullupSelectaEditor::toggleStep (int pad, int idx)
{
    proc.edit ([&]
    {
        auto& row = pattern().rows[(size_t) pad];
        if (row.steps.count (idx)) row.steps.erase (idx);
        else row.steps[idx] = Step {};
    });
    if (pad == selPad && idx == selStep && ! pattern().rows[(size_t) pad].steps.count (idx)) { selStep = -1; refreshPanel(); }
    grid.repaint();
}

void PullupSelectaEditor::refreshAll()
{
    lengthBox.setSelectedId (pattern().length16, juce::dontSendNotification);
    grid.refreshControls();
    updatePresetCombo();
    bpm.setValue (proc.internalBpm.load(), juce::dontSendNotification);
    resized();
    refreshPanel();
    repaint();
}

void PullupSelectaEditor::refreshPanel()
{
    refreshing = true;
    const auto& p = proc.sampler.params[(size_t) selPad];
    const auto& row = pattern().rows[(size_t) selPad];
    auto it = selStep >= 0 ? row.steps.find (selStep) : row.steps.end();
    const Step* st = it != row.steps.end() ? &it->second : nullptr;
    if (! st) selStep = -1;

    panelTitle.setText (juce::String (p.name) + (st ? dot2 + "step " + juce::String (selStep + 1) + " selected: lockable knobs change this step only" : dot2 + "whole pad"),
                        juce::dontSendNotification);

    const float vals[] { p.tune, p.start, p.end, p.attackMs, p.decayMs, p.cutoff, p.resonance, p.drive };
    const int lockOf[] { (int) LockParam::Tune, (int) LockParam::Start, -1, -1, (int) LockParam::Decay, (int) LockParam::Cutoff, (int) LockParam::Resonance, (int) LockParam::Drive };
    for (int i = 0; i < 8; ++i)
    {
        const bool locked = st && lockOf[i] >= 0 && st->hasLock ((LockParam) lockOf[i]);
        padKnobs[(size_t) i]->s.setValue (locked ? st->locks[(size_t) lockOf[i]] : vals[i], juce::dontSendNotification);
        padKnobs[(size_t) i]->l.setColour (juce::Label::textColourId, locked ? Col::gold2 : Col::mute);
    }
    filterBox.setSelectedId ((int) p.filter + 1, juce::dontSendNotification);
    vintageBox.setSelectedId ((int) p.vintage + 1, juce::dontSendNotification);
    modeBox.setSelectedId (p.gated ? 2 : 1, juce::dontSendNotification);
    slicesBox.setSelectedId (p.sliceCount <= 0 ? 100 : p.sliceCount, juce::dontSendNotification);
    reverseT.setToggleState (p.reverse, juce::dontSendNotification);
    sliceFade.setValue (p.sliceFadeMs, juce::dontSendNotification);
    sliceT.setToggleState (p.sliceOn, juce::dontSendNotification);

    if (st)
    {
        const int sv[] { st->velocity, st->probability, st->ratchet, st->pitch, st->gate, st->nudgeMs };
        for (int i = 0; i < 6; ++i) stepKnobs[(size_t) i]->s.setValue (sv[i], juce::dontSendNotification);
        accentT.setToggleState (st->accent, juce::dontSendNotification);
        int cid = 1;
        if (st->cond.type == CondType::AofB)
        {
            const std::pair<int, int> ab[] { { 1, 2 }, { 2, 2 }, { 1, 4 }, { 2, 4 }, { 3, 4 }, { 4, 4 }, { 1, 8 }, { 8, 8 } };
            for (int i = 0; i < 8; ++i) if (ab[i].first == st->cond.a && ab[i].second == st->cond.b) cid = 10 + i;
        }
        else if (st->cond.type != CondType::Always) cid = (int) st->cond.type;
        condBox.setSelectedId (cid, juce::dontSendNotification);

        sliceSelBox.clear (juce::dontSendNotification);
        sliceSelBox.addItem ("Slice: step order", 1);
        if (p.sliceOn && proc.sampler.samples[(size_t) selPad])
        {
            const auto n = slicePoints (p, *proc.sampler.samples[(size_t) selPad]).size();
            for (size_t i = 0; i < n; ++i) sliceSelBox.addItem ("Slice " + juce::String ((int) i + 1), (int) i + 2);
        }
        sliceSelBox.setSelectedId (st->slice < 0 ? 1 : st->slice + 2, juce::dontSendNotification);

        juce::StringArray locked;
        const char* ln[] { "Tune", "Start", "Decay", "Cutoff", "Resonance", "Drive" };
        for (int i = 0; i < (int) LockParam::Count; ++i) if (st->hasLock ((LockParam) i)) locked.add (ln[i]);
        lockInfo.setText (locked.isEmpty() ? "No locks. Turn a lockable knob on the Pad tab (Tune, Start, Decay, Cutoff, Resonance, Drive) to lock it to this step."
                                           : "Locked on this step: " + locked.joinIntoString (", "), juce::dontSendNotification);
    }
    else lockInfo.setText ("Right-click or Alt-click a step in the grid to edit it.", juce::dontSendNotification);

    const float mv[] { p.level, p.pan, p.accent, (float) row.loopLength };
    for (int i = 0; i < 4; ++i) mixKnobs[(size_t) i]->s.setValue (mv[i], juce::dontSendNotification);
    chokeBox.setSelectedId (p.choke + 1, juce::dontSendNotification);
    familyBox.setSelectedId (p.family + 1, juce::dontSendNotification);
    grooveT.setToggleState (p.followGroove, juce::dontSendNotification);

    refreshCoreStrip();
    // Step controls only show when a step is selected
    for (auto& k : stepKnobs) { k->s.setVisible (tab == 1 && st); k->l.setVisible (tab == 1 && st); }
    for (auto* c : std::initializer_list<juce::Component*> { &condBox, &sliceSelBox, &accentT, &clearLocksB, &deleteB }) c->setVisible (tab == 1 && st);
    refreshing = false;
    wave.repaint();
}

void PullupSelectaEditor::showMessage (const juce::String& m)
{
    message.setText (m, juce::dontSendNotification);
    messageTicks = 30 * 5;
}

void PullupSelectaEditor::filesDropped (const juce::StringArray& paths, int x, int y)
{
    juce::ignoreUnused (x);
    juce::Array<juce::File> items;
    for (const auto& p : paths) items.add (juce::File (p));
    if (items.isEmpty()) return;
    // Drop on a row to start there. Several files dropped outside the rows fill the set from pad 1.
    const int r = grid.rowAt (y - grid.getY());
    const bool several = items.size() > 1 || items.getFirst().isDirectory();
    const int startPad = r >= 0 ? r : (several ? 0 : selPad);

    // A single long recording can become the core recording instead of a one-pad sample.
    if (! several)
        if (std::unique_ptr<juce::AudioFormatReader> rd (proc.formats.createReaderFor (items.getFirst())); rd && rd->sampleRate > 0
            && rd->lengthInSamples > (juce::int64) (rd->sampleRate * 30.0))
        {
            const auto f = items.getFirst();
            const double mins = rd->lengthInSamples / rd->sampleRate / 60.0;
            juce::AlertWindow::showAsync (juce::MessageBoxOptions()
                                              .withIconType (juce::MessageBoxIconType::QuestionIcon)
                                              .withTitle ("Use " + f.getFileName() + " as a core recording?")
                                              .withMessage ("It's " + juce::String (mins, 1) + " minutes long. Pullup Selecta can find every sound in it, "
                                                            "sort them by type and fill all 16 pads. Or load just its first 30 seconds onto pad " + juce::String (startPad + 1) + ".")
                                              .withButton ("Build a kit from it", 1)
                                              .withButton ("First 30 s on one pad", 2)
                                              .withButton ("Cancel", 0)
                                              .withAssociatedComponent (this),
                                          [this, f, startPad, items] (int result)
                                          {
                                              if (result == 1) startCoreAnalysis (f, true);
                                              else if (result == 2) loadFiles (startPad, items);
                                          });
            return;
        }
    loadFiles (startPad, items);
}

void PullupSelectaEditor::loadFiles (int startPad, const juce::Array<juce::File>& items)
{
    const auto msg = proc.loadSampleFiles (startPad, items);
    if (startPad + items.size() > 8 || startPad >= 8) setBankBOpen (true);
    selPad = startPad;
    selStep = -1;
    refreshAll();
    showMessage (msg);
    messageTicks = 30 * 10; // longer summaries stay up a little longer
}

void PullupSelectaEditor::timerCallback()
{
    const bool host = proc.hostIsPlaying.load();
    const bool playing = host || proc.internalPlaying.load();
    playB.setButtonText (proc.internalPlaying.load() ? "Stop" : "Play");
    hostL.setText (host ? "Synced to host" : (proc.internalPlaying.load() ? "Internal clock" : "Stopped"), juce::dontSendNotification);

    if (proc.isCoreAnalysing())
    {
        coreInfo.setText (proc.coreStage() + dot1 + juce::String (juce::roundToInt (proc.coreProgress.load() * 100)) + "%", juce::dontSendNotification);
        coreMap.repaint();
    }
    const int cur = proc.sequencer.currentSlot(), q = proc.sequencer.queuedSlot();
    static int blink = 0;
    blink = (blink + 1) % 30;
    for (int i = 0; i < kSlots; ++i)
    {
        auto& b = slots[(size_t) i];
        const bool on = i == cur || (i == q && blink < 15);
        b.setToggleState (on, juce::dontSendNotification);
        b.setColour (juce::TextButton::textColourOffId, proc.patterns[(size_t) i].empty() ? Col::ink : Col::gold2);
    }
    if (++nameCheck % 6 == 0 && proc.presetDisplayName (proc.sequencer.currentSlot()) != lastShownName) updatePresetCombo(); // the * appears as soon as you edit
    static int lastSlot = -1;
    if (cur != lastSlot) { lastSlot = cur; page = 0; selStep = -1; autoBankB(); rebuildPresetMenu(); refreshAll(); }

    // Bars: the edited bar is lit; the bar under the playhead gets a gold tint. Follow keeps them together.
    const int pb = proc.sequencer.playingBar.load();
    const int nBars = (pattern().length16 + 15) / 16;
    if (followT.getToggleState() && playing && pb >= 0 && pb < nBars && pb != page) { page = pb; resized(); grid.repaint(); }
    for (int i = 0; i < 4; ++i)
    {
        auto& b = pages[(size_t) i];
        b.setToggleState (i == page, juce::dontSendNotification);
        b.setColour (juce::TextButton::buttonColourId, playing && i == pb ? juce::Colour (0xff4a3a16) : Col::panel);
    }

    // Fill: blinks while armed, lit while playing; names the fill when it starts.
    const bool fp = proc.sequencer.fillPlaying.load();
    fillB.setToggleState (fp || (proc.sequencer.fillArmed.load() && blink < 15), juce::dontSendNotification);
    if (fp && ! wasFillPlaying)
    {
        const int fi = proc.sequencer.lastFillIndex.load();
        if (fi >= 0) showMessage ("Fill: " + juce::String (fills()[(size_t) fi].name) + dot2 + juce::String (fills()[(size_t) fi].description));
    }
    wasFillPlaying = fp;

    if (messageTicks > 0 && --messageTicks == 0) message.setText ({}, juce::dontSendNotification);
    if (playing) grid.repaint();
}

void PullupSelectaEditor::paint (juce::Graphics& g)
{
    g.fillAll (Col::bg);
    g.setColour (juce::Colour (0xff0d0d0d));
    g.fillRect (0, 0, getWidth(), 122);
    g.setColour (juce::Colour (0xff222222));
    g.drawHorizontalLine (122, 0, (float) getWidth());

    // Logo: the pad-wave mark, original colours
    const int xs[] { 0, 10, 20, 34, 44, 54, 68, 78, 88 };
    const char* left[] { "...", "..#", ".##", "###", ".##", "..#", "..." };
    const char* mid[] { ".#.", ".##", "###", "###", "###", ".##", ".#." };
    const char* right[] { "...", ".#.", "##.", "###", "##.", ".#.", "..." };
    const float sc = 0.42f, ox = 16, oy = 12;
    auto draw = [&] (int c0, int y0, const char* const* rows, juce::Colour on)
    {
        for (int ry = 0; ry < 7; ++ry)
            for (int cx = 0; cx < 3; ++cx)
            {
                g.setColour (rows[ry][cx] == '#' ? on : juce::Colour (0xff26262b));
                g.fillRoundedRectangle (ox + xs[c0 + cx] * sc, oy + (y0 + ry) * 10 * sc, 8 * sc, 8 * sc, 1.7f * sc);
            }
    };
    draw (0, 1, left, juce::Colour (0xfff4f4f0));
    draw (3, 0, mid, juce::Colour (0xffc6ff3d));
    draw (6, 1, right, juce::Colour (0xfff4f4f0));
    g.setColour (Col::ink);
    g.setFont (juce::FontOptions (19.f, juce::Font::bold));
    g.drawText (JucePlugin_Name, 62, 8, 200, 22, juce::Justification::centredLeft);

    g.setColour (Col::panel);
    g.fillRoundedRectangle (grid.getRight() > 0 ? 12.f : 12.f, (float) tabs[0].getY() - 8, (float) getWidth() - 24, (float) getHeight() - tabs[0].getY() + 2, 10.f);
}

void PullupSelectaEditor::resized()
{
    const int W = getWidth();
    // Row 1: transport, patterns, length and bars
    playB.setBounds (230, 8, 80, 30);
    bpmL.setBounds (316, 8, 36, 30);
    bpm.setBounds (354, 10, 70, 26);
    hostL.setBounds (62, 32, 160, 16);
    patternL.setBounds (432, 8, 58, 30);
    int x = 494;
    for (auto& b : slots) { b.setBounds (x, 8, 30, 30); x += 33; }
    lengthBox.setBounds (x + 10, 8, 110, 30);
    x += 130;
    barL.setBounds (x, 8, 30, 30);
    x += 34;
    const int nBars = (pattern().length16 + 15) / 16;
    if (page >= nBars) page = nBars - 1;
    for (int i = 0; i < 4; ++i)
    {
        pages[(size_t) i].setVisible (i < nBars);
        pages[(size_t) i].setToggleState (i == page, juce::dontSendNotification);
        pages[(size_t) i].setBounds (x + i * 35, 8, 32, 30);
    }
    followT.setBounds (x + 4 * 35 + 6, 8, 84, 30);

    // Row 2: presets and fills
    prevPreset.setBounds (16, 46, 30, 30);
    presetBox.setBounds (50, 46, 300, 30);
    nextPreset.setBounds (354, 46, 30, 30);
    writeB.setBounds (390, 46, 60, 30);
    mutateB.setBounds (454, 46, 70, 30);
    feelT.setBounds (530, 46, 160, 30);
    fillB.setBounds (700, 46, 56, 30);
    fillBox.setBounds (760, 46, 240, 30);
    autoFillBox.setBounds (1004, 46, juce::jmax (120, W - 1004 - 16), 30);

    // Row 3: feel and output
    grooveBox.setBounds (16, 84, 150, 30);
    grooveAmtL.setBounds (170, 84, 56, 30);  grooveAmt.setBounds (228, 88, 90, 22);
    humanizeL.setBounds (322, 84, 66, 30);   humanize.setBounds (390, 88, 90, 22);
    reseedB.setBounds (486, 84, 64, 30);
    skipL.setBounds (554, 84, 34, 30);       skip.setBounds (590, 88, 110, 22);
    compT.setBounds (W - 300, 84, 96, 30);
    masterL.setBounds (W - 204, 84, 56, 30); master.setBounds (W - 146, 88, 114, 22);

    // Grid
    const int gridH = GridView::headH * 2 + GridView::rowH * (bankBOpen ? kPads : 8) + 4;
    grid.setBounds (12, 130, W - 24, gridH);

    layoutPanel ({ 12, grid.getBottom() + 14, W - 24, getHeight() - grid.getBottom() - 20 });
}

void PullupSelectaEditor::layoutPanel (juce::Rectangle<int> r)
{
    auto top = r.removeFromTop (30).reduced (12, 0);
    for (int i = 3; i >= 0; --i) tabs[(size_t) i].setBounds (top.removeFromRight (64)), top.removeFromRight (4);
    panelTitle.setBounds (top.removeFromLeft (top.getWidth() / 2));
    message.setBounds (top);
    r = r.reduced (12, 6);

    auto placeKnobs = [] (std::vector<std::unique_ptr<Knob>>& ks, juce::Rectangle<int> area)
    {
        const int w = 76;
        for (auto& k : ks)
        {
            auto c = area.removeFromLeft (w);
            k->l.setBounds (c.removeFromTop (16));
            k->s.setBounds (c.removeFromTop (78));
            area.removeFromLeft (4);
        }
        return area;
    };

    if (tab == 0)
    {
        auto waveArea = r.removeFromLeft (juce::jmin (300, r.getWidth() / 4));
        wave.setBounds (waveArea.removeFromTop (70));
        waveArea.removeFromTop (6);
        loadB.setBounds (waveArea.removeFromLeft (waveArea.getWidth() / 2 - 2).withHeight (28));
        waveArea.removeFromLeft (4);
        resetB.setBounds (waveArea.withHeight (28));
        r.removeFromLeft (12);
        auto rest = placeKnobs (padKnobs, r);
        auto col = rest.removeFromLeft (150);
        filterBox.setBounds (col.removeFromTop (28)); col.removeFromTop (4);
        vintageBox.setBounds (col.removeFromTop (28)); col.removeFromTop (4);
        modeBox.setBounds (col.removeFromTop (28));
        rest.removeFromLeft (8);
        auto col2 = rest.removeFromLeft (130);
        slicesBox.setBounds (col2.removeFromTop (28)); col2.removeFromTop (4);
        sliceT.setBounds (col2.removeFromTop (28)); col2.removeFromTop (4);
        reverseT.setBounds (col2.removeFromTop (28)); col2.removeFromTop (4);
        sliceFade.setBounds (col2.removeFromTop (24));
    }
    else if (tab == 1)
    {
        lockInfo.setBounds (r.removeFromBottom (20));
        auto rest = placeKnobs (stepKnobs, r);
        auto col = rest.removeFromLeft (160);
        condBox.setBounds (col.removeFromTop (28)); col.removeFromTop (4);
        sliceSelBox.setBounds (col.removeFromTop (28)); col.removeFromTop (4);
        accentT.setBounds (col.removeFromTop (28));
        rest.removeFromLeft (8);
        auto col2 = rest.removeFromLeft (130);
        clearLocksB.setBounds (col2.removeFromTop (28)); col2.removeFromTop (4);
        deleteB.setBounds (col2.removeFromTop (28));
    }
    else if (tab == 3)
    {
        auto row1 = r.removeFromTop (26);
        coreLoadB.setBounds (row1.removeFromLeft (130)); row1.removeFromLeft (6);
        coreReB.setBounds (row1.removeFromLeft (110)); row1.removeFromLeft (10);
        coreVar.setBounds (row1.removeFromRight (120).reduced (0, 2)); coreVarL.setBounds (row1.removeFromRight (56));
        row1.removeFromRight (10);
        coreSens.setBounds (row1.removeFromRight (120).reduced (0, 2)); coreSensL.setBounds (row1.removeFromRight (74));
        coreInfo.setBounds (row1);
        r.removeFromTop (4);
        auto row3 = r.removeFromBottom (26);
        r.removeFromBottom (4);
        coreMap.setBounds (r);
        coreFillBB.setBounds (row3.removeFromRight (96)); row3.removeFromRight (4);
        coreFillAB.setBounds (row3.removeFromRight (96)); row3.removeFromRight (4);
        coreFillAllB.setBounds (row3.removeFromRight (90)); row3.removeFromRight (14);
        corePrevB.setBounds (row3.removeFromLeft (30)); row3.removeFromLeft (4);
        coreNextB.setBounds (row3.removeFromLeft (30)); row3.removeFromLeft (6);
        coreRetakeB.setBounds (row3.removeFromLeft (104)); row3.removeFromLeft (10);
        corePadInfo.setBounds (row3);
    }
    else
    {
        auto rest = placeKnobs (mixKnobs, r);
        auto col = rest.removeFromLeft (170);
        chokeBox.setBounds (col.removeFromTop (28)); col.removeFromTop (4);
        familyBox.setBounds (col.removeFromTop (28)); col.removeFromTop (4);
        grooveT.setBounds (col.removeFromTop (28));
    }
}

//==============================================================================
// Core recording: drop target on the grid, the event map, and the Core tab.
bool GridView::isInterestedInDragSource (const SourceDetails& d) { return d.description.toString().startsWith ("core:"); }
void GridView::itemDragMove (const SourceDetails& d) { const int r = rowAt (d.localPosition.y); if (r != dropRow) { dropRow = r; repaint(); } }
void GridView::itemDragExit (const SourceDetails&) { dropRow = -1; repaint(); }
void GridView::itemDropped (const SourceDetails& d)
{
    const int r = rowAt (d.localPosition.y);
    dropRow = -1;
    if (r < 0) { repaint(); return; }
    const int idx = d.description.toString().fromFirstOccurrenceOf ("core:", false, false).getIntValue();
    ed.showMessage (ed.proc.assignCoreSlice (r, idx));
    ed.selPad = r;
    ed.selStep = -1;
    ed.refreshAll();
}
void GridView::paintOverChildren (juce::Graphics& g)
{
    if (dropRow < 0) return;
    g.setColour (Col::gold2);
    g.drawRoundedRectangle (1.f, (float) rowTop (dropRow) + 1, (float) getWidth() - 2, (float) rowH - 2, 5.f, 2.f);
}

double CoreMapView::xToFrac (float x) const
{
    const auto a = mapArea();
    return viewStart + (x - a.getX()) / juce::jmax (1.f, a.getWidth()) * viewLen;
}

float CoreMapView::fracToX (double f) const
{
    const auto a = mapArea();
    return a.getX() + (float) ((f - viewStart) / viewLen) * a.getWidth();
}

int CoreMapView::sliceAt (juce::Point<float> p) const
{
    if (! ed.proc.core || ! mapArea().contains (p)) return -1;
    const auto& r = ed.proc.core->getResult();
    const double total = (double) juce::jmax<int64_t> (1, r.totalSamples);
    int best = -1;
    float bestD = 1e9f;
    for (int i = 0; i < (int) r.slices.size(); ++i)
    {
        const auto& sl = r.slices[(size_t) i];
        if (filter >= 0 && (int) sl.type != filter) continue;
        const float x0 = fracToX (sl.startSample / total), x1 = juce::jmax (x0 + 4.f, fracToX (sl.endSample / total));
        if (p.x < x0 - 2 || p.x > x1 + 2) continue;
        const float d = std::abs (p.x - x0); // prefer the sound that starts nearest the pointer
        if (d < bestD) { bestD = d; best = i; }
    }
    return best;
}

void CoreMapView::paint (juce::Graphics& g)
{
    auto b = getLocalBounds().toFloat();
    auto a = mapArea();
    g.setColour (juce::Colour (0xff141414));
    g.fillRoundedRectangle (a, 6.f);
    chipRects.clear();

    auto& proc = ed.proc;
    if (! proc.core)
    {
        g.setFont (juce::FontOptions (13.f));
        if (proc.isCoreAnalysing())
        {
            auto bar = a.reduced (20, a.getHeight() / 2 - 6);
            g.setColour (Col::off);
            g.fillRoundedRectangle (bar, 4.f);
            g.setColour (Col::gold);
            g.fillRoundedRectangle (bar.withWidth (bar.getWidth() * juce::jlimit (0.f, 1.f, proc.coreProgress.load())), 4.f);
            g.setColour (Col::mute);
            g.drawText ("Finding every sound in the recording...", a.withTrimmedBottom (a.getHeight() / 2 + 10), juce::Justification::centredBottom);
        }
        else
        {
            g.setColour (Col::mute);
            g.drawFittedText ("Drop a long recording here or anywhere on the plugin (a walk in the woods, washing up, a bath...), or click Load recording. "
                              "Every sound in it is found and sorted into Kick, Snare, Hat, Rim, Tom/Bell, Shaker, Tone and Texture, ready to fill the pads.",
                              a.reduced (16, 8).toNearestInt(), juce::Justification::centred, 3);
        }
        return;
    }

    const auto& r = proc.core->getResult();
    const double total = (double) juce::jmax<int64_t> (1, r.totalSamples);

    // Type chips: count per type; click to show only that type
    {
        float x = b.getX();
        g.setFont (juce::FontOptions (12.f));
        for (int t = 0; t < chopper::numSoundTypes; ++t)
        {
            const auto label = juce::String (chopper::typeName ((chopper::SoundType) t)) + " " + juce::String (r.typeCounts[(size_t) t]);
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 24;
            juce::Rectangle<float> chip (x, b.getY(), w, (float) chipH);
            chipRects.push_back (chip);
            const bool on = filter < 0 || filter == t;
            g.setColour (filter == t ? Col::soundType (t).withAlpha (0.25f) : Col::panel);
            g.fillRoundedRectangle (chip, 9.f);
            g.setColour (Col::soundType (t).withAlpha (on ? 1.f : 0.35f));
            g.fillEllipse (chip.getX() + 7, chip.getCentreY() - 4, 8, 8);
            g.setColour (on ? Col::ink : Col::mute);
            g.drawText (label, chip.withTrimmedLeft (19), juce::Justification::centredLeft);
            x += w + 4;
        }
    }

    // Waveform overview of the visible part
    {
        const auto& mn = r.overviewMin; const auto& mx = r.overviewMax;
        const size_t n = mn.size();
        g.setColour (juce::Colour (0xff3a3a3a));
        if (n > 0)
            for (int px = 0; px < (int) a.getWidth(); ++px)
            {
                const double f0 = xToFrac (a.getX() + px), f1 = xToFrac (a.getX() + px + 1);
                size_t i0 = (size_t) juce::jlimit<double> (0, (double) n - 1, f0 * n), i1 = (size_t) juce::jlimit<double> (0, (double) n, f1 * n);
                if (i1 <= i0) i1 = i0 + 1;
                float lo = 0, hi = 0;
                for (size_t i = i0; i < i1 && i < n; ++i) { lo = juce::jmin (lo, mn[i]); hi = juce::jmax (hi, mx[i]); }
                const float cy = a.getCentreY(), hh = a.getHeight() * 0.46f;
                g.fillRect (a.getX() + px, cy - hi * hh, 1.f, juce::jmax (1.f, (hi - lo) * hh));
            }
    }

    // Every sound, in its type's colour
    g.saveState();
    g.reduceClipRegion (a.toNearestInt());
    for (int i = 0; i < (int) r.slices.size(); ++i)
    {
        const auto& sl = r.slices[(size_t) i];
        if (filter >= 0 && (int) sl.type != filter) continue;
        const float x0 = fracToX (sl.startSample / total), x1 = juce::jmax (x0 + 2.f, fracToX (sl.endSample / total));
        if (x1 < a.getX() || x0 > a.getRight()) continue;
        const auto c = Col::soundType ((int) sl.type);
        g.setColour (c.withAlpha (i == hovered || i == selected ? 0.35f : 0.16f));
        g.fillRect (juce::Rectangle<float> (x0, a.getY() + 2, x1 - x0, a.getHeight() - 4));
        g.setColour (c);
        g.fillRect (x0, a.getY() + 2, 2.f, a.getHeight() - 4);
        if (i == selected) { g.setColour (Col::ink); g.drawRect (juce::Rectangle<float> (x0, a.getY() + 1, x1 - x0, a.getHeight() - 2), 1.5f); }
    }
    // Which pads use which sounds
    g.setFont (juce::FontOptions (10.f, juce::Font::bold));
    for (int p = 0; p < kPads; ++p)
    {
        if (! proc.padFromCore[(size_t) p] || (size_t) p >= r.kit.size()) continue;
        const int idx = r.kit[(size_t) p].sliceIndex();
        if (idx < 0) continue;
        const float x0 = fracToX (r.slices[(size_t) idx].startSample / total);
        if (x0 < a.getX() - 20 || x0 > a.getRight()) continue;
        juce::Rectangle<float> tag (x0 - 1, a.getY() + 3 + (p % 3) * 15.f, 18, 13);
        g.setColour (p == ed.selPad ? Col::gold2 : Col::ink.withAlpha (0.85f));
        g.fillRoundedRectangle (tag, 3.f);
        g.setColour (Col::bg);
        g.drawText (juce::String (p + 1), tag, juce::Justification::centred);
    }
    g.restoreState();

    // Zoom readout
    if (viewLen < 0.999)
    {
        g.setColour (Col::mute);
        g.setFont (juce::FontOptions (11.f));
        const double secs = total / r.sampleRate;
        auto mmss = [] (double t) { const int m = (int) (t / 60); return juce::String (m) + ":" + juce::String ((int) (t - m * 60)).paddedLeft ('0', 2); };
        g.drawText (mmss (viewStart * secs) + " - " + mmss ((viewStart + viewLen) * secs), a.reduced (6, 2), juce::Justification::bottomRight);
    }
}

void CoreMapView::mouseMove (const juce::MouseEvent& e)
{
    const int h = sliceAt (e.position);
    if (h != hovered) { hovered = h; repaint(); }
}

void CoreMapView::mouseDown (const juce::MouseEvent& e)
{
    pressed = -1; scrolling = dragging = false;
    for (int t = 0; t < (int) chipRects.size(); ++t)
        if (chipRects[(size_t) t].contains (e.position)) { filter = filter == t ? -1 : t; repaint(); return; }
    pressed = sliceAt (e.position);
    if (pressed >= 0)
    {
        selected = pressed;
        ed.proc.auditionCoreSlice (pressed);
        repaint();
    }
    else { scrolling = true; dragStartView = viewStart; }
}

void CoreMapView::mouseDrag (const juce::MouseEvent& e)
{
    if (pressed >= 0 && ! dragging && e.getDistanceFromDragStart() > 6)
    {
        dragging = true;
        if (auto* c = juce::DragAndDropContainer::findParentDragContainerFor (this))
            c->startDragging ("core:" + juce::String (pressed), this);
    }
    else if (scrolling)
    {
        viewStart = juce::jlimit (0.0, 1.0 - viewLen, dragStartView - e.getDistanceFromDragStartX() / (double) juce::jmax (1.f, mapArea().getWidth()) * viewLen);
        repaint();
    }
}

void CoreMapView::mouseUp (const juce::MouseEvent&) { pressed = -1; scrolling = dragging = false; }

void CoreMapView::mouseDoubleClick (const juce::MouseEvent& e)
{
    const int i = sliceAt (e.position);
    if (i < 0) return;
    ed.showMessage (ed.proc.assignCoreSlice (ed.selPad, i));
    ed.refreshAll();
}

void CoreMapView::mouseWheelMove (const juce::MouseEvent& e, const juce::MouseWheelDetails& w)
{
    if (! ed.proc.core) return;
    const auto& r = ed.proc.core->getResult();
    const double minLen = juce::jmin (1.0, 2.0 * r.sampleRate / (double) juce::jmax<int64_t> (1, r.totalSamples)); // about 2 seconds
    if (std::abs (w.deltaX) > std::abs (w.deltaY))
        viewStart = juce::jlimit (0.0, 1.0 - viewLen, viewStart - w.deltaX * viewLen * 0.5);
    else
    {
        const double f = xToFrac (e.position.x);
        const double len = juce::jlimit (minLen, 1.0, viewLen * (w.deltaY > 0 ? 0.8 : 1.25));
        viewStart = juce::jlimit (0.0, 1.0 - len, f - (f - viewStart) * len / viewLen);
        viewLen = len;
    }
    repaint();
}

juce::String CoreMapView::getTooltip()
{
    if (hovered < 0 || ! ed.proc.core) return {};
    return ed.proc.coreSliceLabel (hovered) + ": " + ed.proc.core->describeSlice (hovered)
         + "\nClick to hear it, drag it onto a pad row, or double-click to put it on pad " + juce::String (ed.selPad + 1) + ".";
}

void PullupSelectaEditor::chooseCoreRecording()
{
    chooser = std::make_unique<juce::FileChooser> ("Choose a long recording", juce::File(), proc.formats.getWildcardForAllFormats());
    chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles, [this] (const juce::FileChooser& fc)
    {
        const auto f = fc.getResult();
        if (f.existsAsFile()) startCoreAnalysis (f, false);
    });
}

void PullupSelectaEditor::startCoreAnalysis (const juce::File& f, bool fillAfter)
{
    setTab (3);
    coreMap.resetView();
    coreLoadB.setButtonText ("Cancel");
    coreMap.repaint();
    proc.analyseCore (f, [this, safe = juce::Component::SafePointer<PullupSelectaEditor> (this), fillAfter, name = f.getFileName()] (juce::String err)
    {
        if (safe == nullptr) return;
        coreLoadB.setButtonText ("Load recording...");
        if (err.isNotEmpty()) { showMessage (err == "Cancelled" ? "Stopped analysing." : err); refreshAll(); return; }
        const auto& r = proc.core->getResult();
        juce::String msg;
        msg << "Found " << (int) r.slices.size() << " sounds in " << name << ".";
        if (fillAfter) { msg << " " << proc.buildKitFromCore (0); setBankBOpen (true); }
        else msg << " Use Fill to put them on the pads, or drag any sound onto a pad.";
        refreshAll();
        showMessage (msg);
        messageTicks = 30 * 10;
    });
}

void PullupSelectaEditor::refreshCoreStrip()
{
    const bool has = proc.core != nullptr, busy = proc.isCoreAnalysing();
    for (auto* b : { &coreReB, &corePrevB, &coreNextB, &coreRetakeB, &coreFillAllB, &coreFillAB, &coreFillBB }) b->setEnabled (has && ! busy);
    const auto padName = "Pad " + juce::String (selPad + 1) + " (" + juce::String (proc.sampler.params[(size_t) selPad].name) + ")";
    if (! has)
    {
        if (! busy) coreInfo.setText ("No core recording yet.", juce::dontSendNotification);
        corePadInfo.setText (padName + ": load a long recording to fill pads from it.", juce::dontSendNotification);
    }
    else
    {
        const auto& r = proc.core->getResult();
        const double secs = r.totalSamples / r.sampleRate;
        const int m = (int) (secs / 60);
        if (! busy)
            coreInfo.setText (proc.core->getSourceFile().getFileName() + dot1 + juce::String (m) + ":" + juce::String ((int) (secs - m * 60)).paddedLeft ('0', 2)
                                  + dot1 + juce::String ((int) r.slices.size()) + " sounds" + (proc.core->getSourceFile().existsAsFile() ? juce::String() : dot1 + "file missing"),
                              juce::dontSendNotification);
        const auto& k = r.kit[(size_t) selPad];
        const auto role = juce::String (chopper::typeName (k.role));
        if (proc.padFromCore[(size_t) selPad])
            corePadInfo.setText ("Pad " + juce::String (selPad + 1) + ": " + proc.coreSliceLabel (k.sliceIndex()) + dot1 + "choice " + juce::String (k.selected + 1) + " of "
                                     + juce::String ((int) k.candidates.size()) + dot1 + "picked as " + role, juce::dontSendNotification);
        else
            corePadInfo.setText (padName + " isn't from the recording. " + juce::String::fromUTF8 ("\xe2\x96\xb6") + " loads its best " + role + ".", juce::dontSendNotification);
    }
    coreMap.repaint();
}

void PullupSelectaEditor::showRetakeMenu()
{
    if (! proc.core) return;
    juce::PopupMenu m;
    m.addSectionHeader ("Retake pad " + juce::String (selPad + 1) + " as");
    const int cur = (int) proc.core->getResult().kit[(size_t) selPad].role;
    for (int t = 0; t < chopper::numSoundTypes; ++t)
        m.addItem (t + 1, juce::String (chopper::typeName ((chopper::SoundType) t)) + dot1 + chopper::typeDescription ((chopper::SoundType) t), true, t == cur);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (coreRetakeB), [this] (int id)
    {
        if (id <= 0) return;
        showMessage (proc.retakeAs (selPad, (chopper::SoundType) (id - 1)));
        refreshAll();
    });
}
