#pragma once
//==============================================================================
//  JUCE integration layer for the chopper core.
//
//  This is the piece to reuse in your sequencer projects:
//
//      chopper::ChopperSession session;
//      chopper::AnalysisSettings s;  s.numSlots = 8;
//      juce::String err;
//      if (session.analyse (file, s, &myProgress, err))
//          for (int slot = 0; slot < (int) session.getResult().kit.size(); ++slot)
//          {
//              auto audio = session.renderSlot (slot);       // juce::AudioBuffer + rate + type
//              mySequencer.loadSlot (slot, audio.buffer, audio.sampleRate, audio.label);
//          }
//
//  Analysis never holds the whole file in memory (it streams), so 30+ minute
//  recordings are fine. A session is not thread-safe: analyse on a worker
//  thread, then hand the finished session to the message thread.
//==============================================================================

#include <juce_audio_formats/juce_audio_formats.h>
#include <juce_data_structures/juce_data_structures.h>
#include "core/ChopperEngine.h"

namespace chopper
{

/** chopper::AudioSource over a juce::AudioFormatReader (downmixes to mono). */
class ReaderSource : public AudioSource
{
public:
    explicit ReaderSource (juce::AudioFormatReader& r) : reader (r) {}
    double  getSampleRate() const override       { return reader.sampleRate; }
    int64_t getLengthInSamples() const override  { return reader.lengthInSamples; }
    void    readMono (int64_t start, float* dest, int numSamples) override;

private:
    juce::AudioFormatReader& reader;
    juce::AudioBuffer<float> scratch;
};

/** One rendered slice, ready to drop into a sampler slot. */
struct SliceAudio
{
    juce::AudioBuffer<float> buffer;   // 1 or 2 channels at the source rate
    double     sampleRate = 44100.0;
    int        sliceIndex = -1;
    SoundType  type = SoundType::Texture;
    juce::String label;                // e.g. "Kick"
    LevelReport level;                 // band shares, measured/target level, gain applied
    bool isValid() const noexcept { return sliceIndex >= 0 && buffer.getNumSamples() > 0; }
};

class ChopperSession
{
public:
    ChopperSession();

    /** Streams the file through the engine. Safe to call on a background thread. */
    bool analyse (const juce::File& file, const AnalysisSettings& settings,
                  ProgressSink* progress, juce::String& error);

    bool hasResult() const noexcept                { return sourceFile.existsAsFile() && ! result.slices.empty(); }
    const juce::File& getSourceFile() const        { return sourceFile; }
    const AnalysisResult& getResult() const        { return result; }
    const AnalysisSettings& getSettings() const    { return settings; }

    /** Cheap: re-pick the kit after changing slot count / diversity. */
    void rebuildKit (const AnalysisSettings& newSettings);

    /** Fixed role per slot (e.g. a sequencer's pad layout). Empty = the engine's default template. */
    void setRoleTemplate (std::vector<SoundType> roles)  { roleTemplate = std::move (roles); }
    const std::vector<SoundType>& getRoleTemplate() const { return roleTemplate; }

    /** Ranked candidates for one slot as if it asked for `role`, without changing any other slot. */
    KitSlot pickForRole (int slot, SoundType role) const;
    void setSlot (int slot, const KitSlot& k);

    /** Cycle a slot to its next/previous ranked alternative. */
    void stepAlternative (int slot, int delta);
    void selectAlternative (int slot, int candidateIndex);

    /** Render the slot's current slice (opens its own reader, so callable from
        any one thread at a time). */
    SliceAudio renderSlot (int slot, const LevelSettings& level = {});
    SliceAudio renderSlice (int sliceIndex, const LevelSettings& level = {});

    /** Writes NN_Type.wav for every slot plus kit.json. */
    bool exportKit (const juce::File& folder, const LevelSettings& level, juce::String& error);

    /** Writes one slice to the temp folder for drag-and-drop into a DAW. */
    juce::File writeSliceToTempFile (int sliceIndex, const LevelSettings& level = {});

    /** Plain-language reason for a slice's type. */
    juce::String describeSlice (int sliceIndex) const;

    // Persist / restore (stores analysis so a 30-minute file isn't re-scanned)
    juce::ValueTree toValueTree() const;
    bool fromValueTree (const juce::ValueTree& tree);

    static juce::String safeTypeName (SoundType t);   // "Tom-Bell" (file-system safe)

private:
    bool writeWav (const juce::File& f, const SliceAudio& a, juce::String& error);
    std::unique_ptr<juce::AudioFormatReader> openReader() ;

    juce::AudioFormatManager formats;
    juce::File sourceFile;
    AnalysisResult result;
    AnalysisSettings settings;
    SoundClassifier classifier;
    int sourceChannels = 1;
    std::vector<SoundType> roleTemplate;
};

} // namespace chopper
