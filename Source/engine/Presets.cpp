#include "Presets.h"
#include <algorithm>

namespace ps
{
static const std::vector<PresetDef>& defs()
{
    static const std::vector<PresetDef> d {
#include "PresetData.inc"
    };
    return d;
}

Pattern buildPattern (const PresetDef& d)
{
    Pattern p;
    p.length16 = d.length16;
    for (auto& rd : d.rows)
    {
        auto& row = p.rows[(size_t) rd.pad];
        row.res = rd.res;
        row.loopLength = rd.loopLength;
        int hit = 0;
        const std::string s (rd.pattern);
        for (size_t i = 0; i < s.size(); ++i)
        {
            Step st;
            switch (s[i])
            {
                case 'X': st.velocity = 118; st.accent = true; break;
                case 'x': st.velocity = 96; break;
                case 'o': st.velocity = 46; break;
                case '?': st.velocity = 85; st.probability = 50; break;
                case 'R': st.velocity = 92; st.ratchet = 3; break;
                case 'r': st.velocity = 78; st.ratchet = 2; break;
                default: continue;
            }
            if (! rd.pitches.empty()) st.pitch = rd.pitches[(size_t) hit % rd.pitches.size()];
            if (! rd.slices.empty()) st.slice = rd.slices[(size_t) hit % rd.slices.size()];
            row.steps[(int) i] = st;
            ++hit;
        }
    }
    return p;
}

int densityClass (const Pattern& p)
{
    double ev = 0;
    for (int r = 0; r < kPads; ++r)
    {
        const auto& row = p.rows[(size_t) r];
        const int steps = p.stepCount (r);
        if (steps <= 0) continue;
        int hits = 0;
        for (auto& [i, s] : row.steps) hits += s.ratchet;
        ev += (double) hits * ((double) kTicksBar / resTicks (row.res)) / steps;
    }
    const int e = (int) (ev + 0.5);
    return e <= 2 ? 0 : e <= 5 ? 1 : e <= 8 ? 2 : e <= 12 ? 3 : e <= 20 ? 4 : 5;
}

const char* densityName (int d)
{
    static const char* n[] { "Near silent", "Ultra sparse", "Sparse", "Moderate", "Dense", "Very dense" };
    return n[std::clamp (d, 0, 5)];
}

const std::vector<Preset>& presets()
{
    static const std::vector<Preset> all = []
    {
        std::vector<Preset> v;
        for (auto& d : defs())
        {
            Preset p { d, buildPattern (d), 0 };
            p.pattern.preset = (int) v.size();
            p.density = densityClass (p.pattern);
            v.push_back (std::move (p));
        }
        return v;
    }();
    return all;
}

std::vector<std::string> presetFamilies()
{
    std::vector<std::string> f;
    for (auto& p : presets())
        if (std::find (f.begin(), f.end(), p.def.family) == f.end()) f.emplace_back (p.def.family);
    return f;
}

int findPreset (const std::string& name)
{
    auto& v = presets();
    for (size_t i = 0; i < v.size(); ++i)
        if (name == v[i].def.name) return (int) i;
    return -1;
}
} // namespace ps
