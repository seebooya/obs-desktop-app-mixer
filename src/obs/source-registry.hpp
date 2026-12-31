#pragma once

#include <cstdint>
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

namespace obs_app_mixer {

class MixerSourceController;

// Thread-safe registry connecting active OBS mixer sources with the Qt6 dock UI.
class SourceRegistry {
public:
	using ChangeCallback = std::function<void()>;

	static SourceRegistry &instance();

	void registerController(const std::shared_ptr<MixerSourceController> &controller);
	void unregisterController(uint64_t instanceId);

	std::vector<std::shared_ptr<MixerSourceController>> listControllers() const;
	std::shared_ptr<MixerSourceController> findById(uint64_t instanceId) const;

	uint64_t addChangeListener(ChangeCallback cb);
	void removeChangeListener(uint64_t listenerId);

private:
	SourceRegistry() = default;
	void notifyListeners();

	mutable std::mutex mutex_;
	std::vector<std::shared_ptr<MixerSourceController>> controllers_;
	uint64_t nextListenerId_ = 1;
	std::vector<std::pair<uint64_t, ChangeCallback>> listeners_;
};

} // namespace obs_app_mixer
