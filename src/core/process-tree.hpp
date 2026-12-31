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

// Returns true if the executable is an OS shell or game launcher that commonly spawns
// unrelated child applications/games (e.g. steam.exe -> deadlock.exe, explorer.exe -> chrome.exe).
// Such containers must yield to their child applications so WASAPI Process Loopback captures
// the game independently instead of swallowing it under the launcher process tree.
inline bool isLauncherOrShellExe(const std::string &exeNameLower)
{
	static const std::unordered_set<std::string> kLaunchers = {
		// Windows shells / hosts / terminals
		"explorer.exe",
		"cmd.exe",
		"powershell.exe",
		"pwsh.exe",
		"windowsterminal.exe",
		"conhost.exe",
		"svchost.exe",
		"services.exe",
		"runtimebroker.exe",
		"sihost.exe",
		"taskhostw.exe",
		// Game launchers
		"steam.exe",
		"epicgameslauncher.exe",
		"battle.net.exe",
		"eadesktop.exe",
		"eabackgroundservice.exe",
		"origin.exe",
		"upc.exe",
		"ubisoftconnect.exe",
		"galaxyclient.exe",
		"riotclientservices.exe",
		"riotclientux.exe",
		"riotclientcrashhandler.exe",
		"launcher.exe",
		"playnite.desktopapp.exe",
		"playnite.fullscreenapp.exe",
		"xboxpcapp.exe",
		"gamingservices.exe",
		"wgc.exe",
		"lgc.exe",
		"gamecenter.exe",
		"bsglauncher.exe",
		"hyp.exe",
		"itch.exe",
		"heroic.exe",
		"prismlauncher.exe",
		"multimc.exe",
		"curseforge.exe",
		"overwolf.exe",
	};
	return kLaunchers.find(exeNameLower) != kLaunchers.end();
}

// Given a snapshot of system processes and a list of candidate PIDs that have audio sessions,
// returns the deduplicated set of PIDs to capture with PROCESS_LOOPBACK_MODE_INCLUDE_TARGET_PROCESS_TREE.
// - Same-exe parent/child pairs (e.g. chrome.exe -> chrome.exe) deduplicate to the parent so audio is not doubled.
// - Different-exe launcher/shell parents (e.g. steam.exe -> deadlock.exe, explorer.exe -> game.exe),
//   inactive parents of active children, or parents of manually added children yield to their child processes
//   so games launched through Steam/Epic/etc. appear independently without duplicated audio.
inline std::vector<uint32_t> deduplicateProcessTrees(const std::vector<ProcessNode> &allProcesses,
						     const std::vector<uint32_t> &candidatePids,
						     uint32_t excludePid = 0,
						     const std::unordered_set<uint32_t> &activeOrManualPids = {},
						     const std::unordered_set<uint32_t> &manualPids = {})
{
	std::unordered_map<uint32_t, uint32_t> parentMap;
	std::unordered_map<uint32_t, std::string> exeMap;
	parentMap.reserve(allProcesses.size());
	exeMap.reserve(allProcesses.size());
	for (const auto &node : allProcesses) {
		if (node.pid != 0) {
			parentMap[node.pid] = node.parentPid;
			exeMap[node.pid] = node.exeNameLower;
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

	auto exeOf = [&](uint32_t pid) -> const std::string & {
		static const std::string kEmpty;
		auto it = exeMap.find(pid);
		return (it != exeMap.end()) ? it->second : kEmpty;
	};

	// First pass: resolve parent/child conflicts among candidates.
	// - `subsumedChildren`: children covered by an ancestor that stays (e.g. chrome.exe -> chrome.exe).
	// - `yieldedParents`: launcher/shell/inactive ancestors that step aside for a different-exe child
	//   so the child (e.g. deadlock.exe under steam.exe) can be captured cleanly without double audio.
	std::unordered_set<uint32_t> subsumedChildren;
	std::unordered_set<uint32_t> yieldedParents;

	for (uint32_t pid : candidatePids) {
		if (pid == 0 || pid == excludePid || candidateSet.find(pid) == candidateSet.end()) {
			continue;
		}
		if (isDescendantOf(pid, excludePid)) {
			continue;
		}

		const std::string &childExe = exeOf(pid);
		const bool childIsActive = activeOrManualPids.find(pid) != activeOrManualPids.end();
		const bool childIsManual = manualPids.find(pid) != manualPids.end();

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
				const std::string &parentExe = exeOf(parent);
				const bool sameExe = !childExe.empty() && childExe == parentExe;
				const bool parentIsActive = activeOrManualPids.find(parent) != activeOrManualPids.end();

				const bool parentShouldYield = !sameExe &&
							       (isLauncherOrShellExe(parentExe) || childIsManual ||
								(childIsActive && !parentIsActive));

				if (parentShouldYield) {
					yieldedParents.insert(parent);
				} else {
					subsumedChildren.insert(pid);
					break;
				}
			}
			current = parent;
		}
	}

	std::vector<uint32_t> result;
	result.reserve(candidateSet.size());

	for (uint32_t pid : candidatePids) {
		if (pid == 0 || pid == excludePid || candidateSet.find(pid) == candidateSet.end()) {
			continue;
		}
		if (isDescendantOf(pid, excludePid)) {
			continue;
		}
		if (subsumedChildren.find(pid) != subsumedChildren.end() ||
		    yieldedParents.find(pid) != yieldedParents.end()) {
			continue;
		}
		if (std::find(result.begin(), result.end(), pid) == result.end()) {
			result.push_back(pid);
		}
	}

	return result;
}

// Walks upward through parent processes with the same exeNameLower to find a PID that owns a visible UI window.
// Useful for multi-process apps (Chrome, Edge, Discord, Electron) where an AudioService child plays audio.
inline uint32_t findDisplayWindowPid(uint32_t audioPid, const std::vector<ProcessNode> &allProcesses,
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
