#include "PluginProcessor.h"
#include "PluginEditor.h"
#include "../engine/PatternTools.h"

using namespace ps;

namespace ID
{
static const juce::String master = "master", groove = "groove", grooveAmount = "grooveAmount", humanize = "humanize",
                          skip = "skip", fill = "fill", busComp = "busComp", rate = "rate", midiOut = "midiOut",
                          fillChoice = "fillChoice", autoFill = "autoFill";
}

juce::AudioProcessorValueTreeState::ParameterLayout PullupSelectaProcessor::createLayout()
{
    juce::StringArray grooveNames;
    for (auto& g : defaultGrooves()) grooveNames.add (g.name);

    using namespace juce;
    std::vector<std::unique_ptr<RangedAudioParameter>> p;
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::master, 1 }, "Master", NormalisableRange<float> (0.f, 1.f), 0.8f));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ID::groove, 1 }, "Groove", grooveNames, 2));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::grooveAmount, 1 }, "Groove amount", NormalisableRange<float> (0.f, 150.f, 1.f), 100.f));
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::humanize, 1 }, "Humanize", NormalisableRange<float> (0.f, 100.f, 1.f), 50.f)); // 50% = research defaults (1.15)
    p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { ID::skip, 1 }, "Skip", NormalisableRange<float> (0.f, 100.f, 1.f), 0.f));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ID::fill, 1 }, "Fill", false));
    juce::StringArray fillNames;
    for (auto& n : fillChoiceNames()) fillNames.add (juce::String::fromUTF8 (n.c_str()));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ID::fillChoice, 1 }, "Fill type", fillNames, 0));
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ID::autoFill, 1 }, "Auto fill",
                                                         juce::StringArray { "Auto fill: off", "Auto fill: every 4 bars", "Auto fill: every 8 bars", "Auto fill: every 16 bars" }, 0));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ID::busComp, 1 }, "Bus compressor", true));
    p.push_back (std::make_unique<AudioParameterBool> (ParameterID { ID::midiOut, 1 }, "MIDI out", true));
    // Rate: play at the DAW's tempo times a ratio, phase-locked to the DAW's bars (as in Nodal Selecta)
    p.push_back (std::make_unique<AudioParameterChoice> (ParameterID { ID::rate, 1 }, "Rate (x DAW tempo)", PullupSelectaProcessor::rateNames(), 2));
    // Per-pad controls the DAW can automate and map to a controller (1.15). They mirror the pad's own settings.
    for (int pad = 0; pad < kPads; ++pad)
    {
        const auto pre = "Pad " + juce::String (pad + 1) + " ";
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { padParamID (pad, 0), 1 }, pre + "Tune", NormalisableRange<float> (-24.f, 24.f, 0.01f), 0.f,
                                                             AudioParameterFloatAttributes().withLabel ("st")));
        NormalisableRange<float> dec (10.f, 4000.f); dec.setSkewForCentre (400.f);
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { padParamID (pad, 1), 1 }, pre + "Decay", dec, defaultPadParams (pad).decayMs,
                                                             AudioParameterFloatAttributes().withLabel ("ms")));
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { padParamID (pad, 2), 1 }, pre + "Level", NormalisableRange<float> (0.f, 1.f), defaultPadParams (pad).level));
        p.push_back (std::make_unique<AudioParameterFloat> (ParameterID { padParamID (pad, 3), 1 }, pre + "Pan", NormalisableRange<float> (-1.f, 1.f), 0.f));
        p.push_back (std::make_unique<AudioParameterBool> (ParameterID { padParamID (pad, 4), 1 }, pre + "Mute", false));
    }
    return { p.begin(), p.end() };
}

PullupSelectaProcessor::PullupSelectaProcessor()
    : AudioProcessor (makeBuses()),
      params (*this, nullptr, "Params", createLayout())
{
    for (int pad = 0; pad < kPads; ++pad)
        for (int k = 0; k < kPadAuto; ++k)
        {
            padRaw[(size_t) pad][(size_t) k] = params.getRawParameterValue (padParamID (pad, k));
            padParam[(size_t) pad][(size_t) k] = params.getParameter (padParamID (pad, k));
        }
    formats.registerBasicFormats();
    initPads();
    patterns[0] = presets()[(size_t) findPreset ("2-step garage")].pattern;
    patterns[1] = presets()[(size_t) findPreset ("Speed garage")].pattern;
    patterns[2] = presets()[(size_t) findPreset ("Bassline garage")].pattern;
    patterns[3] = presets()[(size_t) findPreset ("UK funky")].pattern;
    sequencer.setPatterns (&patterns);
    refreshBaselines();
    coreLayer.fill (-1);
    for (auto& row : padLast) for (auto& v : row) v = std::numeric_limits<float>::quiet_NaN();
    syncPadParamsToHost();
    retireReplaced();
    undoBase = currentUndoState();
    undoSeenCount = editCount;
    syncTimer.startTimerHz (15);
}

void PullupSelectaProcessor::initPads()
{
    for (int p = 0; p < kPads; ++p)
    {
        sampler.params[(size_t) p] = defaultPadParams (p);
        const auto& s = placeholderSounds()[(size_t) p];
        sampler.samples[(size_t) p] = makeSampleSet (synthesizePlaceholder (s.key), Vintage::Off, s.key);
    }
}

juce::AudioProcessor::BusesProperties PullupSelectaProcessor::makeBuses()
{
    auto b = BusesProperties().withOutput ("Main", juce::AudioChannelSet::stereo(), true);
    // Outputs 2-8 start disabled, so nothing changes until the DAW turns them on and pads are routed to them
    for (int o = 2; o <= Sampler::kMaxOuts; ++o) b = b.withOutput ("Out " + juce::String (o), juce::AudioChannelSet::stereo(), false);
    return b;
}

bool PullupSelectaProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo()) return false;
    for (int i = 1; i < layouts.outputBuses.size(); ++i)
        if (! layouts.outputBuses[i].isDisabled() && layouts.outputBuses[i] != juce::AudioChannelSet::stereo()) return false;
    return true;
}

static void putPcm (juce::ValueTree& t, const SampleData& d)
{
    const int ch = d.stereo() ? 2 : 1;
    juce::MemoryBlock mb ((size_t) d.frames() * (size_t) ch * sizeof (int16_t));
    auto* out = static_cast<int16_t*> (mb.getData());
    for (int f = 0; f < d.frames(); ++f)
        for (int c = 0; c < ch; ++c)
        {
            const float x = juce::jlimit (-1.f, 1.f, c == 0 ? d.left[(size_t) f] : d.right[(size_t) f]);
            *out++ = (int16_t) juce::roundToInt (x * 32767.f);
        }
    t.setProperty ("sr", d.sampleRate, nullptr).setProperty ("ch", ch, nullptr).setProperty ("pcm", mb, nullptr);
}

static bool getPcm (const juce::ValueTree& t, SampleData& d)
{
    const auto* mb = t.getProperty ("pcm").getBinaryData();
    const int ch = juce::jlimit (1, 2, (int) t.getProperty ("ch", 1));
    if (mb == nullptr || mb->getSize() < (size_t) ch * 2 * 2) return false;
    d.sampleRate = t.getProperty ("sr", 44100.0);
    const auto frames = mb->getSize() / ((size_t) ch * sizeof (int16_t));
    const auto* in = static_cast<const int16_t*> (mb->getData());
    d.left.resize (frames);
    if (ch == 2) d.right.resize (frames);
    for (size_t f = 0; f < frames; ++f)
    {
        d.left[f] = *in++ / 32767.f;
        if (ch == 2) d.right[f] = *in++ / 32767.f;
    }
    return true;
}

void PullupSelectaProcessor::setSong (const Song& s)
{
    song = s;
    song.count = juce::jlimit (0, Song::kMax, song.count);
    edit ([&] { sequencer.setSong (song); });
}

int PullupSelectaProcessor::layerCount (int pad) const { return (int) sampler.layers[(size_t) pad].size(); }

void PullupSelectaProcessor::clearLayers (int pad)
{
    coreVariations[(size_t) pad] = 0;
    edit ([&] { sampler.layers[(size_t) pad].clear(); sampler.params[(size_t) pad].variation = 0; });
}

juce::String PullupSelectaProcessor::setCoreVariations (int pad, int extra)
{
    if (! core || ! padFromCore[(size_t) pad]) return "Fill this pad from a recording first.";
    coreVariations[(size_t) pad] = juce::jlimit (0, 3, extra);
    const auto msg = applyCorePad (pad);
    if (msg.isNotEmpty()) return msg;
    const int n = layerCount (pad);
    edit ([&] { auto& v = sampler.params[(size_t) pad].variation; if (n == 0) v = 0; else if (v == 0) v = 1; });
    return n == 0 ? "Pad " + juce::String (pad + 1) + " plays one sound."
                  : "Pad " + juce::String (pad + 1) + ": its own sound plus " + juce::String (n) + " more from the recording.";
}

juce::String PullupSelectaProcessor::addLayerFiles (int pad, const juce::Array<juce::File>& files)
{
    int added = 0, ignored = 0;
    std::vector<std::shared_ptr<const SampleSet>> sets;
    for (auto& f : audioFilesIn (files, ignored))
    {
        if (layerCount (pad) + (int) sets.size() >= Sampler::kMaxLayers) break;
        std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (f));
        if (reader == nullptr) { ++ignored; continue; }
        const auto frames = (int) std::min<juce::int64> (reader->lengthInSamples, (juce::int64) (10.0 * reader->sampleRate));
        if (frames < 2) { ++ignored; continue; }
        juce::AudioBuffer<float> buf ((int) std::min (2u, reader->numChannels), frames);
        reader->read (&buf, 0, frames, 0, true, buf.getNumChannels() > 1);
        SampleData d;
        d.sampleRate = reader->sampleRate;
        d.left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + frames);
        if (buf.getNumChannels() > 1) d.right.assign (buf.getReadPointer (1), buf.getReadPointer (1) + frames);
        sets.push_back (makeSampleSet (std::move (d), sampler.params[(size_t) pad].vintage));
        ++added;
    }
    if (added == 0) return "No audio files to add as layers" + juce::String (ignored > 0 ? " (" + juce::String (ignored) + " skipped)." : ".");
    edit ([&]
    {
        auto& L = sampler.layers[(size_t) pad];
        for (auto& s : sets) L.push_back (std::move (s));
        if (sampler.params[(size_t) pad].variation == 0) sampler.params[(size_t) pad].variation = 1;
    });
    return "Pad " + juce::String (pad + 1) + ": " + juce::String (added) + " layer(s) added, " + juce::String (layerCount (pad) + 1) + " sounds in all."
         + (layerCount (pad) >= Sampler::kMaxLayers ? " That's the most a pad holds (8)." : "");
}

juce::File PullupSelectaProcessor::exportMidi (bool wholeSong, juce::String& message, juce::File dest)
{
    // Play the pattern (or the song) through a private sequencer, exactly as it would sound, and write the hits
    auto pats = std::make_unique<std::array<Pattern, kSlots>>();
    std::array<PadFlags, kPads> flags {};
    SeqSettings s;
    int slot = 0;
    Song sg;
    std::vector<GrooveTemplate> grooves;
    {
        const juce::ScopedLock sl (modelLock);
        *pats = patterns;
        for (int p = 0; p < kPads; ++p)
        {
            const auto& pp = sampler.params[(size_t) p];
            flags[(size_t) p] = { pp.mute, pp.solo, pp.followGroove, pp.accent, padFeel[(size_t) p].load() };
        }
        slot = sequencer.currentSlot();
        sg = song;
        grooves = sequencer.grooves();
    }
    s.groove = (int) params.getRawParameterValue (ID::groove)->load();
    s.grooveAmount = params.getRawParameterValue (ID::grooveAmount)->load() / 100.0;
    s.humanize = params.getRawParameterValue (ID::humanize)->load() / 100.0;
    s.skip = params.getRawParameterValue (ID::skip)->load() / 100.0;
    s.seed = humanizeSeed.load();
    if (! wholeSong) sg.on = false;
    if (wholeSong && ! sg.active()) { message = "The song is empty or off: add patterns on the Song tab first."; return {}; }

    auto seq = std::make_unique<Sequencer>();
    seq->grooves() = grooves;
    seq->setPatterns (pats.get());
    seq->setSong (sg);
    const double sr = 48000, bpm = juce::jlimit (20.0, 400.0, effectiveBpm.load());
    seq->prepare (sr);
    seq->selectSlot (wholeSong ? sg.entries[0].slot : slot, true);
    const int64_t totalTicks = wholeSong ? seq->songTicks() : (*pats)[(size_t) slot].ticks();
    if ((*pats)[(size_t) slot].empty() && ! wholeSong) { message = "Pattern " + juce::String::charToString ((juce::juce_wchar) ('A' + slot)) + " is empty."; return {}; }

    const double secs = totalTicks / (double) kPPQ * 60.0 / bpm;
    const int64_t totalSamples = (int64_t) (secs * sr);
    std::vector<BlockEvent> out;
    out.reserve (8192);
    juce::MidiMessageSequence track;
    constexpr int ppq = 960;
    auto toTicks = [&] (int64_t sample) { return (double) sample / sr * bpm / 60.0 * ppq; };
    int64_t done = 0;
    while (done < totalSamples)
    {
        const int n = (int) std::min<int64_t> (512, totalSamples - done);
        Transport t { true, (double) done / sr * bpm / 60.0, bpm };
        out.clear();
        seq->process (t, n, flags, s, out);
        for (auto& e : out)
        {
            const int64_t at = done + e.offset;
            const auto& ev = e.ev;
            const double stepLen = ev.stepSeconds > 0 ? ev.stepSeconds : 0.1;
            const double lenSec = sampler.params[(size_t) ev.pad].gated && ev.hasStep ? stepLen * ev.step.gate / 100.0 : stepLen * 0.5;
            const double on = std::max (0.0, toTicks (at));
            track.addEvent (juce::MidiMessage::noteOn (1, 36 + ev.pad, (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (ev.velocity))), on);
            track.addEvent (juce::MidiMessage::noteOff (1, 36 + ev.pad), on + std::max (1.0, lenSec * bpm / 60.0 * ppq));
        }
        done += n;
    }
    track.updateMatchedPairs();
    juce::MidiMessageSequence meta;
    meta.addEvent (juce::MidiMessage::tempoMetaEvent (juce::roundToInt (60000000.0 / bpm)), 0);
    meta.addEvent (juce::MidiMessage::timeSignatureMetaEvent (4, 4), 0);
    meta.addEvent (juce::MidiMessage::textMetaEvent (3, "Pullup Selecta"), 0);
    track.addEvent (juce::MidiMessage::endOfTrack(), totalTicks / (double) kPPQ * ppq);
    juce::MidiFile mf;
    mf.setTicksPerQuarterNote (ppq);
    mf.addTrack (meta);
    mf.addTrack (track);

    if (dest == juce::File())
    {
        auto name = wholeSong ? juce::String ("Song") : presetDisplayName (slot).upToFirstOccurrenceOf ("*", false, false);
        name = juce::File::createLegalFileName ("Pullup Selecta " + (name.isEmpty() ? juce::String ("pattern") : name)
                                                + (wholeSong ? "" : " " + juce::String::charToString ((juce::juce_wchar) ('A' + slot))) + ".mid");
        dest = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Pullup Selecta MIDI").getChildFile (name);
    }
    dest.getParentDirectory().createDirectory();
    dest.deleteFile();
    std::unique_ptr<juce::FileOutputStream> os (dest.createOutputStream());
    if (os == nullptr || ! mf.writeTo (*os)) { message = "Couldn't write " + dest.getFullPathName() + "."; return {}; }
    os.reset();
    int notes = 0;
    for (auto* m : track) if (m->message.isNoteOn()) ++notes;
    const int bars = (int) (totalTicks / kTicksBar);
    message = juce::String (notes) + " notes, " + juce::String (bars) + (bars == 1 ? " bar" : " bars") + " at " + juce::String (bpm, 1) + " BPM, groove and humanize included";
    return dest;
}

juce::String PullupSelectaProcessor::padParamID (int pad, int k)
{
    static const char* names[] { "tune", "decay", "level", "pan", "mute" };
    return "p" + juce::String (pad + 1) + "_" + names[juce::jlimit (0, kPadAuto - 1, k)];
}

static float& padField (PadParams& p, int k, float& muteTmp)
{
    switch (k) { case 0: return p.tune; case 1: return p.decayMs; case 2: return p.level; case 3: return p.pan; default: return muteTmp; }
}

float PullupSelectaProcessor::padValue (int pad, int k) const
{
    const auto& p = sampler.params[(size_t) pad];
    switch (k) { case 0: return p.tune; case 1: return p.decayMs; case 2: return p.level; case 3: return p.pan; default: return p.mute ? 1.f : 0.f; }
}

void PullupSelectaProcessor::applyPadAutomation()
{
    // Audio thread, under the model lock: the DAW moved a pad control
    for (int pad = 0; pad < kPads; ++pad)
        for (int k = 0; k < kPadAuto; ++k)
        {
            const float v = padRaw[(size_t) pad][(size_t) k]->load();
            if (v == padLast[(size_t) pad][(size_t) k].load()) continue;
            auto& pp = sampler.params[(size_t) pad];
            if (k == 4) pp.mute = v > 0.5f;
            else { float tmp = 0; padField (pp, k, tmp) = v; }
            padLast[(size_t) pad][(size_t) k] = v;
        }
}

void PullupSelectaProcessor::syncPadParamsToHost()
{
    // Message thread: the plugin's own controls, a preset or a kit changed a pad, so tell the DAW
    std::array<std::array<float, kPadAuto>, kPads> now {};
    {
        const juce::ScopedLock sl (modelLock);
        for (int pad = 0; pad < kPads; ++pad)
            for (int k = 0; k < kPadAuto; ++k) now[(size_t) pad][(size_t) k] = padValue (pad, k);
    }
    for (int pad = 0; pad < kPads; ++pad)
        for (int k = 0; k < kPadAuto; ++k)
        {
            const float v = now[(size_t) pad][(size_t) k];
            if (v == padLast[(size_t) pad][(size_t) k].load()) continue;
            padLast[(size_t) pad][(size_t) k] = v;
            auto* prm = padParam[(size_t) pad][(size_t) k];
            const float norm = prm->convertTo0to1 (v);
            if (std::abs (prm->getValue() - norm) > 1e-6f) prm->setValueNotifyingHost (norm);
            padLast[(size_t) pad][(size_t) k] = padRaw[(size_t) pad][(size_t) k]->load(); // whatever the parameter rounded it to
            if (k < 4)
            {
                // Keep the pad on the parameter's (rounded) value so the two never disagree
                const juce::ScopedLock sl (modelLock);
                float tmp = 0; padField (sampler.params[(size_t) pad], k, tmp) = padLast[(size_t) pad][(size_t) k].load();
            }
        }
    // Timing-feel lane per pad, from the sound type it holds
    for (int pad = 0; pad < kPads; ++pad)
    {
        auto role = corePadRoles()[(size_t) pad];
        if (core && padFromCore[(size_t) pad]) role = core->getResult().kit[(size_t) pad].role;
        padFeel[(size_t) pad] = feelForRole (role);
    }
}

int PullupSelectaProcessor::feelForRole (chopper::SoundType t)
{
    using T = chopper::SoundType;
    switch (t)
    {
        case T::LowHit:  return Feel::Kick;
        case T::MidHit:  return Feel::Snare;
        case T::HighHit: return Feel::Hat;
        case T::Shaker:  return Feel::Shaker;
        default:         return Feel::Perc;
    }
}

void PullupSelectaProcessor::routeOutputs (int mode)
{
    // 0 all to main; 1 by group (kicks 2, snares and claps 3, hats 4, shaker 5, rim 6, toms and perc 7, textures 8); 2 Bank A pads 1-8 on outputs 1-8
    edit ([&]
    {
        for (int pad = 0; pad < kPads; ++pad)
        {
            int o = 0;
            if (mode == 2) o = pad < 8 ? pad : 0;
            else if (mode == 1)
            {
                auto role = corePadRoles()[(size_t) pad];
                if (core && padFromCore[(size_t) pad]) role = core->getResult().kit[(size_t) pad].role;
                using T = chopper::SoundType;
                switch (role)
                {
                    case T::LowHit:   o = 1; break;
                    case T::MidHit:   o = 2; break;
                    case T::HighHit:  o = 3; break;
                    case T::Shaker:   o = 4; break;
                    case T::Click:    o = 5; break;
                    case T::Texture:  o = 7; break;
                    default:          o = 6; break;
                }
            }
            sampler.params[(size_t) pad].out = o;
        }
    });
}

void PullupSelectaProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    const juce::ScopedLock sl (modelLock);
    currentSampleRate = sampleRate > 0 ? sampleRate : 44100.0;
    sequencer.prepare (currentSampleRate);
    sampler.prepare (currentSampleRate);
    blockEvents.reserve ((size_t) std::max (4096, samplesPerBlock * 4));
    pendingAuditions.reserve (256);
}

void PullupSelectaProcessor::retireReplaced()
{
    // Message thread. Any sound that left a pad (or its layers) since the last call is kept in `retired`.
    std::array<std::shared_ptr<const SampleSet>, kPads> nowS;
    std::array<std::vector<std::shared_ptr<const SampleSet>>, kPads> nowL;
    {
        const juce::ScopedLock sl (modelLock);
        nowS = sampler.samples;
        nowL = sampler.layers;
    }
    for (int p = 0; p < kPads; ++p)
    {
        if (heldSamples[(size_t) p] != nowS[(size_t) p])
        {
            if (heldSamples[(size_t) p]) retired.push_back (heldSamples[(size_t) p]);
            heldSamples[(size_t) p] = nowS[(size_t) p];
        }
        for (auto& old : heldLayers[(size_t) p])
            if (old && std::find (nowL[(size_t) p].begin(), nowL[(size_t) p].end(), old) == nowL[(size_t) p].end()) retired.push_back (old);
        heldLayers[(size_t) p] = nowL[(size_t) p];
    }
}

PullupSelectaProcessor::UndoState PullupSelectaProcessor::currentUndoState() const
{
    UndoState u;
    PadsSnapshot snap;
    {
        const juce::ScopedLock sl (modelLock);
        u.patterns = patternsToTree();
        snap.params = sampler.params;
    }
    // Pad settings without the audio (samples left empty, so nothing is encoded); names aren't compared,
    // because they follow the sample, which undo doesn't change
    for (auto& p : snap.params) p.name.clear();
    snap.coreVars = coreVariations;
    u.pads = padsToTree (snap);
    u.params = snap.params;
    return u;
}

void PullupSelectaProcessor::captureUndo()
{
    if (editCount == undoSeenCount) return;
    if (juce::ModifierKeys::currentModifiers.isAnyMouseButtonDown()) return; // wait for the gesture to finish
    undoSeenCount = editCount;
    auto now = currentUndoState();
    if (! undoBase.patterns.isValid()) { undoBase = std::move (now); return; }
    if (now.patterns.isEquivalentTo (undoBase.patterns) && now.pads.isEquivalentTo (undoBase.pads)) return;
    undoStack.push_back (std::move (undoBase));
    if (undoStack.size() > 100) undoStack.erase (undoStack.begin());
    redoStack.clear();
    undoBase = std::move (now);
}

void PullupSelectaProcessor::applyUndoState (const UndoState& u)
{
    {
        const juce::ScopedLock sl (modelLock);
        patternsFromTree (u.patterns);
        for (int p = 0; p < kPads; ++p)
        {
            auto restored = u.params[(size_t) p];
            restored.name = sampler.params[(size_t) p].name; // the name stays with the sound
            sampler.params[(size_t) p] = restored;
        }
    }
    undoBase = u;
    ++editCount;
    undoSeenCount = editCount;
}

juce::String PullupSelectaProcessor::undo()
{
    captureUndo();
    if (undoStack.empty()) return "Nothing to undo.";
    redoStack.push_back (currentUndoState());
    applyUndoState (undoStack.back());
    undoStack.pop_back();
    return "Undone." + juce::String (undoStack.empty() ? "" : " " + juce::String ((int) undoStack.size()) + " more step(s) to undo.");
}

juce::String PullupSelectaProcessor::redo()
{
    if (redoStack.empty()) return "Nothing to redo.";
    undoStack.push_back (currentUndoState());
    applyUndoState (redoStack.back());
    redoStack.pop_back();
    return "Redone.";
}

void PullupSelectaProcessor::collectRetired()
{
    // Only this list still holds them: no voice is playing them, so free them here, on the message thread
    retired.erase (std::remove_if (retired.begin(), retired.end(), [] (const auto& s) { return s.use_count() <= 1; }), retired.end());
    retiredPreviews.erase (std::remove_if (retiredPreviews.begin(), retiredPreviews.end(), [] (const auto& s) { return s.use_count() <= 1; }), retiredPreviews.end());
}

void PullupSelectaProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midi)
{
    juce::ScopedNoDenormals noDenormals;
    const int n = buffer.getNumSamples();
    buffer.clear();

    // MIDI: C1-D#2 trigger pads, C3-G3 queue patterns, C4 arms a fill.
    struct LiveHit { int offset, pad; float velocity; };
    std::array<LiveHit, 128> midiHits {}; // fixed size so the audio thread never allocates
    size_t numHits = 0;
    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        const int note = m.getNoteNumber();
        if (m.isAllNotesOff() || m.isAllSoundOff()) sampler.requestFadeAll(); // CC 123 / 120 from the DAW
        if (m.isNoteOn())
        {
            if (note >= 36 && note <= 51 && numHits < midiHits.size()) midiHits[numHits++] = { meta.samplePosition, note - 36, (float) m.getVelocity() };
            else if (note >= 60 && note <= 67) sequencer.selectSlot (note - 60, false);
            else if (note == 72) midiArm = true;
        }
    }

    Transport t;
    bool hostPlaying = false;
    // Rate scales the DAW's beat position as well as its tempo, so at 1/3 a Pullup bar lines up with every
    // third DAW bar counted from the start of the song, wherever playback starts.
    const double mult = rateMultiplier ((int) params.getRawParameterValue (ID::rate)->load());
    if (auto* ph = getPlayHead())
        if (auto pos = ph->getPosition())
            if (pos->getIsPlaying())
            {
                hostPlaying = true;
                t.playing = true;
                t.ppqPosition = pos->getPpqPosition().orFallback (0.0) * mult;
                t.bpm = pos->getBpm().orFallback (120.0) * mult;
            }
    hostIsPlaying = hostPlaying;
    if (hostPlaying) effectiveBpm = t.bpm;
    if (! hostPlaying)
    {
        // In a DAW only the DAW starts and stops Pullup Selecta; the Standalone has its own Play and tempo.
        if (internalPlaying && isStandalone())
        {
            t.playing = true;
            t.bpm = internalBpm.load();
            // Whole samples since the last tempo change: the position never drifts however long it plays
            if (t.bpm != internalBpmAt)
            {
                if (internalBpmAt > 0) internalPpqBase += (double) internalSamples / currentSampleRate * internalBpmAt / 60.0;
                internalSamples = 0;
                internalBpmAt = t.bpm;
            }
            t.ppqPosition = internalPpqBase + (double) internalSamples / currentSampleRate * t.bpm / 60.0;
            internalSamples += n;
            internalPpq = t.ppqPosition;
            effectiveBpm = t.bpm;
        }
        else { internalPpq = 0; internalPpqBase = 0; internalSamples = 0; internalBpmAt = 0; }
    }

    SeqSettings s;
    s.groove = (int) params.getRawParameterValue (ID::groove)->load();
    s.grooveAmount = params.getRawParameterValue (ID::grooveAmount)->load() / 100.0;
    s.humanize = params.getRawParameterValue (ID::humanize)->load() / 100.0;
    s.skip = params.getRawParameterValue (ID::skip)->load() / 100.0;
    const bool fillParam = params.getRawParameterValue (ID::fill)->load() > 0.5f;
    s.fillArm = fillArmRequest.exchange (false) || midiArm || (fillParam && ! lastFillParam);
    lastFillParam = fillParam;
    midiArm = false;
    s.fillChoice = (int) params.getRawParameterValue (ID::fillChoice)->load();
    s.autoFillEvery = autoFillBars ((int) params.getRawParameterValue (ID::autoFill)->load());
    s.seed = humanizeSeed.load();
    if (t.playing && ! wasTransportRunning) sampler.resetVariation (s.seed); // round robin and Random layers replay the same way
    wasTransportRunning = t.playing;

    sampler.masterGain = params.getRawParameterValue (ID::master)->load();
    sampler.busComp = params.getRawParameterValue (ID::busComp)->load() > 0.5f;

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : L;

    blockEvents.clear(); // cleared every block, so a missed lock never re-sends the last block's notes
    const juce::ScopedTryLock sl (modelLock);
    const bool locked = sl.isLocked();
    if (locked)
    {
        applyPadAutomation();
        std::array<PadFlags, kPads> flags;
        for (int p = 0; p < kPads; ++p)
        {
            const auto& pp = sampler.params[(size_t) p];
            flags[(size_t) p] = { pp.mute, pp.solo, pp.followGroove, pp.accent, padFeel[(size_t) p].load() };
        }
        sequencer.process (t, n, flags, s, blockEvents);
        for (auto& e : blockEvents) sampler.trigger (e.ev, e.offset);
        sampler.busHighPassHz = sequencer.busHighPassHz.load();

        for (size_t h = 0; h < numHits; ++h)
        {
            TriggerEvent e; e.pad = midiHits[h].pad; e.velocity = juce::jlimit (1.f, 127.f, midiHits[h].velocity);
            sampler.trigger (e, midiHits[h].offset);
        }
        {
            const juce::ScopedTryLock al (auditionLock);
            if (al.isLocked())
            {
                for (auto& e : pendingAuditions) sampler.trigger (e, 0);
                pendingAuditions.clear();
            }
        }
    }
    {
        // Voices are only ever touched by the audio thread (other threads ask through requestFadeAll),
        // so rendering is safe even in the rare block where the pattern lock was busy.
        // Main plus any outputs the DAW has enabled; pads routed to a disabled output play on main
        std::array<float*, Sampler::kMaxOuts> ol {}, orr {};
        ol[0] = L; orr[0] = R;
        int numOuts = 1;
        for (int b = 1; b < getBusCount (false) && b < Sampler::kMaxOuts; ++b)
        {
            auto bb = getBusBuffer (buffer, false, b);
            if (bb.getNumChannels() >= 2) { ol[(size_t) b] = bb.getWritePointer (0); orr[(size_t) b] = bb.getWritePointer (1); }
            numOuts = b + 1;
        }
        sampler.render (ol.data(), orr.data(), numOuts, n);
    }
    renderPreview (L, R, n);
    if (R == L) buffer.applyGain (0.5f);

    // MIDI out: every hit as a note (pad 1 = C1 ... pad 16 = D#2, channel 1), so the DAW can record it
    midi.clear();
    const bool sendMidi = params.getRawParameterValue (ID::midiOut)->load() > 0.5f;
    {
        const bool running = t.playing && sendMidi; // stopping, or switching MIDI out off, ends every note at once
        // Note-offs due in this block (or all of them, if playback just stopped)
        for (int i = 0; i < numPendingOffs;)
        {
            auto& o = pendingOffs[(size_t) i];
            const int64_t at = o.when - midiClock;
            if (! running || at < n)
            {
                midi.addEvent (juce::MidiMessage::noteOff (1, 36 + o.pad), (int) juce::jlimit<int64_t> (0, n - 1, running ? at : 0));
                o = pendingOffs[(size_t) --numPendingOffs];
            }
            else ++i;
        }
        auto noteOn = [&] (int pad, float vel, int offset, double lengthSec)
        {
            // A new hit on a pad still sounding ends the previous note first
            for (int i = 0; i < numPendingOffs; ++i)
                if (pendingOffs[(size_t) i].pad == pad)
                {
                    midi.addEvent (juce::MidiMessage::noteOff (1, 36 + pad), offset);
                    pendingOffs[(size_t) i] = pendingOffs[(size_t) --numPendingOffs];
                    break;
                }
            if (numPendingOffs >= (int) pendingOffs.size()) return; // no room to remember its note-off: don't start a note that would hang
            midi.addEvent (juce::MidiMessage::noteOn (1, 36 + pad, (juce::uint8) juce::jlimit (1, 127, juce::roundToInt (vel))), offset);
            pendingOffs[(size_t) numPendingOffs++] = { midiClock + offset + juce::jmax<int64_t> (1, (int64_t) (lengthSec * currentSampleRate)), pad };
        };
        if (running)
            for (auto& e : blockEvents)
            {
                const auto& pp = sampler.params[(size_t) e.ev.pad];
                const double stepLen = e.ev.stepSeconds > 0 ? e.ev.stepSeconds : 0.1;
                const double len = pp.gated && e.ev.hasStep ? stepLen * e.ev.step.gate / 100.0 : stepLen * 0.5; // gated pads keep their gate length
                noteOn (e.ev.pad, e.ev.velocity, juce::jlimit (0, n - 1, e.offset), juce::jmax (0.01, len));
            }
        if (sendMidi && locked) // only hits that actually played
            for (size_t h = 0; h < numHits; ++h)
                noteOn (midiHits[h].pad, midiHits[h].velocity, juce::jlimit (0, n - 1, midiHits[h].offset), 0.1);
    }
    midiClock += n;
}

void PullupSelectaProcessor::audition (int pad)
{
    TriggerEvent e; e.pad = pad; e.velocity = 110;
    const juce::ScopedLock al (auditionLock);
    pendingAuditions.push_back (e);
}

//==============================================================================
juce::String PullupSelectaProcessor::loadSampleFile (int pad, const juce::File& file)
{
    std::unique_ptr<juce::AudioFormatReader> reader (formats.createReaderFor (file));
    if (reader == nullptr) return "Couldn't read " + file.getFileName() + ". Try WAV, AIFF, FLAC, MP3 or OGG.";

    const double sr = reader->sampleRate;
    const auto total = reader->lengthInSamples;
    const auto frames = (int) std::min<juce::int64> (total, (juce::int64) (30.0 * sr));
    if (frames < 2) return file.getFileName() + " is empty.";

    juce::AudioBuffer<float> buf ((int) std::min (2u, reader->numChannels), frames);
    reader->read (&buf, 0, frames, 0, true, buf.getNumChannels() > 1);

    SampleData d;
    d.sampleRate = sr;
    d.left.assign (buf.getReadPointer (0), buf.getReadPointer (0) + frames);
    if (buf.getNumChannels() > 1) d.right.assign (buf.getReadPointer (1), buf.getReadPointer (1) + frames);

    const auto vintage = sampler.params[(size_t) pad].vintage;
    auto set = makeSampleSet (std::move (d), vintage);
    edit ([&]
    {
        sampler.samples[(size_t) pad] = std::move (set);
        sampler.layers[(size_t) pad].clear();
        auto& p = sampler.params[(size_t) pad];
        p.name = file.getFileNameWithoutExtension().substring (0, 16).toStdString();
        p.start = 0; p.end = 1;
    });
    padFromCore[(size_t) pad] = false;
    return total > frames ? file.getFileName() + " is longer than 30 seconds, so only the first 30 seconds were kept." : juce::String();
}

juce::Array<juce::File> PullupSelectaProcessor::audioFilesIn (const juce::Array<juce::File>& items, int& ignored)
{
    juce::Array<juce::File> out;
    ignored = 0;
    auto isAudio = [this] (const juce::File& f) { return formats.findFormatForFileExtension (f.getFileExtension()) != nullptr; };
    for (const auto& item : items)
    {
        if (item.isDirectory())
        {
            for (const auto& f : item.findChildFiles (juce::File::findFiles, false, "*", juce::File::FollowSymlinks::no))
            {
                if (f.getFileName().startsWithChar ('.')) continue;
                if (isAudio (f)) out.add (f); else ++ignored;
            }
        }
        else if (item.existsAsFile() && isAudio (item)) out.add (item);
        else ++ignored;
    }
    struct NaturalOrder
    {
        static int compareElements (const juce::File& a, const juce::File& b) { return a.getFileName().compareNatural (b.getFileName()); }
    } order;
    out.sort (order, true);
    return out;
}

juce::String PullupSelectaProcessor::loadSampleFiles (int startPad, const juce::Array<juce::File>& items)
{
    int ignored = 0;
    const auto files = audioFilesIn (items, ignored);
    if (files.isEmpty()) return "No audio files found. Try WAV, AIFF, FLAC, MP3 or OGG.";

    startPad = juce::jlimit (0, kPads - 1, startPad);
    int pad = startPad, loaded = 0, failed = 0;
    juce::StringArray notes; // unreadable files, and files trimmed to 30 seconds
    for (const auto& f : files)
    {
        if (pad >= kPads) break;
        const auto msg = loadSampleFile (pad, f);
        const bool ok = msg.isEmpty() || msg.contains ("longer than 30 seconds");
        if (ok) { ++loaded; ++pad; } else ++failed;
        if (msg.isNotEmpty()) notes.add (msg);
    }
    const auto& problems = notes;
    const int leftOver = files.size() - loaded - failed;

    juce::String out;
    if (loaded == 1) out << "Loaded " << files.getFirst().getFileName() << " onto pad " << startPad + 1 << ".";
    else if (loaded > 1) out << "Loaded " << loaded << " samples onto pads " << startPad + 1 << "-" << startPad + loaded << ".";
    if (leftOver > 0)
        out << " " << leftOver << (leftOver == 1 ? " file didn't" : " files didn't") << " fit"
            << (startPad > 0 ? ": drop onto pad 1 to use all 16." : ": there are 16 pads.");
    if (! problems.isEmpty()) out << " " << problems[0] << (problems.size() > 1 ? " (+" + juce::String (problems.size() - 1) + " more)" : juce::String());
    if (ignored > 0) out << " Skipped " << ignored << (ignored == 1 ? " item that isn't audio." : " items that aren't audio.");
    return out.trim();
}

void PullupSelectaProcessor::restorePlaceholder (int pad)
{
    const auto& s = placeholderSounds()[(size_t) pad];
    auto set = makeSampleSet (synthesizePlaceholder (s.key), sampler.params[(size_t) pad].vintage, s.key);
    const bool wasFromCore = padFromCore[(size_t) pad];
    edit ([&]
    {
        sampler.samples[(size_t) pad] = std::move (set);
        sampler.layers[(size_t) pad].clear();
        sampler.params[(size_t) pad].name = s.name;
        if (wasFromCore) sampler.params[(size_t) pad].level = defaultPadParams (pad).level; // back to the built-in kit's balance
    });
    padFromCore[(size_t) pad] = false;
    coreVariations[(size_t) pad] = 0;
}

void PullupSelectaProcessor::setVintage (int pad, Vintage v)
{
    std::shared_ptr<const SampleSet> cur;
    edit ([&] { cur = sampler.samples[(size_t) pad]; });
    auto set = cur ? makeSampleSet (cur->original, v, cur->placeholderKey) : nullptr;
    std::vector<std::shared_ptr<const SampleSet>> lay;
    {
        std::vector<std::shared_ptr<const SampleSet>> old;
        edit ([&] { old = sampler.layers[(size_t) pad]; });
        for (auto& l : old) if (l) lay.push_back (makeSampleSet (l->original, v));
    }
    edit ([&] { sampler.samples[(size_t) pad] = std::move (set); sampler.layers[(size_t) pad] = std::move (lay); sampler.params[(size_t) pad].vintage = v; });
}

void PullupSelectaProcessor::loadPreset (int idx, bool setFeel)
{
    if (idx < 0 || idx >= (int) presets().size()) return;
    const auto& pr = presets()[(size_t) idx];
    edit ([&]
    {
        patterns[(size_t) sequencer.currentSlot()] = pr.pattern;
        if (setFeel) sequencer.grooves()[kPresetSwingIndex].swing = pr.def.swing;
    });
    baselines[(size_t) sequencer.currentSlot()] = pr.pattern;
    if (setFeel)
    {
        internalBpm = (double) pr.def.bpm;
        if (auto* g = params.getParameter (ID::groove))
            g->setValueNotifyingHost (g->convertTo0to1 ((float) kPresetSwingIndex));
    }
}

//==============================================================================
// State: one binary ValueTree holding parameters, all 8 patterns and the 16 pads.
// User samples are embedded as 16-bit PCM so projects stay portable.

// Preset order in versions 1.0-1.2, which saved presets by list position ("Jungle" is now "Amen jungle").
static const char* const kLegacyPresetOrder[] { "2-step garage", "Speed garage", "Bassline garage", "4x4 garage", "Organ garage", "Future garage", "3-step garage", "UK funky", "Tribal garage", "Minimal 2-step", "Skeletal garage", "Stripped-back 2-step", "One-kick minimal", "Minimal bassline", "Dub garage", "Half-step garage", "Minimal future garage", "Minimal UK funky", "Chicago house", "Deep house", "Soulful house", "Disco house", "French house", "Deep tech", "Tech house", "Afro house", "Organic house", "Piano house", "Acid house", "Minimal house", "Microhouse", "Rominimal", "Minimal techno", "Dub techno", "Classic breakbeat", "Breakbeat house", "Broken beat (bruk)", "Nu-breaks", "Big beat", "Funk breaks", "Broken house", "Half-time breaks", "Dubstep", "UK bass", "Bass house", "Grime", "UK drill", "Footwork", "Juke", "Amen jungle", "Drum & bass", "Liquid DnB", "Halftime DnB", "Minimal jungle", "Son clave 3:2", "One-drop", "Steppers", "Dancehall dembow", "Baile funk", "Triplet shuffle", "Euclidean garden", "Polymeter 16/15/13/11", "Phase shift 16 vs 15", "Stochastic garage", "Ratchet garage", "Quintuplet hats", "Septuplet fill", "Silence as an event" };

juce::ValueTree PullupSelectaProcessor::patternToTree (const Pattern& P)
{
    juce::ValueTree pt ("Pattern");
    pt.setProperty ("len", P.length16, nullptr).setProperty ("preset", P.preset, nullptr)
      .setProperty ("presetName", P.preset >= 0 ? juce::String::fromUTF8 (presets()[(size_t) P.preset].def.name) : juce::String(), nullptr)
      .setProperty ("userPreset", juce::String::fromUTF8 (P.userPreset.c_str()), nullptr);
    for (int r = 0; r < kPads; ++r)
    {
        const auto& row = P.rows[(size_t) r];
        juce::ValueTree rt ("Row");
        rt.setProperty ("res", (int) row.res, nullptr).setProperty ("loop", row.loopLength, nullptr);
        for (auto& [idx, s] : row.steps)
        {
            juce::ValueTree st ("Step");
            st.setProperty ("i", idx, nullptr).setProperty ("v", s.velocity, nullptr).setProperty ("acc", s.accent, nullptr)
              .setProperty ("p", s.probability, nullptr).setProperty ("r", s.ratchet, nullptr).setProperty ("pitch", s.pitch, nullptr)
              .setProperty ("gate", s.gate, nullptr).setProperty ("nudge", s.nudgeMs, nullptr).setProperty ("slice", s.slice, nullptr)
              .setProperty ("ct", (int) s.cond.type, nullptr).setProperty ("ca", s.cond.a, nullptr).setProperty ("cb", s.cond.b, nullptr)
              .setProperty ("lm", (int) s.lockMask, nullptr);
            juce::StringArray locks;
            for (float l : s.locks) locks.add (juce::String (l));
            st.setProperty ("locks", locks.joinIntoString (","), nullptr);
            rt.appendChild (st, nullptr);
        }
        pt.appendChild (rt, nullptr);
    }
    return pt;
}

Pattern PullupSelectaProcessor::patternFromTree (const juce::ValueTree& pt)
{
    Pattern P;
    P.length16 = juce::jlimit (1, kMaxLength16, (int) pt.getProperty ("len", 16));
    P.preset = -1;
    if ((int) pt.getProperty ("preset", -1) == kInitPreset) P.preset = kInitPreset;
    else if (pt.getProperty ("presetName").toString().isNotEmpty()) P.preset = findPreset (pt.getProperty ("presetName").toString().toStdString());
    else if (! pt.hasProperty ("presetName"))
        if (const int legacy = pt.getProperty ("preset", -1); legacy >= 0 && legacy < (int) std::size (kLegacyPresetOrder))
            P.preset = findPreset (kLegacyPresetOrder[legacy]); // saved by 1.0-1.2, which stored the list position
    P.userPreset = pt.getProperty ("userPreset").toString().toStdString();
    for (int r = 0; r < kPads && r < pt.getNumChildren(); ++r)
    {
        const auto rt = pt.getChild (r);
        auto& row = P.rows[(size_t) r];
        row.res = (Res) juce::jlimit (0, (int) Res::Count - 1, (int) rt.getProperty ("res", (int) Res::S16));
        row.loopLength = rt.getProperty ("loop", 0);
        for (const auto st : rt)
        {
            Step s;
            s.velocity = st.getProperty ("v", 100); s.accent = st.getProperty ("acc", false);
            s.probability = st.getProperty ("p", 100); s.ratchet = st.getProperty ("r", 1);
            s.pitch = st.getProperty ("pitch", 0); s.gate = st.getProperty ("gate", 100);
            s.nudgeMs = st.getProperty ("nudge", 0); s.slice = st.getProperty ("slice", -1);
            s.cond.type = (CondType) (int) st.getProperty ("ct", 0); s.cond.a = st.getProperty ("ca", 1); s.cond.b = st.getProperty ("cb", 1);
            s.lockMask = (uint32_t) (int) st.getProperty ("lm", 0);
            juce::StringArray locks;
            locks.addTokens (st.getProperty ("locks").toString(), ",", {});
            for (int k = 0; k < locks.size() && k < (int) s.locks.size(); ++k) s.locks[(size_t) k] = locks[k].getFloatValue();
            row.steps[(int) st.getProperty ("i", 0)] = s;
        }
    }
    return P;
}

juce::ValueTree PullupSelectaProcessor::patternsToTree() const
{
    juce::ValueTree pts ("Patterns");
    for (const auto& P : patterns) pts.appendChild (patternToTree (P), nullptr);
    return pts;
}

void PullupSelectaProcessor::patternsFromTree (const juce::ValueTree& pts)
{
    for (int i = 0; i < kSlots && i < pts.getNumChildren(); ++i)
        patterns[(size_t) i] = patternFromTree (pts.getChild (i));
}

//==============================================================================
// User presets: one file per preset, shared by every installed version of the plugin.

juce::File PullupSelectaProcessor::userPresetFolder() const
{
    if (userPresetDirOverride != juce::File()) return userPresetDirOverride;
    auto base = juce::File::getSpecialLocation (juce::File::userApplicationDataDirectory);
   #if JUCE_MAC
    base = base.getChildFile ("Application Support");
   #endif
    return base.getChildFile ("Omnico Audio").getChildFile ("Pullup Selecta").getChildFile ("User Presets");
}

static juce::File presetFile (const juce::File& folder, const juce::String& name)
{
    return folder.getChildFile (juce::File::createLegalFileName (name) + ".pspreset");
}

juce::StringArray PullupSelectaProcessor::userPresetNames() const
{
    juce::StringArray names;
    for (const auto& f : userPresetFolder().findChildFiles (juce::File::findFiles, false, "*.pspreset"))
        if (auto xml = juce::XmlDocument::parse (f))
            names.add (xml->getStringAttribute ("name", f.getFileNameWithoutExtension()));
    names.sortNatural();
    return names;
}

bool PullupSelectaProcessor::userPresetExists (const juce::String& name) const
{
    return presetFile (userPresetFolder(), name).existsAsFile();
}

juce::String PullupSelectaProcessor::saveUserPreset (const juce::String& name)
{
    const auto clean = name.trim();
    if (clean.isEmpty()) return "Give the preset a name.";
    const auto folder = userPresetFolder();
    if (! folder.createDirectory()) return "Couldn't create the user preset folder: " + folder.getFullPathName();

    Pattern P;
    edit ([&] { P = patterns[(size_t) sequencer.currentSlot()]; });
    const int basedOn = P.preset;
    P.preset = -1;
    P.userPreset = clean.toStdString();

    juce::ValueTree root ("PullupSelectaPreset");
    root.setProperty ("name", clean, nullptr)
        .setProperty ("bpm", internalBpm.load(), nullptr)
        .setProperty ("swing", sequencer.grooves()[kPresetSwingIndex].swing, nullptr)
        .setProperty ("basedOn", basedOn >= 0 ? juce::String::fromUTF8 (presets()[(size_t) basedOn].def.name) : juce::String(), nullptr)
        .setProperty ("savedBy", JucePlugin_VersionString, nullptr);
    root.appendChild (patternToTree (P), nullptr);
    auto xml = root.createXml();
    if (xml == nullptr || ! xml->writeTo (presetFile (folder, clean))) return "Couldn't write the preset file.";

    edit ([&] { auto& cur = patterns[(size_t) sequencer.currentSlot()]; cur.preset = -1; cur.userPreset = P.userPreset; });
    baselines[(size_t) sequencer.currentSlot()] = P;
    return {};
}

bool PullupSelectaProcessor::loadUserPreset (const juce::String& name, bool setFeel)
{
    auto xml = juce::XmlDocument::parse (presetFile (userPresetFolder(), name));
    if (xml == nullptr) return false;
    const auto root = juce::ValueTree::fromXml (*xml);
    const auto pt = root.getChildWithName ("Pattern");
    if (! pt.isValid()) return false;
    Pattern P = patternFromTree (pt);
    P.preset = -1;
    P.userPreset = root.getProperty ("name", name).toString().toStdString();
    edit ([&]
    {
        patterns[(size_t) sequencer.currentSlot()] = P;
        if (setFeel) sequencer.grooves()[kPresetSwingIndex].swing = (double) root.getProperty ("swing", 0.58);
    });
    baselines[(size_t) sequencer.currentSlot()] = P;
    if (setFeel)
    {
        internalBpm = (double) root.getProperty ("bpm", internalBpm.load());
        if (auto* g = params.getParameter (ID::groove)) g->setValueNotifyingHost (g->convertTo0to1 ((float) kPresetSwingIndex));
    }
    return true;
}

juce::String PullupSelectaProcessor::renameUserPreset (const juce::String& from, const juce::String& to)
{
    const auto clean = to.trim();
    if (clean.isEmpty()) return "Give the preset a name.";
    const auto folder = userPresetFolder();
    const auto src = presetFile (folder, from), dst = presetFile (folder, clean);
    if (! src.existsAsFile()) return "That preset no longer exists.";
    if (dst.existsAsFile() && dst != src) return "A user preset called \"" + clean + "\" already exists.";
    auto xml = juce::XmlDocument::parse (src);
    if (xml == nullptr) return "Couldn't read the preset file.";
    xml->setAttribute ("name", clean);
    if (auto* pt = xml->getChildByName ("Pattern")) pt->setAttribute ("userPreset", clean);
    if (! xml->writeTo (dst)) return "Couldn't write the preset file.";
    if (dst != src) src.deleteFile();
    for (int i = 0; i < kSlots; ++i)
        if (patterns[(size_t) i].userPreset == from.toStdString())
        {
            edit ([&] { patterns[(size_t) i].userPreset = clean.toStdString(); });
            if (baselines[(size_t) i]) baselines[(size_t) i]->userPreset = clean.toStdString();
        }
    return {};
}

bool PullupSelectaProcessor::deleteUserPreset (const juce::String& name)
{
    const bool ok = presetFile (userPresetFolder(), name).deleteFile();
    for (int i = 0; i < kSlots; ++i)
        if (patterns[(size_t) i].userPreset == name.toStdString())
        {
            edit ([&] { patterns[(size_t) i].userPreset.clear(); });
            baselines[(size_t) i].reset();
        }
    return ok;
}

void PullupSelectaProcessor::loadInit()
{
    Pattern P;
    P.preset = kInitPreset;
    edit ([&] { patterns[(size_t) sequencer.currentSlot()] = P; });
    baselines[(size_t) sequencer.currentSlot()] = P;
}

bool PullupSelectaProcessor::isModified (int slot) const
{
    const auto& b = baselines[(size_t) slot];
    return b.has_value() && ! samePattern (patterns[(size_t) slot], *b);
}

juce::String PullupSelectaProcessor::presetDisplayName (int slot) const
{
    const auto& P = patterns[(size_t) slot];
    juce::String n;
    if (! P.userPreset.empty()) n = juce::String::fromUTF8 (P.userPreset.c_str());
    else if (P.preset >= 0) n = juce::String::fromUTF8 (presets()[(size_t) P.preset].def.name);
    else if (P.preset == kInitPreset) n = "Init";
    else return P.empty() ? juce::String ("No preset") : juce::String ("Untitled");
    return isModified (slot) ? n + "*" : n;
}

void PullupSelectaProcessor::refreshBaselines()
{
    for (int i = 0; i < kSlots; ++i)
    {
        const auto& P = patterns[(size_t) i];
        baselines[(size_t) i].reset();
        if (! P.userPreset.empty())
        {
            if (auto xml = juce::XmlDocument::parse (presetFile (userPresetFolder(), juce::String::fromUTF8 (P.userPreset.c_str()))))
                if (auto pt = juce::ValueTree::fromXml (*xml).getChildWithName ("Pattern"); pt.isValid())
                {
                    Pattern b = patternFromTree (pt);
                    b.preset = -1;
                    b.userPreset = P.userPreset;
                    baselines[(size_t) i] = b;
                }
        }
        else if (P.preset >= 0) baselines[(size_t) i] = presets()[(size_t) P.preset].pattern;
        else if (P.preset == kInitPreset) { Pattern b; b.preset = kInitPreset; baselines[(size_t) i] = b; }
    }
}

juce::ValueTree PullupSelectaProcessor::padsToTree (const PadsSnapshot& snap) const
{
    juce::ValueTree pads ("Pads");
    for (int i = 0; i < kPads; ++i)
    {
        const auto& p = snap.params[(size_t) i];
        juce::ValueTree t ("Pad");
        t.setProperty ("name", juce::String (p.name), nullptr).setProperty ("fam", p.family, nullptr)
         .setProperty ("tune", p.tune, nullptr).setProperty ("start", p.start, nullptr).setProperty ("end", p.end, nullptr)
         .setProperty ("rev", p.reverse, nullptr).setProperty ("gated", p.gated, nullptr).setProperty ("att", p.attackMs, nullptr)
         .setProperty ("dec", p.decayMs, nullptr).setProperty ("ft", (int) p.filter, nullptr).setProperty ("cut", p.cutoff, nullptr)
         .setProperty ("res", p.resonance, nullptr).setProperty ("drive", p.drive, nullptr).setProperty ("vin", (int) p.vintage, nullptr)
         .setProperty ("choke", p.choke, nullptr).setProperty ("level", p.level, nullptr).setProperty ("pan", p.pan, nullptr)
         .setProperty ("acc", p.accent, nullptr).setProperty ("groove", p.followGroove, nullptr).setProperty ("mute", p.mute, nullptr)
         .setProperty ("solo", p.solo, nullptr).setProperty ("slice", p.sliceOn, nullptr).setProperty ("slices", p.sliceCount, nullptr)
         .setProperty ("sfade", p.sliceFadeMs, nullptr)
         .setProperty ("mlock", p.lockMutate, nullptr).setProperty ("out", p.out, nullptr).setProperty ("var", p.variation, nullptr)
         .setProperty ("cvars", snap.coreVars[(size_t) i], nullptr);
        for (const auto& l : snap.layers[(size_t) i])
            if (l) { juce::ValueTree lt ("Layer"); putPcm (lt, l->original); t.appendChild (lt, nullptr); }

        if (const auto& set = snap.samples[(size_t) i])
        {
            if (! set->placeholderKey.empty()) t.setProperty ("key", juce::String (set->placeholderKey), nullptr);
            else
            {
                const auto& d = set->original;
                const int ch = d.stereo() ? 2 : 1;
                juce::MemoryBlock mb ((size_t) d.frames() * (size_t) ch * sizeof (int16_t));
                auto* out = static_cast<int16_t*> (mb.getData());
                for (int f = 0; f < d.frames(); ++f)
                    for (int c = 0; c < ch; ++c)
                    {
                        const float x = juce::jlimit (-1.f, 1.f, c == 0 ? d.left[(size_t) f] : d.right[(size_t) f]);
                        *out++ = (int16_t) juce::roundToInt (x * 32767.f);
                    }
                t.setProperty ("sr", d.sampleRate, nullptr).setProperty ("ch", ch, nullptr).setProperty ("pcm", mb, nullptr);
            }
        }
        pads.appendChild (t, nullptr);
    }
    return pads;
}

PullupSelectaProcessor::PadsSnapshot PullupSelectaProcessor::padsFromTree (const juce::ValueTree& pads) const
{
    PadsSnapshot snap;
    {
        // Pads missing from the save keep what they have now
        const juce::ScopedLock sl (modelLock);
        snap.params = sampler.params; snap.samples = sampler.samples; snap.layers = sampler.layers;
        snap.coreVars = coreVariations;
    }
    for (int i = 0; i < kPads && i < pads.getNumChildren(); ++i)
    {
        const auto t = pads.getChild (i);
        PadParams p = defaultPadParams (i);
        p.name = t.getProperty ("name", juce::String (p.name)).toString().toStdString();
        p.family = t.getProperty ("fam", p.family); p.tune = t.getProperty ("tune", 0.0f);
        p.start = t.getProperty ("start", 0.0f); p.end = t.getProperty ("end", 1.0f);
        p.reverse = t.getProperty ("rev", false); p.gated = t.getProperty ("gated", false);
        p.attackMs = t.getProperty ("att", 1.0f); p.decayMs = t.getProperty ("dec", p.decayMs);
        p.filter = (FilterType) (int) t.getProperty ("ft", 0); p.cutoff = t.getProperty ("cut", 20000.0f);
        p.resonance = t.getProperty ("res", 0.7f); p.drive = t.getProperty ("drive", 0.0f);
        p.vintage = (Vintage) (int) t.getProperty ("vin", 0); p.choke = t.getProperty ("choke", p.choke);
        p.level = t.getProperty ("level", 0.8f); p.pan = t.getProperty ("pan", 0.0f); p.accent = t.getProperty ("acc", 0.25f);
        p.followGroove = t.getProperty ("groove", true); p.mute = t.getProperty ("mute", false); p.solo = t.getProperty ("solo", false);
        p.sliceOn = t.getProperty ("slice", p.sliceOn); p.sliceCount = t.getProperty ("slices", p.sliceCount); p.sliceFadeMs = t.getProperty ("sfade", p.sliceFadeMs);
        p.lockMutate = t.getProperty ("mlock", p.lockMutate);
        p.out = juce::jlimit (0, Sampler::kMaxOuts - 1, (int) t.getProperty ("out", 0));
        p.variation = juce::jlimit (0, 3, (int) t.getProperty ("var", 0));
        snap.coreVars[(size_t) i] = juce::jlimit (0, 3, (int) t.getProperty ("cvars", 0));
        std::vector<std::shared_ptr<const SampleSet>> lay;
        for (const auto lt : t)
            if (lt.hasType ("Layer") && (int) lay.size() < Sampler::kMaxLayers)
                if (SampleData ld; getPcm (lt, ld)) lay.push_back (makeSampleSet (std::move (ld), p.vintage));
        snap.layers[(size_t) i] = std::move (lay);

        std::shared_ptr<const SampleSet> set;
        if (t.hasProperty ("pcm"))
        {
            const auto* mb = t.getProperty ("pcm").getBinaryData();
            const int ch = juce::jlimit (1, 2, (int) t.getProperty ("ch", 1));
            if (mb != nullptr && mb->getSize() >= (size_t) ch * 2 * 2)
            {
                SampleData d;
                d.sampleRate = t.getProperty ("sr", 44100.0);
                const auto frames = mb->getSize() / ((size_t) ch * sizeof (int16_t));
                const auto* in = static_cast<const int16_t*> (mb->getData());
                d.left.resize (frames);
                if (ch == 2) d.right.resize (frames);
                for (size_t f = 0; f < frames; ++f)
                {
                    d.left[f] = *in++ / 32767.f;
                    if (ch == 2) d.right[f] = *in++ / 32767.f;
                }
                set = makeSampleSet (std::move (d), p.vintage);
            }
        }
        if (! set)
        {
            const auto key = t.getProperty ("key", placeholderSounds()[(size_t) i].key).toString().toStdString();
            set = makeSampleSet (synthesizePlaceholder (key), p.vintage, key);
        }
        snap.params[(size_t) i] = p;
        snap.samples[(size_t) i] = std::move (set);
    }
    return snap;
}

void PullupSelectaProcessor::getStateInformation (juce::MemoryBlock& dest)
{
    juce::ValueTree root ("PullupSelecta");
    root.setProperty ("version", 3, nullptr); // 3 (1.17): outputs, layers, song, club-punch settings (all optional on load)
    root.setProperty ("savedBy", JucePlugin_VersionString, nullptr); // plugin version, for importing into later versions
    root.appendChild (params.copyState(), nullptr);
    {
        const juce::ScopedLock sl (modelLock);
        root.setProperty ("slot", sequencer.currentSlot(), nullptr);
        root.setProperty ("bpm", internalBpm.load(), nullptr);
        root.setProperty ("coreFit", coreFitToRole, nullptr);
        root.setProperty ("coreSpan", coreSpanDb, nullptr);
        root.setProperty ("corePunch", corePunch, nullptr).setProperty ("coreSub", coreSub, nullptr).setProperty ("coreKey", coreKey, nullptr);
        juce::StringArray layers; for (int l : coreLayer) layers.add (juce::String (l));
        root.setProperty ("coreLayers", layers.joinIntoString (","), nullptr);
        root.setProperty ("swing", sequencer.grooves()[kPresetSwingIndex].swing, nullptr);
        root.appendChild (patternsToTree(), nullptr);
        juce::ValueTree st ("Song");
        st.setProperty ("on", song.on, nullptr);
        for (int i = 0; i < song.count; ++i)
            st.appendChild (juce::ValueTree ("Entry").setProperty ("slot", song.entries[(size_t) i].slot, nullptr).setProperty ("rep", song.entries[(size_t) i].repeats, nullptr), nullptr);
        root.appendChild (st, nullptr);
    }
    {
        // Copy the pads under the lock (cheap: shared pointers), then encode the audio outside it
        PadsSnapshot snap;
        {
            const juce::ScopedLock sl (modelLock);
            snap.params = sampler.params; snap.samples = sampler.samples; snap.layers = sampler.layers;
        }
        snap.coreVars = coreVariations;
        root.appendChild (padsToTree (snap), nullptr);
    }
    if (core)
    {
        // The analysis is stored so reopening the project doesn't rescan the recording.
        auto c = core->toValueTree();
        juce::String mask;
        for (bool b : padFromCore) mask << (b ? "1" : "0");
        c.setProperty ("padsFromCore", mask, nullptr);
        root.appendChild (c, nullptr);
    }
    juce::MemoryOutputStream out (dest, false);
    root.writeToStream (out);
}

void PullupSelectaProcessor::setStateInformation (const void* data, int size)
{
    const auto root = juce::ValueTree::readFromData (data, (size_t) size);
    if (! root.hasType ("PullupSelecta")) return;

    if (auto p = root.getChildWithName (params.state.getType()); p.isValid()) params.replaceState (p);
    internalBpm = (double) root.getProperty ("bpm", 132.0);
    coreFitToRole = (bool) root.getProperty ("coreFit", true);
    coreSpanDb = (float) (double) root.getProperty ("coreSpan", 24.0);
    corePunch = (float) (double) root.getProperty ("corePunch", 0.5);
    coreSub = (float) (double) root.getProperty ("coreSub", 0.4);
    coreKey = juce::jlimit (-1, 23, (int) root.getProperty ("coreKey", -1));
    {
        coreLayer.fill (-1);
        const auto parts = juce::StringArray::fromTokens (root.getProperty ("coreLayers", "").toString(), ",", "");
        for (int i = 0; i < kPads && i < parts.size(); ++i) coreLayer[(size_t) i] = parts[i].getIntValue();
    }
    // Everything slow (migration, decoding audio, rebuilding the analysis) happens outside the lock;
    // the lock is held only to swap the results in, so playback never stalls.
    auto pts = root.getChildWithName ("Patterns");
    auto pads = root.getChildWithName ("Pads");
    if ((int) root.getProperty ("version", 1) < 2)
    {
        // Version 1 had melodic pads in Bank B. Keep Kick 2, Snare 2 and Perc 2 (now Conga), drop the rest.
        static const std::pair<int, int> keep[] { { 8, 12 }, { 9, 13 }, { 12, 14 } }; // new pad, old pad
        auto remap = [] (const juce::ValueTree& oldList, const juce::Identifier& childType, const juce::ValueTree& blank)
        {
            juce::ValueTree out (oldList.getType());
            for (int i = 0; i < kPads; ++i)
            {
                int from = i < 8 ? i : -1;
                for (auto& [n, o] : keep) if (n == i) from = o;
                auto c = from >= 0 && from < oldList.getNumChildren() ? oldList.getChild (from).createCopy() : blank.createCopy();
                if (! c.hasType (childType)) c = blank.createCopy();
                out.appendChild (c, nullptr);
            }
            return out;
        };
        juce::ValueTree newPts ("Patterns");
        for (const auto pt : pts)
        {
            auto np = remap (pt, "Row", juce::ValueTree ("Row").setProperty ("res", (int) Res::S16, nullptr));
            np.copyPropertiesFrom (pt, nullptr);
            newPts.appendChild (np, nullptr);
        }
        pts = newPts;
        pads = remap (pads, "Pad", juce::ValueTree ("Pad"));
    }
    // Version 3 (1.17) only added optional fields, so versions 2 and 3 load the same way.
    auto snap = padsFromTree (pads);
    Song newSong;
    if (auto st = root.getChildWithName ("Song"); st.isValid())
    {
        newSong.on = (bool) st.getProperty ("on", false);
        for (const auto e : st)
            if (e.hasType ("Entry") && newSong.count < Song::kMax)
                newSong.entries[(size_t) newSong.count++] = { juce::jlimit (0, kSlots - 1, (int) e.getProperty ("slot", 0)), juce::jlimit (1, 32, (int) e.getProperty ("rep", 1)) };
    }
    std::shared_ptr<chopper::ChopperSession> newCore;
    std::array<bool, kPads> newFromCore {};
    if (auto c = root.getChildWithName ("ChopperSession"); c.isValid())
    {
        auto session = std::make_shared<chopper::ChopperSession>();
        session->setRoleTemplate (corePadRoles());
        if (session->fromValueTree (c))
        {
            newCore = session;
            const auto mask = c["padsFromCore"].toString();
            for (int i = 0; i < kPads && i < mask.length(); ++i) newFromCore[(size_t) i] = mask[i] == '1';
        }
    }
    sampler.requestFadeAll(); // whatever is sounding fades out rather than cutting off
    {
        const juce::ScopedLock sl (modelLock);
        sequencer.grooves()[kPresetSwingIndex].swing = root.getProperty ("swing", 0.58);
        patternsFromTree (pts);
        sampler.params = snap.params;
        sampler.samples = snap.samples;
        sampler.layers = snap.layers;
        coreVariations = snap.coreVars;
        song = newSong;
        sequencer.setSong (song);
        core = newCore;
        padFromCore = newFromCore;
        sequencer.selectSlot ((int) root.getProperty ("slot", 0), true);
    }
    retireReplaced();
    refreshBaselines();
    // A freshly opened project starts with an empty undo history
    undoStack.clear(); redoStack.clear();
    undoBase = currentUndoState();
    undoSeenCount = editCount;
    // The saved pad settings win over the saved parameter values; make the DAW's view match them
    for (auto& row : padLast) for (auto& v : row) v = std::numeric_limits<float>::quiet_NaN();
    syncPadParamsToHost();
    juce::MessageManager::callAsync ([alive = std::weak_ptr<int> (lifetime), this]
    {
        if (! alive.expired() && onStateRestored) onStateRestored();
    });
}

juce::AudioProcessorEditor* PullupSelectaProcessor::createEditor() { return new PullupSelectaWindow (*this); }

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter() { return new PullupSelectaProcessor(); }

juce::StringArray PullupSelectaProcessor::rateNames() { return { "1/0.25", "1/0.5", "1/1", "1/2", "1/3", "1/4", "1/5", "1/6", "1/7", "1/8" }; }

double PullupSelectaProcessor::rateMultiplier (int index)
{
    static const double den[] = { 0.25, 0.5, 1, 2, 3, 4, 5, 6, 7, 8 };
    return 1.0 / den[juce::jlimit (0, 9, index)];
}
