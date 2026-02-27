/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin editor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

//==============================================================================
UnrealAutotuneAudioProcessorEditor::UnrealAutotuneAudioProcessorEditor (UnrealAutotuneAudioProcessor& p)
    : AudioProcessorEditor (&p), audioProcessor (p)
{
    amountLabel.setText ("Amount", juce::dontSendNotification);
    addAndMakeVisible (amountLabel);
    addAndMakeVisible (amountSlider);
    amountLabel.attachToComponent (&amountSlider, true);
    amountSlider.setRange (0.0, 1.0, 0.01);
    amountSlider.setValue (audioProcessor.getAutotuneAmountParameter()->get());
    amountSlider.setTextBoxStyle (juce::Slider::TextBoxRight, false, 60, 22);
    amountSlider.addListener (this);

    addAndMakeVisible (bypassButton);
    bypassButton.setButtonText ("Bypass");
    bypassButton.setToggleState (audioProcessor.getAutotuneBypassParameter()->get(), juce::dontSendNotification);
    bypassButton.onClick = [this]
    {
        auto* param = audioProcessor.getAutotuneBypassParameter();
        param->setValueNotifyingHost (bypassButton.getToggleState() ? 1.0f : 0.0f);
    };

    setSize (400, 300);
}

UnrealAutotuneAudioProcessorEditor::~UnrealAutotuneAudioProcessorEditor()
{
    amountSlider.removeListener (this);
}

void UnrealAutotuneAudioProcessorEditor::sliderValueChanged (juce::Slider* slider)
{
    if (slider == &amountSlider)
        audioProcessor.getAutotuneAmountParameter()->setValueNotifyingHost (
            static_cast<float> (amountSlider.getValue()));
}

//==============================================================================
void UnrealAutotuneAudioProcessorEditor::paint (juce::Graphics& g)
{
    g.fillAll (getLookAndFeel().findColour (juce::ResizableWindow::backgroundColourId));
    g.setColour (juce::Colours::white);
    g.setFont (juce::FontOptions (15.0f));
    g.drawFittedText ("Unreal Autotune", getLocalBounds().removeFromTop (28), juce::Justification::centred, 1);
}

void UnrealAutotuneAudioProcessorEditor::resized()
{
    auto r = getLocalBounds().reduced (12);
    r.removeFromTop (36);
    bypassButton.setBounds (r.removeFromTop (24));
    r.removeFromTop (12);
    amountSlider.setBounds (r.removeFromTop (28).withTrimmedLeft (72));
}
