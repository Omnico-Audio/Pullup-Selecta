// Processor-level tests: render audio, load a sample file, and round-trip the saved state.
#include "../Source/plugin/PluginProcessor.h"
#include "../Source/plugin/PluginEditor.h"
#include "../Source/engine/PatternTools.h"
#include "chopper/SyntheticScene.h"
#include <cstdio>
#include <thread>
#include <atomic>

static int failures = 0, checks = 0;
#define CHECK(cond) do { ++checks; if (! (cond)) { ++failures; std::printf ("FAIL %s:%d  %s\n", __FILE__, __LINE__, #cond); } } while (0)

static double renderSeconds (PullupSelectaProcessor& p, double seconds, bool& finite)
{
    juce::AudioBuffer<float> buf (2, 512);
    juce::MidiBuffer midi;
    double peak = 0;
    finite = true;
    for (int i = 0; i < (int) (seconds * 48000 / 512); ++i)
    {
        p.processBlock (buf, midi);
        for (int c = 0; c < 2; ++c)
            for (int s = 0; s < 512; ++s)
            {
                const float x = buf.getSample (c, s);
                finite &= std::isfinite (x);
                peak = std::max (peak, (double) std::abs (x));
            }
    }
    return peak;
}

int main()
{
    juce::ScopedJuceInitialiser_GUI init;

    PullupSelectaProcessor p;
    // MIDI out (1.11) must be declared to hosts, or some hide the plugin's MIDI output port.
    CHECK (p.producesMidi());
    CHECK (p.acceptsMidi());
    p.prepareToPlay (48000, 512);
    bool finite = true;
    CHECK (renderSeconds (p, 0.5, finite) < 1e-9); // stopped: silence
    p.internalPlaying = true;
    const double peak = renderSeconds (p, 2.0, finite);
    CHECK (finite);
    CHECK (peak > 0.05 && peak < 1.5);

    // MIDI note C1 triggers pad 1 even when stopped
    p.internalPlaying = false;
    renderSeconds (p, 0.2, finite);
    {
        juce::AudioBuffer<float> buf (2, 512);
        juce::MidiBuffer midi;
        midi.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 10);
        p.processBlock (buf, midi);
        CHECK (buf.getMagnitude (0, 512) > 0.01f);
    }

    // Load a WAV file onto pad 4
    const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ps_test.wav");
    {
        juce::AudioBuffer<float> tone (2, 24000);
        for (int s = 0; s < 24000; ++s) { tone.setSample (0, s, 0.5f * std::sin (s * 0.05f)); tone.setSample (1, s, 0.4f * std::sin (s * 0.05f)); }
        tmp.deleteFile();
        juce::WavAudioFormat wav;
        std::unique_ptr<juce::OutputStream> os (tmp.createOutputStream());
        auto writer = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (2).withBitsPerSample (16));
        CHECK (writer != nullptr);
        if (writer) writer->writeFromAudioSampleBuffer (tone, 0, tone.getNumSamples());
    }
    CHECK (p.loadSampleFile (3, tmp).isEmpty());
    CHECK (p.sampler.params[3].name == "ps_test");
    CHECK (p.sampler.samples[3]->original.frames() == 24000);
    CHECK (p.sampler.samples[3]->original.stereo());

    // Edit some state, then save and restore into a fresh instance
    p.loadPreset (ps::findPreset ("Polymeter 16/15/13/11"), true);
    p.edit ([&] { p.patterns[0].rows[1].steps[7].setLock (ps::LockParam::Tune, 5.0f); p.sampler.params[2].vintage = ps::Vintage::SP1200; });
    juce::MemoryBlock state;
    p.getStateInformation (state);
    CHECK (state.getSize() > 24000 * 2 * 2);

    PullupSelectaProcessor q;
    q.setStateInformation (state.getData(), (int) state.getSize());
    CHECK (q.patterns[0].preset == ps::findPreset ("Polymeter 16/15/13/11"));
    CHECK (q.patterns[0].rows[4].loopLength == 15);
    CHECK (q.patterns[0].rows[1].steps.count (7) && q.patterns[0].rows[1].steps[7].hasLock (ps::LockParam::Tune));
    CHECK (std::abs (q.patterns[0].rows[1].steps[7].locks[(size_t) ps::LockParam::Tune] - 5.0f) < 1e-4f);
    CHECK (q.sampler.params[3].name == "ps_test");
    CHECK (q.sampler.samples[3] && q.sampler.samples[3]->original.frames() == 24000 && q.sampler.samples[3]->original.stereo());
    CHECK (q.sampler.samples[0] && q.sampler.samples[0]->placeholderKey == "kick");
    CHECK (q.sampler.params[2].vintage == ps::Vintage::SP1200);
    CHECK (std::abs (q.internalBpm.load() - 124.0) < 1e-6);

    q.prepareToPlay (48000, 512);
    q.internalPlaying = true;
    const double qpeak = renderSeconds (q, 2.0, finite);
    CHECK (finite && qpeak > 0.05);

    // Fill: tap-to-arm with a chosen fill
    {
        PullupSelectaProcessor f;
        f.prepareToPlay (48000, 512);
        int idx = -1;
        for (size_t i = 0; i < ps::fills().size(); ++i) if (ps::fills()[i].name == "Tom descent") idx = (int) i;
        auto* choice = f.params.getParameter ("fillChoice");
        choice->setValueNotifyingHost (choice->convertTo0to1 ((float) (ps::FirstFill + idx)));
        f.internalPlaying = true;
        f.fillArmRequest = true;
        renderSeconds (f, 4.0, finite);
        CHECK (finite);
        CHECK (f.sequencer.lastFillIndex.load() == idx);
    }

    // Projects saved with the version 1 kit (melodic Bank B) migrate to the drums-only layout
    {
        auto root = juce::ValueTree::readFromData (state.getData(), state.getSize());
        root.setProperty ("version", 1, nullptr);
        auto pads = root.getChildWithName ("Pads");
        pads.getChild (12).setProperty ("name", "Old Kick 2", nullptr);
        pads.getChild (8).setProperty ("name", "Old Vox", nullptr);
        auto row12 = root.getChildWithName ("Patterns").getChild (0).getChild (12);
        row12.removeAllChildren (nullptr);
        row12.appendChild (juce::ValueTree ("Step").setProperty ("i", 5, nullptr), nullptr);
        juce::MemoryOutputStream out;
        root.writeToStream (out);

        PullupSelectaProcessor m;
        m.setStateInformation (out.getData(), (int) out.getDataSize());
        CHECK (m.sampler.params[8].name == "Old Kick 2");
        CHECK (m.patterns[0].rows[8].steps.count (5) == 1);
        CHECK (m.sampler.params[10].name == "Tom Hi");
        CHECK (m.sampler.samples[15] && m.sampler.samples[15]->placeholderKey == "crash");
        CHECK (m.patterns[0].preset == q.patterns[0].preset);
    }

    // Presets are saved by name; saves from 1.0-1.2 (list position only) map through the old order
    {
        auto root = juce::ValueTree::readFromData (state.getData(), state.getSize());
        auto pts = root.getChildWithName ("Patterns");
        pts.getChild (0).removeProperty ("presetName", nullptr);
        pts.getChild (0).setProperty ("preset", 49, nullptr);   // "Jungle" in the old 68-preset list
        pts.getChild (1).removeProperty ("presetName", nullptr);
        pts.getChild (1).setProperty ("preset", 3, nullptr);    // "4x4 garage"
        juce::MemoryOutputStream out;
        root.writeToStream (out);
        PullupSelectaProcessor old;
        old.setStateInformation (out.getData(), (int) out.getDataSize());
        CHECK (old.patterns[0].preset == ps::findPreset ("Amen jungle"));
        CHECK (old.patterns[1].preset == ps::findPreset ("4x4 garage"));
        CHECK (q.patterns[0].preset == ps::findPreset ("Polymeter 16/15/13/11")); // saved by name
    }

    // Several files and folders: consecutive pads, natural filename order
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ps_multi");
        dir.deleteRecursively();
        dir.createDirectory();
        for (int i = 1; i <= 18; ++i) tmp.copyFileTo (dir.getChildFile ("Hit " + juce::String (i) + ".wav"));
        dir.getChildFile ("notes.txt").replaceWithText ("not audio");

        PullupSelectaProcessor m;
        const auto msg = m.loadSampleFiles (0, { dir });
        CHECK (m.sampler.params[0].name == "Hit 1");
        CHECK (m.sampler.params[1].name == "Hit 2");    // natural order: 2 before 10
        CHECK (m.sampler.params[9].name == "Hit 10");
        CHECK (m.sampler.params[15].name == "Hit 16");
        CHECK (msg.contains ("16 samples onto pads 1-16"));
        CHECK (msg.contains ("2 files didn't fit"));
        CHECK (msg.contains ("Skipped 1 item"));

        PullupSelectaProcessor n;
        const auto msg2 = n.loadSampleFiles (14, { dir.getChildFile ("Hit 3.wav"), dir.getChildFile ("Hit 1.wav"), dir.getChildFile ("Hit 2.wav") });
        CHECK (n.sampler.params[14].name == "Hit 1" && n.sampler.params[15].name == "Hit 2");
        CHECK (n.sampler.params[13].name == "Cowbell"); // untouched
        CHECK (msg2.contains ("drop onto pad 1"));
        dir.deleteRecursively();
    }

    // User presets: Init, edit marker (*), save, load, rename, delete; factory presets untouched
    {
        auto dir = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ps_user_presets");
        dir.deleteRecursively();
        PullupSelectaProcessor u;
        u.userPresetDirOverride = dir;
        const int garage = ps::findPreset ("2-step garage");
        CHECK (garage >= 0);
        u.loadPreset (garage, true);
        CHECK (u.presetDisplayName (0) == "2-step garage");
        CHECK (! u.isModified (0));
        u.edit ([&] { u.patterns[0].rows[5].steps[3].velocity = 0.4f; });
        CHECK (u.isModified (0));
        CHECK (u.presetDisplayName (0) == "2-step garage*");

        CHECK (u.saveUserPreset ("2-step garage*").isEmpty());
        CHECK (u.userPresetNames().contains ("2-step garage*"));
        CHECK (u.presetDisplayName (0) == "2-step garage*" && ! u.isModified (0)); // the name, not the edit marker
        CHECK (juce::String (ps::presets()[(size_t) garage].def.name) == "2-step garage"); // factory list unchanged

        const auto saved = u.patterns[0];
        u.loadInit();
        CHECK (u.patterns[0].empty() && u.presetDisplayName (0) == "Init");
        CHECK (u.loadUserPreset ("2-step garage*", false));
        CHECK (ps::samePattern (u.patterns[0], saved));
        CHECK (u.patterns[0].rows[5].steps.count (3));

        CHECK (u.renameUserPreset ("2-step garage*", "My garage").isEmpty());
        CHECK (u.userPresetNames().contains ("My garage") && ! u.userPresetNames().contains ("2-step garage*"));
        CHECK (u.presetDisplayName (0) == "My garage");
        CHECK (u.saveUserPreset ("Second").isEmpty());
        CHECK (u.renameUserPreset ("Second", "My garage").isNotEmpty()); // won't clobber another preset
        CHECK (u.deleteUserPreset ("Second"));
        CHECK (u.userPresetNames().size() == 1);

        // Lengthening a pattern repeats the beat into the new bars
        u.loadPreset (garage, false);
        const auto one = u.patterns[0];
        u.edit ([&] { ps::extendPattern (u.patterns[0], one.length16 * 2); });
        CHECK (u.patterns[0].length16 == one.length16 * 2);
        const int n0 = one.stepCount (0);
        CHECK (one.rows[0].loopLength == 0 && ! one.rows[0].steps.empty());
        for (auto& [i, st] : one.rows[0].steps)
            if (i < n0) CHECK (u.patterns[0].rows[0].steps.count (i + n0));
        CHECK (u.isModified (0));
        dir.deleteRecursively();
    }

    // Core recording: analyse a 2-minute synthetic field recording, fill the pads, alternatives, retake, assign, preview, state
    {
        test::SceneBuilder sb (48000.0, 120.0, 77);
        sb.addAmbience (-52.f);
        sb.scatterEvents (0.15, 1.2);
        auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ps_core_test.wav");
        wav.deleteFile();
        {
            juce::WavAudioFormat fmt;
            auto os = wav.createOutputStream();
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (os.release(), 48000, 1, 24, {}, 0));
            juce::AudioBuffer<float> b (1, (int) sb.src.data.size());
            b.copyFrom (0, 0, sb.src.data.data(), b.getNumSamples());
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        PullupSelectaProcessor c;
        c.prepareToPlay (48000, 512);
        bool finished = false;
        juce::String err = "not run";
        c.analyseCore (wav, [&] (juce::String e) { err = e; finished = true; });
        CHECK (c.isCoreAnalysing());
        for (int i = 0; i < 1200 && ! finished; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        CHECK (finished && err.isEmpty());
        CHECK (c.core != nullptr && c.core->getResult().kit.size() == 16);
        CHECK (c.core && c.core->getResult().slices.size() > 50);
        if (c.core && c.core->getResult().kit.size() == 16)
        {
            const auto& r = c.core->getResult();
            auto f = [&] (int pad) { return r.slices[(size_t) r.kit[(size_t) pad].sliceIndex()].features; };
            if (f (10).pitchHz > 0 && f (11).pitchHz > 0) CHECK (f (10).pitchHz >= f (11).pitchHz); // Tom Hi is the higher tom
            CHECK (f (4).durationSec <= f (5).durationSec);                                        // closed hat is the shorter hat

            const auto msg = c.buildKitFromCore (0);
            CHECK (msg.startsWith ("Filled pads 1-16"));
            CHECK (c.padFromCore[0] && c.padFromCore[15]);
            CHECK (c.sampler.samples[0] && c.sampler.samples[0]->placeholderKey.empty());
            CHECK (juce::String (c.sampler.params[0].name).startsWith ("Kick"));

            const auto before = c.sampler.samples[0];
            CHECK (c.stepCoreAlternative (0, 1).contains ("choice 2 of"));
            CHECK (c.sampler.samples[0] != before);

            CHECK (c.retakeAs (15, chopper::SoundType::Click).contains ("retaken as Rim"));
            CHECK (c.core->getResult().kit[15].role == chopper::SoundType::Click);

            int anyTexture = -1;
            for (int i = 0; i < (int) r.slices.size(); ++i) if (r.slices[(size_t) i].type == chopper::SoundType::Texture) { anyTexture = i; break; }
            if (anyTexture >= 0)
            {
                CHECK (c.assignCoreSlice (3, anyTexture).startsWith ("Pad 4"));
                CHECK (c.core->getResult().kit[3].sliceIndex() == anyTexture);
            }

            // Preview plays with the sequencer stopped
            c.internalPlaying = false;
            bool fin = true;
            renderSeconds (c, 0.3, fin);
            c.auditionCoreSlice (r.kit[0].sliceIndex());
            CHECK (renderSeconds (c, 0.3, fin) > 0.01 && fin);

            c.internalPlaying = true;
            CHECK (renderSeconds (c, 2.0, fin) > 0.01 && fin);
            c.internalPlaying = false;

            // Saved with the project: the analysis comes back without rescanning
            juce::MemoryBlock st;
            c.getStateInformation (st);
            PullupSelectaProcessor d;
            d.setStateInformation (st.getData(), (int) st.getSize());
            CHECK (d.core != nullptr && d.core->getResult().slices.size() == r.slices.size());
            CHECK (d.padFromCore[0] && d.core && d.core->getResult().kit[15].role == chopper::SoundType::Click);
            CHECK (d.core && d.stepCoreAlternative (0, 1).startsWith ("Pad 1"));

            // Kit sounds are capped at 3.5 s (10 s for textures) and Fit to role keeps peaks under -1 dBFS
            for (int pad = 0; pad < 16; ++pad)
                if (c.padFromCore[(size_t) pad] && c.sampler.samples[(size_t) pad])
                {
                    const auto& d = c.sampler.samples[(size_t) pad]->original;
                    const bool tex = c.core->getResult().kit[(size_t) pad].role == chopper::SoundType::Texture;
                    CHECK (d.seconds() <= (tex ? 10.0 : 3.5) + 1e-6);
                    float pk = 0; for (float v : d.left) pk = std::max (pk, std::abs (v));
                    CHECK (pk <= juce::Decibels::decibelsToGain (-0.9f));
                }
            {
                // A hat fitted to its role loses its low end: a 100 Hz tone drops far more than an 8 kHz one
                juce::AudioBuffer<float> lo (1, 48000), hi (1, 48000);
                for (int i = 0; i < 48000; ++i) { lo.setSample (0, i, 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 100 * i / 48000.0));
                                                  hi.setSample (0, i, 0.5f * (float) std::sin (2 * juce::MathConstants<double>::pi * 8000 * i / 48000.0)); }
                juce::AudioBuffer<float> both (1, 48000);
                both.copyFrom (0, 0, lo, 0, 0, 48000); both.addFrom (0, 0, hi, 0, 0, 48000);
                PullupSelectaProcessor::fitToRole (both, 48000, chopper::SoundType::HighHit, 24.f);
                // correlate with each tone to measure what's left of it
                double cl = 0, ch = 0;
                for (int i = 24000; i < 48000; ++i) { cl += both.getSample (0, i) * lo.getSample (0, i); ch += both.getSample (0, i) * hi.getSample (0, i); }
                CHECK (std::abs (cl) * 20 < std::abs (ch));
            }
            CHECK (std::abs (c.sampler.params[6].level - 0.8f) < 1e-6f || ! c.padFromCore[6]); // recorded pads start level (Fit to role balanced them)
            c.useSynthKit();
            CHECK (std::none_of (c.padFromCore.begin(), c.padFromCore.end(), [] (bool b) { return b; }));
            CHECK (std::abs (c.sampler.params[6].level - ps::defaultPadParams (6).level) < 1e-6f);   // and the built-in kit's balance comes back
            c.buildKitFromCore (0);

            // A normal sample on a pad is no longer a core pad
            c.restorePlaceholder (2);
            CHECK (! c.padFromCore[2]);
        }
        wav.deleteFile();
    }

    // Rate: in a DAW, Pullup plays at the DAW's tempo times the ratio and never runs its own clock
    {
        struct Head : juce::AudioPlayHead
        {
            bool playing = true; double ppq = 8.0;
            juce::Optional<PositionInfo> getPosition() const override
            {
                PositionInfo i; i.setIsPlaying (playing); i.setBpm (120.0); i.setPpqPosition (ppq); return i;
            }
        } head;
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_VST3);
        PullupSelectaProcessor v;
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_Undefined);
        CHECK (! v.isStandalone());
        v.prepareToPlay (48000, 512);
        v.setPlayHead (&head);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        const auto names = PullupSelectaProcessor::rateNames();
        CHECK (names.size() == 10 && names[2] == "1/1");
        auto setRate = [&] (int i) { auto* prm = v.params.getParameter ("rate"); prm->setValueNotifyingHost (prm->convertTo0to1 ((float) i)); };
        setRate (2); v.processBlock (b, m); CHECK (std::abs (v.effectiveBpm.load() - 120.0) < 1e-9);
        setRate (0); v.processBlock (b, m); CHECK (std::abs (v.effectiveBpm.load() - 480.0) < 1e-9);  // 1/0.25 = 4x
        setRate (4); v.processBlock (b, m); CHECK (std::abs (v.effectiveBpm.load() - 40.0) < 1e-9);   // 1/3
        setRate (9); v.processBlock (b, m); CHECK (std::abs (v.effectiveBpm.load() - 15.0) < 1e-9);   // 1/8
        // DAW stopped: nothing plays, even if the Standalone's play flag is set
        head.playing = false;
        v.internalPlaying = true;
        bool fin = true;
        renderSeconds (v, 3.0, fin);                   // let the tails of the hits above die away
        CHECK (renderSeconds (v, 1.0, fin) < 1e-6);
        v.setPlayHead (nullptr);
    }

    // MIDI out: the pattern's hits come out as notes C1 and up, each with a note-off; stopping ends them all
    {
        PullupSelectaProcessor q;
        q.prepareToPlay (48000, 512);
        q.loadPreset (ps::findPreset ("2-step garage"), true);
        q.internalPlaying = true;
        juce::AudioBuffer<float> b (2, 512);
        int ons = 0, offs = 0, kicks = 0;
        std::array<int, 128> open {};
        for (int blk = 0; blk < 400; ++blk) // about 4 s
        {
            juce::MidiBuffer m;
            q.processBlock (b, m);
            for (const auto meta : m)
            {
                const auto msg = meta.getMessage();
                CHECK (meta.samplePosition >= 0 && meta.samplePosition < 512);
                CHECK (msg.getChannel() == 1 && msg.getNoteNumber() >= 36 && msg.getNoteNumber() <= 51);
                if (msg.isNoteOn()) { ++ons; ++open[(size_t) msg.getNoteNumber()]; if (msg.getNoteNumber() == 36) ++kicks; }
                if (msg.isNoteOff()) { ++offs; --open[(size_t) msg.getNoteNumber()]; }
            }
        }
        CHECK (ons > 20 && kicks >= 4);
        q.internalPlaying = false;
        { juce::MidiBuffer m; q.processBlock (b, m); for (const auto meta : m) if (meta.getMessage().isNoteOff()) { ++offs; --open[(size_t) meta.getMessage().getNoteNumber()]; } }
        CHECK (ons == offs);
        for (int v : open) CHECK (v == 0);
        // Off switch: no notes
        auto* prm = q.params.getParameter ("midiOut"); prm->setValueNotifyingHost (0.f);
        q.internalPlaying = true;
        int extra = 0;
        for (int blk = 0; blk < 100; ++blk) { juce::MidiBuffer m; q.processBlock (b, m); extra += m.getNumEvents(); }
        CHECK (extra == 0);
    }

    tmp.deleteFile();
    // 1.15: per-pad controls are DAW parameters, both ways
    {
        PullupSelectaProcessor q;
        q.prepareToPlay (48000, 512);
        auto* tune = q.params.getParameter ("p2_tune");
        auto* mute = q.params.getParameter ("p5_mute");
        CHECK (tune != nullptr && mute != nullptr && q.params.getParameter ("p16_pan") != nullptr && q.params.getParameter ("p9_decay") != nullptr);
        tune->setValueNotifyingHost (tune->convertTo0to1 (7.f));
        mute->setValueNotifyingHost (1.f);
        juce::AudioBuffer<float> b (2, 512); juce::MidiBuffer m;
        q.processBlock (b, m);
        CHECK (std::abs (q.sampler.params[1].tune - 7.f) < 0.02f);   // the DAW moved the pad
        CHECK (q.sampler.params[4].mute);
        q.edit ([&] { q.sampler.params[2].level = 0.5f; q.sampler.params[4].mute = false; });
        q.syncPadParamsToHost();                                       // the plugin moved the pad
        CHECK (std::abs (q.params.getRawParameterValue ("p3_level")->load() - 0.5f) < 1e-4f);
        CHECK (mute->getValue() < 0.5f);
        q.processBlock (b, m);
        CHECK (std::abs (q.sampler.params[2].level - 0.5f) < 1e-4f && ! q.sampler.params[4].mute); // and nothing fights back
        // Saved and restored with the project
        q.edit ([&] { q.sampler.params[6].decayMs = 900.f; });
        juce::MemoryBlock st; q.getStateInformation (st);
        PullupSelectaProcessor r; r.setStateInformation (st.getData(), (int) st.getSize());
        CHECK (std::abs (r.sampler.params[6].decayMs - 900.f) < 1.f && std::abs (r.params.getRawParameterValue ("p7_decay")->load() - 900.f) < 1.f);
    }
    // 1.15: multi-out. Outputs 2-8 start off; once enabled, a routed pad plays there and not on main
    {
        PullupSelectaProcessor q;
        CHECK (q.getBusCount (false) == 8);
        CHECK (q.getBus (false, 1) != nullptr && ! q.getBus (false, 1)->isEnabled());
        auto layout = q.getBusesLayout();
        layout.outputBuses.getReference (1) = juce::AudioChannelSet::stereo();
        CHECK (q.setBusesLayout (layout));
        q.prepareToPlay (48000, 512);
        q.routeOutputs (1);                                   // by group: the kick goes to output 2
        CHECK (q.sampler.params[0].out == 1 && q.sampler.params[4].out == 3);
        q.edit ([&] { for (int p = 1; p < ps::kPads; ++p) q.sampler.params[(size_t) p].mute = true; });
        juce::AudioBuffer<float> b (q.getTotalNumOutputChannels(), 512);
        double mainE = 0, auxE = 0;
        for (int blk = 0; blk < 20; ++blk)
        {
            juce::MidiBuffer m;
            if (blk == 0) m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 110), 0);
            q.processBlock (b, m);
            auto mainB = q.getBusBuffer (b, false, 0), aux = q.getBusBuffer (b, false, 1);
            mainE += mainB.getRMSLevel (0, 0, 512); auxE += aux.getRMSLevel (0, 0, 512);
        }
        CHECK (auxE > 0.05 && mainE < 1e-6);
        q.routeOutputs (0);
        CHECK (q.sampler.params[0].out == 0);
    }
    // 1.15: club punch helpers
    {
        // Pitch: a decaying 55 Hz kick body is found within a few cents
        juce::AudioBuffer<float> kb (1, 24000);
        for (int i = 0; i < 24000; ++i) kb.setSample (0, i, (float) (std::sin (2 * juce::MathConstants<double>::pi * 55.0 * i / 48000.0) * std::exp (-i / 12000.0)));
        float conf = 0;
        const float hz = PullupSelectaProcessor::detectPitch (kb, 48000, 35.f, 160.f, conf);
        CHECK (std::abs (hz - 55.f) < 0.5f && conf > 0.8f);
        // Key: 55 Hz is A. A minor and Bb major both contain A, so nothing moves; Ab major has no A, so it moves a semitone
        CHECK (std::abs (PullupSelectaProcessor::semitonesToKey (55.f, 9)) < 0.01f);
        CHECK (std::abs (PullupSelectaProcessor::semitonesToKey (55.f, 12 + 10) - 0.f) < 0.01f); // A is in Bb major
        CHECK (std::abs (std::abs (PullupSelectaProcessor::semitonesToKey (55.f, 12 + 8)) - 1.f) < 0.01f); // Ab major has G and Ab, not A
        juce::AudioBuffer<float> rs (kb);
        PullupSelectaProcessor::resampleBySemitones (rs, 12.f);
        CHECK (std::abs (rs.getNumSamples() - 12000) <= 1);
        // Fit to role on a kick: sub added, attack lifted, peaks under -1 dBFS, loudest 30 ms near its target
        juce::AudioBuffer<float> kick (1, 24000);
        for (int i = 0; i < 24000; ++i) kick.setSample (0, i, (float) (0.3 * std::sin (2 * juce::MathConstants<double>::pi * 60.0 * i / 48000.0) * std::exp (-i / 6000.0)));
        PullupSelectaProcessor::fitToRole (kick, 48000, chopper::SoundType::LowHit, 24.f, 0.5f, 0.4f);
        CHECK (kick.getMagnitude (0, 0, 24000) <= juce::Decibels::decibelsToGain (-0.95f));
        CHECK (std::abs (PullupSelectaProcessor::loudestWindowDb (kick, 48000, 0.03) - PullupSelectaProcessor::attackTargetDb (chopper::SoundType::LowHit, 24.f)) < 6.f);
        CHECK (PullupSelectaProcessor::attackTargetDb (chopper::SoundType::HighHit, 24.f) < PullupSelectaProcessor::attackTargetDb (chopper::SoundType::MidHit, 24.f));
        CHECK (PullupSelectaProcessor::attackTargetDb (chopper::SoundType::HighHit, 0.f) == PullupSelectaProcessor::attackTargetDb (chopper::SoundType::LowHit, 0.f));
    }
    // 1.16: MIDI export, song state, layers
    {
        PullupSelectaProcessor q;
        q.prepareToPlay (48000, 512);
        q.loadPreset (ps::findPreset ("2-step garage"), true);
        juce::String msg;
        const auto f = q.exportMidi (false, msg);
        CHECK (f.existsAsFile());
        juce::MidiFile mf;
        { juce::FileInputStream in (f); CHECK (mf.readFrom (in)); }
        int ons = 0, kicks = 0;
        if (mf.getNumTracks() >= 2)
            for (auto* m : *mf.getTrack (1)) if (m->message.isNoteOn()) { ++ons; if (m->message.getNoteNumber() == 36) ++kicks; }
        CHECK (ons >= 10 && kicks >= 2);
        CHECK (msg.contains ("notes"));
        juce::String m2;
        CHECK (! q.exportMidi (true, m2).existsAsFile());       // no song yet
        ps::Song sg; sg.on = true; sg.count = 2; sg.entries[0] = { 0, 2 }; sg.entries[1] = { 1, 1 };
        q.setSong (sg);
        const auto fs = q.exportMidi (true, m2);
        CHECK (fs.existsAsFile() && m2.contains ("bars"));
        // Layers from files, saved with the project
        const auto tmp = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("ps_layer.wav");
        {
            juce::AudioBuffer<float> tone (1, 9600);
            for (int s2 = 0; s2 < 9600; ++s2) tone.setSample (0, s2, 0.3f * std::sin (s2 * 0.03f));
            tmp.deleteFile();
            juce::WavAudioFormat wav;
            std::unique_ptr<juce::OutputStream> os (tmp.createOutputStream());
            auto w = wav.createWriterFor (os, juce::AudioFormatWriterOptions().withSampleRate (48000).withNumChannels (1).withBitsPerSample (16));
            w->writeFromAudioSampleBuffer (tone, 0, 9600);
        }
        CHECK (q.addLayerFiles (2, { tmp, tmp }).contains ("2 layer"));
        CHECK (q.layerCount (2) == 2 && q.sampler.params[2].variation == 1);
        juce::MemoryBlock st; q.getStateInformation (st);
        PullupSelectaProcessor r; r.setStateInformation (st.getData(), (int) st.getSize());
        CHECK (r.layerCount (2) == 2 && r.sampler.params[2].variation == 1);
        CHECK (r.song.on && r.song.count == 2 && r.song.entries[1].slot == 1 && r.sequencer.getSong().count == 2);
        r.clearLayers (2);
        CHECK (r.layerCount (2) == 0 && r.sampler.params[2].variation == 0);
        tmp.deleteFile();
    }
    // 1.17: a missed pattern lock never re-sends the previous block's MIDI notes
    {
        PullupSelectaProcessor q;
        q.prepareToPlay (48000, 512);
        q.internalPlaying = true;
        juce::AudioBuffer<float> b (2, 512);
        int onsFirst = 0;
        for (int blk = 0; blk < 40 && onsFirst == 0; ++blk)
        {
            juce::MidiBuffer m; q.processBlock (b, m);
            for (const auto meta : m) if (meta.getMessage().isNoteOn()) ++onsFirst;
        }
        CHECK (onsFirst > 0);
        std::atomic<bool> held { false }, release { false };
        std::thread holder ([&] { const juce::ScopedLock sl (q.modelLock); held = true; while (! release) std::this_thread::yield(); });
        while (! held) std::this_thread::yield();
        juce::MidiBuffer m2; q.processBlock (b, m2);
        int onsLocked = 0;
        for (const auto meta : m2) if (meta.getMessage().isNoteOn()) ++onsLocked;
        release = true; holder.join();
        CHECK (onsLocked == 0);
    }
    // 1.17: a project saved by 1.14 (format 2, none of the new fields) opens with the new settings at their defaults
    {
        PullupSelectaProcessor q;
        juce::MemoryBlock st; q.getStateInformation (st);
        auto root = juce::ValueTree::readFromData (st.getData(), st.getSize());
        root.setProperty ("version", 2, nullptr);
        for (auto prop : { "corePunch", "coreSub", "coreKey", "coreLayers" }) root.removeProperty (prop, nullptr);
        root.removeChild (root.getChildWithName ("Song"), nullptr);
        auto pads = root.getChildWithName ("Pads");
        for (auto pad : pads)
        {
            for (auto prop : { "out", "var", "cvars" }) pad.removeProperty (prop, nullptr);
            for (int c = pad.getNumChildren() - 1; c >= 0; --c) if (pad.getChild (c).hasType ("Layer")) pad.removeChild (c, nullptr);
        }
        juce::MemoryOutputStream mo; root.writeToStream (mo);
        PullupSelectaProcessor r;
        r.edit ([&] { r.sampler.params[0].out = 5; r.sampler.params[0].variation = 2; });
        r.setStateInformation (mo.getData(), (int) mo.getDataSize());
        CHECK (r.sampler.params[0].out == 0 && r.sampler.params[0].variation == 0);
        CHECK (r.song.count == 0 && ! r.song.on);
        CHECK (std::abs (r.corePunch - 0.5f) < 1e-6f && std::abs (r.coreSub - 0.4f) < 1e-6f && r.coreKey == -1);
        CHECK (r.layerCount (0) == 0);
        juce::MemoryBlock st3; r.getStateInformation (st3);
        CHECK ((int) juce::ValueTree::readFromData (st3.getData(), st3.getSize()).getProperty ("version") == 3);
    }
    // 1.17: replaced samples are freed on the message thread, never by the audio thread
    {
        PullupSelectaProcessor q;
        q.prepareToPlay (48000, 512);
        std::weak_ptr<const ps::SampleSet> old;
        q.edit ([&] { old = q.sampler.samples[0]; });
        juce::AudioBuffer<float> b (2, 512);
        { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 36, (juce::uint8) 100), 0); q.processBlock (b, m); } // a voice holds it
        q.restorePlaceholder (0);                // swap a new kick in
        q.edit ([&] { q.sampler.samples[0] = ps::makeSampleSet (ps::synthesizePlaceholder ("kick"), ps::Vintage::Off, "kick"); });
        CHECK (! old.expired());                 // kept alive off the audio thread
        for (int blk = 0; blk < 400; ++blk) { juce::MidiBuffer m; q.processBlock (b, m); } // the voice finishes
        CHECK (! old.expired());                 // still not freed by the audio thread
        q.retireReplaced(); q.collectRetired();  // the message thread frees it
        CHECK (old.expired());
    }
    // 1.17: CC 123 (all notes off) fades the kit out
    {
        PullupSelectaProcessor q;
        q.prepareToPlay (48000, 512);
        juce::AudioBuffer<float> b (2, 512);
        { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::noteOn (1, 43, (juce::uint8) 120), 0); q.processBlock (b, m); }
        { juce::MidiBuffer m; m.addEvent (juce::MidiMessage::allNotesOff (1), 0); q.processBlock (b, m); }
        juce::MidiBuffer m; q.processBlock (b, m);
        CHECK (b.getMagnitude (0, 0, 512) < 1e-6f);
    }
    // 1.17: undo and redo
    {
        PullupSelectaProcessor q;
        const int slot = q.sequencer.currentSlot();
        const auto before = q.patterns[(size_t) slot].rows[0].steps.size();
        q.edit ([&] { q.patterns[(size_t) slot].rows[0].steps[3] = ps::Step {}; q.patterns[(size_t) slot].rows[0].steps[5] = ps::Step {}; });
        q.captureUndo();
        q.edit ([&] { q.sampler.params[1].tune = 5.f; q.sampler.params[1].name = "My snare"; });
        q.captureUndo();
        CHECK (q.canUndo());
        q.undo();                                                    // the tune change goes
        CHECK (std::abs (q.sampler.params[1].tune) < 1e-6f && q.sampler.params[1].name == "My snare"); // the name stays with the sound
        CHECK (q.patterns[(size_t) slot].rows[0].steps.count (3) == 1);
        q.undo();                                                    // the steps go
        CHECK (q.patterns[(size_t) slot].rows[0].steps.size() == before && q.patterns[(size_t) slot].rows[0].steps.count (5) == 0);
        CHECK (q.canRedo());
        q.redo();
        CHECK (q.patterns[(size_t) slot].rows[0].steps.count (5) == 1);
        q.redo();
        CHECK (std::abs (q.sampler.params[1].tune - 5.f) < 1e-6f);
        CHECK (! q.canRedo());
        q.edit ([&] { q.sampler.params[2].pan = 0.3f; });
        q.captureUndo();
        q.undo();
        q.edit ([&] { q.sampler.params[3].pan = 0.4f; });            // a new change clears the redo list
        q.captureUndo();
        CHECK (! q.canRedo());
        CHECK (q.redo().contains ("Nothing"));
    }
    // 1.17: the window scales the view and never grows past the screen
    {
        PullupSelectaProcessor q;
        std::unique_ptr<juce::AudioProcessorEditor> ed (q.createEditor());
        auto* w = dynamic_cast<PullupSelectaWindow*> (ed.get());
        CHECK (w != nullptr);
        if (w != nullptr)
        {
            w->setUiScale (1.0f);
            CHECK (w->getWidth() == 1240);
            w->main().showKit();                                       // the tallest view
            CHECK (w->getHeight() <= 1400);
            w->setUiScale (0.75f);
            CHECK (std::abs (w->getWidth() - 930) <= 2);
            CHECK (w->getHeight() <= juce::roundToInt (w->main().getHeight() * 0.75f) + 1);
            for (float z : { 1.25f, 0.75f, 1.5f, 1.0f }) w->setUiScale (z); // ends at 100%, which leaves the saved size as it was
            CHECK (std::abs (w->getWidth() - 1240) <= 2);              // changing size never narrows the window, even when the view scrolls
        }
    }
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
