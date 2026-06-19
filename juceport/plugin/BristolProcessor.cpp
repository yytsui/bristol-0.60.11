#include "BristolProcessor.h"
#include "BristolEditor.h"
extern "C" {
#include "bristol_glue.h"
}

BristolProcessor::BristolProcessor()
    : juce::AudioProcessor (BusesProperties()
        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
}

BristolProcessor::~BristolProcessor()
{
    if (engineReady)
        bristol_shutdown();
}

void BristolProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    // Bristol's init builds fixed-size scratch buffers, so (re)init on rate/size.
    currentRate = sampleRate;
    if (bristol_init ((int) sampleRate, samplesPerBlock, 16) == 0)
    {
        sid = bristol_load_synth (synthType, 0);
        applyMiniDemoPatch();
        engineReady = true;
    }
}

void BristolProcessor::applyMiniDemoPatch()
{
    if (synthType != 0 /* BG_MINI */) return;
    // Minimal audible Mini patch (see bristol-inprocess-recipe): amp env, filter,
    // master on + osc mix + gains. Replaced by real patch loading / GUI later.
    bristol_set_param (sid, 5, 0, 0.04f);  // amp attack
    bristol_set_param (sid, 5, 2, 0.90f);  // amp sustain
    bristol_set_param (sid, 5, 4, 0.90f);  // amp gain
    bristol_set_param (sid, 3, 0, 0.04f);  // filter env attack
    bristol_set_param (sid, 3, 2, 0.80f);  // filter env sustain
    bristol_set_param (sid, 4, 0, 0.85f);  // filter cutoff
    bristol_set_param (sid, 6, 0, 1.00f);  // dca gain
    bristol_set_param (sid, 12, 7, 1.0f);  // MASTER_ONOFF
    bristol_set_param (sid, 12, 10, 1.0f); // MIX_OSC1
    bristol_set_param (sid, 12, 11, 1.0f); // MIX_OSC2
    bristol_set_param (sid, 8, 0, 0.8f);   // extgain
}

void BristolProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                     juce::MidiBuffer& midi)
{
    buffer.clear();
    if (! engineReady) return;

    for (const auto meta : midi)
    {
        const auto m = meta.getMessage();
        if (m.isNoteOn())
            bristol_note_on (m.getChannel() - 1, m.getNoteNumber(), m.getVelocity());
        else if (m.isNoteOff())
            bristol_note_off (m.getChannel() - 1, m.getNoteNumber());
    }

    auto* L = buffer.getWritePointer (0);
    auto* R = buffer.getNumChannels() > 1 ? buffer.getWritePointer (1) : L;
    bristol_render (L, R, buffer.getNumSamples());
}

juce::AudioProcessorEditor* BristolProcessor::createEditor()
{
    return new BristolEditor (*this);
}

// Plugin entry point
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new BristolProcessor();
}
