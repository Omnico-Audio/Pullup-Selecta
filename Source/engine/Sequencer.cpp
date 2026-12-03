#include "Sequencer.h"
#include <algorithm>
#include <cmath>

namespace ps
{
double hashRandom (uint32_t seed)
{
    uint32_t a = seed + 0x6D2B79F5u;
    uint32_t t = a;
    t = (t ^ (t >> 15)) * (t | 1u);
    t ^= t + (t ^ (t >> 7)) * (t | 61u);
    return (double) (t ^ (t >> 14)) / 4294967296.0;
}

Sequencer::Sequencer() : grooveList (defaultGrooves())
{
    for (auto& p : playhead) p.store (-1);
    queue.reserve (8192);
}

void Sequencer::prepare (double sampleRate)
{
    sr = sampleRate;
    reset();
}

void Sequencer::reset()
{
    queue.clear();
    wasRunning = false;
    running = false;
    patternStartTick = 0;
    for (auto& p : playhead) p.store (-1);
}

void Sequencer::selectSlot (int s, bool immediate)
{
    s = std::clamp (s, 0, kSlots - 1);
    if (immediate || ! running.load()) { slot = s; queued = -1; }
    else if (s != slot.load()) queued = s;
    else queued = -1;
}

void Sequencer::push (const TriggerEvent& e)
{
    if (queue.size() >= queue.capacity()) return; // never allocate on the audio thread
    auto it = std::upper_bound (queue.begin(), queue.end(), e.sample,
                                [] (int64_t v, const TriggerEvent& x) { return v < x.sample; });
    queue.insert (it, e);
}

void Sequencer::process (const Transport& t, int numSamples, const std::array<PadFlags, kPads>& pads,
                         const SeqSettings& s, std::vector<BlockEvent>& out)
{
    const int64_t blockStart = sampleCounter;
    sampleCounter += numSamples;

    if (patterns == nullptr || ! t.playing || ! (t.bpm > 0 && t.bpm < 1000) || ! std::isfinite (t.ppqPosition) || ! (sr > 0))
    {
        if (wasRunning) { queue.clear(); for (auto& p : playhead) p.store (-1); }
        if (wasRunning) { fill = {}; fillPlaying = false; busHighPassHz = 0; playingBar = -1; autoPick = -2; }
        wasRunning = false;
        running = false;
        return;
    }

    if (s.fillArm && ! lastArm) fillArmed = true;
    lastArm = s.fillArm;

    const double spt = sr * 60.0 / (t.bpm * kPPQ); // samples per tick
    const double startTick = t.ppqPosition * kPPQ;

    if (! wasRunning || std::abs (startTick - expectedTick) > 2.0)
    {
        // Transport started, or the host jumped (loop, seek): realign to the song position.
        queue.clear();
        nextTick = (int64_t) std::ceil (startTick - 1e-6);
        patternStartTick = 0;
        if (queued.load() >= 0) { slot = queued.load(); queued = -1; }
        fill = {};
        autoPick = -2;
    }
    wasRunning = true;
    running = true;

    const double lookahead = 0.05 * sr; // lets humanize and negative nudge land early
    const double endTick = startTick + (numSamples + lookahead) / spt;
    if (endTick - (double) nextTick > 1.0e6) nextTick = (int64_t) std::ceil (startTick - 1e-6); // never spin on a bad position
    while ((double) nextTick < endTick)
    {
        const double when = (double) blockStart + ((double) nextTick - startTick) * spt;
        if (nextTick >= 0) scheduleTick (nextTick, when, spt, pads, s);
        ++nextTick;
    }
    expectedTick = startTick + numSamples / spt;

    const int64_t blockEnd = blockStart + numSamples;
    size_t n = 0;
    while (n < queue.size() && queue[n].sample < blockEnd)
    {
        const int off = (int) std::clamp<int64_t> (queue[n].sample - blockStart, 0, numSamples - 1);
        out.push_back ({ off, queue[n] });
        ++n;
    }
    queue.erase (queue.begin(), queue.begin() + (long) n);

    updatePlayheads ((int64_t) std::floor (startTick));

    // Fill state for the UI, and the kit-bus high-pass sweep for this block.
    float hz = 0;
    bool playingNow = false;
    if (fill.scheduled && startTick >= (double) fill.start && startTick <= (double) fill.end)
    {
        playingNow = true;
        if (fill.index >= 0)
        {
            const auto& f = fills()[(size_t) fill.index];
            if (f.sweepFromHz > 0 && startTick < (double) fill.end)
            {
                const double frac = std::clamp ((startTick - (double) fill.start) / (double) std::max<int64_t> (1, fill.end - fill.start), 0.0, 1.0);
                hz = (float) (f.sweepFromHz * std::pow ((double) f.sweepToHz / f.sweepFromHz, frac));
            }
        }
    }
    fillPlaying = playingNow;
    busHighPassHz = hz;
}

int Sequencer::pickFill (int choice, double maxLength)
{
    const auto& all = fills();
    if (choice >= FirstFill) return std::min (choice - FirstFill, (int) all.size() - 1);
    if (choice == PatternFillSteps) return -1;
    const char* style = fillStyleForRandom (choice);
    int candidates[64], n = 0;
    for (int i = 0; i < (int) all.size() && n < 64; ++i)
        if ((style == nullptr || all[(size_t) i].style == style) && all[(size_t) i].length <= maxLength + 1e-9) candidates[n++] = i;
    if (n == 0) return -1;
    probState ^= probState << 13; probState ^= probState >> 17; probState ^= probState << 5;
    return candidates[probState % (uint32_t) n];
}

void Sequencer::startFill (int index, int64_t start, int64_t end)
{
    fill.index = index;
    fill.start = start;
    fill.end = end;
    fill.scheduled = true;
    lastFillIndex = index;
}

void Sequencer::updatePlayheads (int64_t tick)
{
    const auto& P = (*patterns)[(size_t) slot.load()];
    const int64_t rel = tick - patternStartTick;
    if (rel < 0) return;
    const int64_t pt = rel % P.ticks();
    playingBar = (int) (pt / kTicksBar);
    for (int r = 0; r < kPads; ++r)
    {
        const auto& row = P.rows[(size_t) r];
        const int rt = resTicks (row.res);
        const int idx = row.loopLength > 0 ? (int) ((rel / rt) % row.loopLength) : (int) (pt / rt);
        playhead[(size_t) r].store (idx < P.stepCount (r) ? idx : -1);
    }
}

void Sequencer::scheduleTick (int64_t tick, double when, double spt, const std::array<PadFlags, kPads>& pads,
                              const SeqSettings& s)
{
    int64_t rel = tick - patternStartTick;
    if (rel < 0) return;

    const Pattern* P = &(*patterns)[(size_t) slot.load()];
    int64_t pt = rel % P->ticks();

    if (pt == 0 && rel > 0 && queued.load() >= 0)
    {
        slot = queued.load();
        queued = -1;
        patternStartTick = tick;
        rel = 0;
        pt = 0;
        P = &(*patterns)[(size_t) slot.load()];
        autoPick = -2;
    }

    const int64_t loop = rel / P->ticks();
    const bool anySolo = std::any_of (pads.begin(), pads.end(), [] (const PadFlags& f) { return f.solo; });
    const auto audible = [&] (int r) { return ! pads[(size_t) r].mute && (! anySolo || pads[(size_t) r].solo); };

    // ---- Fills ----------------------------------------------------------------
    if (fill.scheduled && tick > fill.end) fill.scheduled = false;

    const int64_t bar = kTicksBar;
    auto fillTicks = [] (int idx) { return (int64_t) std::llround ((idx >= 0 ? fills()[(size_t) idx].length : 16.0) * kTicks16); };

    if (! fill.scheduled && fillArmed.load())
    {
        // Manual: random picks stay within one bar; a chosen fill can be any length.
        const int idx = pickFill (s.fillChoice, s.fillChoice >= FirstFill ? 1e9 : 16.0);
        const int64_t L = fillTicks (idx);
        int64_t start, end;
        if (L <= bar) { end = ((rel + L + bar - 1) / bar) * bar; start = end - L; }
        else          { start = ((rel + bar - 1) / bar) * bar; end = start + L; }
        startFill (idx, start + patternStartTick, end + patternStartTick);
        fillArmed = false;
    }

    if (! fill.scheduled && s.autoFillEvery > 0)
    {
        const int64_t phrase = (int64_t) s.autoFillEvery * bar;
        if (rel % phrase == 0 || autoPick == -2) autoPick = pickFill (s.fillChoice, s.autoFillEvery * 16.0);
        const int64_t L = fillTicks (autoPick);
        if ((rel + L) % phrase == 0)
        {
            startFill (autoPick, tick, tick + L);
            autoPick = -2;
        }
    }

    const bool inFill = fill.scheduled && tick >= fill.start && tick < fill.end;
    const FillDef* fd = fill.scheduled && fill.index >= 0 ? &fills()[(size_t) fill.index] : nullptr;

    if (fd != nullptr && tick >= fill.start && tick <= fill.end)
    {
        for (const auto& h : fd->hits)
        {
            const double ht = (double) fill.start + h.at * kTicks16;
            if (ht < (double) tick || ht >= (double) tick + 1.0 || ! audible (h.pad)) continue;
            TriggerEvent e;
            e.sample = (int64_t) std::llround (when + (ht - (double) tick) * spt + h.nudgeMs * sr / 1000.0);
            e.pad = h.pad;
            e.velocity = std::clamp (h.velocity, 1.0f, 127.0f);
            e.stepSeconds = kTicks16 * spt / sr;
            e.hasStep = true;
            e.step.pitch = h.pitch;
            push (e);
        }
    }
    auto mutedByFill = [&] (int pad)
    {
        if (fd == nullptr || ! inFill) return false;
        const double pos = (double) (tick - fill.start) / kTicks16;
        for (const auto& m : fd->mutes)
            if (m.pad == pad && pos >= m.from && pos < m.to) return true;
        return false;
    };

    const auto& G = grooveList[(size_t) std::clamp (s.groove, 0, (int) grooveList.size() - 1)];

    for (int r = 0; r < kPads; ++r)
    {
        const auto& row = P->rows[(size_t) r];
        const int rt = resTicks (row.res);
        int idx;
        if (row.loopLength > 0)
        {
            if (rel % rt) continue;
            idx = (int) ((rel / rt) % row.loopLength);
        }
        else
        {
            if (pt % rt) continue;
            idx = (int) (pt / rt);
            if (idx >= P->stepCount (r)) continue;
        }

        if (mutedByFill (r)) continue;

        const Step* st = nullptr;
        if (auto it = row.steps.find (idx); it != row.steps.end()) st = &it->second;

        if (r == 0 && s.skip > 0 && rt == kTicks16 && row.loopLength == 0)
        {
            const int q = idx % 16, base = idx - q;
            if ((q == 12 && s.skip >= .33) || (q == 4 && s.skip >= .66) || (q == 8 && s.skip >= .5)) st = nullptr;
            if (q == 10 && s.skip >= .5 && st == nullptr)
                if (auto it = row.steps.find (base + 8); it != row.steps.end()) st = &it->second;
        }

        if (st == nullptr || ! audible (r)) continue;
        if (! st->cond.passes (loop, inFill)) continue;
        if (st->probability < 100)
        {
            probState ^= probState << 13; probState ^= probState >> 17; probState ^= probState << 5;
            if ((probState % 100u) >= (uint32_t) st->probability) continue;
        }

        double tm = when;
        double v = st->velocity;
        if (pads[(size_t) r].followGroove && s.grooveAmount > 0)
        {
            const double sw = 0.5 + (G.swing - 0.5) * s.grooveAmount;
            tm += swingOffsetTicks (pt, sw, 2 * kTicks16) * spt;
            const int q = (int) ((pt / kTicks16) % 4);
            v *= 1.0 - (1.0 - G.velocity[(size_t) q]) * std::min (1.0, s.grooveAmount);
            if (pt % kTicks16 == 0) tm += G.late[(size_t) q] * kTicks16 * spt * s.grooveAmount;
        }
        if (s.humanize > 0)
        {
            tm += (hashRandom (s.seed * 7919u + (uint32_t) r * 131u + (uint32_t) idx * 7u) * 2 - 1) * 0.012 * s.humanize * sr;
            v += (hashRandom (s.seed * 104729u + (uint32_t) r * 17u + (uint32_t) idx * 3u) * 2 - 1) * 25 * s.humanize;
        }
        tm += st->nudgeMs * sr / 1000.0;
        if (st->accent) v = v * (1.0 + pads[(size_t) r].accentBoost) + 10;
        v = std::clamp (v, 1.0, 127.0);

        const int n = std::clamp (st->ratchet, 1, 8);
        const double stepSamples = rt * spt;
        for (int k = 0; k < n; ++k)
        {
            TriggerEvent e;
            e.sample = (int64_t) std::llround (tm + k * stepSamples / n);
            e.pad = r;
            e.velocity = (float) (k ? v * (1.0 - 0.08 * k) : v);
            e.stepSeconds = stepSamples / n / sr;
            e.stepIndex = idx;
            e.hasStep = true;
            e.step = *st;
            push (e);
        }
    }
}
} // namespace ps
