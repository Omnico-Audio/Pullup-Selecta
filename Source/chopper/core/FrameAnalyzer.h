#pragma once
//==============================================================================
//  Pass 1: streaming short-time analysis.
//  Audio is pushed in arbitrary block sizes (so a 30-minute file never has to
//  sit in memory); each hop produces one compact frame of descriptors.
//  30 min @ 48 kHz with hop 256 ≈ 340k frames ≈ 15 MB of descriptors.
//==============================================================================

#include "RealFFT.h"
#include <vector>

namespace chopper
{

/** Struct-of-arrays store of per-frame descriptors. */
struct FrameData
{
    double sampleRate = 44100.0;
    int    frameSize  = 1024;
    int    hop        = 256;

    std::vector<float> powerDb;     // frame RMS level, dBFS
    std::vector<float> flux;        // half-wave rectified log-spectral flux
    std::vector<float> centroid;    // Hz
    std::vector<float> rolloff;     // Hz (85 %)
    std::vector<float> band[4];     // linear power per band: <250, 250-2k, 2k-6k, >6k
    std::vector<float> flatness;    // 0..1 (per-octave spectral flatness, energy weighted)
    std::vector<float> peakHz;      // strongest partial (parabolic interpolated)
    std::vector<float> peakShare;   // share of 150 Hz-12 kHz energy within ±2 bins of the strongest partial
    std::vector<float> zcr;         // zero crossings per sample

    size_t numFrames() const noexcept { return powerDb.size(); }

    /** Sample position of the centre of frame i. */
    double frameCentre (size_t i) const noexcept { return (double) i * hop + frameSize * 0.5; }

    /** Frame whose centre is closest to a sample position. */
    long frameForSample (double s) const noexcept
    {
        return (long) std::floor ((s - frameSize * 0.5) / hop + 0.5);
    }

    void reserve (size_t n);
};

class FrameAnalyzer
{
public:
    /** Chooses frame/hop sizes proportional to the sample rate (~23 ms / ~5.8 ms). */
    explicit FrameAnalyzer (double sampleRate);

    void reserveForLength (long long totalSamples);

    /** Push mono samples; frames are produced whenever enough data is buffered. */
    void push (const float* mono, int numSamples);

    /** Flush the tail with zero padding. */
    void finish();

    FrameData& data() noexcept { return frames; }

private:
    void processFrame();

    FrameData frames;
    RealFFT fft;
    std::vector<float> window, ring, frameBuf, power, prevLogMag, logMag;
    int writePos = 0, samplesSinceHop = 0, filled = 0;
    int binLo = 1, binHi = 1, pitchLo = 1, bandEdge[3] { 1, 1, 1 };
    float magNorm = 1.f;
    std::vector<int> octaveEdges;
};

} // namespace chopper
