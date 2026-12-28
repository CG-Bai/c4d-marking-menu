// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_SETTINGS_DIALOG_H
#define MARKING_SETTINGS_DIALOG_H
#include "settings_model.h"
#include "style_dialog.h"
#include "submenu_dialog.h"
#include "trigger_dialog.h"
#include "primary_preset_dialog.h"
#include "configuration_file.h"
#include "row_hover.h"
#include "menu_edit_buffer.h"
#include "function_picker.h"
#include "library_dialog.h"
#include "name_fields.h"
#include "modern_ui.h"
#include "live_preview_area.h"
#include "update_checker.h"
#if defined(_WIN32)
#include <shellapi.h>
#pragma comment(lib, "shell32.lib")
#endif

namespace marking
{
enum Gadget
{
    UI_FRAME = 10, UI_TOP_BAR, UI_CONTENT_AREA, UI_BOTTOM_BAR,
    UI_MENU_SPLIT, UI_WIN_PANEL, UI_WIN_SIDEBAR, UI_LEFT_PANEL, UI_SIDEBAR,
    UI_PREVIEW_PANEL, UI_PREVIEW_HEADER, UI_PREVIEW_SCROLL, UI_PREVIEW_AREA, UI_PREVIEW_TIP,
    UI_RIGHT_PANEL, UI_MENU_RIGHT, UI_TOOLBAR, UI_PAGE, UI_ROWS, UI_HEADER_ROW, UI_DROP_ADD_ROW, UI_DROP_ADD_TEXT,
    UI_GEN_SCROLL, UI_GEN_CONTAINER, UI_GEN_TOP_AREA, UI_GEN_PARAMS_WRAP, UI_GEN_PARAMS_GRID,
    UI_GEN_PARAM_CARD_0, UI_GEN_PARAM_CARD_1, UI_GEN_PARAM_CARD_2, UI_GEN_PARAM_CARD_3,
    UI_GEN_BOTTOM_AREA,
    UI_PRESETS_SCROLL, UI_PRESETS_AREA,
    UI_DEADZONE = 120, UI_RADIUS, UI_DELAY, UI_TRANSPARENCY,
    UI_ROW_GROUP = 5000,
    UI_PRESET = 10000, UI_LABEL = 10200, UI_LABEL_EN = 10400, UI_AUTO = 10600, UI_REMOVE = 10800,
    UI_STYLE = 11000, UI_SUBMENU = 11200, UI_UP = 11400, UI_DOWN = 11600
};

class SettingsDialog : public AsyncDialog
{
    static constexpr Int32 kTabMenu = 0;
    static constexpr Int32 kTabGeneral = 1;
    static constexpr Int32 kTabPresets = 2;

    Settings _draft;
    MenuEditBuffer _editing;
    EditorSnapshot _snapshot;
    std::vector<ModeRow> _rows;
    std::vector<SlotNameFields> _names;
    Int32 _profile = 0, _previewMode = kObjectMode, _hover = -1, _dropRow = -2, _selectedRow = -1;
    Int32 _activeTab = kTabMenu, _activeWindow = kWinViewport;
    Bool _pickerOpen = false, _ready = false, _lastPreviewActive = false;
    Bool _previewDragActive = false, _previewDragError = false;
    Bool _splitWeightsInit = false;
    BaseContainer _splitWeights;
    PreviewTarget _selectedPreviewTarget;
    String _statusText, _previewDragTip;

    ui::TopNavBarArea _topBar;
    ui::WindowSidebarArea _windowSidebar;
    ui::ShortcutSidebarArea _sidebar;
    ui::PreviewHeaderArea _previewHeader;
    ui::LivePreviewArea _previewArea;
    ui::PreviewTipArea _previewTip;
    ui::MenuToolbarArea _toolbar;
    ui::GeneralTopArea _generalTop;
    ui::GeneralBottomArea _generalBottom;
    ui::PresetLibraryArea _presetsArea;
    ui::BottomStatusBarArea _bottomBar;
    uint64_t _lastUpdateUiRevision = 0;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _draft.language); }
    String MixedText() const { return T("— 多个值 —", "— Multiple Values —"); }
    Int32 RowCount() const { return static_cast<Int32>(_rows.size()); }
    Int32 SetCount() const { return static_cast<Int32>(_draft.shortcutSets.size()); }
    Bool HasActiveSet() const
    {
        return _profile >= 0 && _profile < SetCount() &&
            SingleWindowBit(_draft.shortcutSets[_profile].windowMask) == _activeWindow;
    }
    void ClampProfile()
    {
        EnsureShortcutSets(_draft);
        if ((_draft.addedWindowsMask & _activeWindow) == 0)
        {
            _activeWindow = kWinViewport;
            for (Int32 i = 0; i < kTriggerWindowCount; ++i)
                if (_draft.addedWindowsMask & kTriggerWindowDefs[i].bit) { _activeWindow = kTriggerWindowDefs[i].bit; break; }
        }
        if (HasActiveSet()) return;
        _profile = -1;
        for (Int32 i = 0; i < SetCount(); ++i)
        {
            if (SingleWindowBit(_draft.shortcutSets[i].windowMask) == _activeWindow)
            {
                _profile = i;
                return;
            }
        }
    }
    const Vector& RowBaseColor(Int32 i) const { return (i & 1) ? ui::kRowAlt : ui::kRowNormal; }

    const Slot& Row(Int32 i) const
    {
        if (!_editing.selected) if (const Slot* slot = _editing.Find(_profile, _rows[i], _previewMode)) return *slot;
        return _editing.Representative(_profile, _rows[i]);
    }
    template<class Equal> Bool Mixed(Int32 i, Equal equal) const { return _editing.Mixed(_profile, _rows[i], equal); }
    template<class Patch> void PatchRow(Int32 i, Patch patch) { _editing.Apply(_profile, _rows[i], patch); }

    Bool ApplyChoice(const CapturedMenuTarget<Slot>& target, const FunctionChoice& choice)
    {
        ReadRows();
        if (!target.Valid(_editing, [](const Slot& first, const Slot& current) { return first.action == current.action && first.subId == current.subId; }))
            return EditorConflict(_draft.language);
        if (choice.library >= 0 && choice.library < static_cast<Int32>(_draft.submenuLibrary.size()))
        {
            const Slot saved = _draft.submenuLibrary[choice.library];
            target.Apply(_editing, [&](Slot& slot) { const Int32 uid = slot.uid; slot = saved; slot.uid = uid; });
        }
        else target.Apply(_editing, [&](Slot& slot)
        {
            slot.action = choice.action == kCustom ? Max(0, slot.action) : choice.action;
            slot.subId = Max(0, choice.subId);
            if (NativePreset(choice.action)) { slot.children = PresetButtons(choice.action); slot.columns = PresetColumns(static_cast<Int32>(slot.children.size())); }
            else if (!IsSubmenu(slot.action)) slot.children.clear();
            slot.autoName = true; slot.label = String(); slot.labelEn = String();
        });
        RebuildRows(); RefreshChrome(); return true;
    }

    Bool MixedChildren(Int32 i) const
    {
        return Mixed(i, [](const Slot& a, const Slot& b)
        {
            if (a.columns != b.columns || a.children.size() != b.children.size()) return false;
            for (size_t n = 0; n < a.children.size(); ++n) if (EncodeSlot(a.children[n]) != EncodeSlot(b.children[n])) return false;
            return true;
        });
    }
    void ColorRowEffective(Int32 i)
    {
        if (i < 0 || i >= RowCount()) return;
        if (i == _dropRow)
            RowBackground(*this, UI_ROW_GROUP + i, true, RowBaseColor(i), ui::kDropHighlight);
        else if (i == _selectedRow)
            RowBackground(*this, UI_ROW_GROUP + i, true, RowBaseColor(i), ui::kRowSelected);
        else if (i == _hover)
            RowBackground(*this, UI_ROW_GROUP + i, true, RowBaseColor(i), ui::kRowHover);
        else
            RowBackground(*this, UI_ROW_GROUP + i, false, RowBaseColor(i), ui::kRowHover);
    }
    Int32 FindRowForPreviewTarget(const PreviewTarget& target) const
    {
        if (target.kind == PreviewTargetKind::Radial)
        {
            for (Int32 i = 0; i < RowCount(); ++i)
                if (_rows[i].radial == target.index) return i;
        }
        else if (target.kind == PreviewTargetKind::Lower)
        {
            for (Int32 i = 0; i < RowCount(); ++i)
                if (_rows[i].radial < 0 && _rows[i].uid == target.uid) return i;
        }
        return -1;
    }
    void ScrollRowIntoView(Int32 row)
    {
        if (!_ready || _activeTab != kTabMenu || row < 0 || row >= RowCount()) return;
        Int32 rx = 0, ry = 0, rw = 0, rh = 0;
        Int32 cx = 0, cy = 0, cw = 0, ch = 0;
        Int32 vx1 = 0, vy1 = 0, vx2 = 0, vy2 = 0;
        if (!GetItemDim(UI_ROW_GROUP + row, &rx, &ry, &rw, &rh) ||
            !GetItemDim(UI_ROWS, &cx, &cy, &cw, &ch) ||
            !GetVisibleArea(UI_PAGE, &vx1, &vy1, &vx2, &vy2))
            return;
        const Int32 top = ry - cy;
        const Int32 bottom = top + rh;
        const Int32 viewH = Max(40, vy2 - vy1);
        if (top < vy1)
            SetVisibleArea(UI_PAGE, vx1, Max(0, top - 8), vx2, Max(0, top - 8) + viewH);
        else if (bottom > vy2)
            SetVisibleArea(UI_PAGE, vx1, Max(0, bottom + 8 - viewH), vx2, bottom + 8);
    }
    void SelectPreviewTarget(const PreviewTarget& target, Bool scroll = true)
    {
        const Int32 prevRow = _selectedRow;
        if (target.kind == PreviewTargetKind::Radial || target.kind == PreviewTargetKind::Lower)
            _selectedPreviewTarget = target;
        else
            _selectedPreviewTarget = PreviewTarget{};
        _previewArea.SetSelectedTarget(_selectedPreviewTarget);
        _selectedRow = (_activeTab == kTabMenu) ? FindRowForPreviewTarget(_selectedPreviewTarget) : -1;
        if (_activeTab == kTabMenu)
        {
            if (prevRow >= 0 && prevRow < RowCount() && prevRow != _selectedRow) ColorRowEffective(prevRow);
            if (_selectedRow >= 0 && _selectedRow < RowCount())
            {
                ColorRowEffective(_selectedRow);
                if (scroll) ScrollRowIntoView(_selectedRow);
            }
        }
    }
    void SetDropRowHighlight(Int32 nextDropRow)
    {
        if (nextDropRow == _dropRow) return;
        const Int32 prev = _dropRow;
        _dropRow = nextDropRow;
        if (prev >= 0 && prev < RowCount())
            ColorRowEffective(prev);
        else if (prev == -1)
            RowBackground(*this, UI_DROP_ADD_ROW, false, ui::kSurface, ui::kDropHighlight);

        if (_dropRow >= 0 && _dropRow < RowCount())
            ColorRowEffective(_dropRow);
        else if (_dropRow == -1)
            RowBackground(*this, UI_DROP_ADD_ROW, true, ui::kSurface, ui::kDropHighlight);
    }
    void UpdateHover()
    {
        if (_activeTab != kTabMenu || _dropRow != -2) { _hover = -1; return; }
        const Int32 row = HoveredRow(*this, UI_ROW_GROUP, RowCount(), UI_PAGE);
        if (row != _hover)
        {
            const Int32 prev = _hover;
            _hover = row;
            ColorRowEffective(prev);
            ColorRowEffective(_hover);
        }
    }
    Bool ValidDraft(const Settings& settings) const
    {
        if (settings.shortcutSets.empty() || settings.shortcutSets.size() > kMaxShortcutSets) return false;
        for (const auto& set : settings.shortcutSets)
            for (Int32 m = 0; m < kModeCount; ++m)
                if (!ValidProfileSlots(set.modes[m])) return false;
        for (const auto& menu : settings.submenuLibrary) if (!ValidSlot(menu)) return false;
        for (const auto& preset : settings.primaryLibrary)
        {
            for (const auto& slot : preset.slots) if (!ValidSlot(slot)) return false;
            for (const auto& slot : preset.extras) if (!ValidSlot(slot)) return false;
        }
        return true;
    }

    String SelectedNames() const
    {
        if (_editing.selected == kEveryModeMask) return ModeName(kAllModes, _draft.language);
        String names;
        for (Int32 m = 0; m < kModeCount; ++m) if (_editing.Selected(m))
        {
            if (names.IsPopulated()) names += String(" / ");
            names += ModeName(m, _draft.language);
        }
        return names;
    }

    void Status(const String& text)
    {
        _statusText = text;
        RefreshBottomBar();
    }

    void EditingStatus()
    {
        ClampProfile();
        const String winName = WindowScopeText(_activeWindow, _draft.language);
        if (!HasActiveSet())
        {
            Status(winName + T(" · 暂无快捷键组合，请在左侧点「+ 新增」创建。", " · No shortcut sets. Click '+ Add' on the left to create one."));
            return;
        }
        Status((_editing.selected ? T("正在编辑：", "Editing: ") + SelectedNames() :
            T("未勾选编辑模式（只读预览）：", "No edit modes selected (Preview only): ") + ModeName(_previewMode, _draft.language)) +
            String("  ·  ") + winName + String(" · ") + ShortcutSetName(_draft.shortcutSets[_profile], _draft.language));
    }

    String CurrentUpdateVersionString() const
    {
        if (!g_updateManager) return String();
        const UpdateSnapshot snap = g_updateManager->Snapshot();
        if (snap.state == UpdateState::UpdateAvailable && !snap.release.version.empty())
            return String(snap.release.version.c_str());
        return String();
    }

    String CurrentUpdateStatusText(Bool& outChecking, Bool& outAvailable) const
    {
        outChecking = false;
        outAvailable = false;
        if (!g_updateManager) return String();
        const UpdateSnapshot snap = g_updateManager->Snapshot();
        switch (snap.state)
        {
            case UpdateState::Checking:
                outChecking = true;
                return T("正在连接 GitHub 检查最新版本…", "Checking GitHub Releases for updates…");
            case UpdateState::UpdateAvailable:
                outAvailable = true;
                return T("发现新版本 v", "New version available: v") + String(snap.release.version.c_str()) +
                    T("（当前 v", " (current v") + String(kPluginVersion) + String(")");
            case UpdateState::UpToDate:
                return T("当前已是最新版本 (v", "You are up to date (v") + String(kPluginVersion) + String(")");
            case UpdateState::Failed:
                return T("检查失败（请确认网络连接后重试）", "Update check failed (check network connection)");
            default:
                return String();
        }
    }

    void RefreshBottomBar()
    {
        const Bool dirty = _snapshot.initialized && _snapshot.Changed(_draft, _editing);
        _bottomBar.Sync(_statusText, _draft.language, dirty, CurrentUpdateVersionString());
        if (_ready) _bottomBar.Redraw();
    }

    void RefreshPreviewTip()
    {
        if (_previewDragActive)
            _previewTip.Sync(_previewDragTip, true, _previewDragError);
        else
            _previewTip.Sync(T("拖动按钮可排序 · 右键操作 · Shift+F12 可拖入命令",
                "Drag to reorder · Right-click menu · Drop from Shift+F12"), false, false);
        if (_ready) _previewTip.Redraw();
    }

    void RefreshPreview()
    {
        ClampProfile();
        if (_editing.selected && !_editing.Selected(_previewMode)) _previewMode = _editing.FirstMode();
        _previewHeader.Sync(_previewMode, _draft.language, g_previewActive);
        const Bool canAddLower = HasActiveSet() && _editing.CanAdd(_profile, kMaxExtraButtons);
        const Bool heightChanged = _previewArea.Sync(_draft, _editing, HasActiveSet() ? _profile : -1, _previewMode, canAddLower);
        RefreshPreviewTip();
        if (_ready)
        {
            _previewHeader.Redraw();
            if (heightChanged) LayoutChanged(UI_PREVIEW_SCROLL);
            _previewArea.Redraw();
        }
    }

    void RefreshChrome()
    {
        ClampProfile();
        if (_editing.selected && !_editing.Selected(_previewMode)) _previewMode = _editing.FirstMode();
        const Int32 totalPresets = static_cast<Int32>(_draft.primaryLibrary.size() + _draft.submenuLibrary.size());
        _topBar.Sync(_activeTab, _draft.language, _draft.enabled, totalPresets);
        _windowSidebar.Sync(_draft, _activeWindow);
        _sidebar.Sync(_draft, _editing, _activeWindow, HasActiveSet() ? _profile : -1, _previewMode);
        RefreshPreview();
        if (_ready) { _topBar.Redraw(); _windowSidebar.Redraw(); _sidebar.Redraw(); }

        if (_activeTab == kTabMenu)
        {
            const Bool hasSet = HasActiveSet();
            _toolbar.Sync(_editing.selected, _previewMode, _draft.language,
                static_cast<Int32>(_draft.primaryLibrary.size()),
                hasSet && _editing.MissingRadialMask(_profile) != 0,
                hasSet && _editing.CanAdd(_profile, kMaxExtraButtons), g_previewActive,
                hasSet ? _editing.LowerColumns(_profile, _previewMode) : 1);
            if (_ready) _toolbar.Redraw();
        }
        else if (_activeTab == kTabGeneral)
        {
            Bool checking = false, available = false;
            const String updStatus = CurrentUpdateStatusText(checking, available);
            _generalTop.Sync(_draft, updStatus, checking, available);
            _generalBottom.Sync(_draft.language);
            if (_ready) { _generalTop.Redraw(); _generalBottom.Redraw(); }
        }
        else if (_activeTab == kTabPresets)
        {
            _presetsArea.Sync(_draft, _editing.selected != 0);
            if (_ready)
            {
                _presetsArea.Redraw();
                LayoutChanged(UI_PRESETS_SCROLL);
            }
        }
        RefreshBottomBar();
    }

    void ReadNames(Int32 i)
    {
        if (_activeTab != kTabMenu || !HasActiveSet() || i < 0 || i >= static_cast<Int32>(_names.size())) return;
        String zh, en; if (!GetString(UI_LABEL + i, zh) || !GetString(UI_LABEL_EN + i, en)) return;
        const Bool changeZh = zh != _names[i].zh, changeEn = en != _names[i].en;
        if (changeZh || changeEn)
        {
            PatchRow(i, [&](Slot& slot)
            {
                if (changeZh) slot.label = zh;
                if (changeEn) slot.labelEn = en;
                slot.autoName = false;
            });
        }
        _names[i].zh = zh; _names[i].en = en;
    }
    void ReadRows()
    {
        if (_activeTab == kTabMenu)
            for (Int32 i = 0; i < RowCount(); ++i) ReadNames(i);
        else if (_activeTab == kTabGeneral)
            ReadGeneralNumbers();
    }
    void ReadGeneralNumbers()
    {
        if (_activeTab != kTabGeneral) return;
        Int32 v = 0;
        if (GetInt32(UI_DEADZONE, v)) _draft.deadZone = ClampValue(v, 12, 80);
        if (GetInt32(UI_RADIUS, v)) _draft.radius = ClampValue(v, 70, 240);
        if (GetInt32(UI_DELAY, v)) _draft.delay = ClampValue(v, 0, 600);
        if (GetInt32(UI_TRANSPARENCY, v)) _draft.transparency = ClampValue(v, 0, 100);
    }
    void FillGeneralNumbers()
    {
        if (_activeTab != kTabGeneral) return;
        SetInt32(UI_DEADZONE, _draft.deadZone, 12, 80);
        SetInt32(UI_RADIUS, _draft.radius, 70, 240);
        SetInt32(UI_DELAY, _draft.delay, 0, 600);
        SetInt32(UI_TRANSPARENCY, _draft.transparency, 0, 100);
    }

    Bool AppliedDraft(Settings& settings)
    {
        _editing.BuildApplied(_draft, settings);
        if (!ValidDraft(settings))
        {
            Status(T("配置含无效按钮，请修改后再保存或导出。", "Invalid buttons found. Fix them before saving or exporting."));
            return false;
        }
        return true;
    }

    Bool CommitDraft()
    {
        ReadRows();
        if (g_settings)
        {
            _draft.lastUpdateCheckEpoch = g_settings->lastUpdateCheckEpoch;
            _draft.skippedUpdateVersion = g_settings->skippedUpdateVersion;
        }
        Settings applied; if (!AppliedDraft(applied)) return false;
        if (!SaveSettings(applied))
        {
            Status(T("保存失败，请检查 C4D 偏好设置。", "Save failed. Check Cinema 4D preferences."));
            return false;
        }
        _draft = applied; *g_settings = _draft; _snapshot.Capture(_draft, _editing);
        Status(HasChildren(true) ? T("设置页已保存并写入磁盘；子窗口中的修改请先确定，再次保存。",
            "Settings saved to disk. Confirm pending child edits, then save again.") :
            T("全部快捷键组合、模式菜单与预设库已保存并写入磁盘。", "All shortcut sets, mode menus, and preset libraries saved to disk."));
        return true;
    }

    void FillRow(Int32 i)
    {
        const Slot& slot = Row(i);
        const Bool functions = Mixed(i, [](const Slot& a, const Slot& b) { return a.action == b.action && a.subId == b.subId; });
        SetString(UI_PRESET + i, functions ? T("多个不同功能 ▾", "Multiple Functions ▾") : FunctionCaption(slot.action, _draft.language, slot.subId));
        SlotNameFields names; names.Fill(slot);
        if (Mixed(i, [](const Slot& a, const Slot& b) { SlotNameFields x, y; x.Fill(a); y.Fill(b); return x.zh == y.zh; })) names.zh = MixedText();
        if (Mixed(i, [](const Slot& a, const Slot& b) { SlotNameFields x, y; x.Fill(a); y.Fill(b); return x.en == y.en; })) names.en = MixedText();
        _names[i] = names; SetString(UI_LABEL + i, names.zh); SetString(UI_LABEL_EN + i, names.en);
        const Bool styles = Mixed(i, [](const Slot& a, const Slot& b) { return a.overrideStyle == b.overrideStyle && (!a.overrideStyle || EncodeStyle(a.style) == EncodeStyle(b.style)); });
        SetString(UI_STYLE + i, styles ? T("多个值", "Mixed") : (slot.overrideStyle ? T("自定义", "Custom") : T("默认", "Default")));
        const Bool submenuMixed = functions || MixedChildren(i);
        SetString(UI_SUBMENU + i, submenuMixed ? T("内容不同", "Mixed Items") : T("编辑 ", "Edit ") + String::IntToString(static_cast<Int32>(slot.children.size())));
        const Bool editable = _editing.selected != 0;
        Enable(UI_PRESET + i, editable); Enable(UI_LABEL + i, editable); Enable(UI_LABEL_EN + i, editable);
        Enable(UI_AUTO + i, editable); Enable(UI_STYLE + i, editable);
        Enable(UI_SUBMENU + i, editable && !functions && IsSubmenu(slot.action));
        Enable(UI_UP + i, _editing.CanMove(_profile, _rows[i], -1)); Enable(UI_DOWN + i, _editing.CanMove(_profile, _rows[i], 1));
        Enable(UI_REMOVE + i, editable);
    }

    void FillRows()
    {
        if (_activeTab != kTabMenu) return;
        ClampProfile();
        if (!HasActiveSet()) { _names.clear(); return; }
        _names.resize(RowCount());
        for (Int32 i = 0; i < RowCount(); ++i) FillRow(i);
    }

    String RowTitle(Int32 i) const
    {
        String name;
        if (_rows[i].radial >= 0)
        {
            name = DirectionName(_rows[i].radial, _draft.language);
        }
        else
        {
            Int32 lowerIndex = 1;
            for (Int32 k = 0; k < i; ++k) if (_rows[k].radial < 0) ++lowerIndex;
            name = T("下方 ", "Lower ") + String::IntToString(lowerIndex);
        }
        const Int32 present = _editing.Present(_profile, _rows[i]);
        if (_editing.selected && present != _editing.selected)
        {
            name += String(" · "); const Char* zh[] = {"点", "边", "面", "对象"}; const Char* en[] = {"P", "E", "Poly", "Obj"}; Bool first = true;
            for (Int32 m = 0; m < kModeCount; ++m) if (present & (1 << m)) { if (!first) name += String("/"); name += T(zh[m], en[m]); first = false; }
        }
        return name;
    }

    void BuildRows()
    {
        ClampProfile();
        if (!HasActiveSet())
        {
            _rows.clear();
            BeginHoverRow(*this, UI_DROP_ADD_ROW, 1, ui::kSurface);
            AddStaticText(UI_DROP_ADD_TEXT, BFH_SCALEFIT | BFV_CENTER, 0, 0,
                T("当前窗口暂无快捷键组合，请先在左侧「快捷键组合」栏点击「+ 新增」创建",
                  "No shortcut sets for this window. Click '+ Add' in Shortcut Sets on the left."), 0);
            GroupEnd();
            return;
        }
        const Int32 targets = _editing.selected;
        if (!targets) _editing.selected = 1 << _previewMode;
        _rows = _editing.Rows(_profile); _editing.selected = targets;
        const String headers[] = {T("方向 / 按钮", "Direction / Button"), T("功能", "Function"), T("中文名称", "Chinese Name"), T("英文名称", "English Name"), T("名称", "Name"), T("样式", "Style"), T("二级菜单", "Submenu"), T("上移", "Up"), T("下移", "Down"), T("移除", "Remove")};
        const BaseContainer columns = SharedColumns({-116, 1, 1, 1, -48, -62, -78, -30, -30, -56});
        GroupBegin(UI_HEADER_ROW, BFH_SCALEFIT | BFV_TOP, 10, 1, String(), 0);
        GroupSpace(4, 0); GroupBorderSpace(6, 5, 6, 5);
        SetDefaultColor(UI_HEADER_ROW, COLOR_BG, ui::kSurface);
        for (const auto& header : headers) AddStaticText(0, BFH_SCALEFIT, 0, 0, header, BORDER_WITH_TITLE_BOLD);
        GroupEnd(); GroupWeightsLoad(UI_HEADER_ROW, columns);

        for (Int32 i = 0; i < RowCount(); ++i)
        {
            BeginHoverRow(*this, UI_ROW_GROUP + i, 10, RowBaseColor(i));
            AddStaticText(0, BFH_SCALEFIT | BFV_CENTER, 0, 0, RowTitle(i), 0);
            AddButton(UI_PRESET + i, BFH_SCALEFIT, 120, 0, String());
            AddEditText(UI_LABEL + i, BFH_SCALEFIT, 96);
            AddEditText(UI_LABEL_EN + i, BFH_SCALEFIT, 106);
            AddButton(UI_AUTO + i, BFH_SCALEFIT, 40, 0, T("自动", "Auto"));
            AddButton(UI_STYLE + i, BFH_SCALEFIT, 54, 0, String());
            AddButton(UI_SUBMENU + i, BFH_SCALEFIT, 70, 0, String());
            AddButton(UI_UP + i, BFH_SCALEFIT, 26, 0, _rows[i].radial < 0 ? "↑"_s : "—"_s);
            AddButton(UI_DOWN + i, BFH_SCALEFIT, 26, 0, _rows[i].radial < 0 ? "↓"_s : "—"_s);
            AddButton(UI_REMOVE + i, BFH_SCALEFIT, 48, 0, T("移除", "Remove"));
            GroupEnd(); GroupWeightsLoad(UI_ROW_GROUP + i, columns);
        }

        BeginHoverRow(*this, UI_DROP_ADD_ROW, 1, ui::kSurface);
        AddStaticText(UI_DROP_ADD_TEXT, BFH_SCALEFIT | BFV_CENTER, 0, 0,
            T("+ 将命令管理器 (Shift+F12) 中的命令拖到任意行可修改，拖到此处可新增下方按钮",
              "+ Drag a command from Command Manager (Shift+F12) onto any row to replace, or here to add lower"), 0);
        GroupEnd();
    }

    void RebuildRows()
    {
        if (_activeTab != kTabMenu) { RefreshChrome(); return; }
        _hover = -1;
        _dropRow = -2;
        LayoutFlushGroup(UI_ROWS);
        BuildRows();
        LayoutChanged(UI_ROWS);
        FillRows();
        _selectedRow = FindRowForPreviewTarget(_selectedPreviewTarget);
        if (_selectedRow < 0 && _selectedPreviewTarget.valid())
        {
            _selectedPreviewTarget = PreviewTarget{};
            _previewArea.SetSelectedTarget(_selectedPreviewTarget);
        }
        else if (_selectedRow >= 0)
        {
            ColorRowEffective(_selectedRow);
        }
        RefreshChrome();
    }

    void BuildActiveTabContent()
    {
        if (_activeTab == kTabMenu)
        {
            GroupBegin(UI_MENU_RIGHT, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
            GroupSpace(0, 0); GroupBorderSpace(0, 0, 0, 0);
            SetDefaultColor(UI_MENU_RIGHT, COLOR_BG, ui::kCanvas);

            AddUserArea(UI_TOOLBAR, BFH_SCALEFIT | BFV_TOP, 0, SizePix(84));
            AttachUserArea(_toolbar, UI_TOOLBAR);

            ScrollGroupBegin(UI_PAGE, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT | SCROLLGROUP_HORIZ, 0, SizePix(220));
            SetDefaultColor(UI_PAGE, COLOR_BG, ui::kCanvas);
            GroupBegin(UI_ROWS, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0);
            GroupBorderSpace(8, 2, 8, 10); GroupSpace(0, 2);
            SetDefaultColor(UI_ROWS, COLOR_BG, ui::kCanvas);
            BuildRows();
            GroupEnd();
            GroupEnd();

            GroupEnd(); // UI_MENU_RIGHT
        }
        else if (_activeTab == kTabGeneral)
        {
            ScrollGroupBegin(UI_GEN_SCROLL, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT | SCROLLGROUP_HORIZ);
            SetDefaultColor(UI_GEN_SCROLL, COLOR_BG, ui::kCanvas);
            GroupBegin(UI_GEN_CONTAINER, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0);
            GroupBorderSpace(0, 0, 0, 16); GroupSpace(0, 0);
            SetDefaultColor(UI_GEN_CONTAINER, COLOR_BG, ui::kCanvas);

            Bool checking = false, available = false;
            const String updStatus = CurrentUpdateStatusText(checking, available);
            _generalTop.Sync(_draft, updStatus, checking, available);
            AddUserArea(UI_GEN_TOP_AREA, BFH_SCALEFIT | BFV_TOP, 0, SizePix(240));
            AttachUserArea(_generalTop, UI_GEN_TOP_AREA);

            // Responsive 2x2 manual number input cards inside the right column
            GroupBegin(UI_GEN_PARAMS_WRAP, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0);
            GroupBorderSpace(14, 4, 14, 8); GroupSpace(0, 0);
            SetDefaultColor(UI_GEN_PARAMS_WRAP, COLOR_BG, ui::kCanvas);

            GroupBegin(UI_GEN_PARAMS_GRID, BFH_SCALEFIT | BFV_TOP, 2, 2, String(), 0);
            GroupSpace(10, 10);
            SetDefaultColor(UI_GEN_PARAMS_GRID, COLOR_BG, ui::kCanvas);

            struct ParamDef { Int32 cardId; Int32 editId; String label; };
            const ParamDef params[4] = {
                {UI_GEN_PARAM_CARD_0, UI_DEADZONE, T("中心取消区 (12–80 px)", "Cancel Radius (12–80 px)")},
                {UI_GEN_PARAM_CARD_1, UI_RADIUS, T("菜单半径 (70–240 px)", "Menu Radius (70–240 px)")},
                {UI_GEN_PARAM_CARD_2, UI_DELAY, T("显示延迟 (0–600 ms)", "Display Delay (0–600 ms)")},
                {UI_GEN_PARAM_CARD_3, UI_TRANSPARENCY, T("背景透明度 (0–100 %)", "Background Transparency (0–100 %)")}
            };
            for (const auto& p : params)
            {
                GroupBegin(p.cardId, BFH_SCALEFIT | BFV_TOP, 2, 1, String(), ui::RoundedGroupFlag());
                GroupBorderSpace(12, 10, 12, 10); GroupSpace(10, 0);
                ui::StyleDarkCard(*this, p.cardId, ui::kCard);
                AddStaticText(0, BFH_SCALEFIT | BFV_CENTER, 0, 0, p.label, 0);
                AddEditNumberArrows(p.editId, BFH_RIGHT | BFV_CENTER, 82);
                GroupEnd();
            }
            GroupEnd(); // UI_GEN_PARAMS_GRID
            GroupEnd(); // UI_GEN_PARAMS_WRAP

            _generalBottom.Sync(_draft.language);
            AddUserArea(UI_GEN_BOTTOM_AREA, BFH_SCALEFIT | BFV_TOP, 0, SizePix(92));
            AttachUserArea(_generalBottom, UI_GEN_BOTTOM_AREA);

            GroupEnd(); // UI_GEN_CONTAINER
            GroupEnd(); // UI_GEN_SCROLL
        }
        else
        {
            ScrollGroupBegin(UI_PRESETS_SCROLL, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT | SCROLLGROUP_HORIZ);
            SetDefaultColor(UI_PRESETS_SCROLL, COLOR_BG, ui::kCanvas);
            _presetsArea.Sync(_draft, _editing.selected != 0);
            AddUserArea(UI_PRESETS_AREA, BFH_SCALEFIT | BFV_TOP);
            AttachUserArea(_presetsArea, UI_PRESETS_AREA);
            GroupEnd();
        }
    }

    void RebuildActiveTab()
    {
        _hover = -1;
        _dropRow = -2;
        _previewDragActive = false;
        LayoutFlushGroup(UI_CONTENT_AREA);
        BuildActiveTabContent();
        LayoutChanged(UI_CONTENT_AREA);
        if (_activeTab == kTabMenu)
        {
            FillRows();
            _selectedRow = FindRowForPreviewTarget(_selectedPreviewTarget);
            if (_selectedRow >= 0) ColorRowEffective(_selectedRow);
        }
        else if (_activeTab == kTabGeneral) FillGeneralNumbers();
        RefreshChrome();
    }

    void SwitchTab(Int32 nextTab)
    {
        if (nextTab == _activeTab) return;
        ReadRows();
        _activeTab = nextTab;
        RebuildActiveTab();
    }

    void SetLanguage(Int32 lang)
    {
        const Int32 clamped = ClampValue(lang, 0, 2);
        if (clamped == _draft.language) return;
        ReadRows();
        _draft.language = clamped;
        DialogLanguage(_draft.language);
        SetTitle(PluginVersionTitle(_draft.language));
        RebuildActiveTab();
        EditingStatus();
    }

    std::vector<TriggerBinding> OtherTriggersInWindow(Int32 windowBit, Int32 excludeIndex) const
    {
        const Int32 targetWin = SingleWindowBit(windowBit);
        std::vector<TriggerBinding> list;
        for (Int32 i = 0; i < SetCount(); ++i)
            if (i != excludeIndex && SingleWindowBit(_draft.shortcutSets[i].windowMask) == targetWin)
                list.push_back(NormalizeTrigger(_draft.shortcutSets[i].trigger));
        return list;
    }

    void AppendBlankSetForWindow(Int32 windowBit, const TriggerBinding& trig, const String& nameZh = String(), const String& nameEn = String(), const Vector* accent = nullptr)
    {
        const Int32 newIndex = _editing.AddBank();
        for (Int32 m = 0; m < kModeCount; ++m)
        {
            Profile& p = _editing.MenuAt(newIndex, m);
            p = Profile();
            p.enabled = true;
            p.radialMask = 0;
            p.lowerColumns = 1;
            p.extras.clear();
        }
        ShortcutSet created = MakeBlankWindowShortcutSet(windowBit, _editing.SetUidAt(newIndex), SetCount(), trig);
        created.nameZh = nameZh;
        created.nameEn = nameEn;
        if (accent) created.accent = UiColor(*accent);
        _draft.shortcutSets.push_back(std::move(created));
    }

    void OpenAddWindowPopup()
    {
        BaseContainer menu;
        Int32 available = 0;
        for (Int32 i = 0; i < kTriggerWindowCount; ++i)
        {
            const Int32 bit = kTriggerWindowDefs[i].bit;
            if (_draft.addedWindowsMask & bit) continue;
            menu.SetString(FIRST_POPUP_ID + i, T(kTriggerWindowDefs[i].zh, kTriggerWindowDefs[i].en));
            ++available;
        }
        if (available == 0)
        {
            Status(T("全部 16 个 Cinema 4D 窗口均已添加。", "All 16 Cinema 4D windows have already been added."));
            return;
        }
        _pickerOpen = true;
        const Int32 chosen = ShowPopupMenu(Get(), MOUSEPOS, MOUSEPOS, menu, POPUP_RIGHT);
        _pickerOpen = false;
        if (chosen < FIRST_POPUP_ID || chosen >= FIRST_POPUP_ID + kTriggerWindowCount) return;

        ReadRows();
        const Int32 bit = kTriggerWindowDefs[chosen - FIRST_POPUP_ID].bit;
        _draft.addedWindowsMask |= bit;
        _draft.windowMask |= bit;
        _activeWindow = bit;
        if (SetCount() < kMaxShortcutSets)
        {
            AppendBlankSetForWindow(bit, DefaultTriggerForIndex(0));
            _profile = SetCount() - 1;
        }
        else
        {
            _profile = -1;
        }
        _selectedPreviewTarget = PreviewTarget{};
        _previewArea.SetSelectedTarget(_selectedPreviewTarget);
        _selectedRow = -1;
        RebuildRows();
        Status(T("已添加窗口「", "Added window \"") + WindowScopeText(bit, _draft.language) +
            T("」并创建独立右键菜单，点击“保存并应用”生效。", "\" with its own independent RMB set. Click Save & Apply to persist."));
    }

    void DeleteWindowByBit(Int32 targetBit)
    {
        const Int32 removedBit = SingleWindowBit(targetBit);
        if ((_draft.addedWindowsMask & removedBit) == 0 || CountWindowMaskBits(_draft.addedWindowsMask) <= 1 || !ChildrenFinished()) return;
        ReadRows(); ClampProfile();
        Int32 countInWin = 0, otherCount = 0;
        for (const auto& set : _draft.shortcutSets)
        {
            if (SingleWindowBit(set.windowMask) == removedBit) ++countInWin;
            else ++otherCount;
        }
        const String winName = WindowScopeText(removedBit, _draft.language);
        const String msg = T("确定删除窗口「", "Remove window \"") + winName +
            T("」及其下的 ", "\" and its ") + String::IntToString(countInWin) +
            T(" 组快捷键配置吗？", " shortcut set(s)?");
        if (!QuestionDialog(msg)) return;

        const Int32 nextAddedMask = (_draft.addedWindowsMask & ~removedBit) & kWinAll;
        if (otherCount == 0)
        {
            Int32 fallbackBit = kWinViewport;
            for (Int32 i = 0; i < kTriggerWindowCount; ++i)
                if (nextAddedMask & kTriggerWindowDefs[i].bit) { fallbackBit = kTriggerWindowDefs[i].bit; break; }
            AppendBlankSetForWindow(fallbackBit, DefaultTriggerForIndex(0));
        }
        for (Int32 i = SetCount() - 1; i >= 0; --i)
        {
            if (SingleWindowBit(_draft.shortcutSets[i].windowMask) == removedBit)
            {
                _draft.shortcutSets.erase(_draft.shortcutSets.begin() + i);
                _editing.RemoveBank(i);
            }
        }
        _draft.addedWindowsMask = nextAddedMask;
        _draft.windowMask &= nextAddedMask;
        if (_activeWindow == removedBit) _profile = -1;
        else _profile = -1;
        ClampProfile();
        _selectedPreviewTarget = PreviewTarget{};
        _previewArea.SetSelectedTarget(_selectedPreviewTarget);
        _selectedRow = -1;
        RebuildRows();
        Status(T("已删除窗口「", "Removed window \"") + winName + T("」，点击“保存并应用”生效。", "\". Click Save & Apply to persist."));
    }

    void OpenEditTriggerDialog()
    {
        ReadRows(); ClampProfile();
        if (!HasActiveSet()) return;
        const Int32 targetUid = _draft.shortcutSets[_profile].uid;
        const ShortcutSet source = _draft.shortcutSets[_profile];
        const Int32 winBit = SingleWindowBit(source.windowMask);
        OpenChild(std::unique_ptr<TriggerDialog>(new TriggerDialog(source, OtherTriggersInWindow(winBit, _profile), _draft.language, false)),
            620, 590, [this, targetUid](TriggerDialog& dialog)
        {
            const Int32 idx = _editing.IndexBySetUid(targetUid);
            if (idx < 0 || idx >= SetCount()) return EditorConflict(_draft.language);
            const Int32 winBit = SingleWindowBit(_draft.shortcutSets[idx].windowMask);
            const auto others = OtherTriggersInWindow(winBit, idx);
            if (std::find(others.begin(), others.end(), dialog.Trigger()) != others.end())
            {
                MessageDialog(T("当前窗口已有另一组快捷键使用了相同触发方式。",
                    "Another shortcut set in this window already uses this trigger."));
                return false;
            }
            auto& set = _draft.shortcutSets[idx];
            set.nameZh = dialog.NameZh(); set.nameEn = dialog.NameEn();
            set.trigger = dialog.Trigger(); set.accent = dialog.Accent();
            RefreshChrome();
            Status(T("快捷键组合已更新，点击右下角“保存并应用”生效。", "Shortcut trigger updated. Click Save & Apply to persist."));
            return true;
        });
    }

    void OpenAddShortcutDialog()
    {
        if (SetCount() >= kMaxShortcutSets) { Status(T("最多支持 64 组快捷键。", "Up to 64 shortcut sets are supported.")); return; }
        ReadRows(); ClampProfile();
        const Int32 winBit = _activeWindow;
        const auto others = OtherTriggersInWindow(winBit, -1);
        ShortcutSet fresh;
        fresh.windowMask = winBit;
        fresh.trigger = SuggestNextTrigger(others, true);
        fresh.accent = DefaultSetAccent(SetCount());
        OpenChild(std::unique_ptr<TriggerDialog>(new TriggerDialog(fresh, others, _draft.language, true)),
            620, 590, [this, winBit](TriggerDialog& dialog)
        {
            if (SetCount() >= kMaxShortcutSets) return false;
            const auto existing = OtherTriggersInWindow(winBit, -1);
            if (std::find(existing.begin(), existing.end(), dialog.Trigger()) != existing.end())
            {
                MessageDialog(T("当前窗口已有快捷键组使用了相同触发方式。",
                    "An existing shortcut set in this window already uses this trigger."));
                return false;
            }
            const Vector accent = dialog.Accent();
            AppendBlankSetForWindow(winBit, dialog.Trigger(), dialog.NameZh(), dialog.NameEn(), &accent);
            _draft.addedWindowsMask |= winBit;
            _activeWindow = winBit;
            _profile = SetCount() - 1;
            _selectedPreviewTarget = PreviewTarget{};
            _previewArea.SetSelectedTarget(_selectedPreviewTarget);
            _selectedRow = -1;
            RebuildRows();
            Status(T("已为「", "Added shortcut set for \"") + WindowScopeText(winBit, _draft.language) +
                T("」新增快捷键组合，可拖入命令或添加按钮，再点“保存并应用”。", "\". Drag commands or add buttons, then Save & Apply."));
            return true;
        });
    }

    void DeleteShortcutSetByIndex(Int32 targetIndex)
    {
        ReadRows(); ClampProfile();
        if (targetIndex < 0 || targetIndex >= SetCount() || SetCount() <= 1 || !ChildrenFinished()) return;
        const Int32 winBit = SingleWindowBit(_draft.shortcutSets[targetIndex].windowMask);
        const String msg = T("确定删除「", "Delete \"") + WindowScopeText(winBit, _draft.language) +
            String(" · ") + ShortcutSetName(_draft.shortcutSets[targetIndex], _draft.language) +
            T("」及其全部模式的菜单配置吗？", "\" and all of its mode menus?");
        if (!QuestionDialog(msg)) return;
        _draft.shortcutSets.erase(_draft.shortcutSets.begin() + targetIndex);
        _editing.RemoveBank(targetIndex);
        if (_profile == targetIndex) _profile = -1;
        else if (_profile > targetIndex) --_profile;
        ClampProfile();
        _selectedPreviewTarget = PreviewTarget{};
        _previewArea.SetSelectedTarget(_selectedPreviewTarget);
        _selectedRow = -1;
        RebuildRows();
        Status(T("已删除该快捷键组合，点击“保存并应用”生效。", "Shortcut set deleted. Click Save & Apply to persist."));
    }

    void OpenSavePrimaryPresetDialog()
    {
        ReadRows(); ClampProfile();
        if (!HasActiveSet()) return;
        const Int32 sourceMode = _previewMode;
        const Profile snapshot = _editing.MenuAt(_profile, sourceMode);
        const String summary = T("将保存「", "Saving menu from \"") + ModeName(sourceMode, _draft.language) +
            String(" · ") + WindowScopeText(_activeWindow, _draft.language) + String(" · ") +
            ShortcutSetName(_draft.shortcutSets[_profile], _draft.language) +
            T("」的 ", "\" (") + String::IntToString(CountRadialMask(snapshot.radialMask)) +
            T(" 个方向按钮 + ", " radial + ") +
            String::IntToString(static_cast<Int32>(snapshot.extras.size())) +
            T(" 个下方按钮。", " lower buttons).");
        OpenChild(std::unique_ptr<PrimaryPresetNameDialog>(new PrimaryPresetNameDialog(String(), String(), summary, _draft.language, false)),
            560, 240, [this, snapshot](PrimaryPresetNameDialog& dialog)
        {
            if (!StorePrimaryPreset(_draft.primaryLibrary, snapshot, dialog.LabelZh(), dialog.LabelEn()))
            {
                MessageDialog(T("保存失败：中英文名称与不同预设冲突，或一级预设库已满（最多 64 套）。",
                    "Save failed: Chinese/English name conflicts with another preset, or the library is full (max 64)."));
                return false;
            }
            RefreshChrome();
            Status(T("一级菜单预设已加入草稿，点击“保存并应用”写入磁盘。", "Primary menu preset added to draft. Click Save & Apply to persist."));
            return true;
        });
    }

    void ApplyPrimaryPresetIndex(Int32 index)
    {
        if (index < 0 || index >= static_cast<Int32>(_draft.primaryLibrary.size())) return;
        if (!_editing.selected)
        {
            Status(T("请先在“菜单配置”中至少选择一个编辑模式，再应用一级预设。", "Select at least one Edit Mode in Menu Editor before applying a preset."));
            return;
        }
        ReadRows(); ClampProfile();
        if (!HasActiveSet())
        {
            Status(T("当前窗口暂无快捷键组合，请先点击“+ 新增”。", "No shortcut sets in this window. Click '+ Add' first."));
            return;
        }
        const auto& preset = _draft.primaryLibrary[index];
        _editing.ApplyPrimaryPreset(_profile, preset, kMaxExtraButtons);
        RebuildRows();
        RefreshChrome();
        Status(T("已将一级预设「", "Applied primary preset \"") + PrimaryPresetName(preset, _draft.language) +
            T("」应用到所选模式，点击“保存并应用”生效。", "\" to selected modes. Click Save & Apply to persist."));
    }

    void OpenLoadPrimaryPopup()
    {
        if (!HasActiveSet() || _draft.primaryLibrary.empty() || !_editing.selected) return;
        BaseContainer menu;
        for (Int32 i = 0; i < static_cast<Int32>(_draft.primaryLibrary.size()); ++i)
        {
            const auto& preset = _draft.primaryLibrary[i];
            menu.SetString(FIRST_POPUP_ID + i, PrimaryPresetName(preset, _draft.language) +
                String("  (") + String::IntToString(CountRadialMask(preset.radialMask)) + String("+") +
                String::IntToString(static_cast<Int32>(preset.extras.size())) + String(")"));
        }
        _pickerOpen = true;
        const Int32 chosen = ShowPopupMenu(Get(), MOUSEPOS, MOUSEPOS, menu, POPUP_RIGHT | POPUP_ALLOW_FILTERING);
        _pickerOpen = false;
        if (chosen >= FIRST_POPUP_ID && chosen < FIRST_POPUP_ID + static_cast<Int32>(_draft.primaryLibrary.size()))
            ApplyPrimaryPresetIndex(chosen - FIRST_POPUP_ID);
    }

    void OpenAddRadialPopup()
    {
        ClampProfile();
        if (!HasActiveSet()) return;
        const Int32 missing = _editing.MissingRadialMask(_profile);
        if (!missing || !_editing.selected) return;
        BaseContainer menu;
        Int32 missingCount = 0;
        for (Int32 r = 0; r < 8; ++r)
        {
            if (missing & (1 << r))
            {
                menu.SetString(FIRST_POPUP_ID + r, DirectionName(r, _draft.language));
                ++missingCount;
            }
        }
        if (missingCount > 1)
        {
            menu.SetString(0, String());
            menu.SetString(FIRST_POPUP_ID + 100, T("恢复全部缺失方向", "Restore All Missing Directions"));
        }
        _pickerOpen = true;
        const Int32 chosen = ShowPopupMenu(Get(), MOUSEPOS, MOUSEPOS, menu, POPUP_RIGHT);
        _pickerOpen = false;
        if (chosen >= FIRST_POPUP_ID && chosen < FIRST_POPUP_ID + 8)
        {
            ReadRows();
            if (_editing.AddRadial(_profile, chosen - FIRST_POPUP_ID)) RebuildRows();
        }
        else if (chosen == FIRST_POPUP_ID + 100)
        {
            ReadRows();
            if (_editing.AddAllMissingRadials(_profile)) RebuildRows();
        }
    }

    void OpenPreviewModePopup()
    {
        BaseContainer menu;
        for (Int32 m = 0; m < kModeCount; ++m)
            if (!_editing.selected || _editing.Selected(m))
                menu.SetString(FIRST_POPUP_ID + m, ModeName(m, _draft.language));
        _pickerOpen = true;
        const Int32 chosen = ShowPopupMenu(Get(), MOUSEPOS, MOUSEPOS, menu, POPUP_RIGHT);
        _pickerOpen = false;
        if (chosen >= FIRST_POPUP_ID && chosen < FIRST_POPUP_ID + kModeCount)
        {
            ReadRows();
            _previewMode = chosen - FIRST_POPUP_ID;
            if (!_editing.selected) RebuildRows();
            else RefreshChrome();
            EditingStatus();
        }
    }

    void OpenExportDialog()
    {
        ReadRows(); Settings applied; if (!AppliedDraft(applied)) return;
        Filename path("C4D-Marking-Menu.c4dmenu"_s);
        if (path.FileSelect(FILESELECTTYPE::ANYTHING, FILESELECT::SAVE, T("导出全部配置", "Export Full Configuration"), "c4dmenu"_s))
            Status(ExportConfiguration(path, applied) ? T("全部快捷键组合、模式、样式与一级/二级预设已导出。", "All shortcut sets, modes, styles, and primary/submenu presets exported.") :
                T("导出失败，请检查文件位置。", "Export failed. Check the file location."));
    }

    void OpenImportDialog()
    {
        if (!ChildrenFinished()) return;
        Filename path;
        if (path.FileSelect(FILESELECTTYPE::ANYTHING, FILESELECT::LOAD, T("导入菜单配置", "Import Menu Settings"), "c4dmenu"_s))
        {
            Settings imported;
            if (!ImportConfiguration(path, imported)) { Status(T("导入失败：文件无效或版本不兼容。原草稿保留。", "Import failed. Invalid or unsupported file. Current draft retained.")); return; }
            StopPreview(); _draft = imported; EnsureShortcutSets(_draft); _editing.Load(_draft); _activeWindow = kWinViewport; _profile = -1; ClampProfile();
            _splitWeights = SharedColumns({_draft.splitWeight[0], _draft.splitWeight[1], _draft.splitWeight[2], _draft.splitWeight[3]});
            _splitWeightsInit = true;
            GroupWeightsLoad(UI_MENU_SPLIT, _splitWeights);
            DialogLanguage(_draft.language); SetTitle(PluginVersionTitle(_draft.language));
            RebuildActiveTab();
            Status(T("已导入草稿，检查后点击“保存并应用”生效。", "Imported into draft. Review, then click Save & Apply."));
        }
    }

    void ResetCurrentMenu()
    {
        if (!ChildrenFinished() || !_editing.selected) return;
        ReadRows(); ClampProfile();
        if (!HasActiveSet()) return;
        Settings defaults; Defaults(defaults);
        Int32 localIdx = 0;
        for (Int32 i = 0; i < _profile; ++i)
            if (SingleWindowBit(_draft.shortcutSets[i].windowMask) == _activeWindow) ++localIdx;
        for (Int32 m = 0; m < kModeCount; ++m) if (_editing.Selected(m))
        {
            if (_activeWindow == kWinViewport && localIdx < static_cast<Int32>(defaults.shortcutSets.size()))
                _editing.MenuAt(_profile, m) = ModeMenu(defaults, m, localIdx);
            else
            {
                Profile blank;
                blank.enabled = true;
                blank.radialMask = 0;
                blank.lowerColumns = 1;
                _editing.MenuAt(_profile, m) = std::move(blank);
            }
        }
        RebuildRows();
        Status(T("所选模式的当前菜单已恢复默认，点击“保存并应用”生效。", "This shortcut set was reset in the selected modes. Click Save & Apply."));
    }

    void OpenDefaultStyleDialog()
    {
        ReadRows(); const ButtonStyle initial = _draft.style;
        OpenChild(std::unique_ptr<ButtonStyleDialog>(new ButtonStyleDialog(initial, initial, false, false, _draft.language, T("统一按钮样式", "Default Button Style"))), 580, 610,
            [this, initial](ButtonStyleDialog& dialog) { ApplyStyleChanges(initial, dialog.Value(), _draft.style); RefreshChrome(); return true; });
    }

    void ResetGeneralParameters()
    {
        Settings def;
        Defaults(def);
        _draft.enabled = def.enabled;
        _draft.deadZone = def.deadZone;
        _draft.radius = def.radius;
        _draft.delay = def.delay;
        _draft.transparency = def.transparency;
        _draft.autoCheckUpdate = def.autoCheckUpdate;
        _draft.style = def.style;
        FillGeneralNumbers();
        RefreshChrome();
        Status(T("常规与外观参数已恢复默认，点击“保存并应用”生效。",
            "General & appearance parameters reset to defaults. Click Save & Apply to persist."));
    }

    void OpenProjectUrl()
    {
    #if defined(_WIN32)
        ShellExecuteW(nullptr, L"open", L"https://github.com/CG-Bai/c4d-marking-menu", nullptr, nullptr, SW_SHOWNORMAL);
    #endif
        Status(T("已在浏览器中打开项目地址。", "Opened GitHub project page in browser."));
    }

    void OpenFunctionPickerForRow(Int32 i)
    {
        if (!HasActiveSet() || i < 0 || i >= RowCount() || !_editing.selected) return;
        ReadRows();
        FunctionPicker picker; FunctionChoice choice;
        const CapturedMenuTarget<Slot> target(_editing, _profile, _rows[i]);
        const Bool copyable = !Mixed(i, SameButtonFunction);
        const Slot representative = Row(i);
        _pickerOpen = true;
        const Bool selected = picker.Open(*this, _draft, true, representative.action, choice, copyable);
        _pickerOpen = false;
        if (!selected) return;
        if (choice.action == kCopyButtonFunction)
        {
            if (copyable && g_buttonClipboard) { g_buttonClipboard->Copy(representative); Status(T("功能已复制。", "Function copied.")); }
        }
        else if (choice.action == kPasteButtonFunction)
        {
            if (g_buttonClipboard && g_buttonClipboard->Value())
            {
                target.Apply(_editing, [](Slot& slot) { g_buttonClipboard->Paste(slot); }); RebuildRows();
                Status(T("已粘贴到所选模式的对应按钮，保存并应用后生效。", "Pasted into matching buttons in selected modes. Save & Apply to use it."));
            }
        }
        else if (choice.action == kSearchCommands)
            OpenChild(std::unique_ptr<CommandSearchDialog>(new CommandSearchDialog(_draft.language)), 1040, 640,
                [this, target](CommandSearchDialog& dialog) { return ApplyChoice(target, {dialog.Value(), -1, 0}); });
        else if (choice.action == kEnterCommandId)
            OpenChild(std::unique_ptr<CommandIdDialog>(new CommandIdDialog(representative.action, representative.subId, _draft.language)), 560, 230,
                [this, target](CommandIdDialog& dialog) { return ApplyChoice(target, {dialog.Action(), -1, dialog.SubId()}); });
        else ApplyChoice(target, choice);
    }

    void ApplyDroppedCommandToRow(Int32 rowIndex, const DroppedCommand& dropped)
    {
        if (!HasActiveSet() || !_editing.selected || !dropped.valid() || rowIndex < 0 || rowIndex >= RowCount()) return;
        ReadRows();
        const String title = RowTitle(rowIndex);
        PatchRow(rowIndex, [&](Slot& slot) { ApplyDroppedCommandToSlot(slot, dropped); });
        RebuildRows();
        Status(T("已将「", "Assigned \"") + title + T("」设为：", "\" to: ") +
            ActionName(dropped.commandId, _draft.language) + T("，点击“保存并应用”生效。", ". Click Save & Apply to persist."));
    }

    void AddDroppedLowerCommand(const DroppedCommand& dropped)
    {
        if (!HasActiveSet() || !_editing.selected || !dropped.valid()) return;
        ReadRows();
        Slot fresh;
        ApplyDroppedCommandToSlot(fresh, dropped);
        if (!_editing.Add(_profile, fresh, kMaxExtraButtons))
        {
            Status(T("下方按钮已达上限（最多 32 个）。", "Lower button limit reached (max 32)."));
            return;
        }
        RebuildRows();
        Status(T("已添加下方按钮：", "Added lower button: ") +
            ActionName(dropped.commandId, _draft.language) + T("，点击“保存并应用”生效。", ". Click Save & Apply to persist."));
    }

    void HandlePreviewClick(const PreviewTarget& target)
    {
        if (!HasActiveSet()) return;
        if (target.kind == PreviewTargetKind::Radial || target.kind == PreviewTargetKind::Lower)
        {
            SelectPreviewTarget(target, true);
            const String title = target.kind == PreviewTargetKind::Radial
                ? DirectionName(target.index, _draft.language)
                : (T("下方 ", "Lower ") + String::IntToString(target.index + 1));
            Status(T("已选中「", "Selected \"") + title + T("」（右键可添加/剪切/复制/粘贴/删除）", "\" (Right-click for Add/Cut/Copy/Paste/Delete)"));
            return;
        }
        if (target.kind == PreviewTargetKind::None)
        {
            SelectPreviewTarget(PreviewTarget{}, false);
            EditingStatus();
            return;
        }
        if (!_editing.selected)
        {
            Status(T("当前未勾选编辑模式（只读预览），请先在“菜单配置”中勾选编辑模式。",
                "No Edit Modes selected (preview only). Select an Edit Mode in Menu Editor first."));
            return;
        }
        if (target.kind == PreviewTargetKind::MissingRadial)
        {
            ReadRows();
            if (_editing.AddRadial(_profile, target.index))
            {
                _selectedPreviewTarget = {PreviewTargetKind::Radial, target.index, 0};
                _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                RebuildRows();
                ScrollRowIntoView(_selectedRow);
                EditingStatus();
            }
        }
        else if (target.kind == PreviewTargetKind::AddLower)
        {
            ReadRows();
            if (_editing.Add(_profile, Slot(), kMaxExtraButtons))
            {
                const Int32 addedUid = _editing.lastIssuedUid;
                _selectedPreviewTarget = {PreviewTargetKind::Lower, -1, addedUid};
                _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                RebuildRows();
                ScrollRowIntoView(_selectedRow);
                EditingStatus();
            }
        }
    }

    void HandlePreviewRightClick(const PreviewTarget& target)
    {
        if (!HasActiveSet() || !target.valid()) return;
        if (target.kind == PreviewTargetKind::Radial || target.kind == PreviewTargetKind::Lower)
            SelectPreviewTarget(target, true);

        const Bool editable = _editing.selected != 0;
        const Bool canAddLower = editable && _editing.CanAdd(_profile, kMaxExtraButtons);
        const Bool hasClip = g_buttonClipboard && g_buttonClipboard->Value() != nullptr;

        enum CtxId
        {
            CTX_MOVE_UP = FIRST_POPUP_ID + 1,
            CTX_MOVE_DOWN,
            CTX_ADD_ABOVE,
            CTX_ADD_BELOW,
            CTX_ADD_RADIAL,
            CTX_ADD_LOWER,
            CTX_CUT,
            CTX_COPY,
            CTX_PASTE_REPLACE,
            CTX_PASTE_ABOVE,
            CTX_PASTE_BELOW,
            CTX_PASTE_LOWER,
            CTX_EDIT_FUNC,
            CTX_DELETE
        };

        auto addItem = [](BaseContainer& m, Int32 id, const String& label, Bool enabled)
        {
            m.SetString(id, label + String(enabled ? "" : "&d&"));
        };

        ModeRow targetRow{};
        Bool copyable = false;
        Slot representative;
        if (target.kind == PreviewTargetKind::Radial)
        {
            targetRow = {target.index, 0};
            if (_editing.selected)
            {
                copyable = !_editing.Mixed(_profile, targetRow, SameButtonFunction);
                representative = _editing.Representative(_profile, targetRow);
            }
            else if (const Slot* s = _editing.Find(_profile, targetRow, _previewMode))
            {
                copyable = true;
                representative = *s;
            }
        }
        else if (target.kind == PreviewTargetKind::Lower)
        {
            targetRow = {-1, target.uid};
            if (_editing.selected)
            {
                copyable = !_editing.Mixed(_profile, targetRow, SameButtonFunction);
                representative = _editing.Representative(_profile, targetRow);
            }
            else if (const Slot* s = _editing.Find(_profile, targetRow, _previewMode))
            {
                copyable = true;
                representative = *s;
            }
        }

        BaseContainer menu;
        if (target.kind == PreviewTargetKind::Lower)
        {
            const Bool canMoveUp = editable && _editing.CanMove(_profile, targetRow, -1);
            const Bool canMoveDown = editable && _editing.CanMove(_profile, targetRow, 1);
            addItem(menu, CTX_MOVE_UP, T("向上移动", "Move Up"), canMoveUp);
            addItem(menu, CTX_MOVE_DOWN, T("向下移动", "Move Down"), canMoveDown);
            menu.SetString(0, String());
            addItem(menu, CTX_ADD_ABOVE, T("在上方添加图标", "Add Button Above"), canAddLower);
            addItem(menu, CTX_ADD_BELOW, T("在下方添加图标", "Add Button Below"), canAddLower);
            menu.SetString(0, String());
            addItem(menu, CTX_CUT, T("剪切", "Cut"), editable && copyable);
            addItem(menu, CTX_COPY, T("复制", "Copy"), copyable);
            addItem(menu, CTX_PASTE_REPLACE, T("粘贴（替换当前）", "Paste (Replace)"), editable && hasClip);
            addItem(menu, CTX_PASTE_ABOVE, T("粘贴到上方", "Paste Above"), canAddLower && hasClip);
            addItem(menu, CTX_PASTE_BELOW, T("粘贴到下方", "Paste Below"), canAddLower && hasClip);
            menu.SetString(0, String());
            addItem(menu, CTX_EDIT_FUNC, T("修改功能…", "Change Function…"), editable);
            addItem(menu, CTX_DELETE, T("删除按钮", "Delete Button"), editable);
        }
        else if (target.kind == PreviewTargetKind::Radial)
        {
            addItem(menu, CTX_CUT, T("剪切", "Cut"), editable && copyable);
            addItem(menu, CTX_COPY, T("复制", "Copy"), copyable);
            addItem(menu, CTX_PASTE_REPLACE, T("粘贴（替换当前）", "Paste (Replace)"), editable && hasClip);
            menu.SetString(0, String());
            addItem(menu, CTX_ADD_LOWER, T("在下方列表添加图标", "Add to Lower List"), canAddLower);
            addItem(menu, CTX_PASTE_LOWER, T("粘贴到下方列表", "Paste to Lower List"), canAddLower && hasClip);
            menu.SetString(0, String());
            addItem(menu, CTX_EDIT_FUNC, T("修改功能…", "Change Function…"), editable);
            addItem(menu, CTX_DELETE, T("删除按钮", "Delete Button"), editable);
        }
        else if (target.kind == PreviewTargetKind::MissingRadial)
        {
            addItem(menu, CTX_ADD_RADIAL, T("添加此方向图标", "Add Direction Button"), editable);
            addItem(menu, CTX_PASTE_REPLACE, T("粘贴到此方向", "Paste Here"), editable && hasClip);
        }
        else if (target.kind == PreviewTargetKind::AddLower)
        {
            addItem(menu, CTX_ADD_LOWER, T("添加下方图标", "Add Lower Button"), canAddLower);
            addItem(menu, CTX_PASTE_LOWER, T("粘贴到下方列表", "Paste to Lower List"), canAddLower && hasClip);
        }

        _pickerOpen = true;
        const Int32 chosen = ShowPopupMenu(Get(), MOUSEPOS, MOUSEPOS, menu, POPUP_RIGHT);
        _pickerOpen = false;
        if (chosen <= 0) return;

        if (chosen == CTX_MOVE_UP || chosen == CTX_MOVE_DOWN)
        {
            const Int32 delta = chosen == CTX_MOVE_UP ? -1 : 1;
            if (editable && target.kind == PreviewTargetKind::Lower && _editing.CanMove(_profile, targetRow, delta))
            {
                ReadRows();
                _editing.Move(_profile, targetRow, delta);
                _selectedPreviewTarget = {PreviewTargetKind::Lower, -1, target.uid};
                _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                RebuildRows();
                ScrollRowIntoView(_selectedRow);
                Status(chosen == CTX_MOVE_UP
                    ? T("已向上移动按钮，点击“保存并应用”生效。", "Moved button up. Click Save & Apply to persist.")
                    : T("已向下移动按钮，点击“保存并应用”生效。", "Moved button down. Click Save & Apply to persist."));
            }
        }
        else if (chosen == CTX_COPY)
        {
            if (copyable && g_buttonClipboard)
            {
                g_buttonClipboard->Copy(representative);
                Status(T("已复制按钮「", "Copied \"") + SlotName(representative, _draft.language) + T("」，可切换到任意组合粘贴。", "\". Switch to any shortcut set to paste."));
            }
        }
        else if (chosen == CTX_CUT)
        {
            if (editable && copyable && g_buttonClipboard)
            {
                ReadRows();
                g_buttonClipboard->Copy(representative);
                _editing.Remove(_profile, targetRow);
                _selectedPreviewTarget = PreviewTarget{};
                _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                RebuildRows();
                Status(T("已剪切按钮「", "Cut \"") + SlotName(representative, _draft.language) + T("」，可切换到任意组合粘贴。", "\". Switch to any shortcut set to paste."));
            }
        }
        else if (chosen == CTX_ADD_ABOVE || chosen == CTX_ADD_BELOW)
        {
            if (canAddLower && target.kind == PreviewTargetKind::Lower)
            {
                ReadRows();
                Int32 newUid = 0;
                if (_editing.InsertRelative(_profile, target.uid, chosen == CTX_ADD_BELOW, Slot(), kMaxExtraButtons, &newUid))
                {
                    _selectedPreviewTarget = {PreviewTargetKind::Lower, -1, newUid};
                    _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                    RebuildRows();
                    ScrollRowIntoView(_selectedRow);
                    Status(chosen == CTX_ADD_ABOVE ? T("已在当前图标上方添加新按钮。", "Added new button above.") : T("已在当前图标下方添加新按钮。", "Added new button below."));
                }
            }
        }
        else if (chosen == CTX_PASTE_ABOVE || chosen == CTX_PASTE_BELOW)
        {
            if (canAddLower && hasClip && target.kind == PreviewTargetKind::Lower)
            {
                ReadRows();
                Slot pasted;
                g_buttonClipboard->Paste(pasted);
                Int32 newUid = 0;
                if (_editing.InsertRelative(_profile, target.uid, chosen == CTX_PASTE_BELOW, pasted, kMaxExtraButtons, &newUid))
                {
                    _selectedPreviewTarget = {PreviewTargetKind::Lower, -1, newUid};
                    _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                    RebuildRows();
                    ScrollRowIntoView(_selectedRow);
                    Status(chosen == CTX_PASTE_ABOVE ? T("已粘贴到当前图标上方。", "Pasted above selected button.") : T("已粘贴到当前图标下方。", "Pasted below selected button."));
                }
            }
        }
        else if (chosen == CTX_PASTE_REPLACE)
        {
            if (editable && hasClip)
            {
                ReadRows();
                if (target.kind == PreviewTargetKind::MissingRadial)
                {
                    _editing.AddRadial(_profile, target.index);
                    targetRow = {target.index, 0};
                    _selectedPreviewTarget = {PreviewTargetKind::Radial, target.index, 0};
                    _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                }
                _editing.Apply(_profile, targetRow, [](Slot& slot) { g_buttonClipboard->Paste(slot); });
                RebuildRows();
                ScrollRowIntoView(_selectedRow);
                Status(T("已粘贴替换当前按钮，点击“保存并应用”生效。", "Pasted into button. Click Save & Apply to persist."));
            }
        }
        else if (chosen == CTX_ADD_RADIAL)
        {
            if (editable && target.kind == PreviewTargetKind::MissingRadial)
            {
                ReadRows();
                if (_editing.AddRadial(_profile, target.index))
                {
                    _selectedPreviewTarget = {PreviewTargetKind::Radial, target.index, 0};
                    _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                    RebuildRows();
                    ScrollRowIntoView(_selectedRow);
                }
            }
        }
        else if (chosen == CTX_ADD_LOWER)
        {
            if (canAddLower)
            {
                ReadRows();
                if (_editing.Add(_profile, Slot(), kMaxExtraButtons))
                {
                    _selectedPreviewTarget = {PreviewTargetKind::Lower, -1, _editing.lastIssuedUid};
                    _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                    RebuildRows();
                    ScrollRowIntoView(_selectedRow);
                    Status(T("已在下方列表添加新按钮。", "Added new lower button."));
                }
            }
        }
        else if (chosen == CTX_PASTE_LOWER)
        {
            if (canAddLower && hasClip)
            {
                ReadRows();
                Slot pasted;
                g_buttonClipboard->Paste(pasted);
                if (_editing.Add(_profile, pasted, kMaxExtraButtons))
                {
                    _selectedPreviewTarget = {PreviewTargetKind::Lower, -1, _editing.lastIssuedUid};
                    _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                    RebuildRows();
                    ScrollRowIntoView(_selectedRow);
                    Status(T("已粘贴到下方列表，点击“保存并应用”生效。", "Pasted to lower list. Click Save & Apply to persist."));
                }
            }
        }
        else if (chosen == CTX_EDIT_FUNC)
        {
            if (editable)
            {
                if (_activeTab != kTabMenu)
                {
                    const Int32 targets = _editing.selected;
                    _rows = _editing.Rows(_profile);
                    _editing.selected = targets;
                }
                const Int32 rowIdx = FindRowForPreviewTarget(target);
                if (rowIdx >= 0) OpenFunctionPickerForRow(rowIdx);
            }
        }
        else if (chosen == CTX_DELETE)
        {
            if (editable && (target.kind == PreviewTargetKind::Radial || target.kind == PreviewTargetKind::Lower))
            {
                ReadRows();
                _editing.Remove(_profile, targetRow);
                _selectedPreviewTarget = PreviewTarget{};
                _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                RebuildRows();
                Status(T("已删除按钮，点击“保存并应用”生效。", "Button deleted. Click Save & Apply to persist."));
            }
        }
    }

    void HandlePreviewReorderLower(Int32 sourceUid, Int32 targetUid, Bool after)
    {
        if (!HasActiveSet() || !_editing.selected) return;
        ReadRows();
        if (_editing.ReorderLower(_profile, sourceUid, targetUid, after))
        {
            _selectedPreviewTarget = {PreviewTargetKind::Lower, -1, sourceUid};
            _previewArea.SetSelectedTarget(_selectedPreviewTarget);
            RebuildRows();
            ScrollRowIntoView(_selectedRow);
            Status(T("已调整按钮顺序，点击“保存并应用”生效。", "Reordered button. Click Save & Apply to persist."));
        }
    }

    void HandlePreviewReorderRadial(Int32 fromDir, Int32 toDir)
    {
        if (!HasActiveSet() || !_editing.selected) return;
        ReadRows();
        if (_editing.SwapOrMoveRadial(_profile, fromDir, toDir))
        {
            _selectedPreviewTarget = {PreviewTargetKind::Radial, toDir, 0};
            _previewArea.SetSelectedTarget(_selectedPreviewTarget);
            RebuildRows();
            ScrollRowIntoView(_selectedRow);
            Status(T("已调整方向按钮位置，点击“保存并应用”生效。", "Moved/swapped radial button. Click Save & Apply to persist."));
        }
    }

    void HandlePreviewDrop(const PreviewTarget& target, const DroppedCommand& dropped)
    {
        if (!HasActiveSet() || !_editing.selected || !dropped.valid()) return;
        if (target.kind == PreviewTargetKind::Radial)
        {
            ReadRows();
            const ModeRow row{target.index, 0};
            _editing.Apply(_profile, row, [&](Slot& slot) { ApplyDroppedCommandToSlot(slot, dropped); });
            RebuildRows();
            Status(T("已将「", "Assigned \"") + DirectionName(target.index, _draft.language) + T("」设为：", "\" to: ") +
                ActionName(dropped.commandId, _draft.language) + T("，点击“保存并应用”生效。", ". Click Save & Apply to persist."));
        }
        else if (target.kind == PreviewTargetKind::MissingRadial)
        {
            ReadRows();
            _editing.AddRadial(_profile, target.index);
            const ModeRow row{target.index, 0};
            _editing.Apply(_profile, row, [&](Slot& slot) { ApplyDroppedCommandToSlot(slot, dropped); });
            RebuildRows();
            Status(T("已添加「", "Added \"") + DirectionName(target.index, _draft.language) + T("」并设为：", "\" as: ") +
                ActionName(dropped.commandId, _draft.language) + T("，点击“保存并应用”生效。", ". Click Save & Apply to persist."));
        }
        else if (target.kind == PreviewTargetKind::Lower)
        {
            ReadRows();
            const ModeRow row{-1, target.uid};
            _editing.Apply(_profile, row, [&](Slot& slot) { ApplyDroppedCommandToSlot(slot, dropped); });
            RebuildRows();
            Status(T("已将「下方 ", "Assigned \"Lower ") + String::IntToString(target.index + 1) + T("」设为：", "\" to: ") +
                ActionName(dropped.commandId, _draft.language) + T("，点击“保存并应用”生效。", ". Click Save & Apply to persist."));
        }
        else if (target.kind == PreviewTargetKind::AddLower)
        {
            AddDroppedLowerCommand(dropped);
        }
    }

    void WireUserAreaCallbacks()
    {
        _previewHeader.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == ui::PRV_MODE) OpenPreviewModePopup();
            else if (action == ui::PRV_VIEWPORT)
            {
                if (!HasActiveSet()) return;
                ReadRows(); Settings preview; _editing.BuildApplied(_draft, preview);
                ShowPreview(preview, _profile, -1, _previewMode);
                RefreshChrome();
            }
            else if (action == ui::PRV_CLOSE_VIEWPORT) { StopPreview(); RefreshChrome(); }
        });

        _previewArea.SetClickHandler([this](const PreviewTarget& target) { HandlePreviewClick(target); });
        _previewArea.SetRightClickHandler([this](const PreviewTarget& target) { HandlePreviewRightClick(target); });
        _previewArea.SetDropHandler([this](const PreviewTarget& target, const DroppedCommand& cmd) { HandlePreviewDrop(target, cmd); });
        _previewArea.SetReorderLowerHandler([this](Int32 srcUid, Int32 dstUid, Bool after) { HandlePreviewReorderLower(srcUid, dstUid, after); });
        _previewArea.SetReorderRadialHandler([this](Int32 fromDir, Int32 toDir) { HandlePreviewReorderRadial(fromDir, toDir); });
        _previewArea.SetDragTipHandler([this](const String& tip, Bool active, Bool error)
        {
            _previewDragTip = tip;
            _previewDragActive = active;
            _previewDragError = error;
            RefreshPreviewTip();
        });

        _topBar.SetClickHandler([this](Int32 action, Int32 payload)
        {
            if (action == ui::TOP_TAB) SwitchTab(payload);
            else if (action == ui::TOP_TOGGLE_ENABLED) { _draft.enabled = !_draft.enabled; RefreshChrome(); }
            else if (action == ui::TOP_LANG) SetLanguage(payload);
        });

        _windowSidebar.SetClickHandler([this](Int32 action, Int32 payload)
        {
            if (action == ui::WIN_SELECT)
            {
                const Int32 nextWin = SingleWindowBit(payload);
                if (nextWin == _activeWindow) return;
                ReadRows();
                _activeWindow = nextWin;
                _profile = -1;
                ClampProfile();
                _selectedPreviewTarget = PreviewTarget{};
                _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                _selectedRow = -1;
                RebuildRows(); EditingStatus();
            }
            else if (action == ui::WIN_TOGGLE_ENABLE)
            {
                const Int32 bit = SingleWindowBit(payload);
                if (_draft.addedWindowsMask & bit)
                {
                    _draft.windowMask ^= bit;
                    const Bool on = (_draft.windowMask & bit) != 0;
                    RefreshChrome();
                    Status((on ? T("已开启「", "Enabled \"") : T("已关闭「", "Disabled \"")) +
                        WindowScopeText(bit, _draft.language) +
                        T("」窗口的快捷菜单，点击“保存并应用”生效。", "\" window. Click Save & Apply to persist."));
                }
            }
            else if (action == ui::WIN_TOGGLE_KEEP_CLICK)
            {
                const Int32 bit = SingleWindowBit(payload);
                _draft.keepClickMask ^= bit;
                _draft.keepClick = (_draft.keepClickMask & kWinViewport) != 0;
                const Bool on = (_draft.keepClickMask & bit) != 0;
                RefreshChrome();
                Status((on ? T("已开启「", "Enabled native RMB for \"") : T("已关闭「", "Disabled native RMB for \"")) +
                    WindowScopeText(bit, _draft.language) +
                    T("」的原生右键菜单，点击“保存并应用”生效。", "\". Click Save & Apply to persist."));
            }
            else if (action == ui::WIN_ADD) OpenAddWindowPopup();
            else if (action == ui::WIN_DELETE) DeleteWindowByBit(payload);
        });
        _windowSidebar.SetWheelHandler([this](Int32, Int32, Int32 delta) { _windowSidebar.ScrollBy(delta); });

        _sidebar.SetClickHandler([this](Int32 action, Int32 payload)
        {
            if (action == ui::SB_SELECT && payload >= 0 && payload < SetCount())
            {
                ReadRows(); _profile = payload; ClampProfile();
                _selectedPreviewTarget = PreviewTarget{};
                _previewArea.SetSelectedTarget(_selectedPreviewTarget);
                _selectedRow = -1;
                RebuildRows(); EditingStatus();
            }
            else if (action == ui::SB_TOGGLE_ENABLE && payload >= 0 && payload < SetCount())
            {
                ReadRows();
                const Int32 refMode = _editing.selected ? _editing.FirstMode() : _previewMode;
                const Bool next = !_editing.MenuAt(payload, refMode).enabled;
                if (_editing.selected)
                {
                    for (Int32 m = 0; m < kModeCount; ++m) if (_editing.Selected(m)) _editing.MenuAt(payload, m).enabled = next;
                }
                else
                {
                    for (Int32 m = 0; m < kModeCount; ++m) _editing.MenuAt(payload, m).enabled = next;
                }
                RefreshChrome();
            }
            else if (action == ui::SB_ADD) OpenAddShortcutDialog();
            else if (action == ui::SB_EDIT_TRIGGER) OpenEditTriggerDialog();
            else if (action == ui::SB_DELETE) DeleteShortcutSetByIndex(payload);
        });
        _sidebar.SetWheelHandler([this](Int32, Int32, Int32 delta) { _sidebar.ScrollBy(delta); });

        _toolbar.SetClickHandler([this](Int32 action, Int32 payload)
        {
            if (action == ui::TB_MODE)
            {
                ReadRows();
                if (payload == kAllModes)
                    _editing.selected = (_editing.selected == kEveryModeMask) ? 0 : kEveryModeMask;
                else
                    _editing.selected ^= (1 << payload);
                if (_editing.selected && !_editing.Selected(_previewMode)) _previewMode = _editing.FirstMode();
                RebuildRows(); EditingStatus();
            }
            else if (action == ui::TB_PREVIEW_MODE) OpenPreviewModePopup();
            else if (action == ui::TB_PREVIEW)
            {
                if (!HasActiveSet()) return;
                ReadRows(); Settings preview; _editing.BuildApplied(_draft, preview);
                ShowPreview(preview, _profile, -1, _previewMode);
                RefreshChrome();
            }
            else if (action == ui::TB_CLOSE_PREVIEW) { StopPreview(); RefreshChrome(); }
            else if (action == ui::TB_ADD_RADIAL) OpenAddRadialPopup();
            else if (action == ui::TB_ADD_BTN) { if (!HasActiveSet()) return; ReadRows(); _editing.Add(_profile, Slot(), kMaxExtraButtons); RebuildRows(); EditingStatus(); }
            else if (action == ui::TB_LOAD_PRESET) OpenLoadPrimaryPopup();
            else if (action == ui::TB_SAVE_PRESET) OpenSavePrimaryPresetDialog();
            else if (action == ui::TB_RESET) ResetCurrentMenu();
            else if (action == ui::TB_LOWER_COLS)
            {
                if (!HasActiveSet()) return;
                ReadRows();
                if (_editing.SetLowerColumns(_profile, payload))
                {
                    RefreshChrome();
                    Status(T("下方按钮排数已设为 ", "Lower button columns set to ") +
                        String::IntToString(ClampValue(payload, 1, 4)) +
                        T(" 排，点击“保存并应用”生效。", ". Click Save & Apply to persist."));
                }
            }
        });

        _generalTop.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == ui::GEN_LANG) SetLanguage((_draft.language + 1) % 3);
            else if (action == ui::GEN_ENABLED) { _draft.enabled = !_draft.enabled; RefreshChrome(); }
            else if (action == ui::GEN_AUTO_UPDATE)
            {
                _draft.autoCheckUpdate = !_draft.autoCheckUpdate;
                RefreshChrome();
            }
            else if (action == ui::GEN_CHECK_UPDATE)
            {
                if (CurrentUpdateVersionString().IsPopulated())
                {
                    OpenUpdateDialogFromAnywhere(true);
                }
                else
                {
                    TriggerUpdateCheck(true);
                    RefreshChrome();
                    Status(T("正在检查 GitHub 最新版本…", "Checking GitHub for the latest release…"));
                }
            }
            else if (action == ui::GEN_RESET_PARAMS)
            {
                ResetGeneralParameters();
            }
        });
        _generalBottom.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == ui::GEN_DEFAULT_STYLE) OpenDefaultStyleDialog();
            else if (action == ui::GEN_EXPORT) OpenExportDialog();
            else if (action == ui::GEN_IMPORT) OpenImportDialog();
        });

        _presetsArea.SetClickHandler([this](Int32 action, Int32 payload)
        {
            if (action == ui::PRE_NEW_PRI) OpenSavePrimaryPresetDialog();
            else if (action == ui::PRE_APPLY_PRI) ApplyPrimaryPresetIndex(payload);
            else if (action == ui::PRE_RENAME_PRI && payload >= 0 && payload < static_cast<Int32>(_draft.primaryLibrary.size()))
            {
                const auto before = _draft.primaryLibrary[payload];
                const String beforeZh = before.label, beforeEn = before.labelEn;
                OpenChild(std::unique_ptr<PrimaryPresetNameDialog>(new PrimaryPresetNameDialog(beforeZh, beforeEn, String(), _draft.language, true)),
                    540, 220, [this, beforeZh, beforeEn](PrimaryPresetNameDialog& dialog)
                {
                    Int32 target = -1;
                    for (Int32 i = 0; i < static_cast<Int32>(_draft.primaryLibrary.size()); ++i)
                        if (_draft.primaryLibrary[i].label == beforeZh && _draft.primaryLibrary[i].labelEn == beforeEn) { target = i; break; }
                    if (target < 0) return EditorConflict(_draft.language);
                    if (!RenamePrimaryPreset(_draft.primaryLibrary, target, dialog.LabelZh(), dialog.LabelEn()))
                    {
                        MessageDialog(T("重命名失败：中英文名称与另一条一级预设重复。", "Rename failed: Chinese/English name duplicates another preset."));
                        return false;
                    }
                    RefreshChrome();
                    Status(T("一级预设已重命名，点击“保存并应用”生效。", "Primary preset renamed. Click Save & Apply to persist."));
                    return true;
                });
            }
            else if (action == ui::PRE_DEL_PRI && payload >= 0 && payload < static_cast<Int32>(_draft.primaryLibrary.size()))
            {
                RemovePrimaryPreset(_draft.primaryLibrary, payload);
                RefreshChrome();
                Status(T("已删除该一级预设，点击“保存并应用”生效。", "Primary preset deleted. Click Save & Apply to persist."));
            }
            else if (action == ui::PRE_NEW_SUB || (action == ui::PRE_EDIT_SUB && payload >= 0 && payload < static_cast<Int32>(_draft.submenuLibrary.size())))
            {
                const Bool adding = action == ui::PRE_NEW_SUB;
                if (adding && _draft.submenuLibrary.size() >= kMaxLibraryMenus)
                {
                    Status(T("二级预设库已满（最多 64 项）。", "Submenu preset library is full (max 64)."));
                    return;
                }
                Slot source; source.action = kSubmenu; source.autoName = false;
                if (!adding) source = _draft.submenuLibrary[payload];
                EditSavedSubmenu(*this, _draft, source, [this, adding, source](const Slot& result)
                {
                    Int32 target = -1;
                    if (!adding)
                    {
                        for (Int32 i = 0; i < static_cast<Int32>(_draft.submenuLibrary.size()); ++i)
                            if (EncodeSlot(_draft.submenuLibrary[i]) == EncodeSlot(source)) { target = i; break; }
                        if (target < 0) return EditorConflict(_draft.language);
                    }
                    if (!SaveLibraryEntry(_draft.submenuLibrary, target, result))
                    {
                        MessageDialog(T("未更新：中英文名称与已有预设重复、配置无效或预设库已满。",
                            "Not updated: duplicate Chinese/English name, invalid configuration, or full library."));
                        return false;
                    }
                    RefreshChrome();
                    Status(T("二级预设已更新，点击“保存并应用”生效。", "Submenu preset updated. Click Save & Apply to persist."));
                    return true;
                });
            }
            else if (action == ui::PRE_DEL_SUB && payload >= 0 && payload < static_cast<Int32>(_draft.submenuLibrary.size()))
            {
                RemoveSavedSubmenu(_draft.submenuLibrary, payload);
                RefreshChrome();
                Status(T("已删除该二级预设，点击“保存并应用”生效。", "Submenu preset deleted. Click Save & Apply to persist."));
            }
        });

        _bottomBar.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == ui::BOT_SAVE) CommitDraft();
            else if (action == ui::BOT_PROJECT_URL) OpenProjectUrl();
            else if (action == ui::BOT_UPDATE)
            {
                if (CurrentUpdateVersionString().IsPopulated())
                    OpenUpdateDialogFromAnywhere(true);
                else
                {
                    TriggerUpdateCheck(true);
                    RefreshChrome();
                    Status(T("正在检查 GitHub 最新版本…", "Checking GitHub for the latest release…"));
                }
            }
        });
    }

public:
    SettingsDialog() { WireUserAreaCallbacks(); }
    ~SettingsDialog() override { ShutdownChildren(); }

    Bool CreateLayout() override
    {
        if (!_snapshot.initialized || !_snapshot.Changed(_draft, _editing))
        {
            if (g_settings) _draft = *g_settings;
            EnsureShortcutSets(_draft);
            _editing.Load(_draft);
            _previewMode = DocumentMode(GetActiveDocument());
            _editing.selected = kEveryModeMask;
            _activeWindow = kWinViewport;
            _profile = -1;
            ClampProfile();
            _activeTab = kTabMenu;
            _snapshot = EditorSnapshot();
        }
        _pickerOpen = false; _ready = false; DialogLanguage(_draft.language);
        SetTitle(PluginVersionTitle(_draft.language));

        GroupBegin(UI_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(UI_FRAME, COLOR_BG, ui::kCanvas);

        AddUserArea(UI_TOP_BAR, BFH_SCALEFIT | BFV_TOP, 0, SizePix(48));
        AttachUserArea(_topBar, UI_TOP_BAR);

        // Persistent 4-column framed resizable layout shared by all tabs (Windows | Shortcut Sets | Live Preview | Editor/Tab)
        GroupBegin(UI_MENU_SPLIT, BFH_SCALEFIT | BFV_SCALEFIT, 4, 1, String(), BFV_GRIDGROUP_ALLOW_WEIGHTS);
        GroupBorderSpace(8, 8, 8, 8); GroupSpace(6, 0);
        SetDefaultColor(UI_MENU_SPLIT, COLOR_BG, ui::kCanvas);

        // Column 1: Bordered Cinema 4D Windows Manager
        GroupBegin(UI_WIN_PANEL, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), ui::RoundedGroupFlag());
        GroupBorderNoTitle(BORDER_ROUND);
        GroupBorderSpace(1, 1, 1, 1); GroupSpace(0, 0);
        ui::StyleDarkCard(*this, UI_WIN_PANEL, ui::kSurface);
        AddUserArea(UI_WIN_SIDEBAR, BFH_SCALEFIT | BFV_SCALEFIT);
        AttachUserArea(_windowSidebar, UI_WIN_SIDEBAR);
        GroupEnd();

        // Column 2: Bordered Shortcut Sets for Selected Window
        GroupBegin(UI_LEFT_PANEL, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), ui::RoundedGroupFlag());
        GroupBorderNoTitle(BORDER_ROUND);
        GroupBorderSpace(1, 1, 1, 1); GroupSpace(0, 0);
        ui::StyleDarkCard(*this, UI_LEFT_PANEL, ui::kSurface);
        AddUserArea(UI_SIDEBAR, BFH_SCALEFIT | BFV_SCALEFIT);
        AttachUserArea(_sidebar, UI_SIDEBAR);
        GroupEnd();

        // Column 3: Bordered Always-visible Live Preview
        GroupBegin(UI_PREVIEW_PANEL, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), ui::RoundedGroupFlag());
        GroupBorderNoTitle(BORDER_ROUND);
        GroupBorderSpace(1, 1, 1, 1); GroupSpace(0, 0);
        ui::StyleDarkCard(*this, UI_PREVIEW_PANEL, ui::kSurface);

        AddUserArea(UI_PREVIEW_HEADER, BFH_SCALEFIT | BFV_TOP, 0, SizePix(42));
        AttachUserArea(_previewHeader, UI_PREVIEW_HEADER);

        ScrollGroupBegin(UI_PREVIEW_SCROLL, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT, 0, SizePix(220));
        SetDefaultColor(UI_PREVIEW_SCROLL, COLOR_BG, ui::Rgb(34, 34, 34));
        AddUserArea(UI_PREVIEW_AREA, BFH_SCALEFIT | BFV_SCALEFIT);
        AttachUserArea(_previewArea, UI_PREVIEW_AREA);
        GroupEnd();

        AddUserArea(UI_PREVIEW_TIP, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(28));
        AttachUserArea(_previewTip, UI_PREVIEW_TIP);
        GroupEnd(); // UI_PREVIEW_PANEL

        // Column 4: Bordered Active Tab Content (Menu Editor / Presets / General & Style)
        GroupBegin(UI_RIGHT_PANEL, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), ui::RoundedGroupFlag());
        GroupBorderNoTitle(BORDER_ROUND);
        GroupBorderSpace(1, 1, 1, 1); GroupSpace(0, 0);
        ui::StyleDarkCard(*this, UI_RIGHT_PANEL, ui::kCanvas);
        GroupBegin(UI_CONTENT_AREA, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(UI_CONTENT_AREA, COLOR_BG, ui::kCanvas);
        BuildActiveTabContent();
        GroupEnd();
        GroupEnd(); // UI_RIGHT_PANEL

        if (!_splitWeightsInit)
        {
            _splitWeights = SharedColumns({_draft.splitWeight[0], _draft.splitWeight[1], _draft.splitWeight[2], _draft.splitWeight[3]});
            _splitWeightsInit = true;
        }
        GroupWeightsLoad(UI_MENU_SPLIT, _splitWeights);
        GroupEnd(); // UI_MENU_SPLIT

        AddUserArea(UI_BOTTOM_BAR, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(44));
        AttachUserArea(_bottomBar, UI_BOTTOM_BAR);

        GroupEnd();
        return true;
    }

    Bool InitValues() override
    {
        TrackOwnWindowHandle();
        if (_activeTab == kTabMenu)
        {
            FillRows();
            _selectedRow = FindRowForPreviewTarget(_selectedPreviewTarget);
            if (_selectedRow >= 0) ColorRowEffective(_selectedRow);
        }
        else if (_activeTab == kTabGeneral) FillGeneralNumbers();
        if (!_snapshot.initialized) _snapshot.Capture(_draft, _editing);
        _ready = true;
        EditingStatus();
        RefreshChrome();
        SetTimer(100);
        Timer(BaseContainer());
        return true;
    }

    Bool AskClose() override
    {
        if (!ChildrenFinished()) return true;
        ReadRows();
        if (!_snapshot.Changed(_draft, _editing))
        {
            _snapshot = EditorSnapshot();
            StopPreview(); ShutdownChildren(); return false;
        }
        UnsavedDialog question(_draft.language, false);
        _pickerOpen = true; question.Open(DLG_TYPE::MODAL, 0, -1, -1, 560, 155); _pickerOpen = false;
        if (question.Choice() == kCancelClose) return true;
        if (question.Choice() == kSaveClose && !CommitDraft()) return true;
        _snapshot = EditorSnapshot();
        StopPreview(); ShutdownChildren(); return false;
    }

    void Timer(const BaseContainer&) override
    {
        if (!_ready) return;
        if (!_pickerOpen)
        {
            UpdateHover();
            _topBar.ClearStaleHover();
            _bottomBar.ClearStaleHover();
            _windowSidebar.ClearStaleHover();
            _sidebar.ClearStaleHover();
            _previewHeader.ClearStaleHover();
            _previewArea.ClearStaleHover();
            if (_activeTab == kTabMenu) _toolbar.ClearStaleHover();
            else if (_activeTab == kTabGeneral) { _generalTop.ClearStaleHover(); _generalBottom.ClearStaleHover(); }
            else if (_activeTab == kTabPresets) _presetsArea.ClearStaleHover();
        }
        if (g_previewActive != _lastPreviewActive)
        {
            _lastPreviewActive = g_previewActive;
            RefreshChrome();
        }
        if (g_updateUiRevision != _lastUpdateUiRevision)
        {
            _lastUpdateUiRevision = g_updateUiRevision;
            RefreshChrome();
            if (g_updateManager)
            {
                const UpdateSnapshot snap = g_updateManager->Snapshot();
                if (snap.manual && snap.state == UpdateState::UpToDate)
                    Status(T("当前已是最新版本 (v", "Already up to date (v") + String(kPluginVersion) + String(")。"));
                else if (snap.manual && snap.state == UpdateState::Failed)
                    Status(T("检查更新失败，请检查网络连接后重试。", "Update check failed. Please check your network connection."));
                else if (snap.state == UpdateState::UpdateAvailable)
                    Status(T("发现新版本 v", "New version available: v") + String(snap.release.version.c_str()) + T("，点击右下角可查看下载。", ". Click bottom-right badge to download."));
            }
        }
    }

    Int32 Message(const BaseContainer& msg, BaseContainer& result) override
    {
        TrackOwnWindowHandle();
        if (msg.GetId() == BFM_WEIGHTS_CHANGED && msg.GetInt32(BFM_WEIGHTS_CHANGED) == UI_MENU_SPLIT)
        {
            GroupWeightsSave(UI_MENU_SPLIT, _splitWeights);
            _splitWeightsInit = true;
            const Float w0 = _splitWeights.GetFloat(GROUPWEIGHTS_PERCENT_W_VAL + 0, 13.0);
            const Float w1 = _splitWeights.GetFloat(GROUPWEIGHTS_PERCENT_W_VAL + 1, 15.0);
            const Float w2 = _splitWeights.GetFloat(GROUPWEIGHTS_PERCENT_W_VAL + 2, 24.0);
            const Float w3 = _splitWeights.GetFloat(GROUPWEIGHTS_PERCENT_W_VAL + 3, 48.0);
            const Float sum = w0 + w1 + w2 + w3;
            if (std::isfinite(sum) && sum > 0.0001 && w0 > 0.0 && w1 > 0.0 && w2 > 0.0 && w3 > 0.0)
            {
                _draft.splitWeight[0] = ClampValue(w0 * 100.0 / sum, 5.0, 80.0);
                _draft.splitWeight[1] = ClampValue(w1 * 100.0 / sum, 5.0, 80.0);
                _draft.splitWeight[2] = ClampValue(w2 * 100.0 / sum, 5.0, 80.0);
                _draft.splitWeight[3] = ClampValue(w3 * 100.0 / sum, 5.0, 80.0);
                if (g_settings)
                {
                    for (Int32 k = 0; k < 4; ++k) g_settings->splitWeight[k] = _draft.splitWeight[k];
                    BaseContainer persisted;
                    Encode(*g_settings, persisted);
                    if (SetWorldPluginData(kSettingsId, persisted, false)) SaveWorldPreferences();
                }
                if (_snapshot.initialized)
                {
                    _snapshot.settings.SetFloat(30, _draft.splitWeight[0]);
                    _snapshot.settings.SetFloat(31, _draft.splitWeight[1]);
                    _snapshot.settings.SetFloat(32, _draft.splitWeight[2]);
                    _snapshot.settings.SetFloat(33, _draft.splitWeight[3]);
                }
            }
            RefreshPreview();
            return AsyncDialog::Message(msg, result);
        }
        if (msg.GetId() == BFM_DRAGRECEIVE && _ready && _activeTab == kTabMenu && HasActiveSet())
        {
            if (msg.GetInt32(BFM_DRAG_ESC) || msg.GetInt32(BFM_DRAG_LOST))
            {
                if (_dropRow != -2)
                {
                    SetDropRowHighlight(-2);
                    EditingStatus();
                }
                return AsyncDialog::Message(msg, result);
            }
            if (CheckDropArea(UI_PAGE, msg, true, true))
            {
                DroppedCommand dropped;
                if (ExtractDraggedCommand(*this, msg, dropped))
                {
                    if (!_editing.selected)
                    {
                        SetDropRowHighlight(-2);
                        Status(T("请先勾选至少一个编辑模式再拖入命令。", "Select at least one Edit Mode before dropping commands."));
                        return SetDragDestination(MOUSE_FORBIDDEN);
                    }
                    Int32 targetRow = -1;
                    for (Int32 i = 0; i < RowCount(); ++i)
                    {
                        if (CheckDropArea(UI_ROW_GROUP + i, msg, true, true))
                        {
                            targetRow = i;
                            break;
                        }
                    }
                    if (targetRow == -1 && !_editing.CanAdd(_profile, kMaxExtraButtons))
                    {
                        SetDropRowHighlight(-2);
                        Status(T("下方按钮已达上限（最多 32 个）。", "Lower button limit reached (max 32)."));
                        return SetDragDestination(MOUSE_FORBIDDEN);
                    }
                    const Int32 prevDropRow = _dropRow;
                    SetDropRowHighlight(targetRow);
                    if (prevDropRow != targetRow)
                    {
                        const String cmdName = ActionName(dropped.commandId, _draft.language);
                        if (targetRow >= 0)
                            Status(T("松开替换「", "Drop to set \"") + RowTitle(targetRow) + T("」→ ", "\" → ") + cmdName);
                        else
                            Status(T("松开添加到下方按钮 → ", "Drop to add Lower Button → ") + cmdName);
                    }
                    const Int32 cursor = targetRow >= 0 ? MOUSE_COPY : MOUSE_INSERTCOPY;
                    if (msg.GetInt32(BFM_DRAG_FINISHED))
                    {
                        SetDropRowHighlight(-2);
                        if (targetRow >= 0) ApplyDroppedCommandToRow(targetRow, dropped);
                        else AddDroppedLowerCommand(dropped);
                        SetDragDestination(cursor);
                        return 1;
                    }
                    return SetDragDestination(cursor);
                }
            }
            else if (_dropRow != -2)
            {
                SetDropRowHighlight(-2);
                EditingStatus();
            }
        }
        return AsyncDialog::Message(msg, result);
    }

    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (!_ready) return true;
        if (_activeTab == kTabGeneral)
        {
            if (id >= UI_DEADZONE && id <= UI_TRANSPARENCY) { ReadGeneralNumbers(); RefreshPreview(); RefreshBottomBar(); }
            return true;
        }
        if (_activeTab != kTabMenu || !HasActiveSet()) return true;
        if (id >= UI_REMOVE && id < UI_REMOVE + RowCount())
        {
            ReadRows(); _editing.Remove(_profile, _rows[id - UI_REMOVE]); RebuildRows();
        }
        else if ((id >= UI_UP && id < UI_UP + RowCount()) || (id >= UI_DOWN && id < UI_DOWN + RowCount()))
        {
            ReadRows(); const Bool up = id < UI_DOWN; _editing.Move(_profile, _rows[id - (up ? UI_UP : UI_DOWN)], up ? -1 : 1); RebuildRows();
        }
        else if (id >= UI_PRESET && id < UI_PRESET + RowCount())
        {
            OpenFunctionPickerForRow(id - UI_PRESET);
        }
        else if (id >= UI_AUTO && id < UI_AUTO + RowCount())
        {
            const Int32 i = id - UI_AUTO; ReadNames(i);
            PatchRow(i, [](Slot& slot) { slot.autoName = true; slot.label = String(); slot.labelEn = String(); });
            FillRow(i); RefreshPreview(); RefreshBottomBar();
        }
        else if ((id >= UI_LABEL && id < UI_LABEL + RowCount()) || (id >= UI_LABEL_EN && id < UI_LABEL_EN + RowCount()))
        {
            ReadNames(id - (id < UI_LABEL_EN ? UI_LABEL : UI_LABEL_EN));
            RefreshPreview(); RefreshBottomBar();
        }
        else if (id >= UI_SUBMENU && id < UI_SUBMENU + RowCount())
        {
            ReadRows(); const Int32 i = id - UI_SUBMENU;
            if (MixedChildren(i))
            {
                Status(T("这些模式的子项不同，请单选模式编辑子项；批量添加下方按钮不受影响。",
                    "Submenu items differ. Select one mode to edit them. Lower buttons can still be added to all selected modes."));
                return true;
            }
            if (IsSubmenu(Row(i).action))
            {
                const Slot before = Row(i); const auto libraryBefore = _draft.submenuLibrary;
                const CapturedMenuTarget<Slot> target(_editing, _profile, _rows[i]);
                OpenChild(std::unique_ptr<SubmenuDialog>(new SubmenuDialog(before, _draft, _profile, i)), 1150, 720,
                    [this, target, libraryBefore](SubmenuDialog& dialog)
                {
                    ReadRows();
                    if (!target.Valid(_editing, [](const Slot& first, const Slot& current) { return first.action == current.action && SameChildren(first, current); }) ||
                        !CanUpdateLibrary(libraryBefore, dialog.Library(), _draft.submenuLibrary)) return EditorConflict(_draft.language);
                    const Slot after = dialog.Value();
                    target.Apply(_editing, [&](Slot& slot) { slot.children = after.children; slot.columns = after.columns; });
                    UpdateLibrary(libraryBefore, dialog.Library(), _draft.submenuLibrary);
                    RebuildRows(); RefreshChrome(); return true;
                });
            }
        }
        else if (id >= UI_STYLE && id < UI_STYLE + RowCount())
        {
            ReadRows(); const Int32 i = id - UI_STYLE; const Slot before = Row(i);
            const ButtonStyle initial = before.overrideStyle ? before.style : _draft.style;
            const CapturedMenuTarget<Slot> target(_editing, _profile, _rows[i]);
            OpenChild(std::unique_ptr<ButtonStyleDialog>(new ButtonStyleDialog(initial, _draft.style, true, !before.overrideStyle, _draft.language, T("按钮样式 · ", "Button Style · ") + SlotName(before, _draft.language))), 580, 630,
                [this, target, before, initial](ButtonStyleDialog& dialog)
            {
                ReadRows();
                if (!target.Valid(_editing, [](const Slot& first, const Slot& current) { return first.overrideStyle == current.overrideStyle && EncodeStyle(first.style) == EncodeStyle(current.style); }))
                    return EditorConflict(_draft.language);
                if (dialog.Custom() != before.overrideStyle || EncodeStyle(dialog.Value()) != EncodeStyle(initial)) target.Apply(_editing, [&](Slot& slot)
                {
                    ButtonStyle changed = slot.overrideStyle ? slot.style : _draft.style;
                    ApplyStyleChanges(initial, dialog.Value(), changed);
                    slot.style = changed; slot.overrideStyle = dialog.Custom();
                });
                RebuildRows(); return true;
            });
        }
        return true;
    }
};

class SettingsCommand : public CommandData
{
    SettingsDialog _dialog;
public:
    Bool Execute(BaseDocument*, GeDialog*) override { return _dialog.Open(DLG_TYPE::ASYNC, kSettingsId, -1, -1, 1640, 840); }
    Bool RestoreLayout(void* secret) override { return _dialog.RestoreLayout(kSettingsId, 0, secret); }
};
}
#endif
