#pragma once

#include "core/app-channel.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <atomic>
#include <cstdint>
#include <functional>
#include <memory>
#include <thread>

namespace obs_app_mixer::win {

// Captures audio of a specific Windows process tree via WASAPI Process Loopback
// (AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK, Windows 10 20348+ / Windows 11).
class ProcessCapture {
public:
	using ExitCallback = std::function<void(uint32_t pid)>;

	ProcessCapture(uint32_t pid, uint32_t sampleRate, std::shared_ptr<AppChannel> channel,
		       ExitCallback onProcessExited = {});
	~ProcessCapture();

	ProcessCapture(const ProcessCapture &) = delete;
	ProcessCapture &operator=(const ProcessCapture &) = delete;

	void start();
	void stop();

	uint32_t pid() const noexcept { return pid_; }
	bool isRunning() const noexcept { return running_.load(std::memory_order_acquire); }

private:
	void threadMain();

	uint32_t pid_ = 0;
	uint32_t sampleRate_ = 48000;
	std::shared_ptr<AppChannel> channel_;
	ExitCallback onProcessExited_;

	HANDLE stopEvent_ = nullptr;
	std::atomic<bool> running_{false};
	std::thread thread_;
};

} // namespace obs_app_mixer::win
