#include "Segmenter.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace chopper
{

static inline float dbToPow (float db) { return std::pow (10.f, db * 0.1f); }

Segmenter::Segmenter (const FrameData& frames, const AnalysisSettings& settings)
    : fd (frames), s (settings) {}

long Segmenter::framesFor (double seconds) const
{
    return std::max (1L, (long) std::lround (seconds * fd.sampleRate / fd.hop));
}

//==============================================================================
void Segmenter::computeNoiseFloor()
{
    const long n = (long) fd.numFrames();
    const long block = framesFor (1.0);
    const long numBlocks = (n + block - 1) / block;

    // 10th percentile level per 1-second block
    std::vector<float> blockPct ((size_t) numBlocks), tmp;
    for (long b = 0; b < numBlocks; ++b)
    {
        const long a = b * block, e = std::min (n, a + block);
        tmp.assign (fd.powerDb.begin() + a, fd.powerDb.begin() + e);
        auto k = tmp.begin() + (long) ((tmp.size() - 1) * 0.1);
        std::nth_element (tmp.begin(), k, tmp.end());
        blockPct[(size_t) b] = std::max (*k, -100.f);
    }

    // min over ±4 s (ignores busy stretches), then light smoothing
    std::vector<float> mins ((size_t) numBlocks), smooth ((size_t) numBlocks);
    for (long b = 0; b < numBlocks; ++b)
    {
        float m = blockPct[(size_t) b];
        for (long j = std::max (0L, b - 4); j <= std::min (numBlocks - 1, b + 4); ++j)
            m = std::min (m, blockPct[(size_t) j]);
        mins[(size_t) b] = m;
    }
    for (long b = 0; b < numBlocks; ++b)
    {
        float acc = 0; int c = 0;
        for (long j = std::max (0L, b - 2); j <= std::min (numBlocks - 1, b + 2); ++j) { acc += mins[(size_t) j]; ++c; }
        smooth[(size_t) b] = acc / (float) c;
    }

    floorDb.resize ((size_t) n);
    for (long i = 0; i < n; ++i)
    {
        const double pos = (double) i / block - 0.5;
        const long b0 = std::clamp ((long) std::floor (pos), 0L, numBlocks - 1);
        const long b1 = std::min (b0 + 1, numBlocks - 1);
        const float t = (float) std::clamp (pos - b0, 0.0, 1.0);
        floorDb[(size_t) i] = smooth[(size_t) b0] * (1 - t) + smooth[(size_t) b1] * t;
    }

    // short smoothed level (~15 ms) used for gating & end detection
    const long w = std::max (1L, framesFor (0.015) / 2);
    smoothDb.resize ((size_t) n);
    std::vector<double> prefix ((size_t) n + 1, 0.0);
    for (long i = 0; i < n; ++i) prefix[(size_t) i + 1] = prefix[(size_t) i] + dbToPow (fd.powerDb[(size_t) i]);
    for (long i = 0; i < n; ++i)
    {
        const long a = std::max (0L, i - w), e = std::min (n, i + w + 1);
        smoothDb[(size_t) i] = 10.f * std::log10 ((float) ((prefix[(size_t) e] - prefix[(size_t) a]) / (e - a)) + 1e-12f);
    }
}

void Segmenter::computeThreshold()
{
    const long n = (long) fd.numFrames();
    const auto& odf = fd.flux;

    std::vector<float> tmp (odf.begin(), odf.end());
    std::nth_element (tmp.begin(), tmp.begin() + n / 2, tmp.end());
    fluxMedian = std::max (tmp[(size_t) n / 2], 1e-6f);

    const long half = framesFor (0.25);
    const float sens = std::clamp (s.sensitivity, 0.f, 1.f);
    const float lambda = 1.2f + (1.f - sens) * 3.0f;   // spread multiplier
    const float delta  = fluxMedian * (0.6f + (1.f - sens) * 1.2f);

    std::vector<double> prefix ((size_t) n + 1, 0.0);
    for (long i = 0; i < n; ++i) prefix[(size_t) i + 1] = prefix[(size_t) i] + odf[(size_t) i];

    threshold.resize ((size_t) n);
    std::vector<float> win;
    for (long i = 0; i < n; ++i)
    {
        const long a = std::max (0L, i - half), e = std::min (n, i + half + 1);
        win.assign (odf.begin() + a, odf.begin() + e);
        auto mid = win.begin() + (long) win.size() / 2;
        std::nth_element (win.begin(), mid, win.end());
        const float med  = *mid;
        const float mean = (float) ((prefix[(size_t) e] - prefix[(size_t) a]) / (e - a));
        const float spread = std::max (mean - med, 0.25f * med);
        threshold[(size_t) i] = med + lambda * spread + delta;
    }
}

//==============================================================================
std::vector<Segment> Segmenter::findEvents (ProgressSink* progress)
{
    std::vector<Segment> out;
    const long n = (long) fd.numFrames();
    if (n < 8) return out;

    computeNoiseFloor();
    if (progress) progress->setProgress (0.05f, "Noise floor");
    computeThreshold();
    if (progress) progress->setProgress (0.4f, "Onset threshold");

    const float sens = std::clamp (s.sensitivity, 0.f, 1.f);
    const float minSnr = s.minSnrDb + (0.5f - sens) * 10.f;
    const long lookAhead = framesFor (0.06);
    const long minGap = framesFor (s.minGapSec);
    const auto& odf = fd.flux;

    auto maxDb = [&] (long a, long e) {
        float m = -200.f;
        for (long i = std::max (0L, a); i < std::min (n, e); ++i) m = std::max (m, fd.powerDb[(size_t) i]);
        return m;
    };
    auto meanDb = [&] (long a, long e) {
        a = std::max (0L, a); e = std::min (n, e);
        if (e <= a) return -120.f;
        double acc = 0; for (long i = a; i < e; ++i) acc += dbToPow (fd.powerDb[(size_t) i]);
        return 10.f * (float) std::log10 (acc / (e - a) + 1e-12);
    };

    // ---- 1. hard (flux) onsets ---------------------------------------------
    std::vector<std::pair<long, bool>> onsets;   // frame, soft?
    long last = -1000000;
    for (long i = 3; i < n - 3; ++i)
    {
        const float v = odf[(size_t) i];
        if (v <= threshold[(size_t) i]) continue;
        bool isPeak = true;
        for (long j = i - 3; j <= i + 3 && isPeak; ++j)
            if (j != i && (odf[(size_t) j] > v || (j < i && odf[(size_t) j] == v))) isPeak = false;
        if (! isPeak) continue;

        const float ahead = maxDb (i - 1, i + lookAhead);
        if (ahead - floorDb[(size_t) i] < minSnr) continue;
        const float before = meanDb (i - 6, i - 2);
        if (ahead - before < 2.5f) continue;   // spectral change without energy rise

        if (i - last < minGap)
        {
            // keep the stronger of two onsets that are too close
            if (! onsets.empty() && v > odf[(size_t) onsets.back().first] * 1.5f)
            { onsets.back().first = i; last = i; }
            continue;
        }
        onsets.push_back ({ i, false });
        last = i;

        if (progress && (i & 0x3fff) == 0)
        {
            progress->setProgress (0.4f + 0.3f * (float) i / (float) n, "Detecting onsets");
            if (progress->shouldCancel()) return {};
        }
    }

    // ---- 2. soft onsets (level gate with hysteresis) ------------------------
    {
        std::vector<long> soft;
        bool on = false;
        const long backLimit = framesFor (0.5);
        const long nearWin = framesFor (0.15);
        size_t oi = 0;
        for (long i = 0; i < n; ++i)
        {
            const float rel = smoothDb[(size_t) i] - floorDb[(size_t) i];
            if (! on && rel > minSnr + 3.f)
            {
                on = true;
                long st = i;
                while (st > 0 && i - st < backLimit && smoothDb[(size_t) st - 1] - floorDb[(size_t) st - 1] > minSnr * 0.5f) --st;
                while (oi < onsets.size() && onsets[oi].first < st - nearWin) ++oi;
                const bool covered = oi < onsets.size() && onsets[oi].first <= i + framesFor (0.05);
                if (! covered) soft.push_back (st);
            }
            else if (on && rel < minSnr - 1.f)
                on = false;
        }
        for (auto f : soft) onsets.push_back ({ f, true });
        std::sort (onsets.begin(), onsets.end());
    }
    if (progress) progress->setProgress (0.8f, "Measuring events");

    // ---- 3. event extents -----------------------------------------------------
    const long maxLen = framesFor (s.maxLengthSec);
    const long minLen = framesFor (s.minLengthSec);
    for (size_t k = 0; k < onsets.size(); ++k)
    {
        const long o = onsets[k].first;
        const long next = k + 1 < onsets.size() ? onsets[k + 1].first : n;
        const long limit = std::min ({ next, n, o + maxLen });

        long p = o;
        const long peakSearch = std::min (limit, o + framesFor (onsets[k].second ? 0.6 : 0.2));
        for (long i = o; i < peakSearch; ++i)
            if (smoothDb[(size_t) i] > smoothDb[(size_t) p]) p = i;
        const float peak = smoothDb[(size_t) p];

        long e = p + 1;
        bool natural = false;
        for (; e < limit; ++e)
        {
            const float stop = std::max (floorDb[(size_t) e] + 3.f, peak - 45.f);
            if (smoothDb[(size_t) e] < stop) { natural = true; break; }
        }
        if (e - o < minLen) continue;
        if (peak - floorDb[(size_t) o] < minSnr) continue;

        Segment seg;
        seg.onsetFrame = o;
        seg.endFrame = e;
        seg.peakFrame = p;
        seg.softOnset = onsets[k].second;
        seg.truncated = ! natural && e == next && smoothDb[(size_t) (e - 1)] > peak - 20.f;
        out.push_back (seg);
    }
    if (progress) progress->setProgress (1.f, "Events found");
    return out;
}

//==============================================================================
SliceFeatures Segmenter::measure (const Segment& seg) const
{
    SliceFeatures f;
    const long n = (long) fd.numFrames();
    const long o = std::clamp (seg.onsetFrame, 0L, n - 1);
    const long e = std::clamp (seg.endFrame, o + 1, n);
    const long p = std::clamp (seg.peakFrame, o, e - 1);
    const double secPerFrame = fd.hop / fd.sampleRate;

    f.durationSec = (e - o) * secPerFrame;
    f.attackSec   = (p - o) * secPerFrame + 0.5 * secPerFrame;
    f.peakDb      = fd.powerDb[(size_t) p];
    for (long i = o; i < e; ++i) f.peakDb = std::max (f.peakDb, fd.powerDb[(size_t) i]);

    long d = p;
    while (d < e && fd.powerDb[(size_t) d] > f.peakDb - 20.f) ++d;
    f.decaySec = (d - p) * secPerFrame;

    double wSum = 0, cen = 0, roll = 0, flat = 0, share = 0, zc = 0;
    double bands[4] { 0, 0, 0, 0 };
    float bestPitchW = -1;
    for (long i = o; i < e; ++i)
    {
        const double w = dbToPow (fd.powerDb[(size_t) i]);
        wSum += w;
        cen   += w * fd.centroid[(size_t) i];
        roll  += w * fd.rolloff[(size_t) i];
        flat  += w * fd.flatness[(size_t) i];
        share += w * fd.peakShare[(size_t) i];
        zc    += w * fd.zcr[(size_t) i];
        for (int b = 0; b < 4; ++b) bands[b] += fd.band[b][(size_t) i];

        // pitch: strongest frame in the first 150 ms after the peak
        if (i >= p && i < p + framesFor (0.15) && (float) w > bestPitchW)
        { bestPitchW = (float) w; f.pitchHz = fd.peakHz[(size_t) i]; }
    }
    wSum = std::max (wSum, 1e-20);
    f.meanDb        = 10.f * (float) std::log10 (wSum / (e - o) + 1e-12);
    f.crestDb       = f.peakDb - f.meanDb;
    f.snrDb         = f.peakDb - floorDb[(size_t) o];
    f.centroidHz    = (float) (cen / wSum);
    f.rolloffHz     = (float) (roll / wSum);
    f.flatness      = (float) (flat / wSum);
    f.pitchStrength = (float) (share / wSum);
    f.zcr           = (float) (zc / wSum);

    const double bt = bands[0] + bands[1] + bands[2] + bands[3] + 1e-20;
    for (int b = 0; b < 4; ++b) f.bandRatio[(size_t) b] = (float) (bands[b] / bt);
    if (f.pitchStrength < 0.15f) f.pitchHz = 0.f;

    // isolation: what was sounding just before the onset, relative to the peak
    double pre = 0; int pc = 0;
    for (long i = std::max (0L, o - 12); i < std::max (0L, o - 3); ++i) { pre += dbToPow (fd.powerDb[(size_t) i]); ++pc; }
    f.preEnergyDb = pc > 0 ? 10.f * (float) std::log10 (pre / pc + 1e-12) - f.peakDb : -60.f;

    float fl = 0;
    for (long i = std::max (0L, o - 2); i <= std::min (n - 1, o + 2); ++i) fl = std::max (fl, fd.flux[(size_t) i]);
    f.fluxPeak = fl / fluxMedian;

    f.softOnset = seg.softOnset;
    f.truncated = seg.truncated;
    return f;
}

} // namespace chopper
