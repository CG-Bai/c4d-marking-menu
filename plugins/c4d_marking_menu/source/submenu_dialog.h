// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_SUBMENU_DIALOG_H
#define MARKING_SUBMENU_DIALOG_H
#include "style_dialog.h"
#include "row_hover.h"
#include "function_picker.h"
#include "library_dialog.h"
#include "name_fields.h"
#include "modern_ui.h"
#include "command_drag.h"

namespace marking
{
enum SubmenuGadget
{
    SM_FRAME = 39, SM_SCROLL = 40, SM_TOP_CARD = 41, SM_HEADER = 42, SM_STRIP = 43, SM_FOOTER = 44,
    SM_TABLE_HEADER = 46, SM_DROP_ADD_ROW = 47, SM_DROP_ADD_TEXT = 49, SM_ROWS = 50,
    SM_COLUMNS = 60, SM_ADD, SM_FIELDS, SM_PREVIEW, SM_TEMPLATE, SM_GROUP_ZH, SM_GROUP_EN, SM_STORE, SM_LIBRARY,
    SM_PRESET = 1000, SM_ZH = 1600, SM_EN = 1800,
    SM_AUTO = 2000, SM_STYLE = 2200, SM_UP = 2400, SM_DOWN = 2600, SM_REMOVE = 2800, SM_ROW_GROUP = 4000
};

class SubmenuDialog : public AsyncDialog
{
    Slot _value;
    Settings _settings;
    BaseContainer _initialSlot;
    std::vector<Slot> _initialLibrary;
    String _initialGroupZh, _initialGroupEn, _status;
    std::vector<SlotNameFields> _names;
    std::vector<Int32> _keys;
    Int32 _nextKey = 1;
    Int32 _profile = 0, _row = 0;
    Int32 _template = kFields, _hover = -1, _dropRow = -2;
    Bool _pickerOpen = false, _libraryEditing = false, _initialized = false;

    ui::DialogHeaderArea _header;
    ui::ActionStripArea _strip;
    ui::DialogFooterArea _footer;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _settings.language); }
    Int32 Count() const { return static_cast<Int32>(_value.children.size()); }
    const Vector& RowBaseColor(Int32 i) const { return (i & 1) ? ui::kRowAlt : ui::kRowNormal; }
    Int32 ChildIndex(Int32 key) const
    {
        for (Int32 i = 0; i < static_cast<Int32>(_keys.size()); ++i) if (_keys[i] == key) return i;
        return -1;
    }

    void RefreshChrome()
    {
        const String title = (_libraryEditing ? T("编辑预设 · ", "Edit Preset · ") : T("编辑二级菜单 · ", "Edit Submenu · ")) + SlotName(_value, _settings.language);
        _header.Sync(title, T("按住右键滑到入口展开；移到子项松开执行，入口或空白处松开取消。",
            "Hold trigger over parent to expand; release over child to execute."),
            String::IntToString(Count()) + String(" / 128"));
        std::vector<ui::StripButton> btns = {
            {SM_ADD, T("+ 添加子项", "+ Add Item"), true, Count() < kMaxSubmenuButtons, false},
            {SM_FIELDS, T("填充预设", "Fill Preset"), false, true, false},
            {SM_PREVIEW, T("▶ 预览二级菜单", "▶ Preview Submenu"), false, true, false}
        };
        if (!_libraryEditing)
        {
            btns.push_back({SM_STORE, T("保存为二级预设", "Save as Preset"), false, true, true});
            btns.push_back({SM_LIBRARY, T("管理组合…", "Manage…"), false, true, true});
        }
        _strip.Sync(std::move(btns), T("“填充预设”会按上方所选类别替换当前子项", "Fill Preset replaces items from category above"), ui::kCanvas);
        _footer.Sync(_status, {
            {IDC_CANCEL, T("取消", "Cancel"), false, true, 88},
            {IDC_OK, T("确定", "OK"), true, true, 96}
        });
        if (_initialized) { _header.Redraw(); _strip.Redraw(); _footer.Redraw(); }
    }

    void SetStatus(const String& text)
    {
        _status = text;
        _footer.SetStatus(_status);
    }

    Bool ApplyChoice(Int32 key, const Slot& before, const FunctionChoice& choice)
    {
        Read(); const Int32 i = ChildIndex(key);
        if (i < 0 || _value.children[i].action != before.action || _value.children[i].subId != before.subId) return EditorConflict(_settings.language);
        Slot& slot = _value.children[i];
        slot.action = choice.action == kCustom ? Max(0, slot.action) : choice.action;
        slot.subId = Max(0, choice.subId);
        slot.autoName = true; slot.label = String(); slot.labelEn = String();
        Refresh(i, true);
        return true;
    }
    void ColorRow(Int32 i, Bool highlight)
    {
        if (i >= 0 && i < Count()) RowBackground(*this, SM_ROW_GROUP + i, highlight, RowBaseColor(i), ui::kRowHover);
    }
    void SetDropRowHighlight(Int32 nextDropRow)
    {
        if (nextDropRow == _dropRow) return;
        const Int32 prev = _dropRow;
        _dropRow = nextDropRow;
        if (prev >= 0 && prev < Count()) ColorRow(prev, prev == _hover);
        else if (prev == -1) RowBackground(*this, SM_DROP_ADD_ROW, false, ui::kSurface, ui::kDropHighlight);

        if (_dropRow >= 0 && _dropRow < Count()) RowBackground(*this, SM_ROW_GROUP + _dropRow, true, RowBaseColor(_dropRow), ui::kDropHighlight);
        else if (_dropRow == -1) RowBackground(*this, SM_DROP_ADD_ROW, true, ui::kSurface, ui::kDropHighlight);
    }
    void Read()
    {
        GetInt32(SM_COLUMNS, _value.columns);
        for (Int32 i = 0; i < Count(); ++i) ReadNames(i);
    }
    void ReadNames(Int32 i)
    {
        String zh, en;
        if (i < static_cast<Int32>(_names.size()) && GetString(SM_ZH + i, zh) && GetString(SM_EN + i, en))
            _names[i].Read(_value.children[i], zh, en);
    }
    void Refresh(Int32 i, Bool names)
    {
        Slot& s = _value.children[i];
        SetString(SM_PRESET + i, FunctionCaption(s.action, _settings.language, s.subId));
        if (names)
        {
            _names.resize(Count()); _names[i].Fill(s);
            SetString(SM_ZH + i, _names[i].zh); SetString(SM_EN + i, _names[i].en);
        }
        SetString(SM_STYLE + i, s.overrideStyle ? T("自定义", "Custom") : T("默认", "Default"));
    }
    void Fill()
    {
        SetInt32(SM_COLUMNS, _value.columns, 1, 4);
        for (Int32 i = 0; i < Count(); ++i)
        {
            Refresh(i, true);
            Enable(SM_UP + i, i > 0); Enable(SM_DOWN + i, i + 1 < Count());
        }
        RefreshChrome();
    }
    void BuildRows()
    {
        const String headers[] = {T("功能", "Function"),
            T("中文名称", "Chinese Name"), T("英文名称", "English Name"), T("名称", "Name"), T("样式", "Style"),
            T("上移", "Up"), T("下移", "Down"), T("移除", "Remove")};
        const BaseContainer columns = SharedColumns({1, 1, 1, -68, -76, -42, -42, -68});
        GroupBegin(SM_TABLE_HEADER, BFH_SCALEFIT | BFV_TOP, 8, 1, String(), 0);
        GroupSpace(4, 0); GroupBorderSpace(6, 5, 6, 5);
        SetDefaultColor(SM_TABLE_HEADER, COLOR_BG, ui::kSurface);
        for (const auto& header : headers) AddStaticText(0, BFH_SCALEFIT, 0, 0, header, BORDER_WITH_TITLE_BOLD);
        GroupEnd(); GroupWeightsLoad(SM_TABLE_HEADER, columns);
        for (Int32 i = 0; i < Count(); ++i)
        {
            BeginHoverRow(*this, SM_ROW_GROUP + i, 8, RowBaseColor(i));
            AddButton(SM_PRESET + i, BFH_SCALEFIT, 155, 0, FunctionCaption(_value.children[i].action, _settings.language, _value.children[i].subId));
            AddEditText(SM_ZH + i, BFH_SCALEFIT, 125); AddEditText(SM_EN + i, BFH_SCALEFIT, 160);
            AddButton(SM_AUTO + i, BFH_SCALEFIT, 45, 0, T("自动", "Auto"));
            AddButton(SM_STYLE + i, BFH_SCALEFIT, 65, 0, T("默认", "Default"));
            AddButton(SM_UP + i, BFH_SCALEFIT, 34, 0, "↑"_s); AddButton(SM_DOWN + i, BFH_SCALEFIT, 34, 0, "↓"_s);
            AddButton(SM_REMOVE + i, BFH_SCALEFIT, 55, 0, T("移除", "Remove"));
            GroupEnd(); GroupWeightsLoad(SM_ROW_GROUP + i, columns);
        }
        BeginHoverRow(*this, SM_DROP_ADD_ROW, 1, ui::kSurface);
        AddStaticText(SM_DROP_ADD_TEXT, BFH_SCALEFIT | BFV_CENTER, 0, 0,
            T("+ 将命令管理器 (Shift+F12) 中的命令拖到任意行可修改，拖到此处可新增子项",
              "+ Drag a command from Command Manager (Shift+F12) onto any row to replace, or here to add"), 0);
        GroupEnd();
    }
    void Rebuild()
    {
        _hover = -1; _dropRow = -2; LayoutFlushGroup(SM_ROWS); BuildRows(); LayoutChanged(SM_ROWS); Fill();
    }
    Bool PrepareForConfirm()
    {
        Read();
        for (const auto& s : _value.children)
            if (!ValidSlot(s))
            {
                SetStatus(T("存在无效命令 ID，请修改后再确定。", "An invalid Command ID was found. Fix it before confirming."));
                return false;
            }
        if (_libraryEditing)
        {
            String zh, en; GetString(SM_GROUP_ZH, zh); GetString(SM_GROUP_EN, en);
            if ((!zh.IsPopulated() && !en.IsPopulated()) || zh.GetLength() > 512 || en.GetLength() > 512)
            {
                SetStatus(T("请输入预设名称，最多 512 字。", "Enter a preset name (up to 512 characters)."));
                return false;
            }
            _value.label = zh.IsPopulated() ? zh : en;
            _value.labelEn = en.IsPopulated() ? en : zh;
            _value.autoName = false;
            _value.action = kSubmenu;
        }
        return true;
    }
    Bool HasUnsavedEdits()
    {
        if (!_initialized) return false;
        Read();
        if (EncodeSlot(_value) != _initialSlot || !SameLibrary(_initialLibrary, _settings.submenuLibrary)) return true;
        if (_libraryEditing)
        {
            String zh, en; GetString(SM_GROUP_ZH, zh); GetString(SM_GROUP_EN, en);
            if (zh != _initialGroupZh || en != _initialGroupEn) return true;
        }
        return false;
    }

    void HandleAction(Int32 action)
    {
        if (action == IDC_CANCEL) Finish(false);
        else if (action == IDC_OK) { if (PrepareForConfirm()) Finish(true); }
        else if (action == SM_ADD)
        {
            Read(); if (Count() < kMaxSubmenuButtons) { _value.children.push_back(Slot()); _keys.push_back(_nextKey++); } Rebuild();
        }
        else if (action == SM_FIELDS)
        {
            if (!ChildrenFinished()) return;
            Read(); GetInt32(SM_TEMPLATE, _template); _value.children = PresetButtons(_template);
            _keys.clear(); for (size_t i = 0; i < _value.children.size(); ++i) _keys.push_back(_nextKey++);
            _value.columns = PresetColumns(Count()); Rebuild();
            SetStatus(T("已按所选预设类别填充子项。", "Filled items from the selected preset category."));
        }
        else if (action == SM_PREVIEW)
        {
            Read(); OpenChild(std::unique_ptr<MenuPreviewDialog>(new MenuPreviewDialog(_settings, _value)), 650, 620);
        }
        else if (action == SM_STORE)
        {
            Read();
            for (const auto& slot : _value.children)
                if (!ValidSlot(slot)) { SetStatus(T("未保存组合：子项配置无效。", "Group not saved: Invalid item configuration.")); return; }
            String zh, en; GetString(SM_GROUP_ZH, zh); GetString(SM_GROUP_EN, en);
            if (!zh.IsPopulated() && !en.IsPopulated())
            {
                SetStatus(T("请先填写组合的中文名或英文名。", "Enter a Chinese or English name for the group first."));
                return;
            }
            if (zh.GetLength() > 512 || en.GetLength() > 512 || !StoreSubmenu(_settings, _value, zh, en))
                SetStatus(T("未保存组合：中英文名称与不同预设冲突，或组合库已满（最多 64 项）。",
                    "Group not saved: name conflicts with another preset, or library is full (max 64)."));
            else SetStatus(T("已加入组合库草稿；点击右下角“确定”后在主窗口“保存并应用”生效。",
                "Added to library draft. Click OK below, then Save & Apply in the main window."));
        }
        else if (action == SM_LIBRARY)
        {
            const auto before = _settings.submenuLibrary;
            OpenChild(std::unique_ptr<LibraryDialog>(new LibraryDialog(_settings)), 900, 480, [this, before](LibraryDialog& dialog)
            {
                if (!CanUpdateLibrary(before, dialog.Library(), _settings.submenuLibrary)) return EditorConflict(_settings.language);
                UpdateLibrary(before, dialog.Library(), _settings.submenuLibrary);
                SetStatus(T("组合库草稿已更新；确定并返回主窗口保存后生效。", "Library draft updated. Confirm, then save in the main window."));
                return true;
            });
        }
    }

public:
    SubmenuDialog(const Slot& value, const Settings& settings, Int32 profile, Int32 row, Bool libraryEditing = false)
        : _value(value), _settings(settings), _profile(profile), _row(row),
          _template(NativePreset(value.action) ? value.action : kFields), _libraryEditing(libraryEditing)
    {
        DialogLanguage(settings.language);
        for (size_t i = 0; i < _value.children.size(); ++i) _keys.push_back(_nextKey++);
        _strip.SetClickHandler([this](Int32 action, Int32) { HandleAction(action); });
        _footer.SetClickHandler([this](Int32 action, Int32) { HandleAction(action); });
    }
    const Slot& Value() const { return _value; }
    const std::vector<Slot>& Library() const { return _settings.submenuLibrary; }
    Bool CreateLayout() override
    {
        SetTitle((_libraryEditing ? T("编辑预设 · ", "Edit Preset · ") : T("编辑二级菜单 · ", "Edit Submenu · ")) + SlotName(_value, _settings.language));

        GroupBegin(SM_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(SM_FRAME, COLOR_BG, ui::kCanvas);

        AddUserArea(SM_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(54));
        AttachUserArea(_header, SM_HEADER);

        // Dark charcoal settings card (Columns, Category, Group Names)
        GroupBegin(48, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0);
        GroupBorderSpace(12, 10, 12, 4); GroupSpace(0, 8);
        SetDefaultColor(48, COLOR_BG, ui::kCanvas);

        GroupBegin(SM_TOP_CARD, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), ui::RoundedGroupFlag());
        GroupBorderSpace(12, 10, 12, 10); GroupSpace(6, 8);
        ui::StyleDarkCard(*this, SM_TOP_CARD, ui::kCard);

        GroupBegin(45, BFH_SCALEFIT | BFV_TOP, 8, 1, String(), 0); GroupSpace(10, 0);
        SetDefaultColor(45, COLOR_BG, ui::kCard);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("列数", "Cols"), 0);
        AddEditNumberArrows(SM_COLUMNS, BFH_LEFT | BFV_CENTER, 62);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("填充类别", "Category"), 0);
        AddComboBox(SM_TEMPLATE, BFH_LEFT | BFV_CENTER, 180);
        for (const auto& p : kNativeMenus) AddChild(SM_TEMPLATE, p.action, T(p.zh, p.en));
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("组合中文名", "Chinese Name"), 0);
        AddEditText(SM_GROUP_ZH, BFH_SCALEFIT, 140);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("英文名", "English Name"), 0);
        AddEditText(SM_GROUP_EN, BFH_SCALEFIT, 150);
        GroupEnd();
        GroupEnd();
        GroupEnd();

        AddUserArea(SM_STRIP, BFH_SCALEFIT | BFV_TOP, 0, SizePix(38));
        AttachUserArea(_strip, SM_STRIP);

        // Scrollable middle table
        ScrollGroupBegin(SM_SCROLL, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT | SCROLLGROUP_HORIZ, 0, SizePix(180));
        SetDefaultColor(SM_SCROLL, COLOR_BG, ui::kCanvas);
        GroupBegin(SM_ROWS, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0);
        GroupBorderSpace(12, 2, 12, 10); GroupSpace(0, 2);
        SetDefaultColor(SM_ROWS, COLOR_BG, ui::kCanvas);
        BuildRows();
        GroupEnd();
        GroupEnd();

        AddUserArea(SM_FOOTER, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(46));
        AttachUserArea(_footer, SM_FOOTER);

        GroupEnd();
        return true;
    }
    Bool InitValues() override
    {
        Fill(); SetInt32(SM_TEMPLATE, _template);
        const Bool hasCustomGroupName = _libraryEditing || !_value.autoName;
        _initialGroupZh = hasCustomGroupName ? _value.label : String();
        _initialGroupEn = hasCustomGroupName ? _value.labelEn : String();
        SetString(SM_GROUP_ZH, _initialGroupZh);
        SetString(SM_GROUP_EN, _initialGroupEn);
        if (!_initialized)
        {
            Read();
            _initialSlot = EncodeSlot(_value);
            _initialLibrary = _settings.submenuLibrary;
            _initialized = true;
        }
        RefreshChrome();
        SetTimer(100);
        return true;
    }
    Bool AskClose() override
    {
        if (IsFinishing()) return false;
        if (!ChildrenFinished()) return true;
        if (!HasUnsavedEdits()) { ShutdownChildren(); PrepareClose(); return false; }
        _pickerOpen = true;
        UnsavedDialog question(_settings.language, true);
        question.Open(DLG_TYPE::MODAL, 0, -1, -1, 560, 155);
        _pickerOpen = false;
        if (question.Choice() == kCancelClose) return true;
        if (question.Choice() == kSaveClose)
        {
            if (!PrepareForConfirm()) return true;
            return !Finish(true);
        }
        ShutdownChildren(); PrepareClose(); return false;
    }
    void Timer(const BaseContainer&) override
    {
        if (_pickerOpen) return;
        _strip.ClearStaleHover();
        _footer.ClearStaleHover();
        if (_dropRow != -2) return;
        const Int32 row = HoveredRow(*this, SM_ROW_GROUP, Count(), SM_SCROLL);
        if (row != _hover) { ColorRow(_hover, false); _hover = row; ColorRow(_hover, true); }
    }
    Int32 Message(const BaseContainer& msg, BaseContainer& result) override
    {
        TrackOwnWindowHandle();
        if (msg.GetId() == BFM_DRAGRECEIVE && _initialized)
        {
            if (msg.GetInt32(BFM_DRAG_ESC) || msg.GetInt32(BFM_DRAG_LOST))
            {
                SetDropRowHighlight(-2);
                return AsyncDialog::Message(msg, result);
            }
            if (CheckDropArea(SM_SCROLL, msg, true, true))
            {
                DroppedCommand dropped;
                if (ExtractDraggedCommand(*this, msg, dropped))
                {
                    Int32 targetRow = -1;
                    for (Int32 i = 0; i < Count(); ++i)
                    {
                        if (CheckDropArea(SM_ROW_GROUP + i, msg, true, true)) { targetRow = i; break; }
                    }
                    if (targetRow == -1 && Count() >= kMaxSubmenuButtons)
                    {
                        SetDropRowHighlight(-2);
                        SetStatus(T("二级菜单子项已达上限（最多 128 项）。", "Submenu item limit reached (max 128)."));
                        return SetDragDestination(MOUSE_FORBIDDEN);
                    }
                    SetDropRowHighlight(targetRow);
                    const Int32 cursor = targetRow >= 0 ? MOUSE_COPY : MOUSE_INSERTCOPY;
                    if (msg.GetInt32(BFM_DRAG_FINISHED))
                    {
                        SetDropRowHighlight(-2);
                        Read();
                        if (targetRow >= 0 && targetRow < Count())
                        {
                            ApplyDroppedCommandToSlot(_value.children[targetRow], dropped);
                            Refresh(targetRow, true);
                            SetStatus(T("已替换子项为：", "Replaced item with: ") + ActionName(dropped.commandId, _settings.language));
                        }
                        else if (Count() < kMaxSubmenuButtons)
                        {
                            Slot fresh;
                            ApplyDroppedCommandToSlot(fresh, dropped);
                            _value.children.push_back(std::move(fresh));
                            _keys.push_back(_nextKey++);
                            Rebuild();
                            SetStatus(T("已添加子项：", "Added item: ") + ActionName(dropped.commandId, _settings.language));
                        }
                        SetDragDestination(cursor);
                        return 1;
                    }
                    return SetDragDestination(cursor);
                }
            }
            else if (_dropRow != -2)
            {
                SetDropRowHighlight(-2);
            }
        }
        return AsyncDialog::Message(msg, result);
    }
    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (id == IDC_CANCEL || id == IDC_OK) HandleAction(id);
        else if (id >= SM_REMOVE && id < SM_REMOVE + Count())
        {
            Read(); _value.children.erase(_value.children.begin() + id - SM_REMOVE); _keys.erase(_keys.begin() + id - SM_REMOVE); Rebuild();
        }
        else if ((id >= SM_UP && id < SM_UP + Count()) || (id >= SM_DOWN && id < SM_DOWN + Count()))
        {
            Read(); const Int32 i = id - (id < SM_DOWN ? SM_UP : SM_DOWN), j = i + (id < SM_DOWN ? -1 : 1);
            MoveListItem(_value.children, i, j - i); MoveListItem(_keys, i, j - i); Rebuild();
        }
        else if (id >= SM_PRESET && id < SM_PRESET + Count())
        {
            Read(); const Int32 i = id - SM_PRESET; const Slot before = _value.children[i]; const Int32 key = _keys[i]; FunctionPicker picker; FunctionChoice choice;
            _pickerOpen = true; const Bool selected = picker.Open(*this, _settings, false, before.action, choice); _pickerOpen = false;
            if (!selected) return true;
            if (choice.action == kCopyButtonFunction)
            {
                if (g_buttonClipboard) { g_buttonClipboard->Copy(before); SetStatus(T("功能已复制。", "Function copied.")); }
            }
            else if (choice.action == kPasteButtonFunction)
            {
                if (g_buttonClipboard && g_buttonClipboard->CanPaste(false, [](Int32 action) { return IsSubmenu(action); }))
                {
                    g_buttonClipboard->Paste(_value.children[i]); Refresh(i, true);
                    SetStatus(T("功能已粘贴，确定后返回上一级保存。", "Function pasted. Confirm, then save in the parent window."));
                }
            }
            else if (choice.action == kSearchCommands)
                OpenChild(std::unique_ptr<CommandSearchDialog>(new CommandSearchDialog(_settings.language)), 1040, 640,
                    [this, key, before](CommandSearchDialog& dialog) { return ApplyChoice(key, before, {dialog.Value(), -1, 0}); });
            else if (choice.action == kEnterCommandId)
                OpenChild(std::unique_ptr<CommandIdDialog>(new CommandIdDialog(before.action, before.subId, _settings.language)), 540, 230,
                    [this, key, before](CommandIdDialog& dialog) { return ApplyChoice(key, before, {dialog.Action(), -1, dialog.SubId()}); });
            else ApplyChoice(key, before, choice);
        }
        else if (id >= SM_AUTO && id < SM_AUTO + Count())
        {
            Slot& s = _value.children[id - SM_AUTO]; s.autoName = true; s.label = String(); s.labelEn = String(); Refresh(id - SM_AUTO, true);
        }
        else if ((id >= SM_ZH && id < SM_ZH + Count()) || (id >= SM_EN && id < SM_EN + Count()))
        {
            ReadNames(id - (id < SM_EN ? SM_ZH : SM_EN));
        }
        else if (id >= SM_STYLE && id < SM_STYLE + Count())
        {
            Read(); const Int32 key = _keys[id - SM_STYLE]; const Slot before = _value.children[id - SM_STYLE];
            const ButtonStyle initial = before.overrideStyle ? before.style : _settings.style;
            OpenChild(std::unique_ptr<ButtonStyleDialog>(new ButtonStyleDialog(initial, _settings.style, true, !before.overrideStyle,
                _settings.language, T("按钮样式 · ", "Button Style · ") + SlotName(before, _settings.language))), 560, 610,
                [this, key, before, initial](ButtonStyleDialog& dialog)
            {
                Read(); const Int32 target = ChildIndex(key);
                if (target < 0) return EditorConflict(_settings.language);
                Slot& slot = _value.children[target];
                if (slot.overrideStyle != before.overrideStyle || EncodeStyle(slot.style) != EncodeStyle(before.style)) return EditorConflict(_settings.language);
                if (dialog.Custom() != before.overrideStyle || EncodeStyle(dialog.Value()) != EncodeStyle(initial))
                {
                    ButtonStyle changed = slot.overrideStyle ? slot.style : _settings.style;
                    ApplyStyleChanges(initial, dialog.Value(), changed); slot.style = changed; slot.overrideStyle = dialog.Custom(); Refresh(target, false);
                }
                return true;
            });
        }
        return true;
    }
};

inline Bool EditSavedSubmenu(AsyncDialog& owner, const Settings& settings, const Slot& source, std::function<Bool(const Slot&)> accept)
{
    return owner.OpenChild(std::unique_ptr<SubmenuDialog>(new SubmenuDialog(source, settings, 0, 0, true)), 1150, 720,
        [accept](SubmenuDialog& dialog) { return accept(dialog.Value()); });
}
}
#endif
