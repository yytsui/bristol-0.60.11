/*
 * BristolProcessor — a juce::AudioProcessor that hosts the Bristol synth engine
 * in-process via bristol_glue. One shared core for desktop (LV2/VST3/Standalone)
 * and Android. The synth algorithm is selectable (Mini / Prophet / Juno).
 */
#pragma once
#include <juce_audio_processors/juce_audio_processors.h>

class BristolProcessor : public juce::AudioProcessor
{
public:
    BristolProcessor();
    ~BristolProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override {}
    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override { return true; }

    const juce::String getName() const override { return "Bristol"; }
    bool acceptsMidi()  const override { return true; }
    bool producesMidi() const override { return false; }
    bool isMidiEffect() const override { return false; }
    double getTailLengthSeconds() const override { return 0.0; }

    int getNumPrograms() override { return 1; }
    int getCurrentProgram() override { return 0; }
    void setCurrentProgram (int) override {}
    const juce::String getProgramName (int) override { return {}; }
    void changeProgramName (int, const juce::String&) override {}

    void getStateInformation (juce::MemoryBlock&) override {}
    void setStateInformation (const void*, int) override {}

    // Which synth to instantiate (BG_MINI / BG_PROPHET / BG_JUNO).
    void setSynthType (int t) { synthType = t; }

private:
    int  synthType = 0;          // BG_MINI
    int  sid = -1;
    bool engineReady = false;
    double currentRate = 0.0;

    void applyMiniDemoPatch();   // minimal audible patch until full GUI/patch load

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (BristolProcessor)
};
