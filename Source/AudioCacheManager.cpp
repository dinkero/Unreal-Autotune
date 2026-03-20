/*
  ==============================================================================

    AudioCacheManager.cpp
    Unreal Autotune

  ==============================================================================
*/

#include "AudioCacheManager.h"

//==============================================================================
AudioCacheManager::AudioCacheManager()  {}
AudioCacheManager::~AudioCacheManager() {}

//==============================================================================
bool AudioCacheManager::lookupBlock (const CacheKey& key,
                                      const CachedBlock*& outputBlock) const
{
    // Step 1: direct map lookup (NOT lock-free — will be upgraded).
    // In production, this will use a double-buffered snapshot pointer.
    auto it = cache.find (key);
    if (it != cache.end())
    {
        outputBlock = &(it->second);
        return true;
    }
    outputBlock = nullptr;
    return false;
}

void AudioCacheManager::storeBlock (const CacheKey& key, CachedBlock&& block)
{
    // Called from background thread only.
    cache[key] = std::move (block);
    cacheValid.store (true, std::memory_order_release);
}

void AudioCacheManager::invalidateAll()
{
    cache.clear();
    cacheValid.store (false, std::memory_order_release);
}

int AudioCacheManager::getCacheSize() const
{
    return static_cast<int> (cache.size());
}

//==============================================================================
uint64_t AudioCacheManager::hashAudioBuffer (const float* data, int numSamples)
{
    // FNV-1a 64-bit hash — fast, good distribution.
    // Will be replaced with xxHash in production.
    uint64_t hash = 0xcbf29ce484222325ULL;  // FNV offset basis
    const uint8_t* bytes = reinterpret_cast<const uint8_t*> (data);
    const int numBytes = numSamples * static_cast<int> (sizeof (float));

    for (int i = 0; i < numBytes; ++i)
    {
        hash ^= static_cast<uint64_t> (bytes[i]);
        hash *= 0x100000001b3ULL;  // FNV prime
    }

    return hash;
}

CacheKey AudioCacheManager::buildKey (const float* audioData, int numSamples,
                                       double bpm, int64_t positionInSamples)
{
    CacheKey key;
    key.audioHash          = hashAudioBuffer (audioData, numSamples);
    key.bpm                = bpm;
    key.positionInSamples  = positionInSamples;
    return key;
}
