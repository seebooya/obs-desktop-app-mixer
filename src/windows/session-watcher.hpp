#pragma once

#include "core/mixer-engine.hpp"
#include "windows/process-capture.hpp"
#include "windows/win-utils.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <memory>
#include <mutex>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace obs_app_mixer::win {

enum class DeviceScope : int {
	DefaultAndCommunications = 0,
	DefaultOnly = 1,
	AllRenderDevices = 2,
};

// Watches Windows audio sessions across render endpoints and automatically manages
// per-process WASAPI Process Loopback captures fed into MixerEngine.
class SessionWatcher {
public:
	SessionWatcher(MixerEngine &engine, uint32_t sampleRate);
	~SessionWatcher();

	SessionWatcher(const SessionWatcher &) = delete;
	SessionWatcher &operator=(const SessionWatcher &) = delete;

	void start();
	void stop();

	void setDeviceScope(DeviceScope scope);
	DeviceScope deviceScope() const noexcept;

	// Manually add/remove a window's PID so the user can pre-configure an app before it makes sound.
	void addManualPid(uint32_t pid);
	void removeManualPid(uint32_t pid);

	// Requests an immediate rescan of sessions & windows.
	void triggerRescan();

	// Enumerates currently open desktop windows (for the "+ Add Window" UI menu).
	std::vector<WindowEntry> listOpenWindows() const;

private:
	void threadMain();

	MixerEngine &engine_;
	uint32_t sampleRate_ = 48000;
	uint32_t selfPid_ = 0;

	std::atomic<int> deviceScope_{static_cast<int>(DeviceScope::DefaultAndCommunications)};
	std::atomic<bool> running_{false};
	std::atomic<bool> devicesDirty_{true};

	HANDLE stopEvent_ = nullptr;
	HANDLE wakeEvent_ = nullptr;

	mutable std::mutex manualMutex_;
	std::unordered_set<uint32_t> manualPids_;

	std::thread thread_;
};

} // namespace obs_app_mixer::win
