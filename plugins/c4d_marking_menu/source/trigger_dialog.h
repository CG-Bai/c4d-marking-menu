// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_TRIGGER_DIALOG_H
#define MARKING_TRIGGER_DIALOG_H
#include "settings_model.h"
#include "async_dialog.h"
#include "modern_ui.h"
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef DrawText
#undef DrawText
#endif
#endif

namespace marking
{
class HoldKeyGridArea : public ui::InteractiveArea
{
    Int32 _selectedVk = 0;
    Int32 _language = 0;

    static Float KeyWeight(Int32 vk)
    {
        if (vk == 0) return 1.7;
        if (vk == 0x20) return 2.4;
        if (vk == 0x09) return 1.5;
        return 1.0;
    }

    String KeyCaption(Int32 vk) const
    {
        if (vk == 0) return Text("无", "None", _language);
        return String(HoldKeyLabel(vk));
    }

public:
    void Sync(Int32 selectedVk, Int32 language)
    {
        _selectedVk = ValidHoldKeyVk(selectedVk) ? selectedVk : 0;
        _language = language;
    }

    Bool GetMinSize(Int32& w, Int32& h) override { w = 480; h = 156; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(ui::kCard); DrawRectangle(0, 0, W, H);

        const Int32 padX = 2, padY = 4;
        const Int32 gapX = 4, gapY = 4;
        const Int32 rowCount = 5;
        const Int32 rowH = Max(24, (H - 2 * padY - (rowCount - 1) * gapY) / rowCount);

        for (Int32 r = 0; r < rowCount; ++r)
        {
            const auto& row = kHoldKeyRows[r];
            Float totalWeight = 0.0;
            for (Int32 c = 0; c < row.count; ++c) totalWeight += KeyWeight(row.vks[c]);
            const Int32 availW = Max(120, W - 2 * padX - (row.count - 1) * gapX);
            const Int32 ry = padY + r * (rowH + gapY);

            Float accumW = 0.0;
            Int32 curX = padX;
            for (Int32 c = 0; c < row.count; ++c)
            {
                const Int32 vk = row.vks[c];
                const Float w = KeyWeight(vk);
                accumW += w;
                const Int32 nextEdge = (c == row.count - 1)
                    ? (W - padX)
                    : (padX + static_cast<Int32>(std::lround(availW * (accumW / totalWeight))) + c * gapX);
                const Int32 kw = Max(18, nextEdge - curX);
                const Bool sel = (vk == _selectedVk);
                const Bool hov = IsHovered(1, vk);
                const Vector fill = sel ? ui::kPrimaryFill : (hov ? ui::kCardHover : ui::kSurface);
                const Vector border = sel ? ui::kPrimaryBorder : (hov ? ui::kBorderLight : ui::kBorder);
                const Vector fg = sel ? ui::kText : (hov ? ui::kText : ui::kTextMuted);
                ui::DrawPill(*this, curX, ry, kw, rowH, 4.0, KeyCaption(vk), fill, border, fg, sel);
                AddHit(curX, ry, kw, rowH, 1, vk, true);
                curX = nextEdge + gapX;
            }
        }
    }
};

class HoldKeyStatusArea : public ui::InteractiveArea
{
    Int32 _selectedVk = 0;
    Int32 _language = 0;

public:
    void Sync(Int32 selectedVk, Int32 language)
    {
        _selectedVk = ValidHoldKeyVk(selectedVk) ? selectedVk : 0;
        _language = language;
    }

    Bool GetMinSize(Int32& w, Int32& h) override { w = 240; h = 28; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(ui::kCard); DrawRectangle(0, 0, W, H);

        const Int32 pillH = 24;
        const Int32 pillY = (H - pillH) / 2;
        Int32 clearX = 0;

        if (_selectedVk != 0)
        {
            const String keyText = String(HoldKeyLabel(_selectedVk));
            DrawSetFont(FONT_BOLD);
            const Int32 keyW = Max(34, DrawGetTextWidth(keyText) + 20);
            ui::DrawPill(*this, 0, pillY, keyW, pillH, 5.0, keyText, ui::kPrimaryFill, ui::kPrimaryBorder, ui::kText, true);
            clearX = keyW + 10;
        }
        else
        {
            const String noneText = Text("无（不要求按住键盘键）", "None (no hold key)", _language);
            DrawSetFont(FONT_STANDARD);
            const Int32 noneW = Min(Max(60, W - 76), DrawGetTextWidth(noneText) + 4);
            ui::DrawLabel(*this, noneText, 0, H / 2, noneW, ui::kTextMuted, false);
            clearX = noneW + 10;
        }

        const String clearText = Text("清除", "Clear", _language);
        DrawSetFont(FONT_STANDARD);
        const Int32 clearW = Max(56, DrawGetTextWidth(clearText) + 22);
        if (clearX + clearW > W) clearX = Max(0, W - clearW);
        const Bool enabled = (_selectedVk != 0);
        const Bool hov = enabled && IsHovered(1, 0);
        const Vector fill = !enabled ? ui::kSurface : (hov ? ui::kCardHover : ui::kSurface);
        const Vector border = !enabled ? ui::kBorder : (hov ? ui::kBorderLight : ui::kBorder);
        const Vector fg = !enabled ? ui::kTextDim : (hov ? ui::kText : ui::kTextMuted);
        ui::DrawPill(*this, clearX, pillY, clearW, pillH, 5.0, clearText, fill, border, fg, false);
        AddHit(clearX, pillY, clearW, pillH, 1, 0, enabled);
    }
};

class TriggerDialog : public AsyncDialog
{
    enum
    {
        TD_FRAME = 10, TD_HEADER, TD_BODY, TD_CARD_NAME, TD_CARD_TRIG, TD_TRIG_TOP, TD_MOD_ROW, TD_KEY_ROW, TD_HOLDKEY_GRID, TD_FOOTER,
        TD_NAME_ZH = 20, TD_NAME_EN,
        TD_MOUSE, TD_CTRL, TD_SHIFT, TD_ALT,
        TD_HOLDKEY_LABEL, TD_CAPTURE, TD_ACCENT
    };

    String _nameZh, _nameEn;
    TriggerBinding _trigger;
    Int32 _windowBit = kWinViewport;
    Vector _accent;
    std::vector<TriggerBinding> _others;
    Int32 _language = 0;
    Bool _creating = false;
    Bool _capturing = false;

    ui::DialogHeaderArea _header;
    HoldKeyStatusArea _holdKeyStatus;
    ui::ActionStripArea _captureStrip;
    HoldKeyGridArea _holdKeyGrid;
    ui::DialogFooterArea _footer;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }

    void ReadFields()
    {
        GetString(TD_NAME_ZH, _nameZh);
        GetString(TD_NAME_EN, _nameEn);
        Int32 mouse = kMouseRight; GetInt32(TD_MOUSE, mouse);
        Bool ctrl = false, shift = false, alt = false;
        GetBool(TD_CTRL, ctrl); GetBool(TD_SHIFT, shift); GetBool(TD_ALT, alt);
        _trigger = NormalizeTrigger({mouse, (ctrl ? kModCtrl : 0) | (shift ? kModShift : 0) | (alt ? kModAlt : 0), _trigger.holdKeyVk});
        Float brightness = 1.0;
        GetColorField(TD_ACCENT, _accent, brightness);
        _accent = UiColor(_accent * brightness);
    }

    Bool HasDuplicateTrigger() const
    {
        for (const auto& o : _others)
            if (o == _trigger) return true;
        return false;
    }

    void UpdateSummary()
    {
        ReadFields();
        const String title = _creating ? T("新增快捷键组合", "Add Shortcut Set") : T("修改快捷键组合", "Edit Shortcut Trigger");
        const String trig = WindowScopeText(_windowBit, _language) + String(" · ") + TriggerText(_trigger, _language);
        _header.Sync(title, T("支持中键 / 侧键与按住键盘键，各窗口快捷键彼此完全独立",
            "Supports MMB / X1 / X2 and hold keys; each window has independent shortcut sets"), trig);
        _header.Redraw();

        _holdKeyStatus.Sync(_trigger.holdKeyVk, _language);
        _holdKeyStatus.Redraw();

        _holdKeyGrid.Sync(_trigger.holdKeyVk, _language);
        _holdKeyGrid.Redraw();

        const Bool duplicate = HasDuplicateTrigger();
        String status;
        if (_capturing)
        {
            status = T("请直接按下目标键盘键…（Esc 取消，Backspace 清除）", "Press any target key… (Esc cancels, Backspace clears)");
        }
        else if (duplicate)
        {
            status = T("错误：当前窗口已有另一组快捷键使用了相同触发方式。",
                "Error: Another shortcut set in this window already uses this trigger.");
        }
        else if (_trigger.mouse == kMouseRight && (_trigger.modifiers & kModAlt) && _trigger.holdKeyVk == 0)
        {
            status = T("提示：Alt+右键 默认为视图缩放，建议改用字母键+右键（如 X+右键）。", "Note: Alt+RMB zooms the viewport. Prefer X+RMB or a side mouse button.");
        }
        else if (IsPlainRightClick(_trigger))
        {
            status = T("提示：此快捷键仅作用于「", "Note: Applies only to \"") + WindowScopeText(_windowBit, _language) +
                T("」，不影响其他窗口。", "\" without affecting other windows.");
        }
        else
        {
            status = T("建议选用未占用按键（如 X、Z、~ 或侧键），避免与原生操作冲突。", "Tip: Pick an unbound key (X, Z, ~, or X1/X2) for conflict-free triggering.");
        }

        _captureStrip.Sync({
            {TD_CAPTURE, _capturing ? T("等待按键… (Esc 取消)", "Listening… (Esc)") : T("按键捕获…", "Capture Key…"), _capturing, true, false}
        }, _capturing ? T("按 Backspace 可清除按住键", "Press Backspace to clear hold key") : T("点击按键网格选择，或点左侧直接按键盘录入", "Click a key below or capture from keyboard"), ui::kCard);
        _captureStrip.Redraw();

        const Bool blocked = duplicate || _capturing;
        _footer.Sync(status, {
            {IDC_CANCEL, T("取消", "Cancel"), false, true, 88},
            {IDC_OK, T("确定", "OK"), true, !blocked, 96}
        }, blocked, blocked);
        _footer.Redraw();
    }

    void StopCapture()
    {
        _capturing = false;
        SetTimer(120);
        UpdateSummary();
    }

    void ToggleCapture()
    {
        if (_capturing) StopCapture();
        else
        {
            _capturing = true;
            SetTimer(30);
            UpdateSummary();
        }
    }

    void Confirm()
    {
        if (_capturing) StopCapture();
        ReadFields();
        if (!HasDuplicateTrigger()) Finish(true);
    }

public:
    TriggerDialog(const ShortcutSet& source, const std::vector<TriggerBinding>& otherTriggers, Int32 language, Bool creating)
        : _nameZh(source.nameZh), _nameEn(source.nameEn), _trigger(NormalizeTrigger(source.trigger)),
          _windowBit(SingleWindowBit(source.windowMask)),
          _accent(UiColor(source.accent)), _others(otherTriggers), _language(language), _creating(creating)
    {
        DialogLanguage(language);
        _holdKeyStatus.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == 1)
            {
                _trigger.holdKeyVk = 0;
                if (_capturing) StopCapture();
                else UpdateSummary();
            }
        });
        _holdKeyGrid.SetClickHandler([this](Int32, Int32 vk)
        {
            _trigger.holdKeyVk = ValidHoldKeyVk(vk) ? vk : 0;
            if (_capturing) StopCapture();
            else UpdateSummary();
        });
        _captureStrip.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == TD_CAPTURE) ToggleCapture();
        });
        _footer.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == IDC_OK) Confirm();
            else if (action == IDC_CANCEL) { if (_capturing) StopCapture(); Finish(false); }
        });
    }

    const String& NameZh() const { return _nameZh; }
    const String& NameEn() const { return _nameEn; }
    const TriggerBinding& Trigger() const { return _trigger; }
    Int32 WindowBit() const { return _windowBit; }
    const Vector& Accent() const { return _accent; }

    Bool CreateLayout() override
    {
        const String title = _creating ? T("新增快捷键组合", "Add Shortcut Set") : T("修改快捷键组合", "Edit Shortcut Trigger");
        SetTitle(title);

        GroupBegin(TD_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(TD_FRAME, COLOR_BG, ui::kCanvas);

        _header.Sync(title, T("支持中键 / 侧键与按住键盘键，各窗口快捷键彼此完全独立",
            "Supports MMB / X1 / X2 and hold keys; each window has independent shortcut sets"),
            WindowScopeText(_windowBit, _language) + String(" · ") + TriggerText(_trigger, _language));
        AddUserArea(TD_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(54));
        AttachUserArea(_header, TD_HEADER);

        GroupBegin(TD_BODY, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(14, 10, 14, 10); GroupSpace(0, 10);
        SetDefaultColor(TD_BODY, COLOR_BG, ui::kCanvas);

        GroupBegin(TD_CARD_NAME, BFH_SCALEFIT | BFV_TOP, 2, 0, String(), ui::RoundedGroupFlag());
        GroupBorderSpace(12, 10, 12, 10); GroupSpace(12, 6);
        ui::StyleDarkCard(*this, TD_CARD_NAME, ui::kCard);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("中文名称（留空自动）", "Chinese Name (Auto)"), 0);
        AddEditText(TD_NAME_ZH, BFH_SCALEFIT, 220);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("英文名称（留空自动）", "English Name (Auto)"), 0);
        AddEditText(TD_NAME_EN, BFH_SCALEFIT, 220);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("右键菜单高亮主题色", "Menu Accent Color"), 0);
        const Int32 colorFlags = DR_COLORFIELD_NO_BRIGHTNESS
#if API_VERSION >= 2024900
            | DR_COLORFIELD_AS_UI_COLOR
#endif
            ;
        AddColorField(TD_ACCENT, BFH_LEFT, 180, 18, colorFlags);
        GroupEnd();

        GroupBegin(TD_CARD_TRIG, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), ui::RoundedGroupFlag());
        GroupBorderSpace(12, 10, 12, 10); GroupSpace(0, 6);
        ui::StyleDarkCard(*this, TD_CARD_TRIG, ui::kCard);

        GroupBegin(TD_TRIG_TOP, BFH_SCALEFIT | BFV_TOP, 2, 0, String(), 0);
        GroupSpace(12, 6);
        SetDefaultColor(TD_TRIG_TOP, COLOR_BG, ui::kCard);

        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("触发鼠标键", "Mouse Button"), 0);
        AddComboBox(TD_MOUSE, BFH_SCALEFIT, 240);
        AddChild(TD_MOUSE, kMouseRight, T("右键 (RMB)", "Right Mouse Button (RMB)"));
        AddChild(TD_MOUSE, kMouseMiddle, T("中键 (MMB)", "Middle Mouse Button (MMB)"));
        AddChild(TD_MOUSE, kMouseX1, T("鼠标侧键 1 · 后退 (X1)", "Mouse Side Button 1 (X1)"));
        AddChild(TD_MOUSE, kMouseX2, T("鼠标侧键 2 · 前进 (X2)", "Mouse Side Button 2 (X2)"));

        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("修饰键", "Modifiers"), 0);
        GroupBegin(TD_MOD_ROW, BFH_LEFT | BFV_CENTER, 3, 1, String(), 0); GroupSpace(16, 0);
        SetDefaultColor(TD_MOD_ROW, COLOR_BG, ui::kCard);
        AddCheckbox(TD_CTRL, BFH_LEFT, 0, 0, "Ctrl"_s);
        AddCheckbox(TD_SHIFT, BFH_LEFT, 0, 0, "Shift"_s);
        AddCheckbox(TD_ALT, BFH_LEFT, 0, 0, "Alt"_s);
        GroupEnd();

        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("按住键盘键", "Hold Keyboard Key"), 0);
        AddUserArea(TD_HOLDKEY_LABEL, BFH_SCALEFIT | BFV_CENTER, 0, SizePix(28));
        AttachUserArea(_holdKeyStatus, TD_HOLDKEY_LABEL);

        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("快捷录入", "Quick Capture"), 0);
        AddUserArea(TD_KEY_ROW, BFH_SCALEFIT | BFV_CENTER, 0, SizePix(34));
        AttachUserArea(_captureStrip, TD_KEY_ROW);
        GroupEnd(); // TD_TRIG_TOP

        AddUserArea(TD_HOLDKEY_GRID, BFH_SCALEFIT | BFV_TOP, 0, SizePix(148));
        AttachUserArea(_holdKeyGrid, TD_HOLDKEY_GRID);

        GroupEnd(); // TD_CARD_TRIG

        GroupEnd(); // TD_BODY

        AddUserArea(TD_FOOTER, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(46));
        AttachUserArea(_footer, TD_FOOTER);

        GroupEnd();
        return true;
    }

    Bool InitValues() override
    {
        TrackOwnWindowHandle();
        SetString(TD_NAME_ZH, _nameZh);
        SetString(TD_NAME_EN, _nameEn);
        SetInt32(TD_MOUSE, _trigger.mouse);
        SetBool(TD_CTRL, (_trigger.modifiers & kModCtrl) != 0);
        SetBool(TD_SHIFT, (_trigger.modifiers & kModShift) != 0);
        SetBool(TD_ALT, (_trigger.modifiers & kModAlt) != 0);
        SetColorField(TD_ACCENT, _accent, 1, 1, DR_COLORFIELD_NO_BRIGHTNESS);
        SetTimer(120);
        UpdateSummary();
        return true;
    }

    void Timer(const BaseContainer&) override
    {
        _holdKeyStatus.ClearStaleHover();
        _holdKeyGrid.ClearStaleHover();
        _captureStrip.ClearStaleHover();
        _footer.ClearStaleHover();
        if (!_capturing) return;
#if defined(_WIN32)
        if ((GetAsyncKeyState(VK_ESCAPE) & 0x8000) != 0)
        {
            StopCapture();
            return;
        }
        if ((GetAsyncKeyState(VK_BACK) & 0x8000) != 0 || (GetAsyncKeyState(VK_DELETE) & 0x8000) != 0)
        {
            _trigger.holdKeyVk = 0;
            StopCapture();
            return;
        }
        for (const auto& choice : kHoldKeyChoices)
        {
            if (choice.vk == 0) continue;
            if ((GetAsyncKeyState(choice.vk) & 0x8000) != 0)
            {
                _trigger.holdKeyVk = choice.vk;
                StopCapture();
                return;
            }
        }
#endif
    }

    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == IDC_CANCEL)
        {
            if (_capturing) StopCapture();
            Finish(false);
        }
        else if (id == IDC_OK) Confirm();
        else if (id == TD_MOUSE || id == TD_CTRL || id == TD_SHIFT || id == TD_ALT || id == TD_ACCENT)
        {
            UpdateSummary();
        }
        return true;
    }
};
}
#endif
