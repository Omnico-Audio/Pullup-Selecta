#pragma once
// Generates labelled "field recording" style scenes for testing the core.
#include "../../Source/chopper/core/ChopperEngine.h"
#include <cmath>
#include <random>

namespace test
{
using chopper::SoundType;

struct TruthEvent { int64_t onset; SoundType type; float gainDb; };

struct MemorySource : chopper::AudioSource
{
    std::vector<float> data; double sr = 48000.0;
    double  getSampleRate() const override { return sr; }
    int64_t getLengthInSamples() const override { return (int64_t) data.size(); }
    void readMono (int64_t start, float* dest, int n) override
    {
        for (int i = 0; i < n; ++i)
        {
            const int64_t p = start + i;
            dest[i] = (p >= 0 && p < (int64_t) data.size()) ? data[(size_t) p] : 0.f;
        }
    }
};

/** One-pole + biquad helpers */
struct Biquad
{
    double b0=1,b1=0,b2=0,a1=0,a2=0,z1=0,z2=0;
    static Biquad bandpass (double sr, double f, double q)
    {
        Biquad b; const double w = 2*M_PI*f/sr, al = std::sin (w)/(2*q), a0 = 1+al;
        b.b0 = al/a0; b.b1 = 0; b.b2 = -al/a0; b.a1 = -2*std::cos (w)/a0; b.a2 = (1-al)/a0; return b;
    }
    static Biquad highpass (double sr, double f, double q = 0.707)
    {
        Biquad b; const double w = 2*M_PI*f/sr, al = std::sin (w)/(2*q), c = std::cos (w), a0 = 1+al;
        b.b0 = (1+c)/2/a0; b.b1 = -(1+c)/a0; b.b2 = (1+c)/2/a0; b.a1 = -2*c/a0; b.a2 = (1-al)/a0; return b;
    }
    static Biquad lowpass (double sr, double f, double q = 0.707)
    {
        Biquad b; const double w = 2*M_PI*f/sr, al = std::sin (w)/(2*q), c = std::cos (w), a0 = 1+al;
        b.b0 = (1-c)/2/a0; b.b1 = (1-c)/a0; b.b2 = (1-c)/2/a0; b.a1 = -2*c/a0; b.a2 = (1-al)/a0; return b;
    }
    float process (float x) { double y = b0*x + z1; z1 = b1*x - a1*y + z2; z2 = b2*x - a2*y; return (float) y; }
};

class SceneBuilder
{
public:
    SceneBuilder (double sampleRate, double seconds, unsigned seed)
        : sr (sampleRate), rng (seed)
    {
        src.sr = sr;
        src.data.assign ((size_t) (seconds * sr), 0.f);
    }

    /** Pink-ish background ambience at the given level. */
    void addAmbience (float levelDb)
    {
        float b0=0,b1=0,b2=0; const float g = std::pow (10.f, levelDb / 20.f) * 3.f;
        for (auto& s : src.data)
        {
            const float w = nd (rng) ;
            b0 = 0.99765f*b0 + w*0.0990460f; b1 = 0.96300f*b1 + w*0.2965164f; b2 = 0.57000f*b2 + w*1.0526913f;
            s += g * (b0 + b1 + b2 + w*0.1848f) * 0.1f;
        }
    }

    void scatterEvents (double minGap, double maxGap)
    {
        std::uniform_real_distribution<double> gap (minGap, maxGap);
        std::uniform_int_distribution<int> type (0, chopper::numSoundTypes - 1);
        std::uniform_real_distribution<float> gain (-32.f, -6.f);
        double t = 0.5;
        const double end = src.data.size() / sr - 3.0;
        while (t < end)
        {
            const auto ty = (SoundType) type (rng);
            const float g = gain (rng);
            add (ty, (int64_t) (t * sr), g);
            t += gap (rng) + lengthOf (ty);
        }
    }

    void add (SoundType ty, int64_t at, float gainDb)
    {
        truth.push_back ({ at, ty, gainDb });
        const float g = std::pow (10.f, gainDb / 20.f);
        std::uniform_real_distribution<float> u (0.8f, 1.25f);
        const float v = u (rng);   // per-event variation
        auto put = [&] (int64_t i, float x) { if (at + i < (int64_t) src.data.size()) src.data[(size_t) (at + i)] += g * x; };
        auto env = [&] (double t, double att, double tau) { return t < att ? t / att : std::exp (-(t - att) / tau); };
        const int64_t n = (int64_t) (lengthOf (ty) * sr);

        switch (ty)
        {
            case SoundType::LowHit: {          // thud: pitch-dropping sine + soft click
                double ph = 0; auto lp = Biquad::lowpass (sr, 400);
                for (int64_t i = 0; i < n; ++i) { const double t = i / sr;
                    const double f = 45 * v + 70 * std::exp (-t / 0.03); ph += 2*M_PI*f/sr;
                    put (i, (float) (std::sin (ph) * env (t, 0.002, 0.09 * v)) + 0.3f * lp.process (nd (rng)) * (float) env (t, 0.001, 0.01)); }
                break; }
            case SoundType::MidHit: {          // plate / slap: band noise + body
                auto bp = Biquad::bandpass (sr, 1200 * v, 0.7); double ph = 0;
                for (int64_t i = 0; i < n; ++i) { const double t = i / sr; ph += 2*M_PI*230*v/sr;
                    put (i, 1.6f * bp.process (nd (rng)) * (float) env (t, 0.002, 0.08) + 0.12f * (float) (std::sin (ph) * env (t, 0.002, 0.03))); }
                break; }
            case SoundType::HighHit: {         // tick / crunch: bright noise
                auto hp = Biquad::highpass (sr, 6000 * v); auto hp2 = Biquad::highpass (sr, 6000 * v);
                for (int64_t i = 0; i < n; ++i) { const double t = i / sr;
                    put (i, 1.5f * hp2.process (hp.process (nd (rng))) * (float) env (t, 0.001, 0.03 * v)); }
                break; }
            case SoundType::Click: {           // knock/tap: few ms burst
                auto bp = Biquad::bandpass (sr, 2500 * v, 1.0);
                for (int64_t i = 0; i < n; ++i) { const double t = i / sr;
                    put (i, 2.f * bp.process (nd (rng)) * (float) env (t, 0.0005, 0.004)); }
                break; }
            case SoundType::TonalHit: {        // glass clink / pot ring: inharmonic partials
                const double f0 = 700 * v * v;
                for (int64_t i = 0; i < n; ++i) { const double t = i / sr;
                    const double s = std::sin (2*M_PI*f0*t) + 0.25 * std::sin (2*M_PI*f0*2.76*t) * std::exp (-t / 0.05);
                    put (i, (float) (0.8 * s * env (t, 0.001, 0.12 * v))); }
                break; }
            case SoundType::Shaker: {          // rustle / scrub: grainy band noise, soft attack
                auto bp = Biquad::bandpass (sr, 3500 * v, 0.6); float grain = 0;
                for (int64_t i = 0; i < n; ++i) { const double t = i / sr;
                    if (i % (int64_t) (sr * 0.012) == 0) grain = 0.4f + 0.6f * std::abs (nd (rng));
                    const double e = std::sin (M_PI * std::min (1.0, t / (n / sr)));
                    put (i, 1.3f * grain * bp.process (nd (rng)) * (float) e); }
                break; }
            case SoundType::Tone: {            // hum / whistle: sustained pitched
                const double f0 = 330 * v;
                for (int64_t i = 0; i < n; ++i) { const double t = i / sr; const double T = n / sr;
                    const double e = std::min (1.0, t / 0.08) * std::min (1.0, (T - t) / 0.2);
                    put (i, (float) (0.6 * (std::sin (2*M_PI*f0*t) + 0.2 * std::sin (4*M_PI*f0*t)) * e)); }
                break; }
            case SoundType::Texture: {         // running water / wind swell
                auto lp = Biquad::lowpass (sr, 1800 * v); auto hp = Biquad::highpass (sr, 150);
                for (int64_t i = 0; i < n; ++i) { const double t = i / sr; const double T = n / sr;
                    const double e = std::sin (M_PI * t / T);
                    put (i, 1.2f * hp.process (lp.process (nd (rng))) * (float) (e * e)); }
                break; }
            default: break;
        }
    }

    static double lengthOf (SoundType t)
    {
        switch (t)
        {
            case SoundType::LowHit:   return 0.5;
            case SoundType::MidHit:   return 0.45;
            case SoundType::HighHit:  return 0.15;
            case SoundType::Click:    return 0.03;
            case SoundType::TonalHit: return 0.8;
            case SoundType::Shaker:   return 0.35;
            case SoundType::Tone:     return 1.4;
            case SoundType::Texture:  return 2.5;
            default: return 0.3;
        }
    }

    MemorySource src;
    std::vector<TruthEvent> truth;

private:
    double sr;
    std::mt19937 rng;
    std::normal_distribution<float> nd { 0.f, 0.3f };
};

} // namespace test
