#include "core/mixer-engine.hpp"

#include <algorithm>
#include <cmath>
#include <cstring>

namespace obs_app_mixer {

MixerEngine::MixerEngine(uint32_t sampleRate) : sampleRate_(sampleRate > 0 ? sampleRate : 48000) {}

void MixerEngine::setSampleRate(uint32_t rate) noexcept
{
	if (rate > 0) {
		sampleRate_ = rate;
	}
}

MixerConfig MixerEngine::config() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return config_;
}

float MixerEngine::maxGainDb() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return maxGainDbLocked();
}

void MixerEngine::setConfig(const MixerConfig &cfg)
{
	std::lock_guard<std::mutex> lock(mutex_);
	config_ = cfg;
	config_.masterGainDb = std::clamp(config_.masterGainDb, kMinDb, kMaxDb);
	const float maxDb = maxGainDbLocked();
	for (auto &ch : channels_) {
		if (ch && ch->gainDb() > maxDb) {
			ch->setGainDb(maxDb);
			ch->triggerFadeMs(0);
			persistChannelLocked(*ch);
		}
	}
}

std::string MixerEngine::makeChannelId(const std::string &exeKey, uint32_t pid, bool multipleInstances)
{
	if (!multipleInstances || pid == 0) {
		return exeKey;
	}
	return exeKey + "#" + std::to_string(pid);
}

std::shared_ptr<AppChannel> MixerEngine::upsertProcessChannel(const ProcessMetadata &meta)
{
	std::lock_guard<std::mutex> lock(mutex_);

	if (!meta.exeKey.empty() && ignoredApps_.find(meta.exeKey) != ignoredApps_.end()) {
		return nullptr;
	}

	// 1. Check if this exact PID is already tracked
	for (auto &ch : channels_) {
		if (meta.pid != 0 && ch->pid() == meta.pid) {
			ch->updateMetadata(meta);
			ch->setActive(true);
			return ch;
		}
	}

	// 2. Check if there is an offline (pid == 0) pinned channel for the same exeKey to reattach to
	const ProfileMap &activeProfiles = activeProfileMapLocked();
	for (auto &ch : channels_) {
		if (ch->exeKey() == meta.exeKey && ch->pid() == 0) {
			ch->setPid(meta.pid);
			ch->updateMetadata(meta);
			auto profIt = activeProfiles.find(meta.exeKey);
			ch->setSolo(profIt != activeProfiles.end() ? profIt->second.solo : false);
			ch->setActive(true);
			return ch;
		}
	}

	// 3. Determine if another live instance of the same exeKey already exists
	bool hasLiveSibling = false;
	for (const auto &ch : channels_) {
		if (ch->exeKey() == meta.exeKey && ch->pid() != 0) {
			hasLiveSibling = true;
			break;
		}
	}

	// 4. Load initial settings from active profile bucket (scene override or shared) or defaults
	float initGainDb = 0.0f;
	bool initMuted = !config_.autoIncludeNewApps;
	bool initSolo = false;
	bool initPinned = false;

	auto profIt = activeProfiles.find(meta.exeKey);
	if (profIt != activeProfiles.end()) {
		initGainDb = std::clamp(profIt->second.gainDb, kMinDb, maxGainDbLocked());
		initMuted = profIt->second.muted;
		initSolo = profIt->second.solo;
		initPinned = profIt->second.pinned;
	}

	std::string id = makeChannelId(meta.exeKey, meta.pid, hasLiveSibling);
	// Ensure uniqueness even in edge cases
	while (std::any_of(channels_.begin(), channels_.end(), [&](const auto &c) { return c->channelId() == id; })) {
		id += "_" + std::to_string(meta.pid);
	}

	auto channel = std::make_shared<AppChannel>(id, meta, initGainDb, initMuted, initPinned);
	channel->setSolo(initSolo);
	channels_.push_back(channel);
	return channel;
}

void MixerEngine::markProcessEnded(uint32_t pid)
{
	if (pid == 0) {
		return;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto it = channels_.begin(); it != channels_.end();) {
		if ((*it)->pid() == pid) {
			persistChannelLocked(**it);
			(*it)->setCapturing(false);
			(*it)->setActive(false);
			(*it)->setPid(0);
			(*it)->setSolo(false);
			if ((*it)->pinned()) {
				++it;
			} else {
				it = channels_.erase(it);
			}
		} else {
			++it;
		}
	}
}

std::shared_ptr<AppChannel> MixerEngine::findChannelByPid(uint32_t pid) const
{
	if (pid == 0) {
		return nullptr;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	for (const auto &ch : channels_) {
		if (ch->pid() == pid) {
			return ch;
		}
	}
	return nullptr;
}

std::shared_ptr<AppChannel> MixerEngine::findChannelById(const std::string &channelId) const
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (const auto &ch : channels_) {
		if (ch->channelId() == channelId) {
			return ch;
		}
	}
	return nullptr;
}

bool MixerEngine::isActiveSceneOverrideLocked() const
{
	return !activeSceneKey_.empty() && sceneOverrides_.find(activeSceneKey_) != sceneOverrides_.end();
}

MixerEngine::ProfileMap &MixerEngine::activeProfileMapLocked()
{
	if (!activeSceneKey_.empty()) {
		auto it = sceneOverrides_.find(activeSceneKey_);
		if (it != sceneOverrides_.end()) {
			return it->second.profiles;
		}
	}
	return sharedProfiles_;
}

const MixerEngine::ProfileMap &MixerEngine::activeProfileMapLocked() const
{
	if (!activeSceneKey_.empty()) {
		auto it = sceneOverrides_.find(activeSceneKey_);
		if (it != sceneOverrides_.end()) {
			return it->second.profiles;
		}
	}
	return sharedProfiles_;
}

void MixerEngine::persistChannelLocked(const AppChannel &ch)
{
	if (ch.exeKey().empty()) {
		return;
	}
	const auto snap = ch.snapshot();
	ProfileMap &activeMap = activeProfileMapLocked();
	SavedAppProfile &prof = activeMap[ch.exeKey()];
	prof.exeKey = ch.exeKey();
	if (!snap.displayName.empty()) {
		prof.lastDisplayName = snap.displayName;
	}
	prof.gainDb = snap.gainDb;
	prof.muted = snap.muted;
	if (snap.active) {
		prof.solo = snap.solo;
	}
	prof.pinned = snap.pinned;
}

void MixerEngine::syncLiveChannelsToActiveMapLocked()
{
	for (const auto &ch : channels_) {
		if (ch && ch->active()) {
			persistChannelLocked(*ch);
		}
	}
}

void MixerEngine::applyActiveProfileMapLocked(uint32_t fadeDurationMs)
{
	const ProfileMap &targetMap = activeProfileMapLocked();
	const bool defaultMuted = !config_.autoIncludeNewApps;

	// Remove offline channels from previous bucket
	channels_.erase(std::remove_if(channels_.begin(), channels_.end(),
				       [](const auto &ch) { return !ch || !ch->active(); }),
			channels_.end());

	// Update all live channels to match the target profile bucket (or defaults if absent)
	const float maxDb = maxGainDbLocked();
	for (auto &ch : channels_) {
		if (!ch) {
			continue;
		}
		auto it = targetMap.find(ch->exeKey());
		if (it != targetMap.end()) {
			ch->setGainDb(std::clamp(it->second.gainDb, kMinDb, maxDb));
			ch->setMuted(it->second.muted);
			ch->setSolo(it->second.solo);
			ch->setPinned(it->second.pinned);
		} else {
			ch->setGainDb(0.0f);
			ch->setMuted(defaultMuted);
			ch->setSolo(false);
			ch->setPinned(false);
		}
		ch->triggerFadeMs(fadeDurationMs);
	}

	// Re-create offline pinned channels defined in the target profile bucket
	for (const auto &[key, prof] : targetMap) {
		if (!prof.pinned || key.empty() || ignoredApps_.find(key) != ignoredApps_.end()) {
			continue;
		}
		const bool alreadyLive = std::any_of(channels_.begin(), channels_.end(),
						     [&](const auto &c) { return c && c->exeKey() == key; });
		if (!alreadyLive) {
			ProcessMetadata meta;
			meta.pid = 0;
			meta.exeKey = prof.exeKey;
			meta.exeName = prof.exeKey;
			meta.windowTitle = prof.lastDisplayName.empty() ? prof.exeKey : prof.lastDisplayName;
			auto ch = std::make_shared<AppChannel>(
				prof.exeKey, meta, std::clamp(prof.gainDb, kMinDb, maxDb), prof.muted, true);
			ch->setActive(false);
			channels_.push_back(std::move(ch));
		}
	}
}

std::vector<SavedAppProfile> MixerEngine::serializeProfileMapLocked(const ProfileMap &map) const
{
	const bool defaultMuted = !config_.autoIncludeNewApps;
	std::vector<SavedAppProfile> out;
	out.reserve(map.size());
	for (const auto &[key, prof] : map) {
		if (prof.exeKey.empty()) {
			continue;
		}
		// Persist any profile that differs from the default state
		if (std::fabs(prof.gainDb) > 0.05f || prof.muted != defaultMuted || prof.solo || prof.pinned) {
			out.push_back(prof);
		}
	}
	return out;
}

void MixerEngine::setChannelGainDb(const std::string &channelId, float db)
{
	std::lock_guard<std::mutex> lock(mutex_);
	const float clamped = std::clamp(db, kMinDb, maxGainDbLocked());
	for (auto &ch : channels_) {
		if (ch->channelId() == channelId) {
			ch->setGainDb(clamped);
			ch->triggerFadeMs(0);
			persistChannelLocked(*ch);
			return;
		}
	}
}

void MixerEngine::setChannelMuted(const std::string &channelId, bool muted)
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto &ch : channels_) {
		if (ch->channelId() == channelId) {
			ch->setMuted(muted);
			ch->triggerFadeMs(0);
			persistChannelLocked(*ch);
			return;
		}
	}
}

void MixerEngine::setChannelSolo(const std::string &channelId, bool solo)
{
	std::lock_guard<std::mutex> lock(mutex_);
	bool found = false;
	for (auto &ch : channels_) {
		if (ch->channelId() == channelId) {
			ch->setSolo(solo);
			persistChannelLocked(*ch);
			found = true;
			break;
		}
	}
	if (found) {
		for (auto &ch : channels_) {
			if (ch && ch->active()) {
				ch->triggerFadeMs(0);
			}
		}
	}
}

void MixerEngine::setChannelPinned(const std::string &channelId, bool pinned)
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto it = channels_.begin(); it != channels_.end(); ++it) {
		if ((*it)->channelId() == channelId) {
			(*it)->setPinned(pinned);
			persistChannelLocked(**it);
			if (!pinned && !(*it)->active()) {
				channels_.erase(it);
			}
			return;
		}
	}
}

void MixerEngine::removeOfflineChannel(const std::string &channelId)
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto it = channels_.begin(); it != channels_.end(); ++it) {
		if ((*it)->channelId() == channelId && !(*it)->active()) {
			activeProfileMapLocked().erase((*it)->exeKey());
			channels_.erase(it);
			return;
		}
	}
}

void MixerEngine::resetAllLevels()
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto &ch : channels_) {
		ch->setGainDb(0.0f);
		ch->setMuted(false);
		ch->setSolo(false);
		ch->triggerFadeMs(0);
		persistChannelLocked(*ch);
	}
	for (auto &[key, prof] : activeProfileMapLocked()) {
		prof.gainDb = 0.0f;
		prof.muted = false;
		prof.solo = false;
	}
}

void MixerEngine::ignoreApp(const std::string &exeKey, const std::string &displayName)
{
	if (exeKey.empty()) {
		return;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	std::string label = displayName;
	if (label.empty()) {
		for (const auto &ch : channels_) {
			if (ch && ch->exeKey() == exeKey) {
				label = ch->snapshot().displayName;
				break;
			}
		}
	}
	if (label.empty()) {
		label = exeKey;
	}
	ignoredApps_[exeKey] = label;

	channels_.erase(std::remove_if(channels_.begin(), channels_.end(),
				       [&](const auto &ch) { return !ch || ch->exeKey() == exeKey; }),
			channels_.end());
}

void MixerEngine::unignoreApp(const std::string &exeKey)
{
	if (exeKey.empty()) {
		return;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	if (ignoredApps_.erase(exeKey) == 0) {
		return;
	}
	// If this app is pinned in the active profile bucket, immediately restore its offline card
	const ProfileMap &targetMap = activeProfileMapLocked();
	auto it = targetMap.find(exeKey);
	if (it != targetMap.end() && it->second.pinned) {
		const bool alreadyPresent = std::any_of(channels_.begin(), channels_.end(),
							[&](const auto &c) { return c && c->exeKey() == exeKey; });
		if (!alreadyPresent) {
			const auto &prof = it->second;
			ProcessMetadata meta;
			meta.pid = 0;
			meta.exeKey = prof.exeKey;
			meta.exeName = prof.exeKey;
			meta.windowTitle = prof.lastDisplayName.empty() ? prof.exeKey : prof.lastDisplayName;
			auto ch = std::make_shared<AppChannel>(prof.exeKey, meta, prof.gainDb, prof.muted, true);
			ch->setActive(false);
			channels_.push_back(std::move(ch));
		}
	}
}

void MixerEngine::clearIgnoredApps()
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (ignoredApps_.empty()) {
		return;
	}
	ignoredApps_.clear();
	// Restore any offline pinned channels from the active profile
	const ProfileMap &targetMap = activeProfileMapLocked();
	for (const auto &[key, prof] : targetMap) {
		if (!prof.pinned || key.empty()) {
			continue;
		}
		const bool alreadyPresent = std::any_of(channels_.begin(), channels_.end(),
							[&](const auto &c) { return c && c->exeKey() == key; });
		if (!alreadyPresent) {
			ProcessMetadata meta;
			meta.pid = 0;
			meta.exeKey = prof.exeKey;
			meta.exeName = prof.exeKey;
			meta.windowTitle = prof.lastDisplayName.empty() ? prof.exeKey : prof.lastDisplayName;
			auto ch = std::make_shared<AppChannel>(prof.exeKey, meta, prof.gainDb, prof.muted, true);
			ch->setActive(false);
			channels_.push_back(std::move(ch));
		}
	}
}

bool MixerEngine::isAppIgnored(const std::string &exeKey) const
{
	if (exeKey.empty()) {
		return false;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	return ignoredApps_.find(exeKey) != ignoredApps_.end();
}

std::vector<IgnoredAppEntry> MixerEngine::listIgnoredApps() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	std::vector<IgnoredAppEntry> out;
	out.reserve(ignoredApps_.size());
	for (const auto &[key, name] : ignoredApps_) {
		out.push_back(IgnoredAppEntry{key, name});
	}
	std::sort(out.begin(), out.end(), [](const IgnoredAppEntry &a, const IgnoredAppEntry &b) {
		if (a.displayName != b.displayName) {
			return a.displayName < b.displayName;
		}
		return a.exeKey < b.exeKey;
	});
	return out;
}

void MixerEngine::importIgnoredApps(const std::vector<IgnoredAppEntry> &entries)
{
	std::lock_guard<std::mutex> lock(mutex_);
	ignoredApps_.clear();
	for (const auto &e : entries) {
		if (!e.exeKey.empty()) {
			ignoredApps_[e.exeKey] = e.displayName.empty() ? e.exeKey : e.displayName;
		}
	}
	if (!ignoredApps_.empty()) {
		channels_.erase(std::remove_if(channels_.begin(), channels_.end(),
					       [&](const auto &ch) {
						       return !ch ||
							      ignoredApps_.find(ch->exeKey()) != ignoredApps_.end();
					       }),
				channels_.end());
	}
}

void MixerEngine::setActiveScene(const std::string &sceneKey, const std::string &sceneName,
				 uint32_t transitionDurationMs)
{
	std::lock_guard<std::mutex> lock(mutex_);

	const bool oldWasOverride = isActiveSceneOverrideLocked();
	const std::string oldBucket = oldWasOverride ? activeSceneKey_ : std::string();

	const bool newIsOverride = !sceneKey.empty() && sceneOverrides_.find(sceneKey) != sceneOverrides_.end();
	const std::string newBucket = newIsOverride ? sceneKey : std::string();

	if (newIsOverride && !sceneName.empty()) {
		sceneOverrides_[sceneKey].sceneName = sceneName;
	}

	if (oldBucket != newBucket) {
		syncLiveChannelsToActiveMapLocked();
		activeSceneKey_ = sceneKey;
		activeSceneName_ = sceneName;
		applyActiveProfileMapLocked(transitionDurationMs);
	} else {
		activeSceneKey_ = sceneKey;
		activeSceneName_ = sceneName;
	}
}

std::string MixerEngine::activeSceneKey() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return activeSceneKey_;
}

std::string MixerEngine::activeSceneName() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return activeSceneName_;
}

bool MixerEngine::isActiveSceneOverrideEnabled() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return isActiveSceneOverrideLocked();
}

bool MixerEngine::setActiveSceneOverrideEnabled(bool enabled, uint32_t transitionDurationMs)
{
	std::lock_guard<std::mutex> lock(mutex_);
	if (activeSceneKey_.empty()) {
		return false;
	}

	const bool currentlyEnabled = isActiveSceneOverrideLocked();
	if (currentlyEnabled == enabled) {
		return false;
	}

	if (enabled) {
		// Copy current shared state + live channels as starting point for this scene's separate profile
		syncLiveChannelsToActiveMapLocked();
		SceneOverrideData data;
		data.sceneName = activeSceneName_;
		data.profiles = sharedProfiles_;
		sceneOverrides_[activeSceneKey_] = std::move(data);
	} else {
		// Drop this scene's override and immediately switch back to the shared profile
		sceneOverrides_.erase(activeSceneKey_);
		applyActiveProfileMapLocked(transitionDurationMs);
	}
	return true;
}

bool MixerEngine::removeSceneOverride(const std::string &sceneKey, uint32_t transitionDurationMs)
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto it = sceneOverrides_.find(sceneKey);
	if (it == sceneOverrides_.end()) {
		return false;
	}
	const bool wasActive = (sceneKey == activeSceneKey_);
	sceneOverrides_.erase(it);
	if (wasActive) {
		applyActiveProfileMapLocked(transitionDurationMs);
	}
	return true;
}

bool MixerEngine::copyProfileToScene(const std::string &sourceSceneKey, const std::string &targetSceneKey,
				     const std::string &targetSceneName, uint32_t transitionDurationMs)
{
	if (targetSceneKey.empty()) {
		return false;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	syncLiveChannelsToActiveMapLocked();

	ProfileMap copied;
	if (sourceSceneKey.empty()) {
		copied = sharedProfiles_;
	} else {
		auto srcIt = sceneOverrides_.find(sourceSceneKey);
		if (srcIt != sceneOverrides_.end()) {
			copied = srcIt->second.profiles;
		} else if (sourceSceneKey == activeSceneKey_) {
			// Active scene is currently using the shared profile -> snapshot shared into target
			copied = sharedProfiles_;
		} else {
			return false;
		}
	}

	SceneOverrideData data;
	data.sceneName = targetSceneName;
	data.profiles = std::move(copied);
	sceneOverrides_[targetSceneKey] = std::move(data);

	if (targetSceneKey == activeSceneKey_) {
		applyActiveProfileMapLocked(transitionDurationMs);
	}
	return true;
}

void MixerEngine::saveCurrentAsPreset(const std::string &presetName)
{
	if (presetName.empty()) {
		return;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	syncLiveChannelsToActiveMapLocked();
	presets_[presetName] = activeProfileMapLocked();
}

bool MixerEngine::applyPreset(const std::string &presetName, uint32_t transitionDurationMs)
{
	if (presetName.empty()) {
		return false;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	auto it = presets_.find(presetName);
	if (it == presets_.end()) {
		return false;
	}
	activeProfileMapLocked() = it->second;
	applyActiveProfileMapLocked(transitionDurationMs);
	return true;
}

bool MixerEngine::deletePreset(const std::string &presetName)
{
	if (presetName.empty()) {
		return false;
	}
	std::lock_guard<std::mutex> lock(mutex_);
	return presets_.erase(presetName) > 0;
}

std::vector<MixerPreset> MixerEngine::exportPresets() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	std::vector<MixerPreset> out;
	out.reserve(presets_.size());
	for (const auto &[name, profMap] : presets_) {
		if (name.empty()) {
			continue;
		}
		MixerPreset preset;
		preset.name = name;
		preset.profiles = serializeProfileMapLocked(profMap);
		out.push_back(std::move(preset));
	}
	std::sort(out.begin(), out.end(), [](const MixerPreset &a, const MixerPreset &b) { return a.name < b.name; });
	return out;
}

void MixerEngine::importPresets(const std::vector<MixerPreset> &presets)
{
	std::lock_guard<std::mutex> lock(mutex_);
	presets_.clear();
	for (const auto &entry : presets) {
		if (entry.name.empty()) {
			continue;
		}
		ProfileMap profMap;
		for (const auto &prof : entry.profiles) {
			if (!prof.exeKey.empty()) {
				profMap[prof.exeKey] = prof;
			}
		}
		presets_[entry.name] = std::move(profMap);
	}
}

std::vector<SavedAppProfile> MixerEngine::exportProfiles() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	ProfileMap merged = sharedProfiles_;
	if (!isActiveSceneOverrideLocked()) {
		for (const auto &ch : channels_) {
			if (!ch || ch->exeKey().empty()) {
				continue;
			}
			const auto snap = ch->snapshot();
			SavedAppProfile &prof = merged[ch->exeKey()];
			prof.exeKey = ch->exeKey();
			prof.lastDisplayName = snap.displayName;
			prof.gainDb = snap.gainDb;
			prof.muted = snap.muted;
			if (snap.active) {
				prof.solo = snap.solo;
			}
			prof.pinned = snap.pinned;
		}
	}
	return serializeProfileMapLocked(merged);
}

void MixerEngine::importProfiles(const std::vector<SavedAppProfile> &profiles)
{
	std::lock_guard<std::mutex> lock(mutex_);
	sharedProfiles_.clear();
	for (const auto &prof : profiles) {
		if (prof.exeKey.empty()) {
			continue;
		}
		sharedProfiles_[prof.exeKey] = prof;
	}
	if (!isActiveSceneOverrideLocked()) {
		applyActiveProfileMapLocked();
	}
}

std::vector<SceneAudioProfile> MixerEngine::exportSceneOverrides() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	std::vector<SceneAudioProfile> out;
	out.reserve(sceneOverrides_.size());

	for (const auto &[sceneKey, data] : sceneOverrides_) {
		ProfileMap merged = data.profiles;
		if (sceneKey == activeSceneKey_) {
			for (const auto &ch : channels_) {
				if (!ch || ch->exeKey().empty()) {
					continue;
				}
				const auto snap = ch->snapshot();
				SavedAppProfile &prof = merged[ch->exeKey()];
				prof.exeKey = ch->exeKey();
				prof.lastDisplayName = snap.displayName;
				prof.gainDb = snap.gainDb;
				prof.muted = snap.muted;
				if (snap.active) {
					prof.solo = snap.solo;
				}
				prof.pinned = snap.pinned;
			}
		}

		SceneAudioProfile entry;
		entry.sceneKey = sceneKey;
		entry.sceneName = (sceneKey == activeSceneKey_ && !activeSceneName_.empty()) ? activeSceneName_
											     : data.sceneName;
		entry.profiles = serializeProfileMapLocked(merged);
		out.push_back(std::move(entry));
	}

	std::sort(out.begin(), out.end(), [](const SceneAudioProfile &a, const SceneAudioProfile &b) {
		if (a.sceneName != b.sceneName) {
			return a.sceneName < b.sceneName;
		}
		return a.sceneKey < b.sceneKey;
	});

	return out;
}

void MixerEngine::importSceneOverrides(const std::vector<SceneAudioProfile> &overrides)
{
	std::lock_guard<std::mutex> lock(mutex_);
	sceneOverrides_.clear();
	for (const auto &entry : overrides) {
		if (entry.sceneKey.empty()) {
			continue;
		}
		SceneOverrideData data;
		data.sceneName = entry.sceneName;
		for (const auto &prof : entry.profiles) {
			if (!prof.exeKey.empty()) {
				data.profiles[prof.exeKey] = prof;
			}
		}
		sceneOverrides_[entry.sceneKey] = std::move(data);
	}
	if (isActiveSceneOverrideLocked()) {
		applyActiveProfileMapLocked();
	}
}

std::vector<ChannelSnapshot> MixerEngine::getSnapshots() const
{
	std::vector<std::shared_ptr<AppChannel>> copy;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		copy = channels_;
	}

	std::vector<ChannelSnapshot> snaps;
	snaps.reserve(copy.size());
	for (const auto &ch : copy) {
		snaps.push_back(ch->snapshot());
	}

	std::sort(snaps.begin(), snaps.end(), [](const ChannelSnapshot &a, const ChannelSnapshot &b) {
		if (a.pinned != b.pinned) {
			return a.pinned > b.pinned;
		}
		if (a.active != b.active) {
			return a.active > b.active;
		}
		if (a.displayName != b.displayName) {
			return a.displayName < b.displayName;
		}
		return a.channelId < b.channelId;
	});

	return snaps;
}

void MixerEngine::mixBlock(float *outL, float *outR, size_t frames)
{
	if (!outL || !outR || frames == 0) {
		return;
	}

	std::memset(outL, 0, frames * sizeof(float));
	std::memset(outR, 0, frames * sizeof(float));

	MixerConfig cfg;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		cfg = config_;
		mixScratch_ = channels_;
	}

	bool anySolo = false;
	for (const auto &ch : mixScratch_) {
		if (ch->active() && ch->solo()) {
			anySolo = true;
			break;
		}
	}

	bool anyAudioMixed = false;
	const float masterGain = dbToLinear(cfg.masterGainDb);
	for (auto &ch : mixScratch_) {
		if (ch->active()) {
			if (ch->mixInto(outL, outR, frames, anySolo, masterGain, sampleRate_)) {
				anyAudioMixed = true;
			}
		}
	}

	float masterPeak = 0.0f;
	if (anyAudioMixed) {
		if (cfg.softLimiterEnabled) {
			for (size_t i = 0; i < frames; ++i) {
				outL[i] = softLimitSample(outL[i]);
				outR[i] = softLimitSample(outR[i]);
				masterPeak = std::max(masterPeak, std::max(std::fabs(outL[i]), std::fabs(outR[i])));
			}
		} else {
			for (size_t i = 0; i < frames; ++i) {
				masterPeak = std::max(masterPeak, std::max(std::fabs(outL[i]), std::fabs(outR[i])));
			}
		}
	}

	if (!anyAudioMixed && smoothMasterDb_ <= kMinDb) {
		return;
	}

	const float blockSec = static_cast<float>(frames) / static_cast<float>(sampleRate_);
	const float instantDb = linearToDb(masterPeak);
	if (instantDb >= smoothMasterDb_) {
		smoothMasterDb_ = instantDb;
	} else {
		smoothMasterDb_ = std::max(kMinDb, smoothMasterDb_ - 24.0f * blockSec);
	}
	masterPeakDb_.store(smoothMasterDb_, std::memory_order_relaxed);
}

} // namespace obs_app_mixer
