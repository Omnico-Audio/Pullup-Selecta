#pragma once
// Pullup Selecta — pattern model. Plain C++, no JUCE dependency.
#include <array>
#include <cstdint>
#include <map>
#include <string>

namespace ps
{
constexpr int kPads = 16;
constexpr int kSlots = 8;
constexpr int kPPQ = 840;          // ticks per quarter note: divisible by 2, 3, 5 and 7
constexpr int kTicks16 = kPPQ / 4; // 210 ticks per 16th
constexpr int kTicksBar = kTicks16 * 16;
constexpr int kMaxBars = 16;
constexpr int kMaxLength16 = kMaxBars * 16; // patterns up to 16 bars (1.16)

enum class Res : int { Q4, E8, E8T, S16, S16T, S16Q, S16S, T32, T32T, Count };

inline int resTicks (Res r)
{
    switch (r)
    {
        case Res::Q4:   return 840;
        case Res::E8:   return 420;
        case Res::E8T:  return 280;
        case Res::S16:  return 210;
        case Res::S16T: return 140;
        case Res::S16Q: return 168;
        case Res::S16S: return 120;
        case Res::T32:  return 105;
        case Res::T32T: return 70;
        case Res::Count:
        default:        return 210;
    }
}

inline const char* resLabel (Res r)
{
    switch (r)
    {
        case Res::Q4:   return "1/4";
        case Res::E8:   return "1/8";
        case Res::E8T:  return "1/8 triplet";
        case Res::S16:  return "1/16";
        case Res::S16T: return "1/16 triplet";
        case Res::S16Q: return "1/16 quintuplet";
        case Res::S16S: return "1/16 septuplet";
        case Res::T32:  return "1/32";
        case Res::T32T: return "1/32 triplet";
        case Res::Count:
        default:        return "1/16";
    }
}

enum class CondType : int { Always, AofB, Fill, NotFill, First, NotFirst };

struct Condition
{
    CondType type = CondType::Always;
    int a = 1, b = 1; // for AofB: plays when loop % b == a - 1

    bool passes (int64_t loop, bool fill) const
    {
        switch (type)
        {
            case CondType::Always:   return true;
            case CondType::AofB:     return b > 0 && (loop % b) == (a - 1);
            case CondType::Fill:     return fill;
            case CondType::NotFill:  return ! fill;
            case CondType::First:    return loop == 0;
            case CondType::NotFirst: return loop > 0;
        }
        return true;
    }
    bool isFillCondition() const { return type == CondType::Fill || type == CondType::NotFill; }
};

/** Pad parameters that can be locked to a single step (parameter locks). */
enum class LockParam : int { Tune, Start, Decay, Cutoff, Resonance, Drive, Count };

struct Step
{
    int velocity = 100;   // 1..127
    bool accent = false;
    int probability = 100; // 0..100
    int ratchet = 1;       // 1..8
    int pitch = 0;         // semitones, added to pad tune
    int gate = 100;        // percent of step, used when the pad is gated
    int nudgeMs = 0;       // -30..30
    int slice = -1;        // -1 = step order
    Condition cond;
    std::array<float, (size_t) LockParam::Count> locks {};
    uint32_t lockMask = 0;

    bool hasLock (LockParam p) const { return (lockMask >> (int) p) & 1u; }
    void setLock (LockParam p, float v) { locks[(size_t) p] = v; lockMask |= 1u << (int) p; }
    void clearLocks() { lockMask = 0; }
    bool hasDetail() const { return lockMask != 0 || probability < 100 || cond.type != CondType::Always || pitch != 0 || nudgeMs != 0 || slice >= 0; }
};

struct Row
{
    Res res = Res::S16;
    int loopLength = 0; // 0 = follow pattern length, else the row loops on its own
    std::map<int, Step> steps;
};

constexpr int kInitPreset = -2;

struct Pattern
{
    int length16 = 16; // pattern length in 16ths (1..kMaxLength16)
    std::array<Row, kPads> rows;
    int preset = -1;   // factory preset it was loaded from: index into presets(), -1 none, kInitPreset for Init
    std::string userPreset; // name of the user preset it was loaded from or saved as, empty if none

    int ticks() const { return length16 * kTicks16; }

    /** Number of steps a row has (its own loop length, or as many as fit in the pattern). */
    int stepCount (int r) const
    {
        const auto& row = rows[(size_t) r];
        return row.loopLength > 0 ? row.loopLength : ticks() / resTicks (row.res);
    }

    bool empty() const
    {
        for (auto& r : rows) if (! r.steps.empty()) return false;
        return true;
    }

    bool hasFillSteps() const
    {
        for (auto& r : rows)
            for (auto& [i, s] : r.steps)
                if (s.cond.isFillCondition()) return true;
        return false;
    }

    /** Changes a row's resolution and moves its steps to the nearest matching position. */
    void setResolution (int r, Res newRes)
    {
        auto& row = rows[(size_t) r];
        const int o = resTicks (row.res), n = resTicks (newRes);
        std::map<int, Step> moved;
        for (auto& [i, s] : row.steps)
        {
            const int ni = (int) ((double) i * o / n + 0.5);
            moved.emplace (ni, s);
        }
        row.res = newRes;
        row.steps = std::move (moved);
    }
};

/** Density class D0..D5: events per bar across all layers. */
int densityClass (const Pattern& p);
const char* densityName (int d);

} // namespace ps
