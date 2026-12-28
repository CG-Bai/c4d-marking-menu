// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_WINDOW_CONTEXT_H
#define MARKING_WINDOW_CONTEXT_H

#include <algorithm>
#include <cwctype>
#include <string>
#include <string_view>

namespace marking
{

enum TriggerWindowBit : int
{
    kWinViewport       = 1 << 0,  // 3D Viewport
    kWinObjects        = 1 << 1,  // Object Manager (Shift+F1)
    kWinNodeEditor     = 1 << 2,  // Node Editor (Shift+Alt+F2)
    kWinAttributes     = 1 << 3,  // Attribute Manager (Shift+F5)
    kWinMaterials      = 1 << 4,  // Material Manager (Shift+F2)
    kWinMaterialEditor = 1 << 5,  // Material Editor
    kWinTimelineDope   = 1 << 6,  // Timeline (Dope Sheet, Shift+F3)
    kWinTimelineFCurve = 1 << 7,  // Timeline (F-Curve, Shift+Alt+F3)
    kWinAssetBrowser   = 1 << 8,  // Asset Browser (Shift+F8)
    kWinLayers         = 1 << 9,  // Layer Manager (Shift+F4)
    kWinCoordinates    = 1 << 10, // Coordinate Manager (Shift+F7)
    kWinStructure      = 1 << 11, // Structure Manager (Shift+F9)
    kWinTakeManager    = 1 << 12, // Take Manager
    kWinPictureViewer  = 1 << 13, // Picture Viewer (Shift+F6)
    kWinTextureUV      = 1 << 14, // Texture UV Editor
    kWinOther          = 1 << 15, // Object Profiler, Project Asset Inspector, Sculpt Layers, etc.
    kWinAll            = 0xFFFF
};

inline constexpr int kTriggerWindowCount = 16;

struct TriggerWindowDef
{
    int bit;
    const char* zh;
    const char* en;
};

inline constexpr TriggerWindowDef kTriggerWindowDefs[kTriggerWindowCount] = {
    {kWinViewport,       "3D 视图",       "3D Viewport"},
    {kWinObjects,        "对象管理器",     "Object Manager"},
    {kWinNodeEditor,     "节点编辑器",     "Node Editor"},
    {kWinAttributes,     "属性管理器",     "Attribute Manager"},
    {kWinMaterials,      "材质管理器",     "Material Manager"},
    {kWinMaterialEditor, "材质编辑器",     "Material Editor"},
    {kWinTimelineDope,   "时间线(摄影表)",  "Timeline (Dope)"},
    {kWinTimelineFCurve, "时间线(曲线)",    "Timeline (F-Curve)"},
    {kWinAssetBrowser,   "资产浏览器",     "Asset Browser"},
    {kWinLayers,         "图层管理器",     "Layer Manager"},
    {kWinCoordinates,    "坐标管理器",     "Coordinate Mgr"},
    {kWinStructure,      "结构管理器",     "Structure Mgr"},
    {kWinTakeManager,    "场次管理器",     "Take Manager"},
    {kWinPictureViewer,  "图像查看器",     "Picture Viewer"},
    {kWinTextureUV,      "纹理 UV 编辑器",  "Texture UV"},
    {kWinOther,          "其他窗口",       "Other Windows"}
};

inline int NormalizeWindowMask(int mask)
{
    return mask & kWinAll;
}

inline int CountWindowMaskBits(int mask)
{
    int m = mask & kWinAll;
    int n = 0;
    while (m) { m &= (m - 1); ++n; }
    return n;
}

// Normalizes a shortcut set's target window to a single TriggerWindowBit.
// Legacy multi-window / All-Windows masks migrate cleanly to 3D Viewport.
inline int SingleWindowBit(int rawMask)
{
    const int m = rawMask & kWinAll;
    return CountWindowMaskBits(m) == 1 ? m : kWinViewport;
}

inline const TriggerWindowDef* FindWindowDef(int singleBit)
{
    for (const auto& def : kTriggerWindowDefs)
        if (def.bit == singleBit) return &def;
    return nullptr;
}

inline std::string FormatWindowScopeShort(int rawMask, bool chinese)
{
    const int mask = rawMask & kWinAll;
    if (mask == 0) return chinese ? "未指定窗口" : "No Windows";
    if (mask == kWinAll) return chinese ? "全部窗口" : "All Windows";
    const int count = CountWindowMaskBits(mask);
    if (count == 1)
    {
        if (const auto* def = FindWindowDef(mask))
            return chinese ? def->zh : def->en;
    }
    if (count == 2)
    {
        std::string out;
        for (const auto& def : kTriggerWindowDefs)
        {
            if (mask & def.bit)
            {
                if (!out.empty()) out += " / ";
                out += chinese ? def.zh : def.en;
            }
        }
        return out;
    }
    return chinese ? (std::to_string(count) + " 个窗口") : (std::to_string(count) + " Windows");
}

// Higher score = narrower, more specific window scope (single window > multi-window > All Windows).
inline int WindowScopeSpecificity(int rawMask)
{
    const int count = CountWindowMaskBits(rawMask);
    if (count <= 0) return 0;
    return (kTriggerWindowCount + 1) - count;
}

// Two shortcut sets with the same trigger conflict only if they overlap on at least one window
// AND share the exact same specificity (so a single-window set can cleanly override an All-Windows set).
inline bool WindowScopesConflict(int maskA, int maskB)
{
    const int a = maskA & kWinAll;
    const int b = maskB & kWinAll;
    if ((a & b) == 0) return false;
    return CountWindowMaskBits(a) == CountWindowMaskBits(b);
}

inline std::wstring LowerWide(std::wstring_view text)
{
    std::wstring out(text);
    for (wchar_t& ch : out) ch = static_cast<wchar_t>(std::towlower(ch));
    return out;
}

// Classifies a Cinema 4D manager name and/or Win32 window title into one of the
// 16 TriggerWindowBit categories (supports both English and Chinese C4D UI).
inline int ClassifyC4DWindow(std::wstring_view managerName, std::wstring_view windowTitle, bool isViewportHit)
{
    if (isViewportHit) return kWinViewport;

    auto matchText = [](std::wstring_view s, bool allowViewport) -> int
    {
        if (s.empty()) return 0;
        const std::wstring low = LowerWide(s);
        auto has = [&](std::wstring_view k) { return low.find(k) != std::wstring::npos; };

        // Ignore main application frame titles ("Cinema 4D 2026 - [Material_Test.c4d]")
        // so scene file names never falsely match panel keywords.
        if (has(L"cinema 4d")) return 0;

        // Explicit exclusions that belong to Other Windows before broader keyword matches
        if (has(L"object profiler") || has(L"对象分析器") ||
            has(L"project asset inspector") || has(L"项目资产检查器") ||
            has(L"sculpt layer") || has(L"雕刻图层") ||
            has(L"projection man") || has(L"color settings") || has(L"颜色设置"))
            return kWinOther;

        // Node Editor / XPresso checked before Material so "Material Node Editor" -> Node Editor
        if (has(L"node editor") || has(L"scene nodes") || has(L"material node") ||
            has(L"xpresso") || has(L"shader graph") || low == L"nodes" ||
            has(L"节点编辑器") || has(L"节点") || has(L"着色器图"))
            return kWinNodeEditor;

        // Timeline F-Curve checked before Dope Sheet / generic Timeline
        if (has(L"f-curve") || has(L"fcurve") || has(L"函数曲线") || (has(L"时间线") && has(L"曲线")))
            return kWinTimelineFCurve;

        if (has(L"dope sheet") || has(L"timeline") || has(L"powerslider") ||
            has(L"motion system") || has(L"时间线") || has(L"摄影表"))
            return kWinTimelineDope;

        // Material Editor checked before Material Manager
        if (has(L"material editor") || has(L"材质编辑器"))
            return kWinMaterialEditor;

        if (has(L"material manager") || low == L"materials" || has(L"material") ||
            has(L"材质管理器") || low == L"材质")
            return kWinMaterials;

        if (has(L"object manager") || low == L"objects" || has(L"对象管理器") || low == L"对象")
            return kWinObjects;

        if (has(L"attribute") || has(L"属性管理器") || low == L"属性")
            return kWinAttributes;

        if (has(L"asset browser") || has(L"content browser") || low == L"assets" ||
            has(L"资产浏览器") || has(L"内容浏览器"))
            return kWinAssetBrowser;

        if (has(L"layer manager") || low == L"layers" || has(L"图层管理器") || low == L"图层")
            return kWinLayers;

        if (has(L"coordinate") || has(L"坐标管理器") || low == L"坐标")
            return kWinCoordinates;

        if (has(L"structure manager") || low == L"structure" || has(L"结构管理器") || low == L"结构")
            return kWinStructure;

        if (has(L"take manager") || low == L"takes" || has(L"场次管理器") || low == L"场次")
            return kWinTakeManager;

        if (has(L"picture viewer") || has(L"图像查看器"))
            return kWinPictureViewer;

        if (has(L"texture uv") || has(L"texture view") || has(L"uv editor") || has(L"uv edit") || has(L"bodypaint") ||
            has(L"纹理") || has(L"uv 编辑器") || has(L"uv编辑器"))
            return kWinTextureUV;

        if (allowViewport && (has(L"viewport") || has(L"editor view") || has(L"3d view") ||
            has(L"视图面板") || low == L"视图"))
            return kWinViewport;

        return 0;
    };

    // Since isViewportHit is false here, ignore stale "Viewport" manager names so docked panels
    // outside the 3D viewport are never misclassified as Viewport.
    if (const int fromTitle = matchText(windowTitle, false)) return fromTitle;
    if (const int fromManager = matchText(managerName, false)) return fromManager;
    return kWinOther;
}

inline bool IsWindowCategoryEnabled(int windowMask, int categoryBit)
{
    return (windowMask & categoryBit) != 0;
}

} // namespace marking

#endif
