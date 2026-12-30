// Synthesized placeholder kit, ported from the Phase 0 prototype.
#include "PlaceholderKit.h"
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <functional>

namespace ps
{
static constexpr double SR = 44100, TAU = 6.283185307179586;

const std::vector<PlaceholderSound>& placeholderSounds()
{
    static const std::vector<PlaceholderSound> s {
        { "kick", "Kick", 0 },     { "snare", "Snare", 0 },   { "rim", "Rim", 0 },        { "clap", "Clap", 0 },
        { "ch", "C.Hat", 1 },      { "oh", "O.Hat", 1 },      { "shaker", "Shaker", 2 },   { "perc1", "Block", 2 },
        { "kick2", "Kick 2", 0 },  { "snare2", "Snare 2", 0 },{ "tomhi", "Tom Hi", 3 },   { "tomlo", "Tom Lo", 3 },
        { "perc2", "Conga", 2 },   { "cowbell", "Cowbell", 2 },{ "ride", "Ride", 1 },     { "crash", "Crash", 1 },
    };
    return s;
}

namespace
{
struct State
{
    double p = 0, q = 0, x = 0, x2 = 0, y = 0;
    double lp = 0, bp = 0, lp2 = 0, bp2 = 0, lp3 = 0, bp3 = 0, lp4 = 0, bp4 = 0; // state-variable filters
};

// Chamberlin state-variable band-pass (stable well below SR/6): returns the band-passed sample
double bandPass (double& lp, double& bp, double x, double fc, double q)
{
    const double f = 2 * std::sin (3.141592653589793 * fc / 44100.0);
    const double hpv = x - lp - bp / q;
    bp += f * hpv;
    lp += f * bp;
    return bp;
}

struct Noise
{
    uint32_t a = 7;
    double next()
    {
        a += 0x6D2B79F5u;
        uint32_t t = a;
        t = (t ^ (t >> 15)) * (t | 1u);
        t ^= t + (t ^ (t >> 7)) * (t | 61u);
        return ((double) (t ^ (t >> 14)) / 4294967296.0) * 2 - 1;
    }
};

SampleData make (double sec, const std::function<double (double, State&)>& fn)
{
    SampleData d;
    d.sampleRate = SR;
    const int n = (int) (sec * SR);
    d.left.resize ((size_t) n);
    State s;
    double pk = 0;
    for (int i = 0; i < n; ++i)
    {
        const double v = fn (i / SR, s);
        d.left[(size_t) i] = (float) v;
        pk = std::max (pk, std::abs (v));
    }
    const double g = pk > 0 ? 0.9 / pk : 1;
    for (auto& x : d.left) x = (float) (x * g);
    return d;
}

double hp (State& s, double x) { const double y = x - s.x; s.x = x; return y; }

double metal (double t)
{
    static const double mf[] { 205.3, 304.4, 369.6, 522.7, 540, 800 };
    double m = 0;
    for (double f : mf) m += std::sin (TAU * f * 2.3 * t) > 0 ? 1 : -1;
    return m / 6;
}
} // namespace

SampleData synthesizePlaceholder (const std::string& key)
{
    Noise R;
    auto nz = [&R] { return R.next(); };
    auto hat = [&] (double t, State& s, double dk)
    {
        const double x = hp (s, metal (t) * 0.6 + nz() * 0.4);
        const double y = x - s.x2;
        s.x2 = x;
        return y * std::exp (-t * dk);
    };

    // Kick: a 52 Hz body with a fast pitch drop, a short band-passed click and warm saturation (1.17: more weight)
    if (key == "kick") return make (0.7, [&] (double t, State& s) {
        s.p += TAU * (52 + 118 * std::exp (-t * 34) + 40 * std::exp (-t * 220)) / SR;
        const double body = std::sin (s.p) * (std::exp (-t * 5.2) * 0.85 + std::exp (-t * 30) * 0.15);
        const double click = bandPass (s.lp, s.bp, nz(), 3200, 0.8) * std::exp (-t * 600) * 0.9;
        return std::tanh (2.1 * (body + click)) * std::min (1.0, t / 0.0008); });
    // Snare: two body modes (180 and 330 Hz), a band-passed crack and a noise tail around 2-7 kHz (1.17: no longer thin and hissy)
    if (key == "snare") return make (0.38, [&] (double t, State& s) {
        s.p += TAU * (180 + 25 * std::exp (-t * 60)) / SR;
        const double body = std::sin (s.p) * std::exp (-t * 26) * 0.6 + std::sin (TAU * 330 * t) * std::exp (-t * 38) * 0.32;
        const double n = nz();
        // Two band-passes in a row (12 dB per octave each side) keep the noise around 2-5 kHz instead of hiss
        const double tail = bandPass (s.lp3, s.bp3, bandPass (s.lp, s.bp, n, 3300, 1.1), 3300, 1.1) * std::exp (-t * 15) * 1.6;
        const double crack = bandPass (s.lp4, s.bp4, bandPass (s.lp2, s.bp2, n, 1800, 1.3), 1800, 1.3) * std::exp (-t * 140) * 1.4;
        return std::tanh (1.4 * (body + tail + crack)) * std::min (1.0, t / 0.0005); });
    if (key == "rim") return make (0.08, [&] (double t, State&) { return (std::sin (TAU * 1700 * t) + 0.6 * std::sin (TAU * 820 * t)) * std::exp (-t * 90); });
    // Clap: three quick hand bursts and a short room tail, band-passed around 1.1-2.6 kHz like a real clap (1.17)
    if (key == "clap") return make (0.42, [&] (double t, State& s) {
        double e = 0;
        for (double k : { 0.0, 0.009, 0.019 }) if (t >= k) e += std::exp (-(t - k) * 220);
        if (t >= 0.028) e += 0.7 * std::exp (-(t - 0.028) * 16);
        const double n = nz();
        const double x = bandPass (s.lp3, s.bp3, bandPass (s.lp, s.bp, n, 1350, 1.2), 1350, 1.2) * 1.3
                       + bandPass (s.lp4, s.bp4, bandPass (s.lp2, s.bp2, n, 2500, 1.5), 2500, 1.5) * 0.7;
        return std::tanh (1.3 * x * e); });
    if (key == "ch") return make (0.12, [&] (double t, State& s) { return hat (t, s, 55); });
    if (key == "oh") return make (0.6, [&] (double t, State& s) { return hat (t, s, 6.5); });
    // Shaker: band-passed around 6.5 kHz with a soft swell (1.17: less harsh)
    if (key == "shaker") return make (0.15, [&] (double t, State& s) { return bandPass (s.lp, s.bp, nz(), 6500, 0.9) * (t < 0.015 ? t / 0.015 : std::exp (-(t - 0.015) * 30)); });
    if (key == "perc1") return make (0.15, [&] (double t, State&) { return std::sin (TAU * 880 * t) * std::exp (-t * 45) + 0.3 * std::sin (TAU * 1320 * t) * std::exp (-t * 60); });
    if (key == "tomhi") return make (0.6, [&] (double t, State& s) { s.p += TAU * (165 + 70 * std::exp (-t * 18)) / SR; return std::sin (s.p) * std::exp (-t * 7) + hp (s, nz()) * std::exp (-t * 120) * 0.15; });
    if (key == "tomlo") return make (0.8, [&] (double t, State& s) { s.p += TAU * (95 + 50 * std::exp (-t * 15)) / SR; return std::sin (s.p) * std::exp (-t * 5.5) + hp (s, nz()) * std::exp (-t * 120) * 0.12; });
    if (key == "cowbell") return make (0.4, [&] (double t, State& s) {
        const double sq = (std::sin (TAU * 540 * t) > 0 ? 1 : -1) + (std::sin (TAU * 800 * t) > 0 ? 1 : -1);
        s.y += (1 - std::exp (-TAU * 3000 / SR)) * (sq - s.y);
        return hp (s, s.y) * (std::exp (-t * 30) * 0.6 + std::exp (-t * 7) * 0.4); });
    if (key == "ride") return make (1.6, [&] (double t, State& s) {
        double m = 0;
        for (double f : { 410.0, 593.0, 787.0, 1093.0, 1471.0, 2213.0 }) m += std::sin (TAU * f * 3.1 * t + std::sin (TAU * f * 0.7 * t));
        const double x = hp (s, m / 6 * 0.7 + nz() * 0.3);
        return x * (std::exp (-t * 2.2) * 0.8 + std::exp (-t * 40) * 0.6); });
    if (key == "crash") return make (2.2, [&] (double t, State& s) {
        const double x = hp (s, metal (t * 1.6) * 0.5 + nz() * 0.5);
        const double y = x - s.x2;
        s.x2 = x;
        return y * (std::exp (-t * 1.6) * 0.9 + std::exp (-t * 30) * 0.4) * std::min (1.0, t / 0.002); });
    // Older placeholder sounds, kept so projects saved before the drums-only kit still load.
    if (key == "vox") return make (1.6, [&] (double t, State& s) {
        static const double notes[] { 330, 392, 440, 392 };
        const int ni = std::min (3, (int) (t / 0.4));
        const double lt = t - ni * 0.4, f0 = notes[ni] * (1 + 0.006 * std::sin (TAU * 5.5 * t));
        s.p += f0 / SR;
        double y = 0;
        for (int k = 1; k <= 24; ++k)
        {
            const double fk = k * f0;
            const double a = std::exp (-std::pow ((fk - 700) / 200, 2)) + 0.7 * std::exp (-std::pow ((fk - 1220) / 220, 2))
                           + 0.25 * std::exp (-std::pow ((fk - 2600) / 300, 2)) + 0.02 / k;
            y += a * std::sin (TAU * k * s.p);
        }
        return y * std::max (0.0, std::min ({ 1.0, lt / 0.02, (0.4 - lt) / 0.06 })); });
    if (key == "chord") return make (0.7, [&] (double t, State&) {
        double y = 0;
        for (double f : { 220.0, 261.63, 329.63, 392.0 }) y += std::sin (TAU * f * t) + 0.5 * std::sin (TAU * 2 * f * t) + 0.25 * std::sin (TAU * 3 * f * t);
        return y * std::min (1.0, t / 0.005) * std::exp (-t * 5); });
    if (key == "bass") return make (0.7, [&] (double t, State& s) {
        s.p += 55 / SR; s.q += 55.4 / SR;
        const double saw = std::fmod (s.p, 1.0) * 2 - 1 + std::fmod (s.q, 1.0) * 2 - 1, fc = 150 + 2000 * std::exp (-t * 12);
        s.y += (1 - std::exp (-TAU * fc / SR)) * (saw - s.y);
        return std::tanh (1.5 * s.y) * std::min (1.0, t / 0.003) * std::exp (-t * 4); });
    if (key == "sub") return make (1.0, [&] (double t, State&) { return std::sin (TAU * 55 * t) * std::min (1.0, t / 0.005) * std::exp (-t * 2.5); });
    if (key == "kick2") return make (0.35, [&] (double t, State& s) { s.p += TAU * (55 + 95 * std::exp (-t * 38)) / SR; return std::tanh (3 * std::sin (s.p) * std::exp (-t * 11)); });
    // Snare 2: a tighter, brighter garage snare (1.17)
    if (key == "snare2") return make (0.24, [&] (double t, State& s) {
        const double body = std::sin (TAU * 235 * t) * std::exp (-t * 40) * 0.45 + std::sin (TAU * 410 * t) * std::exp (-t * 55) * 0.2;
        const double tail = bandPass (s.lp3, s.bp3, bandPass (s.lp, s.bp, nz(), 3600, 1.0), 3600, 1.0) * std::exp (-t * 24) * 1.5;
        return std::tanh (1.5 * (body + tail)) * std::min (1.0, t / 0.0005); });
    if (key == "perc2") return make (0.4, [&] (double t, State& s) { s.p += TAU * (220 + 60 * std::exp (-t * 40)) / SR; return std::sin (s.p) * std::exp (-t * 12); });
    if (key == "riser") return make (2.0, [&] (double t, State& s) {
        const double fc = 200 * std::pow (40, t / 2);
        s.y += (1 - std::exp (-TAU * fc / SR)) * (nz() - s.y);
        s.p += TAU * 200 * std::pow (8, t / 2) / SR;
        return (s.y * 3 + 0.3 * std::sin (s.p)) * (t / 2); });
    return {};
}

PadParams defaultPadParams (int pad)
{
    PadParams p;
    const auto& s = placeholderSounds()[(size_t) pad];
    p.name = s.name;
    p.family = s.family;
    switch (pad)
    {
        case 14: p.decayMs = 1800.0f; break;            // ride
        case 15: p.decayMs = 2400.0f; break;            // crash
        case 10: case 11: p.decayMs = 900.0f; break;    // toms
        default: p.decayMs = 600.0f; break;
    }
    p.choke = (pad == 4 || pad == 5) ? 1 : 0;
    // Balanced so the built-in kit sits like a mix: kick and snare up front, hats and shakers well below (1.17)
    static constexpr float level[kPads] { 0.95f, 0.85f, 0.55f, 0.75f, 0.42f, 0.40f, 0.30f, 0.50f,
                                          0.90f, 0.80f, 0.62f, 0.66f, 0.55f, 0.45f, 0.36f, 0.40f };
    p.level = level[pad];
    return p;
}
} // namespace ps
