// Core recording: analyse a long recording, fill the pads from it, step through alternatives,
// retake a pad as another type, drop a specific sound onto a pad, and preview sounds.
#include "PluginProcessor.h"

using namespace ps;
using chopper::SoundType;

PullupSelectaProcessor::~PullupSelectaProcessor()
{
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
            if (session) { core = session; padFromCore.fill (false); }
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

juce::String PullupSelectaProcessor::applyCorePad (int pad)
{
    if (! core) return "Load a core recording first.";
    if (! juce::isPositiveAndBelow (pad, kPads)) return {};
    const int idx = core->getResult().kit.size() > (size_t) pad ? core->getResult().kit[(size_t) pad].sliceIndex() : -1;
    if (idx < 0) return "Nothing in the recording suits pad " + juce::String (pad + 1) + ".";

    // Raw slice first; Fit to role (or the plain level match) is applied below
    chopper::LevelSettings raw;
    raw.mode = chopper::LevelSettings::Mode::Off;
    raw.rumbleFilter = false;
    auto a = core->renderSlot (pad, raw);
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
        if (coreFitToRole) fitToRole (a.buffer, a.sampleRate, role, coreSpanDb);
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
    const double lenMs = 1000.0 * n / a.sampleRate;
    auto set = makeSampleSet (std::move (d), sampler.params[(size_t) pad].vintage);
    const auto label = coreSliceLabel (idx).substring (0, 16).toStdString();
    edit ([&]
    {
        sampler.samples[(size_t) pad] = std::move (set);
        auto& p = sampler.params[(size_t) pad];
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
    {
        const juce::ScopedLock al (auditionLock);
        preview = c;
        previewNew = true;
    }
    // Keep the last few alive here so the audio thread never frees one.
    previewKeep2 = previewKeep;
    previewKeep = c;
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

juce::String PullupSelectaProcessor::fitToRole (juce::AudioBuffer<float>& b, double sr, SoundType role, float spanDb)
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

    // 2. Gain staging: spectral-slope target with the chosen span (no extra rumble filter: done above)
    chopper::LevelSettings ls;
    ls.spanDb = spanDb;
    ls.rumbleFilter = false;
    auto rep = chopper::LevelMatcher::process (b.getArrayOfWritePointers(), nc, n, sr, ls, role);
    if (role == SoundType::Texture) b.applyGain (juce::Decibels::decibelsToGain (-8.f));   // sits behind the kit
    if (role == SoundType::TonalHit) b.applyGain (juce::Decibels::decibelsToGain (-3.f));

    // 3. Gentle compression: 3:1 from 8 dB under the peak, 3 ms attack, 80 ms release, then a -1 dBFS ceiling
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
    return desc + ", level target " + juce::String (rep.targetRmsDb, 1) + " dB RMS, 3:1 from 8 dB under the peak";
}

void PullupSelectaProcessor::clearCore()
{
    cancelCoreAnalysis();
    core.reset();
    padFromCore.fill (false);
}

void PullupSelectaProcessor::renderPreview (float* L, float* R, int n)
{
    {
        const juce::ScopedTryLock al (auditionLock);
        if (al.isLocked() && previewNew) { previewPlaying = preview; previewPos = 0; previewNew = false; }
    }
    if (! previewPlaying) return;
    const auto& d = *previewPlaying;
    const double inc = d.sampleRate / currentSampleRate;
    const int frames = d.frames();
    for (int i = 0; i < n; ++i)
    {
        const int i0 = (int) previewPos;
        if (i0 + 1 >= frames) { previewPlaying = nullptr; break; }
        const float fr = (float) (previewPos - i0);
        const float l = d.left[(size_t) i0] + (d.left[(size_t) i0 + 1] - d.left[(size_t) i0]) * fr;
        const float r = d.stereo() ? d.right[(size_t) i0] + (d.right[(size_t) i0 + 1] - d.right[(size_t) i0]) * fr : l;
        L[i] += l * 0.9f;
        if (R != L) R[i] += r * 0.9f;
        previewPos += inc;
    }
}
