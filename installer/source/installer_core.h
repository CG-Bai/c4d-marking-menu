// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_INSTALLER_CORE_H
#define MARKING_INSTALLER_CORE_H

#include <algorithm>
#include <array>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <fstream>
#include <string>
#include <string_view>
#include <unordered_set>
#include <vector>

namespace installer
{

inline constexpr char kPayloadMagic[4] = { 'C', 'M', 'M', 'P' };
inline constexpr uint32_t kPayloadFormatVersion = 1;
inline constexpr const wchar_t* kPluginFolderName = L"c4d_marking_menu";
inline constexpr const wchar_t* kPluginBinaryName = L"c4d_marking_menu.xdl64";

struct PayloadEntry
{
	std::string group;   // "2023", "2024", "2025", "2026-2027", or "common"
	std::string relPath; // Forward-slash relative path inside c4d_marking_menu/
	uint32_t crc32 = 0;
	std::vector<uint8_t> data;
};

struct PayloadArchive
{
	std::vector<PayloadEntry> entries;

	bool Empty() const { return entries.empty(); }
};

struct C4DInstallation
{
	std::wstring installDir;     // Cinema 4D root dir (may be empty for custom plugins-only dir)
	std::wstring pluginsRoot;    // Directory where "c4d_marking_menu" folder will be placed
	std::wstring exePath;        // Full path to Cinema 4D.exe (may be empty for custom dir)
	std::wstring displayVersion; // e.g. "2026.0.0" or "2025"
	int majorYear = 0;           // e.g. 2023..2027 (or 26 for R26)
	std::string payloadGroup;    // "2023", "2024", "2025", "2026-2027", or ""
	bool supported = false;
	bool alreadyInstalled = false;
	bool isCustomPath = false;
	bool selected = false;
	std::wstring source;         // "Registry", "Disk", "Manual", etc.

	std::filesystem::path TargetPluginDir() const
	{
		if (pluginsRoot.empty())
			return {};
		return std::filesystem::path(pluginsRoot) / kPluginFolderName;
	}
};

inline uint32_t ComputeCrc32(const uint8_t* data, size_t size)
{
	uint32_t crc = 0xFFFFFFFFu;
	for (size_t i = 0; i < size; ++i)
	{
		crc ^= static_cast<uint32_t>(data[i]);
		for (int bit = 0; bit < 8; ++bit)
		{
			const uint32_t mask = static_cast<uint32_t>(-static_cast<int32_t>(crc & 1u));
			crc = (crc >> 1) ^ (0xEDB88320u & mask);
		}
	}
	return ~crc;
}

inline bool IsSupportedYear(int majorYear)
{
	return majorYear >= 2023 && majorYear <= 2027;
}

inline std::string PayloadGroupForYear(int majorYear)
{
	switch (majorYear)
	{
		case 2023: return "2023";
		case 2024: return "2024";
		case 2025: return "2025";
		case 2026:
		case 2027: return "2026-2027";
		default:   return {};
	}
}

inline std::wstring PayloadGroupLabel(int majorYear)
{
	switch (majorYear)
	{
		case 2023: return L"2023";
		case 2024: return L"2024";
		case 2025: return L"2025";
		case 2026: return L"2026-2027";
		case 2027: return L"2026-2027";
		default:   return L"";
	}
}

inline int ParseMajorYearFromText(std::wstring_view text)
{
	// First pass: look for a standalone 4-digit year in 2020..2035 (e.g. "2026.0.0", "Cinema 4D 2025").
	for (size_t i = 0; i + 4 <= text.size(); ++i)
	{
		const bool leftOk = (i == 0) || !std::iswdigit(text[i - 1]);
		const bool rightOk = (i + 4 == text.size()) || !std::iswdigit(text[i + 4]);
		if (!leftOk || !rightOk)
			continue;
		if (std::iswdigit(text[i]) && std::iswdigit(text[i + 1]) &&
			std::iswdigit(text[i + 2]) && std::iswdigit(text[i + 3]))
		{
			const int val = (text[i] - L'0') * 1000 + (text[i + 1] - L'0') * 100 +
			                (text[i + 2] - L'0') * 10 + (text[i + 3] - L'0');
			if (val >= 2020 && val <= 2035)
				return val;
		}
	}

	// Second pass: recognize legacy Cinema 4D R19..R26 naming so we can mark it clearly as unsupported.
	for (size_t i = 0; i + 3 <= text.size(); ++i)
	{
		if (text[i] != L'R' && text[i] != L'r')
			continue;
		const bool leftOk = (i == 0) || !std::iswalnum(text[i - 1]);
		const bool rightOk = (i + 3 == text.size()) || !std::iswdigit(text[i + 3]);
		if (!leftOk || !rightOk)
			continue;
		if (std::iswdigit(text[i + 1]) && std::iswdigit(text[i + 2]))
		{
			const int r = (text[i + 1] - L'0') * 10 + (text[i + 2] - L'0');
			if (r >= 18 && r <= 26)
				return r;
		}
	}
	return 0;
}

inline std::wstring NormalizePathKey(const std::filesystem::path& path)
{
	std::error_code ec;
	std::filesystem::path normalized = std::filesystem::weakly_canonical(path, ec);
	if (ec || normalized.empty())
		normalized = path.lexically_normal();

	std::wstring s = normalized.wstring();
	for (wchar_t& ch : s)
	{
		if (ch == L'/')
			ch = L'\\';
		else
			ch = static_cast<wchar_t>(std::towlower(ch));
	}
	while (s.size() > 3 && s.back() == L'\\')
		s.pop_back();
	return s;
}

inline bool IsSafeRelativePath(std::string_view rel)
{
	if (rel.empty())
		return false;
	if (rel.front() == '/' || rel.front() == '\\')
		return false;
	if (rel.find(':') != std::string_view::npos)
		return false;
	if (rel.find('\\') != std::string_view::npos)
		return false;

	size_t pos = 0;
	while (pos < rel.size())
	{
		size_t slash = rel.find('/', pos);
		std::string_view part = (slash == std::string_view::npos)
			? rel.substr(pos)
			: rel.substr(pos, slash - pos);
		if (part.empty() || part == "." || part == "..")
			return false;
		if (slash == std::string_view::npos)
			break;
		pos = slash + 1;
	}
	return true;
}

inline std::wstring Utf8ToWideSimple(std::string_view utf8)
{
	std::wstring out;
	out.reserve(utf8.size());
	size_t i = 0;
	while (i < utf8.size())
	{
		const uint8_t c = static_cast<uint8_t>(utf8[i]);
		if (c < 0x80)
		{
			out.push_back(static_cast<wchar_t>(c));
			++i;
		}
		else if ((c & 0xE0) == 0xC0 && i + 1 < utf8.size())
		{
			const uint32_t cp = ((c & 0x1Fu) << 6) | (static_cast<uint8_t>(utf8[i + 1]) & 0x3Fu);
			out.push_back(static_cast<wchar_t>(cp));
			i += 2;
		}
		else if ((c & 0xF0) == 0xE0 && i + 2 < utf8.size())
		{
			const uint32_t cp = ((c & 0x0Fu) << 12) |
			                    ((static_cast<uint8_t>(utf8[i + 1]) & 0x3Fu) << 6) |
			                    (static_cast<uint8_t>(utf8[i + 2]) & 0x3Fu);
			out.push_back(static_cast<wchar_t>(cp));
			i += 3;
		}
		else if ((c & 0xF8) == 0xF0 && i + 3 < utf8.size())
		{
			const uint32_t cp = ((c & 0x07u) << 18) |
			                    ((static_cast<uint8_t>(utf8[i + 1]) & 0x3Fu) << 12) |
			                    ((static_cast<uint8_t>(utf8[i + 2]) & 0x3Fu) << 6) |
			                    (static_cast<uint8_t>(utf8[i + 3]) & 0x3Fu);
			const uint32_t sub = cp - 0x10000u;
			out.push_back(static_cast<wchar_t>(0xD800u + (sub >> 10)));
			out.push_back(static_cast<wchar_t>(0xDC00u + (sub & 0x3FFu)));
			i += 4;
		}
		else
		{
			out.push_back(L'?');
			++i;
		}
	}
	return out;
}

inline uint16_t ReadLe16(const uint8_t* p)
{
	return static_cast<uint16_t>(p[0]) | (static_cast<uint16_t>(p[1]) << 8);
}

inline uint32_t ReadLe32(const uint8_t* p)
{
	return static_cast<uint32_t>(p[0]) |
	       (static_cast<uint32_t>(p[1]) << 8) |
	       (static_cast<uint32_t>(p[2]) << 16) |
	       (static_cast<uint32_t>(p[3]) << 24);
}

inline void WriteLe16(std::vector<uint8_t>& out, uint16_t v)
{
	out.push_back(static_cast<uint8_t>(v & 0xFFu));
	out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
}

inline void WriteLe32(std::vector<uint8_t>& out, uint32_t v)
{
	out.push_back(static_cast<uint8_t>(v & 0xFFu));
	out.push_back(static_cast<uint8_t>((v >> 8) & 0xFFu));
	out.push_back(static_cast<uint8_t>((v >> 16) & 0xFFu));
	out.push_back(static_cast<uint8_t>((v >> 24) & 0xFFu));
}

inline std::vector<uint8_t> SerializePayloadArchive(const PayloadArchive& archive)
{
	std::vector<uint8_t> out;
	out.insert(out.end(), kPayloadMagic, kPayloadMagic + 4);
	WriteLe32(out, kPayloadFormatVersion);
	WriteLe32(out, static_cast<uint32_t>(archive.entries.size()));

	for (const PayloadEntry& entry : archive.entries)
	{
		WriteLe16(out, static_cast<uint16_t>(entry.group.size()));
		WriteLe16(out, static_cast<uint16_t>(entry.relPath.size()));
		WriteLe32(out, static_cast<uint32_t>(entry.data.size()));
		const uint32_t crc = ComputeCrc32(entry.data.data(), entry.data.size());
		WriteLe32(out, crc);
		out.insert(out.end(), entry.group.begin(), entry.group.end());
		out.insert(out.end(), entry.relPath.begin(), entry.relPath.end());
		out.insert(out.end(), entry.data.begin(), entry.data.end());
	}
	return out;
}

inline bool ParsePayloadArchive(const uint8_t* raw, size_t size, PayloadArchive& outArchive, std::wstring& outError)
{
	outArchive.entries.clear();
	if (!raw || size < 12)
	{
		outError = L"Payload data is truncated or empty.";
		return false;
	}
	if (raw[0] != kPayloadMagic[0] || raw[1] != kPayloadMagic[1] ||
	    raw[2] != kPayloadMagic[2] || raw[3] != kPayloadMagic[3])
	{
		outError = L"Invalid payload header magic.";
		return false;
	}
	const uint32_t version = ReadLe32(raw + 4);
	if (version != kPayloadFormatVersion)
	{
		outError = L"Unsupported payload format version.";
		return false;
	}
	const uint32_t count = ReadLe32(raw + 8);
	if (count == 0 || count > 4096)
	{
		outError = L"Invalid payload entry count.";
		return false;
	}

	size_t offset = 12;
	outArchive.entries.reserve(count);
	for (uint32_t i = 0; i < count; ++i)
	{
		if (offset + 12 > size)
		{
			outError = L"Unexpected end of payload entry header.";
			return false;
		}
		const uint16_t groupLen = ReadLe16(raw + offset);
		const uint16_t relPathLen = ReadLe16(raw + offset + 2);
		const uint32_t dataLen = ReadLe32(raw + offset + 4);
		const uint32_t expectedCrc = ReadLe32(raw + offset + 8);
		offset += 12;

		const size_t totalEntryBytes = static_cast<size_t>(groupLen) + static_cast<size_t>(relPathLen) + static_cast<size_t>(dataLen);
		if (offset + totalEntryBytes > size)
		{
			outError = L"Unexpected end of payload entry data.";
			return false;
		}

		PayloadEntry entry;
		entry.group.assign(reinterpret_cast<const char*>(raw + offset), groupLen);
		offset += groupLen;
		entry.relPath.assign(reinterpret_cast<const char*>(raw + offset), relPathLen);
		offset += relPathLen;

		if (!IsSafeRelativePath(entry.relPath))
		{
			outError = L"Unsafe relative path in payload.";
			return false;
		}

		entry.data.assign(raw + offset, raw + offset + dataLen);
		offset += dataLen;
		entry.crc32 = expectedCrc;

		const uint32_t actualCrc = ComputeCrc32(entry.data.data(), entry.data.size());
		if (actualCrc != expectedCrc)
		{
			outError = L"Payload integrity check (CRC32) failed.";
			return false;
		}

		outArchive.entries.push_back(std::move(entry));
	}

	return true;
}

inline bool IsPluginInstalledAt(const std::filesystem::path& pluginsRoot)
{
	if (pluginsRoot.empty())
		return false;
	std::error_code ec;
	return std::filesystem::is_regular_file(pluginsRoot / kPluginFolderName / kPluginBinaryName, ec);
}

inline void DeduplicateAndSortInstallations(std::vector<C4DInstallation>& items)
{
	std::vector<C4DInstallation> unique;
	std::unordered_set<std::wstring> seen;
	for (auto& item : items)
	{
		const std::wstring key = NormalizePathKey(item.pluginsRoot.empty() ? std::filesystem::path(item.installDir)
		                                                                   : std::filesystem::path(item.pluginsRoot));
		if (key.empty() || !seen.insert(key).second)
			continue;
		unique.push_back(std::move(item));
	}

	std::sort(unique.begin(), unique.end(), [](const C4DInstallation& a, const C4DInstallation& b) {
		if (a.supported != b.supported)
			return a.supported > b.supported;
		if (a.majorYear != b.majorYear)
			return a.majorYear > b.majorYear;
		return NormalizePathKey(a.pluginsRoot) < NormalizePathKey(b.pluginsRoot);
	});

	items = std::move(unique);
}

inline bool InstallPluginToTarget(const PayloadArchive& archive, const C4DInstallation& target, std::wstring& outError)
{
	if (!target.supported || target.payloadGroup.empty())
	{
		outError = L"Unsupported Cinema 4D version.";
		return false;
	}
	if (target.pluginsRoot.empty())
	{
		outError = L"Target plugins directory is empty.";
		return false;
	}

	std::vector<const PayloadEntry*> selectedEntries;
	bool hasBinary = false;
	for (const PayloadEntry& entry : archive.entries)
	{
		if (entry.group == target.payloadGroup || entry.group == "common")
		{
			selectedEntries.push_back(&entry);
			if (entry.relPath == "c4d_marking_menu.xdl64")
				hasBinary = true;
		}
	}
	if (!hasBinary || selectedEntries.empty())
	{
		outError = L"Matching plugin binary for this Cinema 4D version was not found in installer payload.";
		return false;
	}

	namespace fs = std::filesystem;
	std::error_code ec;
	const fs::path pluginsRoot(target.pluginsRoot);
	fs::create_directories(pluginsRoot, ec);
	if (ec)
	{
		outError = L"Failed to create plugins folder (permission denied or invalid path).";
		return false;
	}

	const fs::path finalDir = pluginsRoot / kPluginFolderName;
	const fs::path stageDir = pluginsRoot / L"c4d_marking_menu._installing_tmp";
	const fs::path backupDir = pluginsRoot / L"c4d_marking_menu._backup_tmp";

	// Clean any leftover temp folders from interrupted runs.
	fs::remove_all(stageDir, ec);
	ec.clear();
	fs::remove_all(backupDir, ec);
	ec.clear();

	fs::create_directories(stageDir, ec);
	if (ec)
	{
		outError = L"Failed to create staging directory in plugins folder.";
		return false;
	}

	// Write all files into staging directory first.
	for (const PayloadEntry* entry : selectedEntries)
	{
		const fs::path rel = fs::path(Utf8ToWideSimple(entry->relPath));
		const fs::path dest = stageDir / rel;
		fs::create_directories(dest.parent_path(), ec);
		if (ec)
		{
			fs::remove_all(stageDir, ec);
			outError = L"Failed to create subdirectory inside staging folder.";
			return false;
		}

		std::ofstream ofs(dest, std::ios::binary | std::ios::trunc);
		if (!ofs)
		{
			fs::remove_all(stageDir, ec);
			outError = L"Failed to open destination file for writing.";
			return false;
		}
		if (!entry->data.empty())
			ofs.write(reinterpret_cast<const char*>(entry->data.data()), static_cast<std::streamsize>(entry->data.size()));
		ofs.close();
		if (!ofs)
		{
			fs::remove_all(stageDir, ec);
			outError = L"Failed to write plugin file data.";
			return false;
		}
	}

	// Swap existing installation safely so a locked .xdl64 never corrupts the install.
	bool movedExisting = false;
	if (fs::exists(finalDir, ec))
	{
		ec.clear();
		fs::rename(finalDir, backupDir, ec);
		if (ec)
		{
			fs::remove_all(stageDir, ec);
			outError = L"Cannot replace existing plugin folder. Please close Cinema 4D and try again.";
			return false;
		}
		movedExisting = true;
	}

	ec.clear();
	fs::rename(stageDir, finalDir, ec);
	if (ec)
	{
		// Roll back backup if swap failed.
		if (movedExisting)
		{
			std::error_code rbEc;
			fs::rename(backupDir, finalDir, rbEc);
		}
		fs::remove_all(stageDir, ec);
		outError = L"Failed to finalize plugin directory swap.";
		return false;
	}

	if (movedExisting)
	{
		std::error_code rmEc;
		fs::remove_all(backupDir, rmEc);
	}

	if (!IsPluginInstalledAt(pluginsRoot))
	{
		outError = L"Post-install verification failed: c4d_marking_menu.xdl64 not found.";
		return false;
	}

	return true;
}

inline bool UninstallPluginFromTarget(const C4DInstallation& target, std::wstring& outError)
{
	if (target.pluginsRoot.empty())
	{
		outError = L"Target plugins directory is empty.";
		return false;
	}
	namespace fs = std::filesystem;
	const fs::path finalDir = fs::path(target.pluginsRoot) / kPluginFolderName;
	std::error_code ec;
	if (!fs::exists(finalDir, ec))
		return true;

	// Test rename first so partial deletion doesn't happen if Cinema 4D has the .xdl64 locked.
	const fs::path removingDir = fs::path(target.pluginsRoot) / L"c4d_marking_menu._removing_tmp";
	fs::remove_all(removingDir, ec);
	ec.clear();
	fs::rename(finalDir, removingDir, ec);
	if (ec)
	{
		outError = L"Cannot remove plugin folder. Please close Cinema 4D and try again.";
		return false;
	}
	fs::remove_all(removingDir, ec);
	if (ec)
	{
		outError = L"Failed to delete plugin files completely.";
		return false;
	}
	return true;
}

} // namespace installer

#endif
