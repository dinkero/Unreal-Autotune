/*
  ==============================================================================

    IPCConnector.cpp
    Unreal Autotune — ZeroMQ IPC Implementation

  ==============================================================================
*/

#include "IPCConnector.h"
#include <zmq.hpp>
#include <string>
#include <sstream>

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

    // Close ZMQ socket and context
    zmqSocket.reset();
    zmqContext.reset();
}

//==============================================================================
void IPCConnector::prepare (double sr, int /*maxBlockSize*/, int numCh)
{
    sampleRate   = sr;
    channelCount = numCh;

    // Size the interleaved FIFO
    const int interleavedCapacity = 4 * channelCount * packetSize;
    fifoCapacity = interleavedCapacity;

    fifoBuffer.assign (static_cast<size_t> (fifoCapacity), 0.0f);
    fifo.setTotalSize (fifoCapacity);
    fifo.reset();

    metaFifo.setTotalSize (MAX_PENDING_REQUESTS);
    metaFifo.reset();

    accumulatedSamples = 0;
    pendingPackets.store (0, std::memory_order_release);

    workerPacket.setSize (channelCount, packetSize, false, true, false);

    // ---- Initialize ZeroMQ ----
    try
    {
        zmqContext = std::make_unique<zmq::context_t> (1);
        zmqSocket = std::make_unique<zmq::socket_t> (*zmqContext, zmq::socket_type::req);

        // Set receive timeout to 3000 ms — prevents hanging if Python crashes
        zmqSocket->set (zmq::sockopt::rcvtimeo, 3000);

        // Set send timeout to 1000 ms
        zmqSocket->set (zmq::sockopt::sndtimeo, 1000);

        // Set linger to 0 — don't wait on close
        zmqSocket->set (zmq::sockopt::linger, 0);

        zmqSocket->connect ("tcp://127.0.0.1:5555");

        backendConnected.store (true, std::memory_order_release);
        DBG ("IPCConnector: ZMQ connected to tcp://127.0.0.1:5555");
    }
    catch (const zmq::error_t& e)
    {
        DBG ("IPCConnector: ZMQ init failed — " + juce::String (e.what()));
        backendConnected.store (false, std::memory_order_release);
        zmqSocket.reset();
        zmqContext.reset();
    }

    if (!isThreadRunning())
        startThread (juce::Thread::Priority::low);
}

void IPCConnector::release()
{
    stopThread (2000);

    zmqSocket.reset();
    zmqContext.reset();
    backendConnected.store (false, std::memory_order_release);

    fifoBuffer.clear();
}

//==============================================================================
//  pushBlock — audio thread (lock-free)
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
        return;

    if (accumulatedSamples == 0)
        currentPacketKey = key;

    {
        auto scope = fifo.write (interleaved);

        for (int i = 0; i < scope.blockSize1; ++i)
        {
            int sampleIdx = i / nCh;
            int ch        = i % nCh;
            fifoBuffer[static_cast<size_t> (scope.startIndex1 + i)] =
                (ch < buffer.getNumChannels() && sampleIdx < n)
                    ? buffer.getReadPointer (ch)[sampleIdx] : 0.0f;
        }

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
//  Worker thread
//==============================================================================
void IPCConnector::run()
{
    while (!threadShouldExit())
    {
        wait (500);

        while (metaFifo.getNumReady() > 0 && !threadShouldExit())
        {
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

            {
                auto audioScope = fifo.read (interleaved);

                for (int i = 0; i < audioScope.blockSize1; ++i)
                {
                    int sampleIdx = i / req.numChannels;
                    int ch        = i % req.numChannels;
                    if (sampleIdx < workerPacket.getNumSamples() && ch < workerPacket.getNumChannels())
                        workerPacket.getWritePointer (ch)[sampleIdx] =
                            fifoBuffer[static_cast<size_t> (audioScope.startIndex1 + i)];
                }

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
//  sendToPython — ZeroMQ REQ/REP multipart message
//
//  Part 1: Metadata string   "hash|position|bpm|channels|samples"
//  Part 2: Raw float bytes   (numChannels × numSamples × sizeof(float))
//
//  Response: Raw float bytes (same size) — rendered audio from Python.
//==============================================================================
void IPCConnector::sendToPython (const juce::AudioBuffer<float>& packetData,
                                  const CacheKey& key)
{
    if (zmqSocket == nullptr)
        return;

    const int nCh      = packetData.getNumChannels();
    const int nSamples = packetData.getNumSamples();
    const int totalFloats = nCh * nSamples;

    try
    {
        // ---- Part 1: Metadata ----
        std::ostringstream meta;
        meta << key.audioHash << "|"
             << key.positionInSamples << "|"
             << key.bpmFixed << "|"
             << nCh << "|"
             << nSamples;

        std::string metaStr = meta.str();
        zmq::message_t metaMsg (metaStr.data(), metaStr.size());

        // ---- Part 2: Raw audio bytes (interleaved: ch0_s0, ch1_s0, ch0_s1, …) ----
        std::vector<float> interleaved (static_cast<size_t> (totalFloats));
        for (int i = 0; i < nSamples; ++i)
        {
            for (int ch = 0; ch < nCh; ++ch)
                interleaved[static_cast<size_t> (i * nCh + ch)] = packetData.getReadPointer (ch)[i];
        }

        zmq::message_t audioMsg (interleaved.data(),
                                  static_cast<size_t> (totalFloats) * sizeof (float));

        // ---- Send multipart (metadata + audio) ----
        zmqSocket->send (metaMsg, zmq::send_flags::sndmore);
        zmqSocket->send (audioMsg, zmq::send_flags::none);

        // ---- Receive response (rendered audio bytes) ----
        zmq::message_t reply;
        auto recvResult = zmqSocket->recv (reply, zmq::recv_flags::none);

        if (!recvResult.has_value() || reply.size() == 0)
        {
            DBG ("IPCConnector: No response from Python (timeout?)");
            backendConnected.store (false, std::memory_order_release);
            return;
        }

        backendConnected.store (true, std::memory_order_release);

        // ---- Reconstruct CachedBlock from response ----
        const auto* responseData = static_cast<const float*> (reply.data());
        const int responseFloats = static_cast<int> (reply.size() / sizeof (float));

        if (responseFloats < totalFloats)
        {
            DBG ("IPCConnector: Response too small (" + juce::String (responseFloats)
                 + " floats, expected " + juce::String (totalFloats) + ")");
            return;
        }

        CachedBlock result;
        result.numChannels = nCh;
        result.numSamples  = nSamples;
        result.samples.assign (responseData, responseData + totalFloats);

        // ---- Store in cache (thread-safe, not RT) ----
        cacheManager.storeBlock (key, std::move (result));

        DBG ("IPCConnector: Block rendered and cached — hash="
             + juce::String (static_cast<int64_t> (key.audioHash))
             + " pos=" + juce::String (key.positionInSamples));
    }
    catch (const zmq::error_t& e)
    {
        DBG ("IPCConnector: ZMQ error - " + juce::String (e.what()));
        backendConnected.store (false, std::memory_order_release);
    }
}
