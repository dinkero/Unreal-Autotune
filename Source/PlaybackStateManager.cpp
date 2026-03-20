/*
  ==============================================================================

    PlaybackStateManager.cpp
    Unreal Autotune

  ==============================================================================
*/

#include "PlaybackStateManager.h"

//==============================================================================
void PlaybackStateManager::attachToParameters (juce::AudioProcessorValueTreeState& apvts,
                                                const juce::StringArray& parameterIDs)
{
    for (const auto& id : parameterIDs)
        apvts.addParameterListener (id, this);
}

void PlaybackStateManager::detachFromParameters (juce::AudioProcessorValueTreeState& apvts,
                                                  const juce::StringArray& parameterIDs)
{
    for (const auto& id : parameterIDs)
        apvts.removeParameterListener (id, this);
}

//==============================================================================
void PlaybackStateManager::beginGesture() noexcept
{
    tweakingCount.fetch_add (1, std::memory_order_release);
}

void PlaybackStateManager::endGesture() noexcept
{
    const int prev = tweakingCount.fetch_sub (1, std::memory_order_release);
    // Clamp: if somehow we go below zero, reset.
    if (prev <= 0)
        tweakingCount.store (0, std::memory_order_release);
}

//==============================================================================
void PlaybackStateManager::parameterChanged (const juce::String& /*parameterID*/,
                                              float /*newValue*/)
{
    // Value change callback — intentionally empty.
    // The actual routing decision is driven by gesture begin/end,
    // not by individual value changes.  This listener exists so we
    // can inspect parameter state if needed in future iterations.
}
