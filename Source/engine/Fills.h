#pragma once
// Pullup Selecta — fill library. Plain C++, no JUCE dependency.
#include <string>
#include <vector>

namespace ps
{
/** Pad numbers in the drums-only kit. */
namespace Pad
{
enum : int { Kick, Snare, Rim, Clap, ClosedHat, OpenHat, Shaker, Block,
             Kick2, Snare2, TomHi, TomLo, Conga, Cowbell, Ride, Crash };
}

struct FillHit
{
    int pad;
    double at;       // position in 16ths from the start of the fill; at == length lands on the next downbeat
    float velocity;  // 1..127
    int pitch = 0;   // semitones
    int nudgeMs = 0; // positive = late
};

struct FillMute
{
    int pad;
    double from, to; // in 16ths from the start of the fill: the pattern's own hits on this pad are silenced
};

struct FillDef
{
    std::string name, style, level, description;
    double length = 4; // in 16ths; fills end on a bar line
    std::vector<FillHit> hits;
    std::vector<FillMute> mutes;
    float sweepFromHz = 0, sweepToHz = 0; // optional high-pass sweep on the whole kit
};

/** The built-in fills: UK garage, house and drum and bass, each simple, medium and complex. */
const std::vector<FillDef>& fills();

/** Fill choice list, as shown in the Fill menu: four random modes, the pattern's own Fill steps, then every fill. */
enum FillChoice : int { RandomGarage = 0, RandomHouse, RandomDnB, RandomAny, PatternFillSteps, FirstFill };
std::vector<std::string> fillChoiceNames();
const char* fillStyleForRandom (int choice); // nullptr = any style

/** "Auto fill" options: off, or a fill that ends every 4, 8 or 16 bars. */
inline int autoFillBars (int option) { static const int b[] { 0, 4, 8, 16 }; return option >= 0 && option < 4 ? b[option] : 0; }
} // namespace ps
