// Engine tests: plain C++, no framework. Run with ctest or ./ps_engine_tests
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
    CHECK (presets().size() == 68);
    const int i = findPreset ("2-step garage");
    CHECK (i == 0);
    const auto& k = presets()[(size_t) i].pattern.rows[0].steps;
    CHECK (k.size() == 2 && k.count (0) && k.count (10));
    CHECK (k.at (0).accent);
    CHECK (presetFamilies().size() == 9);
    const auto& poly = presets()[(size_t) findPreset ("Polymeter 16/15/13/11")].pattern;
    CHECK (poly.rows[4].loopLength == 15 && poly.rows[6].loopLength == 13 && poly.rows[7].loopLength == 11);
    const auto& drill = presets()[(size_t) findPreset ("UK drill")].pattern;
    CHECK (drill.rows[4].res == Res::S16T);
    CHECK (presets()[(size_t) findPreset ("One-kick minimal")].density <= 1);
    const auto& bass = presets()[0].pattern.rows[10].steps;
    CHECK (bass.at (8).pitch == 3 && bass.at (11).pitch == -2);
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
    // swung position = 0.66 of an 8th = 1.32 sixteenths
    CHECK_NEAR ((double) t[0], 1.32 * r.samples16(), 1.0);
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

static void testAutoFill()
{
    Rig r;
    r.pats[0].rows[0].steps[12] = Step {}; // kick on beat 4 gets muted by the fill
    r.pats[0].rows[1].steps[4] = Step {};
    r.s.fill = true;
    r.run (1.99);
    CHECK (r.times (0).empty());
    CHECK (r.times (1).size() == 1 + 8); // backbeat plus a 1-1-2-4 roll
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
        s.params[8].vintage = (Vintage) v;
        s.params[8].reverse = v % 2 == 1;
        s.samples[8] = makeSampleSet (synthesizePlaceholder ("vox"), (Vintage) v, "vox");
        TriggerEvent vx; vx.pad = 8; vx.velocity = 100; vx.hasStep = true; vx.stepIndex = 2;
        std::fill (L.begin(), L.end(), 0.f); std::fill (R.begin(), R.end(), 0.f);
        s.trigger (vx, 0);
        s.render (L.data(), R.data(), 4800);
        double pk = 0; bool ok = true;
        for (float x : L) { pk = std::max (pk, (double) std::abs (x)); ok &= std::isfinite (x); }
        CHECK (ok && pk > 0.01);
    }
}

int main()
{
    testPresets();
    testStraightTiming();
    testSwing();
    testTriplets();
    testPolymeter();
    testRatchetAndProbability();
    testConditions();
    testAutoFill();
    testSkip();
    testHostLoopJump();
    testPatternQueue();
    testSamplerRenders();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
