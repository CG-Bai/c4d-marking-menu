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

namespace marking
{
enum Gadget
{
    UI_FRAME = 10, UI_TOP_BAR, UI_CONTENT_AREA, UI_BOTTOM_BAR,
    UI_MENU_SPLIT, UI_SIDEBAR, UI_MENU_RIGHT, UI_TOOLBAR, UI_PAGE, UI_ROWS, UI_HEADER_ROW,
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
    Int32 _profile = 0, _previewMode = kObjectMode, _hover = -1;
    Int32 _activeTab = kTabMenu;
    Bool _pickerOpen = false, _ready = false, _lastPreviewActive = false;
    String _statusText;

    ui::TopNavBarArea _topBar;
    ui::ShortcutSidebarArea _sidebar;
    ui::MenuToolbarArea _toolbar;
    ui::GeneralTopArea _generalTop;
    ui::GeneralBottomArea _generalBottom;
    ui::PresetLibraryArea _presetsArea;
    ui::BottomStatusBarArea _bottomBar;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _draft.language); }
    String MixedText() const { return T("— 多个值 —", "— Multiple Values —"); }
    Int32 RowCount() const { return static_cast<Int32>(_rows.size()); }
    Int32 SetCount() const { return static_cast<Int32>(_draft.shortcutSets.size()); }
    void ClampProfile()
    {
        EnsureShortcutSets(_draft);
        _profile = ClampValue(_profile, 0, Max(0, SetCount() - 1));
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
    void ColorRow(Int32 i, Bool highlight)
    {
        if (i >= 0 && i < RowCount()) RowBackground(*this, UI_ROW_GROUP + i, highlight, RowBaseColor(i), ui::kRowHover);
    }
    void UpdateHover()
    {
        if (_activeTab != kTabMenu) { _hover = -1; return; }
        const Int32 row = HoveredRow(*this, UI_ROW_GROUP, RowCount(), UI_PAGE);
        if (row != _hover) { ColorRow(_hover, false); _hover = row; ColorRow(_hover, true); }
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
        Status((_editing.selected ? T("正在编辑：", "Editing: ") + SelectedNames() :
            T("未勾选编辑模式（只读预览）：", "No edit modes selected (Preview only): ") + ModeName(_previewMode, _draft.language)) +
            String("  ·  ") + ProfileName(_draft, _profile, _draft.language));
    }

    void RefreshBottomBar()
    {
        const Bool dirty = _snapshot.initialized && _snapshot.Changed(_draft, _editing);
        _bottomBar.Sync(_statusText, _draft.language, dirty);
        if (_ready) _bottomBar.Redraw();
    }

    void RefreshChrome()
    {
        ClampProfile();
        if (_editing.selected && !_editing.Selected(_previewMode)) _previewMode = _editing.FirstMode();
        const Int32 totalPresets = static_cast<Int32>(_draft.primaryLibrary.size() + _draft.submenuLibrary.size());
        _topBar.Sync(_activeTab, _draft.language, _draft.enabled, _draft.keepClick, totalPresets);
        if (_ready) _topBar.Redraw();

        if (_activeTab == kTabMenu)
        {
            _sidebar.Sync(_draft, _editing, _profile, _previewMode);
            _toolbar.Sync(_editing.selected, _previewMode, _draft.language,
                static_cast<Int32>(_draft.primaryLibrary.size()), _editing.MissingRadialMask(_profile) != 0,
                _editing.CanAdd(_profile, kMaxExtraButtons), g_previewActive);
            if (_ready) { _sidebar.Redraw(); _toolbar.Redraw(); }
        }
        else if (_activeTab == kTabGeneral)
        {
            _generalTop.Sync(_draft);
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
        if (_activeTab != kTabMenu || i >= static_cast<Int32>(_names.size())) return;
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
        ReadRows(); Settings applied; if (!AppliedDraft(applied)) return false;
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
        const Int32 targets = _editing.selected;
        if (!targets) _editing.selected = 1 << _previewMode;
        _rows = _editing.Rows(_profile); _editing.selected = targets;
        const String headers[] = {T("方向 / 按钮", "Direction / Button"), T("功能", "Function"), T("中文名称", "Chinese Name"), T("英文名称", "English Name"), T("名称", "Name"), T("样式", "Style"), T("二级菜单", "Submenu"), T("上移", "Up"), T("下移", "Down"), T("移除", "Remove")};
        const BaseContainer columns = SharedColumns({-136, 1, 1, 1, -60, -72, -96, -38, -38, -62});
        GroupBegin(UI_HEADER_ROW, BFH_SCALEFIT | BFV_TOP, 10, 1, String(), 0);
        GroupSpace(4, 0); GroupBorderSpace(6, 5, 6, 5);
        SetDefaultColor(UI_HEADER_ROW, COLOR_BG, ui::kSurface);
        for (const auto& header : headers) AddStaticText(0, BFH_SCALEFIT, 0, 0, header, BORDER_WITH_TITLE_BOLD);
        GroupEnd(); GroupWeightsLoad(UI_HEADER_ROW, columns);

        for (Int32 i = 0; i < RowCount(); ++i)
        {
            BeginHoverRow(*this, UI_ROW_GROUP + i, 10, RowBaseColor(i));
            AddStaticText(0, BFH_SCALEFIT | BFV_CENTER, 0, 0, RowTitle(i), 0);
            AddButton(UI_PRESET + i, BFH_SCALEFIT, 145, 0, String());
            AddEditText(UI_LABEL + i, BFH_SCALEFIT, 130);
            AddEditText(UI_LABEL_EN + i, BFH_SCALEFIT, 145);
            AddButton(UI_AUTO + i, BFH_SCALEFIT, 46, 0, T("自动", "Auto"));
            AddButton(UI_STYLE + i, BFH_SCALEFIT, 64, 0, String());
            AddButton(UI_SUBMENU + i, BFH_SCALEFIT, 88, 0, String());
            AddButton(UI_UP + i, BFH_SCALEFIT, 32, 0, _rows[i].radial < 0 ? "↑"_s : "—"_s);
            AddButton(UI_DOWN + i, BFH_SCALEFIT, 32, 0, _rows[i].radial < 0 ? "↓"_s : "—"_s);
            AddButton(UI_REMOVE + i, BFH_SCALEFIT, 54, 0, T("移除", "Remove"));
            GroupEnd(); GroupWeightsLoad(UI_ROW_GROUP + i, columns);
        }
    }

    void RebuildRows()
    {
        if (_activeTab != kTabMenu) return;
        _hover = -1;
        LayoutFlushGroup(UI_ROWS);
        BuildRows();
        LayoutChanged(UI_ROWS);
        FillRows();
        RefreshChrome();
    }

    void BuildActiveTabContent()
    {
        if (_activeTab == kTabMenu)
        {
            GroupBegin(UI_MENU_SPLIT, BFH_SCALEFIT | BFV_SCALEFIT, 2, 1, String(), 0);
            GroupSpace(0, 0); GroupBorderSpace(0, 0, 0, 0);
            SetDefaultColor(UI_MENU_SPLIT, COLOR_BG, ui::kCanvas);

            AddUserArea(UI_SIDEBAR, BFH_LEFT | BFV_SCALEFIT, SizePix(256), 0);
            AttachUserArea(_sidebar, UI_SIDEBAR);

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
            GroupEnd(); // UI_MENU_SPLIT
        }
        else if (_activeTab == kTabGeneral)
        {
            ScrollGroupBegin(UI_GEN_SCROLL, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT | SCROLLGROUP_HORIZ);
            SetDefaultColor(UI_GEN_SCROLL, COLOR_BG, ui::kCanvas);
            GroupBegin(UI_GEN_CONTAINER, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0);
            GroupBorderSpace(0, 0, 0, 16); GroupSpace(0, 0);
            SetDefaultColor(UI_GEN_CONTAINER, COLOR_BG, ui::kCanvas);

            _generalTop.Sync(_draft);
            AddUserArea(UI_GEN_TOP_AREA, BFH_SCALEFIT | BFV_TOP, 0, SizePix(232));
            AttachUserArea(_generalTop, UI_GEN_TOP_AREA);

            // Centered 2x2 manual number input cards matching the top/bottom 920px content width
            GroupBegin(UI_GEN_PARAMS_WRAP, BFH_CENTER | BFV_TOP, 1, 0, String(), 0);
            GroupBorderSpace(24, 4, 24, 8); GroupSpace(0, 0);
            SetDefaultColor(UI_GEN_PARAMS_WRAP, COLOR_BG, ui::kCanvas);

            GroupBegin(UI_GEN_PARAMS_GRID, BFH_CENTER | BFV_TOP, 2, 2, String(), 0);
            GroupSpace(12, 10);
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
                GroupBegin(p.cardId, BFH_SCALEFIT | BFV_TOP, 2, 1, String(), ui::RoundedGroupFlag(), SizePix(454));
                GroupBorderSpace(16, 12, 16, 12); GroupSpace(16, 0);
                ui::StyleDarkCard(*this, p.cardId, ui::kCard);
                AddStaticText(0, BFH_SCALEFIT | BFV_CENTER, 0, 0, p.label, 0);
                AddEditNumberArrows(p.editId, BFH_RIGHT | BFV_CENTER, 96);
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
        LayoutFlushGroup(UI_CONTENT_AREA);
        BuildActiveTabContent();
        LayoutChanged(UI_CONTENT_AREA);
        if (_activeTab == kTabMenu) FillRows();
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

    std::vector<TriggerBinding> OtherTriggers(Int32 excludeIndex) const
    {
        std::vector<TriggerBinding> list;
        for (Int32 i = 0; i < SetCount(); ++i)
            if (i != excludeIndex) list.push_back(NormalizeTrigger(_draft.shortcutSets[i].trigger));
        return list;
    }

    void OpenEditTriggerDialog()
    {
        ReadRows(); ClampProfile();
        const Int32 targetUid = _draft.shortcutSets[_profile].uid;
        const ShortcutSet source = _draft.shortcutSets[_profile];
        OpenChild(std::unique_ptr<TriggerDialog>(new TriggerDialog(source, OtherTriggers(_profile), _draft.language, false)),
            580, 450, [this, targetUid](TriggerDialog& dialog)
        {
            const Int32 idx = _editing.IndexBySetUid(targetUid);
            if (idx < 0 || idx >= SetCount()) return EditorConflict(_draft.language);
            const auto others = OtherTriggers(idx);
            if (std::find(others.begin(), others.end(), dialog.Trigger()) != others.end())
            {
                MessageDialog(T("另一组快捷键已使用相同的触发方式。", "Another shortcut set already uses this trigger."));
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
        if (SetCount() >= kMaxShortcutSets) { Status(T("最多支持 16 组快捷键。", "Up to 16 shortcut sets are supported.")); return; }
        ReadRows();
        ShortcutSet fresh;
        fresh.trigger = SuggestNextTrigger(OtherTriggers(-1));
        fresh.accent = DefaultSetAccent(SetCount());
        OpenChild(std::unique_ptr<TriggerDialog>(new TriggerDialog(fresh, OtherTriggers(-1), _draft.language, true)),
            580, 450, [this](TriggerDialog& dialog)
        {
            if (SetCount() >= kMaxShortcutSets) return false;
            const auto existing = OtherTriggers(-1);
            if (std::find(existing.begin(), existing.end(), dialog.Trigger()) != existing.end())
            {
                MessageDialog(T("已有快捷键组使用了相同的触发方式。", "An existing shortcut set already uses this trigger."));
                return false;
            }
            const Int32 newIndex = _editing.AddBank();
            ShortcutSet created;
            created.uid = _editing.SetUidAt(newIndex);
            created.nameZh = dialog.NameZh(); created.nameEn = dialog.NameEn();
            created.trigger = dialog.Trigger(); created.accent = dialog.Accent();
            _draft.shortcutSets.push_back(std::move(created));
            _profile = SetCount() - 1;
            RebuildRows();
            Status(T("已新增快捷键组合，可配置按钮或载入一级预设，再点“保存并应用”。",
                "New shortcut set added. Configure buttons or load a primary preset, then Save & Apply."));
            return true;
        });
    }

    void DeleteCurrentShortcutSet()
    {
        if (SetCount() <= 1 || !ChildrenFinished()) return;
        ReadRows(); ClampProfile();
        const String msg = T("确定删除快捷键组合「", "Delete shortcut set \"") + ProfileName(_draft, _profile, _draft.language) +
            T("」及其全部模式的菜单配置吗？", "\" and all of its mode menus?");
        if (!QuestionDialog(msg)) return;
        _draft.shortcutSets.erase(_draft.shortcutSets.begin() + _profile);
        _editing.RemoveBank(_profile);
        ClampProfile();
        RebuildRows();
        Status(T("已删除该快捷键组合，点击“保存并应用”生效。", "Shortcut set deleted. Click Save & Apply to persist."));
    }

    void OpenSavePrimaryPresetDialog()
    {
        ReadRows(); ClampProfile();
        const Int32 sourceMode = _previewMode;
        const Profile snapshot = _editing.MenuAt(_profile, sourceMode);
        const String summary = T("将保存「", "Saving menu from \"") + ModeName(sourceMode, _draft.language) +
            String(" · ") + ProfileName(_draft, _profile, _draft.language) +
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
        const auto& preset = _draft.primaryLibrary[index];
        _editing.ApplyPrimaryPreset(_profile, preset, kMaxExtraButtons);
        RebuildRows();
        RefreshChrome();
        Status(T("已将一级预设「", "Applied primary preset \"") + PrimaryPresetName(preset, _draft.language) +
            T("」应用到所选模式，点击“保存并应用”生效。", "\" to selected modes. Click Save & Apply to persist."));
    }

    void OpenLoadPrimaryPopup()
    {
        if (_draft.primaryLibrary.empty() || !_editing.selected) return;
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
            StopPreview(); _draft = imported; EnsureShortcutSets(_draft); _editing.Load(_draft); _profile = 0;
            DialogLanguage(_draft.language); SetTitle(PluginVersionTitle(_draft.language));
            RebuildActiveTab();
            Status(T("已导入草稿，检查后点击“保存并应用”生效。", "Imported into draft. Review, then click Save & Apply."));
        }
    }

    void ResetCurrentMenu()
    {
        if (!ChildrenFinished() || !_editing.selected) return;
        ReadRows(); ClampProfile(); Settings defaults; Defaults(defaults);
        for (Int32 m = 0; m < kModeCount; ++m) if (_editing.Selected(m))
        {
            if (_profile < static_cast<Int32>(defaults.shortcutSets.size()))
                _editing.MenuAt(_profile, m) = ModeMenu(defaults, m, _profile);
            else
                _editing.MenuAt(_profile, m) = Profile();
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

    void OpenHelpDialog()
    {
        MessageDialog(T("1. 快捷键组合：左侧栏可切换、一键启停或点击“+ 新增”添加第 4、5、6… 组（最多 16 组），点击“修改快捷键…”支持 X+右键、鼠标侧键 X1/X2 等。\n2. 一级与二级预设：可在“预设库”页或工具栏中保存、应用、重命名与删除整套一级菜单预设及二级菜单组合。\n3. 保留原生右键滑动加选：只需将第 1 组「右键」改为 X+右键 或鼠标侧键，或点左侧圆点停用纯右键组合。\n4. 多选编辑模式只同步实际修改的行与字段，点击右下角“保存并应用”立即写入磁盘。",
            "1. Shortcut Sets: Use the left sidebar to switch, toggle ON/OFF, or '+ Add' sets 4, 5, 6… (up to 16). Click 'Edit Trigger…' for X+RMB, Mouse X1/X2, etc.\n2. Presets: Save, apply, rename, and delete full primary menu presets & submenu groups in the Presets tab or toolbar.\n3. Native RMB Drag-Select: Rebind Set 1 to X+RMB / side mouse button, or click its green dot in the sidebar to disable plain RMB.\n4. Multi-mode editing syncs only modified fields. Click 'Save & Apply' at bottom-right to persist immediately."));
    }

    void WireUserAreaCallbacks()
    {
        _topBar.SetClickHandler([this](Int32 action, Int32 payload)
        {
            if (action == ui::TOP_TAB) SwitchTab(payload);
            else if (action == ui::TOP_TOGGLE_ENABLED) { _draft.enabled = !_draft.enabled; RefreshChrome(); }
            else if (action == ui::TOP_TOGGLE_KEEP_CLICK) { _draft.keepClick = !_draft.keepClick; RefreshChrome(); }
            else if (action == ui::TOP_LANG) SetLanguage(payload);
            else if (action == ui::TOP_HELP) OpenHelpDialog();
        });

        _sidebar.SetClickHandler([this](Int32 action, Int32 payload)
        {
            if (action == ui::SB_SELECT && payload >= 0 && payload < SetCount())
            {
                ReadRows(); _profile = payload; ClampProfile(); RebuildRows(); EditingStatus();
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
            else if (action == ui::SB_DELETE) DeleteCurrentShortcutSet();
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
                ReadRows(); Settings preview; _editing.BuildApplied(_draft, preview);
                ShowPreview(preview, _profile, -1, _previewMode);
                RefreshChrome();
            }
            else if (action == ui::TB_CLOSE_PREVIEW) { StopPreview(); RefreshChrome(); }
            else if (action == ui::TB_ADD_RADIAL) OpenAddRadialPopup();
            else if (action == ui::TB_ADD_BTN) { ReadRows(); _editing.Add(_profile, Slot(), kMaxExtraButtons); RebuildRows(); EditingStatus(); }
            else if (action == ui::TB_LOAD_PRESET) OpenLoadPrimaryPopup();
            else if (action == ui::TB_SAVE_PRESET) OpenSavePrimaryPresetDialog();
            else if (action == ui::TB_RESET) ResetCurrentMenu();
        });

        _generalTop.SetClickHandler([this](Int32 action, Int32)
        {
            if (action == ui::GEN_LANG) SetLanguage((_draft.language + 1) % 3);
            else if (action == ui::GEN_ENABLED) { _draft.enabled = !_draft.enabled; RefreshChrome(); }
            else if (action == ui::GEN_KEEP_CLICK) { _draft.keepClick = !_draft.keepClick; RefreshChrome(); }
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
            _profile = 0;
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

        GroupBegin(UI_CONTENT_AREA, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBorderSpace(0, 0, 0, 0); GroupSpace(0, 0);
        SetDefaultColor(UI_CONTENT_AREA, COLOR_BG, ui::kCanvas);
        BuildActiveTabContent();
        GroupEnd();

        AddUserArea(UI_BOTTOM_BAR, BFH_SCALEFIT | BFV_BOTTOM, 0, SizePix(44));
        AttachUserArea(_bottomBar, UI_BOTTOM_BAR);

        GroupEnd();
        return true;
    }

    Bool InitValues() override
    {
        if (_activeTab == kTabMenu) FillRows();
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
            if (_activeTab == kTabMenu) { _sidebar.ClearStaleHover(); _toolbar.ClearStaleHover(); }
            else if (_activeTab == kTabGeneral) { _generalTop.ClearStaleHover(); _generalBottom.ClearStaleHover(); }
            else if (_activeTab == kTabPresets) _presetsArea.ClearStaleHover();
        }
        if (g_previewActive != _lastPreviewActive)
        {
            _lastPreviewActive = g_previewActive;
            if (_activeTab == kTabMenu) RefreshChrome();
        }
    }

    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (!_ready) return true;
        if (_activeTab == kTabGeneral)
        {
            if (id >= UI_DEADZONE && id <= UI_TRANSPARENCY) { ReadGeneralNumbers(); RefreshBottomBar(); }
            return true;
        }
        if (_activeTab != kTabMenu) return true;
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
            ReadRows(); const Int32 i = id - UI_PRESET; FunctionPicker picker; FunctionChoice choice;
            const CapturedMenuTarget<Slot> target(_editing, _profile, _rows[i]);
            const Bool copyable = !Mixed(i, SameButtonFunction);
            const Slot representative = Row(i);
            _pickerOpen = true; const Bool selected = picker.Open(*this, _draft, true, representative.action, choice, copyable); _pickerOpen = false;
            if (!selected) return true;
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
        else if (id >= UI_AUTO && id < UI_AUTO + RowCount())
        {
            const Int32 i = id - UI_AUTO; ReadNames(i);
            PatchRow(i, [](Slot& slot) { slot.autoName = true; slot.label = String(); slot.labelEn = String(); });
            FillRow(i); RefreshBottomBar();
        }
        else if ((id >= UI_LABEL && id < UI_LABEL + RowCount()) || (id >= UI_LABEL_EN && id < UI_LABEL_EN + RowCount()))
        {
            ReadNames(id - (id < UI_LABEL_EN ? UI_LABEL : UI_LABEL_EN));
            RefreshBottomBar();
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
    Bool Execute(BaseDocument*, GeDialog*) override { return _dialog.Open(DLG_TYPE::ASYNC, kSettingsId, -1, -1, 1340, 820); }
    Bool RestoreLayout(void* secret) override { return _dialog.RestoreLayout(kSettingsId, 0, secret); }
};
}
#endif
