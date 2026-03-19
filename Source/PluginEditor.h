/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
/**
*/
class UnrealAutotuneAudioProcessorEditor  : public juce::AudioProcessorEditor
{
public:
    UnrealAutotuneAudioProcessorEditor (UnrealAutotuneAudioProcessor&);
    ~UnrealAutotuneAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    UnrealAutotuneAudioProcessor& audioProcessor;
    juce::Label amountLabel;
    juce::Slider amountSlider;
    juce::ToggleButton bypassButton;

    juce::AudioProcessorValueTreeState::SliderAttachment amountAttachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnrealAutotuneAudioProcessorEditor)
};
