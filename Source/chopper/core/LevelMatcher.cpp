#include "LevelMatcher.h"
#include "RealFFT.h"
#include <algorithm>
#include <cmath>

namespace chopper
{

const std::array<float, numLevelBands - 1>& LevelMatcher::bandEdges()
{
    static const std::array<float, numLevelBands - 1> e { 125.f, 200.f, 2000.f, 6000.f, 10000.f };
    return e;
}

const char* LevelMatcher::bandName (int band)
{
    static const char* n[] = { "<125 Hz", "125-200 Hz", "200 Hz-2 kHz", "2-6 kHz", "6-10 kHz", ">10 kHz" };
    return band >= 0 && band < numLevelBands ? n[band] : "";
}

float LevelMatcher::bandOffsetDb (int band, float spanDb)
{
    // representative (geometric-centre) frequency of each band; the open-ended
    // outer bands use typical centres of kick fundamentals and air/sizzle
    static const float centreHz[] = { 70.f, 158.f, 632.f, 3464.f, 7746.f, 13000.f };
    const float lo = std::log (centreHz[0]), hi = std::log (centreHz[numLevelBands - 1]);
    const int b = std::clamp (band, 0, numLevelBands - 1);
    return -spanDb * (std::log (centreHz[b]) - lo) / (hi - lo);
}

static inline float toDb (double p) { return 10.f * (float) std::log10 (p + 1e-20); }   // power -> dB

LevelReport LevelMatcher::analyse (const float* const* ch, int numCh, int n, double sr, const LevelSettings& s)
{
    LevelReport r;
    if (n <= 0 || numCh <= 0) return r;

    // mono mix for measurement
    std::vector<float> mono ((size_t) n, 0.f);
    float peak = 0.f;
    for (int c = 0; c < numCh; ++c)
        for (int i = 0; i < n; ++i)
        {
            mono[(size_t) i] += ch[c][i] / (float) numCh;
            peak = std::max (peak, std::abs (ch[c][i]));
        }
    r.peakDb = 20.f * std::log10 (peak + 1e-10f);

    // ---- body RMS: 10 ms blocks within 20 dB of the loudest block -----------
    const int blk = std::max (16, (int) (sr * 0.01));
    std::vector<double> ms;
    for (int a = 0; a < n; a += blk)
    {
        const int e = std::min (n, a + blk);
        double acc = 0;
        for (int i = a; i < e; ++i) acc += (double) mono[(size_t) i] * mono[(size_t) i];
        ms.push_back (acc / (e - a));
    }
    const double maxMs = *std::max_element (ms.begin(), ms.end());
    double bodySum = 0; int bodyCount = 0, firstBody = -1, lastBody = 0;
    for (int b = 0; b < (int) ms.size(); ++b)
        if (ms[(size_t) b] >= maxMs * 0.01)
        {
            bodySum += ms[(size_t) b]; ++bodyCount;
            if (firstBody < 0) firstBody = b;
            lastBody = b;
        }
    r.bodyRmsDb = toDb (bodySum / std::max (1, bodyCount));

    // spectrum is measured over the body only, so a quiet bed of background
    // ambience before/after the sound doesn't decide its band
    const int specStart = std::max (0, firstBody) * blk;
    const int specLen   = std::min (n, (lastBody + 1) * blk) - specStart;

    // ---- band energy shares (Welch average, power-weighted by nature) ----------
    int fftSize = 4096;
    while (fftSize > 512 && fftSize > specLen * 2) fftSize /= 2;
    RealFFT fft (fftSize);
    std::vector<float> win ((size_t) fftSize), frame ((size_t) fftSize), pw ((size_t) fftSize / 2 + 1);
    for (int i = 0; i < fftSize; ++i) win[(size_t) i] = (float) (0.5 - 0.5 * std::cos (2.0 * M_PI * i / fftSize));

    std::array<double, numLevelBands> bandE {};
    const auto& edges = bandEdges();
    const double binHz = sr / fftSize;
    for (int a = 0; a < std::max (1, specLen - fftSize / 2); a += fftSize / 2)
    {
        for (int i = 0; i < fftSize; ++i)
        {
            const int idx = a + i;
            frame[(size_t) i] = idx < specLen ? mono[(size_t) (specStart + idx)] * win[(size_t) i] : 0.f;
        }
        fft.powerSpectrum (frame.data(), pw.data());
        for (int k = 1; k <= fftSize / 2; ++k)
        {
            const double hz = k * binHz;
            if (hz < 20.0) continue;
            int b = 0;
            while (b < numLevelBands - 1 && hz >= edges[(size_t) b]) ++b;
            bandE[(size_t) b] += pw[(size_t) k];
        }
    }
    double tot = 0; for (double e : bandE) tot += e;
    float target = 0.f;
    for (int b = 0; b < numLevelBands; ++b)
    {
        r.bandShare[(size_t) b] = tot > 0 ? (float) (bandE[(size_t) b] / tot) : (b == 2 ? 1.f : 0.f);
        target += r.bandShare[(size_t) b] * bandOffsetDb (b, s.spanDb);
        if (r.bandShare[(size_t) b] > r.bandShare[(size_t) r.dominantBand]) r.dominantBand = b;
    }

    // ---- gain -------------------------------------------------------------------
    switch (s.mode)
    {
        case LevelSettings::Mode::Off:
            r.targetRmsDb = r.bodyRmsDb;
            r.gainDb = 0.f;
            break;
        case LevelSettings::Mode::PeakNormalise:
            r.targetRmsDb = r.bodyRmsDb + (s.ceilingDb - r.peakDb);
            r.gainDb = s.ceilingDb - r.peakDb;
            break;
        case LevelSettings::Mode::SpectralSlope:
            r.targetRmsDb = s.referenceRmsDb + target;
            r.gainDb = r.targetRmsDb - r.bodyRmsDb;
            if (r.peakDb + r.gainDb > s.ceilingDb)
            {
                r.gainDb = s.ceilingDb - r.peakDb;
                r.ceilingLimited = true;
            }
            break;
    }
    if (peak < 1e-7f) r.gainDb = 0.f;   // silence: leave alone
    return r;
}

float LevelMatcher::rumbleCutoffHz (SoundType t)
{
    switch (t)
    {
        case SoundType::LowHit:   return 25.f;    // keep the sub, lose DC/infrasonic
        case SoundType::MidHit:   return 70.f;
        case SoundType::HighHit:  return 300.f;
        case SoundType::Click:    return 120.f;
        case SoundType::TonalHit: return 60.f;
        case SoundType::Shaker:   return 150.f;
        case SoundType::Tone:     return 40.f;
        case SoundType::Texture:  return 30.f;
        default:                  return 25.f;
    }
}

/** 4th-order Butterworth high-pass (two cascaded biquads, Q 0.541 / 1.307). */
static void highPass (float* const* ch, int numCh, int n, double sr, float hz)
{
    if (hz <= 0.f || hz >= sr * 0.45) return;
    for (double q : { 0.5411961, 1.3065630 })
    {
        const double w = 2.0 * M_PI * hz / sr, al = std::sin (w) / (2.0 * q), c = std::cos (w), a0 = 1.0 + al;
        const double b0 = (1 + c) / 2 / a0, b1 = -(1 + c) / a0, b2 = b0, a1 = -2 * c / a0, a2 = (1 - al) / a0;
        for (int k = 0; k < numCh; ++k)
        {
            double z1 = 0, z2 = 0;
            for (int i = 0; i < n; ++i)
            {
                const double x = ch[k][i], y = b0 * x + z1;
                z1 = b1 * x - a1 * y + z2;
                z2 = b2 * x - a2 * y;
                ch[k][i] = (float) y;
            }
        }
    }
}

LevelReport LevelMatcher::process (float* const* ch, int numCh, int n, double sr, const LevelSettings& s, SoundType type)
{
    float hpf = 0.f;
    if (s.rumbleFilter && s.mode != LevelSettings::Mode::Off)
    {
        hpf = rumbleCutoffHz (type);
        highPass (ch, numCh, n, sr, hpf);
    }
    auto r = analyse (ch, numCh, n, sr, s);
    r.highPassHz = hpf;
    const float g = std::pow (10.f, r.gainDb / 20.f);
    for (int c = 0; c < numCh; ++c)
        for (int i = 0; i < n; ++i) ch[c][i] *= g;
    return r;
}

} // namespace chopper
