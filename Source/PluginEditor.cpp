/*
  ==============================================================================

    PluginEditor.cpp
    Unreal Autotune — v2 Editor

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
UnrealAutotuneAudioProcessorEditor::UnrealAutotuneAudioProcessorEditor (
    UnrealAutotuneAudioProcessor& p)
    : AudioProcessorEditor (&p),
      audioProcessor (p),
      retuneSpeedSlider (p.getStateManager()),
      mixSlider (p.getStateManager()),
      retuneSpeedAttachment (p.getAPVTS(), UnrealAutotuneAudioProcessor::PARAM_RETUNE_SPEED, retuneSpeedSlider),
      mixAttachment         (p.getAPVTS(), UnrealAutotuneAudioProcessor::PARAM_MIX,          mixSlider),
      keyAttachment         (p.getAPVTS(), UnrealAutotuneAudioProcessor::PARAM_KEY,          keyComboBox),
      scaleAttachment       (p.getAPVTS(), UnrealAutotuneAudioProcessor::PARAM_SCALE,        scaleComboBox),
      bypassAttachment      (p.getAPVTS(), UnrealAutotuneAudioProcessor::PARAM_BYPASS,       bypassButton)
{
    // Title
    titleLabel.setText ("UNREAL AUTOTUNE", juce::dontSendNotification);
    titleLabel.setJustificationType (juce::Justification::centred);
    titleLabel.setFont (juce::FontOptions (24.0f));
    titleLabel.setColour (juce::Label::textColourId, juce::Colours::white);
    addAndMakeVisible (titleLabel);

    // Retune Speed
    retuneSpeedLabel.setText ("Retune Speed", juce::dontSendNotification);
    retuneSpeedLabel.setJustificationType (juce::Justification::centred);
    retuneSpeedLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (retuneSpeedLabel);

    retuneSpeedSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    retuneSpeedSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
    retuneSpeedSlider.setRange (0.0, 1.0, 0.01);
    addAndMakeVisible (retuneSpeedSlider);

    // Mix
    mixLabel.setText ("Mix", juce::dontSendNotification);
    mixLabel.setJustificationType (juce::Justification::centred);
    mixLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (mixLabel);

    mixSlider.setSliderStyle (juce::Slider::RotaryHorizontalVerticalDrag);
    mixSlider.setTextBoxStyle (juce::Slider::TextBoxBelow, false, 60, 20);
    mixSlider.setRange (0.0, 1.0, 0.01);
    addAndMakeVisible (mixSlider);

    // Key
    keyLabel.setText ("Key", juce::dontSendNotification);
    keyLabel.setJustificationType (juce::Justification::centred);
    keyLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (keyLabel);

    const auto& keyNames = UnrealAutotuneAudioProcessor::getKeyNames();
    for (int i = 0; i < keyNames.size(); ++i)
        keyComboBox.addItem (keyNames[i], i + 1);
    addAndMakeVisible (keyComboBox);

    // Scale
    scaleLabel.setText ("Scale", juce::dontSendNotification);
    scaleLabel.setJustificationType (juce::Justification::centred);
    scaleLabel.setColour (juce::Label::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (scaleLabel);

    const auto& scaleNames = UnrealAutotuneAudioProcessor::getScaleNames();
    for (int i = 0; i < scaleNames.size(); ++i)
        scaleComboBox.addItem (scaleNames[i], i + 1);
    addAndMakeVisible (scaleComboBox);

    // Bypass
    bypassButton.setButtonText ("Bypass");
    bypassButton.setColour (juce::ToggleButton::textColourId, juce::Colours::lightgrey);
    addAndMakeVisible (bypassButton);

    setSize (440, 380);
}

UnrealAutotuneAudioProcessorEditor::~UnrealAutotuneAudioProcessorEditor() {}

//==============================================================================
void UnrealAutotuneAudioProcessorEditor::paint (juce::Graphics& g)
{
    // Dark gradient background
    juce::ColourGradient gradient (juce::Colour (0xff0d1117), 0.0f, 0.0f,
                                   juce::Colour (0xff161b22), 0.0f, (float)getHeight(), false);
    g.setGradientFill (gradient);
    g.fillAll();

    // Subtle border
    g.setColour (juce::Colour (0xff30363d));
    g.drawRect (getLocalBounds(), 1);

    // Version tag
    g.setColour (juce::Colour (0xff484f58));
    g.setFont (juce::FontOptions (10.0f));
    g.drawText ("v2.0 — Architecture Clean Slate", getLocalBounds().removeFromBottom (16),
                juce::Justification::centredRight, false);
}

void UnrealAutotuneAudioProcessorEditor::resized()
{
    auto bounds = getLocalBounds().reduced (20);

    // Title
    titleLabel.setBounds (bounds.removeFromTop (40));
    bounds.removeFromTop (8);

    // Bypass
    auto bypassArea = bounds.removeFromTop (28);
    bypassButton.setBounds (bypassArea.withSizeKeepingCentre (120, 24));
    bounds.removeFromTop (16);

    // Knobs row
    auto knobsArea = bounds.removeFromTop (130);
    int knobWidth = knobsArea.getWidth() / 2;

    auto retuneArea = knobsArea.removeFromLeft (knobWidth);
    retuneSpeedLabel.setBounds (retuneArea.removeFromTop (20));
    retuneSpeedSlider.setBounds (retuneArea);

    auto mixArea = knobsArea;
    mixLabel.setBounds (mixArea.removeFromTop (20));
    mixSlider.setBounds (mixArea);

    bounds.removeFromTop (20);

    // Dropdowns row
    auto dropdowns = bounds.removeFromTop (60);
    int ddWidth = dropdowns.getWidth() / 2 - 10;

    auto keyArea = dropdowns.removeFromLeft (ddWidth);
    keyLabel.setBounds (keyArea.removeFromTop (20));
    keyComboBox.setBounds (keyArea.removeFromTop (30).reduced (10, 0));

    dropdowns.removeFromLeft (20);

    auto scaleArea = dropdowns;
    scaleLabel.setBounds (scaleArea.removeFromTop (20));
    scaleComboBox.setBounds (scaleArea.removeFromTop (30).reduced (10, 0));
}
