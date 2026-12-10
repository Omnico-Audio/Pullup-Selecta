#include "FrameAnalyzer.h"
#include <algorithm>
#include <cmath>

namespace chopper
{

/** Power of two closest (in log terms) to x: 1024 at 44.1/48 kHz, 2048 at 88.2/96 kHz. */
static int nearestPow2 (double x)
{
    int p = 64;
    while (p < 32768 && std::abs (std::log2 (p * 2.0 / x)) < std::abs (std::log2 (p / x))) p <<= 1;
    return p;
}

void FrameData::reserve (size_t n)
{
    for (auto* v : { &powerDb, &flux, &centroid, &rolloff, &flatness, &peakHz, &peakShare, &zcr })
        v->reserve (n);
    for (auto& b : band) b.reserve (n);
}

FrameAnalyzer::FrameAnalyzer (double sampleRate)
    : fft (nearestPow2 (sampleRate * 0.0213))
{
    frames.sampleRate = sampleRate;
    frames.frameSize  = fft.size();
    frames.hop        = frames.frameSize / 4;

    const int n = frames.frameSize;
    window.resize ((size_t) n);
    for (int i = 0; i < n; ++i)
        window[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * M_PI * i / n));

    ring.assign ((size_t) n, 0.f);
    frameBuf.assign ((size_t) n, 0.f);
    power.assign ((size_t) n / 2 + 1, 0.f);
    prevLogMag.assign ((size_t) n / 2 + 1, 0.f);
    logMag.assign ((size_t) n / 2 + 1, 0.f);

    magNorm = 4.f / (float) n;   // Hann coherent gain 0.5, one-sided

    const double binHz = sampleRate / n;
    auto bin = [&] (double hz) { return std::clamp ((int) std::lround (hz / binHz), 1, n / 2); };
    binLo = bin (30.0);
    binHi = bin (std::min (18000.0, sampleRate * 0.5 - binHz));
    bandEdge[0] = bin (250.0);
    bandEdge[1] = bin (2000.0);
    bandEdge[2] = bin (6000.0);
    pitchLo = bin (150.0);

    // octave bands from ~94 Hz up (each needs a handful of bins to be meaningful)
    for (double hz = 93.75; hz < sampleRate * 0.5 && hz <= 24000.0; hz *= 2.0)
        octaveEdges.push_back (bin (hz));
    octaveEdges.push_back (binHi + 1);
}

void FrameAnalyzer::reserveForLength (long long totalSamples)
{
    frames.reserve ((size_t) (totalSamples / frames.hop + 2));
}

void FrameAnalyzer::push (const float* mono, int numSamples)
{
    const int n = frames.frameSize;
    for (int i = 0; i < numSamples; ++i)
    {
        ring[(size_t) writePos] = mono[i];
        writePos = (writePos + 1) % n;
        if (filled < n) ++filled;

        if (++samplesSinceHop >= frames.hop)
        {
            samplesSinceHop = 0;
            if (filled >= n)
                processFrame();   // frame i covers samples [i*hop, i*hop + n)
        }
    }
}

void FrameAnalyzer::finish()
{
    std::vector<float> zeros ((size_t) frames.frameSize / 2, 0.f);
    push (zeros.data(), (int) zeros.size());
}

void FrameAnalyzer::processFrame()
{
    const int n = frames.frameSize;
    const double sr = frames.sampleRate;
    const double binHz = sr / n;

    // unroll ring (oldest first) + time-domain stats
    double sumSq = 0.0;
    int crossings = 0;
    float prev = 0.f;
    for (int i = 0; i < n; ++i)
    {
        const float s = ring[(size_t) ((writePos + i) % n)];
        sumSq += (double) s * s;
        if (i > 0 && ((s >= 0.f) != (prev >= 0.f))) ++crossings;
        prev = s;
        frameBuf[(size_t) i] = s * window[(size_t) i];
    }

    const float rms = (float) std::sqrt (sumSq / n);
    frames.powerDb.push_back (20.f * std::log10 (rms + 1e-9f));
    frames.zcr.push_back ((float) crossings / (float) n);

    fft.powerSpectrum (frameBuf.data(), power.data());

    // spectral descriptors over [binLo, binHi]
    double total = 0.0, weighted = 0.0, pitchBandEnergy = 0.0;
    double bands[4] { 0, 0, 0, 0 };
    int maxBin = pitchLo;
    float maxP = -1.f;
    float fluxSum = 0.f;

    for (int k = binLo; k <= binHi; ++k)
    {
        const double p = power[(size_t) k] + 1e-14;
        total += p;
        weighted += p * k * binHz;
        const int b = k < bandEdge[0] ? 0 : k < bandEdge[1] ? 1 : k < bandEdge[2] ? 2 : 3;
        bands[b] += p;
        // pitch search 150 Hz..12 kHz: below that, wind/handling rumble would make
        // everything look "pitched" in real field recordings
        if (k >= pitchLo && k * binHz < 12000.0)
        {
            pitchBandEnergy += p;
            if (power[(size_t) k] > maxP) { maxP = power[(size_t) k]; maxBin = k; }
        }

        // log-magnitude flux (compressed so quiet events still register)
        // magnitude normalised so a full-scale sine peaks near 1; gamma=100 keeps
        // broadband ambience low in the log domain while quiet events still register
        logMag[(size_t) k] = std::log1p (100.f * std::sqrt (power[(size_t) k]) * magNorm);
        fluxSum += std::max (0.f, logMag[(size_t) k] - prevLogMag[(size_t) k]);
    }
    std::swap (logMag, prevLogMag);

    const int count = binHi - binLo + 1;
    frames.flux.push_back (fluxSum / (float) count);
    frames.centroid.push_back ((float) (weighted / total));
    for (int b = 0; b < 4; ++b) frames.band[b].push_back ((float) bands[b]);

    // Noisiness = energy-weighted flatness *within octave bands*. Global flatness
    // calls band-limited noise (a highpassed hiss, a muffled splash) "tonal" just
    // because half the spectrum is empty; per-octave flatness does not.
    {
        double wFlat = 0.0, wSum = 0.0;
        for (size_t o = 0; o + 1 < octaveEdges.size(); ++o)
        {
            const int a = octaveEdges[o], b = octaveEdges[o + 1];
            double e = 0.0, ls = 0.0;
            for (int k = a; k < b; ++k) { const double p = power[(size_t) k] + 1e-14; e += p; ls += std::log (p); }
            const int c = b - a;
            if (c < 4) { wFlat += e * 0.25; wSum += e; continue; }   // too few bins to judge: neutral
            const double fl = std::exp (ls / c) / (e / c);
            wFlat += e * fl; wSum += e;
        }
        frames.flatness.push_back ((float) std::clamp (wSum > 0 ? wFlat / wSum : 0.0, 0.0, 1.0));
    }

    // rolloff
    double acc = 0.0, target = 0.85 * total;
    int rk = binHi;
    for (int k = binLo; k <= binHi; ++k) { acc += power[(size_t) k]; if (acc >= target) { rk = k; break; } }
    frames.rolloff.push_back ((float) (rk * binHz));

    // dominant partial + its energy share
    double peakE = 0.0;
    for (int k = std::max (pitchLo, maxBin - 2); k <= std::min (binHi, maxBin + 2); ++k)
        peakE += power[(size_t) k];
    double offset = 0.0;
    if (maxBin > pitchLo && maxBin < binHi)
    {
        const double a = std::log (power[(size_t) maxBin - 1] + 1e-14);
        const double b = std::log (power[(size_t) maxBin] + 1e-14);
        const double c = std::log (power[(size_t) maxBin + 1] + 1e-14);
        const double d = a - 2 * b + c;
        if (std::abs (d) > 1e-12) offset = std::clamp (0.5 * (a - c) / d, -0.5, 0.5);
    }
    frames.peakHz.push_back ((float) ((maxBin + offset) * binHz));
    frames.peakShare.push_back ((float) (peakE / (pitchBandEnergy + 1e-14)));
}

} // namespace chopper
