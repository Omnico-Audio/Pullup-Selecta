#pragma once
#include "../engine/Fills.h"
#include "../engine/PlaceholderKit.h"
#include "../engine/Presets.h"
#include "../engine/Sampler.h"
#include "../engine/Sequencer.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include "juce/ChopperSession.h"
#include <thread>
#include <optional>
#include <juce_audio_processors/juce_audio_processors.h>

class PullupSelectaProcessor : public juce::AudioProcessor
{
public:
    PullupSelectaProcessor();
    ~PullupSelectaProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; } // includes the version, e.g. "Pullup Selecta 1.1"
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return true; } // matches NEEDS_MIDI_OUTPUT: hits are sent as MIDI notes (1.11)
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 2.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    // Model. The editor reads and edits it on the message thread inside `edit`; the audio
    // thread only touches it when it can take the lock without waiting.
    juce::CriticalSection modelLock;
    std::array<ps::Pattern, ps::kSlots> patterns;
    ps::Sequencer sequencer;
    ps::Sampler sampler;

    template <typename Fn>
    void edit (Fn&& fn)
    {
        {
            const juce::ScopedLock sl (modelLock);
            fn();
        }
        ++editCount;
        retireReplaced();
    }

    // Undo / redo (1.17): every change to the patterns or pad settings, one step per gesture.
    // Samples themselves aren't part of it (loading a sound is not undone), but their pad settings are.
    /** Message thread: records an undo step if the patterns or pad settings changed since the last one.
        Runs on the timer, between mouse gestures, so a drag is one step. */
    void captureUndo();
    juce::String undo();
    juce::String redo();
    bool canUndo() const { return ! undoStack.empty(); }
    bool canRedo() const { return ! redoStack.empty(); }
    /** Message thread: any sample or layer that was swapped out is kept here until no voice uses it, then freed
        on the message thread, so the audio thread never frees sample memory. */
    void retireReplaced();
    void collectRetired();

    juce::AudioProcessorValueTreeState params;

    // Internal transport, used when the host isn't playing (and in the standalone app).
    std::atomic<bool> internalPlaying { false };
    std::atomic<double> internalBpm { 132.0 };
    std::atomic<bool> hostIsPlaying { false };
    std::atomic<double> effectiveBpm { 132.0 };
    // MIDI out: note-offs still to send (fixed size; audio thread only)
    struct PendingOff { int64_t when; int pad; };
    std::array<PendingOff, 256> pendingOffs {};
    int numPendingOffs = 0;
    int64_t midiClock = 0;  // the tempo Pullup is actually playing at (DAW tempo x Rate)
    static juce::StringArray rateNames();
    static double rateMultiplier (int index);
    bool isStandalone() const { return wrapperType == wrapperType_Standalone || wrapperType == wrapperType_Undefined; } // Undefined = tests and tools
    std::atomic<uint32_t> humanizeSeed { 1 };
    std::atomic<bool> fillArmRequest { false }; // set by the Fill button; the next fill ends on a bar line

    /** Loads an audio file onto a pad. Returns an empty string on success, else a message for the user. */
    juce::String loadSampleFile (int pad, const juce::File& file);
    /** Loads several files (and the audio files inside any folders) onto consecutive pads from `startPad`,
        in natural filename order. Returns a summary for the user. */
    juce::String loadSampleFiles (int startPad, const juce::Array<juce::File>& items);
    /** Expands folders to the audio files inside them and drops anything that isn't audio, sorted by name. */
    juce::Array<juce::File> audioFilesIn (const juce::Array<juce::File>& items, int& ignored);
    void restorePlaceholder (int pad);
    void setVintage (int pad, ps::Vintage v);
    void loadPreset (int presetIndex, bool setTempoAndSwing);

    // User presets: Init, write, duplicate, rename, delete. Factory presets are never written to.
    juce::File userPresetFolder() const;
    juce::File userPresetDirOverride; // for tests
    juce::StringArray userPresetNames() const;
    bool userPresetExists (const juce::String& name) const;
    juce::String saveUserPreset (const juce::String& name);           // saves the current pattern; empty string on success
    bool loadUserPreset (const juce::String& name, bool setTempoAndSwing);
    juce::String renameUserPreset (const juce::String& from, const juce::String& to);
    bool deleteUserPreset (const juce::String& name);
    void loadInit();

    /** What each slot was loaded from, to show an asterisk once it has been changed. Message thread only. */
    std::array<std::optional<ps::Pattern>, ps::kSlots> baselines;
    bool isModified (int slot) const;
    juce::String presetDisplayName (int slot) const; // e.g. "2-step garage*"
    void refreshBaselines();

    static juce::ValueTree patternToTree (const ps::Pattern&);
    static ps::Pattern patternFromTree (const juce::ValueTree&);
    void audition (int pad);

    juce::AudioFormatManager formats;

    //==============================================================================
    // Core recording: a long recording (up to 30+ minutes) analysed for every sound in it. Its sounds are
    // sorted by type and fill the pads; each pad keeps ranked alternatives. Message thread only, except where noted.
    std::shared_ptr<chopper::ChopperSession> core;         // the finished analysis, or null
    std::array<bool, ps::kPads> padFromCore {};             // this pad's sound came from the core recording
    float coreSensitivity = 0.5f, coreVariety = 0.6f;
    bool coreFitToRole = true;   // filter, level and compress each recorded sound toward its pad's role
    float coreSpanDb = 24.f;     // level span from the lowest to the highest band (the level matcher's Low-High span)
    /** Puts the built-in synth kit back on every pad. */
    void useSynthKit();
    /** Fit to role (in place): role filter, spectral-slope level and gentle compression; returns a one-line summary. */
    static juce::String fitToRole (juce::AudioBuffer<float>& b, double sr, chopper::SoundType role, float spanDb, float punch = 0.5f, float sub = 0.f);
    // Club punch (1.15)
    float corePunch = 0.5f;      // transient shaping amount 0..1
    float coreSub = 0.4f;        // sine sub under kicks 0..1
    int coreKey = -1;            // -1 off, 0-11 C..B minor, 12-23 C..B major: kicks, toms and tones are tuned to it
    std::array<int, ps::kPads> coreLayer;   // a second choice layered under the pad's sound (index into its candidates), -1 none
    std::array<float, ps::kPads> coreKeyShift {}; // semitones the pad was moved to sit in the key (for the UI)
    /** Shift-click a choice: layers it under the pad's sound, or removes the layer. */
    juce::String toggleCoreLayer (int pad, int choice);
    static juce::StringArray keyNames();
    static float detectPitch (const juce::AudioBuffer<float>& b, double sr, float lo, float hi, float& confidence);
    static float semitonesToKey (float hz, int key);
    static void resampleBySemitones (juce::AudioBuffer<float>& b, float st);
    static float attackTargetDb (chopper::SoundType role, float spanDb);
    static float loudestWindowDb (const juce::AudioBuffer<float>& b, double sr, double seconds);

    /** What each pad asks the core recording for (Kick pad -> low hit, C.Hat -> high hit, and so on). */
    static std::vector<chopper::SoundType> corePadRoles();
    static juce::String padRoleName (int pad);

    /** Starts analysing on a background thread; `done` is called on the message thread with an error or empty. */
    void analyseCore (const juce::File& file, std::function<void (juce::String)> done);
    void cancelCoreAnalysis();
    bool isCoreAnalysing() const { return coreRunning.load(); }
    std::atomic<float> coreProgress { 0.f };                // 0..1 while analysing (any thread)
    juce::String coreStage() const;

    /** Fills pads from the core recording: which = 0 all 16, 1 Bank A, 2 Bank B. Returns a summary. */
    juce::String buildKitFromCore (int which);
    /** Loads the pad's currently selected core sound onto it. */
    juce::String applyCorePad (int pad);
    /** Renders one choice for a pad from the recording with the whole Fit to role chain (and the layer, if asked). */
    juce::String renderCoreSound (int pad, int choice, bool withLayer, ps::SampleData& out);
    /** Next/previous ranked alternative for a pad. */
    juce::String stepCoreAlternative (int pad, int delta);
    /** Picks a pad's choice by number (0 = best match). */
    juce::String setCoreChoice (int pad, int choice);
    /** Re-picks a pad's candidates as a different type ("give me a texture here"). */
    juce::String retakeAs (int pad, chopper::SoundType type);
    /** Puts one specific sound from the recording onto a pad (drag from the event map). */
    juce::String assignCoreSlice (int pad, int sliceIndex);
    /** Plays one sound from the recording, without touching any pad. */
    void auditionCoreSlice (int sliceIndex);
    juce::String coreSliceLabel (int sliceIndex) const; // e.g. "Kick 03:12.4"
    void clearCore();

    /** Notified (on the message thread) after state is restored, so the editor can refresh. */
    std::function<void()> onStateRestored;
    std::shared_ptr<int> lifetime = std::make_shared<int> (0);

    // 1.16: song mode, MIDI export, round robin / velocity layers
    ps::Song song;                                    // message thread copy; the sequencer gets it under the lock
    void setSong (const ps::Song& s);
    /** Writes the current pattern (or one pass of the song) as a MIDI file, with groove and humanize as played.
        Returns the file, or an invalid File with `message` saying why. */
    juce::File exportMidi (bool wholeSong, juce::String& message, juce::File dest = {});
    std::array<int, ps::kPads> coreVariations {};     // extra choices from the recording used as layers (0-3)
    juce::String setCoreVariations (int pad, int extra);
    juce::String addLayerFiles (int pad, const juce::Array<juce::File>& files);
    void clearLayers (int pad);
    int layerCount (int pad) const;

    // Per-pad automation (1.15): tune, decay, level, pan and mute for every pad, as DAW parameters
    static constexpr int kPadAuto = 5;
    static juce::String padParamID (int pad, int k);          // e.g. "p1_tune"
    float padValue (int pad, int k) const;
    /** Message thread: push pad settings changed inside the plugin to the DAW (runs on a timer, and after loading). */
    void syncPadParamsToHost();
    /** Output routing: 0 all to main, 1 by group, 2 Bank A pads on outputs 1-8. */
    void routeOutputs (int mode);
    static int feelForRole (chopper::SoundType);
    std::array<std::atomic<int>, ps::kPads> padFeel {};

private:
    static BusesProperties makeBuses();
    void applyPadAutomation();
    std::array<std::array<std::atomic<float>*, kPadAuto>, ps::kPads> padRaw {};
    std::array<std::array<juce::RangedAudioParameter*, kPadAuto>, ps::kPads> padParam {};
    std::array<std::array<std::atomic<float>, kPadAuto>, ps::kPads> padLast {};
    struct SyncTimer : juce::Timer { PullupSelectaProcessor& p; explicit SyncTimer (PullupSelectaProcessor& o) : p (o) {} void timerCallback() override { p.syncPadParamsToHost(); p.retireReplaced(); p.collectRetired(); p.captureUndo(); } } syncTimer { *this };
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void initPads();

    // Background analysis
    std::thread coreThread;
    std::atomic<bool> coreRunning { false }, coreCancel { false };
    juce::CriticalSection coreStageLock;
    juce::String coreStageText;
    void joinCoreThread();

    // One-sound preview player for the event map (independent of the pads)
    std::shared_ptr<const ps::SampleData> preview, previewPlaying, previewOld;
    std::vector<std::shared_ptr<const ps::SampleData>> retiredPreviews; // message thread: freed once the audio thread lets go
    double previewPos = 0, previewOldPos = 0, previewOldGain = 0;
    bool previewNew = false;
    void renderPreview (float* L, float* R, int n);

    std::vector<ps::BlockEvent> blockEvents;
    std::vector<ps::TriggerEvent> pendingAuditions;
    juce::CriticalSection auditionLock;
    double internalPpq = 0, currentSampleRate = 44100;
    bool midiArm = false, lastFillParam = false;

    juce::ValueTree patternsToTree() const;
    void patternsFromTree (const juce::ValueTree&);
    struct PadsSnapshot
    {
        std::array<ps::PadParams, ps::kPads> params;
        std::array<std::shared_ptr<const ps::SampleSet>, ps::kPads> samples;
        std::array<std::vector<std::shared_ptr<const ps::SampleSet>>, ps::kPads> layers;
        std::array<int, ps::kPads> coreVars {};
    };
    juce::ValueTree padsToTree (const PadsSnapshot&) const;      // no lock needed: works on a copy
    PadsSnapshot padsFromTree (const juce::ValueTree&) const;    // decodes outside the lock; the caller swaps it in
    std::vector<std::shared_ptr<const ps::SampleSet>> retired;
    struct UndoState { juce::ValueTree patterns, pads; std::array<ps::PadParams, ps::kPads> params; };
    std::vector<UndoState> undoStack, redoStack;
    UndoState undoBase;
    uint32_t editCount = 0, undoSeenCount = 0;
    UndoState currentUndoState() const;
    void applyUndoState (const UndoState&);
    std::array<std::shared_ptr<const ps::SampleSet>, ps::kPads> heldSamples;
    std::array<std::vector<std::shared_ptr<const ps::SampleSet>>, ps::kPads> heldLayers;
    // Standalone clock: whole samples since the last tempo change, so the position never drifts
    double internalPpqBase = 0, internalBpmAt = 0;
    int64_t internalSamples = 0;
    bool wasTransportRunning = false;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PullupSelectaProcessor)
};
