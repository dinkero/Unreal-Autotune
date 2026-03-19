/*
  ==============================================================================

    Unreal Autotune - Real-time pitch correction plugin

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <array>
#include <vector>

//==============================================================================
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
    juce::AudioProcessorValueTreeState& getAPVTS() { return apvts; }
    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Scale patterns
    static constexpr int MAJOR_SCALE[] = { 0, 2, 4, 5, 7, 9, 11 };
    static constexpr int MINOR_SCALE[] = { 0, 2, 3, 5, 7, 8, 10 };

    static const juce::StringArray& getKeyNames();
    static const juce::StringArray& getScaleNames();

private:
    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;
    double currentSampleRate = 44100.0;

    // --- Pitch detection (YIN) ---
    static constexpr int YIN_SIZE = 2048;
    std::vector<float> yinDiffBuf;        // pre-allocated: size YIN_SIZE/2
    std::vector<float> yinInputRing;      // circular input buffer
    std::vector<float> yinWorkBuf;        // contiguous copy for detection
    int yinWritePos = 0;
    int yinHopCounter = 0;                // run detection every N samples
    float detectedPitch = 0.0f;           // last stable pitch (Hz)

    float runYIN (const float* data, int n);

    // --- Pitch shifting (dual-grain overlap-add) ---
    static constexpr int GRAIN_BUF_SIZE = 16384;
    std::vector<float> grainBuffer;       // per-channel circular input
    int grainWritePos = 0;
    float grainReadPhase = 0.0f;          // fractional read position
    float smoothedRatio = 1.0f;

    // --- Scale helpers ---
    bool isNoteInScale (int midiNote, int key, int scaleType);
    int nearestScaleNote (int midiNote, int key, int scaleType);
    float targetFreqForScale (float freq, int key, int scaleType);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnrealAutotuneAudioProcessor)
};
