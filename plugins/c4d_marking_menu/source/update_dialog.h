// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_UPDATE_DIALOG_H
#define MARKING_UPDATE_DIALOG_H

#include "async_dialog.h"
#include "modern_ui.h"
#include "plugin_ids.h"
#include "update_checker.h"
#if defined(_WIN32)
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#endif
#include <functional>
#include <string>
#include <vector>

namespace marking
{

inline std::wstring Utf8ToWideForShell(const std::string& utf8)
{
    if (utf8.empty()) return {};
#if defined(_WIN32)
    const int n = MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), nullptr, 0);
    if (n > 0)
    {
        std::wstring out(static_cast<size_t>(n), L'\0');
        MultiByteToWideChar(CP_UTF8, 0, utf8.data(), static_cast<int>(utf8.size()), out.data(), n);
        return out;
    }
#endif
    return std::wstring(utf8.begin(), utf8.end());
}

inline void OpenUrlInBrowser(const std::string& url)
{
#if defined(_WIN32)
    const std::wstring wurl = Utf8ToWideForShell(url.empty() ? std::string(kReleasesPageUrl) : url);
    if (!wurl.empty())
        ShellExecuteW(nullptr, L"open", wurl.c_str(), nullptr, nullptr, SW_SHOWNORMAL);
#else
    (void)url;
#endif
}

class UpdateContentArea : public GeUserArea
{
    Int32 _language = 0;
    ReleaseInfo _release;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }

    std::vector<String> WrapLines(const String& text, Int32 maxWidth)
    {
        std::vector<String> lines;
        if (maxWidth <= 40 || !text.IsPopulated()) return lines;
        String current;
        const Int32 len = text.GetLength();
        Int32 i = 0;
        while (i < len)
        {
            const UInt32 ch = static_cast<UInt32>(text[i]);
            if (ch == '\n')
            {
                lines.push_back(current);
                current = String();
                ++i;
                continue;
            }
            const Int32 start = i;
            if (ch >= 0x2E80u || ch == ' ') ++i;
            else
            {
                while (i < len)
                {
                    const UInt32 c = static_cast<UInt32>(text[i]);
                    if (c == ' ' || c == '\n' || c >= 0x2E80u) break;
                    ++i;
                }
            }
            const String token = text.SubStr(start, i - start);
            const String candidate = current + token;
            if (current.IsPopulated() && DrawGetTextWidth(candidate) > maxWidth)
            {
                lines.push_back(current);
                current = (token == " "_s) ? String() : token;
            }
            else
            {
                current = candidate;
            }
        }
        if (current.IsPopulated()) lines.push_back(current);
        return lines;
    }

public:
    void Sync(const ReleaseInfo& info, Int32 language)
    {
        _release = info;
        _language = language;
    }

    Bool GetMinSize(Int32& w, Int32& h) override { w = 460; h = 230; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(ui::kCanvas); DrawRectangle(0, 0, W, H);

        const Int32 padX = 16;
        const Int32 cardW = Max(200, W - padX * 2);

        // Version comparison card
        const Int32 verY = 12, verH = 44;
        ui::DrawCard(*this, padX, verY, cardW, verH, 6.0, ui::kCard, ui::kBorder);
        const String curVer = String("v") + String(kPluginVersion);
        const String newVer = String("v") + String(_release.version.c_str());
        ui::DrawLabel(*this, T("当前版本：", "Current: "), padX + 14, verY + verH / 2, 100, ui::kTextMuted, false);
        DrawSetFont(FONT_STANDARD);
        const Int32 lblW = DrawGetTextWidth(T("当前版本：", "Current: "));
        const Int32 curPillX = padX + 14 + lblW;
        ui::DrawPill(*this, curPillX, verY + 10, 68, 24, 4.0, curVer, ui::kSurface, ui::kBorder, ui::kTextMuted, false);
        ui::DrawLabel(*this, String("→"), curPillX + 76, verY + verH / 2, 24, ui::kTextDim, true);
        ui::DrawPill(*this, curPillX + 98, verY + 10, 76, 24, 4.0, newVer, ui::kPrimaryFill, ui::kPrimaryBorder, ui::kText, true);

        // Release notes card
        const Int32 notesY = verY + verH + 10;
        const Int32 notesH = Max(120, H - notesY - 12);
        ui::DrawCard(*this, padX, notesY, cardW, notesH, 6.0, ui::kCard, ui::kBorder);
        ui::DrawLabel(*this, T("更新内容", "Release Notes"), padX + 14, notesY + 18, cardW - 28, ui::kText, true);

        String notesStr = _release.notes.empty()
            ? T("前往 GitHub Releases 页面查看完整更新日志并下载最新安装包。",
                "Visit the GitHub Releases page for the full changelog and latest installer.")
            : String(_release.notes.c_str());

        DrawSetFont(FONT_STANDARD);
        const Int32 lineH = Max(16, DrawGetFontHeight() + 4);
        const std::vector<String> lines = WrapLines(notesStr, Max(100, cardW - 28));
        DrawSetTextCol(ui::kTextMuted, COLOR_TRANS);
        Int32 ly = notesY + 34;
        const Int32 maxBottom = notesY + notesH - 10;
        for (const auto& line : lines)
        {
            if (ly + lineH > maxBottom)
            {
                DrawText("…"_s, padX + 14, ly, DRAWTEXT_HALIGN_LEFT | DRAWTEXT_VALIGN_TOP);
                break;
            }
            DrawText(line, padX + 14, ly, DRAWTEXT_HALIGN_LEFT | DRAWTEXT_VALIGN_TOP);
            ly += lineH;
        }
    }
};

class UpdateDialog : public AsyncDialog
{
    enum
    {
        UD_FRAME = 10, UD_HEADER, UD_CONTENT, UD_FOOTER,
        UD_DOWNLOAD = 100, UD_SKIP = 101, UD_LATER = 102
    };

    ReleaseInfo _release;
    Int32 _language = 0;
    std::function<void(const String&)> _onSkip;
    std::function<void()> _onClose;

    ui::DialogHeaderArea _header;
    UpdateContentArea _content;
    ui::DialogFooterArea _footer;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }

protected:
    void PrepareClose() override
    {
        if (_onClose)
        {
            auto cb = std::move(_onClose);
            _onClose = nullptr;
            cb();
        }
    }

public:
    UpdateDialog(const ReleaseInfo& release, Int32 language,
        std::function<void(const String&)> onSkip = nullptr,
        std::function<void()> onClose = nullptr)
        : _release(release), _language(language), _onSkip(std::move(onSkip)), _onClose(std::move(onClose))
    {
        ReadOnlyWindow();
        DialogLanguage(language);
        _footer.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == UD_DOWNLOAD)
            {
                OpenUrlInBrowser(_release.htmlUrl);
                Finish(false);
            }
            else if (action == UD_SKIP)
            {
                if (_onSkip) _onSkip(String(_release.version.c_str()));
                Finish(false);
            }
            else if (action == UD_LATER || action == IDC_CANCEL)
            {
                Finish(false);
            }
        });
    }

    Bool CreateLayout() override
    {
        SetTitle(T("发现新版本 · C4D 右键滑动菜单", "Update Available · C4D Marking Menu"));

        GroupBegin(UD_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(UD_FRAME, COLOR_BG, ui::kCanvas);

        _header.Sync(
            T("发现新版本", "Update Available"),
            T("C4D 右键滑动菜单已有更新可供下载", "A newer version of C4D Marking Menu is available"),
            String("v") + String(_release.version.c_str()));
        AddUserArea(UD_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(54));
        AttachUserArea(_header, UD_HEADER);

        _content.Sync(_release, _language);
        AddUserArea(UD_CONTENT, BFH_SCALEFIT | BFV_SCALEFIT, SizePix(500), SizePix(250));
        AttachUserArea(_content, UD_CONTENT);

        _footer.Sync(
            String(),
            {
                {UD_SKIP, T("忽略此版本", "Skip Version"), false, true, 96},
                {UD_LATER, T("稍后提醒", "Later"), false, true, 84},
                {UD_DOWNLOAD, T("前往下载", "Download"), true, true, 100}
            },
            false, false);
        AddUserArea(UD_FOOTER, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(46));
        AttachUserArea(_footer, UD_FOOTER);

        GroupEnd();
        return true;
    }

    Bool InitValues() override
    {
        TrackOwnWindowHandle();
        SetTimer(120);
        return true;
    }

    void Timer(const BaseContainer&) override
    {
        _footer.ClearStaleHover();
    }

    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == IDC_CANCEL || id == UD_LATER) Finish(false);
        return true;
    }
};

} // namespace marking

#endif
