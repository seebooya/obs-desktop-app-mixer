#pragma once

#include "core/app-channel.hpp"
#include "core/process-tree.hpp"

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>

#include <cstdint>
#include <string>
#include <unordered_map>
#include <vector>

namespace obs_app_mixer::win {

struct WindowEntry {
	uint32_t pid = 0;
	HWND hwnd = nullptr;
	std::string title;
	std::string exeName;
	std::string exeKey;
	std::string exeFullPath;
};

std::string wideToUtf8(const std::wstring &wide);
std::wstring utf8ToWide(const std::string &utf8);
std::string toLowerAscii(std::string s);
std::string fileNameFromPath(const std::string &path);

std::vector<ProcessNode> snapshotProcessTree();
std::string queryProcessFullPath(uint32_t pid);

// Returns all top-level visible application windows (excluding the current OBS process).
std::vector<WindowEntry> enumerateVisibleWindows(uint32_t excludePid);

// Extracts an RGBA8888 icon from a window handle or executable path.
IconRgba extractIconRgba(HWND hwnd, const std::string &exeFullPath);

// Builds rich ProcessMetadata (display window title, exe name, icon) for an audio-producing PID.
ProcessMetadata buildProcessMetadata(uint32_t audioPid, const std::vector<ProcessNode> &procTree,
				     const std::unordered_map<uint32_t, WindowEntry> &windowsByPid, bool includeIcon);

} // namespace obs_app_mixer::win
