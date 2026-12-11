/*
  ==============================================================================

    PluginProcessor.cpp  —  MEOW SPECTRUM (Passage audio transparent + FIFO + pics)

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

namespace
{
    void updateAtomicPeak (std::atomic<float>& target, float newPeak) noexcept
    {
        float current = target.load (std::memory_order_relaxed);
        while (newPeak > current && ! target.compare_exchange_weak (current, newPeak, std::memory_order_relaxed)) {}
    }
}

MeowSpectrumAudioProcessor::MeowSpectrumAudioProcessor()
    : AudioProcessor (BusesProperties()
                        .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                        .withOutput ("Output", juce::AudioChannelSet::stereo(), true))
{
    peakLevels[0].store (0.0f);
    peakLevels[1].store (0.0f);
}

MeowSpectrumAudioProcessor::~MeowSpectrumAudioProcessor() {}

const juce::String MeowSpectrumAudioProcessor::getName() const { return JucePlugin_Name; }
bool MeowSpectrumAudioProcessor::acceptsMidi() const  { return false; }
bool MeowSpectrumAudioProcessor::producesMidi() const { return false; }
bool MeowSpectrumAudioProcessor::isMidiEffect() const { return false; }
double MeowSpectrumAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int MeowSpectrumAudioProcessor::getNumPrograms() { return 1; }
int MeowSpectrumAudioProcessor::getCurrentProgram() { return 0; }
void MeowSpectrumAudioProcessor::setCurrentProgram (int) {}
const juce::String MeowSpectrumAudioProcessor::getProgramName (int) { return {}; }
void MeowSpectrumAudioProcessor::changeProgramName (int, const juce::String&) {}

void MeowSpectrumAudioProcessor::prepareToPlay (double sampleRate, int)
{
    currentSampleRate.store (sampleRate);
    fifo.reset();
    fifoLeft.fill (0.0f);
    fifoRight.fill (0.0f);
    peakLevels[0].store (0.0f);
    peakLevels[1].store (0.0f);
}

void MeowSpectrumAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool MeowSpectrumAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
    return layouts.getMainOutputChannelSet() == layouts.getMainInputChannelSet();
}
#endif

void MeowSpectrumAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ignoreUnused (midiMessages);
    juce::ScopedNoDenormals noDenormals;

    const int numInputs  = getTotalNumInputChannels();
    const int numOutputs = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();

    for (int i = numInputs; i < numOutputs; ++i)
        buffer.clear (i, 0, numSamples);

    if (numInputs == 0 || numSamples == 0)
        return;

    const float* leftIn  = buffer.getReadPointer (0);
    const float* rightIn = (numInputs > 1) ? buffer.getReadPointer (1) : leftIn;

    updateAtomicPeak (peakLevels[0], buffer.getMagnitude (0, 0, numSamples));
    updateAtomicPeak (peakLevels[1], (numInputs > 1) ? buffer.getMagnitude (1, 0, numSamples) : buffer.getMagnitude (0, 0, numSamples));

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    const int toWrite = juce::jmin (numSamples, fifo.getFreeSpace());
    if (toWrite <= 0) return;

    fifo.prepareToWrite (toWrite, start1, size1, start2, size2);
    if (size1 > 0)
    {
        std::memcpy (fifoLeft.data()  + start1, leftIn,  (size_t) size1 * sizeof (float));
        std::memcpy (fifoRight.data() + start1, rightIn, (size_t) size1 * sizeof (float));
    }
    if (size2 > 0)
    {
        std::memcpy (fifoLeft.data()  + start2, leftIn  + size1, (size_t) size2 * sizeof (float));
        std::memcpy (fifoRight.data() + start2, rightIn + size1, (size_t) size2 * sizeof (float));
    }
    fifo.finishedWrite (size1 + size2);
}

int MeowSpectrumAudioProcessor::pullSamples (float* destLeft, float* destRight, int maxSamples) noexcept
{
    const int toRead = juce::jmin (fifo.getNumReady(), maxSamples);
    if (toRead <= 0) return 0;

    int start1 = 0, size1 = 0, start2 = 0, size2 = 0;
    fifo.prepareToRead (toRead, start1, size1, start2, size2);
    if (size1 > 0)
    {
        std::memcpy (destLeft,  fifoLeft.data()  + start1, (size_t) size1 * sizeof (float));
        std::memcpy (destRight, fifoRight.data() + start1, (size_t) size1 * sizeof (float));
    }
    if (size2 > 0)
    {
        std::memcpy (destLeft  + size1, fifoLeft.data()  + start2, (size_t) size2 * sizeof (float));
        std::memcpy (destRight + size1, fifoRight.data() + start2, (size_t) size2 * sizeof (float));
    }
    fifo.finishedRead (size1 + size2);
    return size1 + size2;
}

float MeowSpectrumAudioProcessor::consumePeakLevel (int channel) noexcept
{
    return peakLevels[juce::jlimit (0, 1, channel)].exchange (0.0f, std::memory_order_relaxed);
}

bool MeowSpectrumAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* MeowSpectrumAudioProcessor::createEditor() { return new MeowSpectrumAudioProcessorEditor (*this); }
void MeowSpectrumAudioProcessor::getStateInformation (juce::MemoryBlock&) {}
void MeowSpectrumAudioProcessor::setStateInformation (const void*, int) {}

juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new MeowSpectrumAudioProcessor();
}
