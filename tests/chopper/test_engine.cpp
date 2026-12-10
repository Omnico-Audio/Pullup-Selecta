// Offline test for the SampleChopper core.
//   ./test_engine                 -> labelled synthetic scene, accuracy report
//   ./test_engine --long 1800     -> timing on a 30 minute scene
//   ./test_engine --wav file.raw sr  -> analyse raw float32 mono file (from ffmpeg)
#include "SyntheticScene.h"
#include <chrono>
#include <cstdio>
#include <cstring>
#include <fstream>

using namespace chopper;

struct PrintProgress : ProgressSink
{
    float last = -1;
    void setProgress (float p, const char* stage) override
    { if (p - last >= 0.1f || p >= 1.f) { std::fprintf (stderr, "  %3d%%  %s\n", (int) (p * 100), stage); last = p; } }
};

static void printKit (const AnalysisResult& r)
{
    SoundClassifier c;
    std::printf ("\nKit (%zu slots):\n", r.kit.size());
    for (size_t i = 0; i < r.kit.size(); ++i)
    {
        const auto& slot = r.kit[i];
        const int idx = slot.sliceIndex();
        if (idx < 0) { std::printf ("  %2zu %-9s  (empty)\n", i + 1, typeName (slot.role)); continue; }
        const auto& s = r.slices[(size_t) idx];
        std::printf ("  %2zu %-9s @%8.3fs  len %5.0fms  got %-9s q%.2f  [%s]  +%zu alts\n", i + 1, typeName (slot.role),
                     s.onsetSample / r.sampleRate, s.lengthSamples() * 1000.0 / r.sampleRate, typeName (s.type),
                     s.quality, c.explain (s.features).c_str(), slot.candidates.size() - 1);
    }
}

static int runSynthetic (double seconds, bool report)
{
    test::SceneBuilder sb (48000.0, seconds, 1234);
    sb.addAmbience (-52.f);
    sb.scatterEvents (0.15, 1.2);

    PrintProgress pp;
    AnalysisSettings st;
    auto t0 = std::chrono::steady_clock::now();
    auto r = Engine::analyse (sb.src, st, &pp);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    std::printf ("Analysed %.0fs of audio in %.2fs (%.0fx realtime). %zu truth events, %zu detected.\n",
                 seconds, secs, seconds / secs, sb.truth.size(), r.slices.size());
    if (! report) { printKit (r); return 0; }

    // match truth -> detection within 30 ms (frame-level onset estimates)
    const int64_t tol = (int64_t) (0.03 * 48000);
    int matched = 0;
    int conf[numSoundTypes][numSoundTypes] {};
    std::vector<bool> used (r.slices.size(), false);
    for (auto& t : sb.truth)
    {
        // swells have no single "true" onset sample; allow 0.5 s for those
        const bool softType = t.type == SoundType::Shaker || t.type == SoundType::Texture || t.type == SoundType::Tone;
        const int64_t tl = softType ? (int64_t) (0.5 * 48000) : tol;
        int best = -1; int64_t bd = tl + 1;
        for (size_t i = 0; i < r.slices.size(); ++i)
        {
            const int64_t d = std::llabs (r.slices[i].onsetSample - t.onset);
            if (! used[i] && d < bd) { bd = d; best = (int) i; }
        }
        if (best >= 0)
        {
            used[(size_t) best] = true; ++matched;
            conf[(int) t.type][(int) r.slices[(size_t) best].type]++;
        }
    }
    int correct = 0;
    for (int i = 0; i < numSoundTypes; ++i) correct += conf[i][i];
    std::printf ("Recall %.1f%%  Precision %.1f%%  Type accuracy (matched) %.1f%%\n",
                 100.0 * matched / sb.truth.size(), 100.0 * matched / std::max<size_t> (1, r.slices.size()),
                 100.0 * correct / std::max (1, matched));

    std::printf ("\nConfusion (rows = truth, cols = predicted)\n%-9s", "");
    for (int j = 0; j < numSoundTypes; ++j) std::printf ("%9s", typeName ((SoundType) j));
    std::printf ("\n");
    for (int i = 0; i < numSoundTypes; ++i)
    {
        std::printf ("%-9s", typeName ((SoundType) i));
        for (int j = 0; j < numSoundTypes; ++j) std::printf ("%9d", conf[i][j]);
        std::printf ("\n");
    }
    printKit (r);
    return 0;
}

static int runRaw (const char* path, double sr, int slots)
{
    test::MemorySource src; src.sr = sr;
    std::ifstream f (path, std::ios::binary | std::ios::ate);
    if (! f) { std::fprintf (stderr, "cannot open %s\n", path); return 1; }
    const auto bytes = (size_t) f.tellg(); f.seekg (0);
    src.data.resize (bytes / sizeof (float));
    f.read (reinterpret_cast<char*> (src.data.data()), (std::streamsize) bytes);

    PrintProgress pp;
    AnalysisSettings st; st.numSlots = slots;
    auto t0 = std::chrono::steady_clock::now();
    auto r = Engine::analyse (src, st, &pp);
    const double secs = std::chrono::duration<double> (std::chrono::steady_clock::now() - t0).count();
    const double len = src.data.size() / sr;
    std::printf ("Analysed %.1fs in %.2fs (%.0fx realtime). %zu events.\nType counts:", len, secs, len / secs, r.slices.size());
    for (int t = 0; t < numSoundTypes; ++t) std::printf ("  %s %d", typeName ((SoundType) t), r.typeCounts[(size_t) t]);
    std::printf ("\n");
    printKit (r);

    // dump all slices as CSV for inspection
    std::ofstream csv (std::string (path) + ".slices.csv");
    csv << "onset_s,len_ms,type,conf,quality,peak_db,snr_db,attack_ms,decay_ms,centroid,flat,pitch_hz,pitch_str,low,lowmid,highmid,high,pre_db,soft,trunc\n";
    for (auto& s : r.slices)
    {
        const auto& x = s.features;
        csv << s.onsetSample / sr << ',' << s.lengthSamples() * 1000 / sr << ',' << typeName (s.type) << ',' << s.confidence << ','
            << s.quality << ',' << x.peakDb << ',' << x.snrDb << ',' << x.attackSec * 1000 << ',' << x.decaySec * 1000 << ','
            << x.centroidHz << ',' << x.flatness << ',' << x.pitchHz << ',' << x.pitchStrength << ','
            << x.bandRatio[0] << ',' << x.bandRatio[1] << ',' << x.bandRatio[2] << ',' << x.bandRatio[3] << ','
            << x.preEnergyDb << ',' << x.softOnset << ',' << x.truncated << '\n';
    }

    // render kit slices for listening
    for (size_t i = 0; i < r.kit.size(); ++i)
    {
        const int idx = r.kit[i].sliceIndex();
        if (idx < 0) continue;
        auto& sl = r.slices[(size_t) idx];
        LevelReport lr;
        auto audio = Engine::renderSliceMono (src, sl, LevelSettings {}, &lr);
        std::printf ("  pad %2zu %-9s band %-12s shares", i + 1, typeName (sl.type), LevelMatcher::bandName (lr.dominantBand));
        for (float sh : lr.bandShare) std::printf (" %3.0f", sh * 100);
        std::printf ("%%   src %6.1f  target %6.1f  final rms %6.1f  peak %5.1f%s\n", lr.bodyRmsDb, lr.targetRmsDb,
                     lr.finalRmsDb(), lr.finalPeakDb(), lr.ceilingLimited ? "  CEILING" : "");
        std::string tn = typeName (sl.type);
        for (auto& c : tn) if (c == '/') c = '-';
        char name[512];
        std::snprintf (name, sizeof name, "%s.slot%02zu_%s.raw", path, i + 1, tn.c_str());
        std::ofstream o (name, std::ios::binary);
        o.write (reinterpret_cast<const char*> (audio.data()), (std::streamsize) (audio.size() * sizeof (float)));
    }
    return 0;
}

int main (int argc, char** argv)
{
    if (argc >= 3 && std::strcmp (argv[1], "--long") == 0) return runSynthetic (std::atof (argv[2]), false);
    if (argc >= 4 && std::strcmp (argv[1], "--raw") == 0)  return runRaw (argv[2], std::atof (argv[3]), argc >= 5 ? std::atoi (argv[4]) : 16);
    return runSynthetic (180.0, true);
}
