#include "ChopperEngine.h"
#include "FrameAnalyzer.h"
#include "Segmenter.h"
#include <algorithm>
#include <cmath>
#include <numeric>

namespace chopper
{

std::vector<int> AnalysisResult::slicesOfType (SoundType t) const
{
    std::vector<int> out;
    for (int i = 0; i < (int) slices.size(); ++i)
        if (slices[(size_t) i].type == t) out.push_back (i);
    std::sort (out.begin(), out.end(), [&] (int a, int b) { return slices[(size_t) a].quality > slices[(size_t) b].quality; });
    return out;
}

//==============================================================================
namespace
{
    /** Maps pass progress into an overall 0..1 range. */
    struct ScopedProgress : ProgressSink
    {
        ScopedProgress (ProgressSink* p, float a, float b) : parent (p), lo (a), hi (b) {}
        void setProgress (float v, const char* stage) override { if (parent) parent->setProgress (lo + (hi - lo) * v, stage); }
        bool shouldCancel() const override { return parent && parent->shouldCancel(); }
        ProgressSink* parent; float lo, hi;
    };

    std::array<float, 7> descriptor (const SliceFeatures& f)
    {
        auto lg = [] (double x) { return (float) std::log2 (std::max (x, 1e-6)); };
        const double len = std::min (f.durationSec, f.attackSec + f.decaySec + 0.01);
        return { lg (f.centroidHz) / 1.2f, lg (len) / 1.2f, f.flatness / 0.15f,
                 f.bandRatio[0] / 0.2f, f.bandRatio[3] / 0.2f, f.pitchStrength / 0.15f,
                 lg (f.pitchHz + 60.0) / 0.8f };
    }

    float similarity (const std::array<float, 7>& a, const std::array<float, 7>& b)
    {
        float d2 = 0;
        for (size_t i = 0; i < a.size(); ++i) d2 += (a[i] - b[i]) * (a[i] - b[i]);
        return std::exp (-d2 / 4.f);
    }
}

//==============================================================================
void Engine::trimTail (Slice& s, double sr)
{
    // A slice should be as long as the sound is *heard* in a beat, not until the
    // faint tail disappears into a noisy outdoor floor. decay = time to -20 dB,
    // so attack + 2.5 x decay reaches roughly -50 dB for an exponential tail.
    static const double maxSec[] = { 0.8, 0.7, 0.4, 0.25, 1.5, 1.0, 3.0, 4.0 };
    const auto& f = s.features;
    const double cap = maxSec[(size_t) s.type];
    double keep = cap;

    // Only hits get a decay-based trim, and only when the decay was actually
    // observed (the level fell 20 dB before the event ended). Swells keep their extent.
    const bool isHit = s.type == SoundType::LowHit || s.type == SoundType::MidHit || s.type == SoundType::HighHit
                    || s.type == SoundType::Click || s.type == SoundType::TonalHit;
    const bool decayObserved = f.attackSec + f.decaySec < f.durationSec - 0.01;
    if (isHit && decayObserved)
        keep = std::min (cap, std::max (f.attackSec + 2.5 * f.decaySec + 0.03, 0.03));
    const int64_t end = s.onsetSample + (int64_t) (keep * sr);
    if (end < s.endSample) s.endSample = std::max (end, s.startSample + 1);
}

//==============================================================================
AnalysisResult Engine::analyse (AudioSource& source, const AnalysisSettings& settings,
                                ProgressSink* progress, const ClassifierParams& cp)
{
    AnalysisResult r;
    r.sampleRate   = source.getSampleRate();
    r.totalSamples = source.getLengthInSamples();
    if (r.totalSamples <= 0 || r.sampleRate <= 0) return r;

    // ---- pass 1: stream ------------------------------------------------------
    {
        ScopedProgress sp (progress, 0.f, 0.7f);
        FrameAnalyzer fa (r.sampleRate);
        fa.reserveForLength (r.totalSamples);

        int spp = 256;
        while (r.totalSamples / spp > 200000) spp *= 2;
        r.overviewSamplesPerPoint = spp;
        const size_t numPts = (size_t) ((r.totalSamples + spp - 1) / spp);
        r.overviewMin.assign (numPts, 0.f);
        r.overviewMax.assign (numPts, 0.f);

        const int block = 65536;   // multiple of spp up to 65536
        std::vector<float> buf ((size_t) block);
        for (int64_t pos = 0; pos < r.totalSamples; pos += block)
        {
            const int num = (int) std::min<int64_t> (block, r.totalSamples - pos);
            source.readMono (pos, buf.data(), num);
            fa.push (buf.data(), num);

            for (int i = 0; i < num; ++i)
            {
                const size_t pt = (size_t) ((pos + i) / spp);
                r.overviewMin[pt] = std::min (r.overviewMin[pt], buf[(size_t) i]);
                r.overviewMax[pt] = std::max (r.overviewMax[pt], buf[(size_t) i]);
            }

            sp.setProgress ((float) ((double) (pos + num) / (double) r.totalSamples), "Scanning audio");
            if (sp.shouldCancel()) { r.cancelled = true; return r; }
        }
        fa.finish();

        // ---- pass 2: segment ----------------------------------------------------
        ScopedProgress sp2 (progress, 0.7f, 0.9f);
        Segmenter seg (fa.data(), settings);
        auto events = seg.findEvents (&sp2);
        if (sp2.shouldCancel()) { r.cancelled = true; return r; }

        // ---- pass 3: measure + classify -------------------------------------------
        SoundClassifier classifier (cp);
        const auto& fd = fa.data();
        const int64_t preRoll = (int64_t) std::lround (settings.preRollSec * r.sampleRate);
        r.slices.reserve (events.size());
        for (auto& e : events)
        {
            Slice s;
            s.features = seg.measure (e);
            // log-flux peaks when the transient reaches the window centre
            s.onsetSample = std::max<int64_t> (0, (int64_t) fd.frameCentre ((size_t) e.onsetFrame) - fd.hop / 2);
            s.startSample = std::max<int64_t> (0, s.onsetSample - preRoll);
            s.endSample   = std::min<int64_t> (r.totalSamples, (int64_t) fd.frameCentre ((size_t) e.endFrame) + fd.hop);
            if (s.endSample <= s.startSample) continue;
            classifier.classify (s);
            trimTail (s, r.sampleRate);
            r.typeCounts[(size_t) s.type]++;
            r.slices.push_back (s);
        }
    }

    // ---- pass 4 + 5 --------------------------------------------------------------
    if (progress) progress->setProgress (0.92f, "Building kit");
    buildKit (r, settings);

    if (settings.refineAllOnsets)
    {
        for (size_t i = 0; i < r.slices.size(); ++i)
        {
            refineOnset (source, r.slices[i], settings);
            if (progress && (i & 255) == 0)
            {
                progress->setProgress (0.92f + 0.08f * (float) i / (float) r.slices.size(), "Refining onsets");
                if (progress->shouldCancel()) { r.cancelled = true; return r; }
            }
        }
    }
    else
    {
        for (auto& slot : r.kit)
            for (int idx : slot.candidates)
                refineOnset (source, r.slices[(size_t) idx], settings);
    }

    if (progress) progress->setProgress (1.f, "Done");
    return r;
}

//==============================================================================
std::vector<SoundType> Engine::defaultTemplate (int numSlots)
{
    using T = SoundType;
    // Priority order: the first N roles are used, then displayed grouped by type.
    static const T priority[] = {
        T::LowHit, T::MidHit, T::HighHit, T::Click, T::TonalHit, T::Shaker, T::LowHit, T::Texture,   // 8
        T::HighHit, T::MidHit, T::TonalHit, T::Tone, T::Click, T::HighHit, T::Shaker, T::LowHit,     // 16
    };
    const int base = (int) (sizeof (priority) / sizeof (priority[0]));
    std::vector<T> out;
    for (int i = 0; i < numSlots; ++i) out.push_back (priority[i % base]);
    std::stable_sort (out.begin(), out.end(), [] (T a, T b) { return (int) a < (int) b; });
    return out;
}

void Engine::buildKit (AnalysisResult& r, const AnalysisSettings& s, const std::vector<SoundType>* custom)
{
    const auto roles = custom ? *custom : defaultTemplate (std::clamp (s.numSlots, 1, 64));

    // Fill order: one of each role first, so a rare type isn't starved by duplicates.
    std::vector<int> order;
    {
        std::vector<bool> seen ((size_t) numSoundTypes, false);
        for (int i = 0; i < (int) roles.size(); ++i)
            if (! seen[(size_t) roles[(size_t) i]]) { seen[(size_t) roles[(size_t) i]] = true; order.push_back (i); }
        for (int i = 0; i < (int) roles.size(); ++i)
            if (std::find (order.begin(), order.end(), i) == order.end()) order.push_back (i);
    }

    r.kit.assign (roles.size(), {});
    for (size_t i = 0; i < roles.size(); ++i) r.kit[i].role = roles[i];
    if (r.slices.empty()) return;

    std::vector<std::array<float, 7>> desc;
    desc.reserve (r.slices.size());
    for (auto& sl : r.slices) desc.push_back (descriptor (sl.features));

    std::array<float, numSoundTypes> maxScore {};
    for (auto& sl : r.slices)
        for (int t = 0; t < numSoundTypes; ++t) maxScore[(size_t) t] = std::max (maxScore[(size_t) t], sl.typeScores[(size_t) t]);

    std::vector<bool> usedPrimary (r.slices.size(), false);
    std::vector<int> primaries;
    const float div = std::clamp (s.diversity, 0.f, 1.f);
    const int K = std::max (1, s.alternativesPerSlot);

    for (int slotIdx : order)
    {
        auto& slot = r.kit[(size_t) slotIdx];
        const int role = (int) slot.role;

        // base suitability for this role
        std::vector<std::pair<float, int>> pool;
        for (int i = 0; i < (int) r.slices.size(); ++i)
        {
            const auto& sl = r.slices[(size_t) i];
            float b = sl.typeScores[(size_t) role] / std::max (maxScore[(size_t) role], 1e-6f);
            b *= ((int) sl.type == role) ? 1.f : 0.55f;
            b *= 0.3f + 0.7f * sl.quality;
            if (b > 0.f) pool.push_back ({ b, i });
        }
        const size_t keep = std::min<size_t> (pool.size(), 300);
        std::partial_sort (pool.begin(), pool.begin() + (long) keep, pool.end(), std::greater<>());
        pool.resize (keep);

        // greedy MMR: first pick avoids all other slots' primaries, alternatives avoid each other too
        std::vector<int> chosen;
        std::vector<bool> taken (pool.size(), false);
        for (int k = 0; k < K && k < (int) pool.size(); ++k)
        {
            float bestV = -1.f; int bestJ = -1;
            for (size_t j = 0; j < pool.size(); ++j)
            {
                const int idx = pool[j].second;
                if (taken[j] || usedPrimary[(size_t) idx]) continue;
                float simMax = 0.f;
                for (int p : primaries) simMax = std::max (simMax, similarity (desc[(size_t) idx], desc[(size_t) p]));
                for (int c : chosen)    simMax = std::max (simMax, similarity (desc[(size_t) idx], desc[(size_t) c]));
                const float v = pool[j].first * (1.f - div * simMax);
                if (v > bestV) { bestV = v; bestJ = (int) j; }
            }
            if (bestJ < 0) break;
            taken[(size_t) bestJ] = true;
            chosen.push_back (pool[(size_t) bestJ].second);
        }

        slot.candidates = chosen;
        slot.selected = 0;
        if (! chosen.empty())
        {
            usedPrimary[(size_t) chosen.front()] = true;
            primaries.push_back (chosen.front());
        }
    }
}

//==============================================================================
void Engine::refineOnset (AudioSource& src, Slice& sl, const AnalysisSettings& s)
{
    if (sl.refined) return;
    sl.refined = true;
    const double sr = src.getSampleRate();
    const int64_t preRoll = (int64_t) std::lround (s.preRollSec * sr);
    if (sl.features.softOnset) return;

    const int half = (int) (sr * 0.02);
    const int64_t from = std::max<int64_t> (0, sl.onsetSample - half);
    const int num = (int) std::min<int64_t> (2 * half, src.getLengthInSamples() - from);
    if (num < 64) return;

    std::vector<float> x ((size_t) num);
    src.readMono (from, x.data(), num);

    // fast-attack / ~2 ms release envelope
    std::vector<float> env ((size_t) num);
    const float rel = std::exp (-1.f / (float) (0.002 * sr));
    float e = 0.f;
    for (int i = 0; i < num; ++i)
    {
        const float a = std::abs (x[(size_t) i]);
        e = a > e ? a : e * rel;
        env[(size_t) i] = e;
    }

    const int pk = (int) (std::max_element (env.begin(), env.end()) - env.begin());
    std::vector<float> head (env.begin(), env.begin() + std::max (1, std::min (pk, num / 4)));
    std::nth_element (head.begin(), head.begin() + (long) head.size() / 2, head.end());
    const float bg = head[head.size() / 2];
    const float thr = bg + 0.12f * (env[(size_t) pk] - bg);

    int on = pk;
    while (on > 0 && env[(size_t) on - 1] > thr) --on;

    sl.onsetSample = from + on;
    sl.startSample = std::max<int64_t> (0, sl.onsetSample - preRoll);
    if (sl.endSample <= sl.startSample) sl.endSample = sl.startSample + 1;
}

std::vector<float> Engine::renderSliceMono (AudioSource& src, const Slice& sl,
                                            const LevelSettings& level, LevelReport* reportOut)
{
    const int num = (int) sl.lengthSamples();
    std::vector<float> out ((size_t) std::max (0, num));
    if (num <= 0) return out;
    src.readMono (sl.startSample, out.data(), num);

    const double sr = src.getSampleRate();
    const int fin  = std::min (num / 2, (int) (sr * 0.002));
    const int fout = std::min (num / 2, (int) (sr * 0.015));
    for (int i = 0; i < fin; ++i)  out[(size_t) i] *= (float) i / (float) fin;
    for (int i = 0; i < fout; ++i) out[(size_t) (num - 1 - i)] *= (float) i / (float) fout;

    float* ch[] = { out.data() };
    const auto rep = LevelMatcher::process (ch, 1, num, sr, level, sl.type);
    if (reportOut) *reportOut = rep;
    return out;
}

} // namespace chopper
