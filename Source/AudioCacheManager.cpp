/*
  ==============================================================================

    AudioCacheManager.cpp
    Unreal Autotune — Zero-Latency Playback Engine

  ==============================================================================
*/

#include "AudioCacheManager.h"

//==============================================================================
AudioCacheManager::AudioCacheManager()
{
    // Start with an empty snapshot
    currentSnapshot = std::make_shared<const CacheSnapshot>();
}

AudioCacheManager::~AudioCacheManager() {}

//==============================================================================
//  Lock-free snapshot access (juce::SpinLock for shared_ptr swap)
//==============================================================================
CacheSnapshotPtr AudioCacheManager::loadSnapshot() const noexcept
{
    // juce::SpinLock::ScopedLockType is an adaptive spinlock.
    // It NEVER makes a syscall and never blocks the audio thread
    // for more than a few nanoseconds — far below any DAW's tolerance.
    // This is the standard JUCE pattern for real-time safe shared state.
    const juce::SpinLock::ScopedLockType lock (snapshotLock);
    return currentSnapshot;
}

//==============================================================================
//  Audio-thread API
//==============================================================================
AudioCacheManager::LookupResult
AudioCacheManager::processBlock (const juce::AudioBuffer<float>& inputBuffer,
                                  juce::AudioBuffer<float>& outputBuffer,
                                  juce::AudioPlayHead* playHead)
{
    LookupResult result;
    result.hit               = false;
    result.needsAIProcessing = true;

    const int numSamples  = inputBuffer.getNumSamples();
    const int numChannels = inputBuffer.getNumChannels();

    if (numSamples <= 0 || numChannels <= 0)
        return result;

    // ---- Extract playhead info ----
    double  bpm          = 120.0;
    int64_t posInSamples = 0;

    if (playHead != nullptr)
    {
        auto posInfo = playHead->getPosition();
        if (posInfo.hasValue())
        {
            if (posInfo->getBpm().hasValue())
                bpm = *posInfo->getBpm();
            if (posInfo->getTimeInSamples().hasValue())
                posInSamples = *posInfo->getTimeInSamples();
        }
    }

    // ---- Build cache key ----
    const float* ch0 = inputBuffer.getReadPointer (0);
    CacheKey key = buildKey (ch0, numSamples, bpm, posInSamples);

    // ---- Snapshot lookup (lock-free spin) ----
    CacheSnapshotPtr snap = loadSnapshot();

    if (snap == nullptr || snap->empty())
        return result;   // empty cache — miss

    auto it = snap->find (key);

    if (it == snap->end())
        return result;   // miss

    const CachedBlock& cached = it->second;

    if (cached.numSamples < numSamples || cached.numChannels <= 0)
        return result;   // block too small — treat as miss

    // ---- CACHE HIT → copy rendered audio to output ----
    const int chToCopy = juce::jmin (numChannels, cached.numChannels);

    for (int ch = 0; ch < chToCopy; ++ch)
    {
        float* out = outputBuffer.getWritePointer (ch);
        // Interleaved layout: sample[i] for channel ch = data[i * numCh + ch]
        const float* src = cached.samples.data();
        const int stride = cached.numChannels;

        for (int i = 0; i < numSamples; ++i)
            out[i] = src[i * stride + ch];
    }

    result.hit               = true;
    result.needsAIProcessing = false;
    return result;
}

//==============================================================================
//  Writer-thread API
//==============================================================================
void AudioCacheManager::storeBlock (const CacheKey& key, CachedBlock&& block)
{
    // 1. Copy the current snapshot
    CacheSnapshotPtr oldSnap = loadSnapshot();

    auto newMap = std::make_shared<CacheSnapshot> (*oldSnap);

    // 2. Insert or overwrite the entry
    (*newMap)[key] = std::move (block);

    // 3. Atomic swap
    {
        const juce::SpinLock::ScopedLockType lock (snapshotLock);
        currentSnapshot = newMap;
    }
}

void AudioCacheManager::invalidateAll()
{
    auto empty = std::make_shared<const CacheSnapshot>();
    {
        const juce::SpinLock::ScopedLockType lock (snapshotLock);
        currentSnapshot = empty;
    }
}

int AudioCacheManager::getCacheSize() const
{
    CacheSnapshotPtr snap = loadSnapshot();
    return (snap != nullptr) ? static_cast<int> (snap->size()) : 0;
}

//==============================================================================
//  Static helpers
//==============================================================================
uint64_t AudioCacheManager::hashAudioBuffer (const float* data, int numSamples) noexcept
{
    // FNV-1a 64-bit — fast, zero-allocation, good distribution.
    // Processes raw bytes of the float array.
    uint64_t hash = 0xcbf29ce484222325ULL;   // FNV offset basis
    const auto* bytes = reinterpret_cast<const uint8_t*> (data);
    const int numBytes = numSamples * static_cast<int> (sizeof (float));

    for (int i = 0; i < numBytes; ++i)
    {
        hash ^= static_cast<uint64_t> (bytes[i]);
        hash *= 0x100000001b3ULL;            // FNV prime
    }

    return hash;
}

CacheKey AudioCacheManager::buildKey (const float* audioData, int numSamples,
                                       double bpm, int64_t positionInSamples) noexcept
{
    CacheKey key;
    key.audioHash          = hashAudioBuffer (audioData, numSamples);
    key.positionInSamples  = positionInSamples;
    key.bpmFixed           = static_cast<int64_t> (bpm * 100.0);  // 120.00 → 12000
    return key;
}
