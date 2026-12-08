// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif

#include <windows.h>
#include <windowsx.h>
#include <commctrl.h>
#include <compressapi.h>
#include <dwmapi.h>
#include <objidl.h>
#include <shellapi.h>
#include <shlobj.h>
#include <shobjidl.h>

#include <algorithm>
namespace Gdiplus
{
using std::max;
using std::min;
}
#include <gdiplus.h>

#include "c4d_detector.h"
#include "installer_core.h"
#include "resource.h"
#include "../../plugins/c4d_marking_menu/source/plugin_ids.h"

#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace
{

using namespace installer;

constexpr int kBaseWinW = 740;
constexpr int kBaseWinH = 580;

enum class BannerKind
{
	Info,
	Success,
	Warning,
	Error
};

enum class HitKind
{
	None,
	LangZh,
	LangEn,
	BtnRescan,
	BtnBrowse,
	BtnToggleAll,
	RowItem,
	BtnOpenFolder,
	BtnUninstall,
	BtnInstall,
	BtnClose
};

struct HitTarget
{
	HitKind kind = HitKind::None;
	int index = -1;
	bool operator==(const HitTarget& other) const { return kind == other.kind && index == other.index; }
	bool operator!=(const HitTarget& other) const { return !(*this == other); }
};

struct UiRect
{
	float x = 0;
	float y = 0;
	float w = 0;
	float h = 0;

	bool Contains(float px, float py) const
	{
		return px >= x && px < x + w && py >= y && py < y + h;
	}
	Gdiplus::RectF ToRectF() const { return Gdiplus::RectF(x, y, w, h); }
};

std::wstring WideFromUtf8(std::string_view utf8)
{
	if (utf8.empty())
		return {};
	const int len = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
	if (len <= 0)
		return Utf8ToWideSimple(utf8);
	std::wstring out(static_cast<size_t>(len), L'\0');
	MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), len);
	return out;
}

std::string Utf8FromWide(std::wstring_view wide)
{
	if (wide.empty())
		return {};
	const int len = WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), nullptr, 0, nullptr, nullptr);
	if (len <= 0)
		return {};
	std::string out(static_cast<size_t>(len), '\0');
	WideCharToMultiByte(CP_UTF8, 0, wide.data(), static_cast<int>(wide.size()), out.data(), len, nullptr, nullptr);
	return out;
}

bool LoadEmbeddedPayload(PayloadArchive& outArchive, std::wstring& outError)
{
	HRSRC res = FindResourceW(nullptr, MAKEINTRESOURCEW(IDR_PAYLOAD), RT_RCDATA);
	if (!res)
	{
		outError = L"Embedded installer payload resource not found.";
		return false;
	}
	HGLOBAL hData = LoadResource(nullptr, res);
	if (!hData)
	{
		outError = L"Failed to load embedded payload resource.";
		return false;
	}
	const DWORD compSize = SizeofResource(nullptr, res);
	const void* compPtr = LockResource(hData);
	if (!compPtr || compSize == 0)
	{
		outError = L"Embedded payload resource is empty.";
		return false;
	}

	DECOMPRESSOR_HANDLE decompressor = nullptr;
	if (!CreateDecompressor(COMPRESS_ALGORITHM_LZMS, nullptr, &decompressor))
	{
		outError = L"Failed to initialize Windows LZMS decompressor.";
		return false;
	}

	SIZE_T rawSize = 0;
	BOOL ok = Decompress(decompressor, compPtr, compSize, nullptr, 0, &rawSize);
	if (!ok && GetLastError() != ERROR_INSUFFICIENT_BUFFER)
	{
		CloseDecompressor(decompressor);
		outError = L"Failed to query uncompressed payload size.";
		return false;
	}
	if (rawSize == 0 || rawSize > 128u * 1024u * 1024u)
	{
		CloseDecompressor(decompressor);
		outError = L"Invalid uncompressed payload size.";
		return false;
	}

	std::vector<uint8_t> raw(rawSize);
	SIZE_T written = 0;
	ok = Decompress(decompressor, compPtr, compSize, raw.data(), raw.size(), &written);
	CloseDecompressor(decompressor);
	if (!ok || written == 0)
	{
		outError = L"Failed to decompress embedded plugin payload.";
		return false;
	}

	return ParsePayloadArchive(raw.data(), written, outArchive, outError);
}

bool IsProcessElevated()
{
	HANDLE token = nullptr;
	if (!OpenProcessToken(GetCurrentProcess(), TOKEN_QUERY, &token))
		return false;
	TOKEN_ELEVATION elev = {};
	DWORD size = sizeof(elev);
	const bool elevated = GetTokenInformation(token, TokenElevation, &elev, sizeof(elev), &size) && elev.TokenIsElevated != 0;
	CloseHandle(token);
	return elevated;
}

bool CanWriteDirectory(const std::filesystem::path& targetDir)
{
	namespace fs = std::filesystem;
	std::error_code ec;
	fs::path probeParent = targetDir;
	while (!probeParent.empty() && !fs::exists(probeParent, ec))
	{
		const fs::path parent = probeParent.parent_path();
		if (parent == probeParent)
			break;
		probeParent = parent;
	}
	if (probeParent.empty() || !fs::is_directory(probeParent, ec))
		return false;

	const fs::path probeFile = probeParent / (L"._c4d_mm_write_probe_" + std::to_wstring(GetCurrentProcessId()) + L".tmp");
	HANDLE h = CreateFileW(probeFile.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS,
	                       FILE_ATTRIBUTE_TEMPORARY | FILE_FLAG_DELETE_ON_CLOSE, nullptr);
	if (h == INVALID_HANDLE_VALUE)
		return false;
	CloseHandle(h);
	return true;
}

std::wstring GetSelfExePath()
{
	wchar_t buf[MAX_PATH * 4] = {};
	const DWORD len = GetModuleFileNameW(nullptr, buf, static_cast<DWORD>(std::size(buf)));
	return std::wstring(buf, len);
}

void AddRoundedRectPath(Gdiplus::GraphicsPath& path, const Gdiplus::RectF& r, float radius)
{
	const float d = std::min(radius * 2.0f, std::min(r.Width, r.Height));
	if (d <= 0.5f)
	{
		path.AddRectangle(r);
		return;
	}
	path.AddArc(r.X, r.Y, d, d, 180.0f, 90.0f);
	path.AddArc(r.X + r.Width - d, r.Y, d, d, 270.0f, 90.0f);
	path.AddArc(r.X + r.Width - d, r.Y + r.Height - d, d, d, 0.0f, 90.0f);
	path.AddArc(r.X, r.Y + r.Height - d, d, d, 90.0f, 90.0f);
	path.CloseFigure();
}

void FillRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& fill)
{
	Gdiplus::GraphicsPath path;
	AddRoundedRectPath(path, r, radius);
	Gdiplus::SolidBrush br(fill);
	g.FillPath(&br, &path);
}

void StrokeRoundRect(Gdiplus::Graphics& g, const Gdiplus::RectF& r, float radius, const Gdiplus::Color& stroke, float width = 1.0f)
{
	Gdiplus::GraphicsPath path;
	AddRoundedRectPath(path, r, radius);
	Gdiplus::Pen pen(stroke, width);
	g.DrawPath(&pen, &path);
}

std::wstring PickFolderDialog(HWND owner, const std::wstring& title)
{
	std::wstring chosen;
	IFileOpenDialog* dlg = nullptr;
	HRESULT hr = CoCreateInstance(CLSID_FileOpenDialog, nullptr, CLSCTX_INPROC_SERVER, IID_PPV_ARGS(&dlg));
	if (SUCCEEDED(hr) && dlg)
	{
		DWORD opts = 0;
		if (SUCCEEDED(dlg->GetOptions(&opts)))
			dlg->SetOptions(opts | FOS_PICKFOLDERS | FOS_PATHMUSTEXIST | FOS_FORCEFILESYSTEM);
		dlg->SetTitle(title.c_str());
		if (SUCCEEDED(dlg->Show(owner)))
		{
			IShellItem* item = nullptr;
			if (SUCCEEDED(dlg->GetResult(&item)) && item)
			{
				PWSTR path = nullptr;
				if (SUCCEEDED(item->GetDisplayName(SIGDN_FILESYSPATH, &path)) && path)
				{
					chosen = path;
					CoTaskMemFree(path);
				}
				item->Release();
			}
		}
		dlg->Release();
	}
	return chosen;
}

class InstallerWindow
{
public:
	bool zh = true;
	HWND hwnd = nullptr;
	UINT dpi = 96;
	PayloadArchive payload;
	std::wstring payloadError;
	std::vector<C4DInstallation> items;
	std::vector<std::wstring> runningDirs;
	std::wstring lastInstalledDir;

	BannerKind bannerKind = BannerKind::Info;
	std::wstring bannerText;
	float scrollY = 0.0f;
	HitTarget hover;
	HitTarget pressed;
	bool trackingMouse = false;

	// Cached layout rectangles in physical client pixels.
	UiRect rcLangZh, rcLangEn;
	UiRect rcBtnRescan, rcBtnBrowse, rcBtnToggleAll;
	UiRect rcListCard;
	UiRect rcBanner, rcBtnOpenFolder;
	UiRect rcBtnUninstall, rcBtnInstall, rcBtnClose;
	std::vector<UiRect> rcRows;

	float S(float logical) const { return logical * (static_cast<float>(dpi) / 96.0f); }
	int Si(float logical) const { return static_cast<int>(std::lround(S(logical))); }

	const wchar_t* T(const wchar_t* cn, const wchar_t* en) const { return zh ? cn : en; }

	std::wstring VersionStringW() const { return WideFromUtf8(marking::kPluginVersion); }

	void InitDefaultLanguage()
	{
		const LANGID lang = GetUserDefaultUILanguage();
		zh = (PRIMARYLANGID(lang) == LANG_CHINESE);
	}

	void SetDefaultBanner()
	{
		if (!payloadError.empty())
		{
			bannerKind = BannerKind::Error;
			bannerText = payloadError;
			return;
		}
		bannerKind = BannerKind::Info;
		if (items.empty())
		{
			bannerText = T(
				L"未自动检测到 Cinema 4D。请点击“手动添加目录...”选择 C4D 安装目录或自定义 plugins 目录。",
				L"No Cinema 4D installations found automatically. Click \"Add Folder...\" to choose your C4D or plugins directory.");
		}
		else
		{
			bannerText = T(
				L"安装前请先关闭 Cinema 4D。点击“一键安装”后会自动匹配对应版本并写入 plugins\\c4d_marking_menu。",
				L"Close Cinema 4D before installing. Click Install to deploy the matching version into plugins\\c4d_marking_menu.");
		}
	}

	void RefreshDetection(bool preserveCustom = true)
	{
		std::vector<C4DInstallation> customKeep;
		if (preserveCustom)
		{
			for (const auto& it : items)
			{
				if (it.isCustomPath)
					customKeep.push_back(it);
			}
		}

		items = DetectCinema4DInstallations();
		for (auto& c : customKeep)
		{
			c.alreadyInstalled = IsPluginInstalledAt(c.pluginsRoot);
			items.push_back(std::move(c));
		}
		DeduplicateAndSortInstallations(items);
		runningDirs = FindRunningCinema4DDirs();
		scrollY = 0.0f;
		ClampScroll();
		if (lastInstalledDir.empty())
			SetDefaultBanner();
		Invalidate();
	}

	void RefreshInstalledFlagsOnly()
	{
		runningDirs = FindRunningCinema4DDirs();
		for (auto& it : items)
			it.alreadyInstalled = IsPluginInstalledAt(it.pluginsRoot);
		Invalidate();
	}

	int CountSelectedSupported() const
	{
		int n = 0;
		for (const auto& it : items)
		{
			if (it.supported && it.selected)
				++n;
		}
		return n;
	}

	int CountSelectedInstalled() const
	{
		int n = 0;
		for (const auto& it : items)
		{
			if (it.supported && it.selected && it.alreadyInstalled)
				++n;
		}
		return n;
	}

	int CountAllSupported() const
	{
		int n = 0;
		for (const auto& it : items)
		{
			if (it.supported)
				++n;
		}
		return n;
	}

	void UpdateLayout(int clientW, int clientH)
	{
		const float w = static_cast<float>(clientW);
		const float h = static_cast<float>(clientH);
		const float pad = S(24.0f);

		// Header language switcher
		const float langW = S(42.0f);
		const float langH = S(28.0f);
		const float langY = S(24.0f);
		rcLangEn = { w - pad - langW, langY, langW, langH };
		rcLangZh = { rcLangEn.x - langW - S(2.0f), langY, langW, langH };

		// Toolbar
		const float tbY = S(90.0f);
		const float tbH = S(30.0f);
		const float gap = S(8.0f);
		const float wToggle = S(zh ? 78.0f : 86.0f);
		const float wBrowse = S(zh ? 124.0f : 114.0f);
		const float wRescan = S(zh ? 82.0f : 76.0f);

		rcBtnToggleAll = { w - pad - wToggle, tbY, wToggle, tbH };
		rcBtnBrowse = { rcBtnToggleAll.x - gap - wBrowse, tbY, wBrowse, tbH };
		rcBtnRescan = { rcBtnBrowse.x - gap - wRescan, tbY, wRescan, tbH };

		// Footer
		const float footerH = S(40.0f);
		const float footerY = h - pad - footerH;
		const float wClose = S(92.0f);
		const float wInstall = S(168.0f);
		const float wUninstall = S(zh ? 112.0f : 138.0f);
		rcBtnClose = { w - pad - wClose, footerY, wClose, footerH };
		rcBtnInstall = { rcBtnClose.x - S(10.0f) - wInstall, footerY, wInstall, footerH };
		rcBtnUninstall = { pad, footerY, wUninstall, footerH };

		// Status banner
		const float bannerH = S(48.0f);
		const float bannerY = footerY - S(14.0f) - bannerH;
		rcBanner = { pad, bannerY, w - pad * 2.0f, bannerH };
		const float openW = S(zh ? 88.0f : 96.0f);
		const float openH = S(28.0f);
		rcBtnOpenFolder = { rcBanner.x + rcBanner.w - S(10.0f) - openW, rcBanner.y + (bannerH - openH) * 0.5f, openW, openH };

		// List card
		const float listTop = S(130.0f);
		const float listBottom = bannerY - S(12.0f);
		rcListCard = { pad, listTop, w - pad * 2.0f, std::max(S(120.0f), listBottom - listTop) };

		ClampScroll();

		rcRows.clear();
		rcRows.reserve(items.size());
		const float rowPad = S(10.0f);
		const float rowH = S(66.0f);
		const float rowGap = S(8.0f);
		const bool needScrollbar = ContentHeight() > rcListCard.h;
		const float rowW = rcListCard.w - rowPad * 2.0f - (needScrollbar ? S(10.0f) : 0.0f);
		float y = rcListCard.y + rowPad - scrollY;
		for (size_t i = 0; i < items.size(); ++i)
		{
			rcRows.push_back({ rcListCard.x + rowPad, y, rowW, rowH });
			y += rowH + rowGap;
		}
	}

	float ContentHeight() const
	{
		if (items.empty())
			return 0.0f;
		return S(10.0f) * 2.0f + static_cast<float>(items.size()) * S(66.0f) + static_cast<float>(items.size() - 1) * S(8.0f);
	}

	void ClampScroll()
	{
		const float maxScroll = std::max(0.0f, ContentHeight() - rcListCard.h);
		scrollY = std::clamp(scrollY, 0.0f, maxScroll);
	}

	HitTarget HitTest(float px, float py) const
	{
		if (rcLangZh.Contains(px, py)) return { HitKind::LangZh, -1 };
		if (rcLangEn.Contains(px, py)) return { HitKind::LangEn, -1 };
		if (rcBtnRescan.Contains(px, py)) return { HitKind::BtnRescan, -1 };
		if (rcBtnBrowse.Contains(px, py)) return { HitKind::BtnBrowse, -1 };
		if (rcBtnToggleAll.Contains(px, py)) return { HitKind::BtnToggleAll, -1 };
		if (!lastInstalledDir.empty() && bannerKind == BannerKind::Success && rcBtnOpenFolder.Contains(px, py))
			return { HitKind::BtnOpenFolder, -1 };
		if (rcBtnUninstall.Contains(px, py)) return { HitKind::BtnUninstall, -1 };
		if (rcBtnInstall.Contains(px, py)) return { HitKind::BtnInstall, -1 };
		if (rcBtnClose.Contains(px, py)) return { HitKind::BtnClose, -1 };

		if (rcListCard.Contains(px, py))
		{
			for (size_t i = 0; i < rcRows.size(); ++i)
			{
				if (rcRows[i].Contains(px, py))
					return { HitKind::RowItem, static_cast<int>(i) };
			}
		}
		return {};
	}

	void Invalidate() const
	{
		if (hwnd)
			InvalidateRect(hwnd, nullptr, FALSE);
	}

	void HandleBrowseFolder()
	{
		const std::wstring picked = PickFolderDialog(
			hwnd,
			T(L"选择 Cinema 4D 安装目录或自定义 plugins 文件夹", L"Select Cinema 4D installation folder or custom plugins folder"));
		if (picked.empty())
			return;

		// 1. Try inspecting as a Cinema 4D installation directory (or its plugins subfolder).
		if (auto inst = InspectC4DInstallDir(picked, L"Manual"))
		{
			inst->isCustomPath = true;
			if (!inst->supported)
			{
				bannerKind = BannerKind::Warning;
				bannerText = T(
					L"检测到该目录为不受支持的 Cinema 4D 版本（本插件支持 Cinema 4D 2023 – 2027）。",
					L"The selected Cinema 4D version is not supported (supported versions: Cinema 4D 2023 – 2027).");
				items.push_back(std::move(*inst));
				DeduplicateAndSortInstallations(items);
				Invalidate();
				return;
			}
			items.push_back(std::move(*inst));
			DeduplicateAndSortInstallations(items);
			bannerKind = BannerKind::Info;
			bannerText = T(L"已添加 Cinema 4D 目录并自动识别版本。", L"Added Cinema 4D folder with auto-detected version.");
			Invalidate();
			return;
		}

		// 2. Not a C4D root dir -> custom plugins directory! Ask which C4D version via clean popup menu.
		HMENU menu = CreatePopupMenu();
		AppendMenuW(menu, MF_STRING, 2026, T(L"安装 Cinema 4D 2026 / 2027 版本到此目录", L"Install Cinema 4D 2026 / 2027 build here"));
		AppendMenuW(menu, MF_STRING, 2025, T(L"安装 Cinema 4D 2025 版本到此目录", L"Install Cinema 4D 2025 build here"));
		AppendMenuW(menu, MF_STRING, 2024, T(L"安装 Cinema 4D 2024 版本到此目录", L"Install Cinema 4D 2024 build here"));
		AppendMenuW(menu, MF_STRING, 2023, T(L"安装 Cinema 4D 2023 版本到此目录", L"Install Cinema 4D 2023 build here"));

		POINT pt = { static_cast<LONG>(rcBtnBrowse.x), static_cast<LONG>(rcBtnBrowse.y + rcBtnBrowse.h) };
		ClientToScreen(hwnd, &pt);
		const UINT chosenYear = static_cast<UINT>(TrackPopupMenu(
			menu, TPM_RETURNCMD | TPM_LEFTALIGN | TPM_TOPALIGN, pt.x, pt.y, 0, hwnd, nullptr));
		DestroyMenu(menu);

		if (chosenYear < 2023 || chosenYear > 2027)
			return;

		std::filesystem::path pluginsRoot(picked);
		if (ToLowerWide(pluginsRoot.filename().wstring()) == kPluginFolderName)
			pluginsRoot = pluginsRoot.parent_path();

		C4DInstallation custom;
		custom.pluginsRoot = pluginsRoot.lexically_normal().wstring();
		custom.majorYear = static_cast<int>(chosenYear);
		custom.displayVersion = (chosenYear == 2026) ? L"2026 / 2027" : std::to_wstring(chosenYear);
		custom.payloadGroup = PayloadGroupForYear(custom.majorYear);
		custom.supported = true;
		custom.alreadyInstalled = IsPluginInstalledAt(custom.pluginsRoot);
		custom.isCustomPath = true;
		custom.selected = true;
		custom.source = L"Manual";

		items.push_back(std::move(custom));
		DeduplicateAndSortInstallations(items);
		bannerKind = BannerKind::Info;
		bannerText = T(L"已添加自定义插件目录。", L"Added custom plugins folder.");
		Invalidate();
	}

	bool RelaunchElevatedForJob(bool isInstall, const std::vector<C4DInstallation>& targets)
	{
		wchar_t tempDir[MAX_PATH] = {};
		if (!GetTempPathW(MAX_PATH, tempDir))
			return false;
		const std::filesystem::path jobPath =
			std::filesystem::path(tempDir) / (L"c4d_mm_job_" + std::to_wstring(GetCurrentProcessId()) + L".txt");

		{
			std::ofstream ofs(jobPath, std::ios::binary | std::ios::trunc);
			if (!ofs)
				return false;
			ofs << (isInstall ? "INSTALL\n" : "UNINSTALL\n");
			ofs << (zh ? "zh\n" : "en\n");
			for (const auto& t : targets)
			{
				ofs << t.majorYear << "|" << Utf8FromWide(t.pluginsRoot) << "|" << Utf8FromWide(t.installDir) << "\n";
			}
		}

		const std::wstring selfExe = GetSelfExePath();
		const std::wstring params = L"--gui-job \"" + jobPath.wstring() + L"\"";
		SHELLEXECUTEINFOW sei = {};
		sei.cbSize = sizeof(sei);
		sei.fMask = SEE_MASK_NOASYNC;
		sei.hwnd = hwnd;
		sei.lpVerb = L"runas";
		sei.lpFile = selfExe.c_str();
		sei.lpParameters = params.c_str();
		sei.nShow = SW_SHOWNORMAL;

		if (!ShellExecuteExW(&sei))
		{
			std::error_code ec;
			std::filesystem::remove(jobPath, ec);
			const DWORD err = GetLastError();
			bannerKind = BannerKind::Warning;
			if (err == ERROR_CANCELLED)
			{
				bannerText = T(
					L"已取消管理员授权。安装到 Program Files 目录需要管理员权限。",
					L"Administrator elevation cancelled. Writing to Program Files requires admin permission.");
			}
			else
			{
				bannerText = T(
					L"无法请求管理员权限，请右键安装程序选择“以管理员身份运行”。",
					L"Failed to request administrator permission. Please right-click and Run as Administrator.");
			}
			Invalidate();
			return false;
		}

		// Elevated instance launched -> close this non-elevated instance cleanly.
		DestroyWindow(hwnd);
		return true;
	}

	void ExecuteOperation(bool isInstall, const std::vector<C4DInstallation>& explicitTargets = {})
	{
		if (isInstall && payload.Empty())
		{
			bannerKind = BannerKind::Error;
			bannerText = payloadError.empty() ? T(L"安装包内置数据无效。", L"Embedded installer payload is invalid.") : payloadError;
			Invalidate();
			return;
		}

		std::vector<C4DInstallation> targets = explicitTargets;
		if (targets.empty())
		{
			for (const auto& it : items)
			{
				if (!it.supported || !it.selected)
					continue;
				if (!isInstall && !it.alreadyInstalled)
					continue;
				targets.push_back(it);
			}
		}

		if (targets.empty())
			return;

		// Check if any selected Cinema 4D instance is currently running.
		runningDirs = FindRunningCinema4DDirs();
		for (const auto& t : targets)
		{
			if (IsTargetC4DRunning(t, runningDirs))
			{
				bannerKind = BannerKind::Warning;
				bannerText = T(
					L"检测到目标 Cinema 4D 正在运行！请先完全关闭 Cinema 4D 后再点击安装/卸载。",
					L"Target Cinema 4D is currently running! Please close Cinema 4D completely and try again.");
				Invalidate();
				return;
			}
		}

		// Check write permissions before touching disk; request UAC elevation if needed.
		if (!IsProcessElevated())
		{
			bool needElevation = false;
			for (const auto& t : targets)
			{
				if (!CanWriteDirectory(t.pluginsRoot))
				{
					needElevation = true;
					break;
				}
			}
			if (needElevation)
			{
				RelaunchElevatedForJob(isInstall, targets);
				return;
			}
		}

		int okCount = 0;
		int failCount = 0;
		std::wstring firstErr;
		std::wstring firstSuccessDir;

		for (const auto& t : targets)
		{
			std::wstring err;
			const bool ok = isInstall
				? InstallPluginToTarget(payload, t, err)
				: UninstallPluginFromTarget(t, err);
			if (ok)
			{
				++okCount;
				if (firstSuccessDir.empty())
					firstSuccessDir = isInstall ? t.TargetPluginDir().wstring() : t.pluginsRoot;
			}
			else
			{
				++failCount;
				if (firstErr.empty())
					firstErr = err;
			}
		}

		RefreshInstalledFlagsOnly();

		if (failCount == 0 && okCount > 0)
		{
			bannerKind = BannerKind::Success;
			lastInstalledDir = isInstall ? firstSuccessDir : L"";
			if (isInstall)
			{
				bannerText = zh
					? (L"安装成功！已安装至 " + std::to_wstring(okCount) + L" 个版本。启动 C4D 后在“扩展 → 右键滑动菜单 · 设置”打开。")
					: (L"Installed successfully to " + std::to_wstring(okCount) + L" version(s). Launch C4D → Extensions → C4D Marking Menu.");
			}
			else
			{
				bannerText = zh
					? (L"卸载完成！已从 " + std::to_wstring(okCount) + L" 个版本中移除插件。")
					: (L"Uninstalled cleanly from " + std::to_wstring(okCount) + L" version(s).");
			}
		}
		else if (okCount > 0 && failCount > 0)
		{
			bannerKind = BannerKind::Warning;
			lastInstalledDir = isInstall ? firstSuccessDir : L"";
			bannerText = zh
				? (L"部分完成：成功 " + std::to_wstring(okCount) + L" 个，失败 " + std::to_wstring(failCount) + L" 个（" + firstErr + L"）")
				: (L"Partial result: " + std::to_wstring(okCount) + L" succeeded, " + std::to_wstring(failCount) + L" failed (" + firstErr + L")");
		}
		else
		{
			bannerKind = BannerKind::Error;
			lastInstalledDir.clear();
			bannerText = zh
				? (L"操作失败：" + firstErr)
				: (L"Operation failed: " + firstErr);
		}

		Invalidate();
	}

	void RunElevatedJobFile(const std::wstring& jobPath)
	{
		std::ifstream ifs(std::filesystem::path(jobPath), std::ios::binary);
		if (!ifs)
			return;
		std::string actionLine;
		std::string langLine;
		if (!std::getline(ifs, actionLine) || !std::getline(ifs, langLine))
			return;
		while (!actionLine.empty() && (actionLine.back() == '\r' || actionLine.back() == '\n'))
			actionLine.pop_back();
		while (!langLine.empty() && (langLine.back() == '\r' || langLine.back() == '\n'))
			langLine.pop_back();

		zh = (langLine != "en");
		const bool isInstall = (actionLine == "INSTALL");

		std::vector<C4DInstallation> jobTargets;
		std::string line;
		while (std::getline(ifs, line))
		{
			while (!line.empty() && (line.back() == '\r' || line.back() == '\n'))
				line.pop_back();
			if (line.empty())
				continue;
			const size_t p1 = line.find('|');
			const size_t p2 = (p1 == std::string::npos) ? std::string::npos : line.find('|', p1 + 1);
			if (p1 == std::string::npos || p2 == std::string::npos)
				continue;
			C4DInstallation t;
			t.majorYear = std::atoi(line.substr(0, p1).c_str());
			t.pluginsRoot = WideFromUtf8(line.substr(p1 + 1, p2 - p1 - 1));
			t.installDir = WideFromUtf8(line.substr(p2 + 1));
			t.payloadGroup = PayloadGroupForYear(t.majorYear);
			t.supported = IsSupportedYear(t.majorYear);
			t.selected = true;
			t.isCustomPath = t.installDir.empty();
			t.displayVersion = (t.majorYear == 2026) ? L"2026 / 2027" : std::to_wstring(t.majorYear);
			jobTargets.push_back(std::move(t));
		}
		ifs.close();
		std::error_code ec;
		std::filesystem::remove(std::filesystem::path(jobPath), ec);

		// Merge any custom targets from job into displayed list.
		for (const auto& jt : jobTargets)
		{
			bool found = false;
			for (auto& existing : items)
			{
				if (NormalizePathKey(existing.pluginsRoot) == NormalizePathKey(jt.pluginsRoot))
				{
					existing.selected = true;
					found = true;
					break;
				}
			}
			if (!found)
				items.push_back(jt);
		}
		DeduplicateAndSortInstallations(items);
		ExecuteOperation(isInstall, jobTargets);
	}

	void OnClick(const HitTarget& target)
	{
		switch (target.kind)
		{
			case HitKind::LangZh:
				zh = true;
				if (bannerKind == BannerKind::Info)
					SetDefaultBanner();
				Invalidate();
				break;
			case HitKind::LangEn:
				zh = false;
				if (bannerKind == BannerKind::Info)
					SetDefaultBanner();
				Invalidate();
				break;
			case HitKind::BtnRescan:
				lastInstalledDir.clear();
				RefreshDetection(true);
				break;
			case HitKind::BtnBrowse:
				HandleBrowseFolder();
				break;
			case HitKind::BtnToggleAll:
			{
				const bool selectAll = (CountSelectedSupported() < CountAllSupported());
				for (auto& it : items)
				{
					if (it.supported)
						it.selected = selectAll;
				}
				Invalidate();
				break;
			}
			case HitKind::RowItem:
				if (target.index >= 0 && target.index < static_cast<int>(items.size()))
				{
					auto& it = items[static_cast<size_t>(target.index)];
					if (it.supported)
					{
						it.selected = !it.selected;
						Invalidate();
					}
				}
				break;
			case HitKind::BtnOpenFolder:
				if (!lastInstalledDir.empty())
					ShellExecuteW(hwnd, L"open", lastInstalledDir.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
				break;
			case HitKind::BtnUninstall:
				if (CountSelectedInstalled() > 0)
					ExecuteOperation(false);
				break;
			case HitKind::BtnInstall:
				if (CountSelectedSupported() > 0)
					ExecuteOperation(true);
				break;
			case HitKind::BtnClose:
				DestroyWindow(hwnd);
				break;
			default:
				break;
		}
	}

	void DrawButton(
		Gdiplus::Graphics& g,
		const UiRect& r,
		const std::wstring& label,
		const Gdiplus::Font& font,
		bool isPrimary,
		bool isDanger,
		bool enabled,
		bool isHover,
		bool isPressed) const
	{
		Gdiplus::Color bg, border, text;
		if (!enabled)
		{
			bg = Gdiplus::Color(255, 38, 40, 46);
			border = Gdiplus::Color(255, 52, 55, 64);
			text = Gdiplus::Color(255, 110, 116, 128);
		}
		else if (isPrimary)
		{
			bg = isPressed ? Gdiplus::Color(255, 29, 78, 216)
			   : (isHover ? Gdiplus::Color(255, 59, 130, 246) : Gdiplus::Color(255, 37, 99, 235));
			border = isHover ? Gdiplus::Color(255, 96, 165, 250) : Gdiplus::Color(255, 59, 130, 246);
			text = Gdiplus::Color(255, 255, 255, 255);
		}
		else if (isDanger)
		{
			bg = isPressed ? Gdiplus::Color(255, 127, 29, 29)
			   : (isHover ? Gdiplus::Color(255, 88, 30, 34) : Gdiplus::Color(255, 52, 30, 34));
			border = isHover ? Gdiplus::Color(255, 220, 88, 92) : Gdiplus::Color(255, 130, 56, 60);
			text = Gdiplus::Color(255, 252, 165, 165);
		}
		else
		{
			bg = isPressed ? Gdiplus::Color(255, 42, 45, 54)
			   : (isHover ? Gdiplus::Color(255, 54, 58, 68) : Gdiplus::Color(255, 44, 47, 56));
			border = isHover ? Gdiplus::Color(255, 86, 92, 108) : Gdiplus::Color(255, 64, 68, 80);
			text = Gdiplus::Color(255, 230, 234, 242);
		}

		const float radius = S(7.0f);
		FillRoundRect(g, r.ToRectF(), radius, bg);
		StrokeRoundRect(g, r.ToRectF(), radius, border, 1.0f);

		Gdiplus::StringFormat sf;
		sf.SetAlignment(Gdiplus::StringAlignmentCenter);
		sf.SetLineAlignment(Gdiplus::StringAlignmentCenter);
		sf.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
		sf.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
		Gdiplus::SolidBrush tb(text);
		g.DrawString(label.c_str(), -1, &font, r.ToRectF(), &sf, &tb);
	}

	void DrawEmblem(Gdiplus::Graphics& g, float cx, float cy, float radius) const
	{
		// Draw subtle circular marking-menu style emblem matching the plugin identity.
		Gdiplus::RectF outer(cx - radius, cy - radius, radius * 2.0f, radius * 2.0f);
		Gdiplus::LinearGradientBrush grad(
			outer,
			Gdiplus::Color(255, 59, 130, 246),
			Gdiplus::Color(255, 29, 78, 216),
			Gdiplus::LinearGradientModeForwardDiagonal);
		g.FillEllipse(&grad, outer);

		// Center ring
		const float innerR = radius * 0.34f;
		Gdiplus::Pen ringPen(Gdiplus::Color(240, 255, 255, 255), S(1.8f));
		g.DrawEllipse(&ringPen, cx - innerR, cy - innerR, innerR * 2.0f, innerR * 2.0f);

		// 4 directional ticks (N/E/S/W)
		const float r1 = radius * 0.52f;
		const float r2 = radius * 0.76f;
		Gdiplus::Pen tickPen(Gdiplus::Color(220, 224, 242, 254), S(1.8f));
		tickPen.SetStartCap(Gdiplus::LineCapRound);
		tickPen.SetEndCap(Gdiplus::LineCapRound);
		g.DrawLine(&tickPen, cx, cy - r1, cx, cy - r2);
		g.DrawLine(&tickPen, cx, cy + r1, cx, cy + r2);
		g.DrawLine(&tickPen, cx - r1, cy, cx - r2, cy);
		g.DrawLine(&tickPen, cx + r1, cy, cx + r2, cy);
	}

	void Paint(HDC hdc)
	{
		RECT client = {};
		GetClientRect(hwnd, &client);
		const int w = client.right - client.left;
		const int h = client.bottom - client.top;
		if (w <= 0 || h <= 0)
			return;

		UpdateLayout(w, h);

		// Double-buffer bitmap.
		HDC memDC = CreateCompatibleDC(hdc);
		HBITMAP memBmp = CreateCompatibleBitmap(hdc, w, h);
		HGDIOBJ oldBmp = SelectObject(memDC, memBmp);

		{
			Gdiplus::Graphics g(memDC);
			g.SetSmoothingMode(Gdiplus::SmoothingModeAntiAlias);
			g.SetTextRenderingHint(Gdiplus::TextRenderingHintClearTypeGridFit);

			// Window background
			Gdiplus::SolidBrush bgBrush(Gdiplus::Color(255, 25, 26, 30));
			g.FillRectangle(&bgBrush, 0, 0, w, h);

			// Fonts
			const wchar_t* fontName = L"Microsoft YaHei UI";
			Gdiplus::FontFamily family(fontName);
			Gdiplus::Font fTitle(&family, S(15.0f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
			Gdiplus::Font fSub(&family, S(12.0f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
			Gdiplus::Font fSection(&family, S(13.0f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
			Gdiplus::Font fBtn(&family, S(12.5f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);
			Gdiplus::Font fBtnBold(&family, S(13.0f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
			Gdiplus::Font fBadge(&family, S(11.5f), Gdiplus::FontStyleBold, Gdiplus::UnitPixel);
			Gdiplus::Font fPath(&family, S(11.5f), Gdiplus::FontStyleRegular, Gdiplus::UnitPixel);

			// Header background
			const float headerH = S(76.0f);
			Gdiplus::SolidBrush hdrBrush(Gdiplus::Color(255, 33, 35, 41));
			g.FillRectangle(&hdrBrush, 0.0f, 0.0f, static_cast<float>(w), headerH);
			Gdiplus::Pen divPen(Gdiplus::Color(255, 52, 55, 64), 1.0f);
			g.DrawLine(&divPen, 0.0f, headerH, static_cast<float>(w), headerH);

			// Emblem & title
			DrawEmblem(g, S(44.0f), S(38.0f), S(18.0f));
			Gdiplus::SolidBrush textPrimary(Gdiplus::Color(255, 242, 245, 250));
			Gdiplus::SolidBrush textMuted(Gdiplus::Color(255, 152, 160, 176));

			std::wstring title = T(L"C4D 右键滑动菜单 · 安装程序", L"C4D Marking Menu · Installer");
			g.DrawString(title.c_str(), -1, &fTitle, Gdiplus::PointF(S(74.0f), S(17.0f)), &textPrimary);

			std::wstring sub = L"v" + VersionStringW() +
				T(L"  ·  自动识别 Cinema 4D 2023 – 2027 并安装到 plugins 目录",
				  L"  ·  Auto-detect Cinema 4D 2023 – 2027 & install to plugins");
			g.DrawString(sub.c_str(), -1, &fSub, Gdiplus::PointF(S(74.0f), S(43.0f)), &textMuted);

			// Language pills
			DrawButton(g, rcLangZh, L"中", fBtn, zh, false, true,
			           hover.kind == HitKind::LangZh, pressed.kind == HitKind::LangZh);
			DrawButton(g, rcLangEn, L"EN", fBtn, !zh, false, true,
			           hover.kind == HitKind::LangEn, pressed.kind == HitKind::LangEn);

			// Toolbar label & buttons
			std::wstring countLabel;
			if (items.empty())
			{
				countLabel = T(L"检测到的 Cinema 4D 安装位置 (0)", L"Detected Cinema 4D Installations (0)");
			}
			else
			{
				countLabel = zh
					? (L"已检测到 " + std::to_wstring(items.size()) + L" 个 Cinema 4D 安装位置（勾选要安装的版本）")
					: (L"Detected " + std::to_wstring(items.size()) + L" Cinema 4D installation(s) (check targets)");
			}
			Gdiplus::StringFormat sfLeftMid;
			sfLeftMid.SetAlignment(Gdiplus::StringAlignmentNear);
			sfLeftMid.SetLineAlignment(Gdiplus::StringAlignmentCenter);
			sfLeftMid.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
			sfLeftMid.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
			g.DrawString(countLabel.c_str(), -1, &fSection,
			             Gdiplus::RectF(S(24.0f), S(90.0f), rcBtnRescan.x - S(34.0f), S(30.0f)),
			             &sfLeftMid, &textPrimary);

			DrawButton(g, rcBtnRescan, T(L"重新扫描", L"Rescan"), fBtn, false, false, true,
			           hover.kind == HitKind::BtnRescan, pressed.kind == HitKind::BtnRescan);
			DrawButton(g, rcBtnBrowse, T(L"手动添加目录...", L"Add Folder..."), fBtn, false, false, true,
			           hover.kind == HitKind::BtnBrowse, pressed.kind == HitKind::BtnBrowse);
			const bool allSelected = (CountAllSupported() > 0 && CountSelectedSupported() == CountAllSupported());
			DrawButton(g, rcBtnToggleAll, allSelected ? T(L"取消全选", L"Deselect") : T(L"全选", L"Select All"),
			           fBtn, false, false, CountAllSupported() > 0,
			           hover.kind == HitKind::BtnToggleAll, pressed.kind == HitKind::BtnToggleAll);

			// List container card
			FillRoundRect(g, rcListCard.ToRectF(), S(10.0f), Gdiplus::Color(255, 29, 31, 37));
			StrokeRoundRect(g, rcListCard.ToRectF(), S(10.0f), Gdiplus::Color(255, 52, 56, 66), 1.0f);

			if (items.empty())
			{
				Gdiplus::StringFormat sfCenter;
				sfCenter.SetAlignment(Gdiplus::StringAlignmentCenter);
				sfCenter.SetLineAlignment(Gdiplus::StringAlignmentCenter);
				std::wstring emptyTitle = T(
					L"未在系统注册表或常见磁盘路径中检测到 Cinema 4D",
					L"No Cinema 4D installations found in registry or standard folders");
				std::wstring emptyHint = T(
					L"如果您的 Cinema 4D 安装在自定义目录，请点击上方“手动添加目录...”选择安装目录或 plugins 目录。",
					L"If Cinema 4D is installed in a custom path, click \"Add Folder...\" above to pick it.");
				g.DrawString(emptyTitle.c_str(), -1, &fSection,
				             Gdiplus::RectF(rcListCard.x + S(24.0f), rcListCard.y + rcListCard.h * 0.36f, rcListCard.w - S(48.0f), S(28.0f)),
				             &sfCenter, &textPrimary);
				g.DrawString(emptyHint.c_str(), -1, &fSub,
				             Gdiplus::RectF(rcListCard.x + S(32.0f), rcListCard.y + rcListCard.h * 0.48f, rcListCard.w - S(64.0f), S(40.0f)),
				             &sfCenter, &textMuted);
			}
			else
			{
				// Clip to list card interior
				Gdiplus::Region oldClip;
				g.GetClip(&oldClip);
				Gdiplus::RectF clipRect(rcListCard.x + 2.0f, rcListCard.y + 2.0f, rcListCard.w - 4.0f, rcListCard.h - 4.0f);
				g.SetClip(clipRect);

				for (size_t i = 0; i < items.size(); ++i)
				{
					const C4DInstallation& item = items[i];
					const UiRect& rr = rcRows[i];
					if (rr.y + rr.h < rcListCard.y || rr.y > rcListCard.y + rcListCard.h)
						continue;

					const bool isHover = (hover.kind == HitKind::RowItem && hover.index == static_cast<int>(i));
					const bool isRunning = IsTargetC4DRunning(item, runningDirs);

					Gdiplus::Color rowBg = item.supported
						? (isHover ? Gdiplus::Color(255, 44, 48, 58)
						           : (item.selected ? Gdiplus::Color(255, 37, 42, 52) : Gdiplus::Color(255, 35, 37, 44)))
						: Gdiplus::Color(255, 33, 34, 40);
					Gdiplus::Color rowBorder = item.supported
						? (item.selected ? Gdiplus::Color(255, 59, 130, 246)
						                 : (isHover ? Gdiplus::Color(255, 76, 82, 98) : Gdiplus::Color(255, 50, 54, 64)))
						: Gdiplus::Color(255, 48, 50, 58);

					FillRoundRect(g, rr.ToRectF(), S(8.0f), rowBg);
					StrokeRoundRect(g, rr.ToRectF(), S(8.0f), rowBorder, item.selected ? 1.3f : 1.0f);

					// Checkbox
					const float cbSize = S(18.0f);
					const float cbX = rr.x + S(14.0f);
					const float cbY = rr.y + (rr.h - cbSize) * 0.5f;
					Gdiplus::RectF cbRect(cbX, cbY, cbSize, cbSize);
					if (!item.supported)
					{
						FillRoundRect(g, cbRect, S(4.0f), Gdiplus::Color(255, 42, 44, 50));
						StrokeRoundRect(g, cbRect, S(4.0f), Gdiplus::Color(255, 68, 72, 82), 1.0f);
					}
					else if (item.selected)
					{
						FillRoundRect(g, cbRect, S(4.0f), Gdiplus::Color(255, 37, 99, 235));
						Gdiplus::Pen ckPen(Gdiplus::Color(255, 255, 255, 255), S(2.0f));
						ckPen.SetStartCap(Gdiplus::LineCapRound);
						ckPen.SetEndCap(Gdiplus::LineCapRound);
						ckPen.SetLineJoin(Gdiplus::LineJoinRound);
						Gdiplus::PointF pts[3] = {
							{ cbX + cbSize * 0.24f, cbY + cbSize * 0.52f },
							{ cbX + cbSize * 0.44f, cbY + cbSize * 0.72f },
							{ cbX + cbSize * 0.78f, cbY + cbSize * 0.30f }
						};
						g.DrawLines(&ckPen, pts, 3);
					}
					else
					{
						FillRoundRect(g, cbRect, S(4.0f), Gdiplus::Color(255, 28, 30, 36));
						StrokeRoundRect(g, cbRect, S(4.0f), Gdiplus::Color(255, 100, 108, 124), 1.2f);
					}

					// Version pill
					const float contentX = cbX + cbSize + S(14.0f);
					const float topLineY = rr.y + S(11.0f);
					std::wstring verBadge = (item.majorYear >= 2020)
						? (L"C4D " + std::to_wstring(item.majorYear))
						: (item.majorYear > 0 ? (L"C4D R" + std::to_wstring(item.majorYear)) : L"C4D");
					const float badgeW = S(78.0f);
					const float badgeH = S(22.0f);
					Gdiplus::RectF badgeRc(contentX, topLineY, badgeW, badgeH);
					FillRoundRect(g, badgeRc, S(5.0f),
					              item.supported ? Gdiplus::Color(255, 28, 55, 92) : Gdiplus::Color(255, 68, 34, 38));
					Gdiplus::StringFormat sfCenter;
					sfCenter.SetAlignment(Gdiplus::StringAlignmentCenter);
					sfCenter.SetLineAlignment(Gdiplus::StringAlignmentCenter);
					Gdiplus::SolidBrush badgeTxtBr(item.supported ? Gdiplus::Color(255, 147, 197, 253)
					                                              : Gdiplus::Color(255, 252, 165, 165));
					g.DrawString(verBadge.c_str(), -1, &fBadge, badgeRc, &sfCenter, &badgeTxtBr);

					// Title next to badge
					std::wstring rowTitle = item.isCustomPath && item.installDir.empty()
						? (T(L"自定义插件目录 · 匹配 ", L"Custom Plugins Folder · Build ") + item.displayVersion)
						: (L"Cinema 4D " + item.displayVersion);
					if (item.supported && !item.payloadGroup.empty() && item.majorYear == 2027)
						rowTitle += T(L"（使用 2026-2027 通用版）", L" (uses 2026-2027 ABI)");

					// Right status pill
					std::wstring statusText;
					Gdiplus::Color stBg, stFg;
					if (!item.supported)
					{
						statusText = T(L"不支持（仅 2023–2027）", L"Unsupported (2023–2027)");
						stBg = Gdiplus::Color(255, 68, 34, 38);
						stFg = Gdiplus::Color(255, 252, 165, 165);
					}
					else if (isRunning)
					{
						statusText = T(L"运行中 · 请先关闭", L"Running · Close First");
						stBg = Gdiplus::Color(255, 74, 54, 22);
						stFg = Gdiplus::Color(255, 253, 224, 71);
					}
					else if (item.alreadyInstalled)
					{
						statusText = T(L"已安装 · 将更新", L"Installed · Update");
						stBg = Gdiplus::Color(255, 20, 62, 54);
						stFg = Gdiplus::Color(255, 94, 234, 212);
					}
					else
					{
						statusText = T(L"未安装", L"Not Installed");
						stBg = Gdiplus::Color(255, 48, 52, 62);
						stFg = Gdiplus::Color(255, 172, 180, 196);
					}

					Gdiplus::RectF stMeasure;
					g.MeasureString(statusText.c_str(), -1, &fBadge, Gdiplus::PointF(0, 0), &stMeasure);
					const float stW = stMeasure.Width + S(18.0f);
					const float stX = rr.x + rr.w - S(12.0f) - stW;
					Gdiplus::RectF stRc(stX, topLineY, stW, badgeH);
					FillRoundRect(g, stRc, S(5.0f), stBg);
					Gdiplus::SolidBrush stBr(stFg);
					g.DrawString(statusText.c_str(), -1, &fBadge, stRc, &sfCenter, &stBr);

					const float titleX = contentX + badgeW + S(10.0f);
					const float titleW = std::max(S(40.0f), stX - titleX - S(8.0f));
					Gdiplus::SolidBrush rowTitleBr(item.supported ? Gdiplus::Color(255, 236, 240, 248)
					                                              : Gdiplus::Color(255, 136, 142, 154));
					g.DrawString(rowTitle.c_str(), -1, &fSection,
					             Gdiplus::RectF(titleX, topLineY - S(1.0f), titleW, badgeH + S(2.0f)),
					             &sfLeftMid, &rowTitleBr);

					// Target path line
					const std::wstring targetPath = item.TargetPluginDir().wstring();
					Gdiplus::StringFormat sfPath;
					sfPath.SetAlignment(Gdiplus::StringAlignmentNear);
					sfPath.SetLineAlignment(Gdiplus::StringAlignmentCenter);
					sfPath.SetTrimming(Gdiplus::StringTrimmingEllipsisPath);
					sfPath.SetFormatFlags(Gdiplus::StringFormatFlagsNoWrap);
					g.DrawString(targetPath.c_str(), -1, &fPath,
					             Gdiplus::RectF(contentX, rr.y + S(38.0f), rr.x + rr.w - contentX - S(12.0f), S(20.0f)),
					             &sfPath, &textMuted);
				}

				// Thin dark scrollbar if overflowing
				const float contentH = ContentHeight();
				if (contentH > rcListCard.h)
				{
					const float trackH = rcListCard.h - S(16.0f);
					const float thumbH = std::max(S(28.0f), trackH * (rcListCard.h / contentH));
					const float maxScroll = contentH - rcListCard.h;
					const float ratio = (maxScroll > 0.0f) ? (scrollY / maxScroll) : 0.0f;
					const float thumbY = rcListCard.y + S(8.0f) + (trackH - thumbH) * ratio;
					FillRoundRect(g, Gdiplus::RectF(rcListCard.x + rcListCard.w - S(9.0f), thumbY, S(5.0f), thumbH),
					              S(2.5f), Gdiplus::Color(255, 86, 92, 108));
				}

				g.SetClip(&oldClip);
			}

			// Status Banner
			Gdiplus::Color bnBg, bnBorder, bnText;
			switch (bannerKind)
			{
				case BannerKind::Success:
					bnBg = Gdiplus::Color(255, 20, 52, 38);
					bnBorder = Gdiplus::Color(255, 34, 150, 90);
					bnText = Gdiplus::Color(255, 167, 243, 208);
					break;
				case BannerKind::Warning:
					bnBg = Gdiplus::Color(255, 62, 46, 22);
					bnBorder = Gdiplus::Color(255, 180, 130, 42);
					bnText = Gdiplus::Color(255, 253, 230, 138);
					break;
				case BannerKind::Error:
					bnBg = Gdiplus::Color(255, 64, 28, 32);
					bnBorder = Gdiplus::Color(255, 190, 68, 74);
					bnText = Gdiplus::Color(255, 254, 202, 202);
					break;
				default:
					bnBg = Gdiplus::Color(255, 31, 35, 44);
					bnBorder = Gdiplus::Color(255, 56, 62, 76);
					bnText = Gdiplus::Color(255, 188, 198, 214);
					break;
			}
			FillRoundRect(g, rcBanner.ToRectF(), S(8.0f), bnBg);
			StrokeRoundRect(g, rcBanner.ToRectF(), S(8.0f), bnBorder, 1.0f);

			const bool showOpenBtn = (bannerKind == BannerKind::Success && !lastInstalledDir.empty());
			const float bnTextW = showOpenBtn ? (rcBtnOpenFolder.x - rcBanner.x - S(22.0f)) : (rcBanner.w - S(28.0f));
			Gdiplus::StringFormat sfBanner;
			sfBanner.SetAlignment(Gdiplus::StringAlignmentNear);
			sfBanner.SetLineAlignment(Gdiplus::StringAlignmentCenter);
			sfBanner.SetTrimming(Gdiplus::StringTrimmingEllipsisCharacter);
			Gdiplus::SolidBrush bnTextBr(bnText);
			g.DrawString(bannerText.c_str(), -1, &fSub,
			             Gdiplus::RectF(rcBanner.x + S(14.0f), rcBanner.y + S(4.0f), bnTextW, rcBanner.h - S(8.0f)),
			             &sfBanner, &bnTextBr);

			if (showOpenBtn)
			{
				DrawButton(g, rcBtnOpenFolder, T(L"打开目录", L"Open Folder"), fBtn, false, false, true,
				           hover.kind == HitKind::BtnOpenFolder, pressed.kind == HitKind::BtnOpenFolder);
			}

			// Footer buttons
			const int selCount = CountSelectedSupported();
			const int selInstalled = CountSelectedInstalled();

			DrawButton(g, rcBtnUninstall, T(L"卸载已选", L"Uninstall"), fBtn, false, true, selInstalled > 0,
			           hover.kind == HitKind::BtnUninstall, pressed.kind == HitKind::BtnUninstall);

			std::wstring installLabel;
			if (selCount > 0)
				installLabel = zh ? (L"一键安装 (" + std::to_wstring(selCount) + L")")
				                  : (L"Install (" + std::to_wstring(selCount) + L")");
			else
				installLabel = T(L"一键安装", L"Install");

			DrawButton(g, rcBtnInstall, installLabel, fBtnBold, true, false, selCount > 0 && !payload.Empty(),
			           hover.kind == HitKind::BtnInstall, pressed.kind == HitKind::BtnInstall);

			DrawButton(g, rcBtnClose, T(L"关闭", L"Close"), fBtn, false, false, true,
			           hover.kind == HitKind::BtnClose, pressed.kind == HitKind::BtnClose);
		}

		BitBlt(hdc, 0, 0, w, h, memDC, 0, 0, SRCCOPY);
		SelectObject(memDC, oldBmp);
		DeleteObject(memBmp);
		DeleteDC(memDC);
	}

	LRESULT HandleMessage(UINT msg, WPARAM wp, LPARAM lp)
	{
		switch (msg)
		{
			case WM_ERASEBKGND:
				return 1;
			case WM_PAINT:
			{
				PAINTSTRUCT ps = {};
				HDC hdc = BeginPaint(hwnd, &ps);
				Paint(hdc);
				EndPaint(hwnd, &ps);
				return 0;
			}
			case WM_MOUSEMOVE:
			{
				if (!trackingMouse)
				{
					TRACKMOUSEEVENT tme = { sizeof(tme), TME_LEAVE, hwnd, 0 };
					TrackMouseEvent(&tme);
					trackingMouse = true;
				}
				const float px = static_cast<float>(GET_X_LPARAM(lp));
				const float py = static_cast<float>(GET_Y_LPARAM(lp));
				const HitTarget next = HitTest(px, py);
				if (next != hover)
				{
					hover = next;
					Invalidate();
				}
				return 0;
			}
			case WM_MOUSELEAVE:
				trackingMouse = false;
				if (hover.kind != HitKind::None)
				{
					hover = {};
					Invalidate();
				}
				return 0;
			case WM_SETCURSOR:
				if (LOWORD(lp) == HTCLIENT)
				{
					bool hand = (hover.kind != HitKind::None);
					if (hover.kind == HitKind::RowItem && hover.index >= 0 && hover.index < static_cast<int>(items.size()))
						hand = items[static_cast<size_t>(hover.index)].supported;
					SetCursor(LoadCursorW(nullptr, hand ? IDC_HAND : IDC_ARROW));
					return TRUE;
				}
				break;
			case WM_LBUTTONDOWN:
			{
				SetCapture(hwnd);
				const float px = static_cast<float>(GET_X_LPARAM(lp));
				const float py = static_cast<float>(GET_Y_LPARAM(lp));
				pressed = HitTest(px, py);
				Invalidate();
				return 0;
			}
			case WM_LBUTTONUP:
			{
				if (GetCapture() == hwnd)
					ReleaseCapture();
				const float px = static_cast<float>(GET_X_LPARAM(lp));
				const float py = static_cast<float>(GET_Y_LPARAM(lp));
				const HitTarget up = HitTest(px, py);
				const HitTarget down = pressed;
				pressed = {};
				Invalidate();
				if (down.kind != HitKind::None && down == up)
					OnClick(up);
				return 0;
			}
			case WM_MOUSEWHEEL:
			{
				const int delta = GET_WHEEL_DELTA_WPARAM(wp);
				scrollY -= (static_cast<float>(delta) / 120.0f) * S(48.0f);
				ClampScroll();
				Invalidate();
				return 0;
			}
			case WM_DPICHANGED:
			{
				dpi = HIWORD(wp);
				const RECT* suggested = reinterpret_cast<const RECT*>(lp);
				if (suggested)
				{
					SetWindowPos(hwnd, nullptr, suggested->left, suggested->top,
					             suggested->right - suggested->left, suggested->bottom - suggested->top,
					             SWP_NOZORDER | SWP_NOACTIVATE);
				}
				Invalidate();
				return 0;
			}
			case WM_DESTROY:
				PostQuitMessage(0);
				return 0;
		}
		return DefWindowProcW(hwnd, msg, wp, lp);
	}

	static LRESULT CALLBACK WndProc(HWND h, UINT msg, WPARAM wp, LPARAM lp)
	{
		InstallerWindow* self = nullptr;
		if (msg == WM_NCCREATE)
		{
			auto* cs = reinterpret_cast<CREATESTRUCTW*>(lp);
			self = reinterpret_cast<InstallerWindow*>(cs->lpCreateParams);
			self->hwnd = h;
			SetWindowLongPtrW(h, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(self));
		}
		else
		{
			self = reinterpret_cast<InstallerWindow*>(GetWindowLongPtrW(h, GWLP_USERDATA));
		}
		return self ? self->HandleMessage(msg, wp, lp) : DefWindowProcW(h, msg, wp, lp);
	}
};

// Handle silent CLI arguments for verification and scripted deployment.
// Returns >= 0 if handled (exit code), or -1 to proceed with GUI launch.
int TryHandleCliMode(int argc, LPWSTR* argv, std::wstring& outGuiJobPath)
{
	std::wstring installDir;
	std::wstring uninstallDir;
	int year = 0;
	bool verifyOnly = false;

	for (int i = 1; i < argc; ++i)
	{
		const std::wstring arg = argv[i];
		if (arg == L"--verify-payload")
		{
			verifyOnly = true;
		}
		else if (arg == L"--install-dir" && i + 1 < argc)
		{
			installDir = argv[++i];
		}
		else if (arg == L"--uninstall-dir" && i + 1 < argc)
		{
			uninstallDir = argv[++i];
		}
		else if (arg == L"--year" && i + 1 < argc)
		{
			year = _wtoi(argv[++i]);
		}
		else if (arg == L"--gui-job" && i + 1 < argc)
		{
			outGuiJobPath = argv[++i];
		}
	}

	if (verifyOnly)
	{
		PayloadArchive archive;
		std::wstring err;
		if (!LoadEmbeddedPayload(archive, err))
			return 2;
		for (int y : { 2023, 2024, 2025, 2026 })
		{
			const std::string grp = PayloadGroupForYear(y);
			bool hasBin = false;
			for (const auto& e : archive.entries)
			{
				if (e.group == grp && e.relPath == "c4d_marking_menu.xdl64")
					hasBin = true;
			}
			if (!hasBin)
				return 3;
		}
		return 0;
	}

	if (!installDir.empty())
	{
		PayloadArchive archive;
		std::wstring err;
		if (!LoadEmbeddedPayload(archive, err))
			return 10;

		C4DInstallation target;
		if (auto detected = InspectC4DInstallDir(installDir, L"CLI"))
		{
			target = std::move(*detected);
			if (year > 0)
			{
				target.majorYear = year;
				target.payloadGroup = PayloadGroupForYear(year);
				target.supported = IsSupportedYear(year);
			}
		}
		else
		{
			if (year == 0)
				year = ParseMajorYearFromText(installDir);
			target.pluginsRoot = installDir;
			target.majorYear = year;
			target.payloadGroup = PayloadGroupForYear(year);
			target.supported = IsSupportedYear(year);
		}
		if (!InstallPluginToTarget(archive, target, err))
			return 11;
		return 0;
	}

	if (!uninstallDir.empty())
	{
		C4DInstallation target;
		if (auto detected = InspectC4DInstallDir(uninstallDir, L"CLI"))
			target = std::move(*detected);
		else
			target.pluginsRoot = uninstallDir;
		std::wstring err;
		if (!UninstallPluginFromTarget(target, err))
			return 12;
		return 0;
	}

	return -1;
}

} // namespace

int WINAPI wWinMain(HINSTANCE hInstance, HINSTANCE, PWSTR, int nCmdShow)
{
	int argc = 0;
	LPWSTR* argv = CommandLineToArgvW(GetCommandLineW(), &argc);
	std::wstring guiJobPath;
	if (argv)
	{
		const int cliExit = TryHandleCliMode(argc, argv, guiJobPath);
		LocalFree(argv);
		if (cliExit >= 0)
			return cliExit;
	}

	CoInitializeEx(nullptr, COINIT_APARTMENTTHREADED | COINIT_DISABLE_OLE1DDE);

	Gdiplus::GdiplusStartupInput gdipInput;
	ULONG_PTR gdipToken = 0;
	Gdiplus::GdiplusStartup(&gdipToken, &gdipInput, nullptr);

	InstallerWindow app;
	app.InitDefaultLanguage();
	LoadEmbeddedPayload(app.payload, app.payloadError);

	WNDCLASSEXW wc = {};
	wc.cbSize = sizeof(wc);
	wc.lpfnWndProc = InstallerWindow::WndProc;
	wc.hInstance = hInstance;
	wc.hIcon = LoadIconW(hInstance, MAKEINTRESOURCEW(IDI_APP_ICON));
	wc.hIconSm = wc.hIcon;
	wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
	wc.lpszClassName = L"C4DMarkingMenuInstallerWnd";
	RegisterClassExW(&wc);

	// Compute DPI-scaled window dimensions centered on primary monitor.
	HDC screenDC = GetDC(nullptr);
	app.dpi = screenDC ? static_cast<UINT>(GetDeviceCaps(screenDC, LOGPIXELSX)) : 96u;
	if (screenDC)
		ReleaseDC(nullptr, screenDC);

	const DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
	RECT rc = { 0, 0, app.Si(kBaseWinW), app.Si(kBaseWinH) };
	AdjustWindowRectExForDpi(&rc, style, FALSE, 0, app.dpi);
	const int winW = rc.right - rc.left;
	const int winH = rc.bottom - rc.top;
	const int screenW = GetSystemMetrics(SM_CXSCREEN);
	const int screenH = GetSystemMetrics(SM_CYSCREEN);
	const int posX = std::max(0, (screenW - winW) / 2);
	const int posY = std::max(0, (screenH - winH) / 2);

	const std::wstring windowTitle = app.zh
		? (L"C4D 右键滑动菜单 v" + app.VersionStringW() + L" · 安装程序")
		: (L"C4D Marking Menu v" + app.VersionStringW() + L" · Installer");

	HWND hwnd = CreateWindowExW(
		0, wc.lpszClassName, windowTitle.c_str(), style,
		posX, posY, winW, winH, nullptr, nullptr, hInstance, &app);

	if (hwnd)
	{
		// Enable Windows 10/11 dark titlebar.
		const BOOL dark = TRUE;
		DwmSetWindowAttribute(hwnd, 20 /* DWMWA_USE_IMMERSIVE_DARK_MODE */, &dark, sizeof(dark));
		DwmSetWindowAttribute(hwnd, 19 /* legacy Win10 1809 */, &dark, sizeof(dark));

		app.RefreshDetection(false);
		if (!guiJobPath.empty())
			app.RunElevatedJobFile(guiJobPath);

		ShowWindow(hwnd, nCmdShow);
		UpdateWindow(hwnd);

		MSG msg = {};
		while (GetMessageW(&msg, nullptr, 0, 0) > 0)
		{
			TranslateMessage(&msg);
			DispatchMessageW(&msg);
		}
	}

	Gdiplus::GdiplusShutdown(gdipToken);
	CoUninitialize();
	return 0;
}
