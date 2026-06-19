#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

// Placeholder editor for the first LV2/Standalone build. The faithful per-synth
// panels (Mini / Prophet / Juno) replace this in the GUI phase.
class BristolEditor : public juce::AudioProcessorEditor
{
public:
    explicit BristolEditor (juce::AudioProcessor& p)
        : juce::AudioProcessorEditor (p)
    {
        setSize (480, 200);
    }

    void paint (juce::Graphics& g) override
    {
        g.fillAll (juce::Colour (0xff202428));
        g.setColour (juce::Colours::orange);
        g.setFont (juce::Font (juce::FontOptions (22.0f)));
        g.drawText ("Bristol — Minimoog (engine in-process)",
                    getLocalBounds().reduced (12), juce::Justification::centredTop);
        g.setColour (juce::Colours::lightgrey);
        g.setFont (juce::Font (juce::FontOptions (14.0f)));
        g.drawText ("Send MIDI notes to play. Full panel coming next.",
                    getLocalBounds(), juce::Justification::centred);
    }

    void resized() override {}
};
