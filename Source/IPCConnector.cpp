/*
  ==============================================================================

    IPCConnector.cpp
    Unreal Autotune — Asynchronous Audio IPC

  ==============================================================================
*/

#include "IPCConnector.h"

//==============================================================================
IPCConnector::IPCConnector (AudioCacheManager& cache, int pktSize)
    : juce::Thread ("UnrealAutotune_IPC"),
      cacheManager (cache),
      packetSize (pktSize)
{
}

IPCConnector::~IPCConnector()
{
    stopThread (2000);
}

//==============================================================================
void IPCConnector::prepare (double sr, int /*maxBlockSize*/, int numCh)
{
    sampleRate   = sr;
    channelCount = numCh;

    // Size the interleaved FIFO to hold several render packets
    const int interleavedCapacity = 4 * channelCount * packetSize;
    fifoCapacity = interleavedCapacity;

    fifoBuffer.assign (static_cast<size_t> (fifoCapacity), 0.0f);
    fifo.setTotalSize (fifoCapacity);
    fifo.reset();

    // Reset metadata ring
    metaFifo.setTotalSize (MAX_PENDING_REQUESTS);
    metaFifo.reset();

    accumulatedSamples = 0;
    pendingPackets.store (0, std::memory_order_release);

    // Worker-side packet buffer
    workerPacket.setSize (channelCount, packetSize, false, true, false);

    if (!isThreadRunning())
        startThread (juce::Thread::Priority::low);
}

void IPCConnector::release()
{
    stopThread (2000);
    fifoBuffer.clear();
}

//==============================================================================
//  pushBlock — called from processBlock (audio thread)
//  Uses JUCE 8 AbstractFifo ScopedWrite/ScopedRead API.
//==============================================================================
void IPCConnector::pushBlock (const juce::AudioBuffer<float>& buffer,
                               const CacheKey& key)
{
    if (fifoCapacity <= 0)
        return;

    const int n   = buffer.getNumSamples();
    const int nCh = juce::jmin (buffer.getNumChannels(), channelCount);
    const int interleaved = n * nCh;

    if (fifo.getFreeSpace() < interleaved)
        return;   // overrun — drop rather than block

    if (accumulatedSamples == 0)
        currentPacketKey = key;

    // Write interleaved samples into FIFO using JUCE 8 scoped API
    {
        auto scope = fifo.write (interleaved);

        // Write region 1
        for (int i = 0; i < scope.blockSize1; ++i)
        {
            int sampleIdx = i / nCh;
            int ch        = i % nCh;
            fifoBuffer[static_cast<size_t> (scope.startIndex1 + i)] =
                (ch < buffer.getNumChannels() && sampleIdx < n)
                    ? buffer.getReadPointer (ch)[sampleIdx] : 0.0f;
        }

        // Write region 2
        for (int i = 0; i < scope.blockSize2; ++i)
        {
            int sampleIdx = (scope.blockSize1 + i) / nCh;
            int ch        = (scope.blockSize1 + i) % nCh;
            fifoBuffer[static_cast<size_t> (scope.startIndex2 + i)] =
                (ch < buffer.getNumChannels() && sampleIdx < n)
                    ? buffer.getReadPointer (ch)[sampleIdx] : 0.0f;
        }
    }

    accumulatedSamples += n;

    // Check if a full packet is ready
    if (accumulatedSamples >= packetSize)
    {
        if (metaFifo.getFreeSpace() >= 1)
        {
            auto metaScope = metaFifo.write (1);
            if (metaScope.blockSize1 > 0)
            {
                metaRing[metaScope.startIndex1].cacheKey    = currentPacketKey;
                metaRing[metaScope.startIndex1].numChannels = nCh;
                metaRing[metaScope.startIndex1].numSamples  = packetSize;
            }

            pendingPackets.fetch_add (1, std::memory_order_release);
            notify();
        }

        accumulatedSamples -= packetSize;
    }
}

//==============================================================================
//  Worker thread — run()
//==============================================================================
void IPCConnector::run()
{
    while (!threadShouldExit())
    {
        wait (500);

        while (metaFifo.getNumReady() > 0 && !threadShouldExit())
        {
            // Dequeue metadata
            RenderRequest req;
            {
                auto metaScope = metaFifo.read (1);
                if (metaScope.blockSize1 > 0)
                    req = metaRing[metaScope.startIndex1];
                else
                    continue;
            }

            const int interleaved = req.numChannels * req.numSamples;

            if (fifo.getNumReady() < interleaved)
                continue;

            // Dequeue audio
            {
                auto audioScope = fifo.read (interleaved);

                // De-interleave region 1
                for (int i = 0; i < audioScope.blockSize1; ++i)
                {
                    int sampleIdx = i / req.numChannels;
                    int ch        = i % req.numChannels;
                    if (sampleIdx < workerPacket.getNumSamples() && ch < workerPacket.getNumChannels())
                        workerPacket.getWritePointer (ch)[sampleIdx] =
                            fifoBuffer[static_cast<size_t> (audioScope.startIndex1 + i)];
                }

                // De-interleave region 2
                for (int i = 0; i < audioScope.blockSize2; ++i)
                {
                    int globalIdx = audioScope.blockSize1 + i;
                    int sampleIdx = globalIdx / req.numChannels;
                    int ch        = globalIdx % req.numChannels;
                    if (sampleIdx < workerPacket.getNumSamples() && ch < workerPacket.getNumChannels())
                        workerPacket.getWritePointer (ch)[sampleIdx] =
                            fifoBuffer[static_cast<size_t> (audioScope.startIndex2 + i)];
                }
            }

            pendingPackets.fetch_sub (1, std::memory_order_release);

            sendToPython (workerPacket, req.cacheKey);
        }
    }
}

//==============================================================================
//  sendToPython — placeholder for real IPC
//==============================================================================
void IPCConnector::sendToPython (const juce::AudioBuffer<float>& packetData,
                                  const CacheKey& key)
{
    juce::ignoreUnused (packetData, key);

    // TODO: ZeroMQ / Mmap transfer
    //
    // Step A: Serialise packetData into shared memory or ZMQ message.
    // Step B: Send CacheKey as metadata header.
    // Step C: Python backend runs AI inference and returns rendered audio.
    // Step D: On receiving the result:
    //         CachedBlock result;
    //         result.numChannels = packetData.getNumChannels();
    //         result.numSamples  = packetData.getNumSamples();
    //         result.samples = <deserialised rendered audio>;
    //         cacheManager.storeBlock (key, std::move (result));

    DBG ("IPCConnector: sendToPython() — packet ready, TODO: ZeroMQ/mmap");
}
