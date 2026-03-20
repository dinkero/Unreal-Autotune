/*
  ==============================================================================

    GhostRenderDSP.h
    Unreal Autotune — Lightweight DSP fallback (Section 4A)

    A minimal, CPU-cheap pitch correction that runs INSTEAD of the AI
    pipeline while the user is actively tweaking parameters.  This lets
    the user hear an approximation of the effect in real-time without
    triggering expensive cache invalidation on every knob movement.

    Requirements:
      - Zero heap allocations in process()
      - All buffers pre-allocated in prepare()
      - Must be pure DSP: no IPC, no file I/O, no locks

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <vector>

//==============================================================================
class GhostRenderDSP
{
public:
    GhostRenderDSP();
    ~GhostRenderDSP();

    //==============================================================================
    /** Call from prepareToPlay — allocates all internal buffers. */
    void prepare (double sampleRate, int maxBlockSize);

    /** Call from releaseResources. */
    void release();

    //==============================================================================
    /** Process a block of audio IN-PLACE.
        This is a lightweight pitch "snap" that gives approximate audible feedback
        while the user drags sliders.  NOT the final AI-quality render.

        @param buffer       Audio buffer (modified in-place)
        @param retuneSpeed  0.0 = no correction, 1.0 = instant snap
        @param targetKey    Root note (0=C .. 11=B)
        @param scaleType    0=Chromatic, 1=Major, 2=Minor
    */
    void process (juce::AudioBuffer<float>& buffer,
                  float retuneSpeed,
                  int targetKey,
                  int scaleType);

private:
    double sampleRate = 44100.0;

    // Lightweight pitch detection (autocorrelation on a small window)
    static constexpr int DETECT_SIZE = 1024;
    std::vector<float> detectBuffer;       // pre-allocated working buffer
    std::vector<float> inputRing;          // circular input for detection
    int ringWritePos = 0;
    float lastDetectedFreq = 0.0f;

    // Simple pitch shifter state
    static constexpr int SHIFT_BUF_SIZE = 4096;
    std::vector<float> shiftBuffer;
    float shiftReadPhase = 0.0f;
    int shiftWritePos = 0;
    float smoothedRatio = 1.0f;

    // Helpers
    float detectPitch (const float* data, int n);
    float nearestScaleFreq (float freq, int key, int scaleType);
    bool  isNoteInScale (int noteInOctave, int scaleType);

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (GhostRenderDSP)
};
