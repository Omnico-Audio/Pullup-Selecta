#include "PluginEditor.h"
#include <map>
#include "BinaryData.h"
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
    setDefaultSansSerifTypefaceName (Col::mono()); // monospaced throughout
    setColour (juce::ResizableWindow::backgroundColourId, Col::bg);
    setColour (juce::TooltipWindow::backgroundColourId, juce::Colour (0xff15191f));
    setColour (juce::TooltipWindow::textColourId, Col::ink);
    setColour (juce::TooltipWindow::outlineColourId, Col::edge);
    setColour (juce::TextButton::buttonColourId, Col::panel);
    setColour (juce::TextButton::buttonOnColourId, juce::Colour (0xff122126));
    setColour (juce::TextButton::textColourOffId, Col::ink);
    setColour (juce::TextButton::textColourOnId, Col::gold2);
    setColour (juce::ComboBox::backgroundColourId, Col::panel);
    setColour (juce::ComboBox::outlineColourId, Col::edge);
    setColour (juce::ComboBox::textColourId, Col::ink);
    setColour (juce::ComboBox::arrowColourId, Col::mute);
    setColour (juce::PopupMenu::backgroundColourId, juce::Colour (0xff111419));
    setColour (juce::PopupMenu::highlightedBackgroundColourId, juce::Colour (0xff15292d));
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
    setColour (juce::AlertWindow::backgroundColourId, juce::Colour (0xff111419));
    setColour (juce::AlertWindow::textColourId, Col::ink);
    setColour (juce::AlertWindow::outlineColourId, Col::edge);
    setColour (juce::TextEditor::backgroundColourId, Col::panel);
    setColour (juce::TextEditor::textColourId, Col::ink);
    setColour (juce::TextEditor::outlineColourId, Col::edge);
    setColour (juce::TextEditor::focusedOutlineColourId, Col::gold);
    setColour (juce::TextEditor::highlightColourId, juce::Colour (0xff15292d));
}

juce::Path hexPath (float cx, float cy, float r)
{
    juce::Path p;
    for (int i = 0; i < 6; ++i)
    {
        const float a = juce::MathConstants<float>::pi / 3.f * (float) i - juce::MathConstants<float>::halfPi;
        const juce::Point<float> pt (cx + r * std::cos (a), cy + r * std::sin (a));
        if (i == 0) p.startNewSubPath (pt); else p.lineTo (pt);
    }
    p.closeSubPath();
    return p;
}

static juce::Colour accentOf (const juce::Component& c, juce::Colour fallback)
{
    const auto v = c.getProperties()["accent"];
    return v.isVoid() ? fallback : juce::Colour ((juce::uint32) (juce::int64) v);
}

void SelectaLookAndFeel::drawRotarySlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float a0, float a1, juce::Slider& s)
{
    // Thin arc, brass value, a short tick for the pointer.
    const auto b = juce::Rectangle<int> (x, y, w, h).toFloat().reduced (5);
    const float r = juce::jmin (b.getWidth(), b.getHeight()) / 2, cx = b.getCentreX(), cy = b.getCentreY();
    const float ang = a0 + pos * (a1 - a0);
    juce::Path bgArc, valArc;
    bgArc.addCentredArc (cx, cy, r - 2, r - 2, 0, a0, a1, true);
    valArc.addCentredArc (cx, cy, r - 2, r - 2, 0, a0, ang, true);
    g.setColour (Col::off);
    g.strokePath (bgArc, juce::PathStrokeType (2.f));
    g.setColour (s.findColour (juce::Slider::rotarySliderFillColourId));
    g.strokePath (valArc, juce::PathStrokeType (2.f));
    g.setColour (Col::ink);
    g.fillRect (juce::Rectangle<float> (3.f, 3.f).withCentre ({ cx + (r - 8) * std::sin (ang), cy - (r - 8) * std::cos (ang) }));
}

void SelectaLookAndFeel::drawButtonBackground (juce::Graphics& g, juce::Button& b, const juce::Colour&, bool, bool)
{
    // Text-only controls; a pattern letter that is on gets a brass block behind it, and any other control
    // that is on gets a faint brass panel, so on and off differ by more than colour.
    if ((bool) b.getProperties()["hex"] && b.getToggleState())
    {
        g.setColour (Col::gold);
        g.fillRect (b.getLocalBounds().toFloat().reduced (2.f, 4.f));
    }
    else if (b.getToggleState())
    {
        g.setColour (Col::gold.withAlpha (0.16f));
        g.fillRect (b.getLocalBounds().toFloat().reduced (1.f, 3.f));
    }
}

void SelectaLookAndFeel::drawButtonText (juce::Graphics& g, juce::TextButton& b, bool over, bool down)
{
    const bool hex = (bool) b.getProperties()["hex"], bare = hex || (bool) b.getProperties()["bare"];
    juce::Colour c = b.getToggleState() ? (hex ? Col::bg : Col::gold) : ((bool) b.getProperties()["strong"] ? Col::ink : Col::mute);
    if (! b.getToggleState() && hex) c = b.findColour (juce::TextButton::textColourOffId);
    if (over && ! b.getToggleState()) c = Col::ink;
    if (down) c = Col::gold2;
    if (! b.isEnabled()) c = Col::mute.withAlpha (0.5f);
    g.setColour (c);
    g.setFont (getTextButtonFont (b, b.getHeight()));
    const auto t = b.getButtonText();
    g.drawFittedText (bare ? t : "[" + t + "]", b.getLocalBounds().reduced (2, 1), juce::Justification::centred, 1);
}

juce::Font SelectaLookAndFeel::getTextButtonFont (juce::TextButton& b, int h)
{
    return juce::Font (juce::FontOptions (Col::mono(), juce::jmin (12.5f, h * 0.5f), (bool) b.getProperties()["hex"] ? juce::Font::bold : juce::Font::plain));
}

void SelectaLookAndFeel::drawToggleButton (juce::Graphics& g, juce::ToggleButton& b, bool over, bool)
{
    const bool on = b.getToggleState();
    if (on)
    {
        g.setColour (Col::gold.withAlpha (0.16f));
        g.fillRect (b.getLocalBounds().toFloat().reduced (1.f, 3.f));
    }
    g.setColour (on ? Col::gold : (over ? Col::ink : Col::mute));
    g.setFont (juce::FontOptions (Col::mono(), 12.5f, juce::Font::plain));
    g.drawFittedText ("[" + b.getButtonText() + "]", b.getLocalBounds(), juce::Justification::centred, 1);
}

void SelectaLookAndFeel::drawComboBox (juce::Graphics& g, int w, int h, bool, int, int, int, int, juce::ComboBox& box)
{
    g.setColour (box.isMouseOver (true) ? Col::ink : Col::mute);
    g.setFont (juce::FontOptions (Col::mono(), 12.5f, juce::Font::plain));
    g.drawText ("[", 0, 0, 10, h, juce::Justification::centredLeft);
    g.drawText (juce::String::fromUTF8 ("\xe2\x96\xbe]"), w - 20, 0, 20, h, juce::Justification::centredRight);
}

juce::Font SelectaLookAndFeel::getLabelFont (juce::Label& l)
{
    // Every label in the monospaced face, at the size and weight it asked for
    const auto f = l.getFont();
    return juce::Font (juce::FontOptions (Col::mono(), f.getHeight(), f.isBold() ? juce::Font::bold : juce::Font::plain));
}

juce::Font SelectaLookAndFeel::getComboBoxFont (juce::ComboBox& box)
{
    return juce::Font (juce::FontOptions (Col::mono(), juce::jmin (12.5f, box.getHeight() * 0.5f), juce::Font::plain));
}

void SelectaLookAndFeel::positionComboBoxText (juce::ComboBox& box, juce::Label& l)
{
    l.setBounds (8, 1, box.getWidth() - 28, box.getHeight() - 2);
    l.setFont (getComboBoxFont (box));
    l.setColour (juce::Label::textColourId, Col::ink);
}

void SelectaLookAndFeel::drawLinearSlider (juce::Graphics& g, int x, int y, int w, int h, float pos, float minPos, float maxPos,
                                           juce::Slider::SliderStyle st, juce::Slider& s)
{
    if ((bool) s.getProperties()["bignum"]) return; // just the number
    if (st == juce::Slider::LinearHorizontal)
    {
        // Macro bars: a 6 px track with a brass fill
        auto r = juce::Rectangle<float> ((float) x, y + h * 0.5f - 3.f, (float) w, 6.f);
        // Same as Nodal Selecta's macros: rounded 6 px track, accent fill, thin ink thumb
        g.setColour (Col::track);
        g.fillRoundedRectangle (r, 3.f);
        g.setColour (Col::gold);
        g.fillRoundedRectangle (r.withWidth (juce::jmax (0.f, pos - (float) x)), 3.f);
        g.setColour (s.isMouseButtonDown() ? Col::gold2 : Col::ink);
        g.fillRect (juce::Rectangle<float> (2.f, 14.f).withCentre ({ pos, r.getCentreY() }));
        return;
    }
    if (st != juce::Slider::LinearBar) { LookAndFeel_V4::drawLinearSlider (g, x, y, w, h, pos, minPos, maxPos, st, s); return; }
    auto r = juce::Rectangle<int> (x, y, w, h).toFloat();
    g.setColour (Col::track);
    g.fillRect (r);
    g.setColour (Col::gold.withAlpha (0.35f));
    g.fillRect (r.withWidth (juce::jmax (0.f, pos - (float) x)));
}

juce::Label* SelectaLookAndFeel::createSliderTextBox (juce::Slider& s)
{
    auto* l = LookAndFeel_V4::createSliderTextBox (s);
    l->setColour (juce::Label::textColourId, Col::ink);
    l->setColour (juce::Label::outlineColourId, juce::Colours::transparentBlack);
    l->setColour (juce::Label::backgroundColourId, juce::Colours::transparentBlack);
    if ((bool) s.getProperties()["bignum"])
        l->setFont (juce::FontOptions (Col::mono(), 22.f, juce::Font::plain));
    else
        l->setFont (juce::FontOptions (Col::mono(), 12.f, juce::Font::plain));
    return l;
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
        muteB[(size_t) r].getProperties().set ("bare", true);
        soloB[(size_t) r].getProperties().set ("bare", true);
        soloB[(size_t) r].setButtonText ("S");
        muteB[(size_t) r].onClick = [this, r] { ed.proc.edit ([&] { ed.proc.sampler.params[(size_t) r].mute = muteB[(size_t) r].getToggleState(); }); };
        // Lane buttons in Nodal Selecta's order: previous / next sound, Lock, Mute, Solo
        prevB[(size_t) r].setButtonText (juce::String::fromUTF8 ("\xe2\x80\xb9"));
        nextB[(size_t) r].setButtonText (juce::String::fromUTF8 ("\xe2\x80\xba"));
        lockB[(size_t) r].setButtonText ("L");
        prevB[(size_t) r].setTooltip ("Previous sound for this pad from the core recording");
        nextB[(size_t) r].setTooltip ("Next sound for this pad from the core recording");
        lockB[(size_t) r].setTooltip ("Lock this lane: Mutate leaves it alone");
        muteB[(size_t) r].setTooltip ("Mute");
        soloB[(size_t) r].setTooltip ("Solo");
        for (auto* b : { &prevB[(size_t) r], &nextB[(size_t) r], &lockB[(size_t) r] })
        {
            b->getProperties().set ("bare", true);
            addAndMakeVisible (b);
        }
        lockB[(size_t) r].setClickingTogglesState (true);
        lockB[(size_t) r].onClick = [this, r] { ed.proc.edit ([&] { ed.proc.sampler.params[(size_t) r].lockMutate = lockB[(size_t) r].getToggleState(); }); repaint(); };
        prevB[(size_t) r].onClick = [this, r] { ed.stepCoreFor (r, -1); };
        nextB[(size_t) r].onClick = [this, r] { ed.stepCoreFor (r, +1); };
        soloB[(size_t) r].onClick = [this, r] { ed.proc.edit ([&] { ed.proc.sampler.params[(size_t) r].solo = soloB[(size_t) r].getToggleState(); }); };
    }
}

void GridView::refreshControls()
{
    for (int r = 0; r < kPads; ++r)
    {
        const bool shown = r < 8 || ed.bankBOpen;
        for (juce::Component* c : { (juce::Component*) &res[(size_t) r], (juce::Component*) &muteB[(size_t) r], (juce::Component*) &soloB[(size_t) r],
                                    (juce::Component*) &prevB[(size_t) r], (juce::Component*) &nextB[(size_t) r], (juce::Component*) &lockB[(size_t) r] })
            c->setVisible (shown);
        lockB[(size_t) r].setToggleState (ed.proc.sampler.params[(size_t) r].lockMutate, juce::dontSendNotification);
        prevB[(size_t) r].setEnabled (ed.proc.core != nullptr);
        nextB[(size_t) r].setEnabled (ed.proc.core != nullptr);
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
        const int y = rowTop (r) + (rowH - 24) / 2;
        res[(size_t) r].setBounds (nameW, y, resW - 6, 24);
        int x = nameW + resW;
        for (auto* b : { &prevB[(size_t) r], &nextB[(size_t) r], &lockB[(size_t) r], &muteB[(size_t) r], &soloB[(size_t) r] }) { b->setBounds (x, y, 18, 24); x += 19; }
    }
}

juce::Rectangle<int> GridView::stepsArea (int r) const
{
    const int x = nameW + resW + msW + 10;
    return { x, rowTop (r), getWidth() - x - 14, rowH };
}

float GridView::stepX (int r, int k, int per) const
{
    const auto a = stepsArea (r);
    return a.getX() + (k + 0.5f) * a.getWidth() / (float) per;
}

float GridView::tickX (int r, double tickInPage) const
{
    const auto a = stepsArea (r);
    const auto res = ed.pattern().rows[(size_t) r].res;
    const int rt = resTicks (res), per = kTicksBar / rt;
    return a.getX() + (float) ((tickInPage / rt + 0.5) * a.getWidth() / per);
}

double GridView::ringTicks (int r, const Step& st) const
{
    // How long this hit actually sounds: sample length (after end point, slices and tuning), cut by decay or gate.
    const auto& p = ed.proc.sampler.params[(size_t) r];
    const auto set = ed.proc.sampler.samples[(size_t) r];
    if (! set || set->original.frames() < 2) return 0;
    const auto& d = set->original;
    double secs = juce::jmax (0.0f, p.end - p.start) * d.frames() / d.sampleRate;
    if (p.sliceOn) secs = d.seconds() / juce::jmax<size_t> (1, slicePoints (p, *set).size());
    secs /= std::pow (2.0, (p.tune + st.pitch) / 12.0);
    const double bpm = juce::jmax (40.0, ed.proc.internalBpm.load());
    const double ticksPerSec = bpm / 60.0 * kPPQ;
    const int rt = resTicks (ed.pattern().rows[(size_t) r].res);
    if (p.gated) secs = juce::jmin (secs, rt / ticksPerSec * st.gate / 100.0);
    else secs = juce::jmin (secs, p.decayMs / 1000.0);
    return secs * ticksPerSec;
}

int GridView::rowAt (int y) const
{
    for (int r = 0; r < (ed.bankBOpen ? kPads : 8); ++r)
        if (y >= rowTop (r) && y < rowTop (r) + rowH) return r;
    return -1;
}

juce::int64 GridView::signature() const
{
    // Everything the static layer depends on; when it changes, the cached image is redrawn.
    juce::int64 h = 1469598103934665603LL;
    auto mix = [&h] (double v) { h = (h ^ (juce::int64) std::llround (v * 1000.0)) * 1099511628211LL; };
    const auto& P = ed.pattern();
    mix (getWidth()); mix (getHeight()); mix (ed.page); mix (ed.selPad); mix (ed.selStep); mix (ed.bankBOpen); mix (dropRow);
    mix (dragRow); mix (dragIdx); mix (P.length16); mix (ed.proc.internalBpm.load());
    for (int r = 0; r < kPads; ++r)
    {
        const auto& row = P.rows[(size_t) r];
        const auto& p = ed.proc.sampler.params[(size_t) r];
        mix ((int) row.res); mix (row.loopLength); mix ((double) row.steps.size());
        for (auto& [i, st] : row.steps) { mix (i); mix (st.velocity); mix (st.accent); mix (st.ratchet); mix (st.pitch); mix (st.gate); mix (st.hasDetail()); }
        mix (p.start); mix (p.end); mix (p.decayMs); mix (p.tune); mix (p.gated); mix (p.choke); mix (p.sliceOn); mix (p.sliceCount); mix (p.mute); mix (p.solo);
        mix ((double) (juce::pointer_sized_int) ed.proc.sampler.samples[(size_t) r].get());
        mix ((double) juce::String (p.name).hashCode());
    }
    return h;
}

void GridView::paint (juce::Graphics& g)
{
    const float scale = (float) g.getInternalContext().getPhysicalPixelScaleFactor();
    const auto sig = signature();
    if (! cache.isValid() || sig != cacheSig || cache.getWidth() != juce::roundToInt (getWidth() * scale))
    {
        cache = juce::Image (juce::Image::ARGB, juce::jmax (1, juce::roundToInt (getWidth() * scale)), juce::jmax (1, juce::roundToInt (getHeight() * scale)), true);
        juce::Graphics cg (cache);
        cg.addTransform (juce::AffineTransform::scale (scale));
        paintStatic (cg);
        cacheSig = sig;
    }
    g.drawImage (cache, getLocalBounds().toFloat());

    // Moving parts: the brass playhead line and the step each row is playing.
    const auto& P = ed.pattern();
    const int rows = ed.bankBOpen ? kPads : 8;
    const int ph0 = ed.proc.sequencer.playhead[0].load();
    {
        const int rt = resTicks (P.rows[0].res), per = kTicksBar / rt, i0 = ed.page * per;
        if (ph0 >= i0 && ph0 < i0 + per && ph0 < P.stepCount (0))
        {
            const float x = stepX (0, ph0 - i0, per);
            g.setColour (Col::gold);
            g.fillRect (x - 0.5f, (float) headH - 6, 1.f, (float) rowTop (rows - 1) + rowH - headH + 6);
        }
    }
    for (int r = 0; r < rows; ++r)
    {
        const auto& row = P.rows[(size_t) r];
        const int rt = resTicks (row.res), per = kTicksBar / rt, i0 = ed.page * per;
        const int ph = ed.proc.sequencer.playhead[(size_t) r].load();
        if (ph < i0 || ph >= i0 + per || ph >= P.stepCount (r)) continue;
        const float x = stepX (r, ph - i0, per), cy = (float) rowTop (r) + rowH * 0.5f;
        auto it = row.steps.find (ph);
        const float d = it != row.steps.end() ? std::round (7.f + 9.f * (it->second.accent ? 1.f : it->second.velocity / 127.f)) + 6.f : 9.f;
        g.setColour (it != row.steps.end() ? Col::gold2 : Col::gold.withAlpha (0.6f));
        g.drawRect (juce::Rectangle<float> (d, d).withCentre ({ x, cy }), 1.f);
    }
    // Velocity readout while dragging a hit
    if (dragRow >= 0 && dragMoved)
        if (auto it = P.rows[(size_t) dragRow].steps.find (dragIdx); it != P.rows[(size_t) dragRow].steps.end())
        {
            const int rt = resTicks (P.rows[(size_t) dragRow].res), per = kTicksBar / rt;
            const float x = stepX (dragRow, dragIdx - ed.page * per, per);
            g.setColour (Col::gold2);
            g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
            g.drawText (juce::String (it->second.velocity), juce::Rectangle<float> (x - 20, (float) rowTop (dragRow) - 8, 40, 14), juce::Justification::centred);
        }
}

void GridView::paintStatic (juce::Graphics& g)
{
    const auto& P = ed.pattern();
    const int rows = ed.bankBOpen ? kPads : 8;

    // Step numbers (row 1's resolution); beat starts brighter
    {
        const int rt = resTicks (P.rows[0].res), per = kTicksBar / rt;
        g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
        for (int k = 0; k < per; ++k)
        {
            const bool beat = (k * rt) % kPPQ == 0;
            g.setColour (beat ? Col::ink2 : Col::mute);
            g.drawText (juce::String (ed.page * per + k + 1), juce::Rectangle<float> (stepX (0, k, per) - 14, 4, 28, 16), juce::Justification::centred);
        }
    }
    g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
    g.setColour (Col::mute);
    g.drawText ("BANK A " + dot1 + " PADS 1-8", 12, 4, 220, 16, juce::Justification::centredLeft);
    if (ed.bankBOpen)
        g.drawText ("BANK B " + dot1 + " PADS 9-16 " + dot1 + " click to fold", 12, rowTop (8) - headH + 6, 420, 16, juce::Justification::centredLeft);

    for (int r = 0; r < rows; ++r)
    {
        const auto& pp = ed.proc.sampler.params[(size_t) r];
        const auto colour = Col::row (r);
        const float cy = (float) rowTop (r) + rowH * 0.5f;
        const float alpha = pp.mute ? 0.3f : 1.f;

        if (r == dropRow)
        {
            g.setColour (Col::gold);
            g.drawRect (juce::Rectangle<float> (2.f, (float) rowTop (r) + 2, (float) getWidth() - 4, (float) rowH - 4), 1.f);
        }
        g.setColour (colour);
        g.fillRect (juce::Rectangle<float> (14, cy - 3, 6, 6));
        g.setColour (r == ed.selPad ? Col::ink : Col::ink2);
        g.setFont (juce::FontOptions (Col::mono(), 12.5f, r == ed.selPad ? juce::Font::bold : juce::Font::plain));
        g.drawText (juce::String (pp.name), 30, (int) cy - 10, nameW - 32, 20, juce::Justification::centredLeft, true);

        const auto& row = P.rows[(size_t) r];
        const int rt = resTicks (row.res), per = kTicksBar / rt, i0 = ed.page * per, cnt = P.stepCount (r);

        // Empty steps: tiny squares, brighter on the beat, dimmer past the row's length
        for (int k = 0; k < per; ++k)
        {
            if (row.steps.count (i0 + k) && i0 + k < cnt) continue;
            const bool beat = (k * rt) % kPPQ == 0;
            g.setColour (i0 + k >= cnt ? Col::off.withAlpha (0.5f) : (beat ? Col::beatDot : Col::off));
            g.fillRect (juce::Rectangle<float> (3, 3).withCentre ({ stepX (r, k, per), cy }));
        }

        // Hits: a square sized by velocity, then a dotted trail as long as the sound rings
        for (auto& [idx, st] : row.steps)
        {
            if (idx < i0 || idx >= i0 + per || idx >= cnt) continue;
            const int k = idx - i0;
            const float x = stepX (r, k, per);
            const float v = st.accent ? 1.f : st.velocity / 127.f;
            const float d = std::round (7.f + 9.f * v);

            double len = ringTicks (r, st);
            if (pp.choke > 0) // a choke group cuts the sound at the next hit in the group
                for (int rr = 0; rr < kPads; ++rr)
                {
                    if (ed.proc.sampler.params[(size_t) rr].choke != pp.choke) continue;
                    const auto& orow = P.rows[(size_t) rr];
                    const int ort = resTicks (orow.res);
                    for (auto& [oi, os] : orow.steps)
                    {
                        const double dt = (double) oi * ort - (double) idx * rt;
                        if (dt > 0 && dt < len && ! (rr == r && oi == idx)) len = dt;
                    }
                }
            const float tx0 = x + d * 0.5f + 4.f, tx1 = juce::jmin ((float) getWidth() - 4.f, tickX (r, (double) k * rt + len));
            for (float tx = tx0; tx < tx1; tx += 5.f)
            {
                const float t = (tx - tx0) / juce::jmax (1.f, tx1 - tx0);
                g.setColour (colour.withAlpha (alpha * (0.7f - 0.5f * t)));
                g.fillRect (juce::Rectangle<float> (tx, cy - 1.f, 2.f, 2.f));
            }

            g.setColour (colour.withAlpha (alpha));
            g.fillRect (juce::Rectangle<float> (d, d).withCentre ({ x, cy }));
            if (st.accent) { g.setColour (Col::bg); g.drawRect (juce::Rectangle<float> (d - 4, d - 4).withCentre ({ x, cy }), 1.f); }
            if (st.hasDetail()) { g.setColour (Col::ink.withAlpha (alpha)); g.fillRect (juce::Rectangle<float> (x + d * 0.5f + 1, cy - d * 0.5f - 3, 2.5f, 2.5f)); }
            if (st.ratchet > 1)
            {
                g.setColour (colour.withAlpha (alpha));
                g.setFont (juce::FontOptions (Col::mono(), 10.5f, juce::Font::plain));
                g.drawText ("x" + juce::String (st.ratchet), juce::Rectangle<float> (x - 12, cy + d * 0.5f + 1, 24, 11), juce::Justification::centred);
            }
            if (r == ed.selPad && idx == ed.selStep)
            {
                g.setColour (Col::gold);
                g.drawRect (juce::Rectangle<float> (d + 6, d + 6).withCentre ({ x, cy }), 1.f);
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
        g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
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

    setWantsKeyboardFocus (true);
    setSize (1240, desiredHeight()); // the window around this view scales it and scrolls when it's taller than the screen
    setBottomTab (0);
    autoBankB();
    // Every control says what it does (1.17: the ones that were missing a tooltip)
    playB.setTooltip ("Play or stop the Standalone's own clock (Space)");
    bpm.setTooltip ("Tempo of the Standalone's clock. Drag up or down, double-click to type.");
    grooveAmt.setTooltip ("How strongly the groove template is applied (100% = as recorded on the original machine)");
    humanize.setTooltip ("Slow, correlated timing and velocity drift, like a player (50% = research defaults). Re-roll changes the performance, not the amount.");
    skip.setTooltip ("Morphs a 4x4 kick toward 2-step by dropping kicks: 4x4, drop beat 4, skipping, 2-step");
    master.setTooltip ("Output level of the whole plugin");
    lengthBox.setTooltip ("Pattern length in steps (up to 256 = 16 bars). Growing a pattern repeats the beat into the new bars.");
    grooveBox.setTooltip ("Groove template: the swing and timing feel of a classic machine (MPC60, SP-1200 and more). Swing is capped by tempo.");
    compT.setTooltip ("Gentle compressor on the whole kit (Main output only)");
    songClearB.setTooltip ("Remove every part from the song");
    filterBox.setTooltip ("Filter type for this pad: low-pass, high-pass or band-pass");
    vintageBox.setTooltip ("Character: the sound of a classic sampler (MPC60, S950) or clean");
    modeBox.setTooltip ("How the pad plays its sample");
    slicesBox.setTooltip ("How many equal slices the sample is cut into in slice mode (Auto finds the hits)");
    condBox.setTooltip ("When the selected step plays: always, every A of B loops, only in fills, never in fills, first loop only, or not first");
    sliceSelBox.setTooltip ("Which slice the selected step plays (In order = one after another)");
    chokeBox.setTooltip ("Choke group: a hit cuts every other sound in the same group with a short fade (closed hat cuts open hat)");
    familyBox.setTooltip ("Sound family, used by Mutate and the presets to know what this pad is");
    reverseT.setTooltip ("Play the sample backwards");
    sliceT.setTooltip ("Cut the sample into slices; each step plays the next slice, or the one it picks");
    accentT.setTooltip ("Accent the selected step: louder by the pad's accent boost");
    grooveT.setTooltip ("Whether this pad follows the groove template (off = stays on the grid)");
    loadB.setTooltip ("Load a sample onto this pad (WAV, AIFF, FLAC, MP3, OGG, up to 30 s)");
    resetB.setTooltip ("Put the built-in sound back on this pad");
    clearLocksB.setTooltip ("Remove every parameter lock from the selected step");
    deleteB.setTooltip ("Delete the selected step");
    coreFillAllB.setTooltip ("Fill all 16 pads from the recording");
    coreFillAB.setTooltip ("Fill pads 1-8 from the recording");
    coreFillBB.setTooltip ("Fill pads 9-16 from the recording");
    kitBankAB.setTooltip ("Show pads 1-8 below");
    kitBankBB.setTooltip ("Show pads 9-16 below");
    for (int i = 0; i < 3; ++i)
        tabs[(size_t) i].setTooltip (i == 0 ? "The pad's sound: tune, start and end, envelope, filter, drive"
                                     : i == 1 ? "The selected step: velocity, probability, ratchet, pitch, gate, nudge, condition"
                                              : "The pad in the mix: level, pan, accent, choke, groove, layers");
    scaleB.setButtonText ("UI " + juce::String (juce::roundToInt (uiScaleShown * 100)) + "%" + juce::String::fromUTF8 (" \xe2\x96\xbe"));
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
    playB.getProperties().set ("strong", true);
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
    bpm.getProperties().set ("bignum", true);
    bpm.setColour (juce::Slider::trackColourId, juce::Colours::transparentBlack);
    bpm.setSliderSnapsToMousePosition (false);
    bpm.setVelocityBasedMode (true);
    setupBar (grooveAmt, grooveAmtL, "GROOVE AMOUNT");
    setupBar (humanize, humanizeL, "HUMANIZE");
    setupBar (skip, skipL, "SKIP");
    setupBar (master, masterL, "MASTER");
    {
        // The four macros are dials in cards along the bottom, each in its own colour.
        juce::Slider* ms[] { &grooveAmt, &humanize, &skip, &master };
        juce::Label* ls[] { &grooveAmtL, &humanizeL, &skipL, &masterL };
        const juce::Colour mc[] { Col::gold, Col::gold, Col::gold, Col::gold };
        for (int i = 0; i < 4; ++i)
        {
            ms[i]->setSliderStyle (juce::Slider::LinearHorizontal);
            ms[i]->setTextBoxStyle (juce::Slider::NoTextBox, false, 0, 0);
            ms[i]->setColour (juce::Slider::rotarySliderFillColourId, mc[i]);
            ms[i]->onValueChange = [this] { repaint(); };
            ls[i]->setVisible (false);
        }
    }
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
    hostL.setFont (juce::FontOptions (11.f));
    bpmL.setFont (juce::FontOptions (11.f));
    bpmL.setJustificationType (juce::Justification::centredRight);
    addAndMakeVisible (hostL);

    for (int i = 0; i < kSlots; ++i)
    {
        auto& b = slots[(size_t) i];
        b.getProperties().set ("hex", true);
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
    for (int i = 0; i < ps::kMaxBars; ++i)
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
    patternL.setText ("PATTERN", juce::dontSendNotification);
    patternL.setFont (juce::FontOptions (11.f));
    barL.setText ("BAR", juce::dontSendNotification);
    barL.setFont (juce::FontOptions (11.f));
    followT.setToggleState (true, juce::dontSendNotification);
    mutateB.getProperties().set ("strong", true);
    fillB.getProperties().set ("strong", true);
    writeB.getProperties().set ("strong", true);
    addAndMakeVisible (statusView);
    {
        // RATE: play at the DAW's tempo times a ratio (the plugin only; the Standalone keeps Play and BPM)
        const auto names = PullupSelectaProcessor::rateNames();
        for (int i = 0; i < names.size(); ++i)
        {
            auto& b = rateB[(size_t) i];
            b.setButtonText (names[i]);
            b.getProperties().set ("hex", true); // bare text, accent block when chosen
            b.setTooltip ("Play at the DAW's tempo x " + names[i] + ", in time with the DAW's bars");
            b.onClick = [this, i] { auto* prm = proc.params.getParameter ("rate"); prm->beginChangeGesture(); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i)); prm->endChangeGesture(); };
            addAndMakeVisible (b);
        }
        macrosTabB.onClick = [this] { setBottomTab (0); };
        kitTabB.onClick = [this] { setBottomTab (1); };
        songTabB.onClick = [this] { setBottomTab (2); };
        undoB.setTooltip ("Undo the last change to the patterns or pad settings (Cmd-Z / Ctrl-Z). Loading a sound isn't undone, but its settings are.");
        redoB.setTooltip ("Redo what you undid (Shift-Cmd-Z / Ctrl-Y)");
        undoB.onClick = [this] { doUndo(); };
        redoB.onClick = [this] { doRedo(); };
        scaleB.getProperties().set ("bare", true);
        scaleB.setTooltip ("Interface size. The window scrolls when it's taller than your screen.");
        scaleB.onClick = [this] { showScaleMenu(); };
        for (auto* b : { &undoB, &redoB, &scaleB }) addAndMakeVisible (b);
        songTabB.setTooltip ("Chain patterns into a song, and drag the pattern or song out as MIDI");
        addAndMakeVisible (songTabB);
        songT.setTooltip ("Play the chain below instead of one pattern. In a DAW the song follows the DAW's position, so it always plays the right part.");
        songT.onClick = [this] { auto s = proc.song; s.on = songT.getToggleState(); proc.setSong (s); showMessage (songSummary()); refreshSong(); };
        addChildComponent (songT);
        for (int i = 0; i < ps::Song::kMax; ++i)
        {
            auto& c = songChips[(size_t) i];
            c.getProperties().set ("hex", true);
            c.setTooltip ("Click to change this part's pattern or repeats, move it or delete it");
            c.onClick = [this, i] { showSongEntryMenu (i); };
            addChildComponent (c);
        }
        songAddB.setTooltip ("Add the pattern you're editing to the end of the song");
        songAddB.onClick = [this]
        {
            auto s = proc.song;
            if (s.count >= ps::Song::kMax) { showMessage ("A song holds up to 32 parts."); return; }
            s.entries[(size_t) s.count++] = { proc.sequencer.currentSlot(), 4 };
            if (s.count == 1) s.on = true;
            proc.setSong (s);
            showMessage (songSummary());
            refreshSong();
        };
        songClearB.onClick = [this] { proc.setSong ({}); showMessage ("Song cleared."); refreshSong(); };
        for (auto* d : { &dragPatB, &dragSongB })
        {
            const bool song = d == &dragSongB;
            d->setTooltip (song ? "Drag onto a MIDI track to drop one pass of the song, as played (groove and humanize included). Click to save it as a file."
                                : "Drag onto a MIDI track to drop this pattern, as played (groove and humanize included). Click to save it as a file.");
            d->makeFile = [this, song] { juce::String msg; auto f = proc.exportMidi (song, msg); showMessage (f.existsAsFile() ? "MIDI: " + msg : msg); return f; };
            d->onClick = [this, song] { saveMidiAs (song); };
        }
        for (auto* c : std::initializer_list<juce::Component*> { &songAddB, &songClearB, &dragPatB, &dragSongB }) addChildComponent (c);
        macrosTabB.setTooltip ("Groove amount, Humanize, Skip and Master");
        kitTabB.setTooltip ("Build a kit from a long recording: drop one in, then fill the pads from it");
        addAndMakeVisible (macrosTabB);
        addAndMakeVisible (kitTabB);

        // Kit header, as in Nodal Selecta: where the sounds come from, the recording, the bank shown, Fit to role
        synthKitB.setTooltip ("Use the built-in synth kit on every pad");
        recKitB.setTooltip ("Fill every pad with the best match for its role from the loaded recording");
        synthKitB.onClick = [this] { confirm ("Use the synth kit on all 16 pads?", "This replaces the sounds on every pad. Patterns and pad settings stay as they are.", "Use synth kit",
                                              [this] { proc.useSynthKit(); showMessage ("All 16 pads use the synth kit."); refreshAll(); }); };
        recKitB.onClick = [this]
        {
            if (! proc.core) { showMessage ("Drop a long recording on the plugin, or use Load recording, first."); return; }
            confirm ("Fill all 16 pads from the recording?", "This replaces the sounds on every pad. Patterns and pad settings stay as they are.", "Fill",
                     [this] { showMessage (proc.buildKitFromCore (0)); refreshAll(); });
        };
        kitBankAB.onClick = [this] { kitBank = 0; refreshKitRows(); repaint(); };
        kitBankBB.onClick = [this] { kitBank = 1; refreshKitRows(); repaint(); };
        fitT.setTooltip ("Filter, level and gently compress each recorded sound toward its pad's role, so kicks sound like kicks and hats like hats. Off: the plain level match.");
        fitT.onClick = [this]
        {
            proc.coreFitToRole = fitT.getToggleState();
            int n = 0;
            if (proc.core) for (int p = 0; p < kPads; ++p) if (proc.padFromCore[(size_t) p] && proc.applyCorePad (p).isEmpty()) ++n;
            showMessage (juce::String ("Fit to role ") + (proc.coreFitToRole ? "on" : "off") + (n > 0 ? dot1 + juce::String (n) + " pads updated" : juce::String()));
            refreshAll();
        };
        spanBar = std::make_unique<ParamBar> ("SPAN", juce::NormalisableRange<double> (0, 60, 1), 24, [] (double v) { return juce::String ((int) v) + " dB"; });
        spanBar->get = [this] { return (double) proc.coreSpanDb; };
        spanBar->set = [this] (double v) { proc.coreSpanDb = (float) v; };
        spanBar->commit = [this] { if (proc.coreFitToRole) refitRecordedPads(); };
        punchBar = std::make_unique<ParamBar> ("PUNCH", juce::NormalisableRange<double> (0, 1, 0.01), 0.5, [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; });
        punchBar->get = [this] { return (double) proc.corePunch; };
        punchBar->set = [this] (double v) { proc.corePunch = (float) v; };
        punchBar->commit = [this] { if (proc.coreFitToRole) refitRecordedPads(); };
        punchBar->setTooltip ("Transient shaping (Fit to role): lifts each hit's attack (kicks and snares up to 6 dB) and tightens its tail");
        subBar = std::make_unique<ParamBar> ("SUB", juce::NormalisableRange<double> (0, 1, 0.01), 0.4, [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; });
        subBar->get = [this] { return (double) proc.coreSub; };
        subBar->set = [this] (double v) { proc.coreSub = (float) v; };
        subBar->commit = [this] { if (proc.coreFitToRole) refitRecordedPads(); };
        subBar->setTooltip ("A sine sub under recorded kicks, at the kick's own pitch with a short drop (Fit to role)");
        keyB.getProperties().set ("bare", true);
        keyB.setTooltip ("Tunes recorded kicks, toms and tones to the nearest note of the track's key (at most a semitone)");
        keyB.onClick = [this] { showKeyMenu(); };
        outsB.setTooltip ("Send pads to separate outputs (turn on outputs 2-8 in your DAW first)");
        outsB.onClick = [this] { showOutputMenu (-1, outsB); };
        spanBar->setTooltip ("How much quieter the brightest sounds sit than the lowest ones (Fit to role)");
        sensBar = std::make_unique<ParamBar> ("SENSITIVITY", juce::NormalisableRange<double> (0, 1, 0.01), 0.5, [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; });
        sensBar->get = [this] { return (double) proc.coreSensitivity; };
        sensBar->set = [this] (double v) { proc.coreSensitivity = (float) v; };
        sensBar->setTooltip ("Higher finds quieter and softer sounds. Applies when the recording is analysed (Analyse again).");
        varBar = std::make_unique<ParamBar> ("VARIETY", juce::NormalisableRange<double> (0, 1, 0.01), 0.6, [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; });
        varBar->get = [this] { return (double) proc.coreVariety; };
        varBar->set = [this] (double v) { proc.coreVariety = (float) v; };
        varBar->setTooltip ("Higher keeps the pads from sounding alike. Applies the next time pads are filled.");
        for (auto* c : std::initializer_list<juce::Component*> { &synthKitB, &recKitB, &kitBankAB, &kitBankBB, &fitT, spanBar.get(), sensBar.get(), varBar.get(),
                                                                 punchBar.get(), subBar.get(), &keyB, &outsB }) addChildComponent (c);

        // One row per pad: choices 1-8, type, then Tune, Decay, Level and Pan
        for (int i = 0; i < 8; ++i)
        {
            auto& row = kitRows[(size_t) i];
            for (int c = 0; c < 8; ++c)
            {
                auto& ch = row.chips[(size_t) c];
                ch.setButtonText (juce::String (c + 1));
                ch.getProperties().set ("hex", true);
                ch.setTooltip ("Choice " + juce::String (c + 1) + " from the recording (1 = best match). Shift-click to layer it under the pad's sound.");
                ch.onClick = [this, i, c]
                {
                    const int pad = kitBank * 8 + i; selPad = pad;
                    showMessage (juce::ModifierKeys::getCurrentModifiers().isShiftDown() ? proc.toggleCoreLayer (pad, c) : proc.setCoreChoice (pad, c));
                    refreshAll();
                };
                addChildComponent (ch);
            }
            row.typeB.getProperties().set ("bare", true);
            row.typeB.setTooltip ("The type this pad asks the recording for; click to pick it again as another type");
            row.typeB.onClick = [this, i] { showRetakeMenuFor (kitBank * 8 + i, kitRows[(size_t) i].typeB); };
            addChildComponent (row.typeB);
            row.outB.getProperties().set ("bare", true);
            row.outB.setTooltip ("Which output this pad plays on (outputs 2-8 must be turned on in your DAW)");
            row.outB.onClick = [this, i] { showOutputMenu (kitBank * 8 + i, kitRows[(size_t) i].outB); };
            addChildComponent (row.outB);
            auto padOf = [this, i] { return (size_t) (kitBank * 8 + i); };
            auto bar = [&] (int k, const char* l, juce::NormalisableRange<double> r, double rs, std::function<juce::String (double)> f, bool bi,
                            std::function<double (const PadParams&)> gf, std::function<void (PadParams&, double)> sf)
            {
                auto b = std::make_unique<ParamBar> (l, r, rs, std::move (f), bi);
                b->get = [this, padOf, gf] { return gf (proc.sampler.params[padOf()]); };
                b->set = [this, padOf, sf] (double v) { proc.edit ([&] { sf (proc.sampler.params[padOf()], v); }); };
                static const char* tips[] { "Pitch in semitones (a DAW parameter too). Drag, Shift for fine, double-click to reset.",
                                            "How long the hit rings, in ms (a DAW parameter too). Drag, Shift for fine, double-click to reset.",
                                            "Volume of the pad (a DAW parameter too). Drag, Shift for fine, double-click to reset.",
                                            "Left to right (a DAW parameter too). Drag, Shift for fine, double-click to reset." };
                b->setTooltip (tips[juce::jlimit (0, 3, k)]);
                addChildComponent (*b);
                row.bars[(size_t) k] = std::move (b);
            };
            juce::NormalisableRange<double> decayR (10, 4000); decayR.setSkewForCentre (400);
            bar (0, "TUNE", { -24, 24, 0.1 }, 0, [] (double v) { return (v > 0 ? "+" : "") + juce::String (v, 1) + " st"; }, true,
                 [] (const PadParams& p) { return (double) p.tune; }, [] (PadParams& p, double v) { p.tune = (float) v; });
            bar (1, "DECAY", decayR, 600, [] (double v) { return juce::String ((int) v) + " ms"; }, false,
                 [] (const PadParams& p) { return (double) p.decayMs; }, [] (PadParams& p, double v) { p.decayMs = (float) v; });
            bar (2, "LEVEL", { 0, 1, 0.01 }, 0.8, [] (double v) { return juce::String (juce::roundToInt (v * 100)) + "%"; }, false,
                 [] (const PadParams& p) { return (double) p.level; }, [] (PadParams& p, double v) { p.level = (float) v; });
            bar (3, "PAN", { -1, 1, 0.01 }, 0, [] (double v) { return std::abs (v) < 0.01 ? juce::String ("C") : (v < 0 ? "L" : "R") + juce::String (juce::roundToInt (std::abs (v) * 100)); }, true,
                 [] (const PadParams& p) { return (double) p.pan; }, [] (PadParams& p, double v) { p.pan = (float) v; });
        }
    }
    statusView.note = "Press [ PLAY ] or Space. Arrow keys change preset.";
    message.setVisible (false); // messages show on the status line
    prevPreset.setButtonText (juce::String::fromUTF8 ("\xe2\x80\xb9"));
    nextPreset.setButtonText (juce::String::fromUTF8 ("\xe2\x80\xba"));
    presetInfo.setColour (juce::Label::textColourId, Col::mute);
    presetInfo.setFont (juce::FontOptions (12.f));
    addAndMakeVisible (presetInfo);
    legendL.setColour (juce::Label::textColourId, Col::mute);
    legendL.setFont (juce::FontOptions (11.5f));
    legendL.setJustificationType (juce::Justification::centredRight);
    legendL.setText (U8 ("square size = velocity \xc2\xb7 dotted trail = how long it rings \xc2\xb7 click to toggle \xc2\xb7 drag up/down for velocity \xc2\xb7 right-click to edit"),
                     juce::dontSendNotification);
    addAndMakeVisible (legendL);
    bankBB.onClick = [this] { setBankBOpen (! bankBOpen); };
    bankBB.setTooltip ("Show or hide pads 9-16");
    soundB.onClick = [this] { setSoundOpen (! soundOpen); };
    soundB.setTooltip ("The selected pad's sound, its steps, its mix, and building a kit from a long recording");
    addAndMakeVisible (bankBB);
    addAndMakeVisible (soundB);
    followT.setTooltip ("While playing, show the bar under the playhead");
    addAndMakeVisible (followT);

    for (int n : { 4, 8, 12, 16, 24, 32, 48, 64, 96, 128, 192, 256 }) lengthBox.addItem (juce::String (n) + " steps", n);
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
        presetBox.setWantsKeyboardFocus (false); // the up and down keys change presets from anywhere in the window (see keyPressed)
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
        feelT.setTooltip ("Loading a preset also sets its tempo and swing");
        addAndMakeVisible (feelT);
    }
    compA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.params, "busComp", compT);
    addAndMakeVisible (compT);
    midiA = std::make_unique<juce::AudioProcessorValueTreeState::ButtonAttachment> (proc.params, "midiOut", midiT);
    midiT.setTooltip ("Send every hit out as a MIDI note (pad 1 = C1 ... pad 16 = D#2, channel 1), so your DAW can record the pattern on a MIDI track");
    addAndMakeVisible (midiT);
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
    juce::String info;
    if (P.preset >= 0)
    {
        const auto& d = presets()[(size_t) P.preset].def;
        info = U8 (d.family) + dot1 + U8 (d.origin);
        if (*d.popularisedBy) info << dot1 << U8 (d.popularisedBy);
    }
    else if (! P.userPreset.empty()) info = "User preset";
    presetInfo.setText (info, juce::dontSendNotification);
    presetInfo.setTooltip (info);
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

bool PullupSelectaEditor::keyPressed (const juce::KeyPress& k)
{
    // Up and down step through the factory presets, wherever you last clicked in the window.
    // Same keys as Nodal Selecta: Space plays and stops, the arrow keys change preset
    // Undo / redo: Cmd-Z and Shift-Cmd-Z on a Mac, Ctrl-Z and Ctrl-Y (or Shift-Ctrl-Z) on Windows
    const auto mods = k.getModifiers();
    if (mods.isCommandDown() && (k.getKeyCode() == 'Z' || k.getKeyCode() == 'z')) { if (mods.isShiftDown()) doRedo(); else doUndo(); return true; }
    if (mods.isCommandDown() && (k.getKeyCode() == 'Y' || k.getKeyCode() == 'y')) { doRedo(); return true; }
    // Up and down change preset (as in Nodal Selecta); a loaded preset can be undone. Left and right move between bars.
    if (k == juce::KeyPress::upKey)   { stepPreset (-1); return true; }
    if (k == juce::KeyPress::downKey) { stepPreset (+1); return true; }
    if (k == juce::KeyPress::leftKey || k == juce::KeyPress::rightKey)
    {
        const int nBars = juce::jmax (1, (proc.patterns[(size_t) proc.sequencer.currentSlot()].length16 + 15) / 16);
        const int np = juce::jlimit (0, nBars - 1, page + (k == juce::KeyPress::rightKey ? 1 : -1));
        if (np != page) { page = np; if (proc.sequencer.running.load()) followT.setToggleState (false, juce::dontSendNotification); grid.repaint(); refreshAll(); }
        return true;
    }
    if (k == juce::KeyPress::spaceKey && proc.isStandalone()) { playB.triggerClick(); return true; } // in a DAW, Space goes to the DAW
    return false;
}

void PullupSelectaEditor::mouseDown (const juce::MouseEvent& e)
{
    if (proc.isStandalone() || e.eventComponent == this) grabKeyboardFocus();
    if (e.mods.isPopupMenu() && (e.eventComponent == &presetBox || presetBox.isParentOf (e.eventComponent)))
        showPresetContextMenu();
    if (e.mods.isPopupMenu())
        for (int i = 0; i < kSlots; ++i)
            if (e.eventComponent == &slots[(size_t) i]) { showSlotMenu (i); return; }
    // Kit tab: click a pad's name to select it and hear it
    if (bottomTab == 1 && e.eventComponent == this && kitRowsArea.contains (e.getPosition()) && e.x < kitRowsArea.getX() + 170)
    {
        selectPad (kitBank * 8 + (e.y - kitRowsArea.getY()) / kitRowH, true);
        repaint (kitRowsArea);
    }
}

void PullupSelectaEditor::setBankBOpen (bool open)
{
    if (open == bankBOpen) return;
    bankBOpen = open;
    grid.refreshControls();
    setSize (getWidth(), desiredHeight());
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
    int n = 0, locked = 0;
    uint32_t mask = 0;
    for (int r = 0; r < kPads; ++r) if (proc.sampler.params[(size_t) r].lockMutate) { mask |= 1u << r; ++locked; }
    proc.edit ([&] { n = mutatePattern (pattern(), (uint32_t) juce::Random::getSystemRandom().nextInt(), mask); });
    selStep = -1;
    refreshAll();
    showMessage ("Mutated: " + juce::String (n) + " small changes" + (locked > 0 ? " (" + juce::String (locked) + " locked lane" + (locked > 1 ? "s" : "") + " left alone)" : juce::String())
                 + ". The kick on the beat and the backbeat stay put. Write to keep it.");
}

PullupSelectaEditor::Knob* PullupSelectaEditor::addKnob (std::vector<std::unique_ptr<Knob>>& group, const juce::String& name, double lo, double hi, double step, double mid)
{
    auto k = std::make_unique<Knob>();
    k->s.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    k->s.setColour (juce::Slider::textBoxOutlineColourId, juce::Colours::transparentBlack);
    k->s.setColour (juce::Slider::textBoxHighlightColourId, Col::gold.withAlpha (0.3f));
    k->s.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 70, 16);
    k->s.setRange (lo, hi, step);
    if (mid > lo && mid < hi) k->s.setSkewFactorFromMidPoint (mid);
    k->l.setText (name, juce::dontSendNotification);
    k->l.setJustificationType (juce::Justification::centred);
    k->l.setColour (juce::Label::textColourId, Col::mute);
    k->l.setFont (juce::FontOptions (12.f));
    {
        // Every knob says what it does
        static const std::map<juce::String, juce::String> tips {
            { "Tune", "Pitch of the pad in semitones. With a step selected, locks it for that step only." },
            { "Start", "Where the sample starts playing (0 = the beginning). Lockable per step." },
            { "End", "Where the sample stops playing (1 = the end); the hit fades out before it." },
            { "Attack", "Fade-in time in ms: 0 for a sharp hit, more to soften the front." },
            { "Decay", "How long the hit rings, in ms (cut short by the sample's end). Lockable per step." },
            { "Cutoff", "Filter frequency in Hz. Lockable per step." },
            { "Resonance", "Filter emphasis around the cutoff. Lockable per step." },
            { "Drive", "Saturation: warmer and louder as it goes up. Lockable per step." },
            { "Velocity", "How hard the selected step hits (1-127); also drawn as the hit's size." },
            { "Probability", "Chance the selected step plays each time round (100% = always). Seeded, so a loop repeats the same way." },
            { "Ratchet", "Repeats within the selected step (1 = a single hit)." },
            { "Pitch", "Semitones added to the pad's tune for the selected step." },
            { "Gate", "Length of the selected step, as % of a step, when the pad is gated." },
            { "Nudge ms", "Moves the selected step earlier (-) or later (+) by up to 30 ms." },
            { "Level", "Volume of the pad (also a DAW parameter: Pad n Level)." },
            { "Pan", "Left to right placement of the pad (also a DAW parameter: Pad n Pan)." },
            { "Accent boost", "How much louder accented steps play on this pad." },
            { "Row loop", "Loops this row after this many steps (0 = follows the pattern), for polymeters." },
        };
        if (auto it = tips.find (name); it != tips.end()) { k->s.setTooltip (it->second); k->l.setTooltip (it->second); }
    }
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
    for (auto* c : std::initializer_list<juce::ComboBox*> { &filterBox, &vintageBox, &modeBox, &slicesBox, &condBox, &sliceSelBox, &chokeBox, &familyBox, &varBox })
        addChildComponent (c);
    varBox.addItemList ({ "One sound", "Round robin", "Velocity layers", "Random" }, 1);
    varBox.setTooltip ("With layers: cycle through them, pick by how hard the hit is (soft to hard by loudness), or pick at random");
    varBox.onChange = [this] { if (! refreshing) proc.edit ([&] { proc.sampler.params[(size_t) selPad].variation = varBox.getSelectedId() - 1; }); };
    layersB.setTooltip ("Extra sounds for this pad: files of your own, or more choices from the recording");
    layersB.onClick = [this] { showLayersMenu(); };
    addChildComponent (layersB);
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
    for (int i = 0; i < (int) coreChips.size(); ++i)
    {
        // Numbered choices for the selected pad, like Nodal Selecta's slice chips
        auto& c = coreChips[(size_t) i];
        c.setButtonText (juce::String (i + 1));
        c.getProperties().set ("hex", true); // bare text, accent block when it's the current choice
        c.setTooltip ("Choice " + juce::String (i + 1) + " for this pad");
        c.onClick = [this, i] { showMessage (proc.setCoreChoice (selPad, i)); refreshAll(); };
        addChildComponent (c);
    }

    setTab (0);
}

void PullupSelectaEditor::setTab (int t)
{
    tab = t;
    for (int i = 0; i < 4; ++i) tabs[(size_t) i].setToggleState (i == t, juce::dontSendNotification);
    for (auto& k : padKnobs) { k->s.setVisible (t == 0); k->l.setVisible (t == 0); }
    for (auto& k : stepKnobs) { k->s.setVisible (t == 1 && selStep >= 0); k->l.setVisible (t == 1 && selStep >= 0); }
    for (auto& k : mixKnobs) { k->s.setVisible (t == 2); k->l.setVisible (t == 2); }
    for (auto* c : std::initializer_list<juce::Component*> { &filterBox, &vintageBox, &modeBox, &slicesBox, &reverseT, &sliceT, &loadB, &resetB, &wave, &sliceFade })
        c->setVisible (t == 0);
    for (auto* c : std::initializer_list<juce::Component*> { &condBox, &sliceSelBox, &accentT, &clearLocksB, &deleteB })
        c->setVisible (t == 1 && selStep >= 0);
    lockInfo.setVisible (t == 1);
    for (auto* c : std::initializer_list<juce::Component*> { &chokeBox, &grooveT, &varBox, &layersB }) c->setVisible (t == 2);
    familyBox.setVisible (false); // row colours are fixed per pad in this look
    if (! soundOpen)
    {
        // Drawer closed: hide everything in it
        for (auto& b : tabs) b.setVisible (false);
        for (auto* grp : { &padKnobs, &stepKnobs, &mixKnobs }) for (auto& k : *grp) { k->s.setVisible (false); k->l.setVisible (false); }
        for (auto* c : std::initializer_list<juce::Component*> { &panelTitle, &filterBox, &vintageBox, &modeBox, &slicesBox, &reverseT, &sliceT, &loadB, &resetB, &wave,
                                                                &sliceFade, &condBox, &sliceSelBox, &accentT, &clearLocksB, &deleteB, &lockInfo, &chokeBox, &grooveT, &varBox, &layersB })
            c->setVisible (false);
    }
    else { for (int i = 0; i < 3; ++i) tabs[(size_t) i].setVisible (true); tabs[3].setVisible (false); panelTitle.setVisible (true); }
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
    soundOpen = true; // editing a step needs the drawer
    setSize (getWidth(), desiredHeight());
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
    {
        const int nl = proc.layerCount (selPad);
        varBox.setSelectedId (p.variation + 1, juce::dontSendNotification);
        varBox.setEnabled (nl > 0);
        layersB.setButtonText ("Layers: " + juce::String (nl + 1) + (nl == 0 ? " sound" : " sounds") + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    }
    familyBox.setSelectedId (p.family + 1, juce::dontSendNotification);
    grooveT.setToggleState (p.followGroove, juce::dontSendNotification);

    refreshCoreStrip();
    // Step controls only show when a step is selected
    for (auto& k : stepKnobs) { k->s.setVisible (soundOpen && tab == 1 && st); k->l.setVisible (soundOpen && tab == 1 && st); }
    for (auto* c : std::initializer_list<juce::Component*> { &condBox, &sliceSelBox, &accentT, &clearLocksB, &deleteB }) c->setVisible (soundOpen && tab == 1 && st);
    soundB.setButtonText (juce::String::fromUTF8 (soundOpen ? "\xe2\x96\xbe  Sound" : "\xe2\x96\xb8  Sound") + dot1 + juce::String (p.name));
    refreshing = false;
    wave.repaint();
}

void PullupSelectaEditor::showMessage (const juce::String& m)
{
    message.setText (m, juce::dontSendNotification);
    messageTicks = 30 * 5;
    statusView.note = m;
    statusView.repaint();
}

void StatusView::paint (juce::Graphics& g)
{
    // Like Nodal Selecta's status line: LABEL value pairs, then the latest message
    float x = 0;
    const juce::Font key (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain)), val (juce::FontOptions (Col::mono(), 11.f, juce::Font::bold));
    for (auto& [k, v] : items)
    {
        g.setFont (key); g.setColour (Col::mute);
        g.drawText (k, juce::Rectangle<float> (x, 0, 200, (float) getHeight()), juce::Justification::centredLeft);
        x += juce::GlyphArrangement::getStringWidth (key, k) + 6;
        g.setFont (val); g.setColour (Col::ink);
        g.drawText (v, juce::Rectangle<float> (x, 0, 200, (float) getHeight()), juce::Justification::centredLeft);
        x += juce::GlyphArrangement::getStringWidth (val, v) + 18;
    }
    g.setFont (key); g.setColour (Col::ink2);
    g.drawText (note, juce::Rectangle<float> (x, 0, (float) getWidth() - x, (float) getHeight()), juce::Justification::centredLeft, true);
}

void PullupSelectaEditor::stepCoreFor (int pad, int delta)
{
    // The lane's previous / next buttons: other sounds for this pad from the core recording
    if (! proc.core) { showMessage ("Load a long recording in Sound > Core to choose other sounds for this pad."); return; }
    const auto msg = proc.padFromCore[(size_t) pad] ? proc.stepCoreAlternative (pad, delta) : proc.applyCorePad (pad);
    selPad = pad;
    selStep = -1;
    refreshAll();
    showMessage (msg.isNotEmpty() ? msg : "Pad " + juce::String (pad + 1) + ": " + proc.coreSliceLabel (proc.core->getResult().kit[(size_t) pad].sliceIndex()) + ".");
}

void PullupSelectaEditor::filesDropped (const juce::StringArray& paths, int x, int y)
{
    fileDragOver = false;
    juce::Array<juce::File> items;
    for (const auto& p : paths) items.add (juce::File (p));
    if (items.isEmpty()) return;
    // Drop on a row to start there. Several files dropped outside the rows fill the set from pad 1.
    if (bottomTab == 1 && dropArea.expanded (0, 120).contains (x, y) && items.size() == 1) { startCoreAnalysis (items.getFirst(), true); return; }
    const int r = grid.rowAt (y - grid.getY());
    const bool several = items.size() > 1 || items.getFirst().isDirectory();
    const int startPad = r >= 0 ? r : (several ? 0 : selPad);

    // A single long recording, dropped anywhere, becomes the kit's recording straight away (as in Nodal Selecta)
    if (! several)
        if (std::unique_ptr<juce::AudioFormatReader> rd (proc.formats.createReaderFor (items.getFirst())); rd && rd->sampleRate > 0
            && rd->lengthInSamples > (juce::int64) (rd->sampleRate * 30.0))
        {
            startCoreAnalysis (items.getFirst(), true);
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
    redoB.setEnabled (proc.canRedo());
    if (bottomTab == 2 && proc.sequencer.songEntry.load() != lastSongEntry) refreshSong();
    const bool host = proc.hostIsPlaying.load();
    const bool playing = host || proc.internalPlaying.load();
    playB.setButtonText (proc.internalPlaying.load() ? " STOP " : " PLAY ");
    playB.setToggleState (proc.internalPlaying.load(), juce::dontSendNotification);
    hostL.setText (host ? "Synced to host" : (proc.internalPlaying.load() ? "Internal clock" : "Stopped"), juce::dontSendNotification);

    if (! focusGrabbed && isShowing() && proc.isStandalone()) { focusGrabbed = true; grabKeyboardFocus(); } // in a DAW, keys stay with the DAW until you click the plugin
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
        b.setColour (juce::TextButton::textColourOffId, proc.patterns[(size_t) i].empty() ? Col::mute : Col::ink);
    }
    if (++nameCheck % 6 == 0 && proc.presetDisplayName (proc.sequencer.currentSlot()) != lastShownName) updatePresetCombo(); // the * appears as soon as you edit
    static int lastSlot = -1;
    if (cur != lastSlot) { lastSlot = cur; page = 0; selStep = -1; autoBankB(); rebuildPresetMenu(); refreshAll(); }

    // Bars: the edited bar is lit; the bar under the playhead gets a gold tint. Follow keeps them together.
    const int pb = proc.sequencer.playingBar.load();
    const int nBars = (pattern().length16 + 15) / 16;
    if (followT.getToggleState() && playing && pb >= 0 && pb < nBars && pb != page) { page = pb; resized(); grid.repaint(); }
    for (int i = 0; i < ps::kMaxBars; ++i)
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

    if (messageTicks > 0 && --messageTicks == 0) { message.setText ({}, juce::dontSendNotification); statusView.note = {}; statusView.repaint(); }
    if (nameCheck % 6 == 3)
    {
        // Live readouts on the status line
        const auto& P = pattern();
        int hits = 0;
        for (int r = 0; r < kPads; ++r) for (auto& [i, st] : P.rows[(size_t) r].steps) if (i < P.stepCount (r)) ++hits;
        const int ph = proc.sequencer.playhead[0].load();
        const int per = kTicksBar / resTicks (P.rows[0].res);
        const int rateIdx = (int) proc.params.getRawParameterValue ("rate")->load();
        for (int i = 0; i < (int) rateB.size(); ++i) rateB[(size_t) i].setToggleState (i == rateIdx, juce::dontSendNotification);
        decltype (statusView.items) items {
            { "BAR", juce::String (ph >= 0 ? ph / per + 1 : 1) + "/" + juce::String ((P.length16 + 15) / 16) },
            { "STEP", ph >= 0 ? juce::String (ph % per + 1) : juce::String ("-") },
            { "HITS", juce::String (hits) } };
        if (! proc.isStandalone())
        {
            items.push_back ({ "RATE", PullupSelectaProcessor::rateNames()[rateIdx] });
            if (proc.hostIsPlaying.load()) items.push_back ({ "BPM", juce::String (proc.effectiveBpm.load(), 1) });
            else if (statusView.note.isEmpty() || statusView.note.startsWith ("Press")) statusView.note = "Start your DAW's transport to play.";
        }
        int locked = 0;
        for (auto& p : proc.sampler.params) locked += p.lockMutate ? 1 : 0;
        if (locked > 0) items.push_back ({ "LOCKED", juce::String (locked) });
        if (proc.core) items.push_back ({ "CORE", proc.core->getSourceFile().getFileNameWithoutExtension().substring (0, 24) });
        if (items != statusView.items) { statusView.items = items; statusView.repaint(); }
    }
    if (playing) grid.repaint();
}

void PullupSelectaEditor::paint (juce::Graphics& g)
{
    g.fillAll (Col::bg);
    // No panels: just a hairline above the Sound drawer and above the macros
    g.setColour (Col::edge);
    if (soundOpen) g.fillRect (16, gridCard.getBottom() + 6, getWidth() - 32, 1);
    g.fillRect (16, bottomTabArea.getY() - 6, getWidth() - 32, 1);
    if (! proc.isStandalone() && ! rateB[0].getBounds().isEmpty())
    {
        g.setColour (Col::mute);
        g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
        g.drawText ("RATE", rateB[0].getX() - 40, rateB[0].getY(), 36, rateB[0].getHeight(), juce::Justification::centredRight);
    }
    if (bottomTab == 2 && ! songArea.isEmpty())
    {
        g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
        g.setColour (Col::mute);
        if (proc.song.count == 0)
            g.drawText ("No song yet: pick a pattern (A-H) and press + Add, then add more parts.", songArea.getX(), songArea.getY() + 40, songArea.getWidth(), 28, juce::Justification::centredLeft);
        g.drawText (U8 ("click a part = pattern, repeats, move, delete \xc2\xb7 song mode follows the DAW's position \xc2\xb7 drag MIDI onto a track, or click to save a .mid"),
                    songArea.getX(), songArea.getBottom() - 18, songArea.getWidth(), 16, juce::Justification::centredLeft);
    }
    if (bottomTab == 1 && ! dropArea.isEmpty())
    {
        // Nodal Selecta's drop zone: dashed box, a thin progress line while analysing
        juce::Path box, dashed;
        box.addRectangle (dropArea.toFloat().reduced (0.5f));
        const float dash[] { 4.f, 3.f };
        juce::PathStrokeType (1.f).createDashedStroke (dashed, box, dash, 2);
        g.setColour (fileDragOver ? Col::gold : Col::beatDot);
        g.fillPath (dashed);
        g.setFont (juce::FontOptions (Col::mono(), 12.f, juce::Font::plain));
        g.setColour (Col::ink);
        g.drawText ("[+] Drop a long recording", dropArea.reduced (14, 0), juce::Justification::centredLeft);
        g.setColour (Col::mute);
        g.drawText (U8 ("\xc2\xb7 WAV, AIFF, FLAC, MP3 or OGG up to about 30 minutes, or use Load recording"), dropArea.reduced (14, 0).withTrimmedLeft (210), juce::Justification::centredLeft, true);
        // Pad rows: colour, name; the column guide above them; the key below
        g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
        g.setColour (Col::mute);
        g.drawText (juce::String ("PADS ") + (kitBank == 0 ? "1-8" : "9-16") + dot1 + "CHOICES FROM THE RECORDING" + dot1 + "TYPE",
                    kitRowsArea.getX(), kitRowsArea.getY() - 22, 600, 18, juce::Justification::centredLeft);
        for (int i = 0; i < 8; ++i)
        {
            const int pad = kitBank * 8 + i, y = kitRowsArea.getY() + i * kitRowH;
            g.setColour (Col::row (pad));
            g.fillRect (kitRowsArea.getX() + 2, y + kitRowH / 2 - 3, 6, 6);
            g.setColour (pad == selPad ? Col::ink : Col::ink2);
            g.setFont (juce::FontOptions (Col::mono(), 12.5f, pad == selPad ? juce::Font::bold : juce::Font::plain));
            g.drawText (juce::String (proc.sampler.params[(size_t) pad].name), kitRowsArea.getX() + 16, y, 150, kitRowH, juce::Justification::centredLeft, true);
        }
        g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
        g.setColour (Col::mute);
        g.drawText (U8 ("click a name = hear it \xc2\xb7 numbers = choices (1 = best match), shift-click = layer it under (+) \xc2\xb7 type = pick again as another type \xc2\xb7 OUT = output \xc2\xb7 bars: drag, double-click resets"),
                    kitRowsArea.getX(), kitRowsArea.getBottom() + 2, kitRowsArea.getWidth(), 16, juce::Justification::centredLeft);
        if (proc.isCoreAnalysing())
        {
            auto bar = juce::Rectangle<float> ((float) dropArea.getX(), (float) dropArea.getBottom() - 2, (float) dropArea.getWidth(), 2.f);
            g.setColour (Col::track); g.fillRect (bar);
            g.setColour (Col::gold); g.fillRect (bar.withWidth (bar.getWidth() * juce::jlimit (0.f, 1.f, proc.coreProgress.load())));
        }
    }

    // Logo: the labyrinth mark, brass at the rim fading to white at the centre
    {
        static const juce::Image logo = juce::ImageCache::getFromMemory (BinaryData::logo_png, BinaryData::logo_pngSize);
        g.drawImage (logo, juce::Rectangle<float> ((float) topCard.getX() + 12, (float) topCard.getY() + 9, 34.f, 34.f), juce::RectanglePlacement::centred);
    }
    g.setColour (Col::ink);
    g.setFont (juce::FontOptions (Col::mono(), 14.f, juce::Font::bold));
    const juce::String nm ("PULLUP_SELECTA");
    const int tx = topCard.getX() + 52;
    g.drawText (nm, tx, topCard.getY(), 150, topCard.getHeight(), juce::Justification::centredLeft);
    const int nw = (int) juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), nm);
    g.setColour (Col::mute);
    g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
    g.drawText (juce::String (JucePlugin_VersionString).upToLastOccurrenceOf (".", false, false), tx + nw + 8, topCard.getY() + 1, 40, topCard.getHeight(), juce::Justification::centredLeft);

    // Macros: label on the left, value on the right, bar underneath
    juce::Slider* ms[] { &grooveAmt, &humanize, &skip, &master };
    const char* names[] { "GROOVE AMOUNT", "HUMANIZE", "SKIP", "MASTER" };
    for (int i = 0; i < 4; ++i)
    {
        auto c = macroCards[(size_t) i].withHeight (22);
        if (c.isEmpty()) continue;
        g.setColour (Col::mute);
        g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
        g.drawText (names[i], c, juce::Justification::centredLeft);
        g.setColour (Col::ink);
        g.setFont (juce::FontOptions (Col::mono(), 15.f, juce::Font::plain));
        g.drawText (ms[i]->getTextFromValue (ms[i]->getValue()), c, juce::Justification::centredRight);
    }
}

int PullupSelectaEditor::desiredHeight() const
{
    return 132 + 8 + grid.heightFor (bankBOpen) + 24 + 26 + 10 + (soundOpen ? 12 + drawerH : 0) + 12 + 6 + 28 + 14 + (bottomTab == 0 ? 52 : bottomTab == 1 ? kitH : songH) + 18;
}

void PullupSelectaEditor::resized()
{
    const int W = getWidth();
    topCard = { 16, 10, W - 32, 52 };
    const int y1 = 21;
    // Row 1, as in Nodal Selecta: name and version, then RATE in a DAW (Play and BPM in the Standalone);
    // the pattern letters and bus comp on the right.
    const bool sa = proc.isStandalone();
    int x = 232;
    for (auto* c : { (juce::Component*) &playB, (juce::Component*) &bpm, (juce::Component*) &bpmL }) c->setVisible (sa);
    hostL.setVisible (false);
    for (auto& b : rateB) b.setVisible (! sa);
    if (sa)
    {
        playB.setBounds (x, y1, 84, 30); x += 92;
        bpm.setBounds (x, y1 - 3, 66, 36); x += 68;
        bpmL.setBounds (x, y1, 34, 30); x += 40;
    }
    else
    {
        x += 40; // RATE label
        for (auto& b : rateB) { const int w = 12 + 7 * b.getButtonText().length(); b.setBounds (x, y1, w, 30); x += w + 1; }
    }
    int rx = W - 30;
    compT.setBounds (rx - 106, y1, 106, 30); rx -= 110;
    midiT.setBounds (rx - 100, y1, 100, 30); rx -= 110;
    for (int i = (int) slots.size() - 1; i >= 0; --i) { slots[(size_t) i].setBounds (rx - 32, y1 - 1, 32, 32); rx -= 34; }
    patternL.setBounds (rx - 64, y1, 60, 30);

    // Row 2: < preset >, the preset's description, then the actions
    const int y2 = 72;
    prevPreset.setBounds (16, y2, 32, 32);
    presetBox.setBounds (52, y2, 200, 32);
    nextPreset.setBounds (256, y2, 32, 32);
    int r2 = W - 16;
    auto place = [&r2, y2] (juce::Component& c, int w) { c.setBounds (r2 - w, y2, w, 32); r2 -= w + 6; };
    place (reseedB, 66);
    place (grooveBox, 112);
    place (autoFillBox, 112);
    place (fillBox, 150);
    place (fillB, 52);
    place (feelT, 130);
    place (mutateB, 72);
    place (writeB, 60);
    presetInfo.setBounds (296, y2 + 8, juce::jmax (0, r2 - 296), 16);
    statusView.setBounds (18, 110, W - 36, 16);

    // Grid, then the key under it (as in Nodal Selecta), then pattern length, bars and the panel toggles
    const int gh = grid.heightFor (bankBOpen);
    grid.setBounds (24, 140, W - 48, gh);
    legendL.setJustificationType (juce::Justification::centredLeft);
    legendL.setBounds (28, grid.getBottom() + 2, W - 56, 18);
    const int fy = grid.getBottom() + 24;
    int fx = 28;
    lengthBox.setBounds (fx, fy, 112, 26); fx += 120;
    barL.setBounds (fx, fy, 36, 26); fx += 38;
    const int nBars = (pattern().length16 + 15) / 16;
    if (page >= nBars) page = nBars - 1;
    const int pw = nBars <= 4 ? 32 : 24;
    for (int i = 0; i < ps::kMaxBars; ++i)
    {
        pages[(size_t) i].setVisible (i < nBars);
        pages[(size_t) i].setToggleState (i == page, juce::dontSendNotification);
        if (i < nBars) { pages[(size_t) i].setBounds (fx, fy, pw, 26); fx += pw + 2; }
    }
    followT.setBounds (fx + 6, fy, 110, 26);
    bankBB.setButtonText (juce::String::fromUTF8 (bankBOpen ? "\xe2\x88\x92  Bank B" : "+  Bank B") + dot1 + "pads 9-16" + (bankBOpen ? juce::String() : dot1 + "click to show"));
    bankBB.setBounds (W - 32 - 466, fy, 236, 26);
    soundB.setButtonText (juce::String::fromUTF8 (soundOpen ? "\xe2\x96\xbe  Sound" : "\xe2\x96\xb8  Sound") + dot1 + juce::String (proc.sampler.params[(size_t) selPad].name));
    soundB.setToggleState (soundOpen, juce::dontSendNotification);
    soundB.setBounds (W - 32 - 224, fy, 224, 26);
    gridCard = { 16, 132, W - 32, fy + 26 + 10 - 132 };

    // Sound drawer (pad, step and mix)
    int y = gridCard.getBottom() + 12;
    if (soundOpen)
    {
        layoutPanel ({ 16, y + 10, W - 32, drawerH - 14 });
        y += drawerH + 12;
    }

    // Macros and Kit tabs, as in Nodal Selecta
    bottomTabArea = { 16, y + 6, W - 32, 28 };
    macrosTabB.setBounds (16, y + 6, 86, 28);
    scaleB.setBounds (W - 16 - 104, y + 6, 104, 28);
    redoB.setBounds (scaleB.getX() - 4 - 64, y + 6, 64, 28);
    undoB.setBounds (redoB.getX() - 4 - 64, y + 6, 64, 28);
    kitTabB.setBounds (106, y + 6, 56, 28);
    songTabB.setBounds (166, y + 6, 66, 28);
    const int py = y + 6 + 28 + 14;
    juce::Slider* ms[] { &grooveAmt, &humanize, &skip, &master };
    const int cw = (W - 32 - 3 * 28) / 4;
    for (int i = 0; i < 4; ++i)
    {
        macroCards[(size_t) i] = bottomTab == 0 ? juce::Rectangle<int> { 16 + i * (cw + 28), py, cw, 48 } : juce::Rectangle<int>();
        ms[i]->setVisible (bottomTab == 0);
        ms[i]->setBounds (16 + i * (cw + 28), py + 26, cw, 18);
    }
    layoutKit ({ 16, py, W - 32, kitH });
    layoutSong ({ 16, py, W - 32, songH });
}

void PullupSelectaEditor::setBottomTab (int t)
{
    bottomTab = t;
    macrosTabB.setToggleState (t == 0, juce::dontSendNotification);
    kitTabB.setToggleState (t == 1, juce::dontSendNotification);
    songTabB.setToggleState (t == 2, juce::dontSendNotification);
    for (auto* c : std::initializer_list<juce::Component*> { &songT, &songAddB, &songClearB, &dragPatB, &dragSongB }) c->setVisible (t == 2);
    refreshSong();
    for (auto* c : std::initializer_list<juce::Component*> { &coreMap, &coreInfo, &coreLoadB, &coreReB, &synthKitB, &recKitB, &kitBankAB, &kitBankBB, &fitT,
                                                            spanBar.get(), sensBar.get(), varBar.get(), punchBar.get(), subBar.get(), &keyB, &outsB })
        c->setVisible (t == 1);
    for (auto& row : kitRows)
    {
        for (auto& c : row.chips) c.setVisible (t == 1);
        row.typeB.setVisible (t == 1);
        row.outB.setVisible (t == 1);
        for (auto& b : row.bars) b->setVisible (t == 1);
    }
    refreshKitRows();
    setSize (getWidth(), desiredHeight());
    resized();
    repaint();
}

void PullupSelectaEditor::layoutKit (juce::Rectangle<int> r)
{
    // Nodal Selecta's Kit layout: source and recording buttons with settings, the dashed drop zone,
    // a status line, the map of the recording, then a row per pad
    auto row1 = r.removeFromTop (26);
    synthKitB.setBounds (row1.removeFromLeft (96)); row1.removeFromLeft (2);
    recKitB.setBounds (row1.removeFromLeft (140)); row1.removeFromLeft (8);
    coreLoadB.setBounds (row1.removeFromLeft (140)); row1.removeFromLeft (2);
    coreReB.setBounds (row1.removeFromLeft (120)); row1.removeFromLeft (8);
    kitBankAB.setBounds (row1.removeFromLeft (66)); kitBankBB.setBounds (row1.removeFromLeft (66));
    varBar->setBounds (row1.removeFromRight (120)); row1.removeFromRight (12);
    sensBar->setBounds (row1.removeFromRight (120));
    r.removeFromTop (6);
    // Fit to role and its club-punch settings, then output routing
    auto row2 = r.removeFromTop (26);
    fitT.setBounds (row2.removeFromLeft (120)); row2.removeFromLeft (8);
    spanBar->setBounds (row2.removeFromLeft (120)); row2.removeFromLeft (12);
    punchBar->setBounds (row2.removeFromLeft (120)); row2.removeFromLeft (12);
    subBar->setBounds (row2.removeFromLeft (120)); row2.removeFromLeft (16);
    keyB.setBounds (row2.removeFromLeft (150));
    outsB.setBounds (row2.removeFromRight (110));
    r.removeFromTop (6);
    dropArea = r.removeFromTop (30);
    coreInfo.setBounds (r.removeFromTop (22));
    coreMap.setBounds (r.removeFromTop (74));
    r.removeFromTop (26);
    kitRowsArea = r.removeFromTop (8 * kitRowH);
    for (int i = 0; i < 8; ++i)
    {
        auto row = kitRowsArea.withY (kitRowsArea.getY() + i * kitRowH).withHeight (kitRowH);
        row.removeFromLeft (170);
        auto& kr = kitRows[(size_t) i];
        for (auto& c : kr.chips) c.setBounds (row.removeFromLeft (24).reduced (0, 3));
        row.removeFromLeft (10);
        kr.typeB.setBounds (row.removeFromLeft (110).reduced (0, 2));
        kr.outB.setBounds (row.removeFromLeft (64).reduced (0, 2));
        row.removeFromLeft (10);
        const int bw = (row.getWidth() - 3 * 16) / 4;
        for (auto& b : kr.bars) { b->setBounds (row.removeFromLeft (bw).withTrimmedTop (1)); row.removeFromLeft (16); }
    }
    // Old Core-tab controls replaced by the rows above
    for (auto* c : std::initializer_list<juce::Component*> { &corePadInfo, &coreSensL, &coreVarL, &coreSens, &coreVar, &corePrevB, &coreNextB,
                                                            &coreRetakeB, &coreFillAllB, &coreFillAB, &coreFillBB })
        c->setVisible (false);
    for (auto& c : coreChips) c.setVisible (false);
}

void PullupSelectaEditor::setSoundOpen (bool open)
{
    if (open == soundOpen) return;
    soundOpen = open;
    setSize (getWidth(), desiredHeight());
    setTab (tab);
    resized();
    repaint();
}

void PullupSelectaEditor::layoutPanel (juce::Rectangle<int> r)
{
    auto top = r.removeFromTop (30).reduced (12, 0);
    tabs[3].setVisible (false); // Core lives on the Kit tab now
    for (int i = 2; i >= 0; --i) tabs[(size_t) i].setBounds (top.removeFromRight (64)), top.removeFromRight (4);
    panelTitle.setBounds (top);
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
    else
    {
        auto rest = placeKnobs (mixKnobs, r);
        auto col = rest.removeFromLeft (170);
        chokeBox.setBounds (col.removeFromTop (28)); col.removeFromTop (4);
        familyBox.setBounds (col.removeFromTop (28)); col.removeFromTop (4);
        grooveT.setBounds (col.removeFromTop (28));
        rest.removeFromLeft (8);
        auto col2 = rest.removeFromLeft (190);
        varBox.setBounds (col2.removeFromTop (28)); col2.removeFromTop (4);
        layersB.setBounds (col2.removeFromTop (28));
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
    juce::ignoreUnused (g); // the drop highlight is drawn in the grid's cached layer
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
    g.setColour (Col::panel);
    g.fillRect (a);
    chipRects.clear();

    auto& proc = ed.proc;
    if (! proc.core || proc.isCoreAnalysing())
    {
        g.setFont (juce::FontOptions (Col::mono(), 12.f, juce::Font::plain));
        g.setColour (Col::mute);
        g.drawFittedText (proc.isCoreAnalysing() ? proc.coreStage() + "..."
                                                 : juce::String ("Every sound found in the recording shows here, coloured by type: Kick, Snare, Hat, Rim, Tom/Bell, Shaker, Tone and Texture. "
                                                                 "Click one to hear it, drag it onto a pad, or use Fill to put the best matches on the pads."),
                          a.reduced (16, 10).toNearestInt(), juce::Justification::centred, 3);
        return;
    }

    const auto& r = proc.core->getResult();
    const double total = (double) juce::jmax<int64_t> (1, r.totalSamples);

    // Type chips: count per type; click to show only that type
    {
        float x = b.getX();
        g.setFont (juce::FontOptions (Col::mono(), 11.5f, juce::Font::plain));
        for (int t = 0; t < chopper::numSoundTypes; ++t)
        {
            const auto label = juce::String (chopper::typeName ((chopper::SoundType) t)) + " " + juce::String (r.typeCounts[(size_t) t]);
            const float w = juce::GlyphArrangement::getStringWidth (g.getCurrentFont(), label) + 24;
            juce::Rectangle<float> chip (x, b.getY(), w, (float) chipH);
            chipRects.push_back (chip);
            const bool on = filter < 0 || filter == t;
            if (filter == t) { g.setColour (Col::soundType (t).withAlpha (0.2f)); g.fillRect (chip); }
            g.setColour (Col::soundType (t).withAlpha (on ? 1.f : 0.35f));
            g.fillRect (chip.getX() + 7, chip.getCentreY() - 3, 6.f, 6.f);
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
    g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
    for (int p = 0; p < kPads; ++p)
    {
        if (! proc.padFromCore[(size_t) p] || (size_t) p >= r.kit.size()) continue;
        const int idx = r.kit[(size_t) p].sliceIndex();
        if (idx < 0) continue;
        const float x0 = fracToX (r.slices[(size_t) idx].startSample / total);
        if (x0 < a.getX() - 20 || x0 > a.getRight()) continue;
        juce::Rectangle<float> tag (x0 - 1, a.getY() + 3 + (p % 3) * 15.f, 18, 13);
        g.setColour (p == ed.selPad ? Col::gold2 : Col::ink.withAlpha (0.85f));
        g.fillRect (tag);
        g.setColour (Col::bg);
        g.drawText (juce::String (p + 1), tag, juce::Justification::centred);
    }
    g.restoreState();

    // Zoom readout
    if (viewLen < 0.999)
    {
        g.setColour (Col::mute);
        g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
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
    if (! ed.proc.core && ! ed.proc.isCoreAnalysing()) { ed.chooseCoreRecording(); return; } // the empty drop zone is a button too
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
    setBottomTab (1);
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
    {
        const int n = has ? (int) proc.core->getResult().kit[(size_t) selPad].candidates.size() : 0;
        const int cur = has && proc.padFromCore[(size_t) selPad] ? proc.core->getResult().kit[(size_t) selPad].selected : -1;
        for (int i = 0; i < (int) coreChips.size(); ++i)
        {
            coreChips[(size_t) i].setEnabled (i < n && ! busy);
            coreChips[(size_t) i].setToggleState (i == cur, juce::dontSendNotification);
        }
    }
    coreMap.repaint();
    refreshKitRows();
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

//==============================================================================
ParamBar::ParamBar (juce::String l, juce::NormalisableRange<double> r, double rs, std::function<juce::String (double)> f, bool bi)
    : label (std::move (l)), range (r), reset (rs), fmt (std::move (f)), bipolar (bi)
{
    setMouseCursor (juce::MouseCursor::LeftRightResizeCursor);
}

void ParamBar::paint (juce::Graphics& g)
{
    const double v = get ? get() : reset;
    auto b = getLocalBounds();
    g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
    g.setColour (Col::mute);
    g.drawText (label, b.removeFromTop (14), juce::Justification::centredLeft);
    g.setColour (isEnabled() ? Col::ink2 : Col::mute);
    g.setFont (juce::FontOptions (Col::mono(), 11.f, juce::Font::plain));
    g.drawText (fmt ? fmt (v) : juce::String (v, 2), getLocalBounds().removeFromTop (14), juce::Justification::centredRight);
    const float th = 4.f, y = (float) getHeight() - 6.f;
    const auto tr = juce::Rectangle<float> (0, y - th / 2, (float) getWidth(), th);
    g.setColour (Col::track);
    g.fillRoundedRectangle (tr, th / 2);
    const float pos = (float) range.convertTo0to1 (juce::jlimit (range.start, range.end, v)) * (float) getWidth();
    const float a = bipolar ? juce::jmin (pos, getWidth() * 0.5f) : 0.f, e = bipolar ? juce::jmax (pos, getWidth() * 0.5f) : pos;
    if (isEnabled())
    {
        g.setColour (Col::gold);
        g.fillRoundedRectangle (juce::Rectangle<float> (a, tr.getY(), juce::jmax (0.f, e - a), th), th / 2);
        g.setColour (dragging ? Col::gold2 : Col::ink);
        g.fillRect (juce::Rectangle<float> (2.f, 10.f).withCentre ({ juce::jlimit (1.f, getWidth() - 1.f, pos), tr.getCentreY() }));
    }
}

void ParamBar::mouseDown (const juce::MouseEvent&)
{
    startNorm = range.convertTo0to1 (juce::jlimit (range.start, range.end, get ? get() : reset));
    dragging = true;
    repaint();
}

void ParamBar::mouseDrag (const juce::MouseEvent& e)
{
    const double d = (e.getDistanceFromDragStartX() - e.getDistanceFromDragStartY()) / 220.0 * (e.mods.isShiftDown() ? 0.2 : 1.0);
    if (set) set (range.convertFrom0to1 (juce::jlimit (0.0, 1.0, startNorm + d)));
    repaint();
}

void ParamBar::mouseDoubleClick (const juce::MouseEvent&)
{
    if (set) set (reset);
    if (commit) commit();
    repaint();
}

void ParamBar::mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails& w)
{
    const double n = juce::jlimit (0.0, 1.0, range.convertTo0to1 (get ? get() : reset) + (w.deltaY + w.deltaX) * 0.05);
    if (set) set (range.convertFrom0to1 (n));
    if (commit) commit();
    repaint();
}

void PullupSelectaEditor::refreshKitRows()
{
    const bool has = proc.core != nullptr;
    synthKitB.setToggleState (std::none_of (proc.padFromCore.begin(), proc.padFromCore.end(), [] (bool b) { return b; }), juce::dontSendNotification);
    recKitB.setToggleState (std::any_of (proc.padFromCore.begin(), proc.padFromCore.end(), [] (bool b) { return b; }), juce::dontSendNotification);
    kitBankAB.setToggleState (kitBank == 0, juce::dontSendNotification);
    kitBankBB.setToggleState (kitBank == 1, juce::dontSendNotification);
    fitT.setToggleState (proc.coreFitToRole, juce::dontSendNotification);
    keyB.setButtonText ("KEY " + (proc.coreKey < 0 ? juce::String ("off") : PullupSelectaProcessor::keyNames()[proc.coreKey]) + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    for (int i = 0; i < 8; ++i)
    {
        auto& row = kitRows[(size_t) i];
        const int pad = kitBank * 8 + i;
        const auto* k = has ? &proc.core->getResult().kit[(size_t) pad] : nullptr;
        const int n = k ? (int) k->candidates.size() : 0;
        for (int c = 0; c < 8; ++c)
        {
            row.chips[(size_t) c].setEnabled (c < n);
            row.chips[(size_t) c].setToggleState (k && proc.padFromCore[(size_t) pad] && k->selected == c, juce::dontSendNotification);
            const bool layered = k && proc.padFromCore[(size_t) pad] && proc.coreLayer[(size_t) pad] == c;
            row.chips[(size_t) c].setButtonText ((layered ? "+" : "") + juce::String (c + 1));
        }
        const int o = proc.sampler.params[(size_t) pad].out;
        row.outB.setButtonText ("OUT " + (o == 0 ? juce::String ("M") : juce::String (o + 1)) + juce::String::fromUTF8 (" \xe2\x96\xbe"));
        row.typeB.setButtonText (k ? juce::String (chopper::typeName (k->role)) + juce::String::fromUTF8 (" \xe2\x96\xbe") : PullupSelectaProcessor::padRoleName (pad));
        row.typeB.setEnabled (has);
        for (auto& b : row.bars) b->repaint();
    }
}

juce::String PullupSelectaEditor::songSummary() const
{
    const auto& s = proc.song;
    if (s.count == 0) return "Song: empty. Add patterns with + Add.";
    juce::StringArray parts;
    int bars = 0;
    for (int i = 0; i < s.count; ++i)
    {
        const auto& e = s.entries[(size_t) i];
        parts.add (juce::String::charToString ((juce::juce_wchar) ('A' + e.slot)) + " x" + juce::String (e.repeats));
        bars += (proc.patterns[(size_t) e.slot].length16 + 15) / 16 * e.repeats;
    }
    return juce::String ("Song ") + (s.on ? "on" : "off") + dot1 + parts.joinIntoString (", ") + dot1 + juce::String (bars) + " bars, then it loops";
}

void PullupSelectaEditor::layoutSong (juce::Rectangle<int> r)
{
    songArea = r;
    auto row1 = r.removeFromTop (26);
    songT.setBounds (row1.removeFromLeft (130)); row1.removeFromLeft (12);
    songAddB.setBounds (row1.removeFromLeft (80)); row1.removeFromLeft (4);
    songClearB.setBounds (row1.removeFromLeft (70));
    dragSongB.setBounds (row1.removeFromRight (170)); row1.removeFromRight (8);
    dragPatB.setBounds (row1.removeFromRight (180));
    r.removeFromTop (12);
    const int perRow = 16, cw = (r.getWidth() - (perRow - 1) * 4) / perRow;
    for (int i = 0; i < ps::Song::kMax; ++i)
        songChips[(size_t) i].setBounds (r.getX() + (i % perRow) * (cw + 4), r.getY() + (i / perRow) * 32, cw, 28);
}

void PullupSelectaEditor::refreshSong()
{
    const auto& s = proc.song;
    const int playingEntry = proc.sequencer.songEntry.load();
    lastSongEntry = playingEntry;
    songT.setToggleState (s.on, juce::dontSendNotification);
    for (int i = 0; i < ps::Song::kMax; ++i)
    {
        auto& c = songChips[(size_t) i];
        const bool used = i < s.count;
        c.setVisible (bottomTab == 2 && used);
        if (! used) continue;
        const auto& e = s.entries[(size_t) i];
        c.setButtonText (juce::String (i + 1) + "  " + juce::String::charToString ((juce::juce_wchar) ('A' + e.slot)) + " x" + juce::String (e.repeats));
        c.setToggleState (i == playingEntry, juce::dontSendNotification);
    }
    dragSongB.setEnabled (s.active());
    repaint (songArea);
}

void PullupSelectaEditor::showSongEntryMenu (int i)
{
    if (i >= proc.song.count) return;
    juce::PopupMenu m, pat, rep;
    const auto e = proc.song.entries[(size_t) i];
    for (int sl = 0; sl < ps::kSlots; ++sl)
        pat.addItem (100 + sl, juce::String ("Pattern ") + juce::String::charToString ((juce::juce_wchar) ('A' + sl)) + dot1 + proc.presetDisplayName (sl), true, sl == e.slot);
    for (int r : { 1, 2, 3, 4, 6, 8, 12, 16, 32 }) rep.addItem (200 + r, juce::String (r) + (r == 1 ? " time" : " times"), true, r == e.repeats);
    m.addSectionHeader ("Part " + juce::String (i + 1));
    m.addSubMenu ("Pattern", pat);
    m.addSubMenu ("Repeats", rep);
    m.addItem (1, "Move left", i > 0);
    m.addItem (2, "Move right", i + 1 < proc.song.count);
    m.addItem (3, "Duplicate", proc.song.count < ps::Song::kMax);
    m.addItem (4, "Delete");
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (songChips[(size_t) i]), [this, i] (int id)
    {
        if (id <= 0) return;
        auto s = proc.song;
        auto& en = s.entries;
        if (id >= 200) en[(size_t) i].repeats = id - 200;
        else if (id >= 100) en[(size_t) i].slot = id - 100;
        else if (id == 1) std::swap (en[(size_t) i], en[(size_t) i - 1]);
        else if (id == 2) std::swap (en[(size_t) i], en[(size_t) i + 1]);
        else if (id == 3) { for (int k = s.count; k > i + 1; --k) en[(size_t) k] = en[(size_t) k - 1]; en[(size_t) i + 1] = en[(size_t) i]; ++s.count; }
        else if (id == 4) { for (int k = i; k + 1 < s.count; ++k) en[(size_t) k] = en[(size_t) k + 1]; --s.count; if (s.count == 0) s.on = false; }
        proc.setSong (s);
        showMessage (songSummary());
        refreshSong();
    });
}

void PullupSelectaEditor::saveMidiAs (bool song)
{
    juce::String msg;
    const auto tmp = proc.exportMidi (song, msg);
    if (! tmp.existsAsFile()) { showMessage (msg); return; }
    chooser = std::make_unique<juce::FileChooser> ("Save MIDI", juce::File::getSpecialLocation (juce::File::userMusicDirectory).getChildFile (tmp.getFileName()), "*.mid");
    chooser->launchAsync (juce::FileBrowserComponent::saveMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::warnAboutOverwriting,
                          [this, tmp, msg] (const juce::FileChooser& fc)
    {
        auto f = fc.getResult();
        if (f == juce::File()) return;
        if (! f.hasFileExtension ("mid")) f = f.withFileExtension ("mid");
        showMessage (tmp.copyFileTo (f) ? "Saved " + f.getFileName() + dot1 + msg : "Couldn't save " + f.getFullPathName() + ".");
    });
}

void PullupSelectaEditor::showLayersMenu()
{
    const int pad = selPad;
    juce::PopupMenu m;
    const int nl = proc.layerCount (pad);
    m.addSectionHeader ("Pad " + juce::String (pad + 1) + ": " + juce::String (nl + 1) + (nl == 0 ? " sound" : " sounds"));
    m.addItem (1, "Add layer files...", nl < ps::Sampler::kMaxLayers);
    const bool rec = proc.core && proc.padFromCore[(size_t) pad];
    for (int k = 1; k <= 3; ++k)
        m.addItem (10 + k, "From the recording: its own sound + " + juce::String (k) + " more choice" + (k > 1 ? "s" : ""), rec, rec && proc.coreVariations[(size_t) pad] == k);
    m.addSeparator();
    m.addItem (2, "Clear layers", nl > 0);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (layersB), [this, pad] (int id)
    {
        if (id == 1)
        {
            chooser = std::make_unique<juce::FileChooser> ("Add layers to pad " + juce::String (pad + 1), juce::File(), proc.formats.getWildcardForAllFormats());
            chooser->launchAsync (juce::FileBrowserComponent::openMode | juce::FileBrowserComponent::canSelectFiles | juce::FileBrowserComponent::canSelectMultipleItems,
                                  [this, pad] (const juce::FileChooser& fc)
            {
                if (fc.getResults().isEmpty()) return;
                showMessage (proc.addLayerFiles (pad, fc.getResults()));
                refreshAll();
            });
        }
        else if (id > 10) { showMessage (proc.setCoreVariations (pad, id - 10)); refreshAll(); }
        else if (id == 2) { proc.clearLayers (pad); showMessage ("Pad " + juce::String (pad + 1) + " plays one sound again."); refreshAll(); }
    });
}


void PullupSelectaEditor::doUndo()
{
    showMessage (proc.undo());
    selStep = -1;
    refreshAll();
    grid.repaint();
}

void PullupSelectaEditor::doRedo()
{
    showMessage (proc.redo());
    selStep = -1;
    refreshAll();
    grid.repaint();
}

void PullupSelectaEditor::showScaleMenu()
{
    juce::PopupMenu m;
    m.addSectionHeader ("Interface size");
    const int sizes[] { 75, 85, 100, 115, 125, 150 };
    for (int pct : sizes) m.addItem (pct, juce::String (pct) + "%", true, juce::roundToInt (uiScaleShown * 100) == pct);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (scaleB), [safe = juce::Component::SafePointer<PullupSelectaEditor> (this)] (int id)
    {
        if (safe == nullptr || id <= 0) return;
        if (safe->onUiScale) safe->onUiScale (id / 100.f);
        safe->scaleB.setButtonText ("UI " + juce::String (id) + "%" + juce::String::fromUTF8 (" \xe2\x96\xbe"));
    });
}

void PullupSelectaEditor::showSlotMenu (int slot)
{
    const auto letter = [] (int i) { return juce::String::charToString ((juce::juce_wchar) ('A' + i)); };
    const auto& P = proc.patterns[(size_t) slot];
    const int nBars = juce::jmax (1, (P.length16 + 15) / 16);
    juce::PopupMenu m, dup;
    m.addSectionHeader ("Pattern " + letter (slot) + dot1 + proc.presetDisplayName (slot));
    m.addItem (1, "Copy pattern " + letter (slot));
    m.addItem (2, "Paste into " + letter (slot), patternClipboard != nullptr);
    for (int i = 0; i < kSlots; ++i) if (i != slot) dup.addItem (100 + i, "Pattern " + letter (i) + dot1 + proc.presetDisplayName (i));
    m.addSubMenu ("Duplicate " + letter (slot) + " to", dup);
    m.addSeparator();
    m.addItem (3, "Clear bar " + juce::String (juce::jlimit (1, nBars, page + 1)) + " of " + letter (slot), slot == proc.sequencer.currentSlot());
    m.addItem (4, "Clear pattern " + letter (slot));
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (slots[(size_t) slot]),
                     [safe = juce::Component::SafePointer<PullupSelectaEditor> (this), slot, letter] (int id)
    {
        if (safe == nullptr || id <= 0) return;
        auto& self = *safe;
        auto& pr = self.proc;
        juce::String msg;
        if (id == 1) { self.patternClipboard = std::make_unique<ps::Pattern> (pr.patterns[(size_t) slot]); msg = "Pattern " + letter (slot) + " copied."; }
        else if (id == 2 && self.patternClipboard) { pr.edit ([&] { pr.patterns[(size_t) slot] = *self.patternClipboard; }); msg = "Pasted into pattern " + letter (slot) + ". Undo brings the old one back."; }
        else if (id >= 100) { const int to = id - 100; pr.edit ([&] { pr.patterns[(size_t) to] = pr.patterns[(size_t) slot]; }); msg = "Pattern " + letter (slot) + " duplicated to " + letter (to) + "."; }
        else if (id == 3)
        {
            const int bar = self.page;
            int removed = 0;
            pr.edit ([&]
            {
                for (auto& row : pr.patterns[(size_t) slot].rows)
                {
                    const int per = ps::kTicksBar / ps::resTicks (row.res);
                    for (auto it = row.steps.begin(); it != row.steps.end();)
                        if (it->first / per == bar) { it = row.steps.erase (it); ++removed; } else ++it;
                }
            });
            msg = "Bar " + juce::String (bar + 1) + " cleared (" + juce::String (removed) + " hits). Undo brings them back.";
        }
        else if (id == 4)
        {
            int removed = 0;
            pr.edit ([&] { for (auto& row : pr.patterns[(size_t) slot].rows) { removed += (int) row.steps.size(); row.steps.clear(); } });
            msg = "Pattern " + letter (slot) + " cleared (" + juce::String (removed) + " hits). Undo brings them back.";
        }
        self.showMessage (msg);
        self.refreshAll();
        self.grid.repaint();
    });
}

void PullupSelectaEditor::refitRecordedPads()
{
    if (! proc.core) return;
    int n = 0;
    for (int p = 0; p < kPads; ++p) if (proc.padFromCore[(size_t) p] && proc.applyCorePad (p).isEmpty()) ++n;
    if (n > 0) showMessage (juce::String (n) + " recorded pads refitted.");
    refreshAll();
}

void PullupSelectaEditor::showKeyMenu()
{
    juce::PopupMenu m, mi, ma;
    m.addItem (1, "Off: keep each sound's own pitch", true, proc.coreKey < 0);
    const auto names = PullupSelectaProcessor::keyNames();
    for (int k = 0; k < 12; ++k) mi.addItem (k + 2, names[k], true, proc.coreKey == k);
    for (int k = 12; k < 24; ++k) ma.addItem (k + 2, names[k], true, proc.coreKey == k);
    m.addSubMenu ("Minor", mi);
    m.addSubMenu ("Major", ma);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (keyB), [this] (int id)
    {
        if (id <= 0) return;
        proc.coreKey = id - 2;
        refitRecordedPads();
        juce::StringArray moved;
        for (int p = 0; p < kPads; ++p)
            if (std::abs (proc.coreKeyShift[(size_t) p]) > 0.05f)
                moved.add ("pad " + juce::String (p + 1) + " " + (proc.coreKeyShift[(size_t) p] > 0 ? "+" : "") + juce::String (proc.coreKeyShift[(size_t) p], 2) + " st");
        showMessage (proc.coreKey < 0 ? juce::String ("Key off: sounds keep their own pitch.")
                                      : "Key " + PullupSelectaProcessor::keyNames()[proc.coreKey] + (moved.isEmpty() ? juce::String (": nothing needed moving.") : ": " + moved.joinIntoString (", ")));
    });
}

void PullupSelectaEditor::showOutputMenu (int pad, juce::Component& target)
{
    juce::PopupMenu m;
    int enabled = 0;
    for (int b = 1; b < proc.getBusCount (false); ++b) if (auto* bus = proc.getBus (false, b); bus && bus->isEnabled()) ++enabled;
    if (pad >= 0)
    {
        m.addSectionHeader ("Pad " + juce::String (pad + 1) + " plays on");
        const int cur = proc.sampler.params[(size_t) pad].out;
        for (int o = 0; o < ps::Sampler::kMaxOuts; ++o)
        {
            const bool on = o == 0 || (proc.getBus (false, o) && proc.getBus (false, o)->isEnabled());
            m.addItem (o + 1, (o == 0 ? juce::String ("Main (1)") : "Output " + juce::String (o + 1)) + (on ? juce::String() : juce::String ("  (off in the DAW: plays on Main)")), true, cur == o);
        }
        m.addSeparator();
    }
    m.addSectionHeader ("All pads");
    m.addItem (101, "All on Main");
    m.addItem (102, "By group: kicks 2, snares and claps 3, hats 4, shaker 5, rim 6, toms and perc 7, textures 8");
    m.addItem (103, "Pads 1-8 on outputs 1-8");
    m.addSeparator();
    m.addItem (-1, enabled > 0 ? juce::String (enabled) + " extra output(s) on in the DAW" : juce::String ("Outputs 2-8 are off: turn them on in your DAW's plugin I/O settings"), false);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, pad] (int id)
    {
        if (id <= 0) return;
        if (id > 100) { proc.routeOutputs (id - 101); showMessage (id == 101 ? "All pads on Main." : id == 102 ? "Pads sent to outputs by group." : "Pads 1-8 on outputs 1-8; Bank B on Main."); }
        else { proc.edit ([&] { proc.sampler.params[(size_t) pad].out = id - 1; }); showMessage ("Pad " + juce::String (pad + 1) + " on " + (id == 1 ? juce::String ("Main") : "output " + juce::String (id)) + "."); }
        refreshKitRows();
    });
}

void PullupSelectaEditor::showRetakeMenuFor (int pad, juce::Component& target)
{
    if (! proc.core) return;
    juce::PopupMenu m;
    m.addSectionHeader ("Pick pad " + juce::String (pad + 1) + " again as");
    const int cur = (int) proc.core->getResult().kit[(size_t) pad].role;
    for (int t = 0; t < chopper::numSoundTypes; ++t)
        m.addItem (t + 1, juce::String (chopper::typeName ((chopper::SoundType) t)) + dot1 + chopper::typeDescription ((chopper::SoundType) t), true, t == cur);
    m.showMenuAsync (juce::PopupMenu::Options().withTargetComponent (target), [this, pad] (int id)
    {
        if (id <= 0) return;
        showMessage (proc.retakeAs (pad, (chopper::SoundType) (id - 1)));
        refreshAll();
    });
}


//==============================================================================
void PullupSelectaEditor::setUiScaleShown (float s)
{
    uiScaleShown = s;
    scaleB.setButtonText ("UI " + juce::String (juce::roundToInt (s * 100)) + "%" + juce::String::fromUTF8 (" \xe2\x96\xbe"));
}

static std::unique_ptr<juce::PropertiesFile> openWindowSettings()
{
    // Shared by every installed version, next to the user presets
    juce::PropertiesFile::Options o;
    o.applicationName = "Pullup Selecta";
    o.filenameSuffix = "settings";
    o.folderName = "Omnico Audio/Pullup Selecta";
    o.osxLibrarySubFolder = "Application Support";
    return std::make_unique<juce::PropertiesFile> (o);
}

float PullupSelectaWindow::savedUiScale()
{
    auto f = openWindowSettings();
    return juce::jlimit (0.6f, 2.0f, (float) f->getDoubleValue ("uiScale", 1.0));
}

void PullupSelectaWindow::saveUiScale (float s)
{
    auto f = openWindowSettings();
    f->setValue ("uiScale", s);
    f->saveIfNeeded();
}

PullupSelectaWindow::PullupSelectaWindow (PullupSelectaProcessor& p) : AudioProcessorEditor (p)
{
    scale = savedUiScale();
    content = std::make_unique<PullupSelectaEditor> (p);
    content->setUiScaleShown (scale);
    content->onUiScale = [this] (float s) { setUiScale (s); };
    holder.addAndMakeVisible (*content);
    viewport.setViewedComponent (&holder, false);
    viewport.setScrollBarsShown (true, false);
    viewport.setScrollBarThickness (10);
    viewport.getVerticalScrollBar().setColour (juce::ScrollBar::thumbColourId, Col::mute.withAlpha (0.6f));
    addAndMakeVisible (viewport);
    content->addComponentListener (this);
    setResizable (true, true);
    setResizeLimits (juce::roundToInt (1180 * scale), 360, juce::roundToInt (2400 * scale), juce::jmax (600, maxWindowHeight()));
    setSize (juce::roundToInt (1240 * scale), juce::jmin (juce::roundToInt (content->getHeight() * scale), maxWindowHeight()));
}

PullupSelectaWindow::~PullupSelectaWindow()
{
    content->removeComponentListener (this);
}

int PullupSelectaWindow::maxWindowHeight() const
{
    // Never taller than the screen; the view scrolls instead
    if (auto* d = juce::Desktop::getInstance().getDisplays().getPrimaryDisplay())
        if (d->userArea.getHeight() > 0) return juce::jmax (480, d->userArea.getHeight() - 70);
    return 1400;
}

void PullupSelectaWindow::resized()
{
    viewport.setBounds (getLocalBounds());
    layoutContent();
}

void PullupSelectaWindow::layoutContent()
{
    if (adjusting) return;
    adjusting = true;
    const bool scroll = content->getHeight() * scale > (float) getHeight() + 0.5f;
    const int avail = getWidth() - (scroll ? viewport.getScrollBarThickness() : 0);
    const int cw = juce::jmax (1180, juce::roundToInt ((float) avail / scale));
    if (content->getWidth() != cw) content->setSize (cw, content->getHeight());
    content->setTransform (juce::AffineTransform::scale (scale));
    holder.setSize (juce::roundToInt ((float) cw * scale), juce::roundToInt ((float) content->getHeight() * scale));
    adjusting = false;
}

void PullupSelectaWindow::componentMovedOrResized (juce::Component&, bool, bool wasResized)
{
    // The view changed height (a tab or drawer opened): follow it, up to the screen's height
    if (! wasResized || adjusting) return;
    const int want = juce::jmin (juce::roundToInt ((float) content->getHeight() * scale), maxWindowHeight());
    if (want != getHeight()) setSize (getWidth(), want);
    else layoutContent();
}

void PullupSelectaWindow::setUiScale (float s)
{
    // Measure the window, not the view: a scrolling view is narrower by the scroll bar, so its width would shrink the window each time
    const float unscaledWidth = (float) getWidth() / scale;
    scale = juce::jlimit (0.6f, 2.0f, s);
    saveUiScale (scale);
    content->setUiScaleShown (scale);
    setResizeLimits (juce::roundToInt (1180 * scale), 360, juce::roundToInt (2400 * scale), juce::jmax (600, maxWindowHeight()));
    setSize (juce::roundToInt (unscaledWidth * scale), juce::jmin (juce::roundToInt ((float) content->getHeight() * scale), maxWindowHeight()));
    layoutContent();
    repaint();
}
