#include "Fills.h"
#include <cmath>

namespace ps
{
namespace
{
using namespace Pad;

/** `count` hits on `pad`, `step` 16ths apart from `from`, velocity ramping v0 -> v1. */
void roll (FillDef& f, int pad, double from, int count, double step, float v0, float v1, int pitch = 0)
{
    for (int i = 0; i < count; ++i)
    {
        const float v = count > 1 ? v0 + (v1 - v0) * (float) i / (float) (count - 1) : v1;
        f.hits.push_back ({ pad, from + i * step, v, pitch, 0 });
    }
}

void hit (FillDef& f, int pad, double at, float v, int nudgeMs = 0, int pitch = 0) { f.hits.push_back ({ pad, at, v, pitch, nudgeMs }); }
void mute (FillDef& f, int pad, double from, double to) { f.mutes.push_back ({ pad, from, to }); }
void crashOnDownbeat (FillDef& f) { hit (f, Crash, f.length, 118); }

FillDef make (const char* name, const char* style, const char* level, const char* desc, double length)
{
    FillDef f;
    f.name = name; f.style = style; f.level = level; f.description = desc; f.length = length;
    return f;
}

std::vector<FillDef> build()
{
    std::vector<FillDef> v;
    const char* G = "UK garage";
    const char* H = "House";
    const char* D = "Drum and bass";
    const double trip = 2.0 / 3.0; // a 16th-note triplet, in 16ths

    // ---------------- UK garage ----------------
    { auto f = make ("Single rim accent", G, "Simple", "One soft rim on the last 16th, pushed late into the downbeat.", 4);
      hit (f, Rim, 3, 70, 6); v.push_back (f); }
    { auto f = make ("Ghost clap pair", G, "Simple", "Two quiet claps fading in at the end of the bar.", 4);
      hit (f, Clap, 2, 45); hit (f, Clap, 3, 62); v.push_back (f); }
    { auto f = make ("Open hat swap", G, "Simple", "The last offbeat hat opens up for a subtle lift.", 4);
      mute (f, ClosedHat, 2, 4); hit (f, OpenHat, 2, 82); hit (f, ClosedHat, 3, 55); v.push_back (f); }
    { auto f = make ("Rim triplet push", G, "Medium", "Three quick rims into the downbeat: ta-ta-ta.", 4);
      roll (f, Rim, 1, 3, 1, 62, 86); v.push_back (f); }
    { auto f = make ("Chopped hat pair", G, "Medium", "Two tight hats on the 'and' and 'a' with a rim accent.", 4);
      mute (f, ClosedHat, 0, 4); hit (f, ClosedHat, 2, 92); hit (f, ClosedHat, 3, 70); hit (f, Rim, 1, 66); v.push_back (f); }
    { auto f = make ("Triplet rim stutter", G, "Medium", "Five rims in 16th triplets: the glitchy, stuttering garage roll.", 4);
      roll (f, Rim, 4 - 5 * trip, 5, trip, 68, 98); v.push_back (f); }
    { auto f = make ("Ghost snare and rim", G, "Medium", "A quiet ghost snare, then a rim: a two-part micro-fill.", 8);
      hit (f, Snare, 3, 42); hit (f, Rim, 7, 72); v.push_back (f); }
    { auto f = make ("Lift and crash", G, "Complex", "Open hats swell over the last bar under a rising filter, landing on a crash.", 16);
      roll (f, OpenHat, 0, 8, 2, 50, 105); f.sweepFromHz = 150; f.sweepToHz = 1500; crashOnDownbeat (f); v.push_back (f); }
    { auto f = make ("Multi-layer chop", G, "Complex", "Rim triplet, a dragged open hat and a chopped hat pair, all slightly off-grid.", 4);
      roll (f, Rim, 0, 3, 1, 60, 82); hit (f, OpenHat, 2, 86, 8); mute (f, ClosedHat, 2, 4);
      hit (f, ClosedHat, 3, 74, 4); hit (f, ClosedHat, 3.5, 58, -3); v.push_back (f); }
    { auto f = make ("Full bar deconstruction", G, "Complex", "Kick and snare drop out for the last beat, a rim roll and filter sweep take over, then a crash.", 16);
      mute (f, Kick, 12, 16); mute (f, Kick2, 12, 16); mute (f, Snare, 12, 16); mute (f, Clap, 12, 16);
      roll (f, Rim, 12, 8, 0.5, 60, 112); f.sweepFromHz = 200; f.sweepToHz = 1200; crashOnDownbeat (f); v.push_back (f); }

    // ---------------- House ----------------
    { auto f = make ("Single extra clap", H, "Simple", "One clap on the 'and' of 4, a few milliseconds late.", 4);
      hit (f, Clap, 2, 95, 4); v.push_back (f); }
    { auto f = make ("Open hat accent", H, "Simple", "An open hat on the 'and' of 4 with a slight drag.", 4);
      mute (f, ClosedHat, 2, 3); hit (f, OpenHat, 2, 90, 6); v.push_back (f); }
    { auto f = make ("Four 16th snares", H, "Simple", "Four snares on the last beat: the classic house fill.", 4);
      roll (f, Snare, 0, 4, 1, 80, 112); v.push_back (f); }
    { auto f = make ("Snare on every beat", H, "Medium", "Snare on all four beats for a bar.", 16);
      mute (f, Snare, 0, 16); roll (f, Snare, 0, 4, 4, 96, 104); v.push_back (f); }
    { auto f = make ("8th-note snares", H, "Medium", "Snare on every 8th, doubling the density.", 16);
      mute (f, Snare, 0, 16); roll (f, Snare, 0, 8, 2, 80, 110); v.push_back (f); }
    { auto f = make ("16th snare build", H, "Medium", "A snare on every 16th, climbing from soft to loud.", 16);
      mute (f, Snare, 0, 16); roll (f, Snare, 0, 16, 1, 60, 120); v.push_back (f); }
    { auto f = make ("Ghost snare and shaker", H, "Medium", "Syncopated ghost snares and rims over a loose shaker.", 16);
      const double gs[] { 3, 6, 10, 13 }; const float gv[] { 40, 62, 48, 70 }; const int gn[] { 6, 5, 8, 7 };
      for (int i = 0; i < 4; ++i) hit (f, i % 2 ? Rim : Snare, gs[i], gv[i], gn[i]);
      for (int i = 0; i < 16; ++i) hit (f, Shaker, i, i % 2 ? 58.f : 42.f, (i * 7) % 11 - 5);
      v.push_back (f); }
    { auto f = make ("8-bar snare build", H, "Complex", "Quarters, then 8ths, then 16ths over 8 bars, climbing in volume; the kick drops for the last beat.", 128);
      mute (f, Snare, 0, 128); mute (f, Clap, 96, 128);
      roll (f, Snare, 0, 16, 4, 60, 80); roll (f, Snare, 64, 16, 2, 80, 95); roll (f, Snare, 96, 16, 1, 90, 105); roll (f, Snare, 112, 16, 1, 60, 120);
      mute (f, Kick, 124, 128); mute (f, Kick2, 124, 128); crashOnDownbeat (f); v.push_back (f); }
    { auto f = make ("Filter roll", H, "Complex", "A 16th snare roll under a high-pass sweep from 200 Hz to 2 kHz, cut at the drop.", 16);
      mute (f, Snare, 0, 16); roll (f, Snare, 0, 16, 1, 64, 122); f.sweepFromHz = 200; f.sweepToHz = 2000;
      mute (f, Kick, 12, 16); crashOnDownbeat (f); v.push_back (f); }
    { auto f = make ("Full arrangement fill", H, "Complex", "Snare roll, open hat on the 'and' of 4, busy shaker and a crash on the downbeat.", 16);
      roll (f, Snare, 8, 8, 1, 70, 118); hit (f, OpenHat, 14, 88, 5);
      for (int i = 0; i < 16; ++i) hit (f, Shaker, i, i % 2 ? 62.f : 46.f);
      crashOnDownbeat (f); v.push_back (f); }

    // ---------------- Drum and bass ----------------
    { auto f = make ("Single snare accent", D, "Simple", "One extra snare on the 'and' of 4.", 4);
      hit (f, Snare, 2, 100); v.push_back (f); }
    { auto f = make ("Double tap", D, "Simple", "Two quick 16th snares before the next kick.", 4);
      hit (f, Snare, 2, 86); hit (f, Snare, 3, 102); v.push_back (f); }
    { auto f = make ("Four 16th roll", D, "Simple", "Four snares on the last beat.", 4);
      roll (f, Snare, 0, 4, 1, 82, 114); v.push_back (f); }
    { auto f = make ("Triplet snare roll", D, "Medium", "Six snares in 8th triplets across the last two beats: a rushing build.", 8);
      mute (f, Snare, 0, 8); roll (f, Snare, 0, 6, 4.0 / 3.0, 70, 116); v.push_back (f); }
    { auto f = make ("One-bar 16th roll", D, "Medium", "A full bar of 16th snares, accented in pairs like double strokes.", 16);
      mute (f, Snare, 0, 16);
      for (int i = 0; i < 16; ++i) hit (f, Snare, i, (i % 2 ? 70.f : 92.f) + i * 1.5f);
      v.push_back (f); }
    { auto f = make ("Tom descent", D, "Medium", "High tom, mid tom, floor tom, falling into a crash.", 8);
      roll (f, TomHi, 0, 2, 1, 96, 100); roll (f, TomHi, 2, 2, 1, 100, 104, -5);
      roll (f, TomLo, 4, 2, 1, 104, 108); roll (f, TomLo, 6, 2, 1, 108, 114, -5);
      crashOnDownbeat (f); v.push_back (f); }
    { auto f = make ("Amen chop", D, "Medium", "The snares re-sequenced into a new pattern for one bar.", 16);
      mute (f, Snare, 0, 16);
      const double at[] { 2, 5, 7, 10, 13, 15 }; const float vel[] { 92, 58, 104, 66, 112, 78 };
      for (int i = 0; i < 6; ++i) hit (f, Snare, at[i], vel[i]);
      v.push_back (f); }
    { auto f = make ("Multi-stage build", D, "Complex", "Eight bars doubling the rate: quarters, 8ths, 16ths, then 32nds, with a rising filter.", 128);
      mute (f, Snare, 0, 128);
      roll (f, Snare, 0, 8, 4, 50, 66); roll (f, Snare, 32, 16, 2, 66, 82); roll (f, Snare, 64, 32, 1, 82, 100); roll (f, Snare, 96, 64, 0.5, 100, 127);
      f.sweepFromHz = 100; f.sweepToHz = 2000; crashOnDownbeat (f); v.push_back (f); }
    { auto f = make ("Roll, toms and crash", D, "Complex", "A snare roll into a tom descent under a high-pass, landing on a crash.", 16);
      mute (f, Snare, 0, 16); roll (f, Snare, 0, 8, 1, 72, 104);
      roll (f, TomHi, 8, 2, 1, 100, 104); roll (f, TomHi, 10, 2, 1, 104, 108, -5); roll (f, TomLo, 12, 2, 1, 108, 112); roll (f, TomLo, 14, 2, 1, 112, 118, -5);
      f.sweepFromHz = 150; f.sweepToHz = 1200; crashOnDownbeat (f); v.push_back (f); }
    { auto f = make ("Full deconstruction", D, "Complex", "Everything strips back to a 16th snare roll over toms and a rising filter; the kick drops, then a crash brings it all back.", 16);
      for (int p : { Kick, Kick2, ClosedHat, OpenHat, Shaker, Ride, Snare }) mute (f, p, 0, 16);
      roll (f, Snare, 0, 16, 1, 58, 124); roll (f, TomLo, 8, 4, 2, 90, 110);
      f.sweepFromHz = 100; f.sweepToHz = 2000; crashOnDownbeat (f); v.push_back (f); }

    return v;
}
} // namespace

const std::vector<FillDef>& fills()
{
    static const std::vector<FillDef> f = build();
    return f;
}

std::vector<std::string> fillChoiceNames()
{
    std::vector<std::string> n { "Random: UK garage", "Random: house", "Random: drum and bass", "Random: any style", "Pattern's own Fill steps" };
    for (auto& f : fills()) n.push_back (f.style + " \xc2\xb7 " + f.level + " \xc2\xb7 " + f.name);
    return n;
}

const char* fillStyleForRandom (int choice)
{
    switch (choice)
    {
        case RandomGarage: return "UK garage";
        case RandomHouse:  return "House";
        case RandomDnB:    return "Drum and bass";
        default:           return nullptr;
    }
}
} // namespace ps
