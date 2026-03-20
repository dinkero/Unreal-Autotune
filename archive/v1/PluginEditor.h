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
    
    // Labels
    juce::Label titleLabel;
    juce::Label correctionLabel;
    juce::Label speedLabel;
    juce::Label keyLabel;
    juce::Label scaleLabel;
    
    // Controls
    juce::Slider correctionSlider;
    juce::Slider speedSlider;
    juce::ComboBox keyComboBox;
    juce::ComboBox scaleComboBox;
    juce::ToggleButton bypassButton;
    
    // Attachments
    juce::AudioProcessorValueTreeState::SliderAttachment correctionAttachment;
    juce::AudioProcessorValueTreeState::SliderAttachment speedAttachment;
    juce::AudioProcessorValueTreeState::ComboBoxAttachment keyAttachment;
    juce::AudioProcessorValueTreeState::ComboBoxAttachment scaleAttachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnrealAutotuneAudioProcessorEditor)
};
