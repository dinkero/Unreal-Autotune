/*
  ==============================================================================

    IPCConnector.h
    Unreal Autotune — Asynchronous Audio IPC (Section 2C)

    Aggregates small audio blocks from the real-time thread into
    render-sized packets using a lock-free FIFO, then hands them
    to a background worker thread for dispatch to the Python AI backend.

    Thread model:
      ┌─────────────────────┐         ┌──────────────────────┐
      │   Audio Thread       │         │   Worker Thread       │
      │                      │         │   (juce::Thread)      │
      │  pushBlock()         │──FIFO──→│  run() loop           │
      │   (lock-free write)  │ notify  │   dequeue packet      │
      │                      │         │   sendToPython()      │
      │                      │         │   cacheManager.store()│
      └─────────────────────┘         └──────────────────────┘

    pushBlock() is 100% RT-safe: uses juce::AbstractFifo for lock-free
    circular buffer writes.  Zero allocations, zero locks.

  ==============================================================================
*/

#pragma once

#include <JuceHeader.h>
#include "AudioCacheManager.h"
#include <vector>
#include <atomic>

//==============================================================================
/**
    Metadata for a render request — travels alongside the audio through FIFO.
*/
struct RenderRequest
{
    CacheKey cacheKey;          // for storing the result back in cache
    int      numChannels = 0;
    int      numSamples  = 0;  // per channel, in the assembled packet
};

//==============================================================================
class IPCConnector : public juce::Thread
{
public:
    //==============================================================================
    /** @param cache          Reference to the global AudioCacheManager.
        @param packetSize     Samples per render packet (e.g. 4096).
                              Small blocks are aggregated until this size. */
    explicit IPCConnector (AudioCacheManager& cache, int packetSize = 4096);
    ~IPCConnector() override;

    //==============================================================================
    /** Pre-allocate all buffers.  Call from prepareToPlay. */
    void prepare (double sampleRate, int maxBlockSize, int numChannels);

    /** Release resources.  Call from releaseResources. */
    void release();

    //==============================================================================
    /** Push a block of audio that needs AI processing.
        Called from processBlock — must be 100% RT-safe.

        Writes samples into the lock-free ring buffer.  When enough
        samples have been accumulated to form a full packet, the
        worker thread is notified.

        @param buffer    Raw input audio
        @param key       CacheKey for this block (built from hash + position + BPM)
    */
    void pushBlock (const juce::AudioBuffer<float>& buffer, const CacheKey& key);

    //==============================================================================
    /** Returns how many packets are currently queued (approximate). */
    int getPendingPackets() const noexcept
    {
        return pendingPackets.load (std::memory_order_relaxed);
    }

private:
    //==============================================================================
    // Worker thread entry point
    void run() override;

    /** Placeholder for actual IPC transfer.
        In production: ZeroMQ send / mmap write.
        For now: logs and returns immediately. */
    void sendToPython (const juce::AudioBuffer<float>& packetData,
                       const CacheKey& key);

    //==============================================================================
    AudioCacheManager& cacheManager;
    double sampleRate   = 44100.0;
    int    packetSize   = 4096;    // samples per render packet
    int    channelCount = 2;

    // ---- Lock-free ring buffer (audio → worker) ----
    // Audio samples stored interleaved in a flat buffer.
    // juce::AbstractFifo manages the read/write positions lock-free.
    juce::AbstractFifo fifo { 1 };
    std::vector<float>  fifoBuffer;       // interleaved audio: [ch0, ch1, ch0, ch1, …]
    int                 fifoCapacity = 0; // total interleaved samples in fifoBuffer

    // ---- Metadata ring (parallel to audio FIFO) ----
    // One RenderRequest per packet.  Small fixed-size ring.
    static constexpr int MAX_PENDING_REQUESTS = 64;
    juce::AbstractFifo  metaFifo { MAX_PENDING_REQUESTS };
    RenderRequest       metaRing[MAX_PENDING_REQUESTS];

    // Accumulator: counts samples pushed since last packet boundary
    int accumulatedSamples = 0;
    CacheKey currentPacketKey;   // key of the first block in current packet

    std::atomic<int> pendingPackets { 0 };

    // ---- Worker-side packet buffer (pre-allocated) ----
    juce::AudioBuffer<float> workerPacket;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IPCConnector)
};
