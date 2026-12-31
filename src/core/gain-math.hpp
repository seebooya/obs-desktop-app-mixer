#pragma once

#include <algorithm>
#include <cmath>

namespace obs_app_mixer {

constexpr float kMinDb = -60.0f;
constexpr float kMaxDb = 12.0f;
constexpr float kExtendedMaxDb = 30.0f;
constexpr float kUnitySliderPos = 0.80f; // 80% of slider = 0.0 dB (100%), 80%..100% = 0..+12 dB (or +30 dB)

inline float dbToLinear(float db) noexcept
{
	if (db <= kMinDb) {
		return 0.0f;
	}
	return std::pow(10.0f, db / 20.0f);
}

inline float linearToDb(float linear) noexcept
{
	if (linear <= 0.001f) { // -60 dB floor
		return kMinDb;
	}
	return std::clamp(20.0f * std::log10(linear), kMinDb, 36.0f);
}

// Perceptual slider mapping:
// [0.0 .. 0.80] -> cubic amplitude curve from 0.0 (-inf / -60 dB) to 1.0 (0.0 dB)
// [0.80 .. 1.00] -> linear dB boost from 0.0 dB to maxDb (+12.0 dB or +30.0 dB)
inline float sliderNormToDb(float norm, float maxDb = kMaxDb) noexcept
{
	const float t = std::clamp(norm, 0.0f, 1.0f);
	if (t <= 0.0f) {
		return kMinDb;
	}
	if (t <= kUnitySliderPos) {
		const float u = t / kUnitySliderPos;
		const float amp = u * u * u;
		if (amp <= 0.001f) {
			return kMinDb;
		}
		return std::max(kMinDb, 20.0f * std::log10(amp));
	}
	const float effectiveMax = std::max(1.0f, maxDb);
	const float boostFrac = (t - kUnitySliderPos) / (1.0f - kUnitySliderPos);
	return boostFrac * effectiveMax;
}

inline float dbToSliderNorm(float db, float maxDb = kMaxDb) noexcept
{
	if (db <= kMinDb) {
		return 0.0f;
	}
	if (db <= 0.0f) {
		const float amp = std::pow(10.0f, db / 20.0f);
		return std::clamp(std::cbrt(amp) * kUnitySliderPos, 0.0f, kUnitySliderPos);
	}
	const float effectiveMax = std::max(1.0f, maxDb);
	const float clampedBoost = std::min(db, effectiveMax);
	return kUnitySliderPos + (clampedBoost / effectiveMax) * (1.0f - kUnitySliderPos);
}

// Transparent soft limiter: identity up to 0.90 (-0.9 dBFS), smooth tanh knee approaching 0.995 (-0.04 dBFS)
inline float softLimitSample(float x) noexcept
{
	constexpr float kThreshold = 0.90f;
	constexpr float kCeiling = 0.995f;
	constexpr float kHeadroom = kCeiling - kThreshold;
	const float ax = std::fabs(x);
	if (ax <= kThreshold) {
		return x;
	}
	const float limited = kThreshold + kHeadroom * std::tanh((ax - kThreshold) / kHeadroom);
	return (x >= 0.0f) ? limited : -limited;
}

} // namespace obs_app_mixer
