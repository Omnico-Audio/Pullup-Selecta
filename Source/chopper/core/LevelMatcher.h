#pragma once
//==============================================================================
//  Kit gain staging: every slice gets a loudness target that depends on where
//  its energy sits in the spectrum, following a natural downward slope:
//
//      < 125 Hz  >  125-200  >  200-2k  >  2k-6k  >  6k-10k  >  > 10 kHz
//      loudest                                                  quietest
//
//  The span between the lowest and highest band is user-set (default 45 dB).
//  Band targets lie on a straight line in log-frequency through each band's
//  centre, i.e. a constant dB-per-octave tilt like natural spectra.
//
//  A slice rarely sits in one band, so its target is the energy-weighted
//  average of the band targets (a kick with some click lands slightly below
//  a pure sub thump). Level is measured as unweighted RMS dBFS of the slice's
//  "body" (blocks within 20 dB of its loudest 10 ms), so long quiet tails
//  don't make a hit look quieter than it sounds.
//==============================================================================

#include "ChopperTypes.h"
#include <array>
#include <vector>

namespace chopper
{

constexpr int numLevelBands = 6;

struct LevelSettings
{
    enum class Mode { Off, PeakNormalise, SpectralSlope };
    Mode  mode           = Mode::SpectralSlope;
    float spanDb         = 45.f;    // loudest (lowest band) to quietest (highest band)
    float referenceRmsDb = -14.f;   // body RMS target for the lowest band (< 125 Hz)
    float ceilingDb      = -1.f;    // no slice may peak above this
    bool  rumbleFilter   = true;    // type-aware high-pass before measuring (wind/handling rumble
                                    // under a hat would otherwise make it count as a low sound)
};

struct LevelReport
{
    std::array<float, numLevelBands> bandShare {};   // energy share per band, sums to 1
    int   dominantBand  = 0;
    float bodyRmsDb     = -120.f;   // before gain
    float peakDb        = -120.f;   // before gain
    float targetRmsDb   = -120.f;
    float gainDb        = 0.f;
    float highPassHz    = 0.f;      // cleanup filter applied (0 = none)
    bool  ceilingLimited = false;   // couldn't reach target without exceeding ceiling

    float finalRmsDb()  const noexcept { return bodyRmsDb + gainDb; }
    float finalPeakDb() const noexcept { return peakDb + gainDb; }
};

class LevelMatcher
{
public:
    /** Band edges (Hz) between the 6 bands. */
    static const std::array<float, numLevelBands - 1>& bandEdges();
    static const char* bandName (int band);            // "<125 Hz", "125-200 Hz", ...

    /** Target offset (dB, <= 0) of a band relative to the lowest band. */
    static float bandOffsetDb (int band, float spanDb);

    /** Measure a (possibly multi-channel) buffer and compute the gain to apply. */
    static LevelReport analyse (const float* const* channels, int numChannels, int numSamples,
                                double sampleRate, const LevelSettings& settings);

    /** Cleanup high-pass corner for a sound type (Kick keeps its sub, Hat loses everything under 300 Hz). */
    static float rumbleCutoffHz (SoundType type);

    /** Full pad prep, in place: rumble high-pass (if enabled) -> analyse -> gain. */
    static LevelReport process (float* const* channels, int numChannels, int numSamples,
                                double sampleRate, const LevelSettings& settings, SoundType type);
};

} // namespace chopper
