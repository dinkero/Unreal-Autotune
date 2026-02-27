/*
  ==============================================================================

    This file contains the basic framework code for a JUCE plugin processor.

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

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
                       )
#endif
{
    addParameter (autotuneAmountParam = new juce::AudioParameterFloat (
        "autotuneAmount", "Autotune Amount", 0.0f, 1.0f, 1.0f));
    addParameter (autotuneBypassParam = new juce::AudioParameterBool (
        "autotuneBypass", "Bypass Autotune", false));

    pitchDetectBuffer.setSize (1, pitchDetectSize);
    pitchShiftBuffer.setSize (2, pitchShiftBufferSize);

    // --- SMOKE TEST GPU START ---
    try {
        ortEnv = std::make_unique<Ort::Env>(ORT_LOGGING_LEVEL_WARNING, "UnrealTest");
        Ort::SessionOptions sessionOptions;
        OrtCUDAProviderOptions cudaOptions;
        cudaOptions.device_id = 0; // Karta nr 0
        sessionOptions.AppendExecutionProvider_CUDA(cudaOptions);
        DBG("SUKCES: CUDA ZOSTALA ZALADOWANA POMYSLNIE!");
    }
    catch (const std::exception& e) {
        DBG("CUDA: " + juce::String(e.what()));
    }
    // --- SMOKE TEST GPU END ---
}

UnrealAutotuneAudioProcessor::~UnrealAutotuneAudioProcessor()
{
}

//==============================================================================
const juce::String UnrealAutotuneAudioProcessor::getName() const
{
    return JucePlugin_Name;
}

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

double UnrealAutotuneAudioProcessor::getTailLengthSeconds() const
{
    return 0.0;
}

int UnrealAutotuneAudioProcessor::getNumPrograms()
{
    return 1;   // NB: some hosts don't cope very well if you tell them there are 0 programs,
                // so this should be at least 1, even if you're not really implementing programs.
}

int UnrealAutotuneAudioProcessor::getCurrentProgram()
{
    return 0;
}

void UnrealAutotuneAudioProcessor::setCurrentProgram (int index)
{
}

const juce::String UnrealAutotuneAudioProcessor::getProgramName (int index)
{
    return {};
}

void UnrealAutotuneAudioProcessor::changeProgramName (int index, const juce::String& newName)
{
}

//==============================================================================
void UnrealAutotuneAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    pitchDetectBuffer.clear();
    pitchDetectWriteIndex = 0;
    detectedFreqHz = 0.0f;
    smoothedRatio = 1.0f;
    pitchShiftBuffer.clear();
    for (int ch = 0; ch < 2; ++ch)
    {
        pitchShiftWritePos[ch] = 0.0f;
        pitchShiftDelaySamples[ch] = 2048.0f;
    }
    pitchShiftWarmupSamples = 0;
}

void UnrealAutotuneAudioProcessor::releaseResources()
{
    // When playback stops, you can use this as an opportunity to free up any
    // spare memory, etc.
}

#ifndef JucePlugin_PreferredChannelConfigurations
bool UnrealAutotuneAudioProcessor::isBusesLayoutSupported (const BusesLayout& layouts) const
{
  #if JucePlugin_IsMidiEffect
    juce::ignoreUnused (layouts);
    return true;
  #else
    // This is the place where you check if the layout is supported.
    // In this template code we only support mono or stereo.
    // Some plugin hosts, such as certain GarageBand versions, will only
    // load plugins that support stereo bus layouts.
    if (layouts.getMainOutputChannelSet() != juce::AudioChannelSet::mono()
     && layouts.getMainOutputChannelSet() != juce::AudioChannelSet::stereo())
        return false;

    // This checks if the input layout matches the output layout
   #if ! JucePlugin_IsSynth
    if (layouts.getMainOutputChannelSet() != layouts.getMainInputChannelSet())
        return false;
   #endif

    return true;
  #endif
}
#endif

void UnrealAutotuneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer, juce::MidiBuffer& midiMessages)
{
    juce::ScopedNoDenormals noDenormals;
    auto totalNumInputChannels  = getTotalNumInputChannels();
    auto totalNumOutputChannels = getTotalNumOutputChannels();
    const int numSamples = buffer.getNumSamples();
    const float amount = autotuneAmountParam->get();
    const bool bypass = autotuneBypassParam->get();

    for (auto i = totalNumInputChannels; i < totalNumOutputChannels; ++i)
        buffer.clear (i, 0, numSamples);

    if (bypass || amount <= 0.0f)
        return;

    if (totalNumInputChannels <= 0)
        return;

    // Feed mono mix for pitch detection (use channel 0 or average)
    float* detectBuf = pitchDetectBuffer.getWritePointer (0);
    const float* in0 = buffer.getReadPointer (0);
    for (int i = 0; i < numSamples; ++i)
    {
        detectBuf[pitchDetectWriteIndex] = in0[i];
        pitchDetectWriteIndex = (pitchDetectWriteIndex + 1) % pitchDetectSize;
    }

    // Run pitch detection when we have a full buffer (use previous block's data)
    int readStart = (pitchDetectWriteIndex + 1) % pitchDetectSize;
    juce::HeapBlock<float> blockForDetect (pitchDetectSize);
    for (int i = 0; i < pitchDetectSize; ++i)
        blockForDetect[i] = detectBuf[(readStart + i) % pitchDetectSize];
    detectedFreqHz = detectPitchHz (blockForDetect.getData(), pitchDetectSize);
    float targetFreq = frequencyToNearestNoteHz (detectedFreqHz);
    float ratio = (detectedFreqHz > 50.0f && detectedFreqHz < 2000.0f)
                      ? (targetFreq / detectedFreqHz)
                      : 1.0f;
    const float smooth = 0.02f;
    smoothedRatio = smoothedRatio + smooth * (ratio - smoothedRatio);

    // Warmup: fill delay line before applying pitch shift; pass input through to output
    const int warmupNeeded = 2048;
    if (pitchShiftWarmupSamples < warmupNeeded)
    {
        const int numCh = juce::jmin (totalNumInputChannels, 2);
        for (int channel = 0; channel < numCh; ++channel)
        {
            float* buf = pitchShiftBuffer.getWritePointer (channel);
            const float* input = buffer.getReadPointer (channel);
            float* output = buffer.getWritePointer (channel);
            float& w = pitchShiftWritePos[channel];
            const int N = pitchShiftBufferSize;
            for (int i = 0; i < numSamples; ++i)
            {
                buf[static_cast<int> (w) % N] = input[i];
                output[i] = input[i];
                w += 1.0f;
                if (w >= N) w -= N;
            }
        }
        pitchShiftWarmupSamples += numSamples;
        return;
    }

    // Pitch shift each channel
    const int numCh = juce::jmin (totalNumInputChannels, 2);
    for (int channel = 0; channel < numCh; ++channel)
    {
        const float* input = buffer.getReadPointer (channel);
        float* output = buffer.getWritePointer (channel);
        float* buf = pitchShiftBuffer.getWritePointer (channel);
        float& w = pitchShiftWritePos[channel];
        float& d = pitchShiftDelaySamples[channel];
        const int N = pitchShiftBufferSize;
        const float minDelay = 256.0f;
        const float maxDelay = static_cast<float> (N - 256);

        for (int i = 0; i < numSamples; ++i)
        {
            const int wi = static_cast<int> (w) % N;
            buf[wi] = input[i];

            float readPos = w - d;
            while (readPos < 0.0f) readPos += N;
            while (readPos >= N) readPos -= N;
            float outVal = linearInterp (buf, N, readPos);

            d += (1.0f - smoothedRatio);
            if (d < minDelay) d = minDelay;
            if (d > maxDelay) d = maxDelay;

            w += 1.0f;
            if (w >= N) w -= N;

            output[i] = amount * outVal + (1.0f - amount) * input[i];
        }
    }
}

//==============================================================================
bool UnrealAutotuneAudioProcessor::hasEditor() const
{
    return true; // (change this to false if you choose to not supply an editor)
}

juce::AudioProcessorEditor* UnrealAutotuneAudioProcessor::createEditor()
{
    return new UnrealAutotuneAudioProcessorEditor (*this);
}

//==============================================================================
void UnrealAutotuneAudioProcessor::getStateInformation (juce::MemoryBlock& destData)
{
    juce::MemoryOutputStream stream (destData, true);
    stream.writeFloat (autotuneAmountParam->get());
    stream.writeBool (autotuneBypassParam->get());
}

void UnrealAutotuneAudioProcessor::setStateInformation (const void* data, int sizeInBytes)
{
    juce::MemoryInputStream stream (data, static_cast<size_t> (sizeInBytes), false);
    if (stream.getNumBytesRemaining() >= sizeof (float) + sizeof (bool))
    {
        const float storedAmount = stream.readFloat();
        autotuneAmountParam->setValueNotifyingHost (juce::jlimit (0.0f, 1.0f, storedAmount));
        autotuneBypassParam->setValueNotifyingHost (stream.readBool() ? 1.0f : 0.0f);
    }
}

//==============================================================================
float UnrealAutotuneAudioProcessor::detectPitchHz (const float* samples, int numSamples)
{
    if (numSamples < 256 || currentSampleRate <= 0.0)
        return 0.0f;

    const int maxLag = juce::jmin (numSamples / 2, static_cast<int> (currentSampleRate / 50.0));
    const int minLag = static_cast<int> (currentSampleRate / 2000.0);
    if (maxLag <= minLag)
        return 0.0f;

    float bestCorr = -1.0f;
    int bestLag = minLag;
    for (int lag = minLag; lag < maxLag; ++lag)
    {
        float sum = 0.0f;
        for (int i = 0; i < numSamples - lag; ++i)
            sum += samples[i] * samples[i + lag];
        float corr = sum / (numSamples - lag);
        if (corr > bestCorr)
        {
            bestCorr = corr;
            bestLag = lag;
        }
    }
    if (bestCorr < 0.001f)
        return 0.0f;
    return static_cast<float> (currentSampleRate) / static_cast<float> (bestLag);
}

float UnrealAutotuneAudioProcessor::frequencyToNearestNoteHz (float freqHz)
{
    if (freqHz < 20.0f || freqHz > 5000.0f)
        return freqHz;
    const float midiNote = 69.0f + 12.0f * std::log2 (freqHz / 440.0f);
    const int nearest = juce::jlimit (0, 127, static_cast<int> (std::round (midiNote)));
    return 440.0f * std::pow (2.0f, (nearest - 69) / 12.0f);
}

float UnrealAutotuneAudioProcessor::linearInterp (const float* buf, int size, float pos)
{
    const int i0 = juce::jlimit (0, size - 1, static_cast<int> (std::floor (pos)));
    const int i1 = (i0 + 1) % size;
    const float f = pos - std::floor (pos);
    return buf[i0] * (1.0f - f) + buf[i1] * f;
}

//==============================================================================
// This creates new instances of the plugin..
juce::AudioProcessor* JUCE_CALLTYPE createPluginFilter()
{
    return new UnrealAutotuneAudioProcessor();
}
