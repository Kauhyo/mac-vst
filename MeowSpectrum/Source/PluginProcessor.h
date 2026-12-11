/*
  ==============================================================================

    PluginProcessor.h  —  MEOW SPECTRUM (Analyseur FFT temps réel)

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <atomic>

//==============================================================================
class MeowSpectrumAudioProcessor  : public juce::AudioProcessor
{
public:
    MeowSpectrumAudioProcessor();
    ~MeowSpectrumAudioProcessor() override;

    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    const juce::String getName() const override;
    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    int   pullSamples (float* destLeft, float* destRight, int maxSamples) noexcept;
    float consumePeakLevel (int channel) noexcept;
    double getCurrentSampleRate() const noexcept { return currentSampleRate.load(); }

private:
    static constexpr int fifoCapacity = 16384;
    juce::AbstractFifo fifo { fifoCapacity };
    std::array<float, fifoCapacity> fifoLeft  {};
    std::array<float, fifoCapacity> fifoRight {};

    std::atomic<double> currentSampleRate { 44100.0 };
    std::atomic<float>  peakLevels[2];

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (MeowSpectrumAudioProcessor)
};
