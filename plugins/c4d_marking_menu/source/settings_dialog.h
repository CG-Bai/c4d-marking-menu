#ifndef MARKING_SETTINGS_DIALOG_H
#define MARKING_SETTINGS_DIALOG_H
#include "settings_model.h"
#include "style_dialog.h"
#include "submenu_dialog.h"
#include "configuration_file.h"
#include "row_hover.h"
#include "menu_edit_buffer.h"
#include "function_picker.h"
#include "library_dialog.h"
#include "name_fields.h"

namespace marking
{
enum Gadget
{
    UI_ROOT = 10, UI_PAGE, UI_ROWS, UI_TOOLBAR, UI_FRAME,
    UI_ENABLED = 100, UI_KEEP_CLICK, UI_LANGUAGE, UI_PROFILE, UI_PROFILE_ENABLED, UI_DEADZONE,
    UI_RADIUS, UI_DELAY, UI_TRANSPARENCY, UI_SAVE, UI_RESET, UI_STATUS, UI_COMMANDS, UI_ADD, UI_PREVIEW, UI_DEFAULT_STYLE, UI_CLOSE_PREVIEW, UI_EXPORT, UI_IMPORT, UI_LIBRARY, UI_PREVIEW_MODE,
    UI_MODE = 200, UI_ROW_GROUP = 5000,
    UI_PRESET = 10000, UI_LABEL = 10200, UI_LABEL_EN = 10400, UI_AUTO = 10600, UI_REMOVE = 10800,
    UI_STYLE = 11000, UI_SUBMENU = 11200, UI_UP = 11400, UI_DOWN = 11600
};

class SettingsDialog : public AsyncDialog
{
    Settings _draft;
    MenuEditBuffer _editing;
    EditorSnapshot _snapshot;
    std::vector<ModeRow> _rows;
    std::vector<SlotNameFields> _names;
    Int32 _profile = 0, _previewMode = kObjectMode, _hover = -1;
    Bool _pickerOpen = false, _ready = false;
    Vector _rowBackground = Vector(0.16);
    String T(const Char* zh, const Char* en) const { return Text(zh, en, _draft.language); }
    String MixedText() const { return T("— 多个值 —", "— Multiple Values —"); }
    Int32 RowCount() const { return static_cast<Int32>(_rows.size()); }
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
        RebuildRows(); return true;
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
        if (i >= 0 && i < RowCount()) RowBackground(*this, UI_ROW_GROUP + i, highlight, _rowBackground);
    }
    void UpdateHover()
    {
        const Int32 row = HoveredRow(*this, UI_ROW_GROUP, RowCount(), UI_PAGE);
        if (row != _hover) { ColorRow(_hover, false); _hover = row; ColorRow(_hover, true); }
    }
    Bool ValidDraft(const Settings& settings) const
    {
        for (Int32 m = 0; m < kModeCount; ++m) for (Int32 p = 0; p < 3; ++p)
        {
            const auto& menu = ModeMenu(settings, m, p);
            for (const auto& slot : menu.slots) if (!ValidSlot(slot)) return false;
            for (const auto& slot : menu.extras) if (!ValidSlot(slot)) return false;
        }
        for (const auto& menu : settings.submenuLibrary) if (!ValidSlot(menu)) return false;
        return true;
    }
    void Status(const String& text) { SetString(UI_STATUS, text); }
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
    void EditingStatus()
    {
        Status((_editing.selected ? T("正在编辑：", "Editing: ") + SelectedNames() :
            T("未勾选编辑模式，仅预览：", "No edit modes selected. Preview only: ") + ModeName(_previewMode, _draft.language)) +
            String(" · ") + ProfileName(_profile, _draft.language));
    }
    void ReadNames(Int32 i)
    {
        if (i >= static_cast<Int32>(_names.size())) return;
        String zh, en; if (!GetString(UI_LABEL + i, zh) || !GetString(UI_LABEL_EN + i, en)) return;
        const Bool changeZh = zh != _names[i].zh, changeEn = en != _names[i].en;
        if (changeZh || changeEn) PatchRow(i, [&](Slot& slot)
        {
            if (changeZh) slot.label = zh;
            if (changeEn) slot.labelEn = en;
            slot.autoName = false;
        });
        _names[i].zh = zh; _names[i].en = en;
    }
    void ReadRows() { for (Int32 i = 0; i < RowCount(); ++i) ReadNames(i); }
    void ReadGlobal()
    {
        GetBool(UI_ENABLED, _draft.enabled); GetBool(UI_KEEP_CLICK, _draft.keepClick);
        GetInt32(UI_DEADZONE, _draft.deadZone); GetInt32(UI_RADIUS, _draft.radius);
        GetInt32(UI_DELAY, _draft.delay); GetInt32(UI_LANGUAGE, _draft.language);
        GetInt32(UI_TRANSPARENCY, _draft.transparency);
    }
    Bool AppliedDraft(Settings& settings)
    {
        _editing.BuildApplied(_draft, settings);
        if (!ValidDraft(settings)) { Status(T("配置含无效按钮，请修改后再保存或导出。", "Invalid buttons. Fix them before saving or exporting.")); return false; }
        return true;
    }
    Bool CommitDraft()
    {
        ReadRows(); ReadGlobal(); Settings applied; if (!AppliedDraft(applied)) return false;
        if (!SaveSettings(applied)) { Status(T("保存失败，请检查 C4D 偏好设置。", "Save failed. Check Cinema 4D preferences.")); return false; }
        _draft = applied; *g_settings = _draft; _snapshot.Capture(_draft, _editing);
        Status(HasChildren(true) ? T("设置页已保存并写入磁盘；子窗口中的修改请先确定，再次保存。",
            "Settings saved to disk. Confirm pending child edits, then save again.") :
            T("各模式的三套菜单及组合库已保存并写入磁盘。", "All mode menus and saved submenus saved to disk."));
        return true;
    }
    void FillModes()
    {
        for (Int32 m = 0; m < kModeCount; ++m) SetBool(UI_MODE + m, _editing.Selected(m));
        SetBool(UI_MODE + kAllModes, _editing.selected == kEveryModeMask);
        FreeChildren(UI_PREVIEW_MODE);
        for (Int32 m = 0; m < kModeCount; ++m)
            if (!_editing.selected || _editing.Selected(m)) AddChild(UI_PREVIEW_MODE, m, ModeName(m, _draft.language));
        if (_editing.selected && !_editing.Selected(_previewMode)) _previewMode = _editing.FirstMode();
        SetInt32(UI_PREVIEW_MODE, _previewMode);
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
        Enable(UI_REMOVE + i, editable && _rows[i].radial < 0);
    }
    void FillRows()
    {
        _names.resize(RowCount()); for (Int32 i = 0; i < RowCount(); ++i) FillRow(i);
        const Bool enabled = _editing.menus[_editing.selected ? _editing.FirstMode() : _previewMode][_profile].enabled;
        Bool mixed = false; for (Int32 m = 0; m < kModeCount; ++m) if (_editing.Selected(m) && _editing.menus[m][_profile].enabled != enabled) mixed = true;
        SetBool(UI_PROFILE_ENABLED, enabled);
        SetString(UI_PROFILE_ENABLED, mixed ? T("启用当前菜单（状态不同）", "Enable This Menu (Mixed)") : T("启用当前这套菜单", "Enable This Menu"));
        Enable(UI_ADD, _editing.CanAdd(_profile, kMaxExtraButtons));
        Enable(UI_RESET, _editing.selected != 0); Enable(UI_PROFILE_ENABLED, _editing.selected != 0);
    }
    String RowTitle(Int32 i) const
    {
        if (_rows[i].radial >= 0) return DirectionName(_rows[i].radial, _draft.language);
        String name = T("下方 ", "Lower ") + String::IntToString(i - 7);
        const Int32 present = _editing.Present(_profile, _rows[i]);
        if (present != _editing.selected)
        {
            name += String(" · "); const Char* zh[] = {"点", "边", "面", "对象"}; const Char* en[] = {"P", "E", "Poly", "Obj"}; Bool first = true;
            for (Int32 m = 0; m < kModeCount; ++m) if (present & (1 << m)) { if (!first) name += String("/"); name += T(zh[m], en[m]); first = false; }
        }
        return name;
    }
    void BuildRows()
    {
        const Int32 targets = _editing.selected;
        if (!targets) _editing.selected = 1 << _previewMode;
        _rows = _editing.Rows(_profile); _editing.selected = targets;
        const String headers[] = {T("方向 / 按钮", "Direction / Button"), T("功能", "Function"), T("中文名称", "Chinese Name"), T("英文名称", "English Name"), T("名称", "Name"), T("样式", "Style"), T("二级菜单", "Submenu"), T("上移", "Up"), T("下移", "Down"), T("移除", "Remove")};
        const BaseContainer columns = SharedColumns({-145, 1, 1, 1, -65, -75, -100, -45, -45, -65});
        GroupBegin(25, BFH_SCALEFIT | BFV_TOP, 10, 1, String(), 0); GroupSpace(4, 0); GroupBorderSpace(4, 3, 4, 3);
        for (const auto& header : headers) AddStaticText(0, BFH_SCALEFIT, 0, 0, header, 0);
        GroupEnd(); GroupWeightsLoad(25, columns);
        for (Int32 i = 0; i < RowCount(); ++i)
        {
            BeginHoverRow(*this, UI_ROW_GROUP + i, 10, _rowBackground);
            AddStaticText(0, BFH_SCALEFIT, 0, 0, RowTitle(i), 0);
            AddButton(UI_PRESET + i, BFH_SCALEFIT, 155, 0, String());
            AddEditText(UI_LABEL + i, BFH_SCALEFIT, 140); AddEditText(UI_LABEL_EN + i, BFH_SCALEFIT, 160);
            AddButton(UI_AUTO + i, BFH_SCALEFIT, 45, 0, T("自动", "Auto"));
            AddButton(UI_STYLE + i, BFH_SCALEFIT, 65, 0, String()); AddButton(UI_SUBMENU + i, BFH_SCALEFIT, 90, 0, String());
            AddButton(UI_UP + i, BFH_SCALEFIT, 35, 0, _rows[i].radial < 0 ? "↑"_s : "—"_s);
            AddButton(UI_DOWN + i, BFH_SCALEFIT, 35, 0, _rows[i].radial < 0 ? "↓"_s : "—"_s);
            AddButton(UI_REMOVE + i, BFH_SCALEFIT, 55, 0, _rows[i].radial < 0 ? T("移除", "Remove") : String("—"));
            GroupEnd(); GroupWeightsLoad(UI_ROW_GROUP + i, columns);
        }
    }
    void RebuildRows()
    {
        _hover = -1; LayoutFlushGroup(UI_ROWS); BuildRows(); LayoutChanged(UI_ROWS); FillRows();
    }
    void BuildToolbar()
    {
        GroupBorderSpace(12, 10, 12, 6); GroupSpace(4, 6);
        GroupBegin(70, BFH_SCALEFIT | BFV_TOP, 5, 1, String(), 0); GroupSpace(8, 0);
        AddButton(UI_SAVE, BFH_LEFT, 130, 0, T("保存并应用", "Save and Apply"));
        AddButton(UI_RESET, BFH_LEFT, 160, 0, T("当前菜单恢复默认", "Reset This Menu"));
        AddButton(UI_COMMANDS, BFH_LEFT, 130, 0, T("使用说明", "Help"));
        AddButton(UI_EXPORT, BFH_LEFT, 130, 0, T("导出配置…", "Export Config…"));
        AddButton(UI_IMPORT, BFH_LEFT, 130, 0, T("导入配置…", "Import Config…")); GroupEnd();
        AddStaticText(UI_STATUS, BFH_SCALEFIT, 0, 0, String(), 0);
    }
    void RebuildContent()
    {
        _hover = -1; LayoutFlushGroup(UI_TOOLBAR); BuildToolbar(); LayoutChanged(UI_TOOLBAR);
        LayoutFlushGroup(UI_ROOT); BuildContent(); LayoutChanged(UI_ROOT); RebuildRows(); FillGlobal();
    }
    void BuildContent()
    {
        SetTitle(PluginVersionTitle(_draft.language));
        GroupBorderSpace(12, 12, 12, 6);
        GroupSpace(4, 6);
        GroupBegin(20, BFH_LEFT | BFV_TOP, 4, 1, String(), 0); GroupSpace(14, 0);
        AddStaticText(0, BFH_LEFT, 0, 0, "界面语言 / Language"_s, 0);
        AddComboBox(UI_LANGUAGE, BFH_LEFT, 250);
        AddChild(UI_LANGUAGE, 0, T("跟随 C4D", "Follow Cinema 4D"));
        AddChild(UI_LANGUAGE, 1, "中文"_s); AddChild(UI_LANGUAGE, 2, "English"_s);
        AddCheckbox(UI_ENABLED, BFH_LEFT, 0, 0, T("启用视图右键滑动菜单", "Enable Viewport Marking Menu"));
        AddCheckbox(UI_KEEP_CLICK, BFH_LEFT, 0, 0, T("普通右键短按：保留 C4D 原生菜单", "Short RMB Click: Keep Native Context Menu")); GroupEnd();
        GroupBegin(21, BFH_SCALEFIT, 8, 1, String(), 0);
        AddStaticText(0, BFH_LEFT, 0, 0, T("中心取消区 (px)", "Cancel Radius (px)"), 0); AddEditNumberArrows(UI_DEADZONE, BFH_LEFT, 65);
        AddStaticText(0, BFH_LEFT, 0, 0, T("菜单半径 (px)", "Menu Radius (px)"), 0); AddEditNumberArrows(UI_RADIUS, BFH_LEFT, 65);
        AddStaticText(0, BFH_LEFT, 0, 0, T("显示延迟 (ms)", "Display Delay (ms)"), 0); AddEditNumberArrows(UI_DELAY, BFH_LEFT, 65);
        AddStaticText(0, BFH_LEFT, 0, 0, T("背景透明度 (%)", "Background Transparency (%)"), 0); AddEditNumberArrows(UI_TRANSPARENCY, BFH_LEFT, 65);
        GroupEnd(); AddSeparatorH(0);
        GroupBegin(29, BFH_SCALEFIT | BFV_TOP, 3, 1, String(), 0); GroupSpace(18, 0);
        AddButton(UI_DEFAULT_STYLE, BFH_LEFT, 170, 0, T("统一按钮样式…", "Default Button Style…"));
        GroupBegin(26, BFH_LEFT | BFV_CENTER, 2, 1, String(), 0);
        AddStaticText(0, BFH_LEFT, 0, 0, T("右键组合", "Mouse Shortcut"), 0);
        AddComboBox(UI_PROFILE, BFH_LEFT, 300);
        for (Int32 p = 0; p < 3; ++p) AddChild(UI_PROFILE, p, ProfileName(p, _draft.language)); GroupEnd();
        AddCheckbox(UI_PROFILE_ENABLED, BFH_LEFT | BFV_CENTER, 0, 0, T("启用当前这套菜单", "Enable This Menu"));
        GroupEnd();
        GroupBegin(30, BFH_LEFT | BFV_TOP, 8, 1, String(), 0); GroupSpace(12, 0);
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("编辑模式", "Edit Modes"), 0);
        for (Int32 m = 0; m < kConfigurationModeCount; ++m) AddCheckbox(UI_MODE + m, BFH_LEFT | BFV_CENTER, 0, 0, ModeName(m, _draft.language));
        AddStaticText(0, BFH_LEFT | BFV_CENTER, 0, 0, T("预览模式", "Preview Mode"), 0);
        AddComboBox(UI_PREVIEW_MODE, BFH_LEFT | BFV_CENTER, 180); GroupEnd();
        GroupBegin(23, BFH_LEFT | BFV_TOP, 4, 1, String(), 0); GroupSpace(6, 0);
        AddButton(UI_ADD, BFH_LEFT, 130, 0, T("添加按钮", "Add Button"));
        AddButton(UI_PREVIEW, BFH_LEFT, 130, 0, T("预览菜单", "Preview Menu"));
        AddButton(UI_CLOSE_PREVIEW, BFH_LEFT, 130, 0, T("关闭预览", "Close Preview"));
        AddButton(UI_LIBRARY, BFH_LEFT, 200, 0, T("管理二级菜单组合…", "Manage Saved Submenus…")); GroupEnd();
        AddSeparatorH(0);
    }
    void FillGlobal()
    {
        SetBool(UI_ENABLED, _draft.enabled); SetBool(UI_KEEP_CLICK, _draft.keepClick);
        SetInt32(UI_LANGUAGE, _draft.language); SetInt32(UI_PROFILE, _profile);
        SetInt32(UI_DEADZONE, _draft.deadZone, 12, 80); SetInt32(UI_RADIUS, _draft.radius, 70, 240);
        SetInt32(UI_DELAY, _draft.delay, 0, 600); SetInt32(UI_TRANSPARENCY, _draft.transparency, 0, 100);
        FillModes(); FillRows();
    }
public:
    ~SettingsDialog() override { ShutdownChildren(); }
    Bool CreateLayout() override
    {
        // Preserve in-flight edits when C4D recreates layout during docking/undocking;
        // reload from g_settings only when opening fresh with no unsaved draft.
        if (!_snapshot.initialized || !_snapshot.Changed(_draft, _editing))
        {
            if (g_settings) _draft = *g_settings;
            _editing.Load(_draft);
            _previewMode = DocumentMode(GetActiveDocument());
            _editing.selected = 1 << _previewMode;
            _snapshot = EditorSnapshot();
        }
        _rowBackground = DialogColor(*this, COLOR_BG);
        _pickerOpen = false; _ready = false; DialogLanguage(_draft.language);
        GroupBegin(UI_FRAME, BFH_SCALEFIT | BFV_SCALEFIT, 1, 0, String(), 0);
        GroupBegin(UI_TOOLBAR, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0); BuildToolbar(); GroupEnd();
        GroupBegin(UI_ROOT, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0); BuildContent(); GroupEnd();
        ScrollGroupBegin(UI_PAGE, BFH_SCALEFIT | BFV_SCALEFIT, SCROLLGROUP_VERT | SCROLLGROUP_HORIZ, 0, SizePix(180));
        GroupBegin(UI_ROWS, BFH_SCALEFIT | BFV_TOP, 1, 0, String(), 0); GroupBorderSpace(12, 0, 12, 12); GroupSpace(0, 3);
        BuildRows(); GroupEnd(); GroupEnd(); GroupEnd(); return true;
    }
    Bool InitValues() override
    {
        FillGlobal();
        if (!_snapshot.initialized) _snapshot.Capture(_draft, _editing);
        _ready = true; EditingStatus(); SetTimer(100); Timer(BaseContainer());
        return true;
    }
    Bool AskClose() override
    {
        if (!ChildrenFinished()) return true;
        ReadRows(); ReadGlobal();
        if (!_snapshot.Changed(_draft, _editing))
        {
            _snapshot = EditorSnapshot();
            StopPreview(); ShutdownChildren(); return false;
        }
        UnsavedDialog question(_draft.language, false);
        _pickerOpen = true; question.Open(DLG_TYPE::MODAL, 0, -1, -1, 560, 130); _pickerOpen = false;
        if (question.Choice() == kCancelClose) return true;
        if (question.Choice() == kSaveClose && !CommitDraft()) return true;
        _snapshot = EditorSnapshot();
        StopPreview(); ShutdownChildren(); return false;
    }
    void Timer(const BaseContainer&) override
    {
        if (!_pickerOpen) UpdateHover();
        Enable(UI_CLOSE_PREVIEW, g_previewActive);
    }
    Bool Command(Int32 id, const BaseContainer&) override
    {
        if (!_ready) return true;
        if (id == UI_LANGUAGE)
        { ReadRows(); ReadGlobal(); DialogLanguage(_draft.language); RebuildContent(); EditingStatus(); }
        else if (id == UI_PROFILE)
        { ReadRows(); GetInt32(UI_PROFILE, _profile); _profile = ClampValue(_profile, 0, 2); RebuildRows(); EditingStatus(); }
        else if (id >= UI_MODE && id <= UI_MODE + kAllModes)
        {
            ReadRows(); Int32 mask = 0;
            if (id == UI_MODE + kAllModes) { Bool all = false; GetBool(id, all); mask = all ? kEveryModeMask : 0; }
            else for (Int32 m = 0; m < kModeCount; ++m) { Bool checked = false; GetBool(UI_MODE + m, checked); if (checked) mask |= 1 << m; }
            _editing.selected = mask; FillModes(); RebuildRows(); EditingStatus();
        }
        else if (id == UI_PREVIEW_MODE)
        {
            ReadRows(); GetInt32(UI_PREVIEW_MODE, _previewMode); _previewMode = ClampValue(_previewMode, 0, kModeCount - 1);
            if (!_editing.selected) RebuildRows(); EditingStatus();
        }
        else if (id == UI_PROFILE_ENABLED)
        {
            Bool enabled = false; GetBool(id, enabled);
            for (Int32 m = 0; m < kModeCount; ++m) if (_editing.Selected(m)) _editing.menus[m][_profile].enabled = enabled;
            FillRows();
        }
        else if (id == UI_LIBRARY)
        {
            ReadRows(); ReadGlobal(); const auto before = _draft.submenuLibrary;
            OpenChild(std::unique_ptr<LibraryDialog>(new LibraryDialog(_draft)), 900, 460, [this, before](LibraryDialog& dialog)
            {
                if (!CanUpdateLibrary(before, dialog.Library(), _draft.submenuLibrary)) return EditorConflict(_draft.language);
                UpdateLibrary(before, dialog.Library(), _draft.submenuLibrary);
                Status(T("预设草稿已更新，点击“保存并应用”后保存。", "Preset draft updated. Save and Apply to store it.")); return true;
            });
        }
        else if (id == UI_ADD) { ReadRows(); _editing.Add(_profile, Slot(), kMaxExtraButtons); RebuildRows(); EditingStatus(); }
        else if (id >= UI_REMOVE && id < UI_REMOVE + RowCount())
        { ReadRows(); _editing.Remove(_profile, _rows[id - UI_REMOVE]); RebuildRows(); }
        else if ((id >= UI_UP && id < UI_UP + RowCount()) || (id >= UI_DOWN && id < UI_DOWN + RowCount()))
        { ReadRows(); const Bool up = id < UI_DOWN; _editing.Move(_profile, _rows[id - (up ? UI_UP : UI_DOWN)], up ? -1 : 1); RebuildRows(); }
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
                    Status(T("已粘贴到所选模式的对应按钮，保存并应用后生效。", "Pasted into the matching buttons in selected modes. Save and Apply to use it."));
                }
            }
            else if (choice.action == kSearchCommands)
                OpenChild(std::unique_ptr<CommandSearchDialog>(new CommandSearchDialog(_draft.language)), 1040, 640,
                    [this, target](CommandSearchDialog& dialog) { return ApplyChoice(target, {dialog.Value(), -1, 0}); });
            else if (choice.action == kEnterCommandId)
                OpenChild(std::unique_ptr<CommandIdDialog>(new CommandIdDialog(representative.action, representative.subId, _draft.language)), 540, 210,
                    [this, target](CommandIdDialog& dialog) { return ApplyChoice(target, {dialog.Action(), -1, dialog.SubId()}); });
            else ApplyChoice(target, choice);
        }
        else if (id >= UI_AUTO && id < UI_AUTO + RowCount())
        { const Int32 i = id - UI_AUTO; ReadNames(i); PatchRow(i, [](Slot& slot) { slot.autoName = true; slot.label = String(); slot.labelEn = String(); }); FillRow(i); }
        else if ((id >= UI_LABEL && id < UI_LABEL + RowCount()) || (id >= UI_LABEL_EN && id < UI_LABEL_EN + RowCount()))
        { ReadNames(id - (id < UI_LABEL_EN ? UI_LABEL : UI_LABEL_EN)); }
        else if (id == UI_PREVIEW)
        { ReadRows(); ReadGlobal(); Settings preview; _editing.BuildApplied(_draft, preview); ShowPreview(preview, _profile, -1, _previewMode); }
        else if (id == UI_CLOSE_PREVIEW) StopPreview();
        else if (id >= UI_SUBMENU && id < UI_SUBMENU + RowCount())
        {
            ReadRows(); ReadGlobal(); const Int32 i = id - UI_SUBMENU;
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
                    UpdateLibrary(libraryBefore, dialog.Library(), _draft.submenuLibrary); RebuildRows(); return true;
                });
            }
        }
        else if (id == UI_DEFAULT_STYLE)
        {
            ReadRows(); ReadGlobal(); const ButtonStyle initial = _draft.style;
            OpenChild(std::unique_ptr<ButtonStyleDialog>(new ButtonStyleDialog(initial, initial, false, false, _draft.language, T("统一按钮样式", "Default Button Style"))), 560, 560,
                [this, initial](ButtonStyleDialog& dialog) { ApplyStyleChanges(initial, dialog.Value(), _draft.style); return true; });
        }
        else if (id >= UI_STYLE && id < UI_STYLE + RowCount())
        {
            ReadRows(); ReadGlobal(); const Int32 i = id - UI_STYLE; const Slot before = Row(i);
            const ButtonStyle initial = before.overrideStyle ? before.style : _draft.style;
            const CapturedMenuTarget<Slot> target(_editing, _profile, _rows[i]);
            OpenChild(std::unique_ptr<ButtonStyleDialog>(new ButtonStyleDialog(initial, _draft.style, true, !before.overrideStyle, _draft.language, T("按钮样式 · ", "Button Style · ") + SlotName(before, _draft.language))), 560, 590,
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
        else if (id == UI_SAVE) CommitDraft();
        else if (id == UI_EXPORT)
        {
            ReadRows(); ReadGlobal(); Settings applied; if (!AppliedDraft(applied)) return true;
            Filename path("C4D-Marking-Menu.c4dmenu"_s);
            if (path.FileSelect(FILESELECTTYPE::ANYTHING, FILESELECT::SAVE, T("导出全部模式配置", "Export All Mode Settings"), "c4dmenu"_s))
                Status(ExportConfiguration(path, applied) ? T("全部模式、样式和预设已导出。", "All modes, styles and presets exported.") :
                    T("导出失败，请检查文件位置。", "Export failed. Check the file location."));
        }
        else if (id == UI_IMPORT)
        {
            if (!ChildrenFinished()) return true;
            Filename path;
            if (path.FileSelect(FILESELECTTYPE::ANYTHING, FILESELECT::LOAD, T("导入菜单配置", "Import Menu Settings"), "c4dmenu"_s))
            {
                Settings imported;
                if (!ImportConfiguration(path, imported)) { Status(T("导入失败：文件无效或版本不兼容。原草稿保留。", "Import failed. Invalid or unsupported file. Current draft retained.")); return true; }
                StopPreview(); _draft = imported; _editing.Load(_draft); RebuildContent();
                Status(T("已导入草稿，检查后保存并应用。", "Imported into draft. Review, then Save and Apply."));
            }
        }
        else if (id == UI_RESET)
        {
            if (!ChildrenFinished()) return true;
            ReadRows(); Settings defaults; Defaults(defaults);
            for (Int32 m = 0; m < kModeCount; ++m) if (_editing.Selected(m)) _editing.menus[m][_profile] = ModeMenu(defaults, m, _profile);
            RebuildRows(); Status(T("所选模式的当前菜单已恢复默认，保存后生效。", "This shortcut was reset in the selected modes. Save to apply."));
        }
        else if (id == UI_COMMANDS)
            MessageDialog(T("勾选模式自动载入；多选时只同步实际修改。下方按钮按身份对应，各模式可以独立排序。\n点击“功能”使用分类、编辑模式切换、命令搜索或命令 ID 绑定功能。\n不同子项的二级菜单请单选模式后编辑。",
                "Modes load automatically. Multi-mode editing shares only actual changes. Lower buttons retain their identities across separate ordering.\nUse Function categories, Edit Mode Switch, Search, or Enter Command ID to bind functions.\nSelect one mode to edit differing submenu contents."));
        return true;
    }
};

class SettingsCommand : public CommandData
{
    SettingsDialog _dialog;
public:
    Bool Execute(BaseDocument*, GeDialog*) override { return _dialog.Open(DLG_TYPE::ASYNC, kSettingsId, -1, -1, 1260, 760); }
    Bool RestoreLayout(void* secret) override { return _dialog.RestoreLayout(kSettingsId, 0, secret); }
};
}
#endif
