/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
UnrealAutotuneAudioProcessorEditor::UnrealAutotuneAudioProcessorEditor (UnrealAutotuneAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      correctionAttachment (p.getAPVTS(), "correction", correctionSlider),
      speedAttachment (p.getAPVTS(), "speed", speedSlider),
      keyAttachment (p.getAPVTS(), "key", keyComboBox),
      scaleAttachment (p.getAPVTS(), "scale", scaleComboBox),
      bypassAttachment (p.getAPVTS(), "bypass", bypassButton)
{
    // Title
    titleLabel.setText ("UNREAL AUTOTUNE", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (juce::FontOptions (24.0f));
    addAndMakeVisible (titleLabel);
    
    // Correction slider
    correctionLabel.setText ("Correction", juce::dontSendNotification);
    correctionLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (correctionLabel);
    
    correctionSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    correctionSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
    correctionSlider.setRange (0.0, 1.0, 0.01);
    addAndMakeVisible (correctionSlider);
    
    // Speed slider
    speedLabel.setText ("Speed", juce::dontSendNotification);
    speedLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (speedLabel);
    
    speedSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    speedSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
    speedSlider.setRange (0.0, 1.0, 0.01);
    addAndMakeVisible (speedSlider);
    
    // Key combo box
    keyLabel.setText ("Key", juce::dontSendNotification);
    keyLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (keyLabel);
    
    const auto& keyNames = UnrealAutotuneAudioProcessor::getKeyNames();
    for (int i = 0; i < keyNames.size(); ++i)
        keyComboBox.addItem (keyNames[i], i + 1);
    keyComboBox.setSelectedId (1, juce::dontSendNotification);
    addAndMakeVisible (keyComboBox);
    
    // Scale combo box
    scaleLabel.setText ("Scale", juce::dontSendNotification);
    scaleLabel.setJustificationType (juce::Justification::centred);
    addAndMakeVisible (scaleLabel);
    
    const auto& scaleNames = UnrealAutotuneAudioProcessor::getScaleNames();
    for (int i = 0; i < scaleNames.size(); ++i)
        scaleComboBox.addItem (scaleNames[i], i + 1);
    scaleComboBox.setSelectedId (1, juce::dontSendNotification);
    addAndMakeVisible (scaleComboBox);
    
    // Bypass button
    bypassButton.setButtonText ("Bypass");
    addAndMakeVisible (bypassButton);

    setSize (400, 350);
}

UnrealAutotuneAudioProcessorEditor::~UnrealAutotuneAudioProcessorEditor()
{
}

//==============================================================================
void UnrealAutotuneAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Background gradient
    juce::ColourGradient gradient (juce::Colour (0xff1a1a2e), 0.0f, 0.0f,
                                   juce::Colour (0xff16213e), 0.0f, (float) getHeight(), false);
    g.setGradientFill (gradient);
    g.fillAll();
    
    // Border
    g.setColour (juce::Colour (0xff0f3460));
    g.drawRect (getLocalBounds(), 2);
}

void UnrealAutotuneAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced (20);
    
    // Title at top
    titleLabel.setBounds (bounds.removeFromTop (40));
    bounds.removeFromTop (10);
    
    // Bypass button
    auto bypassArea = bounds.removeFromTop (30);
    bypassButton.setBounds (bypassArea.withSizeKeepingCentre (100, 25));
    bounds.removeFromTop (15);
    
    // Sliders row
    auto slidersArea = bounds.removeFromTop (120);
    int sliderWidth = slidersArea.getWidth() / 2;
    
    auto correctionArea = slidersArea.removeFromLeft (sliderWidth);
    correctionLabel.setBounds (correctionArea.removeFromTop (20));
    correctionSlider.setBounds (correctionArea);
    
    auto speedArea = slidersArea;
    speedLabel.setBounds (speedArea.removeFromTop (20));
    speedSlider.setBounds (speedArea);
    
    bounds.removeFromTop (20);
    
    // Key and Scale dropdowns
    auto dropdownsArea = bounds.removeFromTop (60);
    int dropdownWidth = dropdownsArea.getWidth() / 2 - 10;
    
    auto keyArea = dropdownsArea.removeFromLeft (dropdownWidth);
    keyLabel.setBounds (keyArea.removeFromTop (20));
    keyComboBox.setBounds (keyArea.removeFromTop (30).reduced (10, 0));
    
    dropdownsArea.removeFromLeft (20);
    
    auto scaleArea = dropdownsArea;
    scaleLabel.setBounds (scaleArea.removeFromTop (20));
    scaleComboBox.setBounds (scaleArea.removeFromTop (30).reduced (10, 0));
}
