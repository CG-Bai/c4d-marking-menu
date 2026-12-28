// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_SETTINGS_MODEL_H
#define MARKING_SETTINGS_MODEL_H
#include "sdk_compat.h"
#include "plugin_ids.h"
#include "trigger_binding.h"
#include "window_context.h"
#include "modelingids.h"
#include "c4d_fielddata.h"
#include "command_names_generated.h"
#include "native_menu_presets_generated.h"
#include "c4d_resource.h"
#include "menu_layout.h"
#include "configuration_logic.h"
#include "default_configuration_generated.h"
#include <cstring>
#include <cmath>
#include <vector>
#include <algorithm>
#include <string_view>
#include <unordered_map>

namespace marking
{
using namespace cinema;
constexpr Int32 kPoints = -1, kEdges = -2, kPolygons = -3, kModel = -4, kObject = -5;
constexpr Int32 kCustom = 1, kMaxExtraButtons = 32;
constexpr Int32 kSubmenu = -6, kFields = -7, kMaxSubmenuButtons = 128;
constexpr Int32 kMaxLibraryMenus = 64, kMaxPrimaryPresets = 64, kMaxShortcutSets = 64;
constexpr Int32 kLibraryChoice = 2000000000;
inline Bool IsSubmenu(Int32 action) { return action == kSubmenu || NativePreset(action) != nullptr; }
constexpr Int32 growSelectionCommand = 12558, shrinkSelectionCommand = 12559;

inline Vector DefaultSetAccent(Int32 index)
{
    static const Vector kPalette[] = {
        Vector(0.20, 0.55, 0.85), // Blue (RMB)
        Vector(0.82, 0.45, 0.17), // Orange (Ctrl+RMB)
        Vector(0.25, 0.67, 0.43), // Green (Shift+RMB)
        Vector(0.58, 0.36, 0.82), // Purple
        Vector(0.18, 0.68, 0.72), // Teal
        Vector(0.82, 0.32, 0.42), // Coral
        Vector(0.76, 0.62, 0.18), // Gold
        Vector(0.36, 0.48, 0.86)  // Indigo
    };
    const Int32 count = static_cast<Int32>(sizeof(kPalette) / sizeof(kPalette[0]));
    return kPalette[(index >= 0 ? index : 0) % count];
}

struct ButtonStyle
{
    Bool autoWidth = true, icons = true, profileAccent = true, iconsFollowFont = true;
    Int32 width = 120, height = 32, fontSize = 13, iconSize = 18, padding = 12, corner = 7;
    Int32 iconReferenceFont = 13;
    Vector background = Vector(0.15, 0.16, 0.18), foreground = Vector(0.93), border = Vector(0.32, 0.34, 0.38);
    Vector highlight = Vector(0.20, 0.55, 0.85);
};
inline Int32 EffectiveIconSize(const ButtonStyle& s)
{
    return ScaledIconSize(s.iconSize, s.iconReferenceFont, s.fontSize, s.iconsFollowFont);
}
struct Slot
{
    Int32 action = 0, subId = 0;
    Int32 uid = 0; // Stable identity of a lower button across mode copies.
    String label, labelEn;
    Bool autoName = true;
    Bool overrideStyle = false;
    ButtonStyle style;
    Int32 columns = 2;
    std::vector<Slot> children;
};
inline Int32 CountRadialMask(Int32 mask)
{
    Int32 n = 0;
    for (Int32 r = 0; r < 8; ++r) if (mask & (1 << r)) ++n;
    return n;
}
struct Profile
{
    Bool enabled = true;
    Int32 radialMask = 0xFF; // Bit r (0..7) = whether compass direction r is present.
    Int32 lowerColumns = 1;  // 1..4 columns for lower button stack.
    Slot slots[8];
    std::vector<Slot> extras;
};
struct ShortcutSet
{
    Int32 uid = 0;
    String nameZh, nameEn;
    TriggerBinding trigger;
    Vector accent = Vector(0.20, 0.55, 0.85);
    Int32 windowMask = kWinViewport; // Single TriggerWindowBit this shortcut set belongs to.
    Profile modes[kModeCount];
};
struct PrimaryPreset
{
    String label, labelEn;
    Int32 radialMask = 0xFF;
    Int32 lowerColumns = 1;
    Slot slots[8];
    std::vector<Slot> extras;
};
struct Settings
{
    Bool enabled = true, keepClick = true;
    Int32 deadZone = 24, radius = 100, delay = 140;
    Int32 language = 0; // 0 follows C4D, 1 Chinese, 2 English.
    Int32 transparency = 20;
    Int32 addedWindowsMask = kWinViewport; // C4D windows added in Column 1 (bitmask of TriggerWindowBit).
    Int32 windowMask = kWinViewport;       // Enabled subset of addedWindowsMask (ON/OFF switch in Column 1).
    Int32 keepClickMask = kWinAll;         // Per-window native RMB context menu switch (bitmask of TriggerWindowBit).
    Bool autoCheckUpdate = true;
    Int64 lastUpdateCheckEpoch = 0;
    String skippedUpdateVersion;
    Float splitWeight[4] = {13.0, 15.0, 24.0, 48.0};
    ButtonStyle style;
    std::vector<ShortcutSet> shortcutSets;
    std::vector<Slot> submenuLibrary;
    std::vector<PrimaryPreset> primaryLibrary;

    Settings()
    {
        shortcutSets.resize(3);
        for (Int32 i = 0; i < 3; ++i)
        {
            shortcutSets[i].uid = i + 1;
            shortcutSets[i].trigger = DefaultTriggerForIndex(i);
            shortcutSets[i].accent = DefaultSetAccent(i);
            shortcutSets[i].windowMask = kWinViewport;
        }
    }
};

inline void EnsureShortcutSets(Settings& settings)
{
    if (settings.shortcutSets.empty())
    {
        ShortcutSet fallback;
        fallback.uid = 1;
        fallback.trigger = DefaultTriggerForIndex(0);
        fallback.accent = DefaultSetAccent(0);
        fallback.windowMask = kWinViewport;
        settings.shortcutSets.push_back(std::move(fallback));
    }
    Int32 maxUid = 0;
    for (const auto& set : settings.shortcutSets) maxUid = Max(maxUid, set.uid);
    std::vector<Int32> seen;
    settings.addedWindowsMask &= kWinAll;
    for (Int32 i = 0; i < static_cast<Int32>(settings.shortcutSets.size()); ++i)
    {
        auto& set = settings.shortcutSets[i];
        set.trigger = NormalizeTrigger(set.trigger);
        set.windowMask = SingleWindowBit(set.windowMask);
        settings.addedWindowsMask |= set.windowMask;
        if (set.uid <= 0 || std::find(seen.begin(), seen.end(), set.uid) != seen.end()) set.uid = ++maxUid;
        seen.push_back(set.uid);
    }
    if (settings.addedWindowsMask == 0) settings.addedWindowsMask = kWinViewport;
    settings.windowMask &= settings.addedWindowsMask;
}

inline Bool KeepClickForWindow(const Settings& settings, Int32 windowBit)
{
    return (settings.keepClickMask & SingleWindowBit(windowBit)) != 0;
}

inline ShortcutSet MakeBlankWindowShortcutSet(Int32 windowBit, Int32 uid, Int32 colorSeed, const TriggerBinding& trigger = DefaultTriggerForIndex(0))
{
    ShortcutSet set;
    set.uid = uid;
    set.windowMask = SingleWindowBit(windowBit);
    set.trigger = NormalizeTrigger(trigger);
    set.accent = DefaultSetAccent(colorSeed);
    for (Int32 m = 0; m < kModeCount; ++m)
    {
        set.modes[m].enabled = true;
        set.modes[m].radialMask = 0;
        set.modes[m].lowerColumns = 1;
        set.modes[m].extras.clear();
    }
    return set;
}

inline Profile& ModeMenu(Settings& settings, Int32 mode, Int32 profile)
{
    EnsureShortcutSets(settings);
    const Int32 s = ClampValue(profile, 0, static_cast<Int32>(settings.shortcutSets.size()) - 1);
    const Int32 m = ClampValue(mode, 0, kModeCount - 1);
    return settings.shortcutSets[s].modes[m];
}
inline const Profile& ModeMenu(const Settings& settings, Int32 mode, Int32 profile)
{
    const Int32 s = ClampValue(profile, 0, Max(0, static_cast<Int32>(settings.shortcutSets.size()) - 1));
    const Int32 m = ClampValue(mode, 0, kModeCount - 1);
    return settings.shortcutSets[s].modes[m];
}
inline Int32 DocumentMode(const BaseDocument* document)
{
    return document ? ModeContextFor(document->GetMode(), Mpoints, Medges, Mpolygons) : kObjectMode;
}
inline Bool g_hostChinese = false;
inline UInt64 g_settingsRevision = 1;
inline Settings* g_factoryDefaults = nullptr;
struct InputStatus { Int32 rightClicks = 0; String resultZh, resultEn; };
extern Settings* g_settings;
extern InputStatus* g_inputStatus;
extern Bool g_previewActive;
void ShowPreview(const Settings& settings, Int32 profile, Int32 parent = -1, Int32 mode = kObjectMode);
void StopPreview();

inline Bool Chinese(Int32 language)
{
    return language == 1 || (language == 0 && g_hostChinese);
}
inline String Text(const Char* zh, const Char* en, Int32 language)
{
    return String(Chinese(language) ? zh : en);
}
inline String PluginVersionTitle(Int32 language)
{
    return Text("C4D 右键滑动菜单 v", "C4D Marking Menu v", language) + String(kPluginVersion) + Text(" · 设置", " · Settings", language);
}
inline String TriggerText(const TriggerBinding& trigger, Int32 language)
{
    const std::string formatted = FormatTriggerBinding(trigger, Chinese(language));
    return String(formatted.c_str());
}
inline String WindowScopeText(Int32 windowMask, Int32 language)
{
    const std::string formatted = FormatWindowScopeShort(windowMask, Chinese(language));
    return String(formatted.c_str());
}
inline String ShortcutSetName(const ShortcutSet& set, Int32 language, Int32 index = -1)
{
    const String trig = TriggerText(set.trigger, language);
    const String& custom = Chinese(language) ? set.nameZh : set.nameEn;
    const String& fallback = Chinese(language) ? set.nameEn : set.nameZh;
    const String label = custom.IsPopulated() ? custom : fallback;
    String prefix = index >= 0 ? (String::IntToString(index + 1) + String(". ")) : String();
    if (label.IsPopulated()) return prefix + label + String(" (") + trig + String(")");
    return prefix + trig;
}
inline String ProfileName(const Settings& settings, Int32 index, Int32 language)
{
    if (index >= 0 && index < static_cast<Int32>(settings.shortcutSets.size()))
        return ShortcutSetName(settings.shortcutSets[index], language, index);
    return TriggerText(DefaultTriggerForIndex(index), language);
}
inline String PrimaryPresetName(const PrimaryPreset& preset, Int32 language)
{
    const String& primary = Chinese(language) ? preset.label : preset.labelEn;
    if (primary.IsPopulated()) return primary;
    const String& fallback = Chinese(language) ? preset.labelEn : preset.label;
    return fallback.IsPopulated() ? fallback : Text("未命名预设", "Untitled Preset", language);
}
inline void DetectHostLanguage()
{
    String extension, name;
    Bool current = false;
    for (Int32 i = 0; GeGetLanguage(i, &extension, &name, &current); ++i)
        if (current)
        {
            g_hostChinese = extension.SubStr(0, 2) == "zh"_s || extension == "cn"_s;
            return;
        }
    g_hostChinese = GetCommandName(14039) == "优化"_s;
}

struct Preset { Int32 action; const Char* zh; const Char* en; };
inline const Preset kModePresets[] = {
    {kPoints, "点模式", "Point Mode"},
    {kEdges, "边模式", "Edge Mode"},
    {kPolygons, "面模式", "Polygon Mode"},
    {kModel, "模型模式", "Model Mode"},
    {kObject, "对象模式", "Object Mode"}
};
inline const Preset kPresets[] = {
    {0, "未分配", "Unassigned"}, {kCustom, "自定义命令 ID", "Custom Command ID"},
    {kSubmenu, "自定义二级菜单", "Custom Submenu"},
    {kPoints, "点模式", "Point Mode"}, {kEdges, "边模式", "Edge Mode"},
    {kPolygons, "面模式", "Polygon Mode"}, {kModel, "模型模式", "Model Mode"}, {kObject, "对象模式", "Object Mode"},
    {ID_MODELING_MOVE, "移动", "Move"}, {ID_MODELING_SCALE, "缩放", "Scale"}, {ID_MODELING_ROTATE, "旋转", "Rotate"},
    {12236, "转为可编辑", "Make Editable"}, {14039, "优化", "Optimize"},
    {ID_MODELING_EXTRUDE_TOOL, "挤压", "Extrude"}, {ID_MODELING_EXTRUDE_INNER_TOOL, "内部挤压", "Inset"},
    {ID_XBEVELTOOL, "倒角", "Bevel"}, {ID_MODELING_WELD_TOOL, "焊接", "Weld"},
    {ID_MODELING_BRIDGE_TOOL, "桥接", "Bridge"}, {ID_MODELING_CLOSEHOLE_TOOL, "封闭多边形孔洞", "Close Polygon Hole"},
    {ID_MODELING_SLIDE_TOOL, "滑动", "Slide"}, {ID_MODELING_KNIFE_LINE, "线性切割", "Line Cut"},
    {ID_MODELING_KNIFE_PATH, "循环/路径切割", "Loop/Path Cut"}, {ID_MODELING_MELT_COMMAND, "消除", "Melt"},
    {ID_MODELING_LIVESELECTION, "实时选择", "Brush Selection"}, {ID_MODELING_RECTSELECTION, "框选", "Rectangle Selection"},
    {ID_MODELING_LOOP_TOOL, "循环选择", "Loop Selection"}, {ID_MODELING_RING_TOOL, "环状选择", "Ring Selection"},
    {ID_MODELING_FILL_SELECTION_TOOL, "填充选择", "Fill Selection"},
    {growSelectionCommand, "扩大选择", "Grow Selection"}, {shrinkSelectionCommand, "收缩选择", "Shrink Selection"},
    {ID_MODELING_SOFTSELECTION_TOGGLE_CMD, "切换软选择", "Toggle Soft Selection"}
};
// The 14 current built-in field objects, in the native palette's row order.
inline const Preset kFieldPresets[] = {
    {Flinear, "线性域", "Linear Field"}, {Fradial, "径向域", "Radial Field"},
    {Fspherical, "球体域", "Spherical Field"}, {Fbox, "立方体域", "Box Field"},
    {Fcylinder, "圆柱体域", "Cylinder Field"}, {Fcone, "圆锥体域", "Cone Field"},
    {Fcapsule, "胶囊体域", "Capsule Field"}, {Ftorus, "圆环域", "Torus Field"},
    {Frandom, "随机域", "Random Field"}, {Fshader, "着色器域", "Shader Field"},
    {Fsound, "声音域", "Sound Field"}, {Fformula, "公式域", "Formula Field"},
    {Fpython, "Python域", "Python Field"}, {Fgroup, "组域", "Group Field"}
};

inline std::vector<Slot> FieldButtons()
{
    std::vector<Slot> result;
    const auto add = [&](Int32 id)
    {
        if (!FindPlugin(id, PLUGINTYPE::OBJECT) || !GetCommandName(id).IsPopulated()) return;
        for (const auto& s : result) if (s.action == id) return;
        if (result.size() < kMaxSubmenuButtons) { Slot s; s.action = id; result.push_back(s); }
    };
    for (const auto& p : kFieldPresets) add(p.action);
    AutoAlloc<AtomArray> objects;
    if (objects && FilterPluginList(*objects, PLUGINTYPE::OBJECT, true))
        for (Int32 i = 0; i < objects->GetCount(); ++i)
        {
            BasePlugin* plugin = static_cast<BasePlugin*>(objects->GetIndex(i));
            if (plugin && (plugin->GetInfo() & OBJECT_FIELDOBJECT) &&
                !(plugin->GetInfo() & (PLUGINFLAG_HIDE | PLUGINFLAG_HIDEPLUGINMENU))) add(plugin->GetID());
        }
    return result;
}

inline Int32 NativeCommandId(const String& symbol)
{
    if (symbol.StartsWith("PLUGIN_CMD_"_s)) return symbol.SubStr(11, symbol.GetLength() - 11).ParseToInt32();
    static const auto kAliasMap = []() {
        std::unordered_map<std::string_view, Int32> table;
        table.reserve(sizeof(kNativeCommandAliases) / sizeof(kNativeCommandAliases[0]));
        for (const auto& alias : kNativeCommandAliases) table.emplace(alias.symbol, alias.id);
        return table;
    }();
    iferr (auto bytes = static_cast<const maxon::String&>(symbol).GetCString()) { return 0; }
    if (!bytes.GetFirst()) return 0;
    const auto found = kAliasMap.find(std::string_view(bytes.GetFirst()));
    return found != kAliasMap.end() ? found->second : 0;
}

inline Bool FindNativeMenu(const BaseContainer& source, const NativeMenuPreset& preset, BaseContainer& result, Int32 depth = 0)
{
    if (depth > 16) return false;
    const String title = source.GetString(MENURESOURCE_SUBTITLE);
    if (title == String(preset.symbol) || title == String(preset.zh) || title == String(preset.en)) { result = source; return true; }
    for (const auto& item : kNativeMenuTitles)
        if (std::strcmp(item.symbol, preset.symbol) == 0 && (title == String(item.zh) || title == String(item.en)))
        { result = source; return true; }
    BaseContainer copy = source; BrowseContainer browse(&copy); Int32 id = 0; GeData* data = nullptr;
    while (browse.GetNext(&id, &data))
        if (data && data->GetType() == DA_CONTAINER && FindNativeMenu(*data->GetContainer(), preset, result, depth + 1)) return true;
    return false;
}
inline void CollectMenuCommands(const BaseContainer& source, std::vector<Int32>& ids, Int32 depth = 0)
{
    if (depth > 16) return;
    BaseContainer copy = source; BrowseContainer browse(&copy); Int32 kind = 0; GeData* data = nullptr;
    while (browse.GetNext(&kind, &data))
    {
        if (!data) continue;
        if (kind == MENURESOURCE_COMMAND)
        {
            const Int32 id = data->GetType() == DA_LONG ? data->GetInt32() :
                (data->GetType() == DA_STRING ? NativeCommandId(data->GetString()) : 0);
            if (id > 0 && id != 100004788 && std::find(ids.begin(), ids.end(), id) == ids.end()) ids.push_back(id);
        }
        else if (data->GetType() == DA_CONTAINER && kind != MENURESOURCE_SEPARATOR) CollectMenuCommands(*data->GetContainer(), ids, depth + 1);
    }
}
inline std::vector<Slot> PresetButtons(Int32 action)
{
    if (action == kFields) return FieldButtons();
    std::vector<Slot> result;
    const NativeMenuPreset* preset = NativePreset(action); if (!preset) return result;
    std::vector<Int32> ids;
    BaseContainer native;
    for (const String& menu : {String("M_EDITOR"), String("M_OBJECT_MANAGER"), String("M_VIEW_WINDOW")})
        if (const BaseContainer* source = GetMenuResource(menu))
            if (FindNativeMenu(*source, *preset, native)) { CollectMenuCommands(native, ids); if (!ids.empty()) break; }
    if (ids.empty()) ids.assign(preset->commands, preset->commands + preset->count);
    for (Int32 id : ids)
        if (GetCommandName(id).IsPopulated() && result.size() < kMaxSubmenuButtons) { Slot s; s.action = id; result.push_back(s); }
    return result;
}
inline Int32 PresetColumns(Int32 count) { return count > 48 ? 4 : (count > 24 ? 3 : 2); }

inline String CleanCommandName(String name)
{
    if (!name.IsPopulated()) return name;
    iferr (auto bytes = static_cast<const maxon::String&>(name).GetCString()) { return name; }
    const Int32 prefix = static_cast<Int32>(MenuMarkerPrefix(bytes.GetFirst()));
    if (prefix) name = name.SubStr(prefix, name.GetLength() - prefix);
    iferr (name.Replace("&"_s, ""_s)) { return name; }
    if (name.EndsWith("..."_s)) name = name.SubStr(0, name.GetLength() - 3);
    if (name.EndsWith("…"_s)) name = name.SubStr(0, name.GetLength() - 1);
    return name;
}

inline String ActionName(Int32 action, Int32 language)
{
    if (action == kSubmenu) return Text("二级菜单", "Submenu", language);
    if (const NativeMenuPreset* p = NativePreset(action)) return CleanCommandName(Text(p->zh, p->en, language));

    static const auto kKnownIds = []() {
        std::unordered_map<Int32, Preset> table;
        table.reserve(256);
        for (const auto& p : kPresets) if (p.action != kCustom) table.emplace(p.action, p);
        for (const auto& p : kFieldPresets) table.emplace(p.action, p);
        for (const auto& p : kNativeCommandTitles) table.emplace(p.id, Preset{p.id, p.zh, p.en});
        return table;
    }();
    const auto byId = kKnownIds.find(action);
    if (byId != kKnownIds.end()) return CleanCommandName(Text(byId->second.zh, byId->second.en, language));
    if (action <= 0) return String();

    String native = CleanCommandName(GetCommandName(action));
    if (!native.IsPopulated()) return native;
    iferr (auto bytes = static_cast<const maxon::String&>(native).GetCString()) { return native; }
    if (!bytes.GetFirst()) return native;

    static const auto kBilingualLookup = []() {
        std::unordered_map<std::string_view, const CommandTitle*> table;
        table.reserve((sizeof(kCommandTitles) / sizeof(kCommandTitles[0])) * 2);
        for (const auto& p : kCommandTitles)
        {
            table.emplace(p.en, &p);
            table.emplace(p.zh, &p);
        }
        return table;
    }();
    const auto found = kBilingualLookup.find(std::string_view(bytes.GetFirst()));
    if (found != kBilingualLookup.end()) return Text(found->second->zh, found->second->en, language);
    return native;
}

inline String SlotName(const Slot& slot, Int32 language)
{
    const String& custom = Chinese(language) ? slot.label : slot.labelEn;
    if (!slot.autoName && custom.IsPopulated()) return custom;
    String name = ActionName(slot.action, language);
    return name.IsPopulated() ? name : Text("无效命令 ID", "Invalid Command ID", language);
}
inline String ModeName(Int32 index, Int32 language)
{
    const Char* zh[] = {"点模式", "边模式", "多边形模式", "对象模式", "所有模式"};
    const Char* en[] = {"Point Mode", "Edge Mode", "Polygon Mode", "Object Mode", "All Modes"};
    return Text(zh[ClampValue(index, 0, kConfigurationModeCount - 1)], en[ClampValue(index, 0, kConfigurationModeCount - 1)], language);
}
inline Bool ValidSlot(const Slot& s)
{
    if (IsSubmenu(s.action))
    {
        for (const auto& child : s.children)
            if (IsSubmenu(child.action) || !ValidSlot(child)) return false;
        return true;
    }
    return s.action >= kObject && s.action != kCustom;
}
inline Bool ValidProfileSlots(const Profile& p)
{
    if (p.extras.size() > kMaxExtraButtons) return false;
    for (const auto& slot : p.slots) if (!ValidSlot(slot)) return false;
    for (const auto& slot : p.extras) if (!ValidSlot(slot)) return false;
    return true;
}
inline Bool StoreSubmenu(Settings& settings, Slot menu, const String& zh, const String& en)
{
    if (!IsSubmenu(menu.action) || !ValidSlot(menu) || menu.children.size() > kMaxSubmenuButtons ||
        zh.GetLength() > 512 || en.GetLength() > 512) return false;
    return UpsertSubmenuPreset(settings.submenuLibrary, std::move(menu), zh, en, kSubmenu, kMaxLibraryMenus,
        zh.IsPopulated(), en.IsPopulated());
}
inline Bool RemoveSavedSubmenu(std::vector<Slot>& library, Int32 index)
{
    if (index < 0 || index >= static_cast<Int32>(library.size())) return false;
    library.erase(library.begin() + index); return true;
}
inline Bool StorePrimaryPreset(std::vector<PrimaryPreset>& library, const Profile& source, const String& zh, const String& en)
{
    if (!ValidProfileSlots(source) || zh.GetLength() > 512 || en.GetLength() > 512) return false;
    PrimaryPreset preset;
    preset.radialMask = source.radialMask & 0xFF;
    preset.lowerColumns = ClampValue(source.lowerColumns, 1, 4);
    for (Int32 i = 0; i < 8; ++i) preset.slots[i] = source.slots[i];
    preset.extras = source.extras;
    for (auto& extra : preset.extras) extra.uid = 0;
    return UpsertNamedPreset(library, std::move(preset), zh, en, kMaxPrimaryPresets, zh.IsPopulated(), en.IsPopulated());
}
inline Bool RenamePrimaryPreset(std::vector<PrimaryPreset>& library, Int32 index, const String& zh, const String& en)
{
    if (zh.GetLength() > 512 || en.GetLength() > 512) return false;
    return RenameNamedPresetAt(library, index, zh, en, zh.IsPopulated(), en.IsPopulated());
}
inline Bool RemovePrimaryPreset(std::vector<PrimaryPreset>& library, Int32 index)
{
    if (index < 0 || index >= static_cast<Int32>(library.size())) return false;
    library.erase(library.begin() + index); return true;
}
inline String DirectionName(Int32 index, Int32 language)
{
    const Char* zh[] = {"↑ 上", "↗ 右上", "→ 右", "↘ 右下", "↓ 下", "↙ 左下", "← 左", "↖ 左上"};
    const Char* en[] = {"↑ Up", "↗ Up Right", "→ Right", "↘ Down Right", "↓ Down", "↙ Down Left", "← Left", "↖ Up Left"};
    return Text(zh[index], en[index], language);
}
inline BaseContainer EncodeStyle(const ButtonStyle& s)
{
    BaseContainer bc;
    bc.SetBool(1, s.autoWidth); bc.SetBool(2, s.icons); bc.SetBool(3, s.profileAccent);
    bc.SetInt32(4, s.width); bc.SetInt32(5, s.height); bc.SetInt32(6, s.fontSize);
    bc.SetInt32(7, s.iconSize); bc.SetInt32(8, s.padding); bc.SetInt32(9, s.corner);
    bc.SetVector(10, s.background); bc.SetVector(11, s.foreground); bc.SetVector(12, s.border); bc.SetVector(13, s.highlight);
    bc.SetBool(14, s.iconsFollowFont); bc.SetInt32(15, s.iconReferenceFont);
    return bc;
}
inline Vector UiColor(Vector c)
{
    for (Int32 i = 0; i < 3; ++i) c[i] = std::isfinite(c[i]) ? ClampValue(c[i], 0.0, 1.0) : 0.0;
    return c;
}
inline ButtonStyle DecodeStyle(const BaseContainer& bc)
{
    ButtonStyle s;
    s.autoWidth = bc.GetBool(1, true); s.icons = bc.GetBool(2, true); s.profileAccent = bc.GetBool(3, true);
    s.width = ClampValue(bc.GetInt32(4, 120), 44, 480); s.height = ClampValue(bc.GetInt32(5, 32), 24, 96);
    s.fontSize = ClampValue(bc.GetInt32(6, 13), 10, 28); s.iconSize = ClampValue(bc.GetInt32(7, 18), 12, 64);
    s.iconsFollowFont = bc.GetBool(14, true); s.iconReferenceFont = ClampValue(bc.GetInt32(15, 13), 10, 28);
    s.padding = ClampValue(bc.GetInt32(8, 12), 6, 32); s.corner = ClampValue(bc.GetInt32(9, 7), 0, 48);
    s.background = UiColor(bc.GetVector(10, s.background)); s.foreground = UiColor(bc.GetVector(11, s.foreground));
    s.border = UiColor(bc.GetVector(12, s.border)); s.highlight = UiColor(bc.GetVector(13, s.highlight));
    return s;
}
inline void ApplyStyleChanges(const ButtonStyle& before, const ButtonStyle& after, ButtonStyle& target)
{
#define MARKING_STYLE_FIELD(field) if (before.field != after.field) target.field = after.field
    MARKING_STYLE_FIELD(autoWidth); MARKING_STYLE_FIELD(icons); MARKING_STYLE_FIELD(profileAccent); MARKING_STYLE_FIELD(iconsFollowFont);
    MARKING_STYLE_FIELD(width); MARKING_STYLE_FIELD(height); MARKING_STYLE_FIELD(fontSize); MARKING_STYLE_FIELD(iconSize);
    MARKING_STYLE_FIELD(padding); MARKING_STYLE_FIELD(corner); MARKING_STYLE_FIELD(iconReferenceFont);
    MARKING_STYLE_FIELD(background); MARKING_STYLE_FIELD(foreground); MARKING_STYLE_FIELD(border); MARKING_STYLE_FIELD(highlight);
#undef MARKING_STYLE_FIELD
}
inline BaseContainer EncodeSlot(const Slot& slot)
{
    BaseContainer bc;
    bc.SetInt32(1, slot.action); bc.SetInt32(2, slot.subId); bc.SetString(3, slot.label);
    bc.SetString(4, slot.labelEn); bc.SetBool(5, slot.autoName);
    bc.SetBool(6, slot.overrideStyle); bc.SetContainer(7, EncodeStyle(slot.style));
    const Int32 count = Min(static_cast<Int32>(slot.children.size()), kMaxSubmenuButtons);
    bc.SetInt32(8, count); bc.SetInt32(10, slot.columns); bc.SetInt32(11, slot.uid);
    for (Int32 i = 0; i < count; ++i)
    {
        Slot child = slot.children[i]; child.children.clear();
        if (IsSubmenu(child.action)) child.action = 0;
        bc.SetContainer(100 + i, EncodeSlot(child));
    }
    return bc;
}
inline Slot DecodeSlot(const BaseContainer& bc, Int32 schema, Int32 depth = 0)
{
    Slot slot;
    slot.action = bc.GetInt32(1);
    if (slot.action < kObject && !(depth == 0 && ((schema >= 5 && IsSubmenu(slot.action)) ||
        (schema == 4 && (slot.action == kSubmenu || slot.action == kFields))))) slot.action = 0;
    slot.subId = Max(0, bc.GetInt32(2)); slot.uid = ClampValue(bc.GetInt32(11), 0, 1000000000);
    slot.label = bc.GetString(3);
    if (schema == 1) { slot.labelEn = slot.label; slot.autoName = !slot.label.IsPopulated(); }
    else { slot.labelEn = bc.GetString(4); slot.autoName = bc.GetBool(5, true); }
    slot.overrideStyle = schema >= 3 && bc.GetBool(6);
    if (schema >= 3) if (const BaseContainer* style = bc.GetContainerInstance(7)) slot.style = DecodeStyle(*style);
    slot.columns = ClampValue(bc.GetInt32(10, 2), 1, 4);
    if (schema >= 4 && depth == 0)
        for (Int32 i = 0; i < ClampValue(bc.GetInt32(8), 0, kMaxSubmenuButtons); ++i)
            if (const BaseContainer* child = bc.GetContainerInstance(100 + i)) slot.children.push_back(DecodeSlot(*child, schema, 1));
    return slot;
}
inline BaseContainer EncodeProfile(const Profile& menu)
{
    BaseContainer profile;
    profile.SetBool(1, menu.enabled);
    profile.SetInt32(3, menu.radialMask & 0xFF);
    profile.SetInt32(4, ClampValue(menu.lowerColumns, 1, 4));
    for (Int32 i = 0; i < 8; ++i) profile.SetContainer(100 + i, EncodeSlot(menu.slots[i]));
    profile.SetInt32(2, static_cast<Int32>(menu.extras.size()));
    for (Int32 i = 0; i < static_cast<Int32>(menu.extras.size()); ++i) profile.SetContainer(200 + i, EncodeSlot(menu.extras[i]));
    return profile;
}
inline void DecodeProfile(const BaseContainer& profile, Int32 schema, Profile& menu)
{
    menu.enabled = profile.GetBool(1, true);
    menu.radialMask = profile.GetInt32(3, 0xFF) & 0xFF;
    menu.lowerColumns = ClampValue(profile.GetInt32(4, 1), 1, 4);
    menu.extras.clear();
    for (Int32 i = 0; i < 8; ++i)
        if (const BaseContainer* slot = profile.GetContainerInstance(100 + i)) menu.slots[i] = DecodeSlot(*slot, schema);
    const Int32 count = schema == 1 ? 0 : ClampValue(profile.GetInt32(2), 0, kMaxExtraButtons);
    for (Int32 i = 0; i < count; ++i)
        if (const BaseContainer* slot = profile.GetContainerInstance(200 + i)) menu.extras.push_back(DecodeSlot(*slot, schema));
}
inline BaseContainer EncodeShortcutSet(const ShortcutSet& set)
{
    BaseContainer bc;
    bc.SetInt32(1, set.uid);
    bc.SetString(2, set.nameZh);
    bc.SetString(3, set.nameEn);
    const TriggerBinding trig = NormalizeTrigger(set.trigger);
    bc.SetInt32(4, trig.mouse);
    bc.SetInt32(5, trig.modifiers);
    bc.SetInt32(6, trig.holdKeyVk);
    bc.SetVector(7, UiColor(set.accent));
    bc.SetInt32(8, SingleWindowBit(set.windowMask));
    for (Int32 m = 0; m < kModeCount; ++m) bc.SetContainer(100 + m, EncodeProfile(set.modes[m]));
    return bc;
}
inline ShortcutSet DecodeShortcutSet(const BaseContainer& bc, Int32 schema, Int32 index)
{
    ShortcutSet set;
    set.uid = ClampValue(bc.GetInt32(1, index + 1), 1, 1000000000);
    set.nameZh = bc.GetString(2);
    set.nameEn = bc.GetString(3);
    TriggerBinding trig;
    trig.mouse = bc.GetInt32(4, DefaultTriggerForIndex(index).mouse);
    trig.modifiers = bc.GetInt32(5, DefaultTriggerForIndex(index).modifiers);
    trig.holdKeyVk = bc.GetInt32(6, DefaultTriggerForIndex(index).holdKeyVk);
    set.trigger = NormalizeTrigger(trig);
    set.accent = UiColor(bc.GetVector(7, DefaultSetAccent(index)));
    const Int32 rawMask = bc.GetDataPointer(8) ? bc.GetInt32(8, kWinViewport) : kWinViewport;
    set.windowMask = SingleWindowBit(rawMask);
    for (Int32 m = 0; m < kModeCount; ++m)
        if (const BaseContainer* profile = bc.GetContainerInstance(100 + m)) DecodeProfile(*profile, schema, set.modes[m]);
    return set;
}
inline BaseContainer EncodePrimaryPreset(const PrimaryPreset& preset)
{
    BaseContainer bc;
    bc.SetString(1, preset.label);
    bc.SetString(2, preset.labelEn);
    Profile profile;
    profile.enabled = true;
    profile.radialMask = preset.radialMask & 0xFF;
    profile.lowerColumns = ClampValue(preset.lowerColumns, 1, 4);
    for (Int32 i = 0; i < 8; ++i) profile.slots[i] = preset.slots[i];
    profile.extras = preset.extras;
    for (auto& extra : profile.extras) extra.uid = 0;
    bc.SetContainer(10, EncodeProfile(profile));
    return bc;
}
inline PrimaryPreset DecodePrimaryPreset(const BaseContainer& bc, Int32 schema)
{
    PrimaryPreset preset;
    preset.label = bc.GetString(1);
    preset.labelEn = bc.GetString(2);
    if (const BaseContainer* p = bc.GetContainerInstance(10))
    {
        Profile decoded;
        DecodeProfile(*p, schema, decoded);
        preset.radialMask = decoded.radialMask & 0xFF;
        preset.lowerColumns = ClampValue(decoded.lowerColumns, 1, 4);
        for (Int32 i = 0; i < 8; ++i) preset.slots[i] = decoded.slots[i];
        preset.extras = std::move(decoded.extras);
        for (auto& extra : preset.extras) extra.uid = 0;
    }
    return preset;
}

inline void NormalizeButtonIds(Settings& settings)
{
    EnsureShortcutSets(settings);
    Int32 next = 0;
    for (const auto& set : settings.shortcutSets)
        for (Int32 m = 0; m < kModeCount; ++m)
            for (const auto& item : set.modes[m].extras) next = Max(next, item.uid);

    for (auto& set : settings.shortcutSets)
        for (Int32 m = 0; m < kModeCount; ++m)
        {
            auto& items = set.modes[m].extras; std::vector<Int32> used;
            for (auto& item : items)
            {
                if (std::find(used.begin(), used.end(), item.uid) != used.end()) item.uid = 0;
                if (!item.uid)
                {
                    Slot comparable = item; comparable.uid = 0;
                    const BaseContainer value = EncodeSlot(comparable);
                    for (Int32 other = 0; other < m && !item.uid; ++other)
                        for (const auto& candidate : set.modes[other].extras)
                        {
                            if (std::find(used.begin(), used.end(), candidate.uid) != used.end()) continue;
                            Slot copy = candidate; copy.uid = 0;
                            if (value == EncodeSlot(copy)) { item.uid = candidate.uid; break; }
                        }
                    if (!item.uid) item.uid = ++next;
                }
                used.push_back(item.uid);
            }
        }
}

inline void ReadConfiguration(const BaseContainer& bc, Settings& s)
{
    const Int32 schema = bc.GetInt32(1);
    s.enabled = bc.GetBool(2, true); s.keepClick = bc.GetBool(3, true);
    s.deadZone = ClampValue(bc.GetInt32(4, 24), 12, 80); s.radius = ClampValue(bc.GetInt32(5, 100), 70, 240);
    s.delay = ClampValue(bc.GetInt32(6, 140), 0, 600);
    s.language = ClampValue(bc.GetInt32(7), 0, 2); s.transparency = ClampValue(bc.GetInt32(8, 20), 0, 100);
    if (schema >= 3) if (const BaseContainer* style = bc.GetContainerInstance(9)) s.style = DecodeStyle(*style);

    if (schema >= 12)
    {
        s.shortcutSets.clear();
        const Int32 setCount = ClampValue(bc.GetInt32(21), 1, kMaxShortcutSets);
        for (Int32 i = 0; i < setCount; ++i)
            if (const BaseContainer* setBc = bc.GetContainerInstance(1000 + i))
                s.shortcutSets.push_back(DecodeShortcutSet(*setBc, schema, i));
        EnsureShortcutSets(s);
    }
    else
    {
        s.shortcutSets.resize(3);
        for (Int32 p = 0; p < 3; ++p)
        {
            s.shortcutSets[p].uid = p + 1;
            s.shortcutSets[p].nameZh = String();
            s.shortcutSets[p].nameEn = String();
            s.shortcutSets[p].trigger = DefaultTriggerForIndex(p);
            s.shortcutSets[p].accent = DefaultSetAccent(p);
        }
        const Bool banks = (schema >= 7 && schema <= 9) || schema == 11;
        if (banks)
        {
            for (Int32 m = 0; m < kModeCount; ++m)
                if (const BaseContainer* bank = bc.GetContainerInstance(100 + m)) for (Int32 p = 0; p < 3; ++p)
                    if (const BaseContainer* profile = bank->GetContainerInstance(100 + p)) DecodeProfile(*profile, schema, s.shortcutSets[p].modes[m]);
        }
        else
        {
            for (Int32 p = 0; p < 3; ++p)
                if (const BaseContainer* profile = bc.GetContainerInstance(100 + p))
                {
                    DecodeProfile(*profile, schema, s.shortcutSets[p].modes[kObjectMode]);
                    for (Int32 m = 0; m < kObjectMode; ++m) s.shortcutSets[p].modes[m] = s.shortcutSets[p].modes[kObjectMode];
                }
        }
    }

    NormalizeButtonIds(s);
    s.submenuLibrary.clear();
    if (schema >= 7) for (Int32 i = 0; i < ClampValue(bc.GetInt32(20), 0, kMaxLibraryMenus); ++i)
        if (const BaseContainer* saved = bc.GetContainerInstance(500 + i))
        { Slot menu = DecodeSlot(*saved, schema); if (IsSubmenu(menu.action)) s.submenuLibrary.push_back(menu); }

    s.primaryLibrary.clear();
    if (schema >= 12) for (Int32 i = 0; i < ClampValue(bc.GetInt32(22), 0, kMaxPrimaryPresets); ++i)
        if (const BaseContainer* saved = bc.GetContainerInstance(2000 + i))
            s.primaryLibrary.push_back(DecodePrimaryPreset(*saved, schema));

    if (bc.GetDataPointer(30) && bc.GetDataPointer(31) && bc.GetDataPointer(32) && bc.GetDataPointer(33))
    {
        const Float w0 = bc.GetFloat(30, 13.0), w1 = bc.GetFloat(31, 15.0), w2 = bc.GetFloat(32, 24.0), w3 = bc.GetFloat(33, 48.0);
        if (std::isfinite(w0) && std::isfinite(w1) && std::isfinite(w2) && std::isfinite(w3) &&
            w0 > 0.0 && w1 > 0.0 && w2 > 0.0 && w3 > 0.0)
        {
            s.splitWeight[0] = ClampValue(w0, 5.0, 80.0);
            s.splitWeight[1] = ClampValue(w1, 5.0, 80.0);
            s.splitWeight[2] = ClampValue(w2, 5.0, 80.0);
            s.splitWeight[3] = ClampValue(w3, 5.0, 80.0);
        }
    }
    s.autoCheckUpdate = bc.GetBool(26, true);
    s.lastUpdateCheckEpoch = bc.GetInt64(27, 0);
    s.skippedUpdateVersion = bc.GetString(28);
    if (bc.GetDataPointer(34))
        s.addedWindowsMask = bc.GetInt32(34, kWinViewport) & kWinAll;
    else
        s.addedWindowsMask = 0;
    EnsureShortcutSets(s);
    if (bc.GetDataPointer(29))
    {
        const Int32 savedMask = bc.GetInt32(29, kWinAll);
        const Int32 upgraded = (savedMask == 0xFF) ? kWinAll : (savedMask & kWinAll);
        s.windowMask = upgraded & s.addedWindowsMask;
    }
    else
    {
        s.windowMask = s.addedWindowsMask;
    }
    if (bc.GetDataPointer(35))
        s.keepClickMask = bc.GetInt32(35, s.keepClick ? kWinAll : 0) & kWinAll;
    else
        s.keepClickMask = s.keepClick ? kWinAll : 0;
    s.keepClick = (s.keepClickMask & kWinViewport) != 0;
}
inline void Defaults(Settings& s)
{
    if (g_factoryDefaults) { s = *g_factoryDefaults; return; }
    s = Settings(); ReadConfiguration(BuiltInConfiguration(), s);
}
inline void Encode(const Settings& raw, BaseContainer& bc)
{
    bc.FlushAll();
    Settings s = raw;
    EnsureShortcutSets(s);
    bc.SetInt32(1, kSchema); bc.SetBool(2, s.enabled); bc.SetBool(3, (s.keepClickMask & kWinViewport) != 0);
    bc.SetInt32(4, s.deadZone); bc.SetInt32(5, s.radius); bc.SetInt32(6, s.delay);
    bc.SetInt32(7, s.language); bc.SetInt32(8, s.transparency);
    bc.SetContainer(9, EncodeStyle(s.style));

    const Int32 setCount = Min(static_cast<Int32>(s.shortcutSets.size()), kMaxShortcutSets);
    bc.SetInt32(21, setCount);
    for (Int32 i = 0; i < setCount; ++i) bc.SetContainer(1000 + i, EncodeShortcutSet(s.shortcutSets[i]));

    const Int32 subCount = Min(static_cast<Int32>(s.submenuLibrary.size()), kMaxLibraryMenus);
    bc.SetInt32(20, subCount);
    for (Int32 i = 0; i < subCount; ++i) bc.SetContainer(500 + i, EncodeSlot(s.submenuLibrary[i]));

    const Int32 priCount = Min(static_cast<Int32>(s.primaryLibrary.size()), kMaxPrimaryPresets);
    bc.SetInt32(22, priCount);
    for (Int32 i = 0; i < priCount; ++i) bc.SetContainer(2000 + i, EncodePrimaryPreset(s.primaryLibrary[i]));

    bc.SetFloat(30, ClampValue(std::isfinite(s.splitWeight[0]) ? s.splitWeight[0] : 13.0, 5.0, 80.0));
    bc.SetFloat(31, ClampValue(std::isfinite(s.splitWeight[1]) ? s.splitWeight[1] : 15.0, 5.0, 80.0));
    bc.SetFloat(32, ClampValue(std::isfinite(s.splitWeight[2]) ? s.splitWeight[2] : 24.0, 5.0, 80.0));
    bc.SetFloat(33, ClampValue(std::isfinite(s.splitWeight[3]) ? s.splitWeight[3] : 48.0, 5.0, 80.0));
    bc.SetBool(26, s.autoCheckUpdate);
    bc.SetInt64(27, s.lastUpdateCheckEpoch);
    bc.SetString(28, s.skippedUpdateVersion);
    bc.SetInt32(29, s.windowMask & s.addedWindowsMask);
    bc.SetInt32(34, s.addedWindowsMask & kWinAll);
    bc.SetInt32(35, s.keepClickMask & kWinAll);
}
inline void Decode(const BaseContainer& bc, Settings& s)
{
    Defaults(s);
    const Int32 schema = bc.GetInt32(1);
    if (schema < 1 || schema > kSchema) return;
    ReadConfiguration(bc, s);
}
inline Bool SaveSettings(const Settings& s)
{
    BaseContainer bc; Encode(s, bc);
    if (!SetWorldPluginData(kSettingsId, bc, false)) return false;
    SaveWorldPreferences();
    ++g_settingsRevision;
    return true;
}
inline Bool SaveLibraryEntry(std::vector<Slot>& library, Int32 index, Slot menu)
{
    if (!IsSubmenu(menu.action) || !ValidSlot(menu) || menu.children.size() > kMaxSubmenuButtons ||
        menu.label.GetLength() > 512 || menu.labelEn.GetLength() > 512) return false;
    return UpdateLibraryPresetAt(library, index, std::move(menu), kSubmenu, kMaxLibraryMenus,
        menu.label.IsPopulated(), menu.labelEn.IsPopulated());
}
}
#endif
