#pragma once
//==============================================================================
//  SampleChopper core — shared types.
//  This folder (Source/core) has NO JUCE dependency so it can be dropped into
//  any of your sequencer projects, unit tested, or run offline on a server.
//==============================================================================

#include <array>
#include <cstdint>
#include <string>
#include <vector>

namespace chopper
{

//==============================================================================
/** The "type" of a sound, as judged from frequency, length and amplitude.
    Names are drum-role oriented because the slices are destined for 8-16 slot
    rhythm sequencers, but each has a plain-language meaning for field audio. */
enum class SoundType : int
{
    LowHit = 0,   // "Kick"    – short/medium, sharp attack, energy below ~250 Hz (thud, door, footstep on wood)
    MidHit,       // "Snare"   – sharp attack, broadband body + noise (plate set down, splash slap, twig snap)
    HighHit,      // "Hat"     – short, bright, noisy (cutlery tick, leaf crunch, droplet hiss)
    Click,        // "Rim"     – very short transient (<60 ms) (tap, knock, click)
    TonalHit,     // "Tom/Bell"– sharp attack with a clear pitch (glass clink, pot ring, bird chirp)
    Shaker,       // "Shaker"  – noisy, medium length, softer attack (rustle, pour, scrub)
    Tone,         // "Tone"    – sustained with a clear pitch (hum, whistle, ringing bowl)
    Texture,      // "Texture" – long, noisy, slow (running water, wind, ambience swell)
    NumTypes
};

constexpr int numSoundTypes = static_cast<int> (SoundType::NumTypes);

inline const char* typeName (SoundType t)
{
    static const char* names[] = { "Kick", "Snare", "Hat", "Rim", "Tom/Bell", "Shaker", "Tone", "Texture" };
    const int i = static_cast<int> (t);
    return (i >= 0 && i < numSoundTypes) ? names[i] : "Unknown";
}

inline const char* typeDescription (SoundType t)
{
    static const char* d[] = {
        "Low hit: sharp attack, energy below ~250 Hz",
        "Mid hit: sharp attack, broadband body",
        "High hit: short, bright and noisy",
        "Click: very short transient",
        "Tonal hit: sharp attack with clear pitch",
        "Shaker: noisy, medium length, soft attack",
        "Tone: sustained, pitched",
        "Texture: long, noisy, slowly evolving" };
    const int i = static_cast<int> (t);
    return (i >= 0 && i < numSoundTypes) ? d[i] : "";
}

//==============================================================================
/** Everything we measure about one detected sound event.
    Grouped into the three basic metrics: length, amplitude, frequency. */
struct SliceFeatures
{
    // --- Length --------------------------------------------------------------
    double durationSec   = 0.0;  // onset -> end of event
    double attackSec     = 0.0;  // onset -> peak
    double decaySec      = 0.0;  // peak -> 20 dB below peak (or end)

    // --- Amplitude -----------------------------------------------------------
    float peakDb         = -120.f; // frame-RMS peak in dBFS
    float meanDb         = -120.f; // energy-mean over the event
    float snrDb          = 0.f;    // peak above local noise floor
    float crestDb        = 0.f;    // peak frame vs mean frame (punchiness)
    float preEnergyDb    = 0.f;    // energy just before onset relative to peak (isolation; lower = cleaner)

    // --- Frequency -----------------------------------------------------------
    float centroidHz     = 0.f;    // energy-weighted spectral centroid
    float rolloffHz      = 0.f;    // 85% spectral rolloff
    std::array<float, 4> bandRatio { 0, 0, 0, 0 }; // energy share: <250, 250-2k, 2k-6k, >6k Hz
    float flatness       = 0.f;    // 0 = pure tone, 1 = white noise
    float pitchHz        = 0.f;    // dominant partial frequency (0 if none)
    float pitchStrength  = 0.f;    // 0..1 how much one partial dominates
    float zcr            = 0.f;    // zero-crossing rate (per sample)
    float fluxPeak       = 0.f;    // onset sharpness (normalised spectral flux)

    // --- Context -------------------------------------------------------------
    bool  softOnset      = false;  // found by level gate (no sharp transient)
    bool  truncated      = false;  // cut by the next event while still sounding
};

//==============================================================================
/** One candidate slice found in the source recording. */
struct Slice
{
    int64_t startSample = 0;   // includes a small pre-roll before the onset
    int64_t endSample   = 0;   // exclusive
    int64_t onsetSample = 0;   // detected onset (sample accurate after refinement)

    SliceFeatures features;

    SoundType type       = SoundType::Texture;
    float     confidence = 0.f;                         // 0..1 margin-based
    std::array<float, numSoundTypes> typeScores {};     // fuzzy membership per type
    float     quality    = 0.f;                         // 0..1, used for ranking (clean, loud, typical)
    bool      refined    = false;                       // onset snapped to sample accuracy

    int64_t lengthSamples() const noexcept { return endSample - startSample; }
};

//==============================================================================
/** A slot in the output kit, with ranked alternatives the user can cycle. */
struct KitSlot
{
    SoundType        role = SoundType::LowHit;   // what the template asked for
    std::vector<int> candidates;                 // indices into AnalysisResult::slices, best first
    int              selected = 0;               // index into candidates

    int sliceIndex() const { return candidates.empty() ? -1 : candidates[(size_t) selected]; }
};

//==============================================================================
struct AnalysisSettings
{
    // Detection
    float sensitivity      = 0.5f;   // 0..1  higher = more (quieter/softer) events detected
    float minSnrDb         = 9.f;    // event must rise this far above the local noise floor
    double minLengthSec    = 0.025;
    double maxLengthSec    = 4.0;
    double minGapSec       = 0.045;  // minimum distance between onsets
    double preRollSec      = 0.004;  // audio kept before the onset so transients aren't clipped
    bool   refineAllOnsets = true;   // sample-accurate onsets for every event (needs random access);
                                     // false = only for kit candidates (faster on compressed files)

    // Kit
    int  numSlots          = 16;     // 8..16 (any 1..32 works)
    int  alternativesPerSlot = 8;
    float diversity        = 0.6f;   // 0..1 how strongly to avoid near-duplicate picks
};

/** Simple progress/cancel hooks so hosts can show a bar and abort. */
struct ProgressSink
{
    virtual ~ProgressSink() = default;
    virtual void setProgress (float /*0..1*/, const char* /*stage*/) {}
    virtual bool shouldCancel() const { return false; }
};

} // namespace chopper
