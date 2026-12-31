#include "obs/mixer-source.hpp"
#include "obs/source-registry.hpp"
#include "plugin-support.h"

#include <obs-frontend-api.h>
#include <util/platform.h>

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#include <avrt.h>

#ifndef CREATE_WAITABLE_TIMER_HIGH_RESOLUTION
#define CREATE_WAITABLE_TIMER_HIGH_RESOLUTION 0x00000002
#endif

#include <algorithm>
#include <atomic>
#include <cmath>

namespace obs_app_mixer {

namespace {

constexpr const char *kPropAutoInclude = "auto_include_new_apps";
constexpr const char *kPropSoftLimiter = "soft_limiter";
constexpr const char *kPropExtendedBoost = "extended_boost_30db";
constexpr const char *kPropDeviceScope = "device_scope";
constexpr const char *kPropProfiles = "app_profiles";
constexpr const char *kPropSceneOverrides = "scene_overrides";
constexpr const char *kPropIgnoredApps = "ignored_apps";
constexpr const char *kPropPresets = "mixer_presets";
constexpr const char *kPresetName = "preset_name";

constexpr const char *kProfExeKey = "exe_key";
constexpr const char *kProfDisplayName = "display_name";
constexpr const char *kProfGainDb = "gain_db";
constexpr const char *kProfMuted = "muted";
constexpr const char *kProfSolo = "solo";
constexpr const char *kProfPinned = "pinned";

constexpr const char *kSceneKey = "scene_key";
constexpr const char *kSceneName = "scene_name";

std::atomic<uint64_t> gNextInstanceId{1};

struct SourceWrapper {
	std::shared_ptr<MixerSourceController> controller;
};

std::vector<SavedAppProfile> parseProfilesArray(obs_data_array_t *arr)
{
	std::vector<SavedAppProfile> profiles;
	if (!arr) {
		return profiles;
	}
	const size_t count = obs_data_array_count(arr);
	profiles.reserve(count);
	for (size_t i = 0; i < count; ++i) {
		obs_data_t *item = obs_data_array_item(arr, i);
		if (!item) {
			continue;
		}
		SavedAppProfile prof;
		const char *key = obs_data_get_string(item, kProfExeKey);
		const char *disp = obs_data_get_string(item, kProfDisplayName);
		prof.exeKey = key ? key : "";
		prof.lastDisplayName = disp ? disp : "";
		prof.gainDb = static_cast<float>(obs_data_get_double(item, kProfGainDb));
		prof.muted = obs_data_get_bool(item, kProfMuted);
		prof.solo = obs_data_get_bool(item, kProfSolo);
		prof.pinned = obs_data_get_bool(item, kProfPinned);
		if (!prof.exeKey.empty()) {
			profiles.push_back(std::move(prof));
		}
		obs_data_release(item);
	}
	return profiles;
}

obs_data_array_t *serializeProfilesArray(const std::vector<SavedAppProfile> &profiles)
{
	obs_data_array_t *arr = obs_data_array_create();
	for (const auto &prof : profiles) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, kProfExeKey, prof.exeKey.c_str());
		obs_data_set_string(item, kProfDisplayName, prof.lastDisplayName.c_str());
		obs_data_set_double(item, kProfGainDb, static_cast<double>(prof.gainDb));
		obs_data_set_bool(item, kProfMuted, prof.muted);
		obs_data_set_bool(item, kProfSolo, prof.solo);
		obs_data_set_bool(item, kProfPinned, prof.pinned);
		obs_data_array_push_back(arr, item);
		obs_data_release(item);
	}
	return arr;
}

bool queryCurrentObsScene(std::string &outKey, std::string &outName)
{
	obs_source_t *sceneSrc = obs_frontend_get_current_scene();
	if (!sceneSrc) {
		return false;
	}
	const char *uuid = obs_source_get_uuid(sceneSrc);
	const char *name = obs_source_get_name(sceneSrc);
	outName = name ? std::string(name) : std::string();
	outKey = (uuid && uuid[0] != '\0') ? std::string(uuid) : outName;
	obs_source_release(sceneSrc);
	return !outKey.empty();
}

uint32_t queryObsSampleRate()
{
	audio_t *audio = obs_get_audio();
	if (audio) {
		const uint32_t rate = audio_output_get_sample_rate(audio);
		if (rate >= 8000 && rate <= 192000) {
			return rate;
		}
	}
	return 48000;
}

} // namespace

MixerSourceController::MixerSourceController(uint64_t instanceId, obs_source_t *source, obs_data_t *settings)
	: instanceId_(instanceId),
	  sampleRate_(queryObsSampleRate()),
	  source_(source),
	  engine_(sampleRate_),
	  watcher_(engine_, sampleRate_)
{
	if (settings) {
		applySettings(settings, true);
	}
}

MixerSourceController::~MixerSourceController()
{
	shutdown();
}

std::string MixerSourceController::sourceName() const
{
	std::lock_guard<std::mutex> lock(sourceMutex_);
	if (!source_) {
		return {};
	}
	const char *name = obs_source_get_name(source_);
	return name ? std::string(name) : std::string();
}

obs_source_t *MixerSourceController::getSourceRef() const
{
	std::lock_guard<std::mutex> lock(sourceMutex_);
	return source_ ? obs_source_get_ref(source_) : nullptr;
}

void MixerSourceController::start()
{
	if (running_.exchange(true, std::memory_order_acq_rel)) {
		return;
	}
	watcher_.start();
	mixerThread_ = std::thread(&MixerSourceController::mixerThreadMain, this);
}

void MixerSourceController::shutdown()
{
	alive_.store(false, std::memory_order_release);

	{
		std::lock_guard<std::mutex> lock(sourceMutex_);
		source_ = nullptr;
	}

	if (running_.exchange(false, std::memory_order_acq_rel)) {
		if (mixerThread_.joinable()) {
			mixerThread_.join();
		}
	}
	watcher_.stop();
}

void MixerSourceController::applySettings(obs_data_t *settings, bool loadProfiles)
{
	if (!settings) {
		return;
	}

	MixerConfig cfg = engine_.config();
	cfg.autoIncludeNewApps = obs_data_get_bool(settings, kPropAutoInclude);
	cfg.softLimiterEnabled = obs_data_get_bool(settings, kPropSoftLimiter);
	cfg.extendedBoostEnabled = obs_data_get_bool(settings, kPropExtendedBoost);
	engine_.setConfig(cfg);

	const int scopeInt = static_cast<int>(obs_data_get_int(settings, kPropDeviceScope));
	if (scopeInt >= 0 && scopeInt <= 2) {
		watcher_.setDeviceScope(static_cast<win::DeviceScope>(scopeInt));
	}

	if (loadProfiles) {
		obs_data_array_t *ignoredArr = obs_data_get_array(settings, kPropIgnoredApps);
		if (ignoredArr) {
			const size_t count = obs_data_array_count(ignoredArr);
			std::vector<IgnoredAppEntry> entries;
			entries.reserve(count);
			for (size_t i = 0; i < count; ++i) {
				obs_data_t *item = obs_data_array_item(ignoredArr, i);
				if (!item) {
					continue;
				}
				const char *key = obs_data_get_string(item, kProfExeKey);
				const char *disp = obs_data_get_string(item, kProfDisplayName);
				if (key && key[0] != '\0') {
					entries.push_back(IgnoredAppEntry{key, disp ? disp : ""});
				}
				obs_data_release(item);
			}
			obs_data_array_release(ignoredArr);
			engine_.importIgnoredApps(entries);
		}

		obs_data_array_t *arr = obs_data_get_array(settings, kPropProfiles);
		if (arr) {
			engine_.importProfiles(parseProfilesArray(arr));
			obs_data_array_release(arr);
		}

		obs_data_array_t *sceneArr = obs_data_get_array(settings, kPropSceneOverrides);
		if (sceneArr) {
			const size_t sceneCount = obs_data_array_count(sceneArr);
			std::vector<SceneAudioProfile> overrides;
			overrides.reserve(sceneCount);
			for (size_t i = 0; i < sceneCount; ++i) {
				obs_data_t *sceneItem = obs_data_array_item(sceneArr, i);
				if (!sceneItem) {
					continue;
				}
				SceneAudioProfile entry;
				const char *sKey = obs_data_get_string(sceneItem, kSceneKey);
				const char *sName = obs_data_get_string(sceneItem, kSceneName);
				entry.sceneKey = sKey ? sKey : "";
				entry.sceneName = sName ? sName : "";

				obs_data_array_t *profArr = obs_data_get_array(sceneItem, kPropProfiles);
				if (profArr) {
					entry.profiles = parseProfilesArray(profArr);
					obs_data_array_release(profArr);
				}

				if (!entry.sceneKey.empty()) {
					overrides.push_back(std::move(entry));
				}
				obs_data_release(sceneItem);
			}
			obs_data_array_release(sceneArr);
			engine_.importSceneOverrides(overrides);
		}

		obs_data_array_t *presetArr = obs_data_get_array(settings, kPropPresets);
		if (presetArr) {
			const size_t presetCount = obs_data_array_count(presetArr);
			std::vector<MixerPreset> presets;
			presets.reserve(presetCount);
			for (size_t i = 0; i < presetCount; ++i) {
				obs_data_t *presetItem = obs_data_array_item(presetArr, i);
				if (!presetItem) {
					continue;
				}
				MixerPreset entry;
				const char *pName = obs_data_get_string(presetItem, kPresetName);
				entry.name = pName ? pName : "";
				obs_data_array_t *profArr = obs_data_get_array(presetItem, kPropProfiles);
				if (profArr) {
					entry.profiles = parseProfilesArray(profArr);
					obs_data_array_release(profArr);
				}
				if (!entry.name.empty()) {
					presets.push_back(std::move(entry));
				}
				obs_data_release(presetItem);
			}
			obs_data_array_release(presetArr);
			engine_.importPresets(presets);
		}

		std::string curSceneKey;
		std::string curSceneName;
		if (queryCurrentObsScene(curSceneKey, curSceneName)) {
			engine_.setActiveScene(curSceneKey, curSceneName);
		}
	}
}

void MixerSourceController::saveToSettings(obs_data_t *settings) const
{
	if (!settings) {
		return;
	}

	const MixerConfig cfg = engine_.config();
	obs_data_set_bool(settings, kPropAutoInclude, cfg.autoIncludeNewApps);
	obs_data_set_bool(settings, kPropSoftLimiter, cfg.softLimiterEnabled);
	obs_data_set_bool(settings, kPropExtendedBoost, cfg.extendedBoostEnabled);
	obs_data_set_int(settings, kPropDeviceScope, static_cast<long long>(watcher_.deviceScope()));

	obs_data_array_t *arr = serializeProfilesArray(engine_.exportProfiles());
	obs_data_set_array(settings, kPropProfiles, arr);
	obs_data_array_release(arr);

	const std::vector<SceneAudioProfile> overrides = engine_.exportSceneOverrides();
	obs_data_array_t *sceneArr = obs_data_array_create();
	for (const auto &entry : overrides) {
		obs_data_t *sceneItem = obs_data_create();
		obs_data_set_string(sceneItem, kSceneKey, entry.sceneKey.c_str());
		obs_data_set_string(sceneItem, kSceneName, entry.sceneName.c_str());
		obs_data_array_t *profArr = serializeProfilesArray(entry.profiles);
		obs_data_set_array(sceneItem, kPropProfiles, profArr);
		obs_data_array_release(profArr);
		obs_data_array_push_back(sceneArr, sceneItem);
		obs_data_release(sceneItem);
	}
	obs_data_set_array(settings, kPropSceneOverrides, sceneArr);
	obs_data_array_release(sceneArr);

	const std::vector<IgnoredAppEntry> ignored = engine_.listIgnoredApps();
	obs_data_array_t *ignoredArr = obs_data_array_create();
	for (const auto &entry : ignored) {
		obs_data_t *item = obs_data_create();
		obs_data_set_string(item, kProfExeKey, entry.exeKey.c_str());
		obs_data_set_string(item, kProfDisplayName, entry.displayName.c_str());
		obs_data_array_push_back(ignoredArr, item);
		obs_data_release(item);
	}
	obs_data_set_array(settings, kPropIgnoredApps, ignoredArr);
	obs_data_array_release(ignoredArr);

	const std::vector<MixerPreset> presets = engine_.exportPresets();
	obs_data_array_t *presetArr = obs_data_array_create();
	for (const auto &entry : presets) {
		obs_data_t *presetItem = obs_data_create();
		obs_data_set_string(presetItem, kPresetName, entry.name.c_str());
		obs_data_array_t *profArr = serializeProfilesArray(entry.profiles);
		obs_data_set_array(presetItem, kPropProfiles, profArr);
		obs_data_array_release(profArr);
		obs_data_array_push_back(presetArr, presetItem);
		obs_data_release(presetItem);
	}
	obs_data_set_array(settings, kPropPresets, presetArr);
	obs_data_array_release(presetArr);
}

void MixerSourceController::persistNow()
{
	std::lock_guard<std::mutex> lock(sourceMutex_);
	if (!source_) {
		return;
	}
	obs_data_t *settings = obs_source_get_settings(source_);
	if (settings) {
		saveToSettings(settings);
		obs_data_release(settings);
	}
}

void MixerSourceController::setAutoIncludeNewApps(bool enabled)
{
	MixerConfig cfg = engine_.config();
	cfg.autoIncludeNewApps = enabled;
	engine_.setConfig(cfg);
	persistNow();
}

void MixerSourceController::setSoftLimiterEnabled(bool enabled)
{
	MixerConfig cfg = engine_.config();
	cfg.softLimiterEnabled = enabled;
	engine_.setConfig(cfg);
	persistNow();
}

void MixerSourceController::setExtendedBoostEnabled(bool enabled)
{
	MixerConfig cfg = engine_.config();
	cfg.extendedBoostEnabled = enabled;
	engine_.setConfig(cfg);
	persistNow();
}

void MixerSourceController::setDeviceScope(win::DeviceScope scope)
{
	watcher_.setDeviceScope(scope);
	persistNow();
}

void MixerSourceController::setChannelGainDb(const std::string &channelId, float db)
{
	engine_.setChannelGainDb(channelId, db);
	persistNow();
}

void MixerSourceController::setChannelMuted(const std::string &channelId, bool muted)
{
	engine_.setChannelMuted(channelId, muted);
	persistNow();
}

void MixerSourceController::setChannelSolo(const std::string &channelId, bool solo)
{
	engine_.setChannelSolo(channelId, solo);
	persistNow();
}

void MixerSourceController::setChannelPinned(const std::string &channelId, bool pinned)
{
	engine_.setChannelPinned(channelId, pinned);
	persistNow();
}

void MixerSourceController::removeOfflineChannel(const std::string &channelId)
{
	engine_.removeOfflineChannel(channelId);
	persistNow();
}

void MixerSourceController::resetAllLevels()
{
	engine_.resetAllLevels();
	persistNow();
}

void MixerSourceController::ignoreApp(const std::string &exeKey, const std::string &displayName)
{
	engine_.ignoreApp(exeKey, displayName);
	persistNow();
	watcher_.triggerRescan();
}

void MixerSourceController::unignoreApp(const std::string &exeKey)
{
	engine_.unignoreApp(exeKey);
	persistNow();
	watcher_.triggerRescan();
}

void MixerSourceController::clearIgnoredApps()
{
	engine_.clearIgnoredApps();
	persistNow();
	watcher_.triggerRescan();
}

void MixerSourceController::setActiveScene(const std::string &sceneKey, const std::string &sceneName,
					   uint32_t transitionDurationMs)
{
	engine_.setActiveScene(sceneKey, sceneName, transitionDurationMs);
}

void MixerSourceController::setActiveSceneOverrideEnabled(bool enabled, uint32_t transitionDurationMs)
{
	if (engine_.setActiveSceneOverrideEnabled(enabled, transitionDurationMs)) {
		persistNow();
	}
}

void MixerSourceController::removeSceneOverride(const std::string &sceneKey, uint32_t transitionDurationMs)
{
	if (engine_.removeSceneOverride(sceneKey, transitionDurationMs)) {
		persistNow();
	}
}

bool MixerSourceController::copyProfileToScene(const std::string &sourceSceneKey, const std::string &targetSceneKey,
					       const std::string &targetSceneName, uint32_t transitionDurationMs)
{
	if (engine_.copyProfileToScene(sourceSceneKey, targetSceneKey, targetSceneName, transitionDurationMs)) {
		persistNow();
		return true;
	}
	return false;
}

void MixerSourceController::saveCurrentAsPreset(const std::string &presetName)
{
	engine_.saveCurrentAsPreset(presetName);
	persistNow();
}

bool MixerSourceController::applyPreset(const std::string &presetName, uint32_t transitionDurationMs)
{
	if (engine_.applyPreset(presetName, transitionDurationMs)) {
		persistNow();
		return true;
	}
	return false;
}

bool MixerSourceController::deletePreset(const std::string &presetName)
{
	if (engine_.deletePreset(presetName)) {
		persistNow();
		return true;
	}
	return false;
}

void MixerSourceController::addManualWindowPid(uint32_t pid)
{
	watcher_.addManualPid(pid);
}

void MixerSourceController::triggerRescan()
{
	watcher_.triggerRescan();
}

std::vector<win::WindowEntry> MixerSourceController::listOpenWindows() const
{
	return watcher_.listOpenWindows();
}

void MixerSourceController::mixerThreadMain()
{
	DWORD taskIndex = 0;
	HANDLE mmcssHandle = AvSetMmThreadCharacteristicsW(L"Pro Audio", &taskIndex);

	// 20 ms audio block (960 frames @ 48 kHz, 882 frames @ 44.1 kHz — matches OBS ~21.3 ms audio frames with half the wakeups)
	const size_t blockFrames = std::max<size_t>(256, static_cast<size_t>(sampleRate_) / 50);

	std::vector<float> leftBuf(blockFrames, 0.0f);
	std::vector<float> rightBuf(blockFrames, 0.0f);

	HANDLE timer =
		CreateWaitableTimerExW(nullptr, nullptr, CREATE_WAITABLE_TIMER_HIGH_RESOLUTION, TIMER_ALL_ACCESS);
	if (!timer) {
		timer = CreateWaitableTimerW(nullptr, FALSE, nullptr);
	}

	uint64_t baseNs = os_gettime_ns();
	uint64_t totalFrames = 0;

	while (running_.load(std::memory_order_acquire)) {
		const uint64_t targetNs =
			baseNs + (totalFrames * 1'000'000'000ULL) / static_cast<uint64_t>(sampleRate_);
		const uint64_t nowNs = os_gettime_ns();

		if (nowNs + 80'000'000ULL < targetNs || nowNs > targetNs + 80'000'000ULL) {
			// Resync after system sleep or large scheduling pause
			baseNs = nowNs;
			totalFrames = 0;
		} else if (targetNs > nowNs) {
			const uint64_t waitNs = targetNs - nowNs;
			if (timer) {
				LARGE_INTEGER dueTime;
				dueTime.QuadPart = -static_cast<LONGLONG>(waitNs / 100ULL);
				if (dueTime.QuadPart < 0 &&
				    SetWaitableTimer(timer, &dueTime, 0, nullptr, nullptr, FALSE)) {
					WaitForSingleObject(timer, 50);
				}
			} else {
				os_sleepto_ns(targetNs);
			}
		}

		if (!running_.load(std::memory_order_acquire)) {
			break;
		}

		const uint64_t frameTimestampNs =
			baseNs + (totalFrames * 1'000'000'000ULL) / static_cast<uint64_t>(sampleRate_);
		engine_.mixBlock(leftBuf.data(), rightBuf.data(), blockFrames);

		obs_source_audio audio = {};
		audio.data[0] = reinterpret_cast<const uint8_t *>(leftBuf.data());
		audio.data[1] = reinterpret_cast<const uint8_t *>(rightBuf.data());
		audio.frames = static_cast<uint32_t>(blockFrames);
		audio.speakers = SPEAKERS_STEREO;
		audio.format = AUDIO_FORMAT_FLOAT_PLANAR;
		audio.samples_per_sec = sampleRate_;
		audio.timestamp = frameTimestampNs;

		{
			std::lock_guard<std::mutex> lock(sourceMutex_);
			if (source_) {
				obs_source_output_audio(source_, &audio);
			}
		}

		totalFrames += blockFrames;
	}

	if (timer) {
		CloseHandle(timer);
	}
	if (mmcssHandle) {
		AvRevertMmThreadCharacteristics(mmcssHandle);
	}
}

namespace {

const char *mixerSourceGetName(void *)
{
	return obs_module_text("Source.Name");
}

void mixerSourceGetDefaults(obs_data_t *settings)
{
	obs_data_set_default_bool(settings, kPropAutoInclude, true);
	obs_data_set_default_bool(settings, kPropSoftLimiter, true);
	obs_data_set_default_bool(settings, kPropExtendedBoost, false);
	obs_data_set_default_int(settings, kPropDeviceScope,
				 static_cast<long long>(win::DeviceScope::DefaultAndCommunications));
}

obs_properties_t *mixerSourceGetProperties(void *)
{
	obs_properties_t *props = obs_properties_create();

	obs_property_t *scopeProp = obs_properties_add_list(props, kPropDeviceScope,
							    obs_module_text("Prop.DeviceScope"), OBS_COMBO_TYPE_LIST,
							    OBS_COMBO_FORMAT_INT);
	obs_property_list_add_int(scopeProp, obs_module_text("Prop.DeviceScope.DefaultAndComm"),
				  static_cast<long long>(win::DeviceScope::DefaultAndCommunications));
	obs_property_list_add_int(scopeProp, obs_module_text("Prop.DeviceScope.DefaultOnly"),
				  static_cast<long long>(win::DeviceScope::DefaultOnly));
	obs_property_list_add_int(scopeProp, obs_module_text("Prop.DeviceScope.AllRender"),
				  static_cast<long long>(win::DeviceScope::AllRenderDevices));

	obs_properties_add_bool(props, kPropAutoInclude, obs_module_text("Prop.AutoIncludeNewApps"));
	obs_properties_add_bool(props, kPropSoftLimiter, obs_module_text("Prop.SoftLimiter"));
	obs_properties_add_bool(props, kPropExtendedBoost, obs_module_text("Prop.ExtendedBoost"));

	obs_properties_add_text(props, "dock_hint", obs_module_text("Prop.DockHint"), OBS_TEXT_INFO);

	return props;
}

void *mixerSourceCreate(obs_data_t *settings, obs_source_t *source)
{
	auto *wrapper = new SourceWrapper();
	const uint64_t id = gNextInstanceId.fetch_add(1, std::memory_order_relaxed);
	wrapper->controller = std::make_shared<MixerSourceController>(id, source, settings);
	wrapper->controller->start();
	SourceRegistry::instance().registerController(wrapper->controller);
	obs_log(LOG_INFO, "Created Desktop App Mixer source instance #%llu", static_cast<unsigned long long>(id));
	return wrapper;
}

void mixerSourceDestroy(void *data)
{
	auto *wrapper = static_cast<SourceWrapper *>(data);
	if (!wrapper) {
		return;
	}
	if (wrapper->controller) {
		const uint64_t id = wrapper->controller->instanceId();
		SourceRegistry::instance().unregisterController(id);
		wrapper->controller->shutdown();
		wrapper->controller.reset();
		obs_log(LOG_INFO, "Destroyed Desktop App Mixer source instance #%llu",
			static_cast<unsigned long long>(id));
	}
	delete wrapper;
}

void mixerSourceUpdate(void *data, obs_data_t *settings)
{
	auto *wrapper = static_cast<SourceWrapper *>(data);
	if (wrapper && wrapper->controller) {
		wrapper->controller->applySettings(settings, false);
	}
}

void mixerSourceSave(void *data, obs_data_t *settings)
{
	auto *wrapper = static_cast<SourceWrapper *>(data);
	if (wrapper && wrapper->controller) {
		wrapper->controller->saveToSettings(settings);
	}
}

} // namespace

void registerMixerSource()
{
	obs_source_info info = {};
	info.id = kMixerSourceId;
	info.type = OBS_SOURCE_TYPE_INPUT;
	info.output_flags = OBS_SOURCE_AUDIO;
	info.get_name = mixerSourceGetName;
	info.create = mixerSourceCreate;
	info.destroy = mixerSourceDestroy;
	info.get_defaults = mixerSourceGetDefaults;
	info.get_properties = mixerSourceGetProperties;
	info.update = mixerSourceUpdate;
	info.save = mixerSourceSave;
	info.icon_type = OBS_ICON_TYPE_AUDIO_OUTPUT;

	obs_register_source(&info);
}

} // namespace obs_app_mixer
