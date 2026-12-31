#include "windows/win-utils.hpp"

#include <shellapi.h>
#include <tlhelp32.h>

#include <algorithm>
#include <cctype>
#include <cstring>

namespace obs_app_mixer::win {

std::string wideToUtf8(const std::wstring &wide)
{
	if (wide.empty()) {
		return {};
	}
	const int needed = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0,
					       nullptr, nullptr);
	if (needed <= 0) {
		return {};
	}
	std::string result(static_cast<size_t>(needed), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), result.data(), needed, nullptr,
			    nullptr);
	return result;
}

std::wstring utf8ToWide(const std::string &utf8)
{
	if (utf8.empty()) {
		return {};
	}
	const int needed = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
	if (needed <= 0) {
		return {};
	}
	std::wstring result(static_cast<size_t>(needed), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), result.data(), needed);
	return result;
}

std::string toLowerAscii(std::string s)
{
	std::transform(s.begin(), s.end(), s.begin(),
		       [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
	return s;
}

std::string fileNameFromPath(const std::string &path)
{
	const size_t pos = path.find_last_of("\\/");
	if (pos == std::string::npos) {
		return path;
	}
	return path.substr(pos + 1);
}

std::vector<ProcessNode> snapshotProcessTree()
{
	std::vector<ProcessNode> nodes;
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap == INVALID_HANDLE_VALUE) {
		return nodes;
	}

	PROCESSENTRY32W entry = {};
	entry.dwSize = sizeof(entry);
	if (Process32FirstW(snap, &entry)) {
		do {
			ProcessNode node;
			node.pid = entry.th32ProcessID;
			node.parentPid = entry.th32ParentProcessID;
			node.exeNameLower = toLowerAscii(wideToUtf8(entry.szExeFile));
			nodes.push_back(std::move(node));
		} while (Process32NextW(snap, &entry));
	}

	CloseHandle(snap);
	return nodes;
}

std::string queryProcessFullPath(uint32_t pid)
{
	if (pid == 0) {
		return {};
	}
	HANDLE hProc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pid);
	if (!hProc) {
		return {};
	}

	wchar_t buf[32768];
	DWORD size = static_cast<DWORD>(std::size(buf));
	std::string result;
	if (QueryFullProcessImageNameW(hProc, 0, buf, &size) && size > 0) {
		result = wideToUtf8(std::wstring(buf, size));
	}
	CloseHandle(hProc);
	return result;
}

namespace {

struct EnumContext {
	uint32_t excludePid = 0;
	std::vector<WindowEntry> *entries = nullptr;
};

bool isAppWindow(HWND hwnd)
{
	if (!IsWindowVisible(hwnd)) {
		return false;
	}
	const LONG_PTR exStyle = GetWindowLongPtrW(hwnd, GWL_EXSTYLE);
	if (exStyle & WS_EX_TOOLWINDOW) {
		return false;
	}
	if (GetWindow(hwnd, GW_OWNER) != nullptr && !(exStyle & WS_EX_APPWINDOW)) {
		return false;
	}
	if (GetWindowTextLengthW(hwnd) <= 0) {
		return false;
	}
	return true;
}

BOOL CALLBACK enumWindowsProc(HWND hwnd, LPARAM lParam)
{
	auto *ctx = reinterpret_cast<EnumContext *>(lParam);
	if (!ctx || !ctx->entries || !isAppWindow(hwnd)) {
		return TRUE;
	}

	DWORD pid = 0;
	GetWindowThreadProcessId(hwnd, &pid);
	if (pid == 0 || pid == ctx->excludePid) {
		return TRUE;
	}

	const int len = GetWindowTextLengthW(hwnd);
	if (len <= 0) {
		return TRUE;
	}

	std::wstring titleW(static_cast<size_t>(len + 1), L'\0');
	const int copied = GetWindowTextW(hwnd, titleW.data(), len + 1);
	if (copied <= 0) {
		return TRUE;
	}
	titleW.resize(static_cast<size_t>(copied));

	std::string title = wideToUtf8(titleW);
	if (title.empty() || title == "Program Manager" || title == "Windows Input Experience") {
		return TRUE;
	}

	WindowEntry entry;
	entry.pid = pid;
	entry.hwnd = hwnd;
	entry.title = std::move(title);
	entry.exeFullPath = queryProcessFullPath(pid);
	entry.exeName = fileNameFromPath(entry.exeFullPath);
	entry.exeKey = toLowerAscii(entry.exeName);

	if (entry.exeKey == "applicationframehost.exe" || entry.exeKey == "shellexperiencehost.exe" ||
	    entry.exeKey == "searchhost.exe" || entry.exeKey == "textinputhost.exe") {
		return TRUE;
	}

	ctx->entries->push_back(std::move(entry));
	return TRUE;
}

IconRgba hiconToRgba(HICON hIcon)
{
	IconRgba out;
	if (!hIcon) {
		return out;
	}

	ICONINFO iconInfo = {};
	if (!GetIconInfo(hIcon, &iconInfo)) {
		return out;
	}

	BITMAP bm = {};
	HBITMAP targetBmp = iconInfo.hbmColor ? iconInfo.hbmColor : iconInfo.hbmMask;
	if (!targetBmp || GetObjectW(targetBmp, sizeof(bm), &bm) == 0) {
		if (iconInfo.hbmColor) {
			DeleteObject(iconInfo.hbmColor);
		}
		if (iconInfo.hbmMask) {
			DeleteObject(iconInfo.hbmMask);
		}
		return out;
	}

	const int width = bm.bmWidth;
	const int height = iconInfo.hbmColor ? bm.bmHeight : (bm.bmHeight / 2);
	if (width <= 0 || height <= 0 || width > 256 || height > 256) {
		if (iconInfo.hbmColor) {
			DeleteObject(iconInfo.hbmColor);
		}
		if (iconInfo.hbmMask) {
			DeleteObject(iconInfo.hbmMask);
		}
		return out;
	}

	HDC hdc = GetDC(nullptr);
	if (!hdc) {
		if (iconInfo.hbmColor) {
			DeleteObject(iconInfo.hbmColor);
		}
		if (iconInfo.hbmMask) {
			DeleteObject(iconInfo.hbmMask);
		}
		return out;
	}

	BITMAPINFO bmi = {};
	bmi.bmiHeader.biSize = sizeof(BITMAPINFOHEADER);
	bmi.bmiHeader.biWidth = width;
	bmi.bmiHeader.biHeight = -height; // top-down DIB
	bmi.bmiHeader.biPlanes = 1;
	bmi.bmiHeader.biBitCount = 32;
	bmi.bmiHeader.biCompression = BI_RGB;

	const size_t pixelCount = static_cast<size_t>(width) * static_cast<size_t>(height);
	std::vector<uint8_t> colorBytes(pixelCount * 4, 0);

	bool ok = false;
	if (iconInfo.hbmColor) {
		ok = GetDIBits(hdc, iconInfo.hbmColor, 0, static_cast<UINT>(height), colorBytes.data(), &bmi,
			       DIB_RGB_COLORS) != 0;
	}

	if (ok) {
		// Check if color bitmap actually contains non-zero alpha channel
		bool hasAlpha = false;
		for (size_t i = 0; i < pixelCount; ++i) {
			if (colorBytes[i * 4 + 3] != 0) {
				hasAlpha = true;
				break;
			}
		}

		// If alpha channel is completely zero, recover transparency from hbmMask
		if (!hasAlpha && iconInfo.hbmMask) {
			BITMAP maskBm = {};
			if (GetObjectW(iconInfo.hbmMask, sizeof(maskBm), &maskBm) != 0 && maskBm.bmWidth == width &&
			    maskBm.bmHeight >= height) {
				std::vector<uint8_t> maskBytes(pixelCount * 4, 0);
				if (GetDIBits(hdc, iconInfo.hbmMask, 0, static_cast<UINT>(height), maskBytes.data(),
					      &bmi, DIB_RGB_COLORS) != 0) {
					for (size_t i = 0; i < pixelCount; ++i) {
						colorBytes[i * 4 + 3] = (maskBytes[i * 4] == 0) ? 255 : 0;
					}
				}
			}
		}

		// Convert BGRA -> RGBA
		out.width = width;
		out.height = height;
		out.pixels.resize(pixelCount * 4);
		for (size_t i = 0; i < pixelCount; ++i) {
			out.pixels[i * 4 + 0] = colorBytes[i * 4 + 2]; // R
			out.pixels[i * 4 + 1] = colorBytes[i * 4 + 1]; // G
			out.pixels[i * 4 + 2] = colorBytes[i * 4 + 0]; // B
			out.pixels[i * 4 + 3] = colorBytes[i * 4 + 3]; // A
		}
	}

	ReleaseDC(nullptr, hdc);
	if (iconInfo.hbmColor) {
		DeleteObject(iconInfo.hbmColor);
	}
	if (iconInfo.hbmMask) {
		DeleteObject(iconInfo.hbmMask);
	}
	return out;
}

} // namespace

std::vector<WindowEntry> enumerateVisibleWindows(uint32_t excludePid)
{
	std::vector<WindowEntry> entries;
	EnumContext ctx{excludePid, &entries};
	EnumWindows(enumWindowsProc, reinterpret_cast<LPARAM>(&ctx));
	return entries;
}

IconRgba extractIconRgba(HWND hwnd, const std::string &exeFullPath)
{
	HICON hIcon = nullptr;
	bool mustDestroy = false;

	if (hwnd && IsWindow(hwnd)) {
		DWORD_PTR res = 0;
		if (SendMessageTimeoutW(hwnd, WM_GETICON, ICON_BIG, 0, SMTO_ABORTIFHUNG, 50, &res) && res != 0) {
			hIcon = reinterpret_cast<HICON>(res);
		}
		if (!hIcon && SendMessageTimeoutW(hwnd, WM_GETICON, ICON_SMALL2, 0, SMTO_ABORTIFHUNG, 50, &res) &&
		    res != 0) {
			hIcon = reinterpret_cast<HICON>(res);
		}
		if (!hIcon) {
			hIcon = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICON));
		}
		if (!hIcon) {
			hIcon = reinterpret_cast<HICON>(GetClassLongPtrW(hwnd, GCLP_HICONSM));
		}
	}

	if (!hIcon && !exeFullPath.empty()) {
		SHFILEINFOW sfi = {};
		const std::wstring widePath = utf8ToWide(exeFullPath);
		if (SHGetFileInfoW(widePath.c_str(), 0, &sfi, sizeof(sfi), SHGFI_ICON | SHGFI_LARGEICON) != 0) {
			hIcon = sfi.hIcon;
			mustDestroy = true;
		}
	}

	IconRgba rgba = hiconToRgba(hIcon);
	if (mustDestroy && hIcon) {
		DestroyIcon(hIcon);
	}
	return rgba;
}

ProcessMetadata buildProcessMetadata(uint32_t audioPid, const std::vector<ProcessNode> &procTree,
				     const std::unordered_map<uint32_t, WindowEntry> &windowsByPid, bool includeIcon)
{
	ProcessMetadata meta;
	meta.pid = audioPid;

	const uint32_t displayPid = findDisplayWindowPid(audioPid, procTree, [&](uint32_t pid) {
		return windowsByPid.find(pid) != windowsByPid.end();
	});

	HWND hwnd = nullptr;
	auto winIt = windowsByPid.find(displayPid);
	if (winIt != windowsByPid.end()) {
		hwnd = winIt->second.hwnd;
		meta.windowTitle = winIt->second.title;
		meta.exeFullPath = winIt->second.exeFullPath;
		meta.exeName = winIt->second.exeName;
		meta.exeKey = winIt->second.exeKey;
	}

	if (meta.exeFullPath.empty()) {
		meta.exeFullPath = queryProcessFullPath(audioPid);
		if (meta.exeFullPath.empty() && displayPid != audioPid) {
			meta.exeFullPath = queryProcessFullPath(displayPid);
		}
	}

	if (meta.exeName.empty() && !meta.exeFullPath.empty()) {
		meta.exeName = fileNameFromPath(meta.exeFullPath);
	}

	if (meta.exeName.empty()) {
		for (const auto &node : procTree) {
			if (node.pid == audioPid && !node.exeNameLower.empty()) {
				meta.exeName = node.exeNameLower;
				break;
			}
		}
	}

	if (meta.exeName.empty()) {
		meta.exeName = "pid_" + std::to_string(audioPid);
	}

	meta.exeKey = toLowerAscii(meta.exeName);

	// Fallback: if window title is still empty, strip .exe extension for a cleaner display name
	if (meta.windowTitle.empty()) {
		std::string pretty = meta.exeName;
		if (pretty.size() > 4 && toLowerAscii(pretty.substr(pretty.size() - 4)) == ".exe") {
			pretty.resize(pretty.size() - 4);
		}
		meta.windowTitle = std::move(pretty);
	}

	if (includeIcon) {
		meta.icon = extractIconRgba(hwnd, meta.exeFullPath);
	}

	return meta;
}

} // namespace obs_app_mixer::win
