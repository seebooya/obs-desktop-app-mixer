#include "obs/source-registry.hpp"
#include "obs/mixer-source.hpp"

#include <algorithm>
#include <utility>

namespace obs_app_mixer {

SourceRegistry &SourceRegistry::instance()
{
	static SourceRegistry inst;
	return inst;
}

void SourceRegistry::registerController(const std::shared_ptr<MixerSourceController> &controller)
{
	if (!controller) {
		return;
	}
	{
		std::lock_guard<std::mutex> lock(mutex_);
		controllers_.push_back(controller);
	}
	notifyListeners();
}

void SourceRegistry::unregisterController(uint64_t instanceId)
{
	bool removed = false;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		auto it = std::remove_if(controllers_.begin(), controllers_.end(),
					 [&](const auto &c) { return !c || c->instanceId() == instanceId; });
		if (it != controllers_.end()) {
			controllers_.erase(it, controllers_.end());
			removed = true;
		}
	}
	if (removed) {
		notifyListeners();
	}
}

std::vector<std::shared_ptr<MixerSourceController>> SourceRegistry::listControllers() const
{
	std::lock_guard<std::mutex> lock(mutex_);
	return controllers_;
}

std::shared_ptr<MixerSourceController> SourceRegistry::findById(uint64_t instanceId) const
{
	std::lock_guard<std::mutex> lock(mutex_);
	for (const auto &c : controllers_) {
		if (c && c->instanceId() == instanceId) {
			return c;
		}
	}
	return nullptr;
}

uint64_t SourceRegistry::addChangeListener(ChangeCallback cb)
{
	std::lock_guard<std::mutex> lock(mutex_);
	const uint64_t id = nextListenerId_++;
	listeners_.emplace_back(id, std::move(cb));
	return id;
}

void SourceRegistry::removeChangeListener(uint64_t listenerId)
{
	std::lock_guard<std::mutex> lock(mutex_);
	auto it = std::remove_if(listeners_.begin(), listeners_.end(),
				 [&](const auto &p) { return p.first == listenerId; });
	listeners_.erase(it, listeners_.end());
}

void SourceRegistry::notifyListeners()
{
	std::vector<ChangeCallback> callbacks;
	{
		std::lock_guard<std::mutex> lock(mutex_);
		callbacks.reserve(listeners_.size());
		for (const auto &p : listeners_) {
			if (p.second) {
				callbacks.push_back(p.second);
			}
		}
	}
	for (auto &cb : callbacks) {
		cb();
	}
}

} // namespace obs_app_mixer
