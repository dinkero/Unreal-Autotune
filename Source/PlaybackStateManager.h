/*
  ==============================================================================

    PlaybackStateManager.h
    Unreal Autotune — Section 4A "Cache Invalidation Hell" solution

    Manages the atomic flag that tracks whether the user is actively
    tweaking parameters (knobs, sliders). While tweaking, the plugin
    bypasses the AI pipeline and uses a lightweight Ghost Render DSP
    instead, preventing cache invalidation storms.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <atomic>

//==============================================================================
/**
    Listens to AudioProcessorValueTreeState parameter changes and tracks
    whether ANY parameter gesture is in-flight.

    Thread-safety: the flag is std::atomic<bool>, readable from the audio
    thread with zero locks, zero allocations.
*/
class PlaybackStateManager final : public juce::AudioProcessorValueTreeState::Listener
{
public:
    PlaybackStateManager() = default;
    ~PlaybackStateManager() override = default;

    //==============================================================================
    /** Attach this manager to every parameter that should trigger ghost-render
        mode while being tweaked.  Call once after APVTS construction. */
    void attachToParameters (juce::AudioProcessorValueTreeState& apvts,
                             const juce::StringArray& parameterIDs);

    /** Detach from APVTS (call before destruction). */
    void detachFromParameters (juce::AudioProcessorValueTreeState& apvts,
                               const juce::StringArray& parameterIDs);

    //==============================================================================
    /** Called from processBlock — true when user is actively dragging a knob.
        Lock-free, real-time-safe. */
    bool isUserTweaking() const noexcept { return tweakingCount.load (std::memory_order_acquire) > 0; }

    //==============================================================================
    /** Called by the host/editor when a gesture begins (mouseDown on knob).
        Increments an atomic counter so overlapping gestures are handled. */
    void beginGesture() noexcept;

    /** Called by the host/editor when a gesture ends (mouseUp on knob).
        Decrements the atomic counter. */
    void endGesture() noexcept;

    //==============================================================================
    // APVTS::Listener callback — receives value changes.
    // We don't actually need the value; gesture begin/end is what matters.
    void parameterChanged (const juce::String& parameterID, float newValue) override;

private:
    /** Atomic counter of in-flight gestures.  >0 means user is tweaking.
        Using a counter (not bool) to handle the case where two knobs are
        dragged simultaneously (e.g. with a touchscreen). */
    std::atomic<int> tweakingCount { 0 };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (PlaybackStateManager)
};
