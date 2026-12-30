// Core recording: analyse a long recording, fill the pads from it, step through alternatives,
// retake a pad as another type, drop a specific sound onto a pad, and preview sounds.
#include "PluginProcessor.h"

using namespace ps;
using chopper::SoundType;

PullupSelectaProcessor::~PullupSelectaProcessor()
{
    syncTimer.stopTimer();
    cancelCoreAnalysis();
    joinCoreThread();
}

std::vector<SoundType> PullupSelectaProcessor::corePadRoles()
{
    using T = SoundType;
    return {
        T::LowHit,   // Kick
        T::MidHit,   // Snare
        T::Click,    // Rim
        T::MidHit,   // Clap
        T::HighHit,  // C.Hat (the shorter of the two hats)
        T::HighHit,  // O.Hat (the longer one)
        T::Shaker,   // Shaker
        T::TonalHit, // Block
        T::LowHit,   // Kick 2
        T::MidHit,   // Snare 2
        T::TonalHit, // Tom Hi (the higher of the two toms)
        T::TonalHit, // Tom Lo
        T::TonalHit, // Conga
        T::Tone,     // Cowbell
        T::Shaker,   // Ride
        T::Texture,  // Crash
    };
}

juce::String PullupSelectaProcessor::padRoleName (int pad)
{
    const auto roles = corePadRoles();
    return juce::isPositiveAndBelow (pad, (int) roles.size()) ? juce::String (chopper::typeName (roles[(size_t) pad])) : juce::String();
}

juce::String PullupSelectaProcessor::coreStage() const
{
    const juce::ScopedLock sl (coreStageLock);
    return coreStageText;
}

void PullupSelectaProcessor::cancelCoreAnalysis() { coreCancel = true; }

void PullupSelectaProcessor::joinCoreThread()
{
    if (coreThread.joinable()) coreThread.join();
}

void PullupSelectaProcessor::analyseCore (const juce::File& file, std::function<void (juce::String)> done)
{
    if (coreRunning) { if (done) done ("Already analysing a recording."); return; }
    joinCoreThread();
    coreRunning = true;
    coreCancel = false;
    coreProgress = 0.f;
    {
        const juce::ScopedLock sl (coreStageLock);
        coreStageText = "Reading " + file.getFileName();
    }

    chopper::AnalysisSettings st;
    st.sensitivity = coreSensitivity;
    st.diversity = coreVariety;
    st.numSlots = kPads;

    coreThread = std::thread ([this, file, st, done, alive = std::weak_ptr<int> (lifetime)]
    {
        struct Sink : chopper::ProgressSink
        {
            PullupSelectaProcessor& p;
            explicit Sink (PullupSelectaProcessor& pp) : p (pp) {}
            void setProgress (float v, const char* stage) override
            {
                p.coreProgress = v;
                const juce::ScopedLock sl (p.coreStageLock);
                p.coreStageText = stage;
            }
            bool shouldCancel() const override { return p.coreCancel.load(); }
        } sink (*this);

        auto session = std::make_shared<chopper::ChopperSession>();
        session->setRoleTemplate (corePadRoles());
        juce::String err;
        if (session->analyse (file, st, &sink, err))
        {
            // Put the higher tom on Tom Hi and the shorter hat on the closed hat.
            const auto& r = session->getResult();
            auto feat = [&r] (const chopper::KitSlot& k) { return k.sliceIndex() >= 0 ? &r.slices[(size_t) k.sliceIndex()].features : nullptr; };
            auto kit = r.kit;
            if (kit.size() >= 12)
            {
                auto* a = feat (kit[10]); auto* b = feat (kit[11]);
                if (a && b && a->pitchHz > 0 && b->pitchHz > 0 && a->pitchHz < b->pitchHz) { session->setSlot (10, kit[11]); session->setSlot (11, kit[10]); }
                auto* c = feat (kit[4]); auto* o = feat (kit[5]);
                if (c && o && c->durationSec > o->durationSec) { session->setSlot (4, kit[5]); session->setSlot (5, kit[4]); }
            }
        }
        else session.reset();

        juce::MessageManager::callAsync ([this, alive, session, err, done]
        {
            if (alive.expired()) return;
            if (session) { core = session; padFromCore.fill (false); coreLayer.fill (-1); }
            coreRunning = false;
            if (done) done (session ? juce::String() : err);
        });
    });
}

juce::String PullupSelectaProcessor::coreSliceLabel (int sliceIndex) const
{
    if (! core || ! juce::isPositiveAndBelow (sliceIndex, (int) core->getResult().slices.size())) return {};
    const auto& r = core->getResult();
    const auto& s = r.slices[(size_t) sliceIndex];
    const double t = s.onsetSample / r.sampleRate;
    const int m = (int) (t / 60);
    return juce::String (chopper::typeName (s.type)) + " " + juce::String (m) + ":" + juce::String (t - m * 60, 1).paddedLeft ('0', 4);
}

static int onsetOf (const juce::AudioBuffer<float>& b);

juce::String PullupSelectaProcessor::renderCoreSound (int pad, int choice, bool withLayer, SampleData& out)
{
    // Raw slice first; Fit to role (or the plain level match) is applied below
    chopper::LevelSettings raw;
    raw.mode = chopper::LevelSettings::Mode::Off;
    raw.rumbleFilter = false;
    const auto& slot0 = core->getResult().kit[(size_t) pad];
    if (! juce::isPositiveAndBelow (choice, (int) slot0.candidates.size())) return "No such choice.";
    auto a = core->renderSlice (slot0.candidates[(size_t) choice], raw);
    if (! a.isValid())
        return core->getSourceFile().existsAsFile() ? "Couldn't read " + core->getSourceFile().getFileName() + "."
                                                    : core->getSourceFile().getFileName() + " has moved or been deleted, so its sounds can't be loaded. Load it again to use it.";
    {
        // Memory: keep at most 3.5 s per sound (10 s for textures), ending with a short fade
        const auto role = core->getResult().kit[(size_t) pad].role;
        const int maxN = (int) (a.sampleRate * (role == SoundType::Texture ? 10.0 : 3.5));
        if (a.buffer.getNumSamples() > maxN)
        {
            a.buffer.setSize (a.buffer.getNumChannels(), maxN, true);
            const int fade = juce::jmin (maxN, (int) (a.sampleRate * 0.008));
            for (int c = 0; c < a.buffer.getNumChannels(); ++c) a.buffer.applyGainRamp (c, maxN - fade, fade, 1.f, 0.f);
        }
        // Layer: a second choice from the recording under this one, onsets lined up, 4 dB down
        const auto& slot = core->getResult().kit[(size_t) pad];
        const int li = coreLayer[(size_t) pad];
        if (withLayer && li >= 0 && li < (int) slot.candidates.size() && li != choice)
        {
            auto la = core->renderSlice (slot.candidates[(size_t) li], raw);
            if (la.isValid() && std::abs (la.sampleRate - a.sampleRate) < 1)
            {
                const int oa = onsetOf (a.buffer), ol = onsetOf (la.buffer);
                float pa = 0, pl = 0;
                for (int c = 0; c < a.buffer.getNumChannels(); ++c) pa = juce::jmax (pa, a.buffer.getMagnitude (c, 0, a.buffer.getNumSamples()));
                for (int c = 0; c < la.buffer.getNumChannels(); ++c) pl = juce::jmax (pl, la.buffer.getMagnitude (c, 0, la.buffer.getNumSamples()));
                const float g = pl > 1e-6f ? pa / pl * juce::Decibels::decibelsToGain (-4.f) : 0.f;
                for (int c = 0; c < a.buffer.getNumChannels(); ++c)
                {
                    const float* src = la.buffer.getReadPointer (juce::jmin (c, la.buffer.getNumChannels() - 1));
                    for (int i = 0; i < a.buffer.getNumSamples(); ++i)
                    {
                        const int j = i - oa + ol;
                        if (j >= 0 && j < la.buffer.getNumSamples()) a.buffer.addSample (c, i, src[j] * g);
                    }
                }
            }
        }
        // Key: move kicks, toms and tones to the nearest note of the track's key (at most a semitone)
        if (withLayer) coreKeyShift[(size_t) pad] = 0;
        if (coreKey >= 0 && (role == SoundType::LowHit || role == SoundType::TonalHit || role == SoundType::Tone))
        {
            float conf = 0;
            const float hz = role == SoundType::LowHit ? detectPitch (a.buffer, a.sampleRate, 35.f, 160.f, conf)
                                                       : detectPitch (a.buffer, a.sampleRate, 60.f, 1000.f, conf);
            if (conf >= 0.5f && hz > 0)
            {
                const float st = semitonesToKey (hz, coreKey);
                resampleBySemitones (a.buffer, st);
                if (withLayer) coreKeyShift[(size_t) pad] = st;
            }
        }
        if (coreFitToRole) fitToRole (a.buffer, a.sampleRate, role, coreSpanDb, corePunch, role == SoundType::LowHit ? coreSub : 0.f);
        else
        {
            chopper::LevelSettings ls; // the plain spectral-slope level match, as before Fit to role
            chopper::LevelMatcher::process (a.buffer.getArrayOfWritePointers(), a.buffer.getNumChannels(), a.buffer.getNumSamples(), a.sampleRate, ls, role);
        }
    }
    SampleData d;
    d.sampleRate = a.sampleRate;
    const int n = a.buffer.getNumSamples();
    d.left.assign (a.buffer.getReadPointer (0), a.buffer.getReadPointer (0) + n);
    if (a.buffer.getNumChannels() > 1) d.right.assign (a.buffer.getReadPointer (1), a.buffer.getReadPointer (1) + n);
    out = std::move (d);
    return {};
}

juce::String PullupSelectaProcessor::applyCorePad (int pad)
{
    if (! core) return "Load a core recording first.";
    if (! juce::isPositiveAndBelow (pad, kPads)) return {};
    const int idx = core->getResult().kit.size() > (size_t) pad ? core->getResult().kit[(size_t) pad].sliceIndex() : -1;
    if (idx < 0) return "Nothing in the recording suits pad " + juce::String (pad + 1) + ".";

    const bool wasFromCore = padFromCore[(size_t) pad];
    SampleData d;
    if (auto err = renderCoreSound (pad, core->getResult().kit[(size_t) pad].selected, true, d); err.isNotEmpty()) return err;
    const double lenMs = 1000.0 * d.frames() / d.sampleRate;
    auto set = makeSampleSet (std::move (d), sampler.params[(size_t) pad].vintage);
    // Round robin / velocity layers taken from the recording: the next choices after the pad's own
    std::vector<std::shared_ptr<const SampleSet>> vars;
    {
        const auto& slot = core->getResult().kit[(size_t) pad];
        for (int c = 0; c < (int) slot.candidates.size() && (int) vars.size() < coreVariations[(size_t) pad]; ++c)
        {
            if (c == slot.selected || c == coreLayer[(size_t) pad]) continue;
            SampleData vd;
            if (renderCoreSound (pad, c, false, vd).isEmpty()) vars.push_back (makeSampleSet (std::move (vd), sampler.params[(size_t) pad].vintage));
        }
    }
    const auto label = coreSliceLabel (idx).substring (0, 16).toStdString();
    edit ([&]
    {
        sampler.samples[(size_t) pad] = std::move (set);
        sampler.layers[(size_t) pad] = std::move (vars);
        auto& p = sampler.params[(size_t) pad];
        // Fit to role has already balanced the sound, so a pad newly filled from the recording starts at an even level
        // (the built-in kit's per-pad levels would turn hats and shakers down twice)
        if (! wasFromCore && coreFitToRole) p.level = 0.8f;
        p.name = label;
        p.start = 0; p.end = 1;
        p.sliceOn = false; p.reverse = false;
        p.decayMs = (float) std::max ((double) p.decayMs, lenMs + 50.0); // let the whole sound play
    });
    padFromCore[(size_t) pad] = true;
    return {};
}

juce::String PullupSelectaProcessor::buildKitFromCore (int which)
{
    if (! core) return "Load a core recording first.";
    const int a = which == 2 ? 8 : 0, b = which == 1 ? 8 : kPads;
    int done = 0;
    juce::String firstProblem;
    for (int p = a; p < b; ++p)
    {
        const auto msg = applyCorePad (p);
        if (msg.isEmpty()) ++done;
        else if (firstProblem.isEmpty()) firstProblem = msg;
    }
    juce::String out;
    if (done > 0) out << "Filled pads " << a + 1 << "-" << b << " from " << core->getSourceFile().getFileName() << ".";
    if (firstProblem.isNotEmpty()) out << (out.isEmpty() ? "" : " ") << firstProblem;
    return out;
}

juce::String PullupSelectaProcessor::stepCoreAlternative (int pad, int delta)
{
    if (! core) return "Load a core recording first.";
    core->stepAlternative (pad, delta);
    const auto msg = applyCorePad (pad);
    if (msg.isNotEmpty()) return msg;
    const auto& k = core->getResult().kit[(size_t) pad];
    return "Pad " + juce::String (pad + 1) + ": " + coreSliceLabel (k.sliceIndex()) + " (choice " + juce::String (k.selected + 1)
         + " of " + juce::String ((int) k.candidates.size()) + ")";
}

juce::String PullupSelectaProcessor::setCoreChoice (int pad, int choice)
{
    if (! core || ! juce::isPositiveAndBelow (pad, kPads)) return {};
    auto k = core->getResult().kit[(size_t) pad];
    if (! juce::isPositiveAndBelow (choice, (int) k.candidates.size())) return {};
    k.selected = choice;
    if (coreLayer[(size_t) pad] == choice) coreLayer[(size_t) pad] = -1;
    core->setSlot (pad, k);
    const auto msg = applyCorePad (pad);
    return msg.isNotEmpty() ? msg : "Pad " + juce::String (pad + 1) + ": " + coreSliceLabel (k.sliceIndex()) + " (choice " + juce::String (choice + 1)
                                     + " of " + juce::String ((int) k.candidates.size()) + ")";
}

juce::String PullupSelectaProcessor::retakeAs (int pad, SoundType type)
{
    if (! core) return "Load a core recording first.";
    auto k = core->pickForRole (pad, type);
    if (k.candidates.empty()) return "No " + juce::String (chopper::typeName (type)) + " sounds in this recording.";
    coreLayer[(size_t) pad] = -1; // new candidates: the old layer index means something else now
    core->setSlot (pad, k);
    const auto msg = applyCorePad (pad);
    return msg.isNotEmpty() ? msg : "Pad " + juce::String (pad + 1) + " retaken as " + chopper::typeName (type) + ": " + coreSliceLabel (k.sliceIndex()) + ".";
}

juce::String PullupSelectaProcessor::assignCoreSlice (int pad, int sliceIndex)
{
    if (! core || ! juce::isPositiveAndBelow (pad, kPads)) return {};
    if (! juce::isPositiveAndBelow (sliceIndex, (int) core->getResult().slices.size())) return {};
    auto k = core->getResult().kit[(size_t) pad];
    k.candidates.erase (std::remove (k.candidates.begin(), k.candidates.end(), sliceIndex), k.candidates.end());
    k.candidates.insert (k.candidates.begin(), sliceIndex);
    k.selected = 0;
    coreLayer[(size_t) pad] = -1;
    core->setSlot (pad, k);
    const auto msg = applyCorePad (pad);
    return msg.isNotEmpty() ? msg : "Pad " + juce::String (pad + 1) + ": " + coreSliceLabel (sliceIndex) + ".";
}

void PullupSelectaProcessor::auditionCoreSlice (int sliceIndex)
{
    if (! core) return;
    auto a = core->renderSlice (sliceIndex);
    if (! a.isValid()) return;
    auto d = std::make_shared<SampleData>();
    d->sampleRate = a.sampleRate;
    const int n = a.buffer.getNumSamples();
    d->left.assign (a.buffer.getReadPointer (0), a.buffer.getReadPointer (0) + n);
    if (a.buffer.getNumChannels() > 1) d->right.assign (a.buffer.getReadPointer (1), a.buffer.getReadPointer (1) + n);
    std::shared_ptr<const SampleData> c = d;
    retiredPreviews.push_back (c); // kept here until the audio thread lets go, so it never frees one
    {
        const juce::ScopedLock al (auditionLock);
        preview = c;
        previewNew = true;
    }
    collectRetired();
}

void PullupSelectaProcessor::useSynthKit()
{
    for (int p = 0; p < kPads; ++p) restorePlaceholder (p);
}

namespace
{
    // RBJ biquad, applied offline
    struct Biquad
    {
        double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0;
        static Biquad make (int type, double f, double q, double gainDb, double sr)
        {
            Biquad o;
            const double w = 2 * juce::MathConstants<double>::pi * juce::jlimit (10.0, sr * 0.45, f) / sr, cw = std::cos (w), sw = std::sin (w);
            const double A = std::pow (10.0, gainDb / 40.0), al = sw / (2 * q);
            double b0, b1, b2, a0, a1, a2;
            switch (type)
            {
                case 0: b0 = (1 + cw) / 2; b1 = -(1 + cw); b2 = (1 + cw) / 2; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;      // high-pass
                case 1: b0 = (1 - cw) / 2; b1 = 1 - cw; b2 = (1 - cw) / 2; a0 = 1 + al; a1 = -2 * cw; a2 = 1 - al; break;          // low-pass
                case 2: b0 = 1 + al * A; b1 = -2 * cw; b2 = 1 - al * A; a0 = 1 + al / A; a1 = -2 * cw; a2 = 1 - al / A; break;   // peak
                case 4: { const double s2 = 2 * std::sqrt (A) * al;                                                              // high shelf
                    b0 = A * ((A + 1) + (A - 1) * cw + s2); b1 = -2 * A * ((A - 1) + (A + 1) * cw); b2 = A * ((A + 1) + (A - 1) * cw - s2);
                    a0 = (A + 1) - (A - 1) * cw + s2; a1 = 2 * ((A - 1) - (A + 1) * cw); a2 = (A + 1) - (A - 1) * cw - s2; break; }
                default: { const double s2 = 2 * std::sqrt (A) * al;                                                              // low shelf
                    b0 = A * ((A + 1) - (A - 1) * cw + s2); b1 = 2 * A * ((A - 1) - (A + 1) * cw); b2 = A * ((A + 1) - (A - 1) * cw - s2);
                    a0 = (A + 1) + (A - 1) * cw + s2; a1 = -2 * ((A - 1) + (A + 1) * cw); a2 = (A + 1) + (A - 1) * cw - s2; }
            }
            o.b0 = b0 / a0; o.b1 = b1 / a0; o.b2 = b2 / a0; o.a1 = a1 / a0; o.a2 = a2 / a0;
            return o;
        }
        void run (float* x, int n) const
        {
            double z1 = 0, z2 = 0;
            for (int i = 0; i < n; ++i)
            {
                const double in = x[i], out = b0 * in + z1;
                z1 = b1 * in - a1 * out + z2;
                z2 = b2 * in - a2 * out;
                x[i] = (float) out;
            }
        }
    };
}

static int onsetOf (const juce::AudioBuffer<float>& b)
{
    float pk = 0;
    for (int c = 0; c < b.getNumChannels(); ++c) pk = juce::jmax (pk, b.getMagnitude (c, 0, b.getNumSamples()));
    for (int i = 0; i < b.getNumSamples(); ++i)
        for (int c = 0; c < b.getNumChannels(); ++c)
            if (std::abs (b.getSample (c, i)) >= 0.1f * pk) return i;
    return 0;
}

float PullupSelectaProcessor::detectPitch (const juce::AudioBuffer<float>& b, double sr, float lo, float hi, float& confidence)
{
    // Normalised autocorrelation of the body (from 10 ms after the onset, up to 250 ms), mono
    confidence = 0;
    const int start = onsetOf (b) + (int) (0.010 * sr);
    const int len = juce::jmin (b.getNumSamples() - start, (int) (0.25 * sr));
    const int minLag = (int) (sr / hi), maxLag = (int) (sr / lo);
    if (len < maxLag * 2 || minLag < 2) return 0;
    std::vector<float> x ((size_t) len);
    for (int i = 0; i < len; ++i)
    {
        float v = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) v += b.getSample (c, start + i);
        x[(size_t) i] = v;
    }
    const int win = len - maxLag - 2;
    double e0 = 0;
    for (int i = 0; i < win; ++i) e0 += (double) x[(size_t) i] * x[(size_t) i];
    if (e0 < 1e-9) return 0;
    std::vector<double> r ((size_t) maxLag + 2, 0.0);
    for (int lag = minLag; lag <= maxLag + 1; ++lag)
    {
        double acc = 0, el = 0;
        for (int i = 0; i < win; ++i) { acc += (double) x[(size_t) i] * x[(size_t) (i + lag)]; el += (double) x[(size_t) (i + lag)] * x[(size_t) (i + lag)]; }
        r[(size_t) lag] = acc / std::sqrt (e0 * el + 1e-12);
    }
    // First strong peak (avoids octave errors from later, slightly higher peaks)
    double globalMax = 0;
    for (int lag = minLag; lag <= maxLag; ++lag) globalMax = std::max (globalMax, r[(size_t) lag]);
    double best = 0;
    int bestLag = 0;
    for (int lag = minLag + 1; lag <= maxLag; ++lag)
        if (r[(size_t) lag] >= r[(size_t) lag - 1] && r[(size_t) lag] >= r[(size_t) lag + 1] && r[(size_t) lag] >= 0.9 * globalMax) { best = r[(size_t) lag]; bestLag = lag; break; }
    if (bestLag == 0) return 0;
    // Parabolic interpolation for a fractional lag
    const double a = r[(size_t) bestLag - 1], m = r[(size_t) bestLag], c2 = r[(size_t) bestLag + 1];
    const double den = a - 2 * m + c2;
    const double lagF = bestLag + (std::abs (den) > 1e-12 ? 0.5 * (a - c2) / den : 0.0);
    confidence = (float) best;
    return (float) (sr / lagF);
}

float PullupSelectaProcessor::semitonesToKey (float hz, int key)
{
    // key: 0-11 = C..B minor, 12-23 = C..B major. Nearest note of that scale, in semitones (within +-1).
    if (hz <= 0 || key < 0) return 0;
    static const int minor[] { 0, 2, 3, 5, 7, 8, 10 }, major[] { 0, 2, 4, 5, 7, 9, 11 };
    const int root = key % 12;
    const int* sc = key < 12 ? minor : major;
    const double midi = 69 + 12 * std::log2 (hz / 440.0);
    double bestD = 99;
    for (int oct = -1; oct <= 11; ++oct)
        for (int k = 0; k < 7; ++k)
        {
            const double note = oct * 12 + root + sc[k];
            if (std::abs (note - midi) < std::abs (bestD)) bestD = note - midi;
        }
    return (float) bestD;
}

juce::StringArray PullupSelectaProcessor::keyNames()
{
    static const char* n[] { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" };
    juce::StringArray a;
    for (int i = 0; i < 12; ++i) a.add (juce::String (n[i]) + " minor");
    for (int i = 0; i < 12; ++i) a.add (juce::String (n[i]) + " major");
    return a;
}

void PullupSelectaProcessor::resampleBySemitones (juce::AudioBuffer<float>& b, float st)
{
    if (std::abs (st) < 0.01f) return;
    const double ratio = std::pow (2.0, st / 12.0); // > 1 = higher and shorter
    const int n = b.getNumSamples(), m = juce::jmax (2, (int) (n / ratio));
    juce::AudioBuffer<float> out (b.getNumChannels(), m);
    for (int c = 0; c < b.getNumChannels(); ++c)
    {
        const float* in = b.getReadPointer (c);
        float* o = out.getWritePointer (c);
        for (int i = 0; i < m; ++i)
        {
            const double pos = i * ratio;
            const int i0 = (int) pos;
            const float fr = (float) (pos - i0);
            o[i] = i0 + 1 < n ? in[i0] + (in[i0 + 1] - in[i0]) * fr : (i0 < n ? in[i0] : 0.f);
        }
    }
    b = std::move (out);
}

juce::String PullupSelectaProcessor::fitToRole (juce::AudioBuffer<float>& b, double sr, SoundType role, float spanDb, float punch, float sub)
{
    // 1. Filter toward the role (never lower than the level matcher's rumble high-pass for the type)
    std::vector<Biquad> f;
    juce::String desc;
    const double q = 0.707;
    switch (role)
    {
        case SoundType::LowHit:   f = { Biquad::make (0, 25, q, 0, sr), Biquad::make (1, 3000, q, 0, sr), Biquad::make (3, 80, q, 3, sr) }; desc = "HP 25 Hz, LP 3 kHz, +3 dB at 80 Hz"; break;
        case SoundType::MidHit:   f = { Biquad::make (0, 90, q, 0, sr), Biquad::make (2, 220, 1.0, 2, sr), Biquad::make (1, 11000, q, 0, sr) }; desc = "HP 90 Hz, +2 dB at 220 Hz, LP 11 kHz"; break;
        case SoundType::HighHit:  f = { Biquad::make (0, 2200, q, 0, sr) }; desc = "HP 2.2 kHz"; break;
        case SoundType::Click:    f = { Biquad::make (0, 250, q, 0, sr), Biquad::make (2, 1600, 1.2, 3, sr), Biquad::make (1, 9000, q, 0, sr) }; desc = "HP 250 Hz, +3 dB at 1.6 kHz, LP 9 kHz"; break;
        case SoundType::TonalHit: f = { Biquad::make (0, 60, q, 0, sr), Biquad::make (1, 9000, q, 0, sr) }; desc = "HP 60 Hz, LP 9 kHz"; break;
        case SoundType::Shaker:   f = { Biquad::make (0, 1200, q, 0, sr), Biquad::make (1, 14000, q, 0, sr) }; desc = "HP 1.2 kHz, LP 14 kHz"; break;
        case SoundType::Tone:     f = { Biquad::make (0, 150, q, 0, sr), Biquad::make (1, 10000, q, 0, sr) }; desc = "HP 150 Hz, LP 10 kHz"; break;
        case SoundType::Texture:  f = { Biquad::make (0, 80, q, 0, sr), Biquad::make (1, 6000, q, 0, sr) }; desc = "80 Hz to 6 kHz"; break;
        default: break;
    }
    const int n = b.getNumSamples(), nc = b.getNumChannels();
    for (int c = 0; c < nc; ++c) for (auto& bq : f) bq.run (b.getWritePointer (c), n);
    if (n < 16) return desc;
    float pk0 = 0;
    for (int c = 0; c < nc; ++c) pk0 = juce::jmax (pk0, b.getMagnitude (c, 0, n));
    if (pk0 < 1e-6f) return desc;

    // 2. Sub under the kick: a sine at the kick's own fundamental with a short pitch drop, from its onset
    if (role == SoundType::LowHit && sub > 0.001f)
    {
        float conf = 0;
        float f0 = detectPitch (b, sr, 35.f, 110.f, conf);
        if (conf < 0.4f || f0 <= 0) f0 = 50.f;
        while (f0 > 75.f) f0 *= 0.5f;   // the sub sits an octave down when the body is high
        while (f0 < 38.f) f0 *= 2.f;
        const int on = onsetOf (b);
        double ph = 0;
        for (int i = on; i < n; ++i)
        {
            const double t = (i - on) / sr;
            const double fr = f0 * (1.0 + 0.8 * std::exp (-t / 0.012));
            ph += 2 * juce::MathConstants<double>::pi * fr / sr;
            const double env = juce::jmin (1.0, t / 0.002) * std::exp (-t / 0.22);
            if (env < 1e-4 && t > 0.01) break;
            const float x = (float) (std::sin (ph) * env * sub * 0.8 * pk0);
            for (int c = 0; c < nc; ++c) b.addSample (c, i, x);
        }
        desc << ", sub " << juce::String (f0, 1) << " Hz";
    }

    // 3. Transient shaping: lift the attack, tighten the tail (fast vs slow envelope)
    float aDb = 0, sDb = 0;
    switch (role)
    {
        case SoundType::LowHit:   aDb = 6; sDb = 3; break;
        case SoundType::MidHit:   aDb = 6; sDb = 2; break;
        case SoundType::Click:    aDb = 4; sDb = 2; break;
        case SoundType::HighHit:  aDb = 3; sDb = 1; break;
        case SoundType::Shaker:   aDb = 2; sDb = 0; break;
        case SoundType::TonalHit: aDb = 4; sDb = 1; break;
        case SoundType::Tone:     aDb = 2; sDb = 0; break;
        default: break;
    }
    if (punch > 0.001f && aDb > 0)
    {
        const double fa = std::exp (-1.0 / (0.0005 * sr)), fr = std::exp (-1.0 / (0.040 * sr));
        const double sa = std::exp (-1.0 / (0.020 * sr));
        double ef = 0, es = 0;
        const int on = onsetOf (b), tailFrom = on + (int) (0.030 * sr);
        for (int i = 0; i < n; ++i)
        {
            double x = 0;
            for (int c = 0; c < nc; ++c) x = std::max (x, (double) std::abs (b.getSample (c, i)));
            ef = x > ef ? fa * ef + (1 - fa) * x : fr * ef + (1 - fr) * x;
            es = x > es ? sa * es + (1 - sa) * x : fr * es + (1 - fr) * x;
            const double diff = 20 * std::log10 ((ef + 1e-9) / (es + 1e-9));
            const double amt = juce::jlimit (0.0, 1.0, diff / 6.0);
            double gDb = aDb * punch * amt;
            if (i > tailFrom) gDb -= sDb * punch * (1 - amt);
            const float g = (float) std::pow (10.0, gDb / 20.0);
            for (int c = 0; c < nc; ++c) b.setSample (c, i, b.getSample (c, i) * g);
        }
        desc << ", attack +" << juce::String (aDb * punch, 1) << " dB";
    }

    // 4. Level by how loud the hit is: the loudest 30 ms, roughly K-weighted, not the whole sound's RMS
    const float target = attackTargetDb (role, spanDb);
    {
        juce::AudioBuffer<float> k (b);
        auto kHp = Biquad::make (0, 60, 0.5, 0, sr), kHs = Biquad::make (4, 1500, 0.707, 4, sr);
        for (int c = 0; c < nc; ++c) { kHp.run (k.getWritePointer (c), n); kHs.run (k.getWritePointer (c), n); }
        const float loud = loudestWindowDb (k, sr, 0.030);
        if (loud > -90.f) b.applyGain (juce::Decibels::decibelsToGain (target - loud));
    }

    // 5. Gentle compression: 3:1 from 8 dB under the peak, 3 ms attack, 80 ms release, then a -1 dBFS ceiling
    float peak = 0;
    for (int c = 0; c < nc; ++c) peak = juce::jmax (peak, b.getMagnitude (c, 0, n));
    if (peak > 1e-6f)
    {
        const float thr = peak * juce::Decibels::decibelsToGain (-8.f), ratio = 3.f;
        const float att = std::exp (-1.f / (float) (0.003 * sr)), rel = std::exp (-1.f / (float) (0.080 * sr));
        float env = 0;
        for (int i = 0; i < n; ++i)
        {
            float x = 0;
            for (int c = 0; c < nc; ++c) x = juce::jmax (x, std::abs (b.getSample (c, i)));
            env = x > env ? att * env + (1 - att) * x : rel * env + (1 - rel) * x;
            const float g = env > thr ? std::pow (thr / env, 1.f - 1.f / ratio) : 1.f;
            for (int c = 0; c < nc; ++c) b.setSample (c, i, b.getSample (c, i) * g);
        }
        float p2 = 0;
        for (int c = 0; c < nc; ++c) p2 = juce::jmax (p2, b.getMagnitude (c, 0, n));
        const float ceiling = juce::Decibels::decibelsToGain (-1.f);
        if (p2 > ceiling) b.applyGain (ceiling / p2);
    }
    return desc + ", hit level " + juce::String (target, 1) + " dB, 3:1 from 8 dB under the peak";
}

float PullupSelectaProcessor::attackTargetDb (SoundType role, float spanDb)
{
    // Loudest-30 ms targets at SPAN 24, relative to the kick; SPAN scales the spread
    float rel = 0;
    switch (role)
    {
        case SoundType::LowHit:   rel = 0; break;
        case SoundType::MidHit:   rel = -2; break;
        case SoundType::Click:    rel = -6; break;
        case SoundType::TonalHit: rel = -6; break;
        case SoundType::HighHit:  rel = -10; break;
        case SoundType::Tone:     rel = -8; break;
        case SoundType::Shaker:   rel = -12; break;
        case SoundType::Texture:  rel = -18; break;
        default:                  rel = -8; break;
    }
    return -9.f + rel * spanDb / 24.f;
}

float PullupSelectaProcessor::loudestWindowDb (const juce::AudioBuffer<float>& b, double sr, double seconds)
{
    const int n = b.getNumSamples(), w = juce::jmax (1, juce::jmin (n, (int) (seconds * sr)));
    std::vector<double> e ((size_t) n);
    for (int i = 0; i < n; ++i)
    {
        double s2 = 0;
        for (int c = 0; c < b.getNumChannels(); ++c) s2 += (double) b.getSample (c, i) * b.getSample (c, i);
        e[(size_t) i] = s2 / b.getNumChannels();
    }
    double acc = 0, best = 0;
    for (int i = 0; i < n; ++i)
    {
        acc += e[(size_t) i];
        if (i >= w) acc -= e[(size_t) (i - w)];
        best = std::max (best, acc / w);
    }
    return best > 1e-12 ? (float) (10 * std::log10 (best)) : -100.f;
}

void PullupSelectaProcessor::clearCore()
{
    cancelCoreAnalysis();
    core.reset();
    padFromCore.fill (false);
    coreLayer.fill (-1);
}

void PullupSelectaProcessor::renderPreview (float* L, float* R, int n)
{
    {
        const juce::ScopedTryLock al (auditionLock);
        if (al.isLocked() && previewNew)
        {
            // The sound already playing fades out over 5 ms while the new one starts
            if (previewPlaying) { previewOld = previewPlaying; previewOldPos = previewPos; previewOldGain = 1; }
            previewPlaying = preview; previewPos = 0; previewNew = false;
        }
    }
    const double fadeLen = juce::jmax (1.0, 0.005 * currentSampleRate);
    auto play = [&] (std::shared_ptr<const SampleData>& sp, double& pos, double* fadingGain)
    {
        if (! sp) return;
        const auto& d = *sp;
        const double inc = d.sampleRate / currentSampleRate;
        const int frames = d.frames();
        for (int i = 0; i < n; ++i)
        {
            const int i0 = (int) pos;
            if (i0 + 1 >= frames) { sp = nullptr; return; } // the reference is also held by retiredPreviews: no free here
            const float fr = (float) (pos - i0);
            float g = 0.9f * (float) juce::jmin (1.0, (frames - 1 - pos) / inc / fadeLen); // ends with a fade, never a cut
            if (fadingGain != nullptr)
            {
                *fadingGain -= 1.0 / fadeLen;
                if (*fadingGain <= 0) { sp = nullptr; return; }
                g *= (float) *fadingGain;
            }
            const float l = d.left[(size_t) i0] + (d.left[(size_t) i0 + 1] - d.left[(size_t) i0]) * fr;
            const float r = d.stereo() ? d.right[(size_t) i0] + (d.right[(size_t) i0 + 1] - d.right[(size_t) i0]) * fr : l;
            L[i] += l * g;
            if (R != L) R[i] += r * g;
            pos += inc;
        }
    };
    play (previewOld, previewOldPos, &previewOldGain);
    play (previewPlaying, previewPos, nullptr);
}

juce::String PullupSelectaProcessor::toggleCoreLayer (int pad, int choice)
{
    if (! core || ! juce::isPositiveAndBelow (pad, kPads)) return "Load a recording first.";
    const auto& slot = core->getResult().kit[(size_t) pad];
    if (choice == slot.selected) return "That choice is already the pad's sound. Shift-click another number to layer it.";
    if (! juce::isPositiveAndBelow (choice, (int) slot.candidates.size())) return {};
    coreLayer[(size_t) pad] = coreLayer[(size_t) pad] == choice ? -1 : choice;
    const auto msg = applyCorePad (pad);
    if (msg.isNotEmpty()) return msg;
    return coreLayer[(size_t) pad] < 0 ? "Layer removed from pad " + juce::String (pad + 1) + "."
                                       : "Choice " + juce::String (choice + 1) + " layered under pad " + juce::String (pad + 1) + ", 4 dB down, onsets lined up.";
}
