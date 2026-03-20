/*
  ==============================================================================

    AudioCacheManager.h
    Unreal Autotune — Zero-Latency Playback Engine (Section 2B)

    Manages a cache of AI-rendered audio blocks keyed by:
      [Hash_Raw_Audio + Current_BPM + Relative_Position]

    During playback, processBlock checks this cache first.
    If a hit is found, AI processing is completely bypassed.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <unordered_map>
#include <vector>
#include <atomic>

//==============================================================================
/**
    Triple cache key: combines audio content hash, BPM, and playhead position.
*/
struct CacheKey
{
    uint64_t audioHash = 0;       // xxHash of raw audio block
    double   bpm       = 120.0;   // current DAW tempo
    int64_t  positionInSamples = 0; // absolute playhead position

    bool operator== (const CacheKey& other) const noexcept
    {
        return audioHash == other.audioHash
            && std::abs (bpm - other.bpm) < 0.01
            && positionInSamples == other.positionInSamples;
    }
};

struct CacheKeyHash
{
    std::size_t operator() (const CacheKey& k) const noexcept
    {
        // Simple hash combine
        std::size_t h = std::hash<uint64_t>{} (k.audioHash);
        h ^= std::hash<int64_t>{} (static_cast<int64_t> (k.bpm * 100.0)) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int64_t>{} (k.positionInSamples) + 0x9e3779b9 + (h << 6) + (h >> 2);
        return h;
    }
};

//==============================================================================
/**
    Cached audio block — rendered output from the AI backend.
*/
struct CachedBlock
{
    std::vector<float> samples;   // rendered audio data (mono or stereo interleaved)
    int numChannels = 0;
    int numSamples  = 0;
};

//==============================================================================
/**
    AudioCacheManager — manages the rendered audio cache.

    NOT real-time safe itself (uses std::unordered_map).
    Cache lookups from processBlock use a lock-free read path via
    double-buffered pointers swapped on the message thread.

    For Step 1, this is a skeleton — full implementation with
    lock-free read path and memory-mapped disk persistence comes later.
*/
class AudioCacheManager
{
public:
    AudioCacheManager();
    ~AudioCacheManager();

    //==============================================================================
    /** Check if a rendered block exists for this key.
        Called from processBlock — must be fast, but Step 1 uses a simple lookup.
        Returns true if cache hit; fills outputBlock pointer. */
    bool lookupBlock (const CacheKey& key, const CachedBlock*& outputBlock) const;

    /** Store a rendered block in the cache.
        Called from the background thread (NOT audio thread). */
    void storeBlock (const CacheKey& key, CachedBlock&& block);

    /** Invalidate all cached blocks (e.g. after major parameter change). */
    void invalidateAll();

    /** Get cache size for diagnostics. */
    int getCacheSize() const;

    //==============================================================================
    /** Compute a fast hash of an audio buffer for cache keying.
        Uses a simple FNV-1a-style hash — xxHash integration comes in later step. */
    static uint64_t hashAudioBuffer (const float* data, int numSamples);

    /** Build a CacheKey from current playback state. */
    static CacheKey buildKey (const float* audioData, int numSamples,
                              double bpm, int64_t positionInSamples);

private:
    //==============================================================================
    // Step 1: simple map (upgraded to lock-free double buffer in later step)
    std::unordered_map<CacheKey, CachedBlock, CacheKeyHash> cache;

    // Flag: true when cache has been invalidated and pending re-render
    std::atomic<bool> cacheValid { false };

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioCacheManager)
};
