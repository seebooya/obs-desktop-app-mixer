#include "core/app-channel.hpp"

#include <algorithm>
#include <cmath>
#include <utility>

namespace obs_app_mixer {

AppChannel::AppChannel(std::string channelId, ProcessMetadata meta, float initialGainDb, bool initialMuted,
		       bool initialPinned)
	: channelId_(std::move(channelId)),
	  exeKey_(meta.exeKey),
	  exeName_(std::move(meta.exeName)),
	  windowTitle_(std::move(meta.windowTitle)),
	  exeFullPath_(std::move(meta.exeFullPath)),
	  icon_(meta.icon.valid() ? std::make_shared<const IconRgba>(std::move(meta.icon)) : nullptr),
	  pid_(meta.pid),
	  gainDb_(std::clamp(initialGainDb, kMinDb, kExtendedMaxDb)),
	  muted_(initialMuted),
	  pinned_(initialPinned),
	  active_(meta.pid != 0),
	  currentGainLinear_(initialMuted ? 0.0f : dbToLinear(std::clamp(initialGainDb, kMinDb, kExtendedMaxDb)))
{
}

void AppChannel::updateMetadata(const ProcessMetadata &meta)
{
	std::lock_guard<std::mutex> lock(metaMutex_);
	if (!meta.exeName.empty()) {
		exeName_ = meta.exeName;
	}
	if (!meta.windowTitle.empty()) {
		windowTitle_ = meta.windowTitle;
	}
	if (!meta.exeFullPath.empty()) {
		exeFullPath_ = meta.exeFullPath;
	}
	if (meta.icon.valid() && (!icon_ || !icon_->valid())) {
		icon_ = std::make_shared<const IconRgba>(meta.icon);
	}
}

void AppChannel::resetAudioState() noexcept
{
	ringBuffer_.clearConsumer();
	prefillReady_ = false;
	fadeTotalFrames_ = 0;
	fadeRemainingFrames_ = 0;
	smoothPreDb_ = kMinDb;
	smoothPostDb_ = kMinDb;
	holdDb_ = kMinDb;
	holdTimerSec_ = 0.0f;
	preFaderPeakDb_.store(kMinDb, std::memory_order_relaxed);
	postFaderPeakDb_.store(kMinDb, std::memory_order_relaxed);
	peakHoldDb_.store(kMinDb, std::memory_order_relaxed);
}

bool AppChannel::mixInto(float *mixL, float *mixR, size_t frames, bool anySoloActive, float masterGainLinear,
			 uint32_t sampleRate)
{
	if (frames == 0 || sampleRate == 0) {
		return false;
	}

	const float blockDurationSec = static_cast<float>(frames) / static_cast<float>(sampleRate);

	// Keep latency tightly bounded: if buffer accumulates > 90 ms, trim down to ~25 ms.
	const size_t highWaterFrames = (static_cast<size_t>(sampleRate) * 90) / 1000;
	const size_t targetLatencyFrames = (static_cast<size_t>(sampleRate) * 25) / 1000;
	ringBuffer_.trimIfExceeds(highWaterFrames, targetLatencyFrames);

	const bool isMuted = muted_.load(std::memory_order_acquire);
	const bool isSolo = solo_.load(std::memory_order_acquire);
	const bool silencedBySolo = anySoloActive && !isSolo;

	float targetGain = 0.0f;
	if (!isMuted && !silencedBySolo) {
		targetGain = dbToLinear(gainDb_.load(std::memory_order_acquire)) * masterGainLinear;
	}

	const size_t avail = ringBuffer_.availableFrames();
	size_t readFrames = 0;

	// Wait for 1 full block before starting playback to prevent initial micro-stutters
	if (!prefillReady_) {
		if (avail >= frames) {
			prefillReady_ = true;
		}
	}

	if (prefillReady_ && avail > 0) {
		if (scratchInterleaved_.size() < frames * AudioRingBuffer::kChannels) {
			scratchInterleaved_.resize(frames * AudioRingBuffer::kChannels, 0.0f);
		}
		readFrames = ringBuffer_.readInterleaved(scratchInterleaved_.data(), frames);
		if (readFrames < frames) {
			// Buffer underrun (app stopped emitting audio packets): re-enable prefill once empty
			prefillReady_ = false;
		}
	}

	// Fast path for completely idle channel with settled meters
	if (readFrames == 0 && fadeRemainingFrames_ == 0 && smoothPreDb_ <= kMinDb && smoothPostDb_ <= kMinDb &&
	    holdDb_ <= kMinDb) {
		currentGainLinear_ = targetGain;
		return false;
	}

	float blockPrePeak = 0.0f;
	float blockPostPeak = 0.0f;

	// Check for a newly triggered scene transition fade or manual cancellation
	const uint64_t gen = fadeGeneration_.load(std::memory_order_acquire);
	if (gen != seenFadeGeneration_) {
		seenFadeGeneration_ = gen;
		const uint32_t fadeMs = std::min<uint32_t>(pendingFadeMs_.load(std::memory_order_relaxed), 10000);
		if (fadeMs > 0) {
			const size_t desiredFrames = (static_cast<size_t>(sampleRate) * fadeMs) / 1000;
			if (desiredFrames > frames) {
				fadeTotalFrames_ = desiredFrames;
				fadeRemainingFrames_ = desiredFrames;
				fadeStartGain_ = currentGainLinear_;
			} else {
				fadeTotalFrames_ = 0;
				fadeRemainingFrames_ = 0;
			}
		} else {
			fadeTotalFrames_ = 0;
			fadeRemainingFrames_ = 0;
		}
	}

	const float startGain = currentGainLinear_;
	float endGain = targetGain;
	size_t rampFrames = frames;

	if (fadeRemainingFrames_ > 0 && fadeTotalFrames_ > 0) {
		constexpr float kPi = 3.14159265358979323846f;
		const size_t stepFrames = std::min(frames, fadeRemainingFrames_);
		fadeRemainingFrames_ -= stepFrames;
		const float progress =
			1.0f - (static_cast<float>(fadeRemainingFrames_) / static_cast<float>(fadeTotalFrames_));
		// Smooth half-cosine S-curve for natural, click-free audio scene transitions
		const float s = 0.5f * (1.0f - std::cos(kPi * std::clamp(progress, 0.0f, 1.0f)));
		endGain = fadeStartGain_ + (targetGain - fadeStartGain_) * s;
		rampFrames = stepFrames;
		if (fadeRemainingFrames_ == 0) {
			endGain = targetGain;
			fadeTotalFrames_ = 0;
		}
	}

	const float gainStep = (endGain - startGain) / static_cast<float>(std::max<size_t>(1, rampFrames));

	for (size_t i = 0; i < readFrames; ++i) {
		const float g = (i < rampFrames) ? (startGain + gainStep * static_cast<float>(i + 1)) : endGain;
		const float inL = scratchInterleaved_[i * 2];
		const float inR = scratchInterleaved_[i * 2 + 1];

		const float absPre = std::max(std::fabs(inL), std::fabs(inR));
		if (absPre > blockPrePeak) {
			blockPrePeak = absPre;
		}

		const float outL = inL * g;
		const float outR = inR * g;

		const float absPost = std::max(std::fabs(outL), std::fabs(outR));
		if (absPost > blockPostPeak) {
			blockPostPeak = absPost;
		}

		mixL[i] += outL;
		mixR[i] += outR;
	}

	currentGainLinear_ = endGain;

	// Smooth VU ballistics: instant attack, ~24 dB/s release
	constexpr float kDecayDbPerSec = 24.0f;
	const float decayStep = kDecayDbPerSec * blockDurationSec;

	const float instantPreDb = linearToDb(blockPrePeak);
	if (instantPreDb >= smoothPreDb_) {
		smoothPreDb_ = instantPreDb;
	} else {
		smoothPreDb_ = std::max(kMinDb, smoothPreDb_ - decayStep);
	}

	const float instantPostDb = linearToDb(blockPostPeak);
	if (instantPostDb >= smoothPostDb_) {
		smoothPostDb_ = instantPostDb;
	} else {
		smoothPostDb_ = std::max(kMinDb, smoothPostDb_ - decayStep);
	}

	// Peak hold (1.2 s hold, then 18 dB/s fall)
	if (instantPostDb >= holdDb_) {
		holdDb_ = instantPostDb;
		holdTimerSec_ = 1.2f;
	} else if (holdTimerSec_ > 0.0f) {
		holdTimerSec_ = std::max(0.0f, holdTimerSec_ - blockDurationSec);
	} else {
		holdDb_ = std::max(smoothPostDb_, holdDb_ - 18.0f * blockDurationSec);
	}

	preFaderPeakDb_.store(smoothPreDb_, std::memory_order_relaxed);
	postFaderPeakDb_.store(smoothPostDb_, std::memory_order_relaxed);
	peakHoldDb_.store(holdDb_, std::memory_order_relaxed);
	return blockPostPeak > 1e-7f;
}

ChannelSnapshot AppChannel::snapshot() const
{
	ChannelSnapshot snap;
	snap.channelId = channelId_;
	snap.exeKey = exeKey_;
	snap.pid = pid_.load(std::memory_order_acquire);
	snap.gainDb = gainDb_.load(std::memory_order_acquire);
	snap.muted = muted_.load(std::memory_order_acquire);
	snap.solo = solo_.load(std::memory_order_acquire);
	snap.pinned = pinned_.load(std::memory_order_acquire);
	snap.active = active_.load(std::memory_order_acquire);
	snap.capturing = capturing_.load(std::memory_order_acquire);
	snap.preFaderPeakDb = preFaderPeakDb_.load(std::memory_order_relaxed);
	snap.postFaderPeakDb = postFaderPeakDb_.load(std::memory_order_relaxed);
	snap.peakHoldDb = peakHoldDb_.load(std::memory_order_relaxed);

	{
		std::lock_guard<std::mutex> lock(metaMutex_);
		snap.exeName = exeName_;
		snap.displayName = !windowTitle_.empty() ? windowTitle_ : exeName_;
		snap.icon = icon_;
	}

	if (snap.displayName.empty()) {
		snap.displayName = channelId_;
	}
	return snap;
}

} // namespace obs_app_mixer
