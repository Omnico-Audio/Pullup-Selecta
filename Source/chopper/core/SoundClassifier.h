#pragma once
//==============================================================================
//  Turns frequency / length / amplitude measurements into a sound "type".
//
//  Fuzzy rules rather than a trained model: every type is a product of a few
//  smooth "is it short?", "is it bright?", "is it pitched?" memberships. This
//  is transparent (you can read *why* a sound got its label), needs no
//  training data, and every threshold lives in ClassifierParams so it can be
//  tuned against real recordings or exposed to power users.
//==============================================================================

#include "ChopperTypes.h"

namespace chopper
{

struct ClassifierParams
{
    // Length (seconds)
    float shortSec       = 0.35f;   // below = "short"
    float veryShortSec   = 0.07f;   // below = "click"
    float longSec        = 0.9f;    // above = "long"
    // Attack (seconds)
    float sharpAttackSec = 0.030f;  // below = "sharp"
    // Frequency
    float lowShare       = 0.50f;   // share of energy < 250 Hz for "low"
    float darkHz         = 600.f;   // centroid below = "dark"
    float brightHz       = 3500.f;  // centroid above = "bright"
    // Spectral shape
    float noisyFlatness  = 0.22f;   // above = "noisy"
    float tonalShare     = 0.33f;   // peak-partial energy share above = "pitched"
};

/** Intermediate memberships, exposed so the UI can explain a decision. */
struct Memberships
{
    float sharp, soft, veryShort, shortish, longish, low, dark, bright, noisy, tonal;
};

class SoundClassifier
{
public:
    explicit SoundClassifier (ClassifierParams p = {}) : params (p) {}

    Memberships memberships (const SliceFeatures& f) const;

    /** Fills type, confidence, typeScores and quality on the slice. */
    void classify (Slice& s) const;

    /** Human-readable one-liner ("short, bright, noisy, sharp attack"). */
    std::string explain (const SliceFeatures& f) const;

    ClassifierParams params;
};

} // namespace chopper
