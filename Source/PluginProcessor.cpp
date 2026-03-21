/*
  ==============================================================================

    PluginProcessor.cpp
    Unreal Autotune — Main processor (v2, clean architecture)

  ==============================================================================
*/

#include "PluginProcessor.h"
#include "PluginEditor.h"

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

juce::StringArray UnrealAutotuneAudioProcessor::getTweakableParamIDs()
{
    return { PARAM_RETUNE_SPEED, PARAM_KEY, PARAM_SCALE, PARAM_MIX };
}

//==============================================================================
juce::AudioProcessorValueTreeState::ParameterLayout
    UnrealAutotuneAudioProcessor::createParameterLayout()
{
    juce::AudioProcessorValueTreeState::ParameterLayout layout;

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { PARAM_RETUNE_SPEED, 1 }, "Retune Speed",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 0.5f));

    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { PARAM_KEY, 1 }, "Key", 0, 11, 0));

    layout.add (std::make_unique<juce::AudioParameterInt> (
        juce::ParameterID { PARAM_SCALE, 1 }, "Scale", 0, 2, 0));

    layout.add (std::make_unique<juce::AudioParameterFloat> (
        juce::ParameterID { PARAM_MIX, 1 }, "Mix",
        juce::NormalisableRange<float> (0.0f, 1.0f, 0.01f), 1.0f));

    layout.add (std::make_unique<juce::AudioParameterBool> (
        juce::ParameterID { PARAM_BYPASS, 1 }, "Bypass", false));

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
       apvts (*this, nullptr, "PARAMETERS", createParameterLayout()),
       ipcConnector (cacheManager)   // inject AudioCacheManager reference
#endif
{
    // Wire up PlaybackStateManager to listen for parameter changes
    stateManager.attachToParameters (apvts, getTweakableParamIDs());
}

UnrealAutotuneAudioProcessor::~UnrealAutotuneAudioProcessor()
{
    stateManager.detachFromParameters (apvts, getTweakableParamIDs());
}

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
void UnrealAutotuneAudioProcessor::prepareToPlay (double sampleRate, int samplesPerBlock)
{
    currentSampleRate = sampleRate;
    ghostDSP.prepare (sampleRate, samplesPerBlock);
    timbreHarvester.prepare (sampleRate, samplesPerBlock);

    const int numCh = juce::jmax (1, getTotalNumInputChannels());
    ipcConnector.prepare (sampleRate, samplesPerBlock, numCh);
}

void UnrealAutotuneAudioProcessor::releaseResources()
{
    ghostDSP.release();
    timbreHarvester.release();
    ipcConnector.release();
}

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
//  processBlock — the central routing hub
//
//  ┌──────────────────────────────┐
//  │        processBlock          │
//  │                              │
//  │  if (bypass)                 │
//  │     → pass-through           │
//  │                              │
//  │  if (isUserTweaking)         │
//  │     → ghostDSP.process()     │  ← lightweight DSP, instant feedback
//  │                              │
//  │  else                        │
//  │     → cacheManager.lookup()  │  ← zero-latency cached playback
//  │       if (miss)              │
//  │         → queue for AI       │  ← async IPC to Python (future step)
//  │         → pass-through       │
//  │                              │
//  └──────────────────────────────┘
//==============================================================================
void UnrealAutotuneAudioProcessor::processBlock (juce::AudioBuffer<float>& buffer,
                                                  juce::MidiBuffer&)
{
    juce::ScopedNoDenormals noDenormals;

    const int numIn  = getTotalNumInputChannels();
    const int numOut = getTotalNumOutputChannels();
    const int N      = buffer.getNumSamples();

    // Clear unused output channels
    for (int ch = numIn; ch < numOut; ++ch)
        buffer.clear (ch, 0, N);

    // ---- Read parameters (atomic, lock-free) ----
    const float retuneSpeed = apvts.getRawParameterValue (PARAM_RETUNE_SPEED)->load();
    const int   key         = static_cast<int> (apvts.getRawParameterValue (PARAM_KEY)->load());
    const int   scaleType   = static_cast<int> (apvts.getRawParameterValue (PARAM_SCALE)->load());
    const float mix         = apvts.getRawParameterValue (PARAM_MIX)->load();
    const bool  bypass      = apvts.getRawParameterValue (PARAM_BYPASS)->load() >= 0.5f;

    // ---- BYPASS: do nothing ----
    if (bypass || mix < 0.01f || numIn <= 0 || N <= 0)
        return;

    // ---- TIMBRE HARVESTING (Section 2A) ----
    // Feed the raw, unprocessed input to the TimbreHarvester BEFORE
    // any DSP modifies the signal.  The harvester's three-stage gate
    // (RMS, Spectral Centroid, ZCR) will decide whether to keep or
    // reject each block.  This runs in O(n) with zero allocations.
    timbreHarvester.processBlock (buffer);

    // TODO (future step): when timbreHarvester.profileReady() flips to true,
    // notify IPC layer to ship the reference to the Python backend.

    // ---- ROUTING DECISION (Section 4A) ----
    if (stateManager.isUserTweaking())
    {
        // ============================================================
        // PATH A: Ghost Render DSP
        // User is actively dragging a knob → use lightweight DSP
        // to give instant audible feedback.  No cache invalidation.
        // ============================================================

        ghostDSP.process (buffer, retuneSpeed, key, scaleType);
    }
    else
    {
        // ============================================================
        // PATH B: Cache Manager (normal playback)
        // Lock-free snapshot lookup:  audioHash + position + BPM.
        // ============================================================

        auto cacheResult = cacheManager.processBlock (buffer, buffer, getPlayHead());

        if (cacheResult.hit)
        {
            // Cache HIT → buffer already overwritten with rendered audio.
            // Apply wet/dry mix if needed.
            if (mix < 0.99f)
            {
                // We need the dry signal — but we already overwrote it.
                // For now, full-wet on cache hit.  Dry blend requires
                // a copy-before-lookup, deferred to mix-buffer step.
            }
        }
        else
        {
            // Cache MISS → fall back to Ghost Render DSP for instant feedback.
            ghostDSP.process (buffer, retuneSpeed, key, scaleType);

            // Queue this block for asynchronous AI rendering.
            // IPCConnector aggregates blocks lock-free and dispatches
            // full packets to the Python backend on its worker thread.
            if (cacheResult.needsAIProcessing)
            {
                const float* ch0 = buffer.getReadPointer (0);
                CacheKey missKey = AudioCacheManager::buildKey (
                    ch0, N,
                    120.0, 0);  // simplified — real key built inside processBlock

                // Re-extract playhead for accurate key
                if (auto* ph = getPlayHead())
                {
                    auto pos = ph->getPosition();
                    if (pos.hasValue())
                    {
                        double bpmVal = pos->getBpm().hasValue() ? *pos->getBpm() : 120.0;
                        int64_t posVal = pos->getTimeInSamples().hasValue() ? *pos->getTimeInSamples() : 0;
                        missKey = AudioCacheManager::buildKey (ch0, N, bpmVal, posVal);
                    }
                }

                ipcConnector.pushBlock (buffer, missKey);
            }
        }
    }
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
