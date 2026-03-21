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
    stopThread (2000);   // wait up to 2 s for clean shutdown
}

//==============================================================================
void IPCConnector::prepare (double sr, int maxBlockSize, int numCh)
{
    sampleRate   = sr;
    channelCount = numCh;

    // ---- Size the interleaved FIFO to hold several render packets ----
    // Capacity = 4 full packets × numCh × packetSize (interleaved samples)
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

    // Start the worker thread (low priority so it doesn't steal RT time)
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
//
//  Writes the block's interleaved samples into the lock-free FIFO.
//  Tracks accumulated count; when a full packet is ready, pushes
//  metadata and notifies the worker thread.
//
//  100% RT-safe: AbstractFifo uses only atomic operations.
//==============================================================================
void IPCConnector::pushBlock (const juce::AudioBuffer<float>& buffer,
                               const CacheKey& key)
{
    if (fifoCapacity <= 0)
        return;   // not prepared yet

    const int n   = buffer.getNumSamples();
    const int nCh = juce::jmin (buffer.getNumChannels(), channelCount);

    // How many interleaved samples to write
    const int interleaved = n * nCh;

    // Check there is room in the FIFO
    if (fifo.getFreeSpace() < interleaved)
        return;   // overrun protection — drop this block rather than block RT

    // Grab the first block's key as the packet key
    if (accumulatedSamples == 0)
        currentPacketKey = key;

    // Write interleaved into FIFO
    int start1, size1, start2, size2;
    fifo.prepareToWrite (interleaved, start1, size1, start2, size2);

    // Fill region 1
    for (int i = 0; i < size1; )
    {
        int sample = (start1 + i) / nCh;
        int ch     = (start1 + i) % nCh;
        fifoBuffer[static_cast<size_t> (start1 + i)] =
            (ch < buffer.getNumChannels()) ? buffer.getReadPointer (ch)[sample] : 0.0f;
        ++i;
    }
    // Fill region 2
    for (int i = 0; i < size2; )
    {
        int sample = (start2 + i) / nCh;
        int ch     = (start2 + i) % nCh;
        fifoBuffer[static_cast<size_t> (start2 + i)] =
            (ch < buffer.getNumChannels()) ? buffer.getReadPointer (ch)[sample] : 0.0f;
        ++i;
    }

    fifo.finishedWrite (interleaved);
    accumulatedSamples += n;

    // ---- Check if a full packet is ready ----
    if (accumulatedSamples >= packetSize)
    {
        // Push metadata
        int ms1, ms2;
        if (metaFifo.getFreeSpace() >= 1)
        {
            metaFifo.prepareToWrite (1, ms1, ms2);
            metaRing[ms1].cacheKey    = currentPacketKey;
            metaRing[ms1].numChannels = nCh;
            metaRing[ms1].numSamples  = packetSize;
            metaFifo.finishedWrite (1);

            pendingPackets.fetch_add (1, std::memory_order_release);
            notify();  // wake the worker thread
        }

        accumulatedSamples -= packetSize;   // keep remainder for next packet
    }
}

//==============================================================================
//  Worker thread — run()
//  Wakes when notify() is called, drains available packets.
//==============================================================================
void IPCConnector::run()
{
    while (!threadShouldExit())
    {
        wait (500);   // sleep up to 500 ms; woken early by notify()

        while (metaFifo.getNumReady() > 0 && !threadShouldExit())
        {
            // ---- Dequeue metadata ----
            int ms1, ms2;
            metaFifo.prepareToRead (1, ms1, ms2);
            const RenderRequest req = metaRing[ms1];
            metaFifo.finishedRead (1);

            const int interleaved = req.numChannels * req.numSamples;

            // ---- Dequeue audio samples from FIFO ----
            if (fifo.getNumReady() < interleaved)
            {
                // Not enough samples yet — this shouldn't happen if sizes match,
                // but handle gracefully
                continue;
            }

            int fs1, fsize1, fs2, fsize2;
            fifo.prepareToRead (interleaved, fs1, fsize1, fs2, fsize2);

            // Copy into workerPacket (de-interleave)
            auto deinterleave = [&] (int fifoStart, int count)
            {
                for (int i = 0; i < count; ++i)
                {
                    int idx    = fifoStart + i;
                    int sample = i / req.numChannels;
                    int ch     = i % req.numChannels;
                    if (sample < workerPacket.getNumSamples() && ch < workerPacket.getNumChannels())
                        workerPacket.getWritePointer (ch)[sample] = fifoBuffer[static_cast<size_t> (idx)];
                }
            };

            deinterleave (fs1, fsize1);
            deinterleave (fs2, fsize2);

            fifo.finishedRead (interleaved);

            pendingPackets.fetch_sub (1, std::memory_order_release);

            // ---- Dispatch to Python backend ----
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
    // Step A: Serialise packetData into a shared memory buffer or ZMQ message.
    //
    // Step B: Send CacheKey (hash, position, bpm) as metadata header.
    //
    // Step C: Python backend receives the packet, runs AI inference,
    //         serialises the result and sends it back.
    //
    // Step D: On receiving the result:
    //         CachedBlock result;
    //         result.numChannels = packetData.getNumChannels();
    //         result.numSamples  = packetData.getNumSamples();
    //         result.samples = <deserialised rendered audio>;
    //         cacheManager.storeBlock (key, std::move (result));
    //
    // For now, this method is a no-op.
    // When implemented, it will store the AI output back into the cache,
    // so the next playback of this fragment hits PATH B (0ms latency).

    DBG ("IPCConnector: sendToPython() called — TODO: implement ZeroMQ/mmap transfer");
}
