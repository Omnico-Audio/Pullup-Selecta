#include "ChopperSession.h"
#include <type_traits>

namespace chopper
{

static_assert (std::is_trivially_copyable_v<Slice>, "Slice is serialised with memcpy");

//==============================================================================
void ReaderSource::readMono (int64_t start, float* dest, int numSamples)
{
    const int numCh = juce::jmax (1, (int) reader.numChannels);
    scratch.setSize (numCh, numSamples, false, false, true);
    scratch.clear();
    reader.read (scratch.getArrayOfWritePointers(), numCh, start, numSamples);

    juce::FloatVectorOperations::copy (dest, scratch.getReadPointer (0), numSamples);
    for (int c = 1; c < numCh; ++c)
        juce::FloatVectorOperations::add (dest, scratch.getReadPointer (c), numSamples);
    if (numCh > 1)
        juce::FloatVectorOperations::multiply (dest, 1.0f / (float) numCh, numSamples);
}

//==============================================================================
ChopperSession::ChopperSession()
{
    formats.registerBasicFormats();   // wav, aiff, flac, ogg, mp3 (where enabled), CoreAudio/WMF on mac/win
}

std::unique_ptr<juce::AudioFormatReader> ChopperSession::openReader()
{
    return std::unique_ptr<juce::AudioFormatReader> (formats.createReaderFor (sourceFile));
}

juce::String ChopperSession::safeTypeName (SoundType t)
{
    return juce::String (typeName (t)).replace ("/", "-");
}

bool ChopperSession::analyse (const juce::File& file, const AnalysisSettings& s,
                              ProgressSink* progress, juce::String& error)
{
    sourceFile = file;
    settings = s;
    auto reader = openReader();
    if (reader == nullptr)
    {
        error = "Couldn't read " + file.getFileName() + " (unsupported format?)";
        return false;
    }
    if (reader->lengthInSamples < (juce::int64) (reader->sampleRate * 0.1))
    {
        error = "File is too short to chop.";
        return false;
    }

    sourceChannels = (int) reader->numChannels;

    // Compressed formats seek slowly; only refine the onsets we actually use.
    const auto ext = file.getFileExtension().toLowerCase();
    settings.refineAllOnsets = ext == ".wav" || ext == ".aif" || ext == ".aiff" || ext == ".flac";

    ReaderSource src (*reader);
    result = Engine::analyse (src, settings, progress, classifier.params);

    if (result.cancelled) { error = "Cancelled"; return false; }
    if (! roleTemplate.empty()) Engine::buildKit (result, settings, &roleTemplate);
    if (result.slices.empty()) { error = "No distinct sounds found. Try raising Sensitivity."; return false; }
    return true;
}

void ChopperSession::rebuildKit (const AnalysisSettings& s)
{
    // keep the per-slot choices the user made where the role still matches
    std::vector<std::pair<SoundType, int>> previous;
    for (auto& slot : result.kit) previous.push_back ({ slot.role, slot.sliceIndex() });

    settings.numSlots = s.numSlots;
    settings.diversity = s.diversity;
    settings.alternativesPerSlot = s.alternativesPerSlot;
    Engine::buildKit (result, settings, roleTemplate.empty() ? nullptr : &roleTemplate);

    for (size_t i = 0; i < result.kit.size() && i < previous.size(); ++i)
    {
        auto& slot = result.kit[i];
        if (slot.role != previous[i].first) continue;
        for (size_t c = 0; c < slot.candidates.size(); ++c)
            if (slot.candidates[c] == previous[i].second) slot.selected = (int) c;
    }
}

KitSlot ChopperSession::pickForRole (int slot, SoundType role) const
{
    auto roles = roleTemplate.empty() ? Engine::defaultTemplate ((int) result.kit.size()) : roleTemplate;
    if (! juce::isPositiveAndBelow (slot, (int) roles.size())) return {};
    roles[(size_t) slot] = role;
    AnalysisResult copy = result;
    Engine::buildKit (copy, settings, &roles);
    auto k = copy.kit[(size_t) slot];
    k.role = role;
    return k;
}

void ChopperSession::setSlot (int slot, const KitSlot& k)
{
    if (juce::isPositiveAndBelow (slot, (int) result.kit.size())) result.kit[(size_t) slot] = k;
}

void ChopperSession::stepAlternative (int slot, int delta)
{
    if (! juce::isPositiveAndBelow (slot, (int) result.kit.size())) return;
    auto& k = result.kit[(size_t) slot];
    const int n = (int) k.candidates.size();
    if (n > 0) k.selected = ((k.selected + delta) % n + n) % n;
}

void ChopperSession::selectAlternative (int slot, int candidateIndex)
{
    if (! juce::isPositiveAndBelow (slot, (int) result.kit.size())) return;
    auto& k = result.kit[(size_t) slot];
    if (juce::isPositiveAndBelow (candidateIndex, (int) k.candidates.size())) k.selected = candidateIndex;
}

//==============================================================================
SliceAudio ChopperSession::renderSlot (int slot, const LevelSettings& level)
{
    if (! juce::isPositiveAndBelow (slot, (int) result.kit.size())) return {};
    return renderSlice (result.kit[(size_t) slot].sliceIndex(), level);
}

SliceAudio ChopperSession::renderSlice (int sliceIndex, const LevelSettings& level)
{
    SliceAudio out;
    if (! juce::isPositiveAndBelow (sliceIndex, (int) result.slices.size())) return out;
    auto reader = openReader();
    if (reader == nullptr) return out;

    auto& sl = result.slices[(size_t) sliceIndex];
    {
        ReaderSource src (*reader);
        Engine::refineOnset (src, sl, settings);   // no-op if already refined
    }

    const int numCh = juce::jlimit (1, 2, (int) reader->numChannels);
    const int num = (int) juce::jmin<int64_t> (sl.lengthSamples(), (int64_t) (reader->sampleRate * 30.0));
    if (num <= 0) return out;

    out.buffer.setSize (numCh, num);
    out.buffer.clear();
    reader->read (out.buffer.getArrayOfWritePointers(), numCh, sl.startSample, num);

    const int fadeIn  = juce::jmin (num / 2, (int) (reader->sampleRate * 0.002));
    const int fadeOut = juce::jmin (num / 2, (int) (reader->sampleRate * 0.015));
    for (int c = 0; c < numCh; ++c)
    {
        out.buffer.applyGainRamp (c, 0, fadeIn, 0.f, 1.f);
        out.buffer.applyGainRamp (c, num - fadeOut, fadeOut, 1.f, 0.f);
    }
    out.level = LevelMatcher::process (out.buffer.getArrayOfWritePointers(), numCh, num, reader->sampleRate, level, sl.type);

    out.sampleRate = reader->sampleRate;
    out.sliceIndex = sliceIndex;
    out.type = sl.type;
    out.label = typeName (sl.type);
    return out;
}

//==============================================================================
bool ChopperSession::writeWav (const juce::File& f, const SliceAudio& a, juce::String& error)
{
    f.deleteFile();
    std::unique_ptr<juce::OutputStream> stream (f.createOutputStream().release());
    if (stream == nullptr) { error = "Can't write " + f.getFullPathName(); return false; }

    juce::WavAudioFormat wav;
    std::unique_ptr<juce::AudioFormatWriter> writer (
        wav.createWriterFor (stream.get(), a.sampleRate, (unsigned int) a.buffer.getNumChannels(), 24, {}, 0));
    if (writer == nullptr) { error = "WAV writer failed"; return false; }
    stream.release();   // writer owns it now
    return writer->writeFromAudioSampleBuffer (a.buffer, 0, a.buffer.getNumSamples());
}

bool ChopperSession::exportKit (const juce::File& folder, const LevelSettings& level, juce::String& error)
{
    if (! folder.createDirectory()) { error = "Can't create " + folder.getFullPathName(); return false; }

    juce::Array<juce::var> slots;
    for (int i = 0; i < (int) result.kit.size(); ++i)
    {
        auto audio = renderSlot (i, level);
        if (! audio.isValid()) continue;

        const auto name = juce::String (i + 1).paddedLeft ('0', 2) + "_" + safeTypeName (audio.type) + ".wav";
        if (! writeWav (folder.getChildFile (name), audio, error)) return false;

        const auto& sl = result.slices[(size_t) audio.sliceIndex];
        auto* o = new juce::DynamicObject();
        o->setProperty ("slot", i + 1);
        o->setProperty ("midiNote", 36 + i);
        o->setProperty ("file", name);
        o->setProperty ("type", typeName (sl.type));
        o->setProperty ("role", typeName (result.kit[(size_t) i].role));
        o->setProperty ("confidence", sl.confidence);
        o->setProperty ("sourceTimeSec", (double) sl.onsetSample / result.sampleRate);
        o->setProperty ("lengthMs", 1000.0 * (double) sl.lengthSamples() / result.sampleRate);
        o->setProperty ("sourcePeakFrameDb", sl.features.peakDb);
        o->setProperty ("centroidHz", sl.features.centroidHz);
        o->setProperty ("pitchHz", sl.features.pitchHz);
        o->setProperty ("description", describeSlice (audio.sliceIndex));
        o->setProperty ("levelBand", LevelMatcher::bandName (audio.level.dominantBand));
        juce::Array<juce::var> shares;
        for (float sh : audio.level.bandShare) shares.add (juce::roundToInt (sh * 1000) / 1000.0);
        o->setProperty ("bandShares", shares);
        o->setProperty ("sourceRmsDb", audio.level.bodyRmsDb);
        o->setProperty ("targetRmsDb", audio.level.targetRmsDb);
        o->setProperty ("gainDb", audio.level.gainDb);
        o->setProperty ("rmsDb", audio.level.finalRmsDb());
        o->setProperty ("peakDb", audio.level.finalPeakDb());
        o->setProperty ("ceilingLimited", audio.level.ceilingLimited);
        o->setProperty ("highPassHz", audio.level.highPassHz);
        slots.add (juce::var (o));
    }

    auto* root = new juce::DynamicObject();
    root->setProperty ("source", sourceFile.getFileName());
    root->setProperty ("sampleRate", result.sampleRate);
    root->setProperty ("eventsDetected", (int) result.slices.size());
    auto* lv = new juce::DynamicObject();
    lv->setProperty ("mode", level.mode == LevelSettings::Mode::SpectralSlope ? "spectralSlope"
                           : level.mode == LevelSettings::Mode::PeakNormalise ? "peakNormalise" : "off");
    lv->setProperty ("spanDb", level.spanDb);
    lv->setProperty ("referenceRmsDb", level.referenceRmsDb);
    lv->setProperty ("ceilingDb", level.ceilingDb);
    lv->setProperty ("rumbleFilter", level.rumbleFilter);
    juce::Array<juce::var> bands;
    for (int b = 0; b < numLevelBands; ++b)
    {
        auto* bo = new juce::DynamicObject();
        bo->setProperty ("band", LevelMatcher::bandName (b));
        bo->setProperty ("targetRmsDb", level.referenceRmsDb + LevelMatcher::bandOffsetDb (b, level.spanDb));
        bands.add (juce::var (bo));
    }
    lv->setProperty ("bandTargets", bands);
    root->setProperty ("levels", juce::var (lv));
    root->setProperty ("slots", slots);
    folder.getChildFile ("kit.json").replaceWithText (juce::JSON::toString (juce::var (root)));
    return true;
}

juce::File ChopperSession::writeSliceToTempFile (int sliceIndex, const LevelSettings& level)
{
    auto audio = renderSlice (sliceIndex, level);
    if (! audio.isValid()) return {};
    auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("SampleChopper");
    dir.createDirectory();
    const auto name = sourceFile.getFileNameWithoutExtension().replaceCharacters (" #&'", "____")
                      + "_" + safeTypeName (audio.type) + "_" + juce::String (sliceIndex) + ".wav";
    auto f = dir.getChildFile (name);
    juce::String err;
    return writeWav (f, audio, err) ? f : juce::File();
}

juce::String ChopperSession::describeSlice (int sliceIndex) const
{
    if (! juce::isPositiveAndBelow (sliceIndex, (int) result.slices.size())) return {};
    const auto& s = result.slices[(size_t) sliceIndex];
    const auto& f = s.features;
    auto ms = [] (double sec) { return juce::String (juce::roundToInt (sec * 1000.0)) + " ms"; };
    juce::String t;
    t << typeName (s.type) << " (" << juce::roundToInt (s.confidence * 100) << "% margin): "
      << classifier.explain (f) << "  |  "
      << ms ((double) s.lengthSamples() / result.sampleRate) << ", attack " << ms (f.attackSec) << ", "
      << juce::String (f.peakDb, 1) << " dB peak, " << juce::roundToInt (f.snrDb) << " dB over floor, "
      << "centroid " << juce::String (f.centroidHz / 1000.f, 1) << " kHz";
    if (f.pitchHz > 0.f && f.pitchStrength > 0.33f) t << ", pitch " << juce::roundToInt (f.pitchHz) << " Hz";
    t << "  |  at " << juce::String ((double) s.onsetSample / result.sampleRate, 2) << " s";
    return t;
}

//==============================================================================
juce::ValueTree ChopperSession::toValueTree() const
{
    juce::ValueTree t ("ChopperSession");
    t.setProperty ("file", sourceFile.getFullPathName(), nullptr);
    t.setProperty ("sampleRate", result.sampleRate, nullptr);
    t.setProperty ("totalSamples", (juce::int64) result.totalSamples, nullptr);
    t.setProperty ("sensitivity", settings.sensitivity, nullptr);
    t.setProperty ("numSlots", settings.numSlots, nullptr);
    t.setProperty ("diversity", settings.diversity, nullptr);
    t.setProperty ("slices", juce::var (juce::MemoryBlock (result.slices.data(), result.slices.size() * sizeof (Slice))), nullptr);

    // overview, reduced to <= 8192 points to keep the host's project small
    const size_t n = result.overviewMin.size();
    const size_t step = juce::jmax<size_t> (1, (n + 8191) / 8192);
    std::vector<float> mm;
    for (size_t i = 0; i < n; i += step)
    {
        float lo = 0, hi = 0;
        for (size_t j = i; j < juce::jmin (n, i + step); ++j) { lo = juce::jmin (lo, result.overviewMin[j]); hi = juce::jmax (hi, result.overviewMax[j]); }
        mm.push_back (lo); mm.push_back (hi);
    }
    t.setProperty ("overviewSpp", (int) (result.overviewSamplesPerPoint * (int) step), nullptr);
    t.setProperty ("overview", juce::var (juce::MemoryBlock (mm.data(), mm.size() * sizeof (float))), nullptr);

    for (auto& slot : result.kit)
    {
        juce::ValueTree s ("Slot");
        s.setProperty ("role", (int) slot.role, nullptr);
        s.setProperty ("selected", slot.selected, nullptr);
        juce::StringArray c;
        for (int idx : slot.candidates) c.add (juce::String (idx));
        s.setProperty ("candidates", c.joinIntoString (","), nullptr);
        t.appendChild (s, nullptr);
    }
    return t;
}

bool ChopperSession::fromValueTree (const juce::ValueTree& t)
{
    if (! t.hasType ("ChopperSession")) return false;
    sourceFile = juce::File (t["file"].toString());
    result = {};
    result.sampleRate   = (double) t["sampleRate"];
    result.totalSamples = (juce::int64) t["totalSamples"];
    settings.sensitivity = (float) t.getProperty ("sensitivity", 0.5f);
    settings.numSlots    = (int) t.getProperty ("numSlots", 16);
    settings.diversity   = (float) t.getProperty ("diversity", 0.6f);

    if (auto* mb = t["slices"].getBinaryData())
    {
        result.slices.resize (mb->getSize() / sizeof (Slice));
        std::memcpy (result.slices.data(), mb->getData(), result.slices.size() * sizeof (Slice));
    }
    for (auto& s : result.slices) result.typeCounts[(size_t) s.type]++;

    if (auto* mb = t["overview"].getBinaryData())
    {
        const auto* f = static_cast<const float*> (mb->getData());
        const size_t n = mb->getSize() / sizeof (float) / 2;
        result.overviewMin.resize (n); result.overviewMax.resize (n);
        for (size_t i = 0; i < n; ++i) { result.overviewMin[i] = f[2 * i]; result.overviewMax[i] = f[2 * i + 1]; }
        result.overviewSamplesPerPoint = (int) t.getProperty ("overviewSpp", 512);
    }

    for (const auto& s : t)
    {
        if (! s.hasType ("Slot")) continue;
        KitSlot k;
        k.role = (SoundType) (int) s["role"];
        for (auto& tok : juce::StringArray::fromTokens (s["candidates"].toString(), ",", ""))
            if (tok.isNotEmpty() && juce::isPositiveAndBelow (tok.getIntValue(), (int) result.slices.size()))
                k.candidates.push_back (tok.getIntValue());
        k.selected = juce::jlimit (0, juce::jmax (0, (int) k.candidates.size() - 1), (int) s["selected"]);
        result.kit.push_back (k);
    }

    if (auto r = openReader()) sourceChannels = (int) r->numChannels;
    return ! result.slices.empty();
}

} // namespace chopper
