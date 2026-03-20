/*
  ==============================================================================

    PluginEditor.h
    Unreal Autotune — v2 Editor

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "PluginProcessor.h"

//==============================================================================
/**
    Custom slider that notifies PlaybackStateManager on gesture begin/end.
*/
class GestureAwareSlider : public juce::Slider
{
public:
    GestureAwareSlider (PlaybackStateManager& sm) : stateManager (sm) {}

    void startedDragging() override
    {
        stateManager.beginGesture();
        juce::Slider::startedDragging();
    }

    void stoppedDragging() override
    {
        stateManager.endGesture();
        juce::Slider::stoppedDragging();
    }

private:
    PlaybackStateManager& stateManager;
};

//==============================================================================
class UnrealAutotuneAudioProcessorEditor : public juce::AudioProcessorEditor
{
public:
    UnrealAutotuneAudioProcessorEditor (UnrealAutotuneAudioProcessor&);
    ~UnrealAutotuneAudioProcessorEditor() override;

    void paint (juce::Graphics&) override;
    void resized() override;

private:
    UnrealAutotuneAudioProcessor& audioProcessor;

    // Labels
    juce::Label titleLabel;
    juce::Label retuneSpeedLabel;
    juce::Label mixLabel;
    juce::Label keyLabel;
    juce::Label scaleLabel;

    // Gesture-aware controls (notify PlaybackStateManager)
    GestureAwareSlider retuneSpeedSlider;
    GestureAwareSlider mixSlider;
    juce::ComboBox keyComboBox;
    juce::ComboBox scaleComboBox;
    juce::ToggleButton bypassButton;

    // APVTS attachments
    juce::AudioProcessorValueTreeState::SliderAttachment   retuneSpeedAttachment;
    juce::AudioProcessorValueTreeState::SliderAttachment   mixAttachment;
    juce::AudioProcessorValueTreeState::ComboBoxAttachment keyAttachment;
    juce::AudioProcessorValueTreeState::ComboBoxAttachment scaleAttachment;
    juce::AudioProcessorValueTreeState::ButtonAttachment   bypassAttachment;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (UnrealAutotuneAudioProcessorEditor)
};
