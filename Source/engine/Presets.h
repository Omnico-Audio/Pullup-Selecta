#pragma once
#include "Model.h"
#include <string>
#include <vector>

namespace ps
{
struct PresetRowDef
{
    int pad;
    const char* pattern; // X accent, x hit, o ghost, ? 50% chance, R ratchet x3, r ratchet x2, - rest
    Res res;
    int loopLength;
    std::vector<int> pitches; // cycled per hit
    std::vector<int> slices;  // cycled per hit
};

struct PresetDef
{
    const char* name;
    const char* family;
    const char* origin;
    const char* description;
    int bpm;
    double swing;
    const char* feel;
    int length16;
    std::vector<PresetRowDef> rows;
    const char* popularisedBy = ""; // who popularised the style, from the research notes in docs/PRESETS.md
    const char* keyRecord = "";     // one representative record, "Artist - Title (year)"
};

struct Preset
{
    PresetDef def;
    Pattern pattern;
    int density = 0;
};

/** All built-in pattern presets, in browser order. */
const std::vector<Preset>& presets();

/** Distinct family names, in browser order. */
std::vector<std::string> presetFamilies();

int findPreset (const std::string& name);

Pattern buildPattern (const PresetDef& d);
} // namespace ps
