/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <onnxruntime_cxx_api.h>

//==============================================================================
/**
*/
class UnrealAutotuneAudioProcessor  : public juce::AudioProcessor
{
public:
    //==============================================================================
    UnrealAutotuneAudioProcessor();
    ~UnrealAutotuneAudioProcessor() override;

    //==============================================================================
    void prepareToPlay (double sampleRate, int samplesPerBlock) override;
    void releaseResources() override;

   #ifndef JucePlugin_PreferredChannelConfigurations
    bool isBusesLayoutSupported (const BusesLayout& layouts) const override;
   #endif

    void processBlock (juce::AudioBuffer<float>&, juce::MidiBuffer&) override;

    //==============================================================================
    juce::AudioProcessorEditor* createEditor() override;
    bool hasEditor() const override;

    //==============================================================================
    const juce::String getName() const override;

    bool acceptsMidi() const override;
    bool producesMidi() const override;
    bool isMidiEffect() const override;
    double getTailLengthSeconds() const override;

    //==============================================================================
    int getNumPrograms() override;
    int getCurrentProgram() override;
    void setCurrentProgram (int index) override;
    const juce::String getProgramName (int index) override;
    void changeProgramName (int index, const juce::String& newName) override;

    //==============================================================================
    void getStateInformation (juce::MemoryBlock& destData) override;
    void setStateInformation (const void* data, int sizeInBytes) override;

    //==============================================================================
    juce::AudioParameterFloat* getAutotuneAmountParameter() const { return autotuneAmountParam; }
    juce::AudioParameterBool* getAutotuneBypassParameter() const { return autotuneBypassParam; }

private:
    //==============================================================================
    std::unique_ptr<Ort::Env> ortEnv;
    std::unique_ptr<Ort::Session> session;

    // Autotune parameters
    juce::AudioParameterFloat* autotuneAmountParam = nullptr;  // 0 = dry, 1 = full
    juce::AudioParameterBool* autotuneBypassParam = nullptr;

    // Pitch detection (autocorrelation)
    static constexpr int pitchDetectSize = 2048;
    juce::AudioBuffer<float> pitchDetectBuffer;
    int pitchDetectWriteIndex = 0;
    float detectedFreqHz = 0.0f;
    float smoothedRatio = 1.0f;

    // Pitch shifter (delay-line based)
    static constexpr int pitchShiftBufferSize = 8192;
    juce::AudioBuffer<float> pitchShiftBuffer;
    std::array<float, 2> pitchShiftWritePos{};
    std::array<float, 2> pitchShiftDelaySamples{};
    int pitchShiftWarmupSamples = 0;
    double currentSampleRate = 44100.0;

    float detectPitchHz (const float* samples, int numSamples);
    float frequencyToNearestNoteHz (float freqHz);
    float linearInterp (const float* buf, int size, float pos);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnrealAutotuneAudioProcessor)
};
