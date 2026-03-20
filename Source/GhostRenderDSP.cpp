/*
  ==============================================================================

    GhostRenderDSP.cpp
    Unreal Autotune

  ==============================================================================
*/

#include "GhostRenderDSP.h"
#include <cmath>

//==============================================================================
// Scale patterns (semitones from root)
static constexpr int MAJOR[] = { 0, 2, 4, 5, 7, 9, 11 };
static constexpr int MINOR[] = { 0, 2, 3, 5, 7, 8, 10 };

//==============================================================================
GhostRenderDSP::GhostRenderDSP()  {}
GhostRenderDSP::~GhostRenderDSP() {}

void GhostRenderDSP::prepare (double sr, int /*maxBlockSize*/)
{
    sampleRate = sr;

    detectBuffer.assign (DETECT_SIZE / 2, 0.0f);
    inputRing.assign    (DETECT_SIZE, 0.0f);
    ringWritePos = 0;
    lastDetectedFreq = 0.0f;

    shiftBuffer.assign (SHIFT_BUF_SIZE, 0.0f);
    shiftReadPhase = 0.0f;
    shiftWritePos  = 0;
    smoothedRatio  = 1.0f;
}

void GhostRenderDSP::release()
{
    detectBuffer.clear();
    inputRing.clear();
    shiftBuffer.clear();
}

//==============================================================================
// Minimal YIN-like pitch detection on a small window (1024 samples).
// Accuracy is secondary — this is for responsive UX, not final render.
//==============================================================================
float GhostRenderDSP::detectPitch (const float* data, int n)
{
    const int half = n / 2;
    if (half < 2) return 0.0f;

    // Difference function
    detectBuffer[0] = 0.0f;
    for (int tau = 1; tau < half; ++tau)
    {
        float sum = 0.0f;
        for (int j = 0; j < half; ++j)
        {
            float d = data[j] - data[j + tau];
            sum += d * d;
        }
        detectBuffer[tau] = sum;
    }

    // Cumulative mean normalized difference
    detectBuffer[0] = 1.0f;
    float running = 0.0f;
    for (int tau = 1; tau < half; ++tau)
    {
        running += detectBuffer[tau];
        detectBuffer[tau] = (running > 0.0f)
            ? detectBuffer[tau] * static_cast<float> (tau) / running
            : 1.0f;
    }

    // Find first dip below threshold
    constexpr float threshold = 0.25f;
    for (int tau = 2; tau < half; ++tau)
    {
        if (detectBuffer[tau] < threshold)
        {
            while (tau + 1 < half && detectBuffer[tau + 1] < detectBuffer[tau])
                ++tau;
            return static_cast<float> (sampleRate) / static_cast<float> (tau);
        }
    }
    return 0.0f;
}

//==============================================================================
bool GhostRenderDSP::isNoteInScale (int noteInOctave, int scaleType)
{
    if (scaleType == 0) return true;  // chromatic

    const int* pat  = (scaleType == 1) ? MAJOR : MINOR;
    for (int i = 0; i < 7; ++i)
        if (pat[i] == noteInOctave) return true;
    return false;
}

float GhostRenderDSP::nearestScaleFreq (float freq, int key, int scaleType)
{
    if (freq < 50.0f || freq > 2000.0f) return freq;

    float midi = 69.0f + 12.0f * std::log2 (freq / 440.0f);
    int   note = static_cast<int> (std::round (midi));

    // Find nearest note in scale
    int rel = ((note % 12) - key + 12) % 12;
    if (!isNoteInScale (rel, scaleType))
    {
        for (int off = 1; off <= 6; ++off)
        {
            int rDown = ((((note - off) % 12) - key + 12) % 12 + 12) % 12;
            if (isNoteInScale (rDown, scaleType)) { note -= off; break; }
            int rUp = ((((note + off) % 12) - key + 12) % 12 + 12) % 12;
            if (isNoteInScale (rUp, scaleType))   { note += off; break; }
        }
    }

    return 440.0f * std::pow (2.0f, (static_cast<float> (note) - 69.0f) / 12.0f);
}

//==============================================================================
void GhostRenderDSP::process (juce::AudioBuffer<float>& buffer,
                               float retuneSpeed,
                               int targetKey,
                               int scaleType)
{
    const int numSamples  = buffer.getNumSamples();
    const int numChannels = buffer.getNumChannels();

    if (numChannels <= 0 || numSamples <= 0 || retuneSpeed < 0.01f)
        return;

    // --- Pitch detection on channel 0 ---
    const float* ch0 = buffer.getReadPointer (0);

    for (int i = 0; i < numSamples; ++i)
    {
        inputRing[ringWritePos] = ch0[i];
        ringWritePos = (ringWritePos + 1) % DETECT_SIZE;
    }

    // Build contiguous view (pre-allocated buffer reused for detection)
    // We'll reuse detectBuffer for this purpose since it's half-size;
    // need full DETECT_SIZE contiguous copy → use shiftBuffer temporarily
    // (we haven't written to it yet in this call).
    // Actually, we'll just read from the ring directly.

    // Create contiguous snapshot in-place using a small stack array.
    // DETECT_SIZE = 1024 → 4 KB on stack, perfectly safe.
    float contiguous[DETECT_SIZE];
    for (int i = 0; i < DETECT_SIZE; ++i)
        contiguous[i] = inputRing[(ringWritePos + i) % DETECT_SIZE];

    float detected = detectPitch (contiguous, DETECT_SIZE);

    if (detected > 50.0f && detected < 2000.0f)
    {
        if (lastDetectedFreq > 0.0f)
        {
            float r = detected / lastDetectedFreq;
            if (r > 0.7f && r < 1.4f)
                lastDetectedFreq = 0.85f * lastDetectedFreq + 0.15f * detected;
            else
                lastDetectedFreq = detected;
        }
        else
        {
            lastDetectedFreq = detected;
        }
    }

    // --- Compute pitch ratio ---
    float targetFreq = nearestScaleFreq (lastDetectedFreq, targetKey, scaleType);
    float ratio = 1.0f;
    if (lastDetectedFreq > 50.0f && targetFreq > 50.0f)
    {
        float full = targetFreq / lastDetectedFreq;
        ratio = 1.0f + retuneSpeed * (full - 1.0f);
    }

    // Smooth ratio
    constexpr float smoothCoeff = 0.1f;
    smoothedRatio += smoothCoeff * (ratio - smoothedRatio);

    // --- Pitch shift all channels via variable-rate read ---
    for (int ch = 0; ch < numChannels; ++ch)
    {
        const float* in  = buffer.getReadPointer (ch);
        float*       out = buffer.getWritePointer (ch);

        int   wp    = shiftWritePos;
        float phase = shiftReadPhase;

        for (int i = 0; i < numSamples; ++i)
        {
            shiftBuffer[wp % SHIFT_BUF_SIZE] = in[i];

            // Linear interpolation read
            float rp = phase;
            while (rp < 0.0f)              rp += SHIFT_BUF_SIZE;
            while (rp >= SHIFT_BUF_SIZE)    rp -= SHIFT_BUF_SIZE;

            int   i0 = static_cast<int> (rp) % SHIFT_BUF_SIZE;
            int   i1 = (i0 + 1) % SHIFT_BUF_SIZE;
            float f  = rp - std::floor (rp);

            out[i] = shiftBuffer[i0] * (1.0f - f) + shiftBuffer[i1] * f;

            wp = (wp + 1) % SHIFT_BUF_SIZE;
            phase += smoothedRatio;
            while (phase >= SHIFT_BUF_SIZE) phase -= SHIFT_BUF_SIZE;
            while (phase < 0.0f)            phase += SHIFT_BUF_SIZE;
        }
    }

    // Advance shared state
    shiftWritePos  = (shiftWritePos + numSamples) % SHIFT_BUF_SIZE;
    shiftReadPhase += static_cast<float> (numSamples) * smoothedRatio;
    while (shiftReadPhase >= SHIFT_BUF_SIZE) shiftReadPhase -= SHIFT_BUF_SIZE;
    while (shiftReadPhase < 0.0f)            shiftReadPhase += SHIFT_BUF_SIZE;
}
