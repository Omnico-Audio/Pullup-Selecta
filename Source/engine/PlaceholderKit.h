#pragma once
#include "Sampler.h"
#include <string>
#include <vector>

namespace ps
{
struct PlaceholderSound
{
    const char* key;
    const char* name;
    int family;
};

/** The 16 synthesized stand-in sounds, in pad order, used until real samples are loaded. */
const std::vector<PlaceholderSound>& placeholderSounds();

/** Synthesizes one placeholder sound at 44.1 kHz. Returns an empty buffer for an unknown key. */
SampleData synthesizePlaceholder (const std::string& key);

/** Default pad parameters for the placeholder kit (names, families, decays, chokes, slicing). */
PadParams defaultPadParams (int pad);
} // namespace ps
