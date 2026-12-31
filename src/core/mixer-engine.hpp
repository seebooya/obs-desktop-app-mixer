#pragma once

#include "core/app-channel.hpp"
#include "core/gain-math.hpp"

#include <atomic>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <unordered_map>
#include <vector>

namespace obs_app_mixer {

struct SavedAppProfile {
	std::string exeKey;
	std::string lastDisplayName;
	float gainDb = 0.0f;
	bool muted = false;
	bool solo = false;
	bool pinned = false;
};

struct SceneAudioProfile {
	std::string sceneKey;
	std::string sceneName;
	std::vector<SavedAppProfile> profiles;
};

struct IgnoredAppEntry {
	std::string exeKey;
	std::string displayName;
};

struct MixerPreset {
	std::string name;
	std::vector<SavedAppProfile> profiles;
};

struct MixerConfig {
	bool autoIncludeNewApps = true; // true = new apps start unmuted at 0 dB; false = start muted (whitelist mode)
	bool softLimiterEnabled = true;
	bool extendedBoostEnabled = false; // false = max +12 dB; true = max +30 dB
	float masterGainDb = 0.0f;
};

class MixerEngine {
public:
	explicit MixerEngine(uint32_t sampleRate = 48000);

	uint32_t sampleRate() const noexcept { return sampleRate_; }
	void setSampleRate(uint32_t rate) noexcept;

	MixerConfig config() const;
	void setConfig(const MixerConfig &cfg);
	float maxGainDb() const;

	// Registers or updates a live process channel. Returns the channel pointer for audio pushing.
	std::shared_ptr<AppChannel> upsertProcessChannel(const ProcessMetadata &meta);

	// Marks a process as no longer active (keeps channel if pinned, removes otherwise while saving profile).
	void markProcessEnded(uint32_t pid);

	// Finds an active channel by PID.
	std::shared_ptr<AppChannel> findChannelByPid(uint32_t pid) const;

	// Finds a channel by channelId.
	std::shared_ptr<AppChannel> findChannelById(const std::string &channelId) const;

	// Channel controls (also update active profile bucket for persistence)
	void setChannelGainDb(const std::string &channelId, float db);
	void setChannelMuted(const std::string &channelId, bool muted);
	void setChannelSolo(const std::string &channelId, bool solo);
	void setChannelPinned(const std::string &channelId, bool pinned);
	void removeOfflineChannel(const std::string &channelId);
	void resetAllLevels();

	// Ignored (hidden/excluded) apps list: completely excluded from capture & mix until restored
	void ignoreApp(const std::string &exeKey, const std::string &displayName = {});
	void unignoreApp(const std::string &exeKey);
	void clearIgnoredApps();
	bool isAppIgnored(const std::string &exeKey) const;
	std::vector<IgnoredAppEntry> listIgnoredApps() const;
	void importIgnoredApps(const std::vector<IgnoredAppEntry> &entries);

	// Per-scene audio profile override support (non-overridden scenes share the default profile)
	void setActiveScene(const std::string &sceneKey, const std::string &sceneName,
			    uint32_t transitionDurationMs = 0);
	std::string activeSceneKey() const;
	std::string activeSceneName() const;
	bool isActiveSceneOverrideEnabled() const;
	bool setActiveSceneOverrideEnabled(bool enabled, uint32_t transitionDurationMs = 0);
	bool removeSceneOverride(const std::string &sceneKey, uint32_t transitionDurationMs = 0);

	// Copy / duplicate audio profiles between scenes (empty sourceSceneKey = shared profile)
	bool copyProfileToScene(const std::string &sourceSceneKey, const std::string &targetSceneKey,
				const std::string &targetSceneName, uint32_t transitionDurationMs = 0);

	// Named quick mix presets
	void saveCurrentAsPreset(const std::string &presetName);
	bool applyPreset(const std::string &presetName, uint32_t transitionDurationMs = 0);
	bool deletePreset(const std::string &presetName);
	std::vector<MixerPreset> exportPresets() const;
	void importPresets(const std::vector<MixerPreset> &presets);

	// Persistence support: shared default profiles + per-scene overrides
	std::vector<SavedAppProfile> exportProfiles() const;
	void importProfiles(const std::vector<SavedAppProfile> &profiles);

	std::vector<SceneAudioProfile> exportSceneOverrides() const;
	void importSceneOverrides(const std::vector<SceneAudioProfile> &overrides);

	// Snapshot for UI rendering (sorted: pinned first, then active, then alphabetically)
	std::vector<ChannelSnapshot> getSnapshots() const;

	// Master output level meters (post-mix)
	float masterPeakDb() const noexcept { return masterPeakDb_.load(std::memory_order_relaxed); }

	// Real-time mixer thread entry point: mixes all active channels into planar stereo buffers.
	void mixBlock(float *outL, float *outR, size_t frames);

private:
	using ProfileMap = std::unordered_map<std::string, SavedAppProfile>;

	struct SceneOverrideData {
		std::string sceneName;
		ProfileMap profiles;
	};

	bool isActiveSceneOverrideLocked() const;
	float maxGainDbLocked() const noexcept { return config_.extendedBoostEnabled ? kExtendedMaxDb : kMaxDb; }
	ProfileMap &activeProfileMapLocked();
	const ProfileMap &activeProfileMapLocked() const;
	void persistChannelLocked(const AppChannel &ch);
	void syncLiveChannelsToActiveMapLocked();
	void applyActiveProfileMapLocked(uint32_t fadeDurationMs = 0);
	std::vector<SavedAppProfile> serializeProfileMapLocked(const ProfileMap &map) const;
	static std::string makeChannelId(const std::string &exeKey, uint32_t pid, bool multipleInstances);

	uint32_t sampleRate_ = 48000;

	mutable std::mutex mutex_;
	MixerConfig config_;
	std::vector<std::shared_ptr<AppChannel>> channels_;
	ProfileMap sharedProfiles_;
	std::unordered_map<std::string, SceneOverrideData> sceneOverrides_;
	std::unordered_map<std::string, ProfileMap> presets_;
	std::unordered_map<std::string, std::string> ignoredApps_; // exeKey -> last displayName
	std::string activeSceneKey_;
	std::string activeSceneName_;

	// Mixer-thread-only scratch vector to avoid allocations during mixing
	std::vector<std::shared_ptr<AppChannel>> mixScratch_;
	float smoothMasterDb_ = kMinDb;
	std::atomic<float> masterPeakDb_{kMinDb};
};

} // namespace obs_app_mixer
