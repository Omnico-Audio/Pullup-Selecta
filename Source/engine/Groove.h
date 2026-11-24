#pragma once
#include <array>
#include <string>
#include <vector>

namespace ps
{
/** A groove template: where the off 16th of each 8th lands (swing), plus a velocity shape per 16th of the beat. */
struct GrooveTemplate
{
    std::string name;
    double swing;                  // 0.5 = straight, 0.66 = heavy MPC swing
    std::array<double, 4> velocity; // multiplier per 16th within the beat
    std::array<double, 4> late;     // extra delay per 16th, as a fraction of a 16th
};

inline std::vector<GrooveTemplate> defaultGrooves()
{
    return {
        { "Straight",      0.50, { 1, 1, 1, 1 },          { 0, 0, 0, 0 } },
        { "MPC60 54%",     0.54, { 1, .90, 1, .90 },      { 0, 0, 0, 0 } },
        { "MPC60 58%",     0.58, { 1, .88, 1, .88 },      { 0, 0, 0, 0 } },
        { "MPC60 62%",     0.62, { 1, .86, 1, .86 },      { 0, 0, 0, 0 } },
        { "MPC60 66%",     0.66, { 1, .84, 1, .84 },      { 0, 0, 0, 0 } },
        { "SP-1200 style", 0.56, { 1, .80, .95, .85 },    { 0, 0, 0, 0 } },
        { "2-step light",  0.57, { 1, .82, .95, .88 },    { 0, 0, 0, 0 } },
        { "2-step heavy",  0.64, { 1, .75, .92, .80 },    { 0, 0, 0, 0 } },
        { "Speed garage",  0.55, { 1, .85, 1, .90 },      { 0, 0, 0, 0 } },
        { "Broken lilt",   0.60, { 1, .70, .90, .95 },    { 0, 0, 0, .08 } },
        { "Preset swing",  0.58, { 1, .86, .98, .88 },    { 0, 0, 0, 0 } },
    };
}

constexpr int kPresetSwingIndex = 10;

/**
    Swing as a time warp inside each 8th note: the first half of the 8th is stretched to
    `swing`, the second half squeezed into the rest. Works for any subdivision, triplets included.
    Returns the offset in ticks for a tick position, given the tick length of an 8th.
*/
inline double swingOffsetTicks (long long tickInPattern, double swing, int ticksPer8th)
{
    const double fr = (double) (tickInPattern % ticksPer8th) / ticksPer8th;
    const double w = fr < 0.5 ? fr / 0.5 * swing : swing + (fr - 0.5) / 0.5 * (1.0 - swing);
    return (w - fr) * ticksPer8th;
}
} // namespace ps
