#pragma once

#include "core/mixer-engine.hpp"
#include "windows/session-watcher.hpp"

#include <obs-module.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <string>
#include <thread>
#include <vector>

namespace obs_app_mixer {

constexpr const char *kMixerSourceId = "desktop_app_mixer_source";

// Safe shared controller owned by an OBS source instance and safely accessed by the Qt6 dock UI.
class MixerSourceController {
public:
	MixerSourceController(uint64_t instanceId, obs_source_t *source, obs_data_t *settings);
	~MixerSourceController();

	MixerSourceController(const MixerSourceController &) = delete;
	MixerSourceController &operator=(const MixerSourceController &) = delete;

	uint64_t instanceId() const noexcept { return instanceId_; }
	std::string sourceName() const;
	obs_source_t *getSourceRef() const;
	bool isAlive() const noexcept { return alive_.load(std::memory_order_acquire); }

	void start();
	void shutdown();

	void applySettings(obs_data_t *settings, bool loadProfiles);
	void saveToSettings(obs_data_t *settings) const;
	void persistNow();

	// UI / Dock operations
	MixerConfig config() const { return engine_.config(); }
	void setAutoIncludeNewApps(bool enabled);
	void setSoftLimiterEnabled(bool enabled);
	void setExtendedBoostEnabled(bool enabled);
	void setDeviceScope(win::DeviceScope scope);
	win::DeviceScope deviceScope() const { return watcher_.deviceScope(); }

	void setChannelGainDb(const std::string &channelId, float db);
	void setChannelMuted(const std::string &channelId, bool muted);
	void setChannelSolo(const std::string &channelId, bool solo);
	void setChannelPinned(const std::string &channelId, bool pinned);
	void removeOfflineChannel(const std::string &channelId);
	void resetAllLevels();

	// Ignored (hidden/excluded) apps controls
	void ignoreApp(const std::string &exeKey, const std::string &displayName = {});
	void unignoreApp(const std::string &exeKey);
	void clearIgnoredApps();
	bool isAppIgnored(const std::string &exeKey) const { return engine_.isAppIgnored(exeKey); }
	std::vector<IgnoredAppEntry> listIgnoredApps() const { return engine_.listIgnoredApps(); }

	// Per-scene audio profile override controls
	void setActiveScene(const std::string &sceneKey, const std::string &sceneName,
			    uint32_t transitionDurationMs = 0);
	std::string activeSceneKey() const { return engine_.activeSceneKey(); }
	std::string activeSceneName() const { return engine_.activeSceneName(); }
	bool isActiveSceneOverrideEnabled() const { return engine_.isActiveSceneOverrideEnabled(); }
	void setActiveSceneOverrideEnabled(bool enabled, uint32_t transitionDurationMs = 0);
	void removeSceneOverride(const std::string &sceneKey, uint32_t transitionDurationMs = 0);
	std::vector<SceneAudioProfile> listSceneOverrides() const { return engine_.exportSceneOverrides(); }

	// Scene profile duplication & named quick presets
	bool copyProfileToScene(const std::string &sourceSceneKey, const std::string &targetSceneKey,
				const std::string &targetSceneName, uint32_t transitionDurationMs = 0);
	void saveCurrentAsPreset(const std::string &presetName);
	bool applyPreset(const std::string &presetName, uint32_t transitionDurationMs = 0);
	bool deletePreset(const std::string &presetName);
	std::vector<MixerPreset> listPresets() const { return engine_.exportPresets(); }

	void addManualWindowPid(uint32_t pid);
	void triggerRescan();
	std::vector<win::WindowEntry> listOpenWindows() const;

	std::vector<ChannelSnapshot> getChannelSnapshots() const { return engine_.getSnapshots(); }
	float masterPeakDb() const noexcept { return engine_.masterPeakDb(); }

private:
	void mixerThreadMain();

	uint64_t instanceId_ = 0;
	uint32_t sampleRate_ = 48000;

	mutable std::mutex sourceMutex_;
	obs_source_t *source_ = nullptr;
	std::atomic<bool> alive_{true};

	MixerEngine engine_;
	win::SessionWatcher watcher_;

	std::atomic<bool> running_{false};
	std::thread mixerThread_;
};

void registerMixerSource();

} // namespace obs_app_mixer
