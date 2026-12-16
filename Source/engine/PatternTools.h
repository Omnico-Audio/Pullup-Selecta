#pragma once
// Pullup Selecta — pattern editing tools: compare, extend, mutate. Plain C++, no JUCE dependency.
#include "Model.h"
#include <cstdint>

namespace ps
{
/** True when two patterns would play identically (length, resolutions, loop lengths and every step). */
bool samePattern (const Pattern& a, const Pattern& b);

/** Changes the pattern length. When it grows, the new bars repeat the existing beat instead of starting empty. */
void extendPattern (Pattern& p, int newLength16);

/**
    Modestly varies a beat: nudges velocities, adds or moves ghost notes, adds chance and the odd ratchet
    on hats and percussion, and very occasionally moves an off-beat kick. The beat's anchors never change:
    kicks on the beat (1, 2, 3, 4), the snare and clap backbeat (2 and 4), and every accented hit.
    Returns the number of changes made (3 to 5).
*/
int mutatePattern (Pattern& p, uint32_t seed, uint32_t lockedPads = 0); // lockedPads: bit per pad that must not change

/** True when a hit is one of the beat's anchors, which Mutate leaves alone. */
bool isAnchor (const Pattern& p, int pad, int stepIndex, const Step& s);
} // namespace ps
