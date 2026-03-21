/*
  ==============================================================================

    PluginProcessor.h
    Unreal Autotune — Main processor (v2, clean architecture)

    The processor is an "intelligent pipe": its processBlock routes audio
    through either the Ghost Render DSP (during knob tweaking) or the
    AudioCacheManager (during normal playback).

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PlaybackStateManager.h"
#include "AudioCacheManager.h"
#include "GhostRenderDSP.h"
#include "TimbreHarvester.h"
#include "IPCConnector.h"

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
    PlaybackStateManager& getStateManager() { return stateManager; }

    static juce::AudioProcessorValueTreeState::ParameterLayout createParameterLayout();

    // Parameter ID constants
    static constexpr const char* PARAM_RETUNE_SPEED  = "retuneSpeed";
    static constexpr const char* PARAM_KEY           = "key";
    static constexpr const char* PARAM_SCALE         = "scale";
    static constexpr const char* PARAM_MIX           = "mix";
    static constexpr const char* PARAM_BYPASS        = "bypass";

    static const juce::StringArray& getKeyNames();
    static const juce::StringArray& getScaleNames();

    /** Returns all parameter IDs that should trigger ghost-render mode. */
    static juce::StringArray getTweakableParamIDs();

private:
    //==============================================================================
    juce::AudioProcessorValueTreeState apvts;
    PlaybackStateManager stateManager;
    AudioCacheManager    cacheManager;
    GhostRenderDSP       ghostDSP;
    TimbreHarvester      timbreHarvester;
    IPCConnector         ipcConnector;

    double currentSampleRate = 44100.0;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnrealAutotuneAudioProcessor)
};
