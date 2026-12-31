#pragma once

#include <algorithm>
#include <cstdint>
#include <functional>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace obs_app_mixer {

struct ProcessNode {
	uint32_t pid = 0;
	uint32_t parentPid = 0;
	std::string exeNameLower;
};

// Given a snapshot of system processes and a list of candidate PIDs that have audio sessions,
// returns the deduplicated set of PIDs to capture with PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE.
// If PID A is an ancestor of PID B, and both are candidates, only A is returned so B is not captured twice.
inline std::vector<uint32_t> deduplicateProcessTrees(
	const std::vector<ProcessNode> &allProcesses,
	const std::vector<uint32_t> &candidatePids,
	uint32_t excludePid = 0)
{
	std::unordered_map<uint32_t, uint32_t> parentMap;
	parentMap.reserve(allProcesses.size());
	for (const auto &node : allProcesses) {
		if (node.pid != 0) {
			parentMap[node.pid] = node.parentPid;
		}
	}

	std::unordered_set<uint32_t> candidateSet;
	candidateSet.reserve(candidatePids.size());
	for (uint32_t pid : candidatePids) {
		if (pid != 0 && pid != excludePid) {
			candidateSet.insert(pid);
		}
	}

	// Exclude processes that are descendants of excludePid (e.g., OBS child processes like obs-browser-page)
	auto isDescendantOf = [&](uint32_t pid, uint32_t ancestorPid) -> bool {
		if (ancestorPid == 0) {
			return false;
		}
		uint32_t current = pid;
		std::unordered_set<uint32_t> visited;
		for (int depth = 0; depth < 64; ++depth) {
			auto it = parentMap.find(current);
			if (it == parentMap.end() || it->second == 0 || it->second == current) {
				break;
			}
			const uint32_t parent = it->second;
			if (parent == ancestorPid) {
				return true;
			}
			if (!visited.insert(parent).second) {
				break;
			}
			current = parent;
		}
		return false;
	};

	std::vector<uint32_t> result;
	result.reserve(candidateSet.size());

	for (uint32_t pid : candidatePids) {
		if (pid == 0 || pid == excludePid || candidateSet.find(pid) == candidateSet.end()) {
			continue;
		}
		if (isDescendantOf(pid, excludePid)) {
			continue;
		}

		// Check if any strict ancestor of pid is already in candidateSet
		bool hasCandidateAncestor = false;
		uint32_t current = pid;
		std::unordered_set<uint32_t> visited;
		visited.insert(pid);
		for (int depth = 0; depth < 64; ++depth) {
			auto it = parentMap.find(current);
			if (it == parentMap.end() || it->second == 0 || it->second == current) {
				break;
			}
			const uint32_t parent = it->second;
			if (!visited.insert(parent).second) {
				break;
			}
			if (candidateSet.find(parent) != candidateSet.end() && !isDescendantOf(parent, excludePid)) {
				hasCandidateAncestor = true;
				break;
			}
			current = parent;
		}

		if (!hasCandidateAncestor) {
			if (std::find(result.begin(), result.end(), pid) == result.end()) {
				result.push_back(pid);
			}
		}
	}

	return result;
}

// Walks upward through parent processes with the same exeNameLower to find a PID that owns a visible UI window.
// Useful for multi-process apps (Chrome, Edge, Discord, Electron) where an AudioService child plays audio.
inline uint32_t findDisplayWindowPid(
	uint32_t audioPid,
	const std::vector<ProcessNode> &allProcesses,
	const std::function<bool(uint32_t)> &hasVisibleWindow)
{
	if (audioPid == 0) {
		return 0;
	}
	if (hasVisibleWindow(audioPid)) {
		return audioPid;
	}

	std::unordered_map<uint32_t, ProcessNode> nodeMap;
	nodeMap.reserve(allProcesses.size());
	for (const auto &node : allProcesses) {
		nodeMap[node.pid] = node;
	}

	auto startIt = nodeMap.find(audioPid);
	if (startIt == nodeMap.end()) {
		return audioPid;
	}
	const std::string targetExe = startIt->second.exeNameLower;

	uint32_t current = audioPid;
	std::unordered_set<uint32_t> visited;
	visited.insert(audioPid);

	for (int depth = 0; depth < 32; ++depth) {
		auto it = nodeMap.find(current);
		if (it == nodeMap.end()) {
			break;
		}
		const uint32_t parent = it->second.parentPid;
		if (parent == 0 || parent == current || !visited.insert(parent).second) {
			break;
		}
		auto parentIt = nodeMap.find(parent);
		if (parentIt == nodeMap.end()) {
			break;
		}
		if (!targetExe.empty() && parentIt->second.exeNameLower != targetExe) {
			break;
		}
		if (hasVisibleWindow(parent)) {
			return parent;
		}
		current = parent;
	}

	return audioPid;
}

} // namespace obs_app_mixer
