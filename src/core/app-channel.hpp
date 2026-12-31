#pragma once

#include "core/audio-ring-buffer.hpp"
#include "core/gain-math.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <vector>

namespace obs_app_mixer {

struct IconRgba {
	int width = 0;
	int height = 0;
	std::vector<uint8_t> pixels; // RGBA8888, size = width * height * 4

	bool valid() const noexcept
	{
		return width > 0 && height > 0 &&
		       pixels.size() == static_cast<size_t>(width) * static_cast<size_t>(height) * 4;
	}
};

struct ProcessMetadata {
	uint32_t pid = 0;
	std::string exeName;     // e.g. "Discord.exe"
	std::string exeKey;      // lowercase key, e.g. "discord.exe"
	std::string windowTitle; // e.g. "Discord — #general"
	std::string exeFullPath; // full path for icon extraction
	IconRgba icon;
};

struct ChannelSnapshot {
	std::string channelId;
	std::string exeKey;
	std::string exeName;
	std::string displayName;
	uint32_t pid = 0;
	float gainDb = 0.0f;
	bool muted = false;
	bool solo = false;
	bool pinned = false;
	bool active = false;
	bool capturing = false;
	float preFaderPeakDb = kMinDb;
	float postFaderPeakDb = kMinDb;
	float peakHoldDb = kMinDb;
	std::shared_ptr<const IconRgba> icon;
};

class AppChannel {
public:
	AppChannel(std::string channelId, ProcessMetadata meta, float initialGainDb, bool initialMuted,
		   bool initialPinned);

	const std::string &channelId() const noexcept { return channelId_; }
	const std::string &exeKey() const noexcept { return exeKey_; }

	uint32_t pid() const noexcept { return pid_.load(std::memory_order_acquire); }
	void setPid(uint32_t pid) noexcept { pid_.store(pid, std::memory_order_release); }

	void updateMetadata(const ProcessMetadata &meta);

	float gainDb() const noexcept { return gainDb_.load(std::memory_order_acquire); }
	void setGainDb(float db) noexcept
	{
		gainDb_.store(std::clamp(db, kMinDb, kExtendedMaxDb), std::memory_order_release);
	}

	bool muted() const noexcept { return muted_.load(std::memory_order_acquire); }
	void setMuted(bool m) noexcept { muted_.store(m, std::memory_order_release); }

	bool solo() const noexcept { return solo_.load(std::memory_order_acquire); }
	void setSolo(bool s) noexcept { solo_.store(s, std::memory_order_release); }

	bool pinned() const noexcept { return pinned_.load(std::memory_order_acquire); }
	void setPinned(bool p) noexcept { pinned_.store(p, std::memory_order_release); }

	bool active() const noexcept { return active_.load(std::memory_order_acquire); }
	void setActive(bool a) noexcept { active_.store(a, std::memory_order_release); }

	bool capturing() const noexcept { return capturing_.load(std::memory_order_acquire); }
	void setCapturing(bool c) noexcept { capturing_.store(c, std::memory_order_release); }

	// Requests a smooth gain/mute fade over durationMs (0 = cancel scene fade and use snappy 10 ms de-zippering).
	void triggerFadeMs(uint32_t durationMs) noexcept
	{
		pendingFadeMs_.store(durationMs, std::memory_order_relaxed);
		fadeGeneration_.fetch_add(1, std::memory_order_release);
	}

	// Producer-only: called from the WASAPI capture thread
	size_t pushAudioInterleaved(const float *samples, size_t frames) noexcept
	{
		return ringBuffer_.pushInterleaved(samples, frames);
	}

	size_t pushAudioSilence(size_t frames) noexcept { return ringBuffer_.pushSilence(frames); }

	// Consumer-only: called from the mixer thread. Returns true if non-silent audio was added to mix.
	bool mixInto(float *mixL, float *mixR, size_t frames, bool anySoloActive, float masterGainLinear,
		     uint32_t sampleRate);

	// Consumer-only: resets audio buffer & decay state
	void resetAudioState() noexcept;

	ChannelSnapshot snapshot() const;

private:
	std::string channelId_;
	std::string exeKey_;

	mutable std::mutex metaMutex_;
	std::string exeName_;
	std::string windowTitle_;
	std::string exeFullPath_;
	std::shared_ptr<const IconRgba> icon_;

	std::atomic<uint32_t> pid_{0};
	std::atomic<float> gainDb_{0.0f};
	std::atomic<bool> muted_{false};
	std::atomic<bool> solo_{false};
	std::atomic<bool> pinned_{false};
	std::atomic<bool> active_{false};
	std::atomic<bool> capturing_{false};

	std::atomic<float> preFaderPeakDb_{kMinDb};
	std::atomic<float> postFaderPeakDb_{kMinDb};
	std::atomic<float> peakHoldDb_{kMinDb};

	std::atomic<uint32_t> pendingFadeMs_{0};
	std::atomic<uint64_t> fadeGeneration_{0};

	// Mixer-thread-only DSP state
	AudioRingBuffer ringBuffer_{16384};
	std::vector<float> scratchInterleaved_;
	float currentGainLinear_ = 1.0f;
	uint64_t seenFadeGeneration_ = 0;
	size_t fadeTotalFrames_ = 0;
	size_t fadeRemainingFrames_ = 0;
	float fadeStartGain_ = 1.0f;
	float smoothPreDb_ = kMinDb;
	float smoothPostDb_ = kMinDb;
	float holdDb_ = kMinDb;
	float holdTimerSec_ = 0.0f;
	bool prefillReady_ = false;
};

} // namespace obs_app_mixer
