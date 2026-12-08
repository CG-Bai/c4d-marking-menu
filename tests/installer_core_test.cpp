// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#include "../installer/source/c4d_detector.h"
#include "../installer/source/installer_core.h"

#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <string>
#include <vector>

namespace
{

using namespace installer;

void TestVersionParsingAndMapping()
{
	assert(ParseMajorYearFromText(L"Maxon Cinema 4D 2026") == 2026);
	assert(ParseMajorYearFromText(L"2025.1.2") == 2025);
	assert(ParseMajorYearFromText(L"2024.4.0.1234") == 2024);
	assert(ParseMajorYearFromText(L"Cinema 4D 2023") == 2023);
	assert(ParseMajorYearFromText(L"Cinema 4D 2027") == 2027);
	assert(ParseMajorYearFromText(L"Maxon Cinema 4D R26") == 26);
	assert(ParseMajorYearFromText(L"Cinema 4D R25") == 25);
	assert(ParseMajorYearFromText(L"120269") == 0);

	assert(IsSupportedYear(2023));
	assert(IsSupportedYear(2024));
	assert(IsSupportedYear(2025));
	assert(IsSupportedYear(2026));
	assert(IsSupportedYear(2027));
	assert(!IsSupportedYear(2022));
	assert(!IsSupportedYear(26));
	assert(!IsSupportedYear(0));

	assert(PayloadGroupForYear(2023) == "2023");
	assert(PayloadGroupForYear(2024) == "2024");
	assert(PayloadGroupForYear(2025) == "2025");
	assert(PayloadGroupForYear(2026) == "2026-2027");
	assert(PayloadGroupForYear(2027) == "2026-2027");
	assert(PayloadGroupForYear(2022).empty());
}

void TestCommandPathExtraction()
{
	assert(ExtractPathFromCommandOrIcon(L"\"C:\\Program Files\\Maxon Cinema 4D 2026\\Cinema 4D.exe\" \"%1\"") ==
	       L"C:\\Program Files\\Maxon Cinema 4D 2026\\Cinema 4D.exe");
	assert(ExtractPathFromCommandOrIcon(L"D:\\Maxon Cinema 4D 2025\\Cinema 4D.exe,0") ==
	       L"D:\\Maxon Cinema 4D 2025\\Cinema 4D.exe");
	assert(ExtractPathFromCommandOrIcon(L"  \"E:\\C4D 2024\\\"  ") == L"E:\\C4D 2024\\");
}

void TestPayloadRoundTripAndSafety()
{
	assert(IsSafeRelativePath("c4d_marking_menu.xdl64"));
	assert(IsSafeRelativePath("res/strings_zh-CN/c4d_strings.str"));
	assert(!IsSafeRelativePath("../evil.dll"));
	assert(!IsSafeRelativePath("/abs/path"));
	assert(!IsSafeRelativePath("res\\backslash"));
	assert(!IsSafeRelativePath("C:/drive"));
	assert(!IsSafeRelativePath(""));

	PayloadArchive src;
	src.entries.push_back({ "2026-2027", "c4d_marking_menu.xdl64", 0, { 0x4D, 0x5A, 0x90, 0x00, 0x26 } });
	src.entries.push_back({ "2024", "c4d_marking_menu.xdl64", 0, { 0x4D, 0x5A, 0x90, 0x00, 0x24 } });
	src.entries.push_back({ "common", "res/c4d_symbols.h", 0, { 'o', 'k', '\n' } });
	src.entries.push_back({ "common", "res/strings_zh-CN/c4d_strings.str", 0, { 'z', 'h' } });

	std::vector<uint8_t> raw = SerializePayloadArchive(src);
	PayloadArchive parsed;
	std::wstring err;
	assert(ParsePayloadArchive(raw.data(), raw.size(), parsed, err));
	assert(parsed.entries.size() == src.entries.size());
	assert(parsed.entries[0].data == src.entries[0].data);

	// Flip 1 byte -> CRC32 must catch corruption.
	std::vector<uint8_t> corrupted = raw;
	corrupted.back() ^= 0xFF;
	PayloadArchive bad;
	assert(!ParsePayloadArchive(corrupted.data(), corrupted.size(), bad, err));
}

void TestFakeC4DInspectInstallAndUninstall()
{
	namespace fs = std::filesystem;
	const fs::path tempRoot = fs::temp_directory_path() / L"c4d_marking_menu_installer_unit_test";
	std::error_code ec;
	fs::remove_all(tempRoot, ec);

	const fs::path c4d2026 = tempRoot / L"Maxon Cinema 4D 2026";
	const fs::path c4dR26 = tempRoot / L"Maxon Cinema 4D R26";
	fs::create_directories(c4d2026);
	fs::create_directories(c4dR26);
	{
		std::ofstream(c4d2026 / L"Cinema 4D.exe", std::ios::binary) << "stub2026";
		std::ofstream(c4dR26 / L"Cinema 4D.exe", std::ios::binary) << "stubR26";
	}

	auto inst2026 = InspectC4DInstallDir(c4d2026, L"Test");
	assert(inst2026.has_value());
	assert(inst2026->majorYear == 2026);
	assert(inst2026->supported);
	assert(inst2026->payloadGroup == "2026-2027");
	assert(!inst2026->alreadyInstalled);

	// Pointing directly at the plugins subfolder should resolve back to the C4D root.
	fs::create_directories(c4d2026 / L"plugins");
	auto instViaPlugins = InspectC4DInstallDir(c4d2026 / L"plugins", L"Test");
	assert(instViaPlugins.has_value());
	assert(NormalizePathKey(instViaPlugins->pluginsRoot) == NormalizePathKey(inst2026->pluginsRoot));

	auto instR26 = InspectC4DInstallDir(c4dR26, L"Test");
	assert(instR26.has_value());
	assert(instR26->majorYear == 26);
	assert(!instR26->supported);

	// Deduplication & sorting puts supported newer versions first.
	std::vector<C4DInstallation> list = { *instR26, *inst2026, *instViaPlugins };
	DeduplicateAndSortInstallations(list);
	assert(list.size() == 2);
	assert(list[0].majorYear == 2026);
	assert(list[1].majorYear == 26);

	// Install & overwrite update & uninstall
	PayloadArchive payload;
	payload.entries.push_back({ "2026-2027", "c4d_marking_menu.xdl64", 0, { 1, 2, 3, 4 } });
	payload.entries.push_back({ "common", "res/c4d_symbols.h", 0, { 'a', 'b' } });

	std::wstring err;
	assert(InstallPluginToTarget(payload, *inst2026, err));
	assert(IsPluginInstalledAt(inst2026->pluginsRoot));
	assert(fs::is_regular_file(c4d2026 / L"plugins" / L"c4d_marking_menu" / L"res" / L"c4d_symbols.h"));

	// Overwrite with updated binary
	payload.entries[0].data = { 9, 8, 7, 6, 5 };
	assert(InstallPluginToTarget(payload, *inst2026, err));
	assert(fs::file_size(c4d2026 / L"plugins" / L"c4d_marking_menu" / L"c4d_marking_menu.xdl64") == 5);

	// Uninstall cleanly
	assert(UninstallPluginFromTarget(*inst2026, err));
	assert(!IsPluginInstalledAt(inst2026->pluginsRoot));
	assert(!fs::exists(c4d2026 / L"plugins" / L"c4d_marking_menu"));

	fs::remove_all(tempRoot, ec);
}

} // namespace

int main()
{
	TestVersionParsingAndMapping();
	TestCommandPathExtraction();
	TestPayloadRoundTripAndSafety();
	TestFakeC4DInspectInstallAndUninstall();
	std::cout << "installer_core_test: ALL PASSED\n";
	return 0;
}
