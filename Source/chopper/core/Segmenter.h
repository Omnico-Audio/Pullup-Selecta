#pragma once
//==============================================================================
//  Pass 2: find sound events in the frame data.
//   1. Local noise floor  — rolling low-percentile of frame level (ambience aware)
//   2. Onset function     — spectral flux with an adaptive local threshold
//   3. Soft onsets        — level gate (hysteresis) catches swells with no click
//   4. Event end          — decay to floor / -45 dB from peak / next onset / max length
//==============================================================================

#include "ChopperTypes.h"
#include "FrameAnalyzer.h"

namespace chopper
{

struct Segment
{
    long onsetFrame = 0;
    long endFrame   = 0;      // exclusive
    long peakFrame  = 0;
    bool softOnset  = false;  // found by level gate rather than flux
    bool truncated  = false;  // cut short by the next event / max length while still sounding
};

class Segmenter
{
public:
    Segmenter (const FrameData& frames, const AnalysisSettings& settings);

    /** Returns events in time order. */
    std::vector<Segment> findEvents (ProgressSink* progress = nullptr);

    /** Aggregate frame descriptors over an event. */
    SliceFeatures measure (const Segment& seg) const;

    const std::vector<float>& noiseFloorDb() const noexcept { return floorDb; }

private:
    void computeNoiseFloor();
    void computeThreshold();
    long framesFor (double seconds) const;

    const FrameData& fd;
    AnalysisSettings s;
    std::vector<float> floorDb, smoothDb, threshold;
    float fluxMedian = 1e-6f;
};

} // namespace chopper
