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

void PinkNoise::reset (uint32_t seed)
{
    rng = seed ? seed : 0x1234567u;
    counter = 0;
    sum = 0;
    for (auto& r : rows) { r = white(); sum += r; }
}

double PinkNoise::white()
{
    rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5;
    return (double) rng / 4294967296.0 * 2.0 - 1.0; // uniform -1..1, variance 1/3
}

double PinkNoise::next()
{
    ++counter;
    int k = 0;
    while (k < 7 && ((counter >> k) & 1u) == 0) ++k;
    sum -= rows[k];
    rows[k] = white();
    sum += rows[k];
    return (sum + white()) / 1.7320508; // 9 uniform terms: variance 3 -> 1
}

double tempoSwingCap (double bpm)
{
    if (bpm <= 100) return 0.66;
    if (bpm <= 120) return 0.66 + (bpm - 100) / 20.0 * (0.625 - 0.66);
    if (bpm <= 135) return 0.625 + (bpm - 120) / 15.0 * (0.58 - 0.625);
    return 0.58;
}

void Sequencer::resetDrift (uint32_t seed, int64_t phrase)
{
    const uint32_t base = seed * 2654435761u + (uint32_t) phrase * 40503u;
    for (int r = 0; r < kPads; ++r)
    {
        driftT[(size_t) r].reset (base ^ (uint32_t) (r * 0x9E3779B1u + 1));
        driftV[(size_t) r].reset (base ^ (uint32_t) (r * 0x85EBCA77u + 7));
    }
    hand.reset (base ^ 0xC2B2AE3Du);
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

int64_t Sequencer::songTicks() const
{
    if (patterns == nullptr || ! song.active()) return 0;
    int64_t t = 0;
    for (int i = 0; i < song.count; ++i)
    {
        const auto& e = song.entries[(size_t) i];
        t += (int64_t) (*patterns)[(size_t) std::clamp (e.slot, 0, kSlots - 1)].ticks() * std::max (1, e.repeats);
    }
    return t;
}

void Sequencer::alignSong (int64_t tick)
{
    // Wherever the DAW starts or jumps to, play the song entry that belongs at that position
    const int64_t total = songTicks();
    if (total <= 0) return;
    int64_t pos = ((tick % total) + total) % total, cum = 0;
    for (int i = 0; i < song.count; ++i)
    {
        const auto& e = song.entries[(size_t) i];
        const int64_t len = (int64_t) (*patterns)[(size_t) std::clamp (e.slot, 0, kSlots - 1)].ticks() * std::max (1, e.repeats);
        if (pos < cum + len)
        {
            songIndex = i;
            slot = std::clamp (e.slot, 0, kSlots - 1);
            queued = -1;
            patternStartTick = tick - (pos - cum);
            return;
        }
        cum += len;
    }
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
        if (wasRunning) { queue.clear(); for (auto& p : playhead) p.store (-1); songEntry = -1; }
        if (wasRunning) { fill = {}; fillPlaying = false; busHighPassHz = 0; playingBar = -1; autoPick = -2; }
        wasRunning = false;
        running = false;
        return;
    }

    if (s.fillArm && ! lastArm) fillArmed = true;
    lastArm = s.fillArm;

    const double spt = sr * 60.0 / (t.bpm * kPPQ); // samples per tick
    curBpm = t.bpm;
    const double startTick = t.ppqPosition * kPPQ;

    if (wasRunning && songChanged) expectedTick = -1e9; // song edited while playing: realign
    if (! wasRunning || std::abs (startTick - expectedTick) > 2.0)
    {
        // Transport started, or the host jumped (loop, seek): realign to the song position.
        queue.clear();
        nextTick = (int64_t) std::ceil (startTick - 1e-6);
        patternStartTick = 0;
        if (queued.load() >= 0) { slot = queued.load(); queued = -1; }
        fill = {};
        autoPick = -2;
        songChanged = false;
        if (song.active()) alignSong (nextTick);
        resetDrift (s.seed, nextTick / (4 * kTicksBar)); // drift starts fresh wherever playback starts
        lastHandTick = -1;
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
    if (song.active())
    {
        songEntry = songIndex;
        const int64_t rel = (int64_t) std::floor (startTick) - patternStartTick;
        songRepeat = rel >= 0 ? (int) (rel / std::max (1, (*patterns)[(size_t) slot.load()].ticks())) : 0;
    }
    else songEntry = -1;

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

int Sequencer::pickFill (int choice, double maxLength, uint32_t key)
{
    const auto& all = fills();
    if (choice >= FirstFill) return std::min (choice - FirstFill, (int) all.size() - 1);
    if (choice == PatternFillSteps) return -1;
    const char* style = fillStyleForRandom (choice);
    int candidates[64], n = 0;
    for (int i = 0; i < (int) all.size() && n < 64; ++i)
        if ((style == nullptr || all[(size_t) i].style == style) && all[(size_t) i].length <= maxLength + 1e-9) candidates[n++] = i;
    if (n == 0) return -1;
    return candidates[std::min (n - 1, (int) (hashRandom (key) * n))];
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

    if (song.active() && pt == 0 && rel > 0)
    {
        // Song mode: after the entry's repeats, move on to the next entry (looping at the end)
        const auto& e = song.entries[(size_t) std::clamp (songIndex, 0, song.count - 1)];
        if (rel / P->ticks() >= std::max (1, e.repeats))
        {
            songIndex = (songIndex + 1) % song.count;
            slot = std::clamp (song.entries[(size_t) songIndex].slot, 0, kSlots - 1);
            queued = -1;
            patternStartTick = tick;
            rel = 0;
            pt = 0;
            P = &(*patterns)[(size_t) slot.load()];
            autoPick = -2;
        }
    }
    else if (pt == 0 && rel > 0 && queued.load() >= 0)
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
    // Drift restarts at each 4-loop phrase, so it never builds up and replays the same way
    if (pt == 0 && loop % 4 == 0) resetDrift (s.seed, loop / 4);
    const bool anySolo = std::any_of (pads.begin(), pads.end(), [] (const PadFlags& f) { return f.solo; });
    const auto audible = [&] (int r) { return ! pads[(size_t) r].mute && (! anySolo || pads[(size_t) r].solo); };

    // ---- Fills ----------------------------------------------------------------
    if (fill.scheduled && tick > fill.end) fill.scheduled = false;

    const int64_t bar = kTicksBar;
    auto fillTicks = [] (int idx) { return (int64_t) std::llround ((idx >= 0 ? fills()[(size_t) idx].length : 16.0) * kTicks16); };

    if (! fill.scheduled && fillArmed.load())
    {
        // Manual: random picks stay within one bar; a chosen fill can be any length.
        const int idx = pickFill (s.fillChoice, s.fillChoice >= FirstFill ? 1e9 : 16.0, s.seed * 0x9E3779B1u + (uint32_t) (tick / bar) * 7919u + 1u);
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
        if (rel % phrase == 0 || autoPick == -2) autoPick = pickFill (s.fillChoice, s.autoFillEvery * 16.0, s.seed * 0x9E3779B1u + (uint32_t) (tick / phrase) * 104729u + 2u);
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
            // Keyed on the seed, the row and the absolute step, so the same position always makes the same choice
            const double roll = hashRandom (s.seed * 2246822519u + (uint32_t) r * 3266489917u + (uint32_t) (tick / rt) * 668265263u);
            if (roll * 100.0 >= (double) st->probability) continue;
        }

        double tm = when;
        double v = st->velocity;
        if (pads[(size_t) r].followGroove && s.grooveAmount > 0)
        {
            const double sw = std::min (0.5 + (G.swing - 0.5) * s.grooveAmount, std::max (0.5, tempoSwingCap (curBpm)));
            tm += swingOffsetTicks (pt, sw, 2 * kTicks16) * spt;
            const int q = (int) ((pt / kTicks16) % 4);
            v *= 1.0 - (1.0 - G.velocity[(size_t) q]) * std::min (1.0, s.grooveAmount);
            if (pt % kTicks16 == 0) tm += G.late[(size_t) q] * kTicks16 * spt * s.grooveAmount;
        }
        if (s.humanize > 0)
        {
            // Research 04, 4.2: slow correlated (1/f) drift per lane plus a little white jitter, capped by tempo.
            // HUMANIZE 50% gives the research defaults; the kick is the clock and keeps its timing.
            static constexpr double A[] = { 0, 2.0, 3.0, 4.0, 3.0 }, B[] = { 0, 1.0, 1.5, 2.0, 2.0 };
            const int f = std::clamp (pads[(size_t) r].feel, 0, 4);
            const double k = std::min (2.0, s.humanize / 0.5);
            double drift = driftT[(size_t) r].next();
            if (f == Feel::Hat || f == Feel::Shaker)
            {
                if (lastHandTick != tick) { handValue = hand.next(); lastHandTick = tick; }
                drift = 0.5 * handValue + 0.8660254 * drift; // half shared with the other hand
            }
            const double white = hashRandom (s.seed * 7919u + (uint32_t) r * 131u + (uint32_t) (rel / rt) * 7u) * 2 - 1;
            const double maxMs = std::min (20.0, 0.15 * 15000.0 / curBpm);
            const double ms = std::clamp (k * (A[f] * drift + B[f] * white * 1.7320508), -maxMs, maxMs);
            tm += ms * sr / 1000.0;
            v += std::min (8.0, 4.0 * k) * (f == Feel::Kick ? 0.5 : 1.0) * driftV[(size_t) r].next();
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
