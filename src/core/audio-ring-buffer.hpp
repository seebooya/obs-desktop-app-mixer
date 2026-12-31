#pragma once

#include <algorithm>
#include <atomic>
#include <cstddef>
#include <cstring>
#include <vector>

namespace obs_app_mixer {

// Lock-free Single-Producer Single-Consumer (SPSC) stereo float32 ring buffer.
// Producer: WASAPI capture thread (pushInterleaved / pushSilence)
// Consumer: OBS mixer thread (readInterleaved / trimToMaxFrames)
class AudioRingBuffer {
public:
	static constexpr size_t kChannels = 2;

	// Capacity in stereo frames (rounded up to power of two)
	explicit AudioRingBuffer(size_t minCapacityFrames = 16384)
	{
		size_t cap = 1024;
		while (cap < minCapacityFrames) {
			cap <<= 1;
		}
		capacityFrames_ = cap;
		mask_ = cap - 1;
		buffer_.assign(cap * kChannels, 0.0f);
	}

	size_t capacityFrames() const noexcept { return capacityFrames_; }

	size_t availableFrames() const noexcept
	{
		const size_t w = writePos_.load(std::memory_order_acquire);
		const size_t r = readPos_.load(std::memory_order_acquire);
		return w - r;
	}

	size_t freeFrames() const noexcept { return capacityFrames_ - availableFrames(); }

	// Producer-only: pushes interleaved stereo float32 frames. Returns number of frames written.
	size_t pushInterleaved(const float *samples, size_t frames) noexcept
	{
		if (!samples || frames == 0) {
			return 0;
		}
		const size_t w = writePos_.load(std::memory_order_relaxed);
		const size_t r = readPos_.load(std::memory_order_acquire);
		const size_t freeSpace = capacityFrames_ - (w - r);
		const size_t toWrite = std::min(frames, freeSpace);
		if (toWrite == 0) {
			return 0;
		}

		const size_t startIdx = w & mask_;
		const size_t firstPart = std::min(toWrite, capacityFrames_ - startIdx);
		std::memcpy(&buffer_[startIdx * kChannels], samples, firstPart * kChannels * sizeof(float));

		const size_t secondPart = toWrite - firstPart;
		if (secondPart > 0) {
			std::memcpy(&buffer_[0], samples + firstPart * kChannels,
				    secondPart * kChannels * sizeof(float));
		}

		writePos_.store(w + toWrite, std::memory_order_release);
		return toWrite;
	}

	// Producer-only: pushes silent stereo frames.
	size_t pushSilence(size_t frames) noexcept
	{
		if (frames == 0) {
			return 0;
		}
		const size_t w = writePos_.load(std::memory_order_relaxed);
		const size_t r = readPos_.load(std::memory_order_acquire);
		const size_t freeSpace = capacityFrames_ - (w - r);
		const size_t toWrite = std::min(frames, freeSpace);
		if (toWrite == 0) {
			return 0;
		}

		const size_t startIdx = w & mask_;
		const size_t firstPart = std::min(toWrite, capacityFrames_ - startIdx);
		std::memset(&buffer_[startIdx * kChannels], 0, firstPart * kChannels * sizeof(float));

		const size_t secondPart = toWrite - firstPart;
		if (secondPart > 0) {
			std::memset(&buffer_[0], 0, secondPart * kChannels * sizeof(float));
		}

		writePos_.store(w + toWrite, std::memory_order_release);
		return toWrite;
	}

	// Consumer-only: reads up to maxFrames interleaved stereo frames. Returns actual frames read.
	size_t readInterleaved(float *out, size_t maxFrames) noexcept
	{
		if (!out || maxFrames == 0) {
			return 0;
		}
		const size_t r = readPos_.load(std::memory_order_relaxed);
		const size_t w = writePos_.load(std::memory_order_acquire);
		const size_t avail = w - r;
		const size_t toRead = std::min(maxFrames, avail);
		if (toRead == 0) {
			return 0;
		}

		const size_t startIdx = r & mask_;
		const size_t firstPart = std::min(toRead, capacityFrames_ - startIdx);
		std::memcpy(out, &buffer_[startIdx * kChannels], firstPart * kChannels * sizeof(float));

		const size_t secondPart = toRead - firstPart;
		if (secondPart > 0) {
			std::memcpy(out + firstPart * kChannels, &buffer_[0], secondPart * kChannels * sizeof(float));
		}

		readPos_.store(r + toRead, std::memory_order_release);
		return toRead;
	}

	// Consumer-only: drops oldest frames if queued latency exceeds highWaterFrames, leaving targetFrames.
	size_t trimIfExceeds(size_t highWaterFrames, size_t targetFrames) noexcept
	{
		const size_t r = readPos_.load(std::memory_order_relaxed);
		const size_t w = writePos_.load(std::memory_order_acquire);
		const size_t avail = w - r;
		if (avail <= highWaterFrames || targetFrames >= avail) {
			return 0;
		}
		const size_t toDrop = avail - targetFrames;
		readPos_.store(r + toDrop, std::memory_order_release);
		return toDrop;
	}

	// Consumer-only: clears all currently queued frames.
	void clearConsumer() noexcept
	{
		const size_t w = writePos_.load(std::memory_order_acquire);
		readPos_.store(w, std::memory_order_release);
	}

private:
	size_t capacityFrames_ = 0;
	size_t mask_ = 0;
	std::vector<float> buffer_;
	alignas(64) std::atomic<size_t> writePos_{0};
	alignas(64) std::atomic<size_t> readPos_{0};
};

} // namespace obs_app_mixer
