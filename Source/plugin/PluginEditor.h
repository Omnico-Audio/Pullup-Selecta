#pragma once
#include "PluginProcessor.h"
#include <juce_gui_extra/juce_gui_extra.h>

namespace Col
{
// Matrix Pastel: warm near-black, monospaced type, pastel row colours, one brass accent.
const juce::Colour bg { 0xff070807 }, panel { 0xff0d0e0b }, off { 0xff1a1b17 }, edge { 0xff23241f },
                   gold { 0xffc9a43a }, gold2 { 0xffe0c36a }, ink { 0xffe8e6da }, ink2 { 0xffbdbbaf }, mute { 0xff807f74 },
                   beatDot { 0xff34362e }, track { 0xff171814 }, yellow { 0xffe8e6da }, red { 0xffe8e6da };
inline juce::Colour row (int pad)
{
    static const juce::Colour c[] {
        juce::Colour (0xfff4ff7a), juce::Colour (0xffebb487), juce::Colour (0xffd9c27a), juce::Colour (0xffb7c784),
        juce::Colour (0xff93d8ca), juce::Colour (0xff93b6dd), juce::Colour (0xffc3b1e1), juce::Colour (0xffdda7b8), // shaker lavender, apart from the clap's green
        // Bank B: the same family, shifted a little
        juce::Colour (0xffe8a598), juce::Colour (0xffe3c09a), juce::Colour (0xffcfc48e), juce::Colour (0xffa9c99a),
        juce::Colour (0xffa5d6e4), juce::Colour (0xffa9aee0), juce::Colour (0xffc4b5dc), juce::Colour (0xffe3b3a3) };
    return c[juce::jlimit (0, 15, pad)];
}
inline juce::Colour soundType (int t) // core recording: Kick, Snare, Hat, Rim, Tom/Bell, Shaker, Tone, Texture
{
    static const juce::Colour c[] { juce::Colour (0xfff4ff7a), juce::Colour (0xffebb487), juce::Colour (0xff93d8ca), juce::Colour (0xffd9c27a),
                                    juce::Colour (0xffc4b5dc), juce::Colour (0xffaecda4), juce::Colour (0xffdda7b8), juce::Colour (0xff93b6dd) };
    return c[juce::jlimit (0, 7, t)];
}
inline juce::Colour family (int f)
{
    static const juce::Colour c[] { juce::Colour (0xffd9a441), juce::Colour (0xffc9c2b4), juce::Colour (0xffe0795a), juce::Colour (0xff8fb07a) };
    return c[juce::jlimit (0, 3, f)];
}
inline juce::String mono() { return juce::Font::getDefaultMonospacedFontName(); }
}

/** A pointy-topped hexagon, the shape used for hits, nodes and pattern buttons. */
juce::Path hexPath (float cx, float cy, float r);

class SelectaLookAndFeel : public juce::LookAndFeel_V4
{
public:
    SelectaLookAndFeel();
    void drawRotarySlider (juce::Graphics&, int x, int y, int w, int h, float pos, float start, float end, juce::Slider&) override;
    void drawButtonBackground (juce::Graphics&, juce::Button&, const juce::Colour&, bool over, bool down) override;
    void drawButtonText (juce::Graphics&, juce::TextButton&, bool over, bool down) override;
    juce::Font getTextButtonFont (juce::TextButton&, int h) override;
    void drawToggleButton (juce::Graphics&, juce::ToggleButton&, bool over, bool down) override;
    void drawComboBox (juce::Graphics&, int w, int h, bool down, int bx, int by, int bw, int bh, juce::ComboBox&) override;
    juce::Font getComboBoxFont (juce::ComboBox&) override;
    juce::Font getLabelFont (juce::Label&) override;
    void positionComboBoxText (juce::ComboBox&, juce::Label&) override;
    void drawLinearSlider (juce::Graphics&, int x, int y, int w, int h, float pos, float minPos, float maxPos, juce::Slider::SliderStyle, juce::Slider&) override;
    juce::Label* createSliderTextBox (juce::Slider&) override;
};

class PullupSelectaEditor;

/** The 16-row arrangement grid. */
class GridView : public juce::Component, public juce::DragAndDropTarget
{
public:
    bool isInterestedInDragSource (const SourceDetails&) override;
    void itemDragMove (const SourceDetails&) override;
    void itemDragExit (const SourceDetails&) override;
    void itemDropped (const SourceDetails&) override;
    void paintOverChildren (juce::Graphics&) override;
    int dropRow = -1;
    explicit GridView (PullupSelectaEditor&);
    void paint (juce::Graphics&) override;
    void resized() override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void refreshControls();
    int rowAt (int y) const;

    static constexpr int nameW = 150, resW = 66, msW = 100, rowH = 44, headH = 26; // label column ~ 300 px, as in Nodal Selecta
    int heightFor (bool bankB) const { return headH * (bankB ? 2 : 1) + rowH * (bankB ? 16 : 8) + 6; }

private:
    int rowTop (int r) const { return headH * (r / 8 + 1) + rowH * r; }
    juce::Rectangle<int> stepsArea (int r) const;
    float stepX (int r, int k, int per) const;
    float tickX (int r, double tickInPage) const;
    double ringTicks (int r, const ps::Step&) const;
    void paintStatic (juce::Graphics&);
    juce::int64 signature() const;
    juce::Image cache;
    juce::int64 cacheSig = 0;
    PullupSelectaEditor& ed;
    // Click-and-drag on a hit: up raises its velocity, down lowers it. A click without a drag toggles.
    int dragRow = -1, dragIdx = -1, dragStartVel = 100;
    bool dragCreated = false, dragMoved = false;
    std::array<juce::ComboBox, ps::kPads> res;
    std::array<juce::TextButton, ps::kPads> muteB, soloB, prevB, nextB, lockB;
};

class WaveView : public juce::Component
{
public:
    explicit WaveView (PullupSelectaEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
private:
    PullupSelectaEditor& ed;
};

/** The whole core recording, with every sound it found marked in its type's colour.
    Wheel zooms, drag empty space to scroll, click a sound to hear it, drag a sound onto a pad row,
    double-click to put it on the selected pad. Chips along the top show the count per type and filter. */
class CoreMapView : public juce::Component, public juce::TooltipClient
{
public:
    explicit CoreMapView (PullupSelectaEditor& e) : ed (e) {}
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override;
    void mouseMove (const juce::MouseEvent&) override;
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
    juce::String getTooltip() override;
    void resetView() { viewStart = 0; viewLen = 1; filter = -1; selected = hovered = -1; }
    int selected = -1;
    static constexpr int chipH = 20;

private:
    PullupSelectaEditor& ed;
    double viewStart = 0, viewLen = 1; // visible part of the recording, as fractions
    int filter = -1, hovered = -1;
    double dragStartView = 0;
    int pressed = -1;
    bool scrolling = false, dragging = false;
    std::vector<juce::Rectangle<float>> chipRects;
    juce::Rectangle<float> mapArea() const { return getLocalBounds().toFloat().withTrimmedTop ((float) chipH + 2); }
    int sliceAt (juce::Point<float>) const;
    double xToFrac (float x) const;
    float fracToX (double f) const;
};

/** A button that can also be dragged out of the plugin: dragging hands the DAW a file (MIDI drag-out). */
class DragOutButton : public juce::TextButton
{
public:
    using juce::TextButton::TextButton;
    std::function<juce::File()> makeFile; // called when a drag starts
    void mouseDrag (const juce::MouseEvent& e) override
    {
        if (! dragging && e.getDistanceFromDragStart() > 6 && makeFile)
        {
            dragging = true;
            const auto f = makeFile();
            if (f.existsAsFile()) juce::DragAndDropContainer::performExternalDragDropOfFiles ({ f.getFullPathName() }, false, this);
        }
    }
    void mouseUp (const juce::MouseEvent& e) override
    {
        const bool wasDragging = dragging;
        dragging = false;
        if (wasDragging) setState (juce::Button::buttonNormal);
        else juce::TextButton::mouseUp (e);
    }
private:
    bool dragging = false;
};

/** A thin horizontal value control, as in Nodal Selecta's kit: label and value above a rounded track.
    Drag left/right (or up/down), Shift for fine, double-click to reset, scroll to nudge. */
class ParamBar : public juce::Component, public juce::SettableTooltipClient
{
public:
    ParamBar (juce::String label, juce::NormalisableRange<double> range, double resetValue, std::function<juce::String (double)> fmt, bool bipolar = false);
    std::function<double()> get;
    std::function<void (double)> set;
    std::function<void()> commit; // called when a gesture ends (for changes that are slow to apply)
    void paint (juce::Graphics&) override;
    void mouseDown (const juce::MouseEvent&) override;
    void mouseDrag (const juce::MouseEvent&) override;
    void mouseUp (const juce::MouseEvent&) override { dragging = false; if (commit) commit(); repaint(); }
    void mouseDoubleClick (const juce::MouseEvent&) override;
    void mouseWheelMove (const juce::MouseEvent&, const juce::MouseWheelDetails&) override;
private:
    juce::String label;
    juce::NormalisableRange<double> range;
    double reset;
    std::function<juce::String (double)> fmt;
    bool bipolar, dragging = false;
    double startNorm = 0;
};

/** One line of live readouts under the preset row (BAR, STEP, HITS...), then the latest message. */
class StatusView : public juce::Component
{
public:
    std::vector<std::pair<juce::String, juce::String>> items;
    juce::String note;
    void paint (juce::Graphics&) override;
};

class PullupSelectaEditor : public juce::AudioProcessorEditor,
                            public juce::DragAndDropContainer,
                            public juce::FileDragAndDropTarget,
                            private juce::Timer
{
public:
    explicit PullupSelectaEditor (PullupSelectaProcessor&);
    ~PullupSelectaEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

    bool isInterestedInFileDrag (const juce::StringArray&) override { return true; }
    void fileDragEnter (const juce::StringArray&, int, int) override { fileDragOver = true; repaint(); }
    void fileDragExit (const juce::StringArray&) override { fileDragOver = false; repaint(); }
    bool fileDragOver = false;
    void filesDropped (const juce::StringArray& files, int x, int y) override;

    friend class GridView;
    friend class CoreMapView;
    PullupSelectaProcessor& proc;
    int selPad = 0, selStep = -1, page = 0, nameCheck = 0;
    bool focusGrabbed = false;
    bool bankBOpen = true;

    ps::Pattern& pattern() { return proc.patterns[(size_t) proc.sequencer.currentSlot()]; }
    void selectPad (int pad, bool hear);
    void selectStep (int pad, int idx);
    void toggleStep (int pad, int idx);
    void refreshAll();
    void refreshPanel();
    void showMessage (const juce::String&);
    void loadFiles (int startPad, const juce::Array<juce::File>& items);
    void showTab (int t) { setTab (t); }
    void tick() { timerCallback(); } // for the snapshot tool
    void showKit() { setBottomTab (1); }
    void showSong() { setBottomTab (2); }
    void setSoundOpenForTools() { setSoundOpen (true); }
    bool keyPressed (const juce::KeyPress&) override;
    // 1.17: undo / redo and UI size (the window that holds this view does the scaling and scrolling)
    std::function<void (float)> onUiScale;
    float uiScaleShown = 1.f;
    void doUndo();
    void doRedo();
    void setUiScaleShown (float s);
    juce::String currentPresetName() const { return presetBox.getText(); }
    bool soundOpen = false;
    void setSoundOpen (bool open);
    int desiredHeight() const;
    static constexpr int drawerH = 250;
    // Core recording
    void chooseCoreRecording();
    void startCoreAnalysis (const juce::File& f, bool fillAfter);
    void refreshCoreStrip();
    void showRetakeMenu();
    void stepCoreFor (int pad, int delta);
    StatusView statusView;
    std::array<juce::TextButton, 8> coreChips;

private:
    void timerCallback() override;
    void buildTopBar();
    void buildPanel();
    void layoutPanel (juce::Rectangle<int>);
    void setTab (int t);
    void stepPreset (int d);
    void loadPresetFromCombo();
    void updatePresetCombo();
    void rebuildPresetMenu();
    void writePreset();
    void duplicatePreset();
    void renamePreset();
    void deletePreset();
    void saveAs (const juce::String& name);
    void showPresetContextMenu();
    void mutate();
    void autoBankB();
    void setBankBOpen (bool open);
    juce::String defaultSaveName() const;
    void askName (const juce::String& title, const juce::String& message, const juce::String& initial, const juce::String& okText,
                  std::function<void (const juce::String&)> onOk);
    void confirm (const juce::String& title, const juce::String& message, const juce::String& okText, std::function<void()> onOk);
    void mouseDown (const juce::MouseEvent&) override;
    juce::StringArray userNames;
    juce::String lastShownName;
    juce::TextButton writeB { "Write" }, mutateB { "Mutate" };
    juce::Slider sliceFade;
    juce::Label sliceFadeL;

    SelectaLookAndFeel lnf;

    // top bar
    juce::TextButton playB { "Play" }, fillB { "Fill" }, prevPreset { juce::String::fromUTF8 ("\xe2\x96\xb2") }, nextPreset { juce::String::fromUTF8 ("\xe2\x96\xbc") }, reseedB { "Reseed" };
    juce::Slider bpm, grooveAmt, humanize, skip, master;
    juce::Label bpmL, grooveAmtL, humanizeL, skipL, masterL, hostL, patternL, barL;
    std::array<juce::TextButton, ps::kSlots> slots;
    std::array<juce::TextButton, ps::kMaxBars> pages;
    juce::ComboBox lengthBox, grooveBox, presetBox, fillBox, autoFillBox;
    juce::ToggleButton feelT { "Tempo & swing" }, compT { "Bus comp" }, followT { "Follow bar" }, midiT { "MIDI out" };
    std::unique_ptr<juce::AudioProcessorValueTreeState::SliderAttachment> grooveAmtA, humanizeA, skipA, masterA;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ComboBoxAttachment> grooveA, fillA, autoFillA;
    int lastFillShown = -1;
    bool wasFillPlaying = false;
    std::unique_ptr<juce::AudioProcessorValueTreeState::ButtonAttachment> compA, midiA;

    GridView grid { *this };
    WaveView wave { *this };

    // bottom panel
    struct Knob
    {
        juce::Slider s;
        juce::Label l;
    };
    std::array<juce::TextButton, 4> tabs;
    CoreMapView coreMap { *this };
    juce::TextButton coreLoadB { "Load recording..." }, coreReB { "Analyse again" }, corePrevB { juce::String::fromUTF8 ("\xe2\x97\x80") },
                     coreNextB { juce::String::fromUTF8 ("\xe2\x96\xb6") }, coreRetakeB { "Retake as..." }, coreFillAllB { "Fill all 16" },
                     coreFillAB { "Fill Bank A" }, coreFillBB { "Fill Bank B" };
    juce::Label coreInfo, corePadInfo, coreSensL, coreVarL;
    juce::Slider coreSens, coreVar;
    juce::TooltipWindow tooltipWindow { this, 700 };
    juce::TextButton bankBB, soundB;
    // Rate (in a DAW) and the Macros / Kit tabs, as in Nodal Selecta
    std::array<juce::TextButton, 10> rateB;
    juce::TextButton macrosTabB { "Macros" }, kitTabB { "Kit" }, songTabB { "Song" };
    juce::TextButton undoB { "Undo" }, redoB { "Redo" }, scaleB;
    void showScaleMenu();
    void showSlotMenu (int slot);
    std::unique_ptr<ps::Pattern> patternClipboard;
    // Song tab (1.16): song mode, the chain of patterns, MIDI drag-out
    juce::ToggleButton songT { "Song mode" };
    std::array<juce::TextButton, ps::Song::kMax> songChips;
    juce::TextButton songAddB { "+ Add" }, songClearB { "Clear" };
    DragOutButton dragPatB { "Drag MIDI: pattern" }, dragSongB { "Drag MIDI: song" };
    juce::Rectangle<int> songArea;
    static constexpr int songH = 26 + 12 + 2 * 32 + 8 + 26 + 20;
    void layoutSong (juce::Rectangle<int> r);
    void refreshSong();
    void showSongEntryMenu (int i);
    void saveMidiAs (bool song);
    juce::String songSummary() const;
    int lastSongEntry = -2;
    // Round robin / velocity layers (Mix tab)
    juce::ComboBox varBox;
    juce::TextButton layersB { "Layers" };
    void showLayersMenu();
    int bottomTab = 0;
    static constexpr int kitH = 26 + 6 + 26 + 6 + 30 + 22 + 74 + 26 + 8 * 30 + 20;
    juce::Rectangle<int> bottomTabArea, dropArea;
    void setBottomTab (int t);
    // Kit tab rows, one per pad of the chosen bank: choices from the recording, type, Tune, Decay, Level, Pan
    struct KitRow
    {
        std::array<juce::TextButton, 8> chips;
        juce::TextButton typeB, outB;
        std::array<std::unique_ptr<ParamBar>, 4> bars;
    };
    std::array<KitRow, 8> kitRows;
    int kitBank = 0;
    juce::TextButton synthKitB { "Synth kit" }, recKitB { "From recording" }, kitBankAB { "Bank A" }, kitBankBB { "Bank B" };
    juce::ToggleButton fitT { "Fit to role" };
    std::unique_ptr<ParamBar> spanBar, sensBar, varBar, punchBar, subBar;
    juce::TextButton keyB, outsB { "Outputs" };
    void showOutputMenu (int pad, juce::Component& target); // pad -1 = routing for all pads
    void showKeyMenu();
    void refitRecordedPads();
    juce::Rectangle<int> kitRowsArea;
    void refreshKitRows();
    void showRetakeMenuFor (int pad, juce::Component& target);
    static constexpr int kitRowH = 30;
    void layoutKit (juce::Rectangle<int>);
    juce::Label presetInfo, legendL;
    std::array<juce::Rectangle<int>, 4> macroCards;
    std::array<juce::String, 4> macroShown;
    juce::Rectangle<int> topCard, gridCard;
    int tab = 0;
    juce::Label panelTitle, message, lockInfo;
    std::vector<std::unique_ptr<Knob>> padKnobs, stepKnobs, mixKnobs;
    juce::ComboBox filterBox, vintageBox, modeBox, slicesBox, condBox, sliceSelBox, chokeBox, familyBox;
    juce::ToggleButton reverseT { "Reverse" }, sliceT { "Slice mode" }, accentT { "Accent" }, grooveT { "Follow groove" };
    juce::TextButton loadB { "Load sample..." }, resetB { "Use placeholder" }, clearLocksB { "Clear locks" }, deleteB { "Delete step" };
    std::unique_ptr<juce::FileChooser> chooser;
    int messageTicks = 0;
    bool refreshing = false;

    Knob* addKnob (std::vector<std::unique_ptr<Knob>>& group, const juce::String& name, double lo, double hi, double step, double mid = 0);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PullupSelectaEditor)
};

/** The plugin window: holds the main view in a scrolling viewport and scales it (UI size 75-150%),
    so the whole interface fits any screen, a 13" laptop included. */
class PullupSelectaWindow : public juce::AudioProcessorEditor, private juce::ComponentListener
{
public:
    explicit PullupSelectaWindow (PullupSelectaProcessor&);
    ~PullupSelectaWindow() override;
    void paint (juce::Graphics& g) override { g.fillAll (Col::bg); }
    void resized() override;
    PullupSelectaEditor& main() { return *content; }
    void setUiScale (float s);
    float uiScale() const { return scale; }
    static float savedUiScale();
    static void saveUiScale (float);

private:
    void componentMovedOrResized (juce::Component&, bool wasMoved, bool wasResized) override;
    void layoutContent();
    int maxWindowHeight() const;
    juce::Component holder;
    juce::Viewport viewport;
    std::unique_ptr<PullupSelectaEditor> content;
    float scale = 1.f;
    bool adjusting = false;
    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PullupSelectaWindow)
};
