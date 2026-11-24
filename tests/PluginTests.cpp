// Processor-level tests: render audio, load a sample file, and round-trip the saved state.
#include "../Source/plugin/PluginProcessor.h"
#include <cstdio>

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
    p.prepareToPlay (48000, 512);
    bool finite = true;
    CHECK (renderSeconds (p, 0.5, finite) == 0.0); // stopped: silence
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

    tmp.deleteFile();
    std::printf ("%d checks, %d failures\n", checks, failures);
    return failures == 0 ? 0 : 1;
}
