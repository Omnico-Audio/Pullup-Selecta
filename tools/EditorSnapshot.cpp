#include "../Source/engine/PatternTools.h"
// Renders the editor to a PNG without opening a window:
//   EditorSnapshot out.png            default view
//   EditorSnapshot out.png step       a step selected (Step tab)
//   EditorSnapshot out.png core       a synthetic 3-minute core recording analysed, pads filled, Core tab open
#include "../Source/plugin/PluginEditor.h"
#include "../tests/chopper/SyntheticScene.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    const juce::String mode0 = argc > 2 ? argv[2] : "";
    if (mode0 == "vst" || mode0 == "core" || mode0 == "kit" || mode0 == "song" || mode0 == "mix")
        juce::AudioProcessor::setTypeOfNextNewPlugin (juce::AudioProcessor::wrapperType_VST3); // the plugin's layout (no Play or BPM)
    PullupSelectaProcessor p;
    p.prepareToPlay (48000, 512);
    const juce::String mode = argc > 2 ? argv[2] : "";
    if (mode == "core")
    {
        test::SceneBuilder sb (48000.0, 180.0, 5);
        sb.addAmbience (-52.f);
        sb.scatterEvents (0.15, 1.2);
        auto wav = juce::File::getSpecialLocation (juce::File::tempDirectory).getChildFile ("Kitchen walk.wav");
        wav.deleteFile();
        {
            juce::WavAudioFormat fmt;
            std::unique_ptr<juce::AudioFormatWriter> w (fmt.createWriterFor (wav.createOutputStream().release(), 48000, 1, 24, {}, 0));
            juce::AudioBuffer<float> b (1, (int) sb.src.data.size());
            b.copyFrom (0, 0, sb.src.data.data(), b.getNumSamples());
            w->writeFromAudioSampleBuffer (b, 0, b.getNumSamples());
        }
        bool done = false;
        p.analyseCore (wav, [&] (juce::String) { done = true; });
        for (int i = 0; i < 1200 && ! done; ++i) juce::MessageManager::getInstance()->runDispatchLoopUntil (50);
        p.buildKitFromCore (0);
    }
    if (mode == "song")
    {
        ps::Song sg; sg.on = true; sg.count = 5;
        sg.entries[0] = { 0, 4 }; sg.entries[1] = { 1, 2 }; sg.entries[2] = { 0, 4 }; sg.entries[3] = { 2, 1 }; sg.entries[4] = { 3, 8 };
        p.setSong (sg);
        p.edit ([&] { ps::extendPattern (p.patterns[0], 128); });
    }
    p.internalPlaying = true;
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    for (int i = 0; i < 150; ++i) p.processBlock (buf, midi); // ~1.6 s in, playhead mid-bar
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* w = dynamic_cast<PullupSelectaWindow*> (ed.get());
    auto* e = &w->main();
    if (mode == "step") e->selectStep (4, 6);
    if (mode == "core") { e->selectPad (2, false); e->showKit(); }
    if (mode == "kit") e->showKit();
    if (mode == "song") e->showSong();
    if (mode == "mix") { e->selectPad (4, false); e->setSoundOpenForTools(); e->showTab (2); }
    if (mode == "keys")
    {
        // Prints the preset name after each arrow press, and after the on-screen buttons.
        auto show = [&] (const char* what) { std::printf ("%-6s %s | preset %d\n", what, e->currentPresetName().toRawUTF8(), p.patterns[(size_t) p.sequencer.currentSlot()].preset); };
        show ("start");
        e->keyPressed (juce::KeyPress (juce::KeyPress::downKey)); show ("down");
        e->keyPressed (juce::KeyPress (juce::KeyPress::downKey)); show ("down");
        e->keyPressed (juce::KeyPress (juce::KeyPress::upKey)); show ("up");
        return 0;
    }
    for (int i = 0; i < 3; ++i) e->tick(); // let the timer set slot states
    // The whole view, even the part a small screen would scroll to
    auto img = e->createComponentSnapshot (e->getLocalBounds(), true, 1.0f);
    juce::File out (argv[1]); out.deleteFile();
    juce::FileOutputStream os (out); juce::PNGImageFormat png; png.writeImageToStream (img, os);
    return 0;
}
