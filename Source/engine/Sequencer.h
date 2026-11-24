#pragma once
// Pullup Selecta — sample-accurate step sequencer. Plain C++, no JUCE dependency.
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
};

struct SeqSettings
{
    int groove = 2;              // index into the groove list
    double grooveAmount = 1.0;   // 0..1.5
    double humanize = 0.15;      // 0..1
    uint32_t seed = 1;
    double skip = 0;             // 0..1, morphs a 4x4 kick on pad 1 toward 2-step
    bool fill = false;
};

struct TriggerEvent
{
    int64_t sample = 0;     // absolute sample time
    int pad = 0;
    float velocity = 100;   // 1..127
    double stepSeconds = 0; // duration of one (ratcheted) step, for gated pads
    int stepIndex = 0;
    bool hasStep = false;   // false for auto-fill hits and live MIDI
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

    void process (const Transport& t, int numSamples, const std::array<PadFlags, kPads>& pads,
                  const SeqSettings& settings, std::vector<BlockEvent>& out);

    /** Step under the playhead per row, -1 when stopped. Safe to read from the UI thread. */
    std::array<std::atomic<int>, kPads> playhead;
    std::atomic<bool> running { false };

private:
    void scheduleTick (int64_t tick, double sampleTime, double samplesPerTick,
                       const std::array<PadFlags, kPads>& pads, const SeqSettings& s);
    void push (const TriggerEvent& e);
    void updatePlayheads (int64_t tick);

    std::array<Pattern, kSlots>* patterns = nullptr;
    std::vector<GrooveTemplate> grooveList;
    std::atomic<int> slot { 0 }, queued { -1 };

    double sr = 44100;
    int64_t sampleCounter = 0;
    int64_t nextTick = 0;
    int64_t patternStartTick = 0;
    double expectedTick = 0;
    bool wasRunning = false, lastFill = false, fillAuto = true;
    uint32_t probState = 0x9E3779B9u;

    std::vector<TriggerEvent> queue; // sorted by sample time
};

/** Deterministic hash-based random in [0,1), matching the prototype's mulberry32. */
double hashRandom (uint32_t seed);
} // namespace ps
