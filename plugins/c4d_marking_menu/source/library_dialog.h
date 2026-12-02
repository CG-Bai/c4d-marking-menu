// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_LIBRARY_DIALOG_H
#define MARKING_LIBRARY_DIALOG_H
#include "settings_model.h"
#include "async_dialog.h"
#include "editor_dataflow.h"
#include "modern_ui.h"

namespace marking
{
inline Bool EditSavedSubmenu(AsyncDialog& owner, const Settings& settings, const Slot& source, std::function<Bool(const Slot&)> accept);

enum CloseChoice { kCancelClose = 0, kSaveClose, kDiscardClose };
class UnsavedDialog : public GeDialog
{
    enum { U_FRAME = 10, U_HEADER, U_BODY, U_FOOTER };
    Int32 _language = 0;
    Bool _childEditor = false;
    CloseChoice _choice = kCancelClose;
    ui::DialogHeaderArea _header;
    ui::DialogFooterArea _footer;
    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
public:
    explicit UnsavedDialog(Int32 language, Bool childEditor = false) : _language(language), _childEditor(childEditor)
    {
        _footer.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == 5001) { _choice = kSaveClose; Close(true); }
            else if (action == 5002) { _choice = kDiscardClose; Close(true); }
            else if (action == IDC_CANCEL) Close(false);
        });
    }
    CloseChoice Choice() const { return _choice; }
    Bool CreateLayout() override
    {
        const String title = T("未保存的修改", "Unsaved Changes");
        SetTitle(title);

        GroupBegin(U_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(U_FRAME, COLOR_BG, ui::kCanvas);

        _header.Sync(title, String(), T("确认", "Confirm"));
        AddUserArea(U_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(42));
        AttachUserArea(_header, U_HEADER);

        GroupBegin(U_BODY, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(16, 16, 16, 16);
        SetDefaultColor(U_BODY, COLOR_BG, ui::kCanvas);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, _childEditor ?
            T("当前编辑窗口有未确认的修改，是否应用到上一级草稿后关闭？",
              "This editor has unconfirmed changes. Apply them to the parent draft before closing?") :
            T("菜单设置有未保存的修改，是否保存并应用后关闭？",
              "Menu settings have unsaved changes. Save and apply before closing?"), 0);
        GroupEnd();

        _footer.Sync(String(), {
            {IDC_CANCEL, T("取消", "Cancel"), false, true, 84},
            {5002, _childEditor ? T("放弃修改", "Discard") : T("不保存", "Don't Save"), false, true, 96},
            {5001, _childEditor ? T("确定并关闭", "Apply & Close") : T("保存并应用", "Save & Apply"), true, true, 120}
        });
        AddUserArea(U_FOOTER, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(46));
        AttachUserArea(_footer, U_FOOTER);

        GroupEnd();
        return true;
    }
    Bool InitValues() override { SetTimer(120); return true; }
    void Timer(const BaseContainer&) override { _footer.ClearStaleHover(); }
    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == 5001) { _choice = kSaveClose; Close(true); }
        else if (id == 5002) { _choice = kDiscardClose; Close(true); }
        else if (id == IDC_CANCEL) Close(false);
        return true;
    }
};

class LibraryDialog : public AsyncDialog
{
    enum { LD_FRAME = 10, LD_HEADER, LD_STRIP, LD_SCROLL, LD_LIST, LD_FOOTER, LD_NEW = 3000 };
    std::vector<Slot> _library, _initialLibrary;
    Settings _settings;
    std::vector<Int32> _keys;
    Int32 _nextKey = 1;
    Int32 _language = 0;
    String _status;

    ui::DialogHeaderArea _header;
    ui::ActionStripArea _strip;
    ui::DialogFooterArea _footer;

    class LibraryListArea : public ui::InteractiveArea
    {
        struct Row { String zh, en, count; };
        std::vector<Row> _rows;
        Int32 _lang = 0;
        String T(const Char* zh, const Char* en) const { return Text(zh, en, _lang); }
    public:
        void Sync(const std::vector<Slot>& lib, Int32 lang)
        {
            _lang = lang;
            _rows.clear();
            for (const auto& s : lib)
                _rows.push_back({SlotName(s, 1), SlotName(s, 2), String::IntToString(static_cast<Int32>(s.children.size())) + T(" 项", " items")});
        }
        Bool GetMinSize(Int32& w, Int32& h) override
        {
            w = 520;
            h = Max(160, static_cast<Int32>(_rows.size()) * 52 + 24);
            return true;
        }
        void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
        {
            OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
            ResetHits();
            const Int32 W = GetWidth(), H = GetHeight();
            DrawSetPen(ui::kCanvas); DrawRectangle(0, 0, W, H);

            const Int32 left = 16, contentW = Max(320, W - 32);
            Int32 y = 10;
            if (_rows.empty())
            {
                ui::DrawCard(*this, left, y, contentW, 48, 6.0, ui::kSurface, ui::kBorder);
                ui::DrawLabel(*this, T("还没有保存的二级菜单组合。", "No saved submenu groups yet."),
                    left + contentW / 2, y + 24, contentW - 20, ui::kTextDim, false, DRAWTEXT_HALIGN_CENTER);
                return;
            }
            for (Int32 i = 0; i < static_cast<Int32>(_rows.size()); ++i)
            {
                const Int32 rowH = 44;
                const Bool hov = IsHovered(2000, i) || IsHovered(1000, i);
                ui::DrawCard(*this, left, y, contentW, rowH, 6.0, hov ? ui::kRowHover : ui::kCard, hov ? ui::kBorderLight : ui::kBorder);
                ui::DrawLabel(*this, String::IntToString(i + 1), left + 16, y + rowH / 2, 22, ui::kTextDim, false, DRAWTEXT_HALIGN_CENTER);
                ui::DrawPill(*this, left + 32, y + 11, 40, 22, 4.0, "SUB"_s, ui::kSurface, ui::kBorder, ui::kTextMuted, true);

                const Int32 delW = 62, editW = 108, cntW = 64;
                const Int32 delX = left + contentW - 10 - delW;
                const Int32 editX = delX - 8 - editW;
                const Int32 cntX = editX - 10 - cntW;
                const Int32 nameW = cntX - (left + 86);
                ui::DrawLabel(*this, _rows[i].zh, left + 84, y + rowH / 2, nameW / 2 - 6, ui::kText, true);
                ui::DrawLabel(*this, _rows[i].en, left + 84 + nameW / 2, y + rowH / 2, nameW / 2 - 6, ui::kTextMuted, false);
                ui::DrawPill(*this, cntX, y + 11, cntW, 22, 4.0, _rows[i].count, ui::kSurface, ui::kBorder, ui::kTextMuted, false);

                const Bool eHov = IsHovered(2000, i);
                ui::DrawPill(*this, editX, y + 8, editW, 28, 5.0, T("修改预设…", "Edit Preset…"),
                    eHov ? ui::kActiveFillHover : ui::kActiveFill, ui::kActiveBorder, ui::kText, true);
                AddHit(editX, y + 8, editW, 28, 2000, i);

                const Bool dHov = IsHovered(1000, i);
                ui::DrawPill(*this, delX, y + 8, delW, 28, 5.0, T("删除", "Delete"),
                    dHov ? ui::kCardHover : ui::kSurface, dHov ? ui::kBorderLight : ui::kBorder, dHov ? ui::kText : ui::kTextMuted, false);
                AddHit(delX, y + 8, delW, 28, 1000, i);

                y += rowH + 8;
            }
        }
    };
    LibraryListArea _listArea;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }

    void RefreshUi()
    {
        _header.Sync(T("管理二级菜单组合", "Manage Saved Submenus"),
            T("删除只移除组合库条目；菜单中已使用的独立副本仍可继续使用。", "Deleting removes the library entry while copies placed in menus remain intact."),
            String::IntToString(static_cast<Int32>(_library.size())) + String(" / 64"));
        _strip.Sync({{LD_NEW, T("+ 新增二级预设…", "+ New Submenu Preset…"), true, _library.size() < kMaxLibraryMenus, false}},
            T("确定后返回设置窗口点击“保存并应用”生效。", "Confirm, then click Save & Apply in Settings."), ui::kCanvas);
        _listArea.Sync(_library, _language);
        _footer.Sync(_status, {
            {IDC_CANCEL, T("取消", "Cancel"), false, true, 88},
            {IDC_OK, T("确定", "OK"), true, true, 96}
        });
        _header.Redraw(); _strip.Redraw(); _listArea.Redraw(); _footer.Redraw();
        LayoutChanged(LD_SCROLL);
    }

    void EditOrAdd(Bool adding, Int32 index)
    {
        if (adding && _library.size() >= kMaxLibraryMenus) { _status = T("预设最多保存 64 项。", "The library holds up to 64 presets."); RefreshUi(); return; }
        Slot source; source.action = kSubmenu; source.autoName = false;
        if (!adding) source = _library[index];
        const Int32 key = adding ? 0 : _keys[index];
        EditSavedSubmenu(*this, _settings, source, [this, adding, key, source](const Slot& result)
        {
            Int32 target = -1;
            if (!adding)
            {
                for (Int32 n = 0; n < static_cast<Int32>(_keys.size()); ++n) if (_keys[n] == key) { target = n; break; }
                if (target < 0 || EncodeSlot(_library[target]) != EncodeSlot(source)) return EditorConflict(_language);
            }
            if (!SaveLibraryEntry(_library, target, result))
            {
                MessageDialog(T("未更新：中英文名称与已有预设重复、配置无效或预设库已满。",
                    "Not updated: duplicate Chinese/English name, invalid configuration, or full library."));
                return false;
            }
            if (adding) _keys.push_back(_nextKey++);
            _status = T("预设草稿已更新，确定后在主窗口保存。", "Preset draft updated. Confirm, then save in the main window.");
            RefreshUi();
            return true;
        });
    }

public:
    explicit LibraryDialog(const Settings& settings)
        : _library(settings.submenuLibrary), _initialLibrary(settings.submenuLibrary), _settings(settings), _language(settings.language)
    {
        DialogLanguage(settings.language);
        for (size_t i = 0; i < _library.size(); ++i) _keys.push_back(_nextKey++);
        _strip.SetClickHandler([this](Int32 action, Int32) { if (action == LD_NEW) EditOrAdd(true, -1); });
        _listArea.SetClickHandler([this](Int32 action, Int32 payload)
        {
            if (action == 2000 && payload >= 0 && payload < static_cast<Int32>(_library.size())) EditOrAdd(false, payload);
            else if (action == 1000 && payload >= 0 && payload < static_cast<Int32>(_library.size()))
            {
                RemoveSavedSubmenu(_library, payload);
                _keys.erase(_keys.begin() + payload);
                RefreshUi();
            }
        });
        _footer.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == IDC_OK) Finish(true);
            else if (action == IDC_CANCEL) Finish(false);
        });
    }
    const std::vector<Slot>& Library() const { return _library; }
    Bool CreateLayout() override
    {
        SetTitle(T("管理二级菜单组合", "Manage Saved Submenus"));
        GroupBegin(LD_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(LD_FRAME, COLOR_BG, ui::kCanvas);

        AddUserArea(LD_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(54)); AttachUserArea(_header, LD_HEADER);
        AddUserArea(LD_STRIP, BFH_SCALEFIT | BFV_TOP, 0, SizePix(38)); AttachUserArea(_strip, LD_STRIP);

        ScrollGroupBegin(LD_SCROLL, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT | SCROLLGROUP_HORIZ, SizePix(280), SizePix(160));
        SetDefaultColor(LD_SCROLL, COLOR_BG, ui::kCanvas);
        AddUserArea(LD_LIST, BFH_SCALEFIT | BFV_TOP); AttachUserArea(_listArea, LD_LIST);
        GroupEnd();

        AddUserArea(LD_FOOTER, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(46)); AttachUserArea(_footer, LD_FOOTER);
        GroupEnd();
        return true;
    }
    Bool InitValues() override { RefreshUi(); SetTimer(120); return true; }
    void Timer(const BaseContainer&) override { _strip.ClearStaleHover(); _listArea.ClearStaleHover(); _footer.ClearStaleHover(); }
    Bool AskClose() override
    {
        if (IsFinishing()) return false;
        if (!ChildrenFinished()) return true;
        if (SameLibrary(_initialLibrary, _library)) { ShutdownChildren(); PrepareClose(); return false; }
        UnsavedDialog question(_language, true);
        question.Open(DLG_TYPE::MODAL, 0, -1, -1, 560, 155);
        if (question.Choice() == kCancelClose) return true;
        if (question.Choice() == kSaveClose) return !Finish(true);
        ShutdownChildren(); PrepareClose(); return false;
    }
    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == IDC_OK) Finish(true);
        else if (id == IDC_CANCEL) Finish(false);
        return true;
    }
};
}
#endif
