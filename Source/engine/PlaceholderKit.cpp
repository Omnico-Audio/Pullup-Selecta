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
        { "kick", "Kick", 0 },   { "snare", "Snare", 0 },   { "rim", "Rim", 0 },      { "clap", "Clap", 0 },
        { "ch", "C.Hat", 1 },    { "oh", "O.Hat", 1 },      { "shaker", "Shaker", 1 }, { "perc1", "Perc 1", 1 },
        { "vox", "Vox", 2 },     { "chord", "Chord", 2 },   { "bass", "Bass", 3 },    { "sub", "Sub", 3 },
        { "kick2", "Kick 2", 0 },{ "snare2", "Snare 2", 0 },{ "perc2", "Perc 2", 1 }, { "riser", "Riser", 3 },
    };
    return s;
}

namespace
{
struct State { double p = 0, q = 0, x = 0, x2 = 0, y = 0; };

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

    if (key == "kick") return make (0.6, [&] (double t, State& s) { s.p += TAU * (48 + 102 * std::exp (-t * 28)) / SR; return std::tanh (1.6 * (std::sin (s.p) * std::exp (-t * 6) + nz() * std::exp (-t * 400) * 0.25)); });
    if (key == "snare") return make (0.35, [&] (double t, State& s) { return std::sin (TAU * 185 * t) * std::exp (-t * 22) * 0.55 + hp (s, nz()) * std::exp (-t * 14) * 0.5; });
    if (key == "rim") return make (0.08, [&] (double t, State&) { return (std::sin (TAU * 1700 * t) + 0.6 * std::sin (TAU * 820 * t)) * std::exp (-t * 90); });
    if (key == "clap") return make (0.4, [&] (double t, State& s) {
        double e = 0;
        for (double k : { 0.0, 0.011, 0.022 }) if (t >= k) e += std::exp (-(t - k) * 180);
        if (t >= 0.03) e += 0.6 * std::exp (-(t - 0.03) * 18);
        return hp (s, nz()) * e; });
    if (key == "ch") return make (0.12, [&] (double t, State& s) { return hat (t, s, 55); });
    if (key == "oh") return make (0.6, [&] (double t, State& s) { return hat (t, s, 6.5); });
    if (key == "shaker") return make (0.15, [&] (double t, State& s) { return hp (s, nz()) * (t < 0.015 ? t / 0.015 : std::exp (-(t - 0.015) * 30)); });
    if (key == "perc1") return make (0.15, [&] (double t, State&) { return std::sin (TAU * 880 * t) * std::exp (-t * 45) + 0.3 * std::sin (TAU * 1320 * t) * std::exp (-t * 60); });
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
    if (key == "snare2") return make (0.22, [&] (double t, State& s) { return std::sin (TAU * 230 * t) * std::exp (-t * 35) * 0.3 + hp (s, nz()) * std::exp (-t * 24) * 0.7; });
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
    p.decayMs = (pad == 11 || pad == 15) ? 2000.0f : pad == 8 ? 1600.0f : 600.0f;
    p.choke = (pad == 4 || pad == 5) ? 1 : 0;
    p.sliceOn = pad == 8;
    p.sliceCount = pad == 8 ? 4 : 8;
    return p;
}
} // namespace ps
