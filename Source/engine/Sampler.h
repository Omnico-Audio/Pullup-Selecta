#pragma once
// Pullup Selecta — 16-pad sampler voice engine. Plain C++, no JUCE dependency.
#include "Model.h"
#include "Sequencer.h"
#include <array>
#include <atomic>
#include <memory>
#include <string>
#include <vector>

namespace ps
{
struct SampleData
{
    std::vector<float> left, right; // right is empty for mono
    double sampleRate = 44100;
    int frames() const { return (int) left.size(); }
    bool stereo() const { return ! right.empty(); }
    double seconds() const { return frames() / sampleRate; }
};

enum class Vintage : int { Off, MPC60, SP1200, S950 };
enum class FilterType : int { LowPass, HighPass, BandPass };

struct PadParams
{
    std::string name;
    int family = 0;        // 0 kicks and snares, 1 hats and cymbals, 2 hand percussion, 3 toms
    float tune = 0;        // semitones
    float start = 0, end = 1;
    bool reverse = false;
    bool gated = false;
    float attackMs = 1, decayMs = 600;
    FilterType filter = FilterType::LowPass;
    float cutoff = 20000, resonance = 0.7f;
    float drive = 0;
    Vintage vintage = Vintage::Off;
    int choke = 0;         // 0 off, 1..4
    float level = 0.8f, pan = 0;
    float accent = 0.25f;
    bool followGroove = true, mute = false, solo = false;
    bool lockMutate = false; // the lane's L button: Mutate leaves it alone
    bool sliceOn = false;
    int sliceCount = 8;    // 0 = automatic (transients)
    float sliceFadeMs = 8;
    int variation = 0;     // with extra layers: 0 off, 1 round robin, 2 velocity layers, 3 random
    int out = 0;           // output: 0 = main, 1..7 = auxiliary stereo outputs 2..8 (falls back to main when disabled) // fade wherever a hit ends early (end point, slice, decay, gate, choke) so nothing clicks
};

/** A pad's audio, prepared for playback: the original plus processed forward and reversed copies. */
struct SampleSet
{
    SampleData original;
    SampleData forward, reversed; // with the vintage mode baked in
    std::vector<double> autoSlices; // start points as fractions, from transient detection
    std::string placeholderKey;     // non-empty for built-in placeholder sounds
    float loudnessDb = -100;        // loudest 30 ms, for ordering velocity layers
};

std::shared_ptr<const SampleSet> makeSampleSet (SampleData original, Vintage v, std::string placeholderKey = {});
std::vector<double> detectSlices (const SampleData& d);
std::vector<double> slicePoints (const PadParams& p, const SampleSet& s);

class Sampler
{
public:
    Sampler();
    void prepare (double sampleRate);

    std::array<PadParams, kPads> params;
    std::array<std::shared_ptr<const SampleSet>, kPads> samples;
    /** Extra sounds per pad for round robin, velocity layers or random (up to 7, plus the pad's own). */
    static constexpr int kMaxLayers = 7;
    std::array<std::vector<std::shared_ptr<const SampleSet>>, kPads> layers;
    /** Which sound a hit plays: the pad's own, or one of its layers, by the pad's variation mode. */
    std::shared_ptr<const SampleSet> pickSet (int pad, float velocity);

    float masterGain = 0.8f;
    bool busComp = true;
    float busHighPassHz = 0; // fill sweeps: high-pass on the whole kit, 0 = off

    void trigger (const TriggerEvent& e, int offsetInBlock);
    void render (float* left, float* right, int numSamples);
    /** Multi-out: outL/outR[0] is the main output; others may be null (disabled), and pads routed there play on main.
        Auxiliary outputs carry the dry pad (master gain, no bus compressor or fill sweep). */
    static constexpr int kMaxOuts = 8;
    void render (float* const* outL, float* const* outR, int numOuts, int numSamples);
    /** Hard stop, for prepare() only (no audio running). */
    void allNotesOff();
    /** Any thread: every sounding voice fades out (at least 5 ms) at the start of the next render. */
    void requestFadeAll() { fadeAllRequest.store (true); }
    /** Transport start: round robin restarts and Random layers replay the same way for the same seed. */
    void resetVariation (uint32_t seed);

private:
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        double z1[2] {}, z2[2] {};
        void set (FilterType t, double freq, double q, double sr, bool resetState = true);
        float process (float x, int ch)
        {
            const double y = b0 * x + z1[ch];
            z1[ch] = b1 * x - a1 * y + z2[ch];
            z2[ch] = b2 * x - a2 * y;
            return (float) y;
        }
    };

    enum class Stage { Attack, Decay, Hold, Release, Off };

    struct Voice
    {
        bool active = false;
        int pad = 0, choke = 0, out = 0;
        std::shared_ptr<const SampleSet> set;
        const SampleData* data = nullptr;
        double pos = 0, inc = 1, endPos = 0;
        int delay = 0, fadeAt = -1;
        int64_t age = 0;
        Stage stage = Stage::Off;
        double env = 0, peak = 1, attackInc = 1, decayCoef = 0.999, releaseCoef = 0.99;
        int64_t holdLeft = 0, lifeLeft = 0;
        bool useFilter = false, useVintage = false, useDrive = false;
        Biquad filter, vintageLp;
        float driveAmt = 0, gainL = 1, gainR = 1;
        double fadeOut = 1; // output samples over which the sample fades out before its end point
    };

    double sr = 44100;
    int64_t ageCounter = 0;
    std::array<uint32_t, kPads> rrCounter {};
    uint32_t varRng = 0x2545F491u;
    // 64 playing voices plus 8 tail slots: a stolen voice moves to a tail slot and fades out there instead of cutting off
    static constexpr int kVoices = 64, kTails = 8;
    std::array<Voice, kVoices + kTails> voices;
    std::atomic<bool> fadeAllRequest { false };
    double compEnv = 0;
    Biquad busHp;
    float busHpCurrent = 0;
    double busHpMix = 0; // fill sweep fades in and out over 10 ms rather than switching
};
} // namespace ps
