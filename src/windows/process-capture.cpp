#include "windows/process-capture.hpp"

#include <obs-module.h>
#include "plugin-support.h"

#include <audioclient.h>
#include <audioclientactivationparams.h>
#include <avrt.h>
#include <mmdeviceapi.h>
#include <propidl.h>
#include <wrl/client.h>
#include <wrl/implements.h>

#include <array>
#include <utility>

namespace obs_app_mixer::win {

using Microsoft::WRL::ClassicCom;
using Microsoft::WRL::ComPtr;
using Microsoft::WRL::FtmBase;
using Microsoft::WRL::Make;
using Microsoft::WRL::RuntimeClass;
using Microsoft::WRL::RuntimeClassFlags;

namespace {

class ActivateHandler final
	: public RuntimeClass<RuntimeClassFlags<ClassicCom>, FtmBase, IActivateAudioInterfaceCompletionHandler> {
public:
	explicit ActivateHandler(HANDLE doneEvent) : doneEvent_(doneEvent) {}

	STDMETHOD(ActivateCompleted)(IActivateAudioInterfaceAsyncOperation *operation) override
	{
		if (!operation) {
			activateHr_ = E_POINTER;
			if (doneEvent_) {
				SetEvent(doneEvent_);
			}
			return S_OK;
		}

		HRESULT hrResult = E_FAIL;
		ComPtr<IUnknown> unk;
		HRESULT hr = operation->GetActivateResult(&hrResult, &unk);
		if (SUCCEEDED(hr) && SUCCEEDED(hrResult) && unk) {
			hr = unk.As(&audioClient_);
			activateHr_ = hr;
		} else {
			activateHr_ = FAILED(hr) ? hr : hrResult;
		}

		if (doneEvent_) {
			SetEvent(doneEvent_);
		}
		return S_OK;
	}

	HRESULT activateResult() const noexcept { return activateHr_; }
	ComPtr<IAudioClient> audioClient() const noexcept { return audioClient_; }

private:
	HANDLE doneEvent_ = nullptr;
	HRESULT activateHr_ = E_FAIL;
	ComPtr<IAudioClient> audioClient_;
};

struct ScopedComInit {
	HRESULT hr = E_FAIL;
	ScopedComInit() { hr = CoInitializeEx(nullptr, COINIT_MULTITHREADED); }
	~ScopedComInit()
	{
		if (SUCCEEDED(hr)) {
			CoUninitialize();
		}
	}
};

struct ScopedHandle {
	HANDLE handle = nullptr;
	explicit ScopedHandle(HANDLE h = nullptr) : handle(h) {}
	~ScopedHandle()
	{
		if (handle && handle != INVALID_HANDLE_VALUE) {
			CloseHandle(handle);
		}
	}
	ScopedHandle(const ScopedHandle &) = delete;
	ScopedHandle &operator=(const ScopedHandle &) = delete;
};

struct ScopedMmcss {
	HANDLE taskHandle = nullptr;
	explicit ScopedMmcss(const wchar_t *taskName)
	{
		DWORD taskIndex = 0;
		taskHandle = AvSetMmThreadCharacteristicsW(taskName, &taskIndex);
	}
	~ScopedMmcss()
	{
		if (taskHandle) {
			AvRevertMmThreadCharacteristics(taskHandle);
		}
	}
};

} // namespace

ProcessCapture::ProcessCapture(uint32_t pid, uint32_t sampleRate, std::shared_ptr<AppChannel> channel,
			       ExitCallback onProcessExited)
	: pid_(pid),
	  sampleRate_(sampleRate > 0 ? sampleRate : 48000),
	  channel_(std::move(channel)),
	  onProcessExited_(std::move(onProcessExited))
{
	stopEvent_ = CreateEventW(nullptr, TRUE, FALSE, nullptr);
}

ProcessCapture::~ProcessCapture()
{
	stop();
	if (stopEvent_) {
		CloseHandle(stopEvent_);
		stopEvent_ = nullptr;
	}
}

void ProcessCapture::start()
{
	if (running_.exchange(true, std::memory_order_acq_rel)) {
		return;
	}
	if (stopEvent_) {
		ResetEvent(stopEvent_);
	}
	thread_ = std::thread(&ProcessCapture::threadMain, this);
}

void ProcessCapture::stop()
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

void ProcessCapture::threadMain()
{
	ScopedComInit comInit;
	if (FAILED(comInit.hr) && comInit.hr != RPC_E_CHANGED_MODE) {
		obs_log(LOG_WARNING, "ProcessCapture(%u): CoInitializeEx failed (0x%08lx)", pid_, comInit.hr);
		running_.store(false, std::memory_order_release);
		return;
	}

	ScopedMmcss mmcss(L"Pro Audio");

	ScopedHandle activatedEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr));
	ScopedHandle sampleReadyEvent(CreateEventW(nullptr, FALSE, FALSE, nullptr));
	ScopedHandle processHandle(OpenProcess(SYNCHRONIZE, FALSE, pid_));

	if (!activatedEvent.handle || !sampleReadyEvent.handle || !stopEvent_) {
		running_.store(false, std::memory_order_release);
		return;
	}

	AUDIOCLIENT_ACTIVATION_PARAMS params = {};
	params.ActivationType = AUDIOCLIENT_ACTIVATION_TYPE_PROCESS_LOOPBACK;
	params.ProcessLoopbackParams.ProcessLoopbackMode = PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE;
	params.ProcessLoopbackParams.TargetProcessId = pid_;

	PROPVARIANT activateParams = {};
	activateParams.vt = VT_BLOB;
	activateParams.blob.cbSize = sizeof(params);
	activateParams.blob.pBlobData = reinterpret_cast<BYTE *>(&params);

	ComPtr<ActivateHandler> handler = Make<ActivateHandler>(activatedEvent.handle);
	ComPtr<IActivateAudioInterfaceAsyncOperation> asyncOp;

	HRESULT hr = ActivateAudioInterfaceAsync(
		VIRTUAL_AUDIO_DEVICE_PROCESS_LOOPBACK,
		__uuidof(IAudioClient),
		&activateParams,
		handler.Get(),
		&asyncOp);

	if (FAILED(hr)) {
		obs_log(LOG_WARNING, "ProcessCapture(%u): ActivateAudioInterfaceAsync failed (0x%08lx)", pid_, hr);
		running_.store(false, std::memory_order_release);
		return;
	}

	HANDLE waitInit[2] = {stopEvent_, activatedEvent.handle};
	const DWORD initWaitRes = WaitForMultipleObjects(2, waitInit, FALSE, 5000);
	if (initWaitRes != WAIT_OBJECT_0 + 1) {
		running_.store(false, std::memory_order_release);
		return;
	}

	hr = handler->activateResult();
	ComPtr<IAudioClient> audioClient = handler->audioClient();
	if (FAILED(hr) || !audioClient) {
		obs_log(LOG_WARNING, "ProcessCapture(%u): Process loopback activation failed (0x%08lx)", pid_, hr);
		running_.store(false, std::memory_order_release);
		return;
	}

	// Process loopback does not support GetMixFormat; explicitly specify stereo float32 at OBS sample rate.
	WAVEFORMATEX wfx = {};
	wfx.wFormatTag = WAVE_FORMAT_IEEE_FLOAT;
	wfx.nChannels = 2;
	wfx.nSamplesPerSec = sampleRate_;
	wfx.wBitsPerSample = 32;
	wfx.nBlockAlign = static_cast<WORD>(wfx.nChannels * (wfx.wBitsPerSample / 8));
	wfx.nAvgBytesPerSec = wfx.nSamplesPerSec * wfx.nBlockAlign;
	wfx.cbSize = 0;

	constexpr DWORD kBaseFlags = AUDCLNT_STREAMFLAGS_LOOPBACK | AUDCLNT_STREAMFLAGS_EVENTCALLBACK;
	hr = audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, kBaseFlags, 0, 0, &wfx, nullptr);
	if (hr == AUDCLNT_E_UNSUPPORTED_FORMAT) {
		constexpr DWORD kConvertFlags = kBaseFlags | AUDCLNT_STREAMFLAGS_AUTOCONVERTPCM |
						AUDCLNT_STREAMFLAGS_SRC_DEFAULT_QUALITY;
		hr = audioClient->Initialize(AUDCLNT_SHAREMODE_SHARED, kConvertFlags, 0, 0, &wfx, nullptr);
	}
	if (FAILED(hr)) {
		obs_log(LOG_WARNING, "ProcessCapture(%u): IAudioClient::Initialize failed (0x%08lx)", pid_, hr);
		running_.store(false, std::memory_order_release);
		return;
	}

	hr = audioClient->SetEventHandle(sampleReadyEvent.handle);
	if (FAILED(hr)) {
		obs_log(LOG_WARNING, "ProcessCapture(%u): SetEventHandle failed (0x%08lx)", pid_, hr);
		running_.store(false, std::memory_order_release);
		return;
	}

	ComPtr<IAudioCaptureClient> captureClient;
	hr = audioClient->GetService(__uuidof(IAudioCaptureClient), &captureClient);
	if (FAILED(hr) || !captureClient) {
		obs_log(LOG_WARNING, "ProcessCapture(%u): GetService(IAudioCaptureClient) failed (0x%08lx)", pid_, hr);
		running_.store(false, std::memory_order_release);
		return;
	}

	hr = audioClient->Start();
	if (FAILED(hr)) {
		obs_log(LOG_WARNING, "ProcessCapture(%u): IAudioClient::Start failed (0x%08lx)", pid_, hr);
		running_.store(false, std::memory_order_release);
		return;
	}

	if (channel_) {
		channel_->setCapturing(true);
	}

	std::array<HANDLE, 3> waitHandles = {stopEvent_, sampleReadyEvent.handle, processHandle.handle};
	const DWORD handleCount = processHandle.handle ? 3 : 2;
	bool processExited = false;

	while (running_.load(std::memory_order_acquire)) {
		const DWORD waitRes = WaitForMultipleObjects(handleCount, waitHandles.data(), FALSE, 250);
		if (waitRes == WAIT_OBJECT_0) {
			break;
		}
		if (handleCount == 3 && waitRes == WAIT_OBJECT_0 + 2) {
			processExited = true;
			break;
		}
		if (waitRes != WAIT_OBJECT_0 + 1 && waitRes != WAIT_TIMEOUT) {
			break;
		}

		UINT32 packetFrames = 0;
		while (SUCCEEDED(captureClient->GetNextPacketSize(&packetFrames)) && packetFrames > 0) {
			BYTE *data = nullptr;
			UINT32 numFrames = 0;
			DWORD flags = 0;
			hr = captureClient->GetBuffer(&data, &numFrames, &flags, nullptr, nullptr);
			if (FAILED(hr)) {
				if (hr == AUDCLNT_E_DEVICE_INVALIDATED) {
					running_.store(false, std::memory_order_release);
				}
				break;
			}

			if (channel_ && numFrames > 0) {
				if ((flags & AUDCLNT_BUFFERFLAGS_SILENT) != 0 || data == nullptr) {
					channel_->pushAudioSilence(numFrames);
				} else {
					channel_->pushAudioInterleaved(reinterpret_cast<const float *>(data),
								       numFrames);
				}
			}

			captureClient->ReleaseBuffer(numFrames);
		}
	}

	audioClient->Stop();
	if (channel_) {
		channel_->setCapturing(false);
	}
	running_.store(false, std::memory_order_release);

	if (processExited && onProcessExited_) {
		onProcessExited_(pid_);
	}
}

} // namespace obs_app_mixer::win
