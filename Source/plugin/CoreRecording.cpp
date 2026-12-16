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

    auto a = core->renderSlot (pad);
    if (! a.isValid())
        return core->getSourceFile().existsAsFile() ? "Couldn't read " + core->getSourceFile().getFileName() + "."
                                                    : core->getSourceFile().getFileName() + " has moved or been deleted, so its sounds can't be loaded. Load it again to use it.";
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
