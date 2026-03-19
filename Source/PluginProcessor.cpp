/*
  ==============================================================================

    Unreal Autotune - Real-time pitch correction plugin

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"
#include <cmath>

//==============================================================================
const juce::StringArray& UnrealAutotuneAudioProcessor::getKeyNames()
{
    static juce::StringArray keys { "C", "C#", "D", "D#", "E", "F",
                                    "F#", "G", "G#", "A", "A#", "B" };
    return keys;
}

const juce::StringArray& UnrealAutotuneAudioProcessor::getScaleNames()
{
    static juce::StringArray scales { "Chromatic", "Major", "Minor" };
    return scales;
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
    UnrealAutotuneAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "correction", 1 }, "Correction",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.8f));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { "speed", 1 }, "Speed",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f));

    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "key", 1 }, "Key", 0, 11, 0));

    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { "scale", 1 }, "Scale", 0, 2, 0));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { "bypass", 1 }, "Bypass", false));

    return layout;
}

//==============================================================================
UnrealAutotuneAudioProcessor::UnrealAutotuneAudioProcessor()
#ifndef JucePlugin_PreferredChannelConfigurations
     : AudioProcessor (BusesProperties()
                     #if ! JucePlugin_IsMidiEffect
                      #if ! JucePlugin_IsSynth
                       .withInput  ("Input",  juce::AudioChannelSet::stereo(), true)
                      #endif
                       .withOutput ("Output", juce::AudioChannelSet::stereo(), true)
                     #endif
                       ),
       apvts (*this, nullptr, "PARAMETERS", createParameterLayout())
#endif
{
}

UnrealAutotuneAudioProcessor::~UnrealAutotuneAudioProcessor() {}

//==============================================================================
const juce::String UnrealAutotuneAudioProcessor::getName() const  { return JucePlugin_Name; }
bool UnrealAutotuneAudioProcessor::acceptsMidi() const
{
#if JucePlugin_WantsMidiInput
    return true;
#else
    return false;
#endif
}
bool UnrealAutotuneAudioProcessor::producesMidi() const
{
#if JucePlugin_ProducesMidiOutput
    return true;
#else
    return false;
#endif
}
bool UnrealAutotuneAudioProcessor::isMidiEffect() const
{
#if JucePlugin_IsMidiEffect
    return true;
#else
    return false;
#endif
}
double UnrealAutotuneAudioProcessor::getTailLengthSeconds() const { return 0.0; }
int    UnrealAutotuneAudioProcessor::getNumPrograms()       { return 1; }
int    UnrealAutotuneAudioProcessor::getCurrentProgram()    { return 0; }
void   UnrealAutotuneAudioProcessor::setCurrentProgram (int) {}
const juce::String UnrealAutotuneAudioProcessor::getProgramName (int) { return {}; }
void   UnrealAutotuneAudioProcessor::changeProgramName (int, const juce::String&) {}

//==============================================================================
void UnrealAutotuneAudioProcessor::prepareToPlay (double sampleRate, int /*samplesPerBlock*/)
{
    currentSampleRate = sampleRate;

    yinDiffBuf.assign  (YIN_SIZE / 2, 0.0f);
    yinInputRing.assign (YIN_SIZE, 0.0f);
    yinWorkBuf.assign   (YIN_SIZE, 0.0f);
    yinWritePos    = 0;
    yinHopCounter  = 0;
    detectedPitch  = 0.0f;

    grainBuffer.assign (GRAIN_BUF_SIZE, 0.0f);
    grainWritePos  = 0;
    grainReadPhase = 0.0f;
    smoothedRatio  = 1.0f;
}

void UnrealAutotuneAudioProcessor::releaseResources() {}

#ifndef JucePlugin_PreferredChannelConfigurations
bool UnrealAutotuneAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts); return true;
  #else
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;
   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif
    return true;
  #endif
}
#endif

//==============================================================================
//  YIN pitch detection  (threshold-based, O(n²/4) but small n=2048)
//  Runs only every YIN_SIZE/4 samples to save CPU.
//==============================================================================
float UnrealAutotuneAudioProcessor::runYIN (const float* data, int n)
{
    const int half = n / 2;

    // 1. Difference function
    yinDiffBuf[0] = 0.0f;
    for (int tau = 1; tau < half; ++tau)
    {
        float sum = 0.0f;
        for (int j = 0; j < half; ++j)
        {
            float d = data[j] - data[j + tau];
            sum += d * d;
        }
        yinDiffBuf[tau] = sum;
    }

    // 2. Cumulative-mean normalised difference
    yinDiffBuf[0] = 1.0f;
    float running = 0.0f;
    for (int tau = 1; tau < half; ++tau)
    {
        running += yinDiffBuf[tau];
        yinDiffBuf[tau] = (running > 0.0f) ? yinDiffBuf[tau] * tau / running : 1.0f;
    }

    // 3. Absolute threshold
    constexpr float thresh = 0.20f;
    int bestTau = -1;
    for (int tau = 2; tau < half; ++tau)
    {
        if (yinDiffBuf[tau] < thresh)
        {
            while (tau + 1 < half && yinDiffBuf[tau + 1] < yinDiffBuf[tau])
                ++tau;
            bestTau = tau;
            break;
        }
    }
    if (bestTau < 1) return 0.0f;

    // 4. Parabolic interpolation
    float betterTau = (float)bestTau;
    if (bestTau > 0 && bestTau < half - 1)
    {
        float s0 = yinDiffBuf[bestTau - 1];
        float s1 = yinDiffBuf[bestTau];
        float s2 = yinDiffBuf[bestTau + 1];
        float denom = 2.0f * (s0 - 2.0f * s1 + s2);
        if (std::abs (denom) > 1e-12f)
            betterTau += (s0 - s2) / denom;
    }

    return static_cast<float> (currentSampleRate) / betterTau;
}

//==============================================================================
//  Scale helpers
//==============================================================================
bool UnrealAutotuneAudioProcessor::isNoteInScale (int midiNote, int key, int scaleType)
{
    int rel = ((midiNote % 12) - key + 12) % 12;
    if (scaleType == 0) return true;  // chromatic

    const int* pat = (scaleType == 1) ? MAJOR_SCALE : MINOR_SCALE;
    for (int i = 0; i < 7; ++i)
        if (pat[i] == rel) return true;
    return false;
}

int UnrealAutotuneAudioProcessor::nearestScaleNote (int midiNote, int key, int scaleType)
{
    if (isNoteInScale (midiNote, key, scaleType)) return midiNote;
    for (int off = 1; off <= 6; ++off)
    {
        if (isNoteInScale (midiNote - off, key, scaleType)) return midiNote - off;
        if (isNoteInScale (midiNote + off, key, scaleType)) return midiNote + off;
    }
    return midiNote;
}

float UnrealAutotuneAudioProcessor::targetFreqForScale (float freq, int key, int scaleType)
{
    if (freq < 50.0f || freq > 2000.0f) return freq;
    float midi   = 69.0f + 12.0f * std::log2 (freq / 440.0f);
    int   target = nearestScaleNote (static_cast<int> (std::round (midi)), key, scaleType);
    return 440.0f * std::pow (2.0f, (target - 69.0f) / 12.0f);
}

//==============================================================================
//  processBlock – pitch detect on channel 0, shift all channels
//==============================================================================
void UnrealAutotuneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                                  juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int N      = buffer.getNumSamples();

    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, N);

    // Read parameters (atomic)
    const float correction = apvts.getRawParameterValue ("correction")->load();
    const float speed      = apvts.getRawParameterValue ("speed")->load();
    const int   key        = static_cast<int> (apvts.getRawParameterValue ("key")->load());
    const int   scaleType  = static_cast<int> (apvts.getRawParameterValue ("scale")->load());
    const bool  bypass     = apvts.getRawParameterValue ("bypass")->load() >= 0.5f;

    if (bypass || correction < 0.01f || numIn <= 0)
        return;

    // ---- Pitch detection (mono, channel 0) ----
    const float* mono = buffer.getReadPointer (0);

    for (int i = 0; i < N; ++i)
    {
        yinInputRing[yinWritePos] = mono[i];
        yinWritePos = (yinWritePos + 1) % YIN_SIZE;
        ++yinHopCounter;

        if (yinHopCounter >= YIN_SIZE / 4)   // run every 512 samples (~86 Hz at 44100)
        {
            yinHopCounter = 0;

            // Build contiguous copy (no heap alloc – yinWorkBuf pre-allocated)
            for (int j = 0; j < YIN_SIZE; ++j)
                yinWorkBuf[j] = yinInputRing[(yinWritePos + j) % YIN_SIZE];

            float p = runYIN (yinWorkBuf.data(), YIN_SIZE);

            if (p > 50.0f && p < 2000.0f)
            {
                // Simple median-style filter: reject large jumps
                if (detectedPitch > 0.0f)
                {
                    float r = p / detectedPitch;
                    if (r > 0.7f && r < 1.4f)
                        detectedPitch = 0.85f * detectedPitch + 0.15f * p;
                    else
                        detectedPitch = p;            // big jump => accept instantly
                }
                else
                {
                    detectedPitch = p;
                }
            }
        }
    }

    // ---- Compute pitch ratio ----
    float targetHz = targetFreqForScale (detectedPitch, key, scaleType);
    float ratio = 1.0f;
    if (detectedPitch > 50.0f && targetHz > 50.0f)
    {
        float fullRatio = targetHz / detectedPitch;
        ratio = 1.0f + correction * (fullRatio - 1.0f);   // blend dry ↔ corrected
    }

    // Smooth with speed param  (speed=1 → instant, speed=0 → very slow)
    float coeff = 0.005f + speed * 0.195f;     // 0.005 … 0.2
    smoothedRatio += coeff * (ratio - smoothedRatio);

    // ---- Pitch-shift every channel (variable-rate read from circular buffer) ----
    for (int ch = 0; ch < numIn; ++ch)
    {
        const float* in  = buffer.getReadPointer  (ch);
        float*       out = buffer.getWritePointer (ch);

        // Local copies of shared write-pos (safe because each channel uses the
        // same mono write position – we just write again; it's the same data for
        // ch 0, and duplicate work for ch 1, but keeps code simple and lock-free).
        for (int i = 0; i < N; ++i)
        {
            int wp = (grainWritePos + i) % GRAIN_BUF_SIZE;
            grainBuffer[wp] = in[i];
        }

        // Read at shifted rate
        float phase = grainReadPhase;
        for (int i = 0; i < N; ++i)
        {
            // Linear interpolation read
            int   p0 = static_cast<int> (phase) % GRAIN_BUF_SIZE;
            int   p1 = (p0 + 1) % GRAIN_BUF_SIZE;
            float f  = phase - std::floor (phase);

            while (p0 < 0) p0 += GRAIN_BUF_SIZE;
            p0 %= GRAIN_BUF_SIZE;
            p1  = (p0 + 1) % GRAIN_BUF_SIZE;

            float shifted = grainBuffer[p0] * (1.0f - f) + grainBuffer[p1] * f;

            out[i] = shifted;

            phase += smoothedRatio;
            while (phase >= GRAIN_BUF_SIZE) phase -= GRAIN_BUF_SIZE;
            while (phase < 0.0f)            phase += GRAIN_BUF_SIZE;
        }
    }

    // Advance shared state
    grainWritePos  = (grainWritePos + N) % GRAIN_BUF_SIZE;
    grainReadPhase += (float)N * smoothedRatio;
    while (grainReadPhase >= GRAIN_BUF_SIZE) grainReadPhase -= GRAIN_BUF_SIZE;
    while (grainReadPhase < 0.0f)            grainReadPhase += GRAIN_BUF_SIZE;
}

//==============================================================================
bool UnrealAutotuneAudioProcessor::hasEditor() const { return true; }
juce::AudioProcessorEditor* UnrealAutotuneAudioProcessor::createEditor()
{
    return new UnrealAutotuneAudioProcessorEditor (*this);
}

void UnrealAutotuneAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    auto state = apvts.copyState();
    std::unique_ptr<juce::XmlElement> xml (state.createXml());
    copyXmlToBinary (*xml, destData);
}

void UnrealAutotuneAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    std::unique_ptr<juce::XmlElement> xml (getXmlFromBinary (data, sizeInBytes));
    if (xml != nullptr && xml->hasTagName (apvts.state.getType()))
        apvts.replaceState (juce::ValueTree::fromXml (*xml));
}

//==============================================================================
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new UnrealAutotuneAudioProcessor();
}
