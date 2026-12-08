// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_C4D_DETECTOR_H
#define MARKING_C4D_DETECTOR_H

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <tlhelp32.h>
#include <winver.h>

#include "installer_core.h"

#include <algorithm>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <optional>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace installer
{

inline std::wstring ToLowerWide(std::wstring_view input)
{
	std::wstring out(input);
	for (wchar_t& ch : out)
		ch = static_cast<wchar_t>(std::towlower(ch));
	return out;
}

inline bool ContainsCaseInsensitive(std::wstring_view haystack, std::wstring_view needle)
{
	if (needle.empty())
		return true;
	const std::wstring h = ToLowerWide(haystack);
	const std::wstring n = ToLowerWide(needle);
	return h.find(n) != std::wstring::npos;
}

inline std::wstring TrimQuotesAndSpaces(std::wstring_view raw)
{
	size_t start = 0;
	size_t end = raw.size();
	while (start < end && (std::iswspace(raw[start]) || raw[start] == L'"'))
		++start;
	while (end > start && (std::iswspace(raw[end - 1]) || raw[end - 1] == L'"'))
		--end;
	return std::wstring(raw.substr(start, end - start));
}

inline std::wstring ExtractPathFromCommandOrIcon(std::wstring_view raw)
{
	if (raw.empty())
		return {};

	std::wstring s(raw);
	// Expand %ENV% if present.
	if (s.find(L'%') != std::wstring::npos)
	{
		DWORD needed = ExpandEnvironmentStringsW(s.c_str(), nullptr, 0);
		if (needed > 0 && needed < 4096)
		{
			std::wstring expanded(needed, L'\0');
			DWORD written = ExpandEnvironmentStringsW(s.c_str(), expanded.data(), needed);
			if (written > 0 && written <= needed)
			{
				expanded.resize(written - 1);
				s = std::move(expanded);
			}
		}
	}

	// Trim leading whitespace.
	size_t pos = 0;
	while (pos < s.size() && std::iswspace(s[pos]))
		++pos;
	if (pos >= s.size())
		return {};

	std::wstring extracted;
	if (s[pos] == L'"')
	{
		size_t close = s.find(L'"', pos + 1);
		if (close != std::wstring::npos)
			extracted = s.substr(pos + 1, close - pos - 1);
		else
			extracted = s.substr(pos + 1);
	}
	else
	{
		// Strip trailing ",0" icon index if present.
		size_t comma = s.find(L',', pos);
		std::wstring candidate = (comma != std::wstring::npos) ? s.substr(pos, comma - pos) : s.substr(pos);
		// If it contains ".exe", truncate right after ".exe".
		std::wstring lower = ToLowerWide(candidate);
		size_t exePos = lower.find(L".exe");
		if (exePos != std::wstring::npos)
			extracted = candidate.substr(0, exePos + 4);
		else
			extracted = candidate;
	}

	return TrimQuotesAndSpaces(extracted);
}

struct ExeVersionInfo
{
	int majorYear = 0;
	std::wstring displayVersion;
};

inline ExeVersionInfo ReadExeVersionInfo(const std::filesystem::path& exePath)
{
	ExeVersionInfo info;
	DWORD handle = 0;
	const std::wstring pathStr = exePath.wstring();
	const DWORD size = GetFileVersionInfoSizeW(pathStr.c_str(), &handle);
	if (size == 0)
		return info;

	std::vector<BYTE> buffer(size);
	if (!GetFileVersionInfoW(pathStr.c_str(), handle, size, buffer.data()))
		return info;

	// 1. Check VS_FIXEDFILEINFO first.
	VS_FIXEDFILEINFO* fixed = nullptr;
	UINT fixedLen = 0;
	if (VerQueryValueW(buffer.data(), L"\\", reinterpret_cast<LPVOID*>(&fixed), &fixedLen) &&
	    fixed && fixedLen >= sizeof(VS_FIXEDFILEINFO))
	{
		const int maj = static_cast<int>(HIWORD(fixed->dwFileVersionMS));
		const int min = static_cast<int>(LOWORD(fixed->dwFileVersionMS));
		const int pat = static_cast<int>(HIWORD(fixed->dwFileVersionLS));
		if (maj >= 2020 && maj <= 2035)
		{
			info.majorYear = maj;
			info.displayVersion = std::to_wstring(maj) + L"." + std::to_wstring(min) + L"." + std::to_wstring(pat);
		}
		else if (maj >= 18 && maj <= 26)
		{
			info.majorYear = maj;
			info.displayVersion = L"R" + std::to_wstring(maj) + L"." + std::to_wstring(min);
		}
	}

	// 2. Also query StringFileInfo ProductVersion / FileVersion as a fallback or refinement.
	struct LangAndCodePage
	{
		WORD language;
		WORD codePage;
	};
	LangAndCodePage* trans = nullptr;
	UINT transLen = 0;
	if (VerQueryValueW(buffer.data(), L"\\VarFileInfo\\Translation", reinterpret_cast<LPVOID*>(&trans), &transLen) &&
	    trans && transLen >= sizeof(LangAndCodePage))
	{
		const size_t count = transLen / sizeof(LangAndCodePage);
		for (size_t i = 0; i < count; ++i)
		{
			wchar_t subBlock[128] = {};
			for (const wchar_t* field : { L"ProductVersion", L"FileVersion" })
			{
				swprintf_s(subBlock, L"\\StringFileInfo\\%04x%04x\\%s",
				           trans[i].language, trans[i].codePage, field);
				wchar_t* val = nullptr;
				UINT valLen = 0;
				if (VerQueryValueW(buffer.data(), subBlock, reinterpret_cast<LPVOID*>(&val), &valLen) &&
				    val && valLen > 0)
				{
					std::wstring v(val);
					int parsed = ParseMajorYearFromText(v);
					if (parsed >= 2020 && info.majorYear < 2020)
					{
						info.majorYear = parsed;
						info.displayVersion = v;
					}
					else if (parsed > 0 && info.majorYear == 0)
					{
						info.majorYear = parsed;
						info.displayVersion = v;
					}
				}
			}
		}
	}

	return info;
}

inline std::optional<C4DInstallation> InspectC4DInstallDir(
	const std::filesystem::path& rawDir,
	const std::wstring& sourceLabel,
	const std::wstring& versionHint = L"")
{
	namespace fs = std::filesystem;
	std::error_code ec;
	fs::path dir = rawDir;
	if (fs::is_regular_file(dir, ec))
		dir = dir.parent_path();
	if (!fs::is_directory(dir, ec))
		return std::nullopt;

	// If the user/registry pointed to "plugins" or "plugins/c4d_marking_menu", walk up to the C4D root if applicable.
	fs::path exe = dir / L"Cinema 4D.exe";
	if (!fs::is_regular_file(exe, ec))
	{
		if (ToLowerWide(dir.filename().wstring()) == L"plugins" &&
		    fs::is_regular_file(dir.parent_path() / L"Cinema 4D.exe", ec))
		{
			dir = dir.parent_path();
			exe = dir / L"Cinema 4D.exe";
		}
		else if (ToLowerWide(dir.filename().wstring()) == kPluginFolderName &&
		         ToLowerWide(dir.parent_path().filename().wstring()) == L"plugins" &&
		         fs::is_regular_file(dir.parent_path().parent_path() / L"Cinema 4D.exe", ec))
		{
			dir = dir.parent_path().parent_path();
			exe = dir / L"Cinema 4D.exe";
		}
		else
		{
			return std::nullopt;
		}
	}

	C4DInstallation inst;
	inst.installDir = dir.lexically_normal().wstring();
	inst.pluginsRoot = (dir / L"plugins").lexically_normal().wstring();
	inst.exePath = exe.lexically_normal().wstring();
	inst.source = sourceLabel;

	// Determine version: Cinema 4D.exe PE version -> corelibs/c4d_base.xdl64 -> versionHint -> folder name.
	ExeVersionInfo ver = ReadExeVersionInfo(exe);
	if (ver.majorYear == 0)
	{
		fs::path baseDll = dir / L"corelibs" / L"c4d_base.xdl64";
		if (fs::is_regular_file(baseDll, ec))
			ver = ReadExeVersionInfo(baseDll);
	}
	if (ver.majorYear == 0 && !versionHint.empty())
	{
		ver.majorYear = ParseMajorYearFromText(versionHint);
		ver.displayVersion = versionHint;
	}
	if (ver.majorYear == 0)
	{
		ver.majorYear = ParseMajorYearFromText(dir.filename().wstring());
		if (ver.majorYear == 0)
			ver.majorYear = ParseMajorYearFromText(dir.wstring());
	}

	inst.majorYear = ver.majorYear;
	if (!ver.displayVersion.empty())
		inst.displayVersion = ver.displayVersion;
	else if (inst.majorYear >= 2020)
		inst.displayVersion = std::to_wstring(inst.majorYear);
	else if (inst.majorYear > 0)
		inst.displayVersion = L"R" + std::to_wstring(inst.majorYear);
	else
		inst.displayVersion = L"Unknown";

	inst.supported = IsSupportedYear(inst.majorYear);
	inst.payloadGroup = PayloadGroupForYear(inst.majorYear);
	inst.alreadyInstalled = IsPluginInstalledAt(inst.pluginsRoot);
	inst.selected = inst.supported;
	return inst;
}

inline std::wstring ReadRegString(HKEY key, const wchar_t* valueName)
{
	DWORD type = 0;
	DWORD bytes = 0;
	if (RegQueryValueExW(key, valueName, nullptr, &type, nullptr, &bytes) != ERROR_SUCCESS)
		return {};
	if (type != REG_SZ && type != REG_EXPAND_SZ)
		return {};
	if (bytes < sizeof(wchar_t))
		return {};

	std::wstring buf(bytes / sizeof(wchar_t), L'\0');
	if (RegQueryValueExW(key, valueName, nullptr, &type, reinterpret_cast<LPBYTE>(buf.data()), &bytes) != ERROR_SUCCESS)
		return {};
	while (!buf.empty() && buf.back() == L'\0')
		buf.pop_back();
	return buf;
}

inline void ScanUninstallRegistryKey(HKEY root, REGSAM viewFlag, std::vector<C4DInstallation>& out)
{
	HKEY hUninstall = nullptr;
	if (RegOpenKeyExW(root, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\Uninstall", 0, KEY_READ | viewFlag, &hUninstall) != ERROR_SUCCESS)
		return;

	DWORD index = 0;
	wchar_t subName[256] = {};
	for (;; ++index)
	{
		DWORD subLen = 256;
		if (RegEnumKeyExW(hUninstall, index, subName, &subLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
			break;

		HKEY hApp = nullptr;
		if (RegOpenKeyExW(hUninstall, subName, 0, KEY_READ | viewFlag, &hApp) != ERROR_SUCCESS)
			continue;

		const std::wstring displayName = ReadRegString(hApp, L"DisplayName");
		const std::wstring publisher = ReadRegString(hApp, L"Publisher");
		const bool isC4D = ContainsCaseInsensitive(displayName, L"cinema 4d") ||
		                   (ContainsCaseInsensitive(publisher, L"maxon") && ContainsCaseInsensitive(displayName, L"4d"));
		if (isC4D)
		{
			const std::wstring displayVer = ReadRegString(hApp, L"DisplayVersion");
			const std::wstring hint = !displayVer.empty() ? displayVer : displayName;
			for (const wchar_t* valName : { L"InstallLocation", L"DisplayIcon", L"UninstallString" })
			{
				const std::wstring raw = ReadRegString(hApp, valName);
				const std::wstring path = ExtractPathFromCommandOrIcon(raw);
				if (path.empty())
					continue;
				if (auto inst = InspectC4DInstallDir(path, L"Registry", hint))
				{
					out.push_back(std::move(*inst));
					break;
				}
			}
		}

		RegCloseKey(hApp);
	}

	RegCloseKey(hUninstall);
}

inline void ScanMaxonRegistryRecursive(HKEY key, int depth, std::vector<C4DInstallation>& out)
{
	if (depth > 3)
		return;

	// Inspect string values in this key.
	DWORD valIndex = 0;
	wchar_t valName[256] = {};
	for (;; ++valIndex)
	{
		DWORD nameLen = 256;
		DWORD type = 0;
		DWORD dataBytes = 0;
		const LONG rc = RegEnumValueW(key, valIndex, valName, &nameLen, nullptr, &type, nullptr, &dataBytes);
		if (rc != ERROR_SUCCESS)
			break;
		if ((type == REG_SZ || type == REG_EXPAND_SZ) && dataBytes >= 10 && dataBytes < 4096)
		{
			std::wstring val(dataBytes / sizeof(wchar_t), L'\0');
			if (RegQueryValueExW(key, valName, nullptr, &type, reinterpret_cast<LPBYTE>(val.data()), &dataBytes) == ERROR_SUCCESS)
			{
				while (!val.empty() && val.back() == L'\0')
					val.pop_back();
				if (ContainsCaseInsensitive(val, L"cinema 4d"))
				{
					const std::wstring path = ExtractPathFromCommandOrIcon(val);
					if (!path.empty())
					{
						if (auto inst = InspectC4DInstallDir(path, L"Registry"))
							out.push_back(std::move(*inst));
					}
				}
			}
		}
	}

	// Recurse into subkeys.
	DWORD subIndex = 0;
	wchar_t subName[256] = {};
	for (;; ++subIndex)
	{
		DWORD subLen = 256;
		if (RegEnumKeyExW(key, subIndex, subName, &subLen, nullptr, nullptr, nullptr, nullptr) != ERROR_SUCCESS)
			break;
		HKEY hSub = nullptr;
		if (RegOpenKeyExW(key, subName, 0, KEY_READ, &hSub) == ERROR_SUCCESS)
		{
			ScanMaxonRegistryRecursive(hSub, depth + 1, out);
			RegCloseKey(hSub);
		}
	}
}

inline void ScanAppPathsAndFileAssoc(std::vector<C4DInstallation>& out)
{
	// App Paths
	for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER })
	{
		HKEY hKey = nullptr;
		if (RegOpenKeyExW(root, L"SOFTWARE\\Microsoft\\Windows\\CurrentVersion\\App Paths\\Cinema 4D.exe", 0, KEY_READ | KEY_WOW64_64KEY, &hKey) == ERROR_SUCCESS)
		{
			for (const wchar_t* name : { static_cast<const wchar_t*>(nullptr), L"Path" })
			{
				const std::wstring p = ExtractPathFromCommandOrIcon(ReadRegString(hKey, name));
				if (!p.empty())
				{
					if (auto inst = InspectC4DInstallDir(p, L"Registry"))
						out.push_back(std::move(*inst));
				}
			}
			RegCloseKey(hKey);
		}
	}

	// File association (.c4d -> ProgID -> shell\open\command)
	std::vector<std::wstring> commandKeys = {
		L"Cinema4D.Document\\shell\\open\\command",
		L"Applications\\Cinema 4D.exe\\shell\\open\\command",
	};

	HKEY hExt = nullptr;
	if (RegOpenKeyExW(HKEY_CLASSES_ROOT, L".c4d", 0, KEY_READ, &hExt) == ERROR_SUCCESS)
	{
		std::wstring progId = ReadRegString(hExt, nullptr);
		if (!progId.empty())
			commandKeys.push_back(progId + L"\\shell\\open\\command");
		RegCloseKey(hExt);
	}

	for (const std::wstring& subKey : commandKeys)
	{
		HKEY hCmd = nullptr;
		if (RegOpenKeyExW(HKEY_CLASSES_ROOT, subKey.c_str(), 0, KEY_READ, &hCmd) == ERROR_SUCCESS)
		{
			const std::wstring p = ExtractPathFromCommandOrIcon(ReadRegString(hCmd, nullptr));
			if (!p.empty())
			{
				if (auto inst = InspectC4DInstallDir(p, L"Registry"))
					out.push_back(std::move(*inst));
			}
			RegCloseKey(hCmd);
		}
	}
}

inline void ScanCommonDiskLocations(std::vector<C4DInstallation>& out)
{
	namespace fs = std::filesystem;
	std::vector<fs::path> searchParents;

	const DWORD drives = GetLogicalDrives();
	for (int i = 0; i < 26; ++i)
	{
		if ((drives & (1u << i)) == 0)
			continue;
		wchar_t rootBuf[4] = { static_cast<wchar_t>(L'A' + i), L':', L'\\', L'\0' };
		if (GetDriveTypeW(rootBuf) != DRIVE_FIXED)
			continue;

		const fs::path root(rootBuf);
		searchParents.push_back(root / L"Program Files");
		searchParents.push_back(root / L"Program Files" / L"MAXON");
		searchParents.push_back(root / L"Program Files" / L"Maxon");
		searchParents.push_back(root / L"Program Files (x86)");
		searchParents.push_back(root / L"MAXON");
		searchParents.push_back(root / L"Maxon");
		searchParents.push_back(root);
	}

	std::unordered_set<std::wstring> visitedParents;
	for (const fs::path& parent : searchParents)
	{
		const std::wstring pKey = NormalizePathKey(parent);
		if (!visitedParents.insert(pKey).second)
			continue;

		std::error_code ec;
		if (!fs::is_directory(parent, ec))
			continue;

		for (const auto& entry : fs::directory_iterator(parent, fs::directory_options::skip_permission_denied, ec))
		{
			if (ec)
				break;
			if (!entry.is_directory(ec))
				continue;
			const std::wstring name = entry.path().filename().wstring();
			if (!ContainsCaseInsensitive(name, L"cinema 4d") && !ContainsCaseInsensitive(name, L"c4d"))
				continue;

			if (auto inst = InspectC4DInstallDir(entry.path(), L"Disk"))
				out.push_back(std::move(*inst));
		}
	}
}

inline void ScanMaxonAppDataForPaths(std::vector<C4DInstallation>& out)
{
	namespace fs = std::filesystem;
	std::vector<fs::path> roots;
	for (const wchar_t* envName : { L"ProgramData", L"LOCALAPPDATA" })
	{
		wchar_t buf[MAX_PATH] = {};
		const DWORD n = GetEnvironmentVariableW(envName, buf, MAX_PATH);
		if (n > 0 && n < MAX_PATH)
			roots.push_back(fs::path(buf) / L"Maxon");
	}

	for (const fs::path& root : roots)
	{
		std::error_code ec;
		if (!fs::is_directory(root, ec))
			continue;

		int filesScanned = 0;
		for (auto it = fs::recursive_directory_iterator(root, fs::directory_options::skip_permission_denied, ec);
		     it != fs::recursive_directory_iterator() && !ec && filesScanned < 60; it.increment(ec))
		{
			if (it.depth() > 3)
			{
				it.disable_recursion_pending();
				continue;
			}
			if (!it->is_regular_file(ec))
				continue;
			const std::wstring ext = ToLowerWide(it->path().extension().wstring());
			if (ext != L".json" && ext != L".xml" && ext != L".ini" && ext != L".cfg" && ext != L".txt")
				continue;
			const auto fsize = it->file_size(ec);
			if (ec || fsize == 0 || fsize > 1024 * 1024)
				continue;
			++filesScanned;

			std::ifstream ifs(it->path(), std::ios::binary);
			if (!ifs)
				continue;
			std::string content(static_cast<size_t>(fsize), '\0');
			ifs.read(content.data(), static_cast<std::streamsize>(fsize));
			// Look for "Cinema 4D" path strings in JSON/config files.
			std::string lower = content;
			for (char& ch : lower)
				ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));

			size_t pos = 0;
			while ((pos = lower.find("cinema 4d", pos)) != std::string::npos)
			{
				// Walk backwards to find a drive letter like "C:" or "D:".
				size_t backLimit = (pos > 220) ? pos - 220 : 0;
				size_t drivePos = std::string::npos;
				for (size_t k = pos; k > backLimit; --k)
				{
					if (content[k] == ':' && k >= 1 && std::isalpha(static_cast<unsigned char>(content[k - 1])))
					{
						drivePos = k - 1;
						break;
					}
					if (content[k] == '"' || content[k] == '\n' || content[k] == '\r')
						break;
				}
				if (drivePos != std::string::npos)
				{
					size_t end = pos + 9;
					while (end < content.size() && end - drivePos < 260 &&
					       content[end] != '"' && content[end] != '\n' && content[end] != '\r' && content[end] != '<')
						++end;

					std::string rawPath = content.substr(drivePos, end - drivePos);
					// Unescape JSON "\\" -> "\".
					std::string unescaped;
					unescaped.reserve(rawPath.size());
					for (size_t i = 0; i < rawPath.size(); ++i)
					{
						if (rawPath[i] == '\\' && i + 1 < rawPath.size() && rawPath[i + 1] == '\\')
						{
							unescaped.push_back('\\');
							++i;
						}
						else
						{
							unescaped.push_back(rawPath[i]);
						}
					}
					const std::wstring wpath = ExtractPathFromCommandOrIcon(Utf8ToWideSimple(unescaped));
					if (!wpath.empty())
					{
						if (auto inst = InspectC4DInstallDir(wpath, L"Maxon App"))
							out.push_back(std::move(*inst));
					}
				}
				pos += 9;
			}
		}
	}
}

inline std::vector<C4DInstallation> DetectCinema4DInstallations()
{
	std::vector<C4DInstallation> found;

	// 1. Uninstall registry (HKLM/HKCU x 64/32)
	for (HKEY root : { HKEY_LOCAL_MACHINE, HKEY_CURRENT_USER })
	{
		ScanUninstallRegistryKey(root, KEY_WOW64_64KEY, found);
		ScanUninstallRegistryKey(root, KEY_WOW64_32KEY, found);

		HKEY hMaxon = nullptr;
		if (RegOpenKeyExW(root, L"SOFTWARE\\Maxon", 0, KEY_READ | KEY_WOW64_64KEY, &hMaxon) == ERROR_SUCCESS)
		{
			ScanMaxonRegistryRecursive(hMaxon, 0, found);
			RegCloseKey(hMaxon);
		}
	}

	// 2. App Paths & .c4d file association
	ScanAppPathsAndFileAssoc(found);

	// 3. Common installation directories across all fixed drives
	ScanCommonDiskLocations(found);

	// 4. Maxon App metadata
	ScanMaxonAppDataForPaths(found);

	DeduplicateAndSortInstallations(found);
	return found;
}

inline std::vector<std::wstring> FindRunningCinema4DDirs()
{
	std::vector<std::wstring> runningDirs;
	HANDLE snap = CreateToolhelp32Snapshot(TH32CS_SNAPPROCESS, 0);
	if (snap == INVALID_HANDLE_VALUE)
		return runningDirs;

	PROCESSENTRY32W pe = {};
	pe.dwSize = sizeof(pe);
	if (Process32FirstW(snap, &pe))
	{
		do
		{
			const std::wstring exe = ToLowerWide(pe.szExeFile);
			if (exe == L"cinema 4d.exe" || exe == L"c4dpy.exe" || exe == L"commandline.exe")
			{
				HANDLE proc = OpenProcess(PROCESS_QUERY_LIMITED_INFORMATION, FALSE, pe.th32ProcessID);
				if (proc)
				{
					wchar_t pathBuf[1024] = {};
					DWORD len = 1024;
					if (QueryFullProcessImageNameW(proc, 0, pathBuf, &len))
					{
						std::filesystem::path p(pathBuf);
						runningDirs.push_back(NormalizePathKey(p.parent_path()));
					}
					CloseHandle(proc);
				}
				else
				{
					// Running process detected even if path query failed.
					runningDirs.push_back(L"*");
				}
			}
		} while (Process32NextW(snap, &pe));
	}
	CloseHandle(snap);
	return runningDirs;
}

inline bool IsTargetC4DRunning(const C4DInstallation& target, const std::vector<std::wstring>& runningDirs)
{
	if (runningDirs.empty())
		return false;
	if (target.installDir.empty())
		return false;
	const std::wstring targetKey = NormalizePathKey(target.installDir);
	for (const std::wstring& r : runningDirs)
	{
		if (r == L"*" || r == targetKey)
			return true;
	}
	return false;
}

} // namespace installer

#endif
