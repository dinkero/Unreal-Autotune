#!/usr/bin/env python3
"""
Unreal Autotune — Python AI Backend Server (Test Version)

ZeroMQ REP server that receives audio packets from the C++ plugin,
applies a test DSP effect, and sends the processed audio back.

Protocol:
    Request (multipart):
        Part 1: Metadata string  "hash|position|bpm|channels|samples"
        Part 2: Raw float32 bytes (interleaved: ch0_s0, ch1_s0, ch0_s1, ...)

    Response:
        Raw float32 bytes (same interleaved layout, same size)

Usage:
    pip install pyzmq numpy
    python backend_server.py
"""

import zmq
import numpy as np
import sys
import time


def apply_test_dsp(audio: np.ndarray, channels: int, samples: int) -> np.ndarray:
    """
    Test DSP effect — proves the C++ → Python → C++ pipeline works.

    Instead of AI model: applies a brutal distortion (hard clip + gain)
    so it's immediately obvious when listening that the audio went
    through Python and came back.

    In production, this will be replaced with:
      - FCPE pitch extraction
      - Flow-Matching / CosyVoice zero-shot voice conversion
      - Timbre blending with speaker embedding
    """
    # Reshape to (samples, channels)
    audio_2d = audio.reshape(samples, channels)

    # --- Test effect: hard-clip distortion ---
    gain = 8.0
    audio_2d = np.clip(audio_2d * gain, -1.0, 1.0)

    # Mix: 50% distorted + 50% reversed (so it's clearly audible)
    reversed_audio = np.flip(audio_2d, axis=0).copy()
    audio_2d = 0.5 * audio_2d + 0.5 * reversed_audio

    # Normalize to prevent clipping
    peak = np.max(np.abs(audio_2d))
    if peak > 0.01:
        audio_2d = audio_2d / peak * 0.95

    return audio_2d.flatten()


def main():
    context = zmq.Context()
    socket = context.socket(zmq.REP)
    socket.bind("tcp://127.0.0.1:5555")

    print("=" * 50)
    print("  Unreal Autotune — Python Backend Server")
    print("  Listening on tcp://127.0.0.1:5555")
    print("  Press Ctrl+C to stop")
    print("=" * 50)
    print()

    packet_count = 0

    try:
        while True:
            # Receive multipart message
            parts = socket.recv_multipart()

            if len(parts) < 2:
                print(f"[WARN] Received {len(parts)} parts, expected 2. Sending empty reply.")
                socket.send(b"")
                continue

            # Parse metadata
            meta_str = parts[0].decode("utf-8")
            audio_bytes = parts[1]

            try:
                meta_parts = meta_str.split("|")
                audio_hash = int(meta_parts[0])
                position   = int(meta_parts[1])
                bpm_fixed  = int(meta_parts[2])
                channels   = int(meta_parts[3])
                samples    = int(meta_parts[4])
            except (IndexError, ValueError) as e:
                print(f"[ERROR] Bad metadata: {meta_str} — {e}")
                socket.send(b"")
                continue

            # Convert raw bytes to numpy float32 array
            audio = np.frombuffer(audio_bytes, dtype=np.float32).copy()
            expected_floats = channels * samples

            if len(audio) < expected_floats:
                print(f"[ERROR] Audio too short: {len(audio)} floats, expected {expected_floats}")
                socket.send(b"")
                continue

            audio = audio[:expected_floats]

            packet_count += 1
            bpm = bpm_fixed / 100.0

            if packet_count % 10 == 1:  # Log every 10th packet
                print(f"[{packet_count:>5}] hash={audio_hash:>20} pos={position:>10} "
                      f"bpm={bpm:.1f} ch={channels} samples={samples} "
                      f"rms={np.sqrt(np.mean(audio**2)):.4f}")

            # --- Apply test DSP ---
            t0 = time.perf_counter()
            processed = apply_test_dsp(audio, channels, samples)
            dt = (time.perf_counter() - t0) * 1000

            if packet_count % 10 == 1:
                print(f"        └─ Processed in {dt:.1f} ms")

            # Send processed audio back as raw float32 bytes
            socket.send(processed.astype(np.float32).tobytes())

    except KeyboardInterrupt:
        print(f"\nShutting down after {packet_count} packets.")
    finally:
        socket.close()
        context.term()


if __name__ == "__main__":
    main()
