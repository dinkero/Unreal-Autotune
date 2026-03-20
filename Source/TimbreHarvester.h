/*
  ==============================================================================

    TimbreHarvester.h
    Unreal Autotune — Auto-Profiling of Speaker Timbre (Section 2A + 4C)

    Analyses incoming audio in the real-time thread and collects short
    segments of *clean, tonal vocal* into a reference ring-buffer.
    Once enough material has been accumulated (≈ 2–3 s), the atomic
    flag `isProfileReady` is raised so the IPC layer can ship the
    reference to the Python backend for embedding extraction.

    Three-stage gate keeps garbage out:
      1. RMS gate          — rejects silence / room noise
      2. Spectral Centroid  — rejects hi-hat bleed & sibilants (> 4-5 kHz)
      3. Zero-Crossing Rate — rejects unvoiced noise, seeks tonal vowels

    100 % Real-Time Safe: zero locks, zero heap allocations in processBlock.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <vector>

//==============================================================================
class TimbreHarvester
{
public:
    TimbreHarvester();
    ~TimbreHarvester();

    //==============================================================================
    /** Pre-allocate all buffers.  Call from prepareToPlay.
        @param sampleRate     Current DAW sample rate
        @param maxBlockSize   Maximum samples per processBlock call
        @param capacitySec    How many seconds of clean vocal to store (default 5) */
    void prepare (double sampleRate, int maxBlockSize, float capacitySec = 5.0f);

    /** Release memory.  Call from releaseResources. */
    void release();

    //==============================================================================
    /** Feed a block of *raw, unprocessed* input audio.
        Call this BEFORE any DSP touches the buffer (so we capture the
        original vocal timbre, not a pitch-shifted version).
        Only channel 0 (mono) is analysed.

        This method is 100 % RT-safe.  It never allocates, never locks.
        It analyses the block with three fast filters and, if it passes,
        appends the samples to the internal ring-buffer. */
    void processBlock (const juce::AudioBuffer<float>& buffer);

    //==============================================================================
    /** True once ≥ targetCollectedSamples of clean vocal have been harvested.
        Readable from any thread (atomic). */
    bool profileReady() const noexcept
    {
        return isProfileReady.load (std::memory_order_acquire);
    }

    /** Reset the harvester — clear collected audio and lower the flag.
        Call when the user changes the vocal source or wants to re-profile. */
    void reset();

    //==============================================================================
    /** Access the collected reference buffer (read-only).
        Only valid when profileReady() == true.
        Returns a pointer to the first sample and the count. */
    const float* getReferenceData() const noexcept { return referenceBuffer.data(); }
    int          getReferenceSize() const noexcept { return collectedSamples; }

    //==============================================================================
    // Tuning constants — exposed for unit-testing / debug UI if needed.

    /** Minimum RMS to accept a block (rejects silence). */
    static constexpr float RMS_FLOOR           = 0.01f;

    /** Maximum spectral centroid (Hz) — blocks above this are hi-hat / sibilant. */
    static constexpr float MAX_CENTROID_HZ     = 4500.0f;

    /** Maximum zero-crossing rate (fraction of samples) — above = noise. */
    static constexpr float MAX_ZCR             = 0.15f;

    /** Target amount of collected clean vocal (seconds). */
    static constexpr float TARGET_SECONDS      = 2.5f;

private:
    //==============================================================================
    double sampleRate = 44100.0;
    int    targetCollectedSamples = 0;     // = TARGET_SECONDS * sampleRate

    // ---- Reference ring-buffer (pre-allocated, fixed capacity) ----
    std::vector<float> referenceBuffer;    // flat buffer, capacity = capacitySec * sr
    int                ringCapacity = 0;   // total capacity in samples
    int                ringWritePos = 0;   // next write position (wraps)
    int                collectedSamples = 0; // total samples written (saturates at capacity)

    std::atomic<bool>  isProfileReady { false };

    // ---- Analysis helpers (all inline / called from processBlock) ----

    /** Compute RMS of a block.  O(n). */
    static float computeRMS (const float* data, int n) noexcept;

    /** Compute spectral centroid using a lightweight time-domain method.
        We approximate the centroid by computing the ratio of the mean
        absolute value of the first-order difference (high-frequency energy)
        to the mean absolute value of the signal (total energy).
        This avoids FFT entirely and correlates well with the true centroid
        for speech/vocal signals.
        Returns an *approximate* centroid in Hz (given sampleRate). */
    float computeSpectralCentroid (const float* data, int n) const noexcept;

    /** Compute zero-crossing rate (fraction 0..1).  O(n). */
    static float computeZCR (const float* data, int n) noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (TimbreHarvester)
};
