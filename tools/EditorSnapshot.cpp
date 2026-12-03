// Renders the editor to a PNG without opening a window: EditorSnapshot out.png [select-step]
#include "../Source/plugin/PluginEditor.h"
int main (int argc, char** argv)
{
    juce::ScopedJuceInitialiser_GUI init;
    PullupSelectaProcessor p;
    p.prepareToPlay (48000, 512);
    p.internalPlaying = true;
    juce::AudioBuffer<float> buf (2, 512); juce::MidiBuffer midi;
    for (int i = 0; i < 150; ++i) p.processBlock (buf, midi); // ~1.6 s in, playhead mid-bar
    std::unique_ptr<juce::AudioProcessorEditor> ed (p.createEditor());
    auto* e = dynamic_cast<PullupSelectaEditor*> (ed.get());
    if (argc > 2) e->selectStep (4, 6);
    e->setSize (1240, 860);
    auto img = ed->createComponentSnapshot (ed->getLocalBounds(), true, 1.0f);
    juce::File out (argv[1]); out.deleteFile();
    juce::FileOutputStream os (out); juce::PNGImageFormat png; png.writeImageToStream (img, os);
    return 0;
}
