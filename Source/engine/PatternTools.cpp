#include "PatternTools.h"
#include "Fills.h"
#include <algorithm>
#include <cmath>
#include <vector>

namespace ps
{
static bool sameStep (const Step& a, const Step& b)
{
    if (a.velocity != b.velocity || a.accent != b.accent || a.probability != b.probability || a.ratchet != b.ratchet
        || a.pitch != b.pitch || a.gate != b.gate || a.nudgeMs != b.nudgeMs || a.slice != b.slice
        || a.cond.type != b.cond.type || a.cond.a != b.cond.a || a.cond.b != b.cond.b || a.lockMask != b.lockMask)
        return false;
    for (size_t i = 0; i < a.locks.size(); ++i)
        if (((a.lockMask >> i) & 1u) && a.locks[i] != b.locks[i]) return false;
    return true;
}

bool samePattern (const Pattern& a, const Pattern& b)
{
    if (a.length16 != b.length16) return false;
    for (int r = 0; r < kPads; ++r)
    {
        const auto& x = a.rows[(size_t) r];
        const auto& y = b.rows[(size_t) r];
        if (x.res != y.res || x.loopLength != y.loopLength || x.steps.size() != y.steps.size()) return false;
        // Only steps the row can actually play count.
        const int n = a.stepCount (r);
        for (auto& [i, s] : x.steps)
        {
            auto it = y.steps.find (i);
            if (it == y.steps.end()) { if (i < n) return false; continue; }
            if (i < n && ! sameStep (s, it->second)) return false;
        }
    }
    return true;
}

void extendPattern (Pattern& p, int newLength16)
{
    newLength16 = std::clamp (newLength16, 1, kMaxLength16);
    if (newLength16 <= p.length16) { p.length16 = newLength16; return; }
    Pattern before = p;
    p.length16 = newLength16;
    for (int r = 0; r < kPads; ++r)
    {
        auto& row = p.rows[(size_t) r];
        if (row.loopLength > 0) continue; // rows with their own loop already repeat
        const int oldN = before.stepCount (r), newN = p.stepCount (r);
        if (oldN <= 0) continue;
        for (int i = oldN; i < newN; ++i)
        {
            row.steps.erase (i);
            if (auto it = before.rows[(size_t) r].steps.find (i % oldN); it != before.rows[(size_t) r].steps.end())
                row.steps[i] = it->second;
        }
    }
}

/** Position of a step in 16ths from the start of its bar. */
static double pos16 (const Pattern& p, int pad, int idx)
{
    const double t = (double) idx * resTicks (p.rows[(size_t) pad].res) / kTicks16;
    return std::fmod (t, 16.0);
}

bool isAnchor (const Pattern& p, int pad, int idx, const Step& s)
{
    if (s.accent) return true;
    const double q = pos16 (p, pad, idx);
    const bool onBeat = std::abs (q - std::round (q)) < 1e-6 && ((int) std::round (q)) % 4 == 0;
    if ((pad == Pad::Kick || pad == Pad::Kick2) && onBeat) return true;
    const bool backbeat = onBeat && (((int) std::round (q)) == 4 || ((int) std::round (q)) == 12);
    if ((pad == Pad::Snare || pad == Pad::Clap || pad == Pad::Snare2) && backbeat) return true;
    return false;
}

namespace
{
struct Rng
{
    uint32_t s;
    explicit Rng (uint32_t seed) : s (seed ? seed : 0x9E3779B9u) {}
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    int range (int lo, int hi) { return lo + (int) (next() % (uint32_t) (hi - lo + 1)); }
    bool chance (int percent) { return (int) (next() % 100u) < percent; }
};

// Pads whose hits Mutate may move, thin out or add to: hats, cymbals, percussion, rim and ghost snare.
bool isTexturePad (int pad)
{
    switch (pad)
    {
        case Pad::Rim: case Pad::ClosedHat: case Pad::OpenHat: case Pad::Shaker: case Pad::Block:
        case Pad::Snare2: case Pad::Conga: case Pad::Cowbell: case Pad::Ride: return true;
        default: return false;
    }
}

struct Hit { int pad, idx; };

std::vector<Hit> hits (const Pattern& p, bool texturesOnly, bool skipAnchors, uint32_t locked)
{
    std::vector<Hit> v;
    for (int r = 0; r < kPads; ++r)
    {
        if ((locked >> r) & 1u) continue; // locked lanes never change
        if (texturesOnly && ! isTexturePad (r)) continue;
        const int n = p.stepCount (r);
        for (auto& [i, s] : p.rows[(size_t) r].steps)
            if (i < n && ! (skipAnchors && isAnchor (p, r, i, s))) v.push_back ({ r, i });
    }
    return v;
}
} // namespace

int mutatePattern (Pattern& p, uint32_t seed, uint32_t lockedPads)
{
    Rng rng (seed * 2654435761u + 0x5bd1e995u);
    const int wanted = rng.range (3, 5);
    int done = 0;

    for (int attempt = 0; attempt < 60 && done < wanted; ++attempt)
    {
        const int op = rng.range (0, 12); // weighted: velocity 0-2, ghost 3-5, chance 6-7, shift 8-9, thin 10, ratchet 11, kick 12
        if (op <= 2) // nudge a velocity
        {
            auto v = hits (p, false, true, lockedPads);
            if (v.empty()) continue;
            auto& h = v[(size_t) rng.range (0, (int) v.size() - 1)];
            auto& s = p.rows[(size_t) h.pad].steps[h.idx];
            const int d = rng.range (6, 14) * (rng.chance (50) ? 1 : -1);
            s.velocity = std::clamp (s.velocity + d, 30, 118);
            ++done;
        }
        else if (op <= 5) // add a ghost next to an existing texture hit
        {
            auto v = hits (p, true, false, lockedPads);
            if (v.empty()) continue;
            const auto& h = v[(size_t) rng.range (0, (int) v.size() - 1)];
            const int target = h.idx + (rng.chance (50) ? 1 : -1);
            auto& row = p.rows[(size_t) h.pad];
            if (target < 0 || target >= p.stepCount (h.pad) || row.steps.count (target)) continue;
            Step g;
            g.velocity = rng.range (36, 54);
            row.steps[target] = g;
            ++done;
        }
        else if (op <= 7) // give a texture hit a chance to drop out
        {
            auto v = hits (p, true, true, lockedPads);
            if (v.empty()) continue;
            const auto& h = v[(size_t) rng.range (0, (int) v.size() - 1)];
            auto& st = p.rows[(size_t) h.pad].steps[h.idx];
            if (st.probability < 100) continue;
            st.probability = rng.range (65, 85);
            ++done;
        }
        else if (op <= 9) // move a texture hit by one step
        {
            auto v = hits (p, true, true, lockedPads);
            if (v.empty()) continue;
            const auto& h = v[(size_t) rng.range (0, (int) v.size() - 1)];
            auto& row = p.rows[(size_t) h.pad];
            const int target = h.idx + (rng.chance (50) ? 1 : -1);
            if (target < 0 || target >= p.stepCount (h.pad) || row.steps.count (target)) continue;
            Step moved = row.steps[h.idx];
            if (isAnchor (p, h.pad, target, moved)) continue;
            row.steps.erase (h.idx);
            row.steps[target] = moved;
            ++done;
        }
        else if (op == 10) // thin out a busy texture row
        {
            auto v = hits (p, true, true, lockedPads);
            if (v.empty()) continue;
            const auto& h = v[(size_t) rng.range (0, (int) v.size() - 1)];
            if (p.rows[(size_t) h.pad].steps.size() < 5) continue; // only rows with plenty going on
            p.rows[(size_t) h.pad].steps.erase (h.idx);
            ++done;
        }
        else if (op == 11) // a small roll on a hat
        {
            auto v = hits (p, true, true, lockedPads);
            std::vector<Hit> hats;
            for (auto& h : v) if (h.pad == Pad::ClosedHat || h.pad == Pad::Shaker) hats.push_back (h);
            if (hats.empty()) continue;
            const auto& h = hats[(size_t) rng.range (0, (int) hats.size() - 1)];
            auto& st = p.rows[(size_t) h.pad].steps[h.idx];
            if (st.ratchet > 1) continue;
            st.ratchet = 2;
            ++done;
        }
        else // move an off-beat kick by one 16th (rare: kicks define the style)
        {
            if (! rng.chance (40)) continue;
            if ((lockedPads >> Pad::Kick) & 1u) continue;
            auto& row = p.rows[Pad::Kick];
            std::vector<int> offbeat;
            for (auto& [i, s] : row.steps)
                if (i < p.stepCount (Pad::Kick) && ! isAnchor (p, Pad::Kick, i, s)) offbeat.push_back (i);
            if (offbeat.empty()) continue;
            const int i = offbeat[(size_t) rng.range (0, (int) offbeat.size() - 1)];
            const int target = i + (rng.chance (50) ? 1 : -1);
            if (target < 0 || target >= p.stepCount (Pad::Kick) || row.steps.count (target)) continue;
            Step moved = row.steps[i];
            if (isAnchor (p, Pad::Kick, target, moved)) continue; // never create a new on-beat kick
            row.steps.erase (i);
            row.steps[target] = moved;
            ++done;
        }
    }
    return done;
}
} // namespace ps
