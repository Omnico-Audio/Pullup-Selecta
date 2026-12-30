#include "Sampler.h"
#include <algorithm>
#include <cmath>

namespace ps
{
static constexpr double kPi = 3.14159265358979323846;

static SampleData applyVintage (const SampleData& in, Vintage v)
{
    if (v != Vintage::MPC60 && v != Vintage::SP1200) return in;
    SampleData out = in;
    const double q = 2048.0, hold = in.sampleRate / 26040.0;
    auto proc = [&] (std::vector<float>& d)
    {
        double acc = 0;
        float last = 0;
        for (auto& x : d)
        {
            if (v == Vintage::SP1200)
            {
                acc += 1;
                if (acc >= hold) { acc -= hold; last = x; }
                x = (float) (std::round (last * q) / q);
            }
            else x = (float) (std::round (x * q) / q);
        }
    };
    proc (out.left);
    if (out.stereo()) proc (out.right);
    return out;
}

std::vector<double> detectSlices (const SampleData& d)
{
    const int F = 512, n = d.frames();
    std::vector<double> pts { 0.0 };
    double avg = 0;
    int last = 0;
    for (int f = 0; f * F < n; ++f)
    {
        double e = 0;
        for (int i = f * F; i < std::min (n, (f + 1) * F); ++i) e += (double) d.left[(size_t) i] * d.left[(size_t) i];
        e /= F;
        if (f > 2 && e > avg * 2.2 && e > 0.002 && (f * F - last) > 0.06 * d.sampleRate && pts.size() < 64)
        {
            pts.push_back ((double) f * F / n);
            last = f * F;
        }
        avg = avg * 0.8 + e * 0.2;
    }
    if (pts.size() > 1) return pts;
    std::vector<double> even;
    for (int i = 0; i < 8; ++i) even.push_back (i / 8.0);
    return even;
}

std::shared_ptr<const SampleSet> makeSampleSet (SampleData original, Vintage v, std::string key)
{
    auto s = std::make_shared<SampleSet>();
    s->forward = applyVintage (original, v);
    s->reversed = s->forward;
    std::reverse (s->reversed.left.begin(), s->reversed.left.end());
    std::reverse (s->reversed.right.begin(), s->reversed.right.end());
    s->autoSlices = detectSlices (original);
    {
        // Loudest 30 ms (RMS), for sorting velocity layers from soft to hard
        const auto& d = s->forward;
        const int n = d.frames(), w = std::max (1, std::min (n, (int) (0.03 * d.sampleRate)));
        double acc = 0, best = 0;
        for (int i = 0; i < n; ++i)
        {
            const double l = d.left[(size_t) i], r = d.stereo() ? d.right[(size_t) i] : l;
            acc += 0.5 * (l * l + r * r);
            if (i >= w) { const double l0 = d.left[(size_t) (i - w)], r0 = d.stereo() ? d.right[(size_t) (i - w)] : l0; acc -= 0.5 * (l0 * l0 + r0 * r0); }
            best = std::max (best, acc / w);
        }
        s->loudnessDb = best > 1e-12 ? (float) (10 * std::log10 (best)) : -100.f;
    }
    s->original = std::move (original);
    s->placeholderKey = std::move (key);
    return s;
}

std::vector<double> slicePoints (const PadParams& p, const SampleSet& s)
{
    if (p.sliceCount <= 0) return s.autoSlices;
    std::vector<double> v;
    for (int i = 0; i < p.sliceCount; ++i) v.push_back ((double) i / p.sliceCount);
    return v;
}

void Sampler::Biquad::set (FilterType t, double freq, double q, double rate, bool resetState)
{
    freq = std::clamp (freq, 20.0, rate * 0.45);
    q = std::max (0.1, q);
    const double w = 2 * kPi * freq / rate, cw = std::cos (w), alpha = std::sin (w) / (2 * q);
    double nb0, nb1, nb2;
    switch (t)
    {
        case FilterType::HighPass: nb0 = (1 + cw) / 2; nb1 = -(1 + cw); nb2 = (1 + cw) / 2; break;
        case FilterType::BandPass: nb0 = alpha; nb1 = 0; nb2 = -alpha; break;
        default:                   nb0 = (1 - cw) / 2; nb1 = 1 - cw; nb2 = (1 - cw) / 2; break;
    }
    const double a0 = 1 + alpha;
    b0 = nb0 / a0; b1 = nb1 / a0; b2 = nb2 / a0;
    a1 = -2 * cw / a0; a2 = (1 - alpha) / a0;
    if (resetState) z1[0] = z1[1] = z2[0] = z2[1] = 0;
}

Sampler::Sampler() {}

void Sampler::prepare (double sampleRate)
{
    sr = sampleRate;
    allNotesOff();
    compEnv = 0;
}

void Sampler::allNotesOff()
{
    for (auto& v : voices) { v.active = false; v.set.reset(); }
}

void Sampler::resetVariation (uint32_t seed)
{
    rrCounter.fill (0);
    varRng = seed * 2654435761u + 0x2545F491u;
    if (varRng == 0) varRng = 0x2545F491u;
}

std::shared_ptr<const SampleSet> Sampler::pickSet (int pad, float velocity)
{
    const auto& L = layers[(size_t) pad];
    const int mode = params[(size_t) pad].variation;
    if (mode == 0 || L.empty() || ! samples[(size_t) pad]) return samples[(size_t) pad];
    const SampleSet* all[kMaxLayers + 1];
    int n = 0;
    all[n++] = samples[(size_t) pad].get();
    for (const auto& s : L) if (s && n <= kMaxLayers) all[n++] = s.get();
    int k = 0;
    if (mode == 1) k = (int) (rrCounter[(size_t) pad]++ % (uint32_t) n);
    else if (mode == 3)
    {
        varRng ^= varRng << 13; varRng ^= varRng >> 17; varRng ^= varRng << 5;
        k = (int) (varRng % (uint32_t) n);
    }
    else
    {
        // Velocity layers: soft to hard by loudness, velocity split evenly across them
        for (int i = 1; i < n; ++i)
            for (int j = i; j > 0 && all[j]->loudnessDb < all[j - 1]->loudnessDb; --j) std::swap (all[j], all[j - 1]);
        k = std::clamp ((int) ((std::clamp (velocity, 1.0f, 127.0f) - 1.0f) / 127.0f * (float) n), 0, n - 1);
    }
    if (all[k] == samples[(size_t) pad].get()) return samples[(size_t) pad];
    for (const auto& s : L) if (s.get() == all[k]) return s;
    return samples[(size_t) pad];
}

void Sampler::trigger (const TriggerEvent& e, int offset)
{
    if (e.pad < 0 || e.pad >= kPads) return;
    const auto set = pickSet (e.pad, e.velocity);
    if (! set || set->forward.frames() < 2) return;

    const PadParams& p = params[(size_t) e.pad];
    const Step* st = e.hasStep ? &e.step : nullptr;
    auto lock = [&] (LockParam lp, float base) { return st && st->hasLock (lp) ? st->locks[(size_t) lp] : base; };

    const float tune = lock (LockParam::Tune, p.tune) + (st ? (float) st->pitch : 0.0f);
    double s0 = lock (LockParam::Start, p.start), s1 = p.end;
    if (p.sliceOn)
    {
        // Slice points worked out in place (no allocation on the audio thread)
        const int n = p.sliceCount > 0 ? p.sliceCount : (int) set->autoSlices.size();
        if (n > 0)
        {
            auto point = [&] (int i) { return p.sliceCount > 0 ? (double) i / p.sliceCount : set->autoSlices[(size_t) i]; };
            int si = (st && st->slice >= 0) ? st->slice : (e.stepIndex % n);
            si = std::clamp (si, 0, n - 1);
            s0 = point (si);
            s1 = si + 1 < n ? point (si + 1) : 1.0;
        }
    }
    if (s1 <= s0) s1 = std::min (1.0, s0 + 0.01);

    const SampleData& d = p.reverse ? set->reversed : set->forward;
    const double len = d.frames();

    if (p.choke > 0)
        for (auto& v : voices)
            if (v.active && v.choke == p.choke && v.stage != Stage::Off)
                v.fadeAt = std::max (offset, v.delay);
    const double fadeMs = std::max (0.0f, p.sliceFadeMs);

    Voice* v = nullptr;
    for (int i = 0; i < kVoices; ++i) if (! voices[(size_t) i].active) { v = &voices[(size_t) i]; break; }
    if (v == nullptr)
    {
        // Steal the oldest, but let it fade out in a tail slot rather than cut off
        v = &*std::min_element (voices.begin(), voices.begin() + kVoices, [] (auto& a, auto& b) { return a.age < b.age; });
        Voice* tail = nullptr;
        for (int i = kVoices; i < kVoices + kTails; ++i) if (! voices[(size_t) i].active) { tail = &voices[(size_t) i]; break; }
        if (tail == nullptr) tail = &*std::min_element (voices.begin() + kVoices, voices.end(), [] (auto& a, auto& b) { return a.age < b.age; });
        *tail = *v;
        tail->fadeOut = std::max (tail->fadeOut, 0.005 * sr);
        tail->lifeLeft = std::min<int64_t> (tail->lifeLeft, (int64_t) tail->fadeOut);
        tail->fadeAt = -1;
    }

    v->active = true;
    v->pad = e.pad;
    v->choke = p.choke;
    v->out = std::clamp (p.out, 0, kMaxOuts - 1); // fixed for the life of the hit, so changing OUT never jumps a sounding voice
    v->set = set;
    v->data = &d;
    v->pos = p.reverse ? (1 - s1) * len : s0 * len;
    v->endPos = v->pos + (s1 - s0) * len;
    v->inc = std::pow (2.0, tune / 12.0) * d.sampleRate / sr;
    v->delay = offset;
    v->fadeAt = -1;
    v->age = ++ageCounter;

    v->peak = std::pow (std::clamp (e.velocity, 1.0f, 127.0f) / 127.0, 1.4) * 0.95;
    v->env = 0;
    // Every way a hit can end (end point, slice edge, decay, gate, choke) finishes with the same short linear fade, so nothing clicks.
    v->fadeOut = std::max (1.0, fadeMs / 1000.0 * sr);
    const double attackMs = std::max ((double) p.attackMs, p.sliceOn ? fadeMs / 3.0 : 0.0);
    const double attackSamples = std::max (1.0, (attackMs / 1000.0 + 0.0015) * sr);
    v->attackInc = v->peak / attackSamples;
    const double decaySec = lock (LockParam::Decay, p.decayMs) / 1000.0;
    v->decayCoef = std::exp (-1.0 / (std::max (0.001, decaySec / 4.6) * sr));
    v->releaseCoef = std::exp (-1.0 / (0.012 * sr));
    v->stage = Stage::Attack;
    if (p.gated)
    {
        const double gate = st ? st->gate / 100.0 : 1.0;
        v->holdLeft = (int64_t) (std::max (0.01, e.stepSeconds * gate) * sr);
        v->lifeLeft = v->holdLeft + (int64_t) (0.08 * sr);
    }
    else
    {
        v->holdLeft = 0;
        v->lifeLeft = (int64_t) (attackSamples + decaySec * 1.2 * sr);
    }

    const float cutoff = lock (LockParam::Cutoff, p.cutoff);
    v->useFilter = ! (p.filter == FilterType::LowPass && cutoff >= 19000);
    if (v->useFilter) v->filter.set (p.filter, cutoff, lock (LockParam::Resonance, p.resonance), sr);
    v->useVintage = p.vintage == Vintage::MPC60 || p.vintage == Vintage::S950;
    if (v->useVintage)
        v->vintageLp.set (FilterType::LowPass, p.vintage == Vintage::MPC60 ? 15000 : 7500, p.vintage == Vintage::MPC60 ? 0.5 : 2.5, sr);
    const float drive = std::max (lock (LockParam::Drive, p.drive), p.vintage == Vintage::S950 ? 0.15f : 0.0f);
    v->useDrive = drive > 0.01f;
    v->driveAmt = std::round (drive * 20) * 2.5f;

    const double angle = (std::clamp (p.pan, -1.0f, 1.0f) + 1) * kPi / 4;
    v->gainL = (float) (std::cos (angle) * std::sqrt (2.0) * p.level);
    v->gainR = (float) (std::sin (angle) * std::sqrt (2.0) * p.level);
}

void Sampler::render (float* L, float* R, int n)
{
    float* ls[] { L }; float* rs[] { R };
    render (ls, rs, 1, n);
}

void Sampler::render (float* const* outL, float* const* outR, int numOuts, int n)
{
    float* L = outL[0];
    float* R = outR[0];
    if (fadeAllRequest.exchange (false))
        for (auto& v : voices)
            if (v.active)
            {
                // All notes off (stop, project load, CC 123): a short fade, never a cut
                v.fadeOut = std::max (v.fadeOut, 0.005 * sr);
                v.lifeLeft = std::min<int64_t> (v.lifeLeft, (int64_t) v.fadeOut);
                v.fadeAt = -1;
            }
    for (auto& v : voices)
    {
        if (! v.active) continue;
        const int o = v.out;
        float* VL = o < numOuts && outL[o] != nullptr && outR[o] != nullptr ? outL[o] : L;
        float* VR = VL == L ? R : outR[o];
        const SampleData& d = *v.data;
        const int frames = d.frames();
        for (int i = v.delay; i < n; ++i)
        {
            if (v.fadeAt >= 0 && i >= v.fadeAt)
            {
                // Choked: fade out over the pad's fade time from here.
                v.lifeLeft = std::min<int64_t> (v.lifeLeft, (int64_t) v.fadeOut);
                v.fadeAt = -1;
            }
            if (v.pos >= v.endPos || v.pos >= frames - 1 || v.lifeLeft-- <= 0) { v.active = false; break; }

            const int i0 = (int) v.pos;
            const float fr = (float) (v.pos - i0);
            float xl = d.left[(size_t) i0] + (d.left[(size_t) i0 + 1] - d.left[(size_t) i0]) * fr;
            float xr = d.stereo() ? d.right[(size_t) i0] + (d.right[(size_t) i0 + 1] - d.right[(size_t) i0]) * fr : xl;
            v.pos += v.inc;

            if (v.useFilter) { xl = v.filter.process (xl, 0); xr = v.filter.process (xr, 1); }
            if (v.useVintage) { xl = v.vintageLp.process (xl, 0); xr = v.vintageLp.process (xr, 1); }
            if (v.useDrive)
            {
                const float a = v.driveAmt;
                xl = (1 + a) * xl / (1 + a * std::abs (xl));
                xr = (1 + a) * xr / (1 + a * std::abs (xr));
            }

            switch (v.stage)
            {
                case Stage::Attack:
                    v.env += v.attackInc;
                    if (v.env >= v.peak) { v.env = v.peak; v.stage = v.holdLeft > 0 ? Stage::Hold : Stage::Decay; }
                    break;
                case Stage::Decay:   v.env *= v.decayCoef; break;
                case Stage::Hold:    if (--v.holdLeft <= 0) v.stage = Stage::Release; break;
                case Stage::Release: v.env *= v.releaseCoef; break;
                case Stage::Off:     break;
            }
            if (v.stage != Stage::Attack && v.env < 1e-5) { v.active = false; break; }

            const double remaining = std::min ((v.endPos - v.pos) / v.inc, (double) v.lifeLeft);
            const float edge = remaining < v.fadeOut ? (float) std::max (0.0, remaining / v.fadeOut) : 1.0f;
            VL[i] += xl * (float) v.env * v.gainL * edge;
            VR[i] += xr * (float) v.env * v.gainR * edge;
        }
        v.delay = 0;
        if (v.fadeAt >= 0) v.fadeAt = 0;
        if (! v.active) v.set.reset();
    }

    // Fill sweep: a high-pass on the whole kit. Coefficients update once per block without resetting state,
    // and the filter fades in and out over 10 ms so starting or ending a sweep never clicks.
    const double target = busHighPassHz > 0 ? 1.0 : 0.0;
    if (busHighPassHz > 0 || busHpMix > 0)
    {
        if (busHighPassHz > 0)
        {
            busHp.set (FilterType::HighPass, busHighPassHz, 0.9, sr, busHpMix <= 0);
            busHpCurrent = busHighPassHz;
        }
        const double step = 1.0 / (0.010 * sr);
        for (int i = 0; i < n; ++i)
        {
            busHpMix = target > busHpMix ? std::min (target, busHpMix + step) : std::max (target, busHpMix - step);
            const float m = (float) busHpMix;
            const float hl = busHp.process (L[i], 0), hr = busHp.process (R[i], 1);
            L[i] += m * (hl - L[i]);
            R[i] += m * (hr - R[i]);
        }
    }
    else busHpCurrent = 0;

    // Bus compressor (threshold -14 dB, ratio 3:1, 10 ms attack, 150 ms release) and master gain.
    const double att = std::exp (-1.0 / (0.010 * sr)), rel = std::exp (-1.0 / (0.150 * sr));
    for (int i = 0; i < n; ++i)
    {
        float g = masterGain;
        if (busComp)
        {
            const double peak = std::max (std::abs (L[i]), std::abs (R[i]));
            compEnv = peak > compEnv ? att * compEnv + (1 - att) * peak : rel * compEnv + (1 - rel) * peak;
            const double db = 20 * std::log10 (compEnv + 1e-9);
            const double over = db + 14.0;
            if (over > 0) g *= (float) std::pow (10.0, -(over - over / 3.0) / 20.0);
        }
        L[i] *= g;
        R[i] *= g;
    }
    for (int o = 1; o < numOuts; ++o)
        if (outL[o] != nullptr && outR[o] != nullptr && outL[o] != L)
            for (int i = 0; i < n; ++i) { outL[o][i] *= masterGain; outR[o][i] *= masterGain; }
}
} // namespace ps
