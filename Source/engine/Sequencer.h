#pragma once
// Pullup Selecta — sample-accurate step sequencer. Plain C++, no JUCE dependency.
#include "Fills.h"
#include "Groove.h"
#include "Model.h"
#include <array>
#include <atomic>
#include <cstdint>
#include <vector>

namespace ps
{
struct Transport
{
    bool playing = false;
    double ppqPosition = 0; // quarter notes since song start
    double bpm = 120;
};

/** What the sequencer needs to know about each pad. */
struct PadFlags
{
    bool mute = false, solo = false, followGroove = true;
    float accentBoost = 0.25f;
    int feel = 4;          // timing feel lane: Feel::Kick, Snare, Hat, Shaker, Perc
};

/** Timing-feel lanes (Nodal research 04, section 4.2): how much correlated drift each kind of sound gets. */
namespace Feel { enum : int { Kick, Snare, Hat, Shaker, Perc }; }

/** Voss-McCartney pink (1/f) noise, about unit variance, advanced once per event. Real-time safe. */
struct PinkNoise
{
    double rows[8] {};
    double sum = 0;
    uint32_t counter = 0, rng = 1;
    void reset (uint32_t seed);
    double next();
private:
    double white();
};

/** Swing as a fraction of the 8th (0.5 straight) capped by tempo so the short 16th stays at least
    3/4 of a straight one: about 66% below 100 BPM, 62.5% at 120, 58% from 135 (research 04, section 5). */
double tempoSwingCap (double bpm);

struct SeqSettings
{
    int groove = 2;              // index into the groove list
    double grooveAmount = 1.0;   // 0..1.5
    double humanize = 0.15;      // 0..1
    uint32_t seed = 1;
    double skip = 0;             // 0..1, morphs a 4x4 kick on pad 1 toward 2-step
    bool fillArm = false;        // rising edge arms a fill that ends on the next bar line
    int fillChoice = 0;          // FillChoice: random style, the pattern's own Fill steps, or a specific fill
    int autoFillEvery = 0;       // 0 = off, else a fill ends every N bars
};

/** Song mode: a chain of patterns, each played a number of times, looping at the end (1.16). */
struct SongEntry { int slot = 0; int repeats = 1; };
struct Song
{
    static constexpr int kMax = 32;
    bool on = false;
    int count = 0;
    std::array<SongEntry, kMax> entries {};
    bool active() const { return on && count > 0; }
    bool operator== (const Song& o) const
    {
        if (on != o.on || count != o.count) return false;
        for (int i = 0; i < count; ++i) if (entries[(size_t) i].slot != o.entries[(size_t) i].slot || entries[(size_t) i].repeats != o.entries[(size_t) i].repeats) return false;
        return true;
    }
};

struct TriggerEvent
{
    int64_t sample = 0;     // absolute sample time
    int pad = 0;
    float velocity = 100;   // 1..127
    double stepSeconds = 0; // duration of one (ratcheted) step, for gated pads
    int stepIndex = 0;
    bool hasStep = false;   // false for live MIDI
    Step step;
};

struct BlockEvent
{
    int offset;
    TriggerEvent ev;
};

class Sequencer
{
public:
    Sequencer();

    void prepare (double sampleRate);
    void reset();

    /** Patterns are owned by the caller; the sequencer reads them under the caller's lock. */
    void setPatterns (std::array<Pattern, kSlots>* p) { patterns = p; }

    int currentSlot() const { return slot.load(); }
    int queuedSlot() const { return queued.load(); }
    /** Switch now when stopped, or at the end of the current pattern while playing. */
    void selectSlot (int s, bool immediate);

    std::vector<GrooveTemplate>& grooves() { return grooveList; }

    /** Song chain. Set under the caller's model lock; playback realigns to the song position on the next block. */
    void setSong (const Song& s) { if (! (s == song)) { song = s; songChanged = true; } }
    const Song& getSong() const { return song; }
    std::atomic<int> songEntry { -1 };   // entry under the playhead, -1 when not in song mode or stopped
    std::atomic<int> songRepeat { 0 };   // which pass of that entry (0-based)
    /** Length of one pass through the song in ticks (0 if empty). */
    int64_t songTicks() const;

    void process (const Transport& t, int numSamples, const std::array<PadFlags, kPads>& pads,
                  const SeqSettings& settings, std::vector<BlockEvent>& out);

    /** Step under the playhead per row, -1 when stopped. Safe to read from the UI thread. */
    std::array<std::atomic<int>, kPads> playhead;
    std::atomic<bool> running { false };
    std::atomic<bool> fillArmed { false }, fillPlaying { false };
    std::atomic<int> playingBar { -1 };       // bar of the pattern under the playhead, -1 when stopped
    std::atomic<int> lastFillIndex { -1 };    // index into fills() of the fill playing or last played
    std::atomic<float> busHighPassHz { 0 };   // high-pass sweep for the kit bus, 0 = off

private:
    void scheduleTick (int64_t tick, double sampleTime, double samplesPerTick,
                       const std::array<PadFlags, kPads>& pads, const SeqSettings& s);
    void push (const TriggerEvent& e);
    void updatePlayheads (int64_t tick);
    int pickFill (int choice, double maxLength, uint32_t key); // key: seed and bar, so the same position picks the same fill
    void startFill (int fillIndex, int64_t startTick, int64_t endTick);

    struct ActiveFill
    {
        int index = -1;       // into fills(), or -1 for "the pattern's own Fill steps" only
        int64_t start = 0, end = 0;
        bool scheduled = false;
    } fill;
    int autoPick = -2;        // fill chosen for the current auto phrase (-2 = not chosen yet)

    std::array<Pattern, kSlots>* patterns = nullptr;
    std::vector<GrooveTemplate> grooveList;
    std::atomic<int> slot { 0 }, queued { -1 };

    double sr = 44100;
    int64_t sampleCounter = 0;
    int64_t nextTick = 0;
    int64_t patternStartTick = 0;
    double expectedTick = 0;
    bool wasRunning = false, lastArm = false;
    double curBpm = 120;
    Song song;
    bool songChanged = false;
    int songIndex = 0;
    void alignSong (int64_t tick);
    std::array<PinkNoise, kPads> driftT, driftV; // per-lane timing and velocity drift
    PinkNoise hand;                              // shared by hats and shakers: one "hand"
    double handValue = 0;
    int64_t lastHandTick = -1;
    void resetDrift (uint32_t seed, int64_t phrase);

    std::vector<TriggerEvent> queue; // sorted by sample time
};

/** Deterministic hash-based random in [0,1), matching the prototype's mulberry32. */
double hashRandom (uint32_t seed);
} // namespace ps
