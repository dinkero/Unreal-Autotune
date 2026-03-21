/*
  ==============================================================================

    IPCConnector.h
    Unreal Autotune — Asynchronous Audio IPC via ZeroMQ (Section 2C)

    Aggregates small audio blocks from the real-time thread into
    render-sized packets using a lock-free FIFO, then sends them
    to the Python AI backend via ZeroMQ REQ/REP on a worker thread.

  ==============================================================================
*/

#pragma once

// Define UNREAL_USE_ZMQ=1 in your build to enable ZeroMQ IPC.
// When disabled, sendToPython() is a no-op and the plugin loads
// without requiring libzmq.dll.
#ifndef UNREAL_USE_ZMQ
  #define UNREAL_USE_ZMQ 0
#endif

#include <JuceHeader.h>
#include "AudioCacheManager.h"
#include <vector>
#include <atomic>
#include <memory>

#if UNREAL_USE_ZMQ
// Forward-declare ZMQ types to avoid exposing zmq.hpp in the header.
namespace zmq { class context_t; class socket_t; }
#endif

//==============================================================================
struct RenderRequest
{
    CacheKey cacheKey;
    int      numChannels = 0;
    int      numSamples  = 0;
};

//==============================================================================
class IPCConnector : public juce::Thread
{
public:
    explicit IPCConnector (AudioCacheManager& cache, int packetSize = 4096);
    ~IPCConnector() override;

    //==============================================================================
    void prepare (double sampleRate, int maxBlockSize, int numChannels);
    void release();

    //==============================================================================
    /** Push a block from processBlock — 100% RT-safe (lock-free FIFO). */
    void pushBlock (const juce::AudioBuffer<float>& buffer, const CacheKey& key);

    int getPendingPackets() const noexcept
    {
        return pendingPackets.load (std::memory_order_relaxed);
    }

    /** Returns true if the ZMQ connection to Python is alive. */
    bool isBackendConnected() const noexcept
    {
        return backendConnected.load (std::memory_order_relaxed);
    }

private:
    void run() override;

    /** Send a render packet to Python via ZeroMQ and receive the result.
        Called from the worker thread only.  Thread-safe but NOT RT-safe. */
    void sendToPython (const juce::AudioBuffer<float>& packetData,
                       const CacheKey& key);

    //==============================================================================
    AudioCacheManager& cacheManager;
    double sampleRate   = 44100.0;
    int    packetSize   = 4096;
    int    channelCount = 2;

    // ---- ZeroMQ context and socket (owned by worker thread) ----
#if UNREAL_USE_ZMQ
    std::unique_ptr<zmq::context_t> zmqContext;
    std::unique_ptr<zmq::socket_t>  zmqSocket;
#endif
    std::atomic<bool>               backendConnected { false };

    // ---- Lock-free ring buffer (audio thread → worker) ----
    juce::AbstractFifo fifo { 1 };
    std::vector<float>  fifoBuffer;
    int                 fifoCapacity = 0;

    static constexpr int MAX_PENDING_REQUESTS = 64;
    juce::AbstractFifo  metaFifo { MAX_PENDING_REQUESTS };
    RenderRequest       metaRing[MAX_PENDING_REQUESTS];

    int accumulatedSamples = 0;
    CacheKey currentPacketKey;
    std::atomic<int> pendingPackets { 0 };

    juce::AudioBuffer<float> workerPacket;

    JUCE_DECLARE_NON_COPYABLE_WITH_LEAK_DETECTOR (IPCConnector)
};
