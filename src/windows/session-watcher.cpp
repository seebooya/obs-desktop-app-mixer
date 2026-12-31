#include "windows/session-watcher.hpp"

#include "core/process-tree.hpp"
#include <obs-module.h>
#include "plugin-support.h"

#include <audiopolicy.h>
#include <mmdeviceapi.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <algorithm>
#include <unordered_map>
#include <unordered_set>

namespace obs_app_mixer::win {

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::FtmBase;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

namespace {

class DeviceNotificationClient final
	: public RuntimeClass<RuntimeClassFlags<ClassicCom>, FtmBase, IMMNotificationClient> {
public:
	DeviceNotificationClient(HANDLE wakeEvent, std::atomic<bool> &dirtyFlag)
		: wakeEvent_(wakeEvent),
		  dirtyFlag_(dirtyFlag)
	{
	}

	STDMETHOD(OnDeviceStateChanged)(LPCWSTR, DWORD) override
	{
		signalDirty();
		return S_OK;
	}
	STDMETHOD(OnDeviceAdded)(LPCWSTR) override
	{
		signalDirty();
		return S_OK;
	}
	STDMETHOD(OnDeviceRemoved)(LPCWSTR) override
	{
		signalDirty();
		return S_OK;
	}
	STDMETHOD(OnDefaultDeviceChanged)(EDataFlow flow, ERole, LPCWSTR) override
	{
		if (flow == eRender || flow == eAll) {
			signalDirty();
		}
		return S_OK;
	}
	STDMETHOD(OnPropertyValueChanged)(LPCWSTR, const PROPERTYKEY) override { return S_OK; }

private:
	void signalDirty()
	{
		dirtyFlag_.store(true, std::memory_order_release);
		if (wakeEvent_) {
			SetEvent(wakeEvent_);
		}
	}

	HANDLE wakeEvent_ = nullptr;
	std::atomic<bool> &dirtyFlag_;
};

class SessionNotificationClient final
	: public RuntimeClass<RuntimeClassFlags<ClassicCom>, FtmBase, IAudioSessionNotification> {
public:
	explicit SessionNotificationClient(HANDLE wakeEvent) : wakeEvent_(wakeEvent) {}

	STDMETHOD(OnSessionCreated)(IAudioSessionControl *) override
	{
		if (wakeEvent_) {
			SetEvent(wakeEvent_);
		}
		return S_OK;
	}

private:
	HANDLE wakeEvent_ = nullptr;
};

struct WatchedManager {
	ComPtr<IAudioSessionManager2> manager;
	ComPtr<SessionNotificationClient> listener;
};

void clearWatchedManagers(std::vector<WatchedManager> &managers)
{
	for (auto &wm : managers) {
		if (wm.manager && wm.listener) {
			wm.manager->UnregisterSessionNotification(wm.listener.Get());
		}
	}
	managers.clear();
}

void attachDeviceManager(IMMDevice *device, HANDLE wakeEvent, std::unordered_set<std::wstring> &seenIds,
			 std::vector<WatchedManager> &outManagers)
{
	if (!device) {
		return;
	}
	LPWSTR rawId = nullptr;
	if (SUCCEEDED(device->GetId(&rawId)) && rawId) {
		std::wstring id(rawId);
		CoTaskMemFree(rawId);
		if (!seenIds.insert(id).second) {
			return;
		}
	}

	ComPtr<IAudioSessionManager2> mgr;
	if (FAILED(device->Activate(__uuidof(IAudioSessionManager2), CLSCTX_ALL, nullptr,
				    reinterpret_cast<void **>(mgr.GetAddressOf()))) ||
	    !mgr) {
		return;
	}

	ComPtr<SessionNotificationClient> listener = Make<SessionNotificationClient>(wakeEvent);
	if (SUCCEEDED(mgr->RegisterSessionNotification(listener.Get()))) {
		outManagers.push_back(WatchedManager{std::move(mgr), std::move(listener)});
	} else {
		outManagers.push_back(WatchedManager{std::move(mgr), nullptr});
	}
}

void rebuildWatchedManagers(IMMDeviceEnumerator *enumerator, DeviceScope scope, HANDLE wakeEvent,
			    std::vector<WatchedManager> &managers)
{
	clearWatchedManagers(managers);
	if (!enumerator) {
		return;
	}

	std::unordered_set<std::wstring> seenIds;

	if (scope == DeviceScope::DefaultOnly || scope == DeviceScope::DefaultAndCommunications) {
		ComPtr<IMMDevice> consoleDev;
		if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eConsole, &consoleDev))) {
			attachDeviceManager(consoleDev.Get(), wakeEvent, seenIds, managers);
		}
		if (scope == DeviceScope::DefaultAndCommunications) {
			ComPtr<IMMDevice> commDev;
			if (SUCCEEDED(enumerator->GetDefaultAudioEndpoint(eRender, eCommunications, &commDev))) {
				attachDeviceManager(commDev.Get(), wakeEvent, seenIds, managers);
			}
		}
	} else {
		ComPtr<IMMDeviceCollection> collection;
		if (SUCCEEDED(enumerator->EnumAudioEndpoints(eRender, DEVICE_STATE_ACTIVE, &collection)) &&
		    collection) {
			UINT count = 0;
			collection->GetCount(&count);
			for (UINT i = 0; i < count; ++i) {
				ComPtr<IMMDevice> dev;
				if (SUCCEEDED(collection->Item(i, &dev))) {
					attachDeviceManager(dev.Get(), wakeEvent, seenIds, managers);
				}
			}
		}
	}
}

} // namespace

SessionWatcher::SessionWatcher(MixerEngine &engine, uint32_t sampleRate)
	: engine_(engine),
	  sampleRate_(sampleRate > 0 ? sampleRate : 48000),
	  selfPid_(GetCurrentProcessId())
{
	stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
	wakeEvent_ = CreateEventW(nullptr, FALSE, FALSE, nullptr);
}

SessionWatcher::~SessionWatcher()
{
	stop();
	if (stopEvent_) {
		CloseHandle(stopEvent_);
		stopEvent_ = nullptr;
	}
	if (wakeEvent_) {
		CloseHandle(wakeEvent_);
		wakeEvent_ = nullptr;
	}
}

void SessionWatcher::start()
{
	if (running_.exchange(true, std::memory_order_acq_rel)) {
		return;
	}
	if (stopEvent_) {
		ResetEvent(stopEvent_);
	}
	devicesDirty_.store(true, std::memory_order_release);
	thread_ = std::thread(&SessionWatcher::threadMain, this);
}

void SessionWatcher::stop()
{
	if (!running_.exchange(false, std::memory_order_acq_rel)) {
		if (thread_.joinable()) {
			thread_.join();
		}
		return;
	}
	if (stopEvent_) {
		SetEvent(stopEvent_);
	}
	if (thread_.joinable()) {
		thread_.join();
	}
}

void SessionWatcher::setDeviceScope(DeviceScope scope)
{
	const int newVal = static_cast<int>(scope);
	if (deviceScope_.exchange(newVal, std::memory_order_acq_rel) != newVal) {
		devicesDirty_.store(true, std::memory_order_release);
		triggerRescan();
	}
}

DeviceScope SessionWatcher::deviceScope() const noexcept
{
	return static_cast<DeviceScope>(deviceScope_.load(std::memory_order_acquire));
}

void SessionWatcher::addManualPid(uint32_t pid)
{
	if (pid == 0 || pid == selfPid_) {
		return;
	}
	{
		std::lock_guard<std::mutex> lock(manualMutex_);
		manualPids_.insert(pid);
	}
	triggerRescan();
}

void SessionWatcher::removeManualPid(uint32_t pid)
{
	{
		std::lock_guard<std::mutex> lock(manualMutex_);
		manualPids_.erase(pid);
	}
	triggerRescan();
}

void SessionWatcher::triggerRescan()
{
	if (wakeEvent_) {
		SetEvent(wakeEvent_);
	}
}

std::vector<WindowEntry> SessionWatcher::listOpenWindows() const
{
	return enumerateVisibleWindows(selfPid_);
}

void SessionWatcher::threadMain()
{
	const HRESULT comHr = CoInitializeEx(nullptr, COINIT_MULTITHREADED);
	const bool shouldUninit = SUCCEEDED(comHr);

	ComPtr<IMMDeviceEnumerator> enumerator;
	HRESULT hr = CoCreateInstance(__uuidof(MMDeviceEnumerator), nullptr, CLSCTX_ALL, __uuidof(IMMDeviceEnumerator),
				      reinterpret_cast<void **>(enumerator.GetAddressOf()));

	ComPtr<DeviceNotificationClient> devNotify;
	if (SUCCEEDED(hr) && enumerator) {
		devNotify = Make<DeviceNotificationClient>(wakeEvent_, devicesDirty_);
		enumerator->RegisterEndpointNotificationCallback(devNotify.Get());
	} else {
		obs_log(LOG_ERROR, "SessionWatcher: Failed to create IMMDeviceEnumerator (0x%08lx)", hr);
	}

	std::vector<WatchedManager> managers;
	std::unordered_map<uint32_t, std::unique_ptr<ProcessCapture>> captures;
	std::unordered_set<uint32_t> lastRawCandidates;
	std::unordered_set<uint32_t> lastPriorityCandidates;
	int idleTicksSinceTitleRefresh = 0;

	auto scanOnce = [&](bool forceFullRefresh) {
		if (devicesDirty_.exchange(false, std::memory_order_acq_rel)) {
			rebuildWatchedManagers(enumerator.Get(), deviceScope(), wakeEvent_, managers);
			forceFullRefresh = true;
		}

		// 1. Collect candidate PIDs cheaply from WASAPI audio sessions first (skip OS snapshots if unchanged)
		std::vector<uint32_t> candidatePids;
		std::unordered_set<uint32_t> seenCandidates;
		std::unordered_set<uint32_t> activeOrManualPids;
		std::unordered_set<uint32_t> manualPidsSnapshot;

		for (const auto &wm : managers) {
			if (!wm.manager) {
				continue;
			}
			ComPtr<IAudioSessionEnumerator> sessionEnum;
			if (FAILED(wm.manager->GetSessionEnumerator(&sessionEnum)) || !sessionEnum) {
				continue;
			}
			int count = 0;
			if (FAILED(sessionEnum->GetCount(&count)) || count <= 0) {
				continue;
			}

			for (int i = 0; i < count; ++i) {
				ComPtr<IAudioSessionControl> ctrl;
				if (FAILED(sessionEnum->GetSession(i, &ctrl)) || !ctrl) {
					continue;
				}
				ComPtr<IAudioSessionControl2> ctrl2;
				if (FAILED(ctrl.As(&ctrl2)) || !ctrl2) {
					continue;
				}
				if (ctrl2->IsSystemSoundsSession() == S_OK) {
					continue;
				}

				AudioSessionState state = AudioSessionStateExpired;
				if (FAILED(ctrl->GetState(&state)) || state == AudioSessionStateExpired) {
					continue;
				}

				DWORD pid = 0;
				if (FAILED(ctrl2->GetProcessId(&pid)) || pid == 0 || pid == selfPid_) {
					continue;
				}

				if (seenCandidates.insert(pid).second) {
					candidatePids.push_back(pid);
				}
				if (state == AudioSessionStateActive) {
					activeOrManualPids.insert(pid);
				}
			}
		}

		// 2. Include manually added PIDs
		{
			std::lock_guard<std::mutex> lock(manualMutex_);
			for (uint32_t pid : manualPids_) {
				if (seenCandidates.insert(pid).second) {
					candidatePids.push_back(pid);
				}
				activeOrManualPids.insert(pid);
				manualPidsSnapshot.insert(pid);
			}
		}

		bool anyCaptureStopped = false;
		for (const auto &[pid, cap] : captures) {
			if (!cap || !cap->isRunning()) {
				anyCaptureStopped = true;
				break;
			}
		}

		// Fast path: skip heavy CreateToolhelp32Snapshot + EnumWindows + OpenProcess when nothing changed
		// (periodically refresh window titles every ~3rd idle tick = ~10.5 s)
		const bool candidatesChanged = (seenCandidates != lastRawCandidates) ||
					       (activeOrManualPids != lastPriorityCandidates);
		if (!forceFullRefresh && !candidatesChanged && !anyCaptureStopped) {
			if (++idleTicksSinceTitleRefresh < 3) {
				return;
			}
		}
		idleTicksSinceTitleRefresh = 0;
		lastRawCandidates = seenCandidates;
		lastPriorityCandidates = activeOrManualPids;

		// 3. Snapshot running processes and visible windows only when needed
		const std::vector<ProcessNode> procTree = snapshotProcessTree();
		std::unordered_set<uint32_t> alivePids;
		alivePids.reserve(procTree.size());
		for (const auto &n : procTree) {
			alivePids.insert(n.pid);
		}

		candidatePids.erase(
			std::remove_if(candidatePids.begin(), candidatePids.end(),
				       [&](uint32_t pid) { return alivePids.find(pid) == alivePids.end(); }),
			candidatePids.end());
		{
			std::lock_guard<std::mutex> lock(manualMutex_);
			for (auto it = manualPids_.begin(); it != manualPids_.end();) {
				if (alivePids.find(*it) == alivePids.end()) {
					it = manualPids_.erase(it);
				} else {
					++it;
				}
			}
		}

		const std::vector<WindowEntry> openWindows = enumerateVisibleWindows(selfPid_);
		std::unordered_map<uint32_t, WindowEntry> windowsByPid;
		windowsByPid.reserve(openWindows.size());
		for (const auto &w : openWindows) {
			// Keep the first (top-most Z-order) visible window per PID
			windowsByPid.try_emplace(w.pid, w);
		}

		// 4. Deduplicate parent/child trees so audio is never captured twice
		//    (while ensuring launchers like steam.exe / explorer.exe yield to games like deadlock.exe)
		const std::vector<uint32_t> targetPids = deduplicateProcessTrees(
			procTree, candidatePids, selfPid_, activeOrManualPids, manualPidsSnapshot);
		std::unordered_set<uint32_t> targetSet(targetPids.begin(), targetPids.end());

		// 5. Stop captures for processes that are gone or subsumed by a parent tree
		for (auto it = captures.begin(); it != captures.end();) {
			const uint32_t pid = it->first;
			const bool stillWanted = targetSet.find(pid) != targetSet.end();
			const bool stillRunning = it->second && it->second->isRunning();
			if (!stillWanted || !stillRunning) {
				if (it->second) {
					it->second->stop();
				}
				engine_.markProcessEnded(pid);
				it = captures.erase(it);
			} else {
				++it;
			}
		}

		// 6. Start captures for newly discovered PIDs and refresh titles for existing ones
		for (uint32_t pid : targetPids) {
			auto capIt = captures.find(pid);
			const bool isNew = (capIt == captures.end());
			const ProcessMetadata meta = buildProcessMetadata(pid, procTree, windowsByPid, isNew);
			auto channel = engine_.upsertProcessChannel(meta);

			if (!channel) {
				// App is ignored/excluded: stop any existing capture immediately
				if (!isNew) {
					if (capIt->second) {
						capIt->second->stop();
					}
					captures.erase(capIt);
				}
				continue;
			}

			if (isNew) {
				auto cap = std::make_unique<ProcessCapture>(pid, sampleRate_, channel,
									    [this](uint32_t) { triggerRescan(); });
				cap->start();
				captures.emplace(pid, std::move(cap));
			}
		}
	};

	// Perform initial scan immediately
	scanOnce(true);

	HANDLE waitHandles[2] = {stopEvent_, wakeEvent_};
	while (running_.load(std::memory_order_acquire)) {
		const DWORD res = WaitForMultipleObjects(2, waitHandles, FALSE, 3500);
		if (res == WAIT_OBJECT_0) {
			break;
		}
		scanOnce(res == WAIT_OBJECT_0 + 1);
	}

	// Clean shutdown: stop all capture workers and unregister COM callbacks before CoUninitialize
	for (auto &[pid, cap] : captures) {
		if (cap) {
			cap->stop();
		}
		engine_.markProcessEnded(pid);
	}
	captures.clear();

	clearWatchedManagers(managers);
	if (enumerator && devNotify) {
		enumerator->UnregisterEndpointNotificationCallback(devNotify.Get());
	}
	devNotify.Reset();
	enumerator.Reset();

	if (shouldUninit) {
		CoUninitialize();
	}
}

} // namespace obs_app_mixer::win
