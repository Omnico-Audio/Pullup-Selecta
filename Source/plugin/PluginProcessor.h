#pragma once
#include "../engine/Fills.h"
#include "../engine/PlaceholderKit.h"
#include "../engine/Presets.h"
#include "../engine/Sampler.h"
#include "../engine/Sequencer.h"
#include <juce_audio_formats/juce_audio_formats.h>
#include <optional>
#include <juce_audio_processors/juce_audio_processors.h>

class PullupSelectaProcessor : public juce::AudioProcessor
{
public:
    PullupSelectaProcessor();
    ~PullupSelectaProcessor() override = default;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return JucePlugin_Name; } // includes the version, e.g. "Pullup Selecta 1.1"
    bool acceptsMidi() const override { return true; }
    bool producesMidi() const override { return false; }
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
        const juce::ScopedLock sl (modelLock);
        fn();
    }

    juce::AudioProcessorValueTreeState params;

    // Internal transport, used when the host isn't playing (and in the standalone app).
    std::atomic<bool> internalPlaying { false };
    std::atomic<double> internalBpm { 132.0 };
    std::atomic<bool> hostIsPlaying { false };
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

    /** Notified (on the message thread) after state is restored, so the editor can refresh. */
    std::function<void()> onStateRestored;
    std::shared_ptr<int> lifetime = std::make_shared<int> (0);

private:
    static juce::AudioProcessorValueTreeState::ParameterLayout createLayout();
    void initPads();

    std::vector<ps::BlockEvent> blockEvents;
    std::vector<ps::TriggerEvent> pendingAuditions;
    juce::CriticalSection auditionLock;
    double internalPpq = 0, currentSampleRate = 44100;
    bool midiArm = false, lastFillParam = false;

    juce::ValueTree patternsToTree() const;
    void patternsFromTree (const juce::ValueTree&);
    juce::ValueTree padsToTree() const;
    void padsFromTree (const juce::ValueTree&);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PullupSelectaProcessor)
};
