#pragma once
//==============================================================================
//  SampleChopper engine — the one class host code needs.
//
//      MyReaderSource src (...);              // implements chopper::AudioSource
//      chopper::AnalysisSettings settings;
//      settings.numSlots = 8;
//      auto result = chopper::Engine::analyse (src, settings, &progress);
//      for (auto& slot : result.kit) { auto& slice = result.slices[slot.sliceIndex()]; ... }
//
//  Pipeline
//   pass 1  stream the file once -> per-frame descriptors + waveform overview
//   pass 2  noise floor, onsets, event extents          (Segmenter)
//   pass 3  measure + classify every event              (SoundClassifier)
//   pass 4  pick N kit slots with ranked alternatives   (buildKit)
//   pass 5  sample-accurate onset refinement for picked slices only
//==============================================================================

#include "ChopperTypes.h"
#include "SoundClassifier.h"
#include "LevelMatcher.h"
#include <functional>

namespace chopper
{

/** Random-access mono reader. Implement over juce::AudioFormatReader, a memory
    buffer, a streamed decoder, etc. */
struct AudioSource
{
    virtual ~AudioSource() = default;
    virtual double  getSampleRate() const = 0;
    virtual int64_t getLengthInSamples() const = 0;
    /** Fill dest with mono (downmixed) samples; zero-fill anything out of range. */
    virtual void    readMono (int64_t start, float* dest, int numSamples) = 0;
};

struct AnalysisResult
{
    double  sampleRate = 44100.0;
    int64_t totalSamples = 0;
    bool    cancelled = false;

    std::vector<Slice>   slices;   // every detected event, time order
    std::vector<KitSlot> kit;      // numSlots entries

    // Waveform overview for drawing without touching the file again
    int overviewSamplesPerPoint = 512;
    std::vector<float> overviewMin, overviewMax;

    std::array<int, numSoundTypes> typeCounts {};

    std::vector<int> slicesOfType (SoundType t) const;
};

class Engine
{
public:
    static AnalysisResult analyse (AudioSource& source, const AnalysisSettings& settings,
                                   ProgressSink* progress = nullptr,
                                   const ClassifierParams& classifierParams = {});

    /** Default role layout for 1..32 slots (8 and 16 are the designed cases). */
    static std::vector<SoundType> defaultTemplate (int numSlots);

    /** (Re)build kit slots; cheap, so call again when the user changes slot
        count, template or diversity without re-analysing. */
    static void buildKit (AnalysisResult& result, const AnalysisSettings& settings,
                          const std::vector<SoundType>* customTemplate = nullptr);

    /** Snap a slice's onset to the actual transient (sample accurate). */
    static void refineOnset (AudioSource& source, Slice& slice, const AnalysisSettings& settings);

    /** Shorten a slice to its audible length, with a per-type maximum. */
    static void trimTail (Slice& slice, double sampleRate);

    /** Mono render with short fades (2 ms in, 15 ms out) and kit gain staging
        (see LevelMatcher) — for non-JUCE hosts/tests. */
    static std::vector<float> renderSliceMono (AudioSource& source, const Slice& slice,
                                               const LevelSettings& level = {},
                                               LevelReport* reportOut = nullptr);
};

} // namespace chopper
