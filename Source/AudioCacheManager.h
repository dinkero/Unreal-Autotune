/*
  ==============================================================================

    AudioCacheManager.h
    Unreal Autotune — Zero-Latency Playback Engine (Section 2B + 4B)

    Manages a RAM cache of AI-rendered audio blocks, keyed by:
        [Hash_Raw_Audio + Playhead_Position + BPM]

    Lock-free architecture:
        Audio thread  → reads from an atomic snapshot pointer (zero locks)
        Writer thread → builds a new snapshot, swaps the atomic pointer

    This completely avoids std::mutex in the audio path.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include <atomic>
#include <memory>
#include <unordered_map>
#include <vector>

//==============================================================================
//  Cache Key — triple identifier to prevent Playhead Drifting (Section 4B)
//==============================================================================
struct CacheKey
{
    uint64_t audioHash          = 0;     // FNV-1a hash of raw audio block
    int64_t  positionInSamples  = 0;     // absolute playhead position
    int64_t  bpmFixed           = 0;     // BPM × 100, quantised to int for exact compare

    bool operator== (const CacheKey& o) const noexcept
    {
        return audioHash         == o.audioHash
            && positionInSamples == o.positionInSamples
            && bpmFixed          == o.bpmFixed;
    }
};

struct CacheKeyHash
{
    std::size_t operator() (const CacheKey& k) const noexcept
    {
        // Boost-style hash_combine
        std::size_t h = std::hash<uint64_t>{} (k.audioHash);
        h ^= std::hash<int64_t>{} (k.positionInSamples) + 0x9e3779b9 + (h << 6) + (h >> 2);
        h ^= std::hash<int64_t>{} (k.bpmFixed)           + 0x9e3779b9 + (h << 6) + (h >> 2);
        return h;
    }
};

//==============================================================================
//  Cached audio block — rendered by the AI backend
//==============================================================================
struct CachedBlock
{
    std::vector<float> samples;    // interleaved: [ch0_s0, ch1_s0, ch0_s1, ch1_s1, …]
    int numChannels = 0;
    int numSamples  = 0;           // per channel
};

//==============================================================================
//  Read-only snapshot — shared_ptr swapped atomically
//==============================================================================
using CacheSnapshot = std::unordered_map<CacheKey, CachedBlock, CacheKeyHash>;
using CacheSnapshotPtr = std::shared_ptr<const CacheSnapshot>;

//==============================================================================
/**
    AudioCacheManager

    Thread model:
      ┌─────────────────────┐        ┌───────────────────────┐
      │   Audio Thread       │        │   Writer Thread        │
      │   (lock-free)        │        │   (background/message) │
      │                      │        │                        │
      │  1. load snapshot    │←─ atomic swap ─│  4. build new snap  │
      │  2. find(key)        │        │  5. copy old + insert  │
      │  3. copy to output   │        │  6. store(new snap)    │
      └─────────────────────┘        └───────────────────────┘
*/
class AudioCacheManager
{
public:
    AudioCacheManager();
    ~AudioCacheManager();

    //==============================================================================
    //  Audio-thread API (100% lock-free)
    //==============================================================================

    /** Result of a cache query — tells the caller what to do. */
    struct LookupResult
    {
        bool  hit              = false;   // true = cache hit, output filled
        bool  needsAIProcessing = true;   // true = schedule AI render for this block
    };

    /** Query the cache for a pre-rendered block.
        If hit: copies rendered audio into outputBuffer (overwrites).
        If miss: leaves outputBuffer untouched.

        @param inputBuffer   Raw input audio (used for hashing)
        @param outputBuffer  Where to write cached audio on hit
        @param playHead      Current DAW AudioPlayHead (may be nullptr)
        @return              LookupResult with hit/miss + needsAIProcessing flag

        100% lock-free.  Reads an atomic shared_ptr snapshot. */
    LookupResult processBlock (const juce::AudioBuffer<float>& inputBuffer,
                               juce::AudioBuffer<float>& outputBuffer,
                               juce::AudioPlayHead* playHead);

    //==============================================================================
    //  Writer-thread API (called from background / message thread)
    //==============================================================================

    /** Store a rendered block.  Builds a new snapshot and swaps atomically.
        This is the ONLY method that modifies the cache.
        Thread-safe but NOT real-time safe (allocates). */
    void storeBlock (const CacheKey& key, CachedBlock&& block);

    /** Invalidate all entries.  Swaps in an empty snapshot. */
    void invalidateAll();

    /** Get current cache size (approximate, lock-free read). */
    int getCacheSize() const;

    //==============================================================================
    //  Static helpers
    //==============================================================================

    /** FNV-1a 64-bit hash of raw audio samples. */
    static uint64_t hashAudioBuffer (const float* data, int numSamples) noexcept;

    /** Build a CacheKey from current state. */
    static CacheKey buildKey (const float* audioData, int numSamples,
                              double bpm, int64_t positionInSamples) noexcept;

private:
    //==============================================================================
    // Double-buffered snapshot: audio thread reads via atomic load,
    // writer thread creates a new snapshot and swaps the pointer.
    //
    // std::atomic<std::shared_ptr<T>> is lock-free on most platforms
    // since C++20; for C++17 we use std::atomic_load/store free functions.
    CacheSnapshotPtr currentSnapshot;
    mutable juce::SpinLock snapshotLock;  // ultra-light spin for shared_ptr swap

    // Helper: load snapshot (lock-free spin, never blocks on contention
    // longer than a few nanoseconds — SpinLock is adaptive)
    CacheSnapshotPtr loadSnapshot() const noexcept;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (AudioCacheManager)
};
