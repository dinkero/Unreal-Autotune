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
class UnrealAutotuneAudioProcessorEditor  : public juce::AudioProcessorEditor,
                                            public juce::Slider::Listener
{
public:
    UnrealAutotuneAudioProcessorEditor (UnrealAutotuneAudioProcessor&);
    ~UnrealAutotuneAudioProcessorEditor() override;

    //==============================================================================
    void paint (juce::Graphics&) override;
    void resized() override;

private:
    void sliderValueChanged (juce::Slider* slider) override;

    UnrealAutotuneAudioProcessor& audioProcessor;
    juce::Label amountLabel;
    juce::Slider amountSlider;
    juce::ToggleButton bypassButton;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnrealAutotuneAudioProcessorEditor)
};
