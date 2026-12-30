// Engine tests: plain C++, no framework. Run with ctest or ./ps_engine_tests
#include "../Source/engine/Fills.h"
#include "../Source/engine/PatternTools.h"
#include "../Source/engine/PlaceholderKit.h"
#include "../Source/engine/Presets.h"
#include "../Source/engine/Sampler.h"
#include "../Source/engine/Sequencer.h"
#include <cmath>
#include <cstdio>
#include <functional>
#include <map>
#include <vector>

using namespace ps;

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)
#define CHECK_NEAR(a, b, tol) do { ++checks; const double _a = (a), _b = (b); if (std::abs (_a - _b) > (tol)) { ++failures; std::printf ("FAIL %s:%d  %s = %g, expected %g\n", __FILE__, __LINE__, #a, _a, _b); } } while (0)

struct Rig
{
    std::array<Pattern, kSlots> pats {};
    Sequencer seq;
    std::array<PadFlags, kPads> flags {};
    SeqSettings s;
    double sr = 48000, bpm = 120;
    std::vector<TriggerEvent> events; // with absolute sample times

    Rig()
    {
        s.groove = 0; s.grooveAmount = 0; s.humanize = 0;
        seq.setPatterns (&pats);
        seq.prepare (sr);
    }

    /** Runs the transport from ppq 0 for `seconds`, in blocks, collecting events. */
    void run (double seconds, int block = 512, double startPpq = 0)
    {
        std::vector<BlockEvent> out;
        out.reserve (4096);
        const int total = (int) (seconds * sr);
        int64_t done = 0;
        while (done < total)
        {
            const int n = (int) std::min<int64_t> (block, total - done);
            Transport t { true, startPpq + (double) done / sr * bpm / 60.0, bpm };
            out.clear();
            const int64_t before = blockStart;
            seq.process (t, n, flags, s, out);
            for (auto& e : out) { auto ev = e.ev; ev.sample = before + e.offset; events.push_back (ev); }
            blockStart += n;
            done += n;
        }
    }
    int64_t blockStart = 0;

    std::vector<int64_t> times (int pad) const
    {
        std::vector<int64_t> v;
        for (auto& e : events) if (e.pad == pad) v.push_back (e.sample);
        return v;
    }
    double samples16() const { return sr * 60.0 / bpm / 4.0; }
};

static void testPresets()
{
    CHECK (presets().size() == 83);
    const int i = findPreset ("2-step garage");
    CHECK (i == 0);
    const auto& k = presets()[(size_t) i].pattern.rows[0].steps;
    CHECK (k.size() == 2 && k.count (0) && k.count (10));
    CHECK (k.at (0).accent);
    CHECK (presetFamilies().size() == 10);
    int jungle = 0, dnb = 0;
    for (auto& p : presets()) { jungle += std::string (p.def.family) == "Jungle"; dnb += std::string (p.def.family) == "Drum and bass"; }
    CHECK (jungle == 9 && dnb == 11);
    CHECK (presets()[(size_t) findPreset ("Amen jungle")].pattern.length16 == 32);
    CHECK (presets()[(size_t) findPreset ("Breakcore")].pattern.rows[Pad::ClosedHat].res == Res::T32);
    const auto& poly = presets()[(size_t) findPreset ("Polymeter 16/15/13/11")].pattern;
    CHECK (poly.rows[4].loopLength == 15 && poly.rows[6].loopLength == 13 && poly.rows[7].loopLength == 11);
    const auto& drill = presets()[(size_t) findPreset ("UK drill")].pattern;
    CHECK (drill.rows[4].res == Res::S16T);
    CHECK (presets()[(size_t) findPreset ("One-kick minimal")].density <= 1);
    // Drums only: nothing on the old melodic pads unless a preset uses the new Bank B drums
    const auto& tribal = presets()[(size_t) findPreset ("Tribal garage")].pattern;
    CHECK (! tribal.rows[Pad::TomHi].steps.empty() && ! tribal.rows[Pad::TomLo].steps.empty());
    CHECK (presets()[0].pattern.rows[Pad::TomHi].steps.empty());
    CHECK (placeholderSounds()[Pad::Crash].key == std::string ("crash"));
}

static void testStraightTiming()
{
    Rig r;
    for (int i : { 0, 4, 8, 12 }) r.pats[0].rows[0].steps[i] = Step {};
    r.run (2.0 + 0.01); // one bar at 120 BPM is 2 s
    const auto t = r.times (0);
    CHECK (t.size() == 5);
    for (size_t i = 0; i < t.size(); ++i) CHECK_NEAR ((double) t[i], i * 4 * r.samples16(), 1.0);
}

static void testSwing()
{
    Rig r;
    r.pats[0].rows[4].steps[1] = Step {}; // the off 16th of the first 8th
    r.s.groove = 4;                        // MPC60 66%
    r.s.grooveAmount = 1.0;
    r.run (0.5);
    const auto t = r.times (4);
    CHECK (t.size() == 1);
    // At 120 BPM swing is capped at 62.5% (the short 16th stays >= 3/4 of a straight one): 1.25 sixteenths
    CHECK_NEAR ((double) t[0], 1.25 * r.samples16(), 1.0);
    // At 90 BPM the full 66% plays: 1.32 sixteenths
    Rig slow; slow.bpm = 90;
    slow.pats[0].rows[4].steps[1] = Step {};
    slow.s.groove = 4; slow.s.grooveAmount = 1.0;
    slow.run (0.5);
    CHECK (slow.times (4).size() == 1 && std::abs ((double) slow.times (4)[0] - 1.32 * slow.samples16()) <= 1.0);
    // At 140 BPM it stops at 58%
    Rig fast; fast.bpm = 140;
    fast.pats[0].rows[4].steps[1] = Step {};
    fast.s.groove = 4; fast.s.grooveAmount = 1.0;
    fast.run (0.3);
    CHECK (fast.times (4).size() == 1 && std::abs ((double) fast.times (4)[0] - 1.16 * fast.samples16()) <= 1.0);
    CHECK_NEAR (tempoSwingCap (110), 0.6425, 1e-9);
}

static void testHumanizeFeel()
{
    // Correlated drift: neighbouring hat hits move together far more than white jitter would,
    // the kick never moves, and nothing passes the tempo cap
    Rig r;
    for (int i = 0; i < 16; ++i) { r.pats[0].rows[4].steps[i] = Step {}; if (i % 4 == 0) r.pats[0].rows[0].steps[i] = Step {}; }
    r.flags[0].feel = Feel::Kick; r.flags[4].feel = Feel::Hat;
    r.s.humanize = 1.0;
    r.run (2.0 * 16); // 16 bars at 120
    const auto h = r.times (4), k = r.times (0);
    CHECK (h.size() >= 250);
    std::vector<double> d;
    for (size_t i = 0; i < h.size(); ++i) d.push_back (((double) h[i] - (double) i * r.samples16()) / r.sr * 1000.0);
    double mean = 0; for (double x : d) mean += x; mean /= (double) d.size();
    double var = 0, cov = 0, maxAbs = 0;
    for (size_t i = 0; i < d.size(); ++i) { var += (d[i] - mean) * (d[i] - mean); maxAbs = std::max (maxAbs, std::abs (d[i])); if (i) cov += (d[i] - mean) * (d[i - 1] - mean); }
    const double lag1 = cov / var;
    CHECK (lag1 > 0.25);                   // white noise would sit near 0
    CHECK (maxAbs <= 18.75 + 0.05);        // 0.15 x a 16th (125 ms) at 120 BPM
    CHECK (std::sqrt (var / (double) d.size()) > 1.0);
    for (size_t i = 0; i < k.size(); ++i) CHECK_NEAR ((double) k[i], (double) i * 4 * r.samples16(), 1.0);
    // Same seed, same performance
    Rig r2;
    for (int i = 0; i < 16; ++i) r2.pats[0].rows[4].steps[i] = Step {};
    r2.flags[4].feel = Feel::Hat; r2.s.humanize = 1.0;
    r2.run (2.0 * 4);
    const auto h2 = r2.times (4);
    for (size_t i = 0; i < 64 && i < h2.size(); ++i) CHECK (h2[i] == h[i]);
}

static void testMultiOut()
{
    Sampler sm; sm.prepare (48000);
    for (int p = 0; p < kPads; ++p) sm.samples[(size_t) p] = makeSampleSet (synthesizePlaceholder (placeholderSounds()[(size_t) p].key), Vintage::Off, placeholderSounds()[(size_t) p].key);
    sm.params[0] = defaultPadParams (0); sm.params[4] = defaultPadParams (4);
    sm.params[0].out = 1; sm.busComp = false;
    std::vector<float> l0 (4800), r0 (4800), l1 (4800), r1 (4800);
    float* ls[] { l0.data(), l1.data() }; float* rs[] { r0.data(), r1.data() };
    TriggerEvent k; k.pad = 0; sm.trigger (k, 0);
    TriggerEvent h; h.pad = 4; sm.trigger (h, 0);
    sm.render (ls, rs, 2, 4800);
    auto energy = [] (const std::vector<float>& v) { double e = 0; for (float x : v) e += x * x; return e; };
    CHECK (energy (l1) > 0.1);                 // the kick went to output 2
    CHECK (energy (l0) > 0.001);               // the hat stayed on main
    // With output 2 disabled the kick falls back to main
    std::vector<float> m0 (4800), n0 (4800);
    float* ls2[] { m0.data(), nullptr }; float* rs2[] { n0.data(), nullptr };
    sm.trigger (k, 0);
    sm.render (ls2, rs2, 2, 4800);
    CHECK (energy (m0) > 0.1);
}

static void testTriplets()
{
    Rig r;
    auto& row = r.pats[0].rows[4];
    row.res = Res::S16T;
    for (int i = 0; i < 24; ++i) row.steps[i] = Step {};
    CHECK (r.pats[0].stepCount (4) == 24);
    r.run (1.99);
    const auto t = r.times (4);
    CHECK (t.size() == 24);
    const double tripletSamples = r.sr * 60.0 / r.bpm / 6.0; // 4000 at 120 BPM, 48 kHz
    for (size_t i = 1; i < t.size(); ++i) CHECK_NEAR ((double) (t[i] - t[i - 1]), tripletSamples, 1.0);

    Rig q;
    q.pats[0].rows[4].res = Res::S16Q;
    CHECK (q.pats[0].stepCount (4) == 20);
    q.pats[0].rows[4].res = Res::S16S;
    CHECK (q.pats[0].stepCount (4) == 28);
}

static void testPolymeter()
{
    Rig r;
    auto& row = r.pats[0].rows[6];
    row.loopLength = 13;
    row.steps[0] = Step {};
    r.run (4.0);
    const auto t = r.times (6);
    CHECK (t.size() == 3); // at 16ths 0, 13, 26 within two bars
    CHECK_NEAR ((double) t[1], 13 * r.samples16(), 1.0);
    CHECK_NEAR ((double) t[2], 26 * r.samples16(), 1.0);
}

static void testRatchetAndProbability()
{
    Rig r;
    Step st; st.ratchet = 3;
    r.pats[0].rows[4].steps[2] = st;
    Step never; never.probability = 0;
    r.pats[0].rows[5].steps[0] = never;
    r.run (0.6);
    const auto t = r.times (4);
    CHECK (t.size() == 3);
    if (t.size() == 3) CHECK_NEAR ((double) (t[1] - t[0]), r.samples16() / 3, 1.0);
    CHECK (r.times (5).empty());
}

static void testConditions()
{
    Rig r;
    Step st; st.cond.type = CondType::AofB; st.cond.a = 1; st.cond.b = 2;
    r.pats[0].rows[1].steps[0] = st;
    r.run (8.01); // four loops
    const auto t = r.times (1);
    CHECK (t.size() == 3); // loops 0, 2 and 4 (the start of the fifth)
}

static int fillIndex (const char* name)
{
    for (size_t i = 0; i < fills().size(); ++i) if (fills()[i].name == name) return (int) i;
    return -1;
}

static void testFillLibrary()
{
    CHECK (fills().size() == 30);
    int perStyle[3] {};
    for (auto& f : fills())
    {
        perStyle[f.style == "UK garage" ? 0 : f.style == "House" ? 1 : 2]++;
        CHECK (f.length >= 4);
        for (auto& h : f.hits) { CHECK (h.at >= 0 && h.at <= f.length); CHECK (h.pad >= 0 && h.pad < kPads); }
    }
    CHECK (perStyle[0] == 10 && perStyle[1] == 10 && perStyle[2] == 10);
    CHECK (fillChoiceNames().size() == 35);
}

static void testFillArm()
{
    Rig r;
    for (int i : { 0, 12 }) r.pats[0].rows[Pad::Kick].steps[i] = Step {};
    r.pats[0].rows[Pad::Snare].steps[4] = Step {};
    r.s.fillChoice = FirstFill + fillIndex ("Four 16th snares");
    r.s.fillArm = true;
    r.run (1.99);
    CHECK (r.times (Pad::Snare).size() == 1 + 4);
    CHECK (r.times (Pad::Kick).size() == 2);
    const auto t = r.times (Pad::Snare);
    if (t.size() == 5) CHECK_NEAR ((double) t[1], 12 * r.samples16(), 1.0);
}

static void testFillDeconstruction()
{
    Rig r;
    for (int i : { 0, 4, 8, 12 }) r.pats[0].rows[Pad::Kick].steps[i] = Step {};
    r.s.fillChoice = FirstFill + fillIndex ("Full bar deconstruction");
    r.s.fillArm = true;
    r.run (1.7);
    CHECK (r.seq.fillPlaying.load());
    const float hz = r.seq.busHighPassHz.load();
    CHECK (hz > 200 && hz < 1200);
    r.run (0.4, 512, r.bpm / 60.0 * 1.7);
    CHECK (r.times (Pad::Kick).size() == 3 + 1);                  // beat 4 dropped, then the next downbeat
    CHECK (r.times (Pad::Rim).size() == 8);                       // the rim roll
    CHECK (r.times (Pad::Crash).size() == 1);
    if (r.times (Pad::Crash).size() == 1) CHECK_NEAR ((double) r.times (Pad::Crash)[0], 2.0 * r.sr, 1.0);
    CHECK (r.seq.busHighPassHz.load() == 0.0f);
}

static void testAutoFill()
{
    Rig r;
    r.s.fillChoice = FirstFill + fillIndex ("Single extra clap");
    r.s.autoFillEvery = 4;
    r.run (16.1); // eight bars at 120 BPM
    const auto t = r.times (Pad::Clap);
    CHECK (t.size() == 2);
    if (t.size() == 2)
    {
        CHECK_NEAR ((double) t[0], 62 * r.samples16() + 0.004 * r.sr, 1.0); // the 'and' of 4 in bar 4, 4 ms late
        CHECK_NEAR ((double) t[1], 126 * r.samples16() + 0.004 * r.sr, 1.0);
    }
}

static void testRandomStyle()
{
    Rig r;
    r.s.fillChoice = RandomDnB;
    double ppq = 0;
    for (int i = 0; i < 12; ++i)
    {
        r.s.fillArm = true;  r.run (0.1, 512, ppq); ppq += 0.2;
        r.s.fillArm = false; r.run (1.9, 512, ppq); ppq += 3.8;
        const int idx = r.seq.lastFillIndex.load();
        CHECK (idx >= 0);
        if (idx >= 0) { CHECK (fills()[(size_t) idx].style == "Drum and bass"); CHECK (fills()[(size_t) idx].length <= 16); }
    }
}

static void testSkip()
{
    Rig r;
    for (int i : { 0, 4, 8, 12 }) r.pats[0].rows[0].steps[i] = Step {};
    r.s.skip = 0.8;
    r.run (1.99);
    const auto t = r.times (0);
    CHECK (t.size() == 2);
    if (t.size() == 2) CHECK_NEAR ((double) t[1], 10 * r.samples16(), 1.0);
}

static void testHostLoopJump()
{
    Rig r;
    r.pats[0].rows[0].steps[0] = Step {};
    r.run (1.0);
    const size_t before = r.times (0).size();
    r.run (0.3, 512, 0.0); // host jumps back to the start
    CHECK (r.times (0).size() == before + 1);
}

static void testPatternQueue()
{
    Rig r;
    r.pats[0].rows[0].steps[0] = Step {};
    r.pats[1].rows[1].steps[0] = Step {};
    r.run (0.5);
    r.seq.selectSlot (1, false);
    CHECK (r.seq.queuedSlot() == 1);
    r.run (1.6, 512, r.bpm / 60.0 * 0.5);
    CHECK (r.seq.currentSlot() == 1);
    CHECK (r.times (1).size() == 1);
    CHECK_NEAR ((double) r.times (1)[0], 2.0 * r.sr, 2.0);
}

static void testSamplerRenders()
{
    Sampler s;
    s.prepare (48000);
    for (int p = 0; p < kPads; ++p)
    {
        s.params[(size_t) p] = defaultPadParams (p);
        const auto& snd = placeholderSounds()[(size_t) p];
        s.samples[(size_t) p] = makeSampleSet (synthesizePlaceholder (snd.key), Vintage::Off, snd.key);
        CHECK (s.samples[(size_t) p]->forward.frames() > 1000);
    }
    std::vector<float> L (4800), R (4800);
    TriggerEvent e; e.pad = 0; e.velocity = 120;
    s.trigger (e, 100);
    s.render (L.data(), R.data(), 4800);
    double peak = 0; bool finite = true;
    for (size_t i = 0; i < L.size(); ++i) { peak = std::max (peak, (double) std::abs (L[i])); finite &= std::isfinite (L[i]) && std::isfinite (R[i]); }
    CHECK (finite);
    CHECK (peak > 0.05 && peak < 2.0);
    CHECK (L[50] == 0.0f); // nothing before the offset

    // Choke: open hat cut by closed hat
    s.allNotesOff();
    TriggerEvent oh; oh.pad = 5; oh.velocity = 110;
    TriggerEvent ch; ch.pad = 4; ch.velocity = 110;
    std::fill (L.begin(), L.end(), 0.f); std::fill (R.begin(), R.end(), 0.f);
    s.trigger (oh, 0);
    s.render (L.data(), R.data(), 4800);
    std::fill (L.begin(), L.end(), 0.f); std::fill (R.begin(), R.end(), 0.f);
    s.trigger (ch, 0);
    s.render (L.data(), R.data(), 4800);
    std::fill (L.begin(), L.end(), 0.f); std::fill (R.begin(), R.end(), 0.f);
    s.render (L.data(), R.data(), 4800); // 100 ms later: the open hat should be gone
    double tail = 0;
    for (float x : L) tail = std::max (tail, (double) std::abs (x));
    CHECK (tail < 1e-3);

    // Every vintage mode and reverse/slice render finite audio
    for (int v = 0; v < 4; ++v)
    {
        s.allNotesOff();
        s.params[3].vintage = (Vintage) v;
        s.params[3].reverse = v % 2 == 1;
        s.params[3].sliceOn = true;
        s.params[3].sliceCount = 4;
        s.samples[3] = makeSampleSet (synthesizePlaceholder ("clap"), (Vintage) v, "clap");
        TriggerEvent vx; vx.pad = 3; vx.velocity = 100; vx.hasStep = true; vx.stepIndex = v % 2 ? 0 : 1;
        std::fill (L.begin(), L.end(), 0.f); std::fill (R.begin(), R.end(), 0.f);
        s.trigger (vx, 0);
        s.render (L.data(), R.data(), 4800);
        double pk = 0; bool ok = true;
        for (float x : L) { pk = std::max (pk, (double) std::abs (x)); ok &= std::isfinite (x); }
        CHECK (ok && pk > 0.01);
    }
}

static void testPatternTools()
{
    // Compare
    const auto& base = presets()[(size_t) findPreset ("2-step garage")].pattern;
    Pattern a = base;
    CHECK (samePattern (a, base));
    a.rows[Pad::ClosedHat].steps[3] = Step {};
    CHECK (! samePattern (a, base));

    // Extend: new bars repeat the beat
    Pattern e = base;
    extendPattern (e, 32);
    CHECK (e.length16 == 32);
    CHECK (e.rows[Pad::Kick].steps.count (16) && e.rows[Pad::Kick].steps.count (26));
    CHECK (e.rows[Pad::Snare].steps.count (20) && e.rows[Pad::Snare].steps.count (28));
    CHECK (e.rows[Pad::Kick].steps.size() == 2 * base.rows[Pad::Kick].steps.size());
    Pattern poly = presets()[(size_t) findPreset ("Polymeter 16/15/13/11")].pattern;
    const auto shakerBefore = poly.rows[Pad::Shaker].steps.size();
    extendPattern (poly, 64);
    CHECK (poly.rows[Pad::Shaker].steps.size() == shakerBefore); // own loop length: untouched
    Pattern shrink = base;
    extendPattern (shrink, 8);
    CHECK (shrink.length16 == 8);

    // Mutate: anchors never move, changes stay modest, every preset and seed still has its kick on the one
    int totalChanges = 0, runs = 0;
    for (const auto& pr : presets())
        for (uint32_t seed = 1; seed <= 40; ++seed)
        {
            Pattern m = pr.pattern;
            const int n = mutatePattern (m, seed);
            ++runs;
            totalChanges += n;
            CHECK (n >= 1 && n <= 5);
            for (int r = 0; r < kPads; ++r)
                for (auto& [i, s] : pr.pattern.rows[(size_t) r].steps)
                    if (i < pr.pattern.stepCount (r) && isAnchor (pr.pattern, r, i, s))
                    {
                        auto it = m.rows[(size_t) r].steps.find (i);
                        CHECK (it != m.rows[(size_t) r].steps.end());
                        if (it != m.rows[(size_t) r].steps.end()) { CHECK (it->second.velocity == s.velocity); CHECK (it->second.accent == s.accent); }
                    }
            // no new on-beat kicks
            for (auto& [i, s] : m.rows[Pad::Kick].steps)
                if (! pr.pattern.rows[Pad::Kick].steps.count (i)) CHECK (! isAnchor (m, Pad::Kick, i, Step {}));
        }
    CHECK (totalChanges > runs * 2);
    Pattern m1 = base, m2 = base;
    mutatePattern (m1, 7); mutatePattern (m2, 7);
    // Locked lanes never change
    for (size_t pi = 0; pi < presets().size(); pi += 3)
        for (uint32_t seed = 1; seed < 20; ++seed)
        {
            Pattern a = presets()[pi].pattern, b = a;
            const uint32_t lock = 0xFFFFu & ~((1u << Pad::Kick) | (1u << Pad::Snare)); // only kick and snare may move
            mutatePattern (b, seed, lock);
            for (int r = 0; r < kPads; ++r)
                if ((lock >> r) & 1u) CHECK (a.rows[(size_t) r].steps.size() == b.rows[(size_t) r].steps.size());
        }
    CHECK (samePattern (m1, m2));   // same seed, same result
    CHECK (! samePattern (m1, base));
}

static void testSliceFade()
{
    // A slice of a continuous tone ends at full level without a fade, and near silence with one.
    Sampler s;
    s.prepare (48000);
    SampleData tone;
    tone.sampleRate = 48000;
    for (int i = 0; i < 48000; ++i) tone.left.push_back (0.8f * (float) std::sin (i * 0.05));
    s.samples[3] = makeSampleSet (tone, Vintage::Off);
    auto tailPeak = [&] (float fadeMs)
    {
        s.allNotesOff();
        s.params[3] = PadParams {};
        s.params[3].sliceOn = true; s.params[3].sliceCount = 4; s.params[3].decayMs = 4000; s.params[3].sliceFadeMs = fadeMs;
        TriggerEvent e; e.pad = 3; e.velocity = 127; e.hasStep = true; e.stepIndex = 0;
        std::vector<float> L (12000, 0.f), R (12000, 0.f);
        s.trigger (e, 0);
        s.render (L.data(), R.data(), 12000);
        float pk = 0; // the last millisecond before the slice ends (12000 samples = a quarter of the tone)
        for (int i = 11950; i < 11998; ++i) pk = std::max (pk, std::abs (L[(size_t) i]));
        return pk;
    };
    CHECK (tailPeak (0.f) > 0.2f);
    CHECK (tailPeak (8.f) < 0.05f);

    // The same fade applies when a hit is cut by its end point, its decay running out, or a choke.
    auto lastMs = [&] (auto setup, int cutAt)
    {
        s.allNotesOff();
        s.params[3] = PadParams {};
        setup (s.params[3]);
        TriggerEvent e; e.pad = 3; e.velocity = 127;
        std::vector<float> L (24000, 0.f), R (24000, 0.f);
        s.trigger (e, 0);
        if (cutAt > 0)
        {
            s.render (L.data(), R.data(), cutAt);
            s.params[4] = s.params[3]; s.samples[4] = s.samples[3];
            TriggerEvent c; c.pad = 4; c.velocity = 1; // a near-silent hit in the same choke group
            s.trigger (c, 0);
            std::vector<float> L2 (24000, 0.f), R2 (24000, 0.f);
            s.render (L2.data(), R2.data(), 24000);
            float mx = 0, jump = 0; // largest sample-to-sample step right after the choke
            for (int i = 1; i < 2000; ++i) { mx = std::max (mx, std::abs (L2[(size_t) i])); jump = std::max (jump, std::abs (L2[(size_t) i] - L2[(size_t) i - 1])); }
            return jump; // a sine at 0.05 rad/sample moves at most 0.04 per sample; a hard cut from 0.8 jumps far more
        }
        s.render (L.data(), R.data(), 24000);
        // How loud the last 0.4 ms is compared with the hit's peak: a hard cut stays loud right to the end.
        int last = 0; float peak = 0;
        for (int i = 0; i < 24000; ++i) { if (std::abs (L[(size_t) i]) > 1e-7f) last = i; peak = std::max (peak, std::abs (L[(size_t) i])); }
        float tail = 0;
        for (int i = std::max (0, last - 20); i <= last; ++i) tail = std::max (tail, std::abs (L[(size_t) i]));
        return tail / std::max (1e-6f, peak);
    };
    CHECK (lastMs ([] (PadParams& p) { p.end = 0.25f; p.decayMs = 4000; }, 0) < 0.05f);        // end point
    CHECK (lastMs ([] (PadParams& p) { p.decayMs = 80; p.drive = 1; }, 0) < 0.05f);            // decay runs out (driven loud)
    CHECK (lastMs ([] (PadParams& p) { p.decayMs = 4000; p.choke = 1; }, 6000) < 0.06f);     // choked mid-note
}

static void testSongMode()
{
    // A x2 then B x1, looping: kicks on pattern A's step 1, snares on pattern B's step 1
    Rig r;
    r.pats[0].rows[0].steps[0] = Step {};
    r.pats[1].rows[1].steps[0] = Step {};
    Song sg; sg.on = true; sg.count = 2;
    sg.entries[0] = { 0, 2 }; sg.entries[1] = { 1, 1 };
    r.seq.setSong (sg);
    CHECK (r.seq.songTicks() == 3 * kTicksBar);
    r.run (2.0 * 6 - 0.01); // 6 bars at 120 = two passes
    const auto k = r.times (0), sn = r.times (1);
    const double bar = 16 * r.samples16();
    CHECK (k.size() == 4 && sn.size() == 2);
    if (k.size() == 4 && sn.size() == 2)
    {
        CHECK_NEAR ((double) k[0], 0, 1); CHECK_NEAR ((double) k[1], bar, 1); CHECK_NEAR ((double) sn[0], 2 * bar, 1);
        CHECK_NEAR ((double) k[2], 3 * bar, 1); CHECK_NEAR ((double) sn[1], 5 * bar, 1);
    }
    // Starting the DAW in bar 3 plays B straight away (the song follows the DAW's position)
    Rig j;
    j.pats[0].rows[0].steps[0] = Step {};
    j.pats[1].rows[1].steps[0] = Step {};
    j.seq.setSong (sg);
    j.run (1.9, 512, 8.0); // ppq 8 = bar 3
    CHECK (j.times (1).size() == 1 && j.times (0).empty());
    CHECK (j.seq.songEntry.load() == 1);
}

static void testLongPatterns()
{
    Pattern p;
    p.rows[0].steps[0] = Step {};
    extendPattern (p, 256);
    CHECK (p.length16 == 256 && p.rows[0].steps.size() == 16); // the beat repeats into all 16 bars
    extendPattern (p, 999);
    CHECK (p.length16 == kMaxLength16);
    Rig r;
    r.pats[0] = p;
    r.run (2.0 * 16 + 0.01);
    CHECK (r.times (0).size() == 17);
}

static void testLayers()
{
    Sampler sm; sm.prepare (48000);
    auto tone = [] (float amp)
    {
        SampleData d; d.sampleRate = 48000; d.left.resize (4800);
        for (int i = 0; i < 4800; ++i) d.left[(size_t) i] = amp * (float) std::sin (i * 0.05);
        return makeSampleSet (d, Vintage::Off);
    };
    sm.params[3] = defaultPadParams (3);
    sm.samples[3] = tone (0.5f);
    auto soft = tone (0.1f), loud = tone (0.9f);
    CHECK (soft->loudnessDb < sm.samples[3]->loudnessDb && sm.samples[3]->loudnessDb < loud->loudnessDb);
    sm.layers[3] = { loud, soft };
    sm.params[3].variation = 0;
    CHECK (sm.pickSet (3, 100) == sm.samples[3]);             // off: always its own sound
    sm.params[3].variation = 1;                               // round robin: own, loud, soft, own...
    CHECK (sm.pickSet (3, 100) == sm.samples[3]); CHECK (sm.pickSet (3, 100) == loud); CHECK (sm.pickSet (3, 100) == soft); CHECK (sm.pickSet (3, 100) == sm.samples[3]);
    sm.params[3].variation = 2;                               // velocity: soft, own, loud
    CHECK (sm.pickSet (3, 10) == soft); CHECK (sm.pickSet (3, 64) == sm.samples[3]); CHECK (sm.pickSet (3, 127) == loud);
    sm.params[3].variation = 3;                               // random: all three turn up
    std::map<const SampleSet*, int> seen;
    for (int i = 0; i < 60; ++i) ++seen[sm.pickSet (3, 100).get()];
    CHECK (seen.size() == 3);
}

static void testDeterminism117()
{
    // Probability and random fills depend only on the seed and the position: two runs match,
    // and starting at bar 3 makes the same choices there as playing through from bar 1
    auto make = [] (Rig& r)
    {
        for (int i = 0; i < 16; ++i) { Step st; st.probability = 50; r.pats[0].rows[4].steps[i] = st; }
        r.s.seed = 1234;
    };
    Rig a, b, c;
    make (a); make (b); make (c);
    a.run (2.0 * 4); b.run (2.0 * 4);
    CHECK (a.times (4) == b.times (4));
    CHECK (a.times (4).size() > 10 && a.times (4).size() < 54); // about half of 64
    c.run (2.0 * 2, 512, 8.0);                                  // bars 3-4 only
    std::vector<int64_t> tail;
    const int64_t off = (int64_t) (2 * 16 * a.samples16());
    for (auto t : a.times (4)) if (t >= off) tail.push_back (t - off);
    CHECK (c.times (4) == tail);
    Rig d; make (d); d.s.seed = 99; d.run (2.0 * 4);
    CHECK (d.times (4) != a.times (4));                         // a new seed, a new performance
}

static void testFades117()
{
    // Voice stealing and fade-all never jump: the largest sample-to-sample step stays small
    Sampler sm; sm.prepare (48000);
    SampleData dc; dc.sampleRate = 48000; dc.left.assign (96000, 1.0f);
    sm.samples[0] = makeSampleSet (dc, Vintage::Off);
    sm.params[0] = defaultPadParams (0);
    sm.params[0].decayMs = 4000; sm.params[0].choke = 0; sm.params[0].level = 0.1f; sm.params[0].pan = 0;
    sm.busComp = false; sm.masterGain = 1;
    auto maxStep = [] (const std::vector<float>& v, int from) { float m = 0; for (size_t i = (size_t) from + 1; i < v.size(); ++i) m = std::max (m, std::abs (v[i] - v[i - 1])); return m; };
    std::vector<float> l (4800), r (4800);
    TriggerEvent e; e.pad = 0; e.velocity = 127;
    for (int k = 0; k < 64; ++k) { sm.trigger (e, 0); std::fill (l.begin(), l.end(), 0.f); std::fill (r.begin(), r.end(), 0.f); sm.render (l.data(), r.data(), 480); }
    std::fill (l.begin(), l.end(), 0.f); std::fill (r.begin(), r.end(), 0.f);
    sm.render (l.data(), r.data(), 480);                  // settled
    const float before = l[479];
    std::vector<float> l2 (4800), r2 (4800);
    sm.trigger (e, 0);                                     // the 65th steals the oldest
    sm.render (l2.data(), r2.data(), 4800);
    std::vector<float> joined { before }; joined.insert (joined.end(), l2.begin(), l2.end());
    CHECK (maxStep (joined, 0) < 0.03f);
    // Fade-all: at most a small step, then silence within 10 ms
    std::vector<float> l3 (4800), r3 (4800);
    sm.requestFadeAll();
    sm.render (l3.data(), r3.data(), 4800);
    std::vector<float> j2 { l2.back() }; j2.insert (j2.end(), l3.begin(), l3.end());
    CHECK (maxStep (j2, 0) < 0.03f);
    CHECK (std::abs (l3[960]) < 1e-6f);
}

static void testVariationReset()
{
    Sampler sm; sm.prepare (48000);
    SampleData d; d.sampleRate = 48000; d.left.assign (4800, 0.5f);
    sm.samples[3] = makeSampleSet (d, Vintage::Off);
    auto a = makeSampleSet (d, Vintage::Off), b = makeSampleSet (d, Vintage::Off);
    sm.layers[3] = { a, b };
    sm.params[3].variation = 1;
    sm.pickSet (3, 100); sm.pickSet (3, 100);
    sm.resetVariation (7);
    CHECK (sm.pickSet (3, 100) == sm.samples[3]);      // round robin starts again from the pad's own sound
    sm.params[3].variation = 3;
    sm.resetVariation (7);
    std::vector<const SampleSet*> run1, run2;
    for (int i = 0; i < 12; ++i) run1.push_back (sm.pickSet (3, 100).get());
    sm.resetVariation (7);
    for (int i = 0; i < 12; ++i) run2.push_back (sm.pickSet (3, 100).get());
    CHECK (run1 == run2);                               // Random replays the same way for the same seed
}

static void testBuiltInKit117()
{
    // The built-in snare and clap have body: their spectral centroid sits well below the old ~12.5-14 kHz hiss
    auto centroid = [] (const SampleData& d)
    {
        // Zero-crossing rate as a cheap brightness proxy: centroid ~ zcr * sr / 2
        int z = 0;
        const int n = std::min (d.frames(), (int) (0.1 * d.sampleRate));
        for (int i = 1; i < n; ++i) if ((d.left[(size_t) i - 1] < 0) != (d.left[(size_t) i] < 0)) ++z;
        return (double) z / n * d.sampleRate / 2;
    };
    CHECK (centroid (synthesizePlaceholder ("snare")) < 6000);
    CHECK (centroid (synthesizePlaceholder ("clap")) < 6000);
    CHECK (centroid (synthesizePlaceholder ("snare2")) < 7000);
    // The kit is balanced: kick and snare up front, hats and shaker well below
    auto p = [] (int pad) { return defaultPadParams (pad).level; };
    CHECK (p (0) > p (1) && p (1) > p (4) && p (4) > p (6));
    CHECK (20 * std::log10 (p (0) / p (6)) >= 9.0);
}

int main()
{
    testPresets();
    testPatternTools();
    testStraightTiming();
    testSwing();
    testHumanizeFeel();
    testMultiOut();
    testSongMode();
    testLongPatterns();
    testLayers();
    testDeterminism117();
    testFades117();
    testVariationReset();
    testBuiltInKit117();
    testTriplets();
    testPolymeter();
    testRatchetAndProbability();
    testConditions();
    testFillLibrary();
    testFillArm();
    testFillDeconstruction();
    testAutoFill();
    testRandomStyle();
    testSkip();
    testHostLoopJump();
    testPatternQueue();
    testSamplerRenders();
    testSliceFade();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
