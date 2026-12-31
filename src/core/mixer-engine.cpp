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

void MixerEngine::setConfig(const MixerConfig &cfg)
{
	std::lock_guard<std::mutex> lock(mutex_);
	config_ = cfg;
	config_.masterGainDb = std::clamp(config_.masterGainDb, kMinDb, kMaxDb);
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

	// 1. Check if this exact PID is already tracked
	for (auto &ch : channels_) {
		if (meta.pid != 0 && ch->pid() == meta.pid) {
			ch->updateMetadata(meta);
			ch->setActive(true);
			return ch;
		}
	}

	// 2. Check if there is an offline (pid == 0) pinned channel for the same exeKey to reattach to
	for (auto &ch : channels_) {
		if (ch->exeKey() == meta.exeKey && ch->pid() == 0) {
			ch->setPid(meta.pid);
			ch->updateMetadata(meta);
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
	bool initPinned = false;

	const ProfileMap &activeProfiles = activeProfileMapLocked();
	auto profIt = activeProfiles.find(meta.exeKey);
	if (profIt != activeProfiles.end()) {
		initGainDb = profIt->second.gainDb;
		initMuted = profIt->second.muted;
		initPinned = profIt->second.pinned;
	}

	std::string id = makeChannelId(meta.exeKey, meta.pid, hasLiveSibling);
	// Ensure uniqueness even in edge cases
	while (std::any_of(channels_.begin(), channels_.end(),
			   [&](const auto &c) { return c->channelId() == id; })) {
		id += "_" + std::to_string(meta.pid);
	}

	auto channel = std::make_shared<AppChannel>(id, meta, initGainDb, initMuted, initPinned);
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
	channels_.erase(
		std::remove_if(channels_.begin(), channels_.end(),
			       [](const auto &ch) { return !ch || !ch->active(); }),
		channels_.end());

	// Update all live channels to match the target profile bucket (or defaults if absent)
	for (auto &ch : channels_) {
		if (!ch) {
			continue;
		}
		auto it = targetMap.find(ch->exeKey());
		if (it != targetMap.end()) {
			ch->setGainDb(it->second.gainDb);
			ch->setMuted(it->second.muted);
			ch->setPinned(it->second.pinned);
		} else {
			ch->setGainDb(0.0f);
			ch->setMuted(defaultMuted);
			ch->setPinned(false);
		}
		ch->setSolo(false);
		ch->triggerFadeMs(fadeDurationMs);
	}

	// Re-create offline pinned channels defined in the target profile bucket
	for (const auto &[key, prof] : targetMap) {
		if (!prof.pinned || key.empty()) {
			continue;
		}
		const bool alreadyLive = std::any_of(channels_.begin(), channels_.end(), [&](const auto &c) {
			return c && c->exeKey() == key;
		});
		if (!alreadyLive) {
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
		if (std::fabs(prof.gainDb) > 0.05f || prof.muted != defaultMuted || prof.pinned) {
			out.push_back(prof);
		}
	}
	return out;
}

void MixerEngine::setChannelGainDb(const std::string &channelId, float db)
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (auto &ch : channels_) {
		if (ch->channelId() == channelId) {
			ch->setGainDb(db);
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
	for (auto &ch : channels_) {
		if (ch->channelId() == channelId) {
			ch->setSolo(solo);
			ch->triggerFadeMs(0);
			return;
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

	const float masterGain = dbToLinear(cfg.masterGainDb);
	for (auto &ch : mixScratch_) {
		if (ch->active()) {
			ch->mixInto(outL, outR, frames, anySolo, masterGain, sampleRate_);
		}
	}

	float masterPeak = 0.0f;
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
