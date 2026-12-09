// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// Licensed under the GNU General Public License v3.0 (see LICENSE).

#include "sdk_compat.h"
#include "c4d_resource.h"
#include "c4d_scenehookdata.h"
#include "c4d_messagedata.h"
#include "gesture_math.h"
#include "settings_model.h"
#include "configuration_file.h"
#include "settings_dialog.h"
#include "menu_graphics.h"
#include "submenu_layout.h"
#include "native_overlay.h"
#include "native_mouse_hook.h"
#include <array>
#include <cwchar>

using namespace cinema;
namespace marking
{
struct PendingCommand { Int32 action = 0, subId = 0; BaseDocument* document = nullptr; };
struct PendingNativeTrigger
{
    Bool active = false;
    int mouse = -1;
    int vk = 0;
    Int32 profile = -1;
    Int32 mode = 0;
    double originX = 0;
    double originY = 0;
    BaseDocument* document = nullptr;
    BaseDraw* view = nullptr;
    HWND hwnd = nullptr;
};
Settings* g_settings = nullptr;
InputStatus* g_inputStatus = nullptr;
ButtonFunctionClipboard<Slot>* g_buttonClipboard = nullptr;
PendingCommand g_pending;
PendingNativeTrigger g_nativeTrigger;
HHOOK g_mouseHook = nullptr;
Bool g_nativeDragActive = false;
int g_swallowUpMouse = -1;
UInt32 g_swallowUpDeadline = 0;
std::vector<HWND> g_viewportHwnds;
Bool g_previewActive = false;
UInt32 g_previewEnd = 0;
BaseDocument* g_previewDocument = nullptr;

inline bool IsVirtualKeyDown(int vk)
{
    return vk > 0 && (GetAsyncKeyState(vk) & 0x8000) != 0;
}

inline int ActiveModifiersWin32()
{
    return ((GetAsyncKeyState(VK_CONTROL) & 0x8000) ? kModCtrl : 0) |
        ((GetAsyncKeyState(VK_SHIFT) & 0x8000) ? kModShift : 0) |
        ((GetAsyncKeyState(VK_MENU) & 0x8000) ? kModAlt : 0);
}

inline void RegisterViewportHwnd(HWND hwnd)
{
    if (!hwnd || !IsWindow(hwnd)) return;
    g_viewportHwnds.erase(
        std::remove_if(g_viewportHwnds.begin(), g_viewportHwnds.end(), [](HWND h) { return !h || !IsWindow(h); }),
        g_viewportHwnds.end());
    if (std::find(g_viewportHwnds.begin(), g_viewportHwnds.end(), hwnd) == g_viewportHwnds.end())
    {
        if (g_viewportHwnds.size() >= 32) g_viewportHwnds.erase(g_viewportHwnds.begin());
        g_viewportHwnds.push_back(hwnd);
    }
}

inline bool IsKnownViewportHwnd(HWND hwnd)
{
    return hwnd && std::find(g_viewportHwnds.begin(), g_viewportHwnds.end(), hwnd) != g_viewportHwnds.end();
}

inline void RecordViewportHwndAtCursor()
{
    POINT pt{};
    if (GetCursorPos(&pt))
    {
        if (HWND h = WindowFromPoint(pt)) RegisterViewportHwnd(h);
    }
}

inline BaseDraw* FindViewportAtPoint(BaseDocument* doc, POINT pt)
{
    if (!doc) return nullptr;
    const double px = static_cast<double>(pt.x);
    const double py = static_cast<double>(pt.y);
    if (BaseDraw* active = doc->GetActiveBaseDraw())
    {
        ButtonRect vr{};
        if (ViewportScreenRect(active, vr) && vr.width > 16.0 && vr.height > 16.0 && vr.Contains(px, py))
            return active;
    }
    const Int32 count = doc->GetBaseDrawCount();
    for (Int32 i = 0; i < count; ++i)
    {
        BaseDraw* bd = doc->GetBaseDraw(i);
        if (!bd) continue;
        ButtonRect vr{};
        if (ViewportScreenRect(bd, vr) && vr.width > 16.0 && vr.height > 16.0 && vr.Contains(px, py))
            return bd;
    }
    return nullptr;
}

inline BaseDraw* FindViewportForNativeClick(BaseDocument* doc, HWND msgHwnd, POINT pt)
{
    if (!doc || !msgHwnd || !IsWindow(msgHwnd) || !HostInForeground()) return nullptr;
    wchar_t cls[64] = {};
    if (GetClassNameW(msgHwnd, cls, 64) > 0)
    {
        if (std::wcscmp(cls, L"#32768") == 0 || std::wcscmp(cls, L"#32770") == 0 ||
            std::wcscmp(cls, L"Baibai.Cinema4D.MarkingMenuOverlay.015") == 0)
            return nullptr;
    }
    BaseDraw* hitBd = FindViewportAtPoint(doc, pt);
    if (IsKnownViewportHwnd(msgHwnd))
    {
        HWND atPt = WindowFromPoint(pt);
        if (atPt && atPt != msgHwnd && !IsKnownViewportHwnd(atPt)) return nullptr;
        return hitBd ? hitBd : doc->GetActiveBaseDraw();
    }
    if (!hitBd) return nullptr;
    if (WindowFromPoint(pt) != msgHwnd) return nullptr;
    HWND root = GetAncestor(msgHwnd, GA_ROOT);
    if (!root || GetWindow(root, GW_OWNER) != nullptr) return nullptr;
    return hitBd;
}

void InputResult(const Char* zh, const Char* en)
{
    if (g_inputStatus) { g_inputStatus->resultZh = String(zh); g_inputStatus->resultEn = String(en); }
}
void ActionResult(Int32 action)
{
    if (!g_inputStatus) return;
    g_inputStatus->resultZh = String("已执行：") + ActionName(action, 1);
    g_inputStatus->resultEn = String("Executed: ") + ActionName(action, 2);
}

struct RootCacheKey
{
    UInt64 revision = 0;
    Int32 mode = -1, profile = -1, dpiPercent = 100, workWidth = 0, workHeight = 0;
    Bool hostChinese = false;
    std::vector<Bool> available;
    bool operator==(const RootCacheKey& other) const
    {
        return revision == other.revision && mode == other.mode && profile == other.profile &&
            dpiPercent == other.dpiPercent && workWidth == other.workWidth && workHeight == other.workHeight &&
            hostChinese == other.hostChinese && available == other.available;
    }
};

// Shared across all open documents so multiple scenes do not duplicate bitmaps,
// DIB surfaces, or Win32 layered windows.
class MenuSession
{
    Bool _visible = false, _preview = false;
    BaseDraw* _view = nullptr;
    Float _cx = 0, _cy = 0, _dx = 0, _dy = 0;
    Int32 _radius = 100, _deadZone = 24, _profile = 0;
    Vector _accent = Vector(0.20, 0.55, 0.85);
    double _dpiScale = 1.0;
    Settings _settings;
    MenuSelection _hit;
    std::vector<RootTarget> _targets;
    ButtonRect _rootBounds{};
    PopupLayout _popup;
    std::vector<std::array<BaseBitmap*, 2>> _childTiles;
    std::vector<Bool> _childAvailable;
    BaseBitmap* _popupPlate = nullptr, *_popupTitle = nullptr;
    std::vector<Slot> _slots;
    std::vector<Bool> _available;
    std::vector<std::array<BaseBitmap*, 2>> _tiles;
    std::vector<ButtonRect> _extras;
    BaseBitmap* _center[2] = {}, *_footer[2] = {};
    Float _footerY = 0;
    NativeOverlay _overlay;
    ButtonRect _work{};
    ButtonRect _viewScreen{};
    ButtonRect _fullBounds{};
    ScreenPlacement _placement;
    double _originX = 0, _originY = 0;
    Bool _displayFailed = false;
    Bool _popupNeedsMotion = false;
    double _popupOriginX = 0, _popupOriginY = 0;
    RootCacheKey _cachedRootKey;

    void FreeCachedBitmap(BaseBitmap*& bmp)
    {
        if (bmp) { _overlay.Uncache(bmp); BaseBitmap::Free(bmp); }
    }
    Bool ConfigureScreen(BaseDraw* view, double x, double y)
    {
        _originX = x; _originY = y; _displayFailed = false;
        double windowScale = 0.0;
        if (!ViewportScreenRect(view, _viewScreen, &windowScale)) return false;
        return _overlay.Configure(x, y, _work, _dpiScale, windowScale);
    }
    void ReadPointer(double& screenX, double& screenY)
    {
        if (ScreenPointer(screenX, screenY))
        {
            _dx = (screenX - _placement.x) / _placement.scale;
            _dy = (screenY - _placement.y) / _placement.scale;
        }
    }
    Bool Unavailable() const
    {
        return (_hit.child >= 0 && _hit.child < static_cast<Int32>(_childAvailable.size()) && !_childAvailable[_hit.child]) ||
            (_hit.root >= 0 && _hit.root < static_cast<Int32>(_available.size()) && !_available[_hit.root]);
    }
    Vector Accent() const { return _accent; }

    void PaintOverlay()
    {
        if (!_visible) { _overlay.Hide(); return; }
        ButtonRect allBounds = _fullBounds;
        if (_hit.open >= 0) allBounds = UnionBounds(allBounds, _popup.bounds);
        if (!_overlay.Begin(allBounds, _placement)) { _displayFailed = true; return; }
        for (Int32 i = 0; i < static_cast<Int32>(_tiles.size()); ++i)
        {
            if (i < static_cast<Int32>(_targets.size()) && !_targets[i].visible) continue;
            const auto& rect = _targets[i].rect;
            const Bool selected = (i == _hit.root || i == _hit.open) && _available[i];
            if (BaseBitmap* bmp = _tiles[i][selected ? 1 : 0])
                _overlay.Tile(bmp, rect.x + rect.width / 2, rect.y + rect.height / 2);
        }
        _overlay.Tile(_center[_hit.root < 0 ? 1 : 0], 0, 0);
        _overlay.Tile(_footer[Unavailable() ? 1 : 0], 0, _footerY);
        if (_hit.open >= 0)
        {
            const auto& bounds = _popup.bounds;
            const double headerPad = ScaleByDpi(8, _dpiScale, 8) * _popup.scale;
            _overlay.Tile(_popupPlate, bounds.x + bounds.width / 2, bounds.y + bounds.height / 2, bounds.width, bounds.height);
            _overlay.Tile(_popupTitle, bounds.x + bounds.width / 2, bounds.y + headerPad + (_popupTitle ? _popupTitle->GetBh() / 2.0 : 14));
            for (Int32 i = 0; i < static_cast<Int32>(_childTiles.size()) && i < static_cast<Int32>(_popup.buttons.size()); ++i)
            {
                const auto& r = _popup.buttons[i];
                _overlay.Tile(_childTiles[i][i == _hit.child && _childAvailable[i] ? 1 : 0], r.x + r.width / 2, r.y + r.height / 2, r.width, r.height);
            }
        }
        if (!_overlay.Present()) _displayFailed = true;
    }
    void ClearPopup()
    {
        _popupNeedsMotion = false;
        for (auto& pair : _childTiles) for (auto& tile : pair) FreeCachedBitmap(tile);
        _childTiles.clear(); _childAvailable.clear(); _popup = PopupLayout();
        FreeCachedBitmap(_popupPlate); FreeCachedBitmap(_popupTitle);
    }
    void ClearAllTiles()
    {
        _overlay.Hide();
        ClearPopup();
        for (auto& pair : _tiles) for (auto& tile : pair) FreeCachedBitmap(tile);
        _tiles.clear(); _extras.clear(); _targets.clear();
        for (auto& tile : _center) FreeCachedBitmap(tile);
        for (auto& tile : _footer) FreeCachedBitmap(tile);
        _overlay.ClearCache();
        _cachedRootKey = RootCacheKey();
    }
    static std::vector<Bool> ComputeAvailability(const std::vector<Slot>& slots)
    {
        std::vector<Bool> result;
        result.reserve(slots.size());
        for (const Slot& slot : slots)
            result.push_back(IsSubmenu(slot.action) || (slot.action >= kObject && slot.action < 0) || (slot.action > 0 && IsCommandEnabled(slot.action)));
        return result;
    }
    void Prepare(const Settings& logicalSettings, Int32 profile, Int32 mode, UInt64 revision = 0)
    {
        ClearPopup();
        _hit = MenuSelection();
        Settings scaled = ScaleSettingsForDpi(logicalSettings, _dpiScale);
        EnsureShortcutSets(scaled);
        const Int32 clampedProfile = ClampValue(profile, 0, static_cast<Int32>(scaled.shortcutSets.size()) - 1);
        const Profile& menu = ModeMenu(scaled, mode, clampedProfile);
        const Vector setAccent = UiColor(scaled.shortcutSets[clampedProfile].accent);

        std::vector<Slot> nextSlots(menu.slots, menu.slots + 8);
        nextSlots.insert(nextSlots.end(), menu.extras.begin(), menu.extras.end());
        std::vector<Bool> nextAvailable = ComputeAvailability(nextSlots);
        const Int32 radialMask = menu.radialMask & 0xFF;
        for (Int32 r = 0; r < 8; ++r)
            if ((radialMask & (1 << r)) == 0) nextAvailable[r] = false;

        RootCacheKey key{revision, mode, clampedProfile, static_cast<Int32>(std::lround(_dpiScale * 100.0)),
            static_cast<Int32>(std::lround(_work.width)), static_cast<Int32>(std::lround(_work.height)),
            g_hostChinese, nextAvailable};

        if (!_preview && revision != 0 && key == _cachedRootKey && !_tiles.empty())
        {
            _profile = clampedProfile; _accent = setAccent; _deadZone = scaled.deadZone; _settings = scaled;
            _placement = PlaceOnScreen(_originX, _originY, _fullBounds, _work, ScaleByDpi(8, _dpiScale, 8));
            return;
        }

        ClearAllTiles();
        _profile = clampedProfile; _accent = setAccent; _deadZone = scaled.deadZone; _settings = scaled;
        _slots = std::move(nextSlots); _available = std::move(nextAvailable);
        _tiles.resize(_slots.size());

        AutoAlloc<GeClipMap> measure;
        if (!measure || measure->Init(1, 1, 32) != IMAGERESULT::OK) return;
        measure->BeginDraw();
        std::vector<MenuOffset> sizes = SlotButtonSizes(*measure, _slots, _settings, true, _dpiScale);
        UniformButtonSizes(sizes, 8);
        const Vector accent = Accent();
        Int32 maxWidth = ScaleByDpi(44, _dpiScale, 44), maxHeight = ScaleByDpi(24, _dpiScale, 24);
        for (Int32 i = 0; i < static_cast<Int32>(_slots.size()); ++i)
        {
            const Bool visible = i >= 8 || ((radialMask & (1 << i)) != 0);
            if (!visible) continue;
            const Slot& slot = _slots[i];
            const Bool available = _available[i];
            const String name = SlotName(slot, _settings.language) + (IsSubmenu(slot.action) ? String("  ▸") : String());
            const ButtonStyle& style = slot.overrideStyle ? slot.style : _settings.style;
            AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(slot.action)) : nullptr);
            const Int32 width = sizes[i].x, height = sizes[i].y;
            if (i < 8) { maxWidth = Max(maxWidth, width); maxHeight = Max(maxHeight, height); }
            const Vector highlight = style.profileAccent ? accent : style.highlight;
            _tiles[i][0] = LabelTile(name, width, height, style.background, style.border,
                available ? style.foreground : style.foreground * 0.45, _settings.transparency, style, false, icon, available, _dpiScale);
            if (available) _tiles[i][1] = LabelTile(name, width, height, highlight * 0.65, highlight, style.foreground,
                _settings.transparency, style, false, icon, true, _dpiScale);
        }
        const Int32 tileGap = ScaleByDpi(kTileGap, _dpiScale, kTileGap);
        const Int32 listGap = ScaleByDpi(kListGap, _dpiScale, kListGap);
        _radius = MenuRadius(_settings.radius, _deadZone, maxWidth, maxHeight);
        const Bool hasLowerRadial = (radialMask & ((1 << 3) | (1 << 4) | (1 << 5))) != 0;
        const Float listTop = radialMask == 0 ? static_cast<Float>(_deadZone + tileGap) :
            (hasLowerRadial ? (_radius + maxHeight / 2 + tileGap) : static_cast<Float>(_deadZone + tileGap));
        std::vector<MenuOffset> lowerSizes(sizes.begin() + 8, sizes.end());
        const Int32 footerHeight = ScaleByDpi(28, _dpiScale, 28);
        _extras = LowerButtonsOnScreen(lowerSizes, listTop,
            _work.height - ScaleByDpi(16, _dpiScale, 16) - (_radius + maxHeight / 2) - listTop - ScaleByDpi(44, _dpiScale, 44), listGap);
        double minX = 0, minY = 0, maxX = 0, maxY = 0;
        for (Int32 i = 0; i < static_cast<Int32>(_slots.size()); ++i)
        {
            const Bool visible = i >= 8 || ((radialMask & (1 << i)) != 0);
            const Int32 w = _tiles[i][0] ? _tiles[i][0]->GetBw() : maxWidth;
            const Int32 h = _tiles[i][0] ? _tiles[i][0]->GetBh() : maxHeight;
            const MenuOffset pos = MenuPosition(i < 8 ? i : 4, _radius);
            const ButtonRect rect = i < 8 ? ButtonRect{pos.x - w / 2.0, pos.y - h / 2.0, static_cast<double>(w), static_cast<double>(h)} : _extras[i - 8];
            _targets.push_back({rect, static_cast<bool>(IsSubmenu(_slots[i].action)), static_cast<bool>(visible)});
            if (visible)
            {
                minX = std::min(minX, rect.x); minY = std::min(minY, rect.y);
                maxX = std::max(maxX, rect.x + rect.width); maxY = std::max(maxY, rect.y + rect.height);
            }
        }
        _rootBounds = {minX, minY, maxX - minX, maxY - minY};
        AutoAlloc<BaseBitmap> cancelIcon; cancelIcon.Assign(_settings.style.icons ? NativeIcon(RESOURCEIMAGE_CLOSERRELEASED) : nullptr);
        const String cancel = cancelIcon ? String() : (_deadZone < ScaleByDpi(24, _dpiScale, 24) ? "×"_s : Text("取消", "Cancel", _settings.language));
        const Vector centerAccent = _settings.style.profileAccent ? accent : _settings.style.highlight;
        for (Int32 i = 0; i < 2; ++i)
            _center[i] = LabelTile(cancel, _deadZone * 2, _deadZone * 2, _settings.style.background,
                i ? centerAccent : _settings.style.border, _settings.style.foreground, _settings.transparency, _settings.style, true, cancelIcon, true, _dpiScale);
        const String hint[2] = {_preview ? Text("预览 3 秒 · Esc / 点击关闭", "Preview: 3s · Esc / Click to Close", _settings.language) :
                Text("松开执行 · Esc 取消", "Release to Run · Esc to Cancel", _settings.language),
            Text("当前状态不可用", "Command Unavailable", _settings.language)};
        ButtonStyle hintStyle = _settings.style;
        hintStyle.fontSize = ScaleByDpi(13, _dpiScale, 13);
        hintStyle.autoWidth = true; hintStyle.icons = false;
        for (Int32 i = 0; i < 2; ++i)
        {
            const Int32 width = LabelWidth(*measure, hint[i], hintStyle, false, _dpiScale);
            _footer[i] = LabelTile(hint[i], width, footerHeight, hintStyle.background, hintStyle.border, hintStyle.foreground,
                _settings.transparency, hintStyle, false, nullptr, true, _dpiScale);
        }
        measure->EndDraw();
        double listBottom = listTop;
        for (const auto& r : _extras) listBottom = std::max(listBottom, r.y + r.height);
        _footerY = listBottom + tileGap + footerHeight / 2.0;
        _fullBounds = UnionBounds(_rootBounds, {-static_cast<double>(_deadZone), -static_cast<double>(_deadZone), _deadZone * 2.0, _deadZone * 2.0});
        for (const auto* footer : _footer) if (footer)
            _fullBounds = UnionBounds(_fullBounds, {-footer->GetBw() / 2.0, _footerY - footerHeight / 2.0, static_cast<double>(footer->GetBw()), static_cast<double>(footerHeight)});
        _placement = PlaceOnScreen(_originX, _originY, _fullBounds, _work, ScaleByDpi(8, _dpiScale, 8));
        if (!_preview && revision != 0) _cachedRootKey = std::move(key);
    }
    void OpenPopup(Int32 parent)
    {
        ClearPopup();
        if (parent < 0 || parent >= static_cast<Int32>(_slots.size()) || !_view) return;
        const Slot& menu = _slots[parent];
        AutoAlloc<GeClipMap> measure;
        if (!measure || measure->Init(1, 1, 32) != IMAGERESULT::OK) return;
        measure->BeginDraw();
        std::vector<MenuOffset> sizes = SlotButtonSizes(*measure, menu.children, _settings, false, _dpiScale);
        UniformButtonSizes(sizes);
        _childTiles.resize(menu.children.size());
        for (Int32 i = 0; i < static_cast<Int32>(menu.children.size()); ++i)
        {
            const Slot& child = menu.children[i];
            const Bool enabled = (child.action >= kObject && child.action < 0) || (child.action > 0 && IsCommandEnabled(child.action));
            _childAvailable.push_back(enabled);
            const ButtonStyle& style = child.overrideStyle ? child.style : _settings.style;
            AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(child.action)) : nullptr);
            const String name = SlotName(child, _settings.language);
            const Int32 width = sizes[i].x, height = sizes[i].y;
            const Vector highlight = style.profileAccent ? Accent() : style.highlight;
            _childTiles[i][0] = LabelTile(name, width, height, style.background, style.border,
                enabled ? style.foreground : style.foreground * 0.45, _settings.transparency, style, false, icon, enabled, _dpiScale);
            if (enabled) _childTiles[i][1] = LabelTile(name, width, height, highlight * 0.65, highlight,
                style.foreground, _settings.transparency, style, false, icon, true, _dpiScale);
        }
        ApplyTextFont(*measure, _settings.style.fontSize);
        const Int32 pad8 = ScaleByDpi(8, _dpiScale, 8);
        const Int32 titleHeight = Max(ScaleByDpi(28, _dpiScale, 28), measure->GetTextHeight() + pad8);
        measure->EndDraw();
        const ButtonRect view = ScreenToMenu(_work, _placement);
        _popup = SubmenuLayout(sizes, menu.columns, _targets[parent].rect, _rootBounds, view, titleHeight + pad8, true);
        ButtonStyle plate = _settings.style; plate.corner = Max(ScaleByDpi(7, _dpiScale, 7), plate.corner);
        _popupPlate = LabelTile(String(), static_cast<Int32>(_popup.bounds.width), static_cast<Int32>(_popup.bounds.height),
            plate.background, plate.border, plate.foreground, _settings.transparency, plate, false, nullptr, true, _dpiScale);
        String title = SlotName(menu, _settings.language);
        if (menu.children.empty()) title += Text(" · 无子项", " · Empty", _settings.language);
        ButtonStyle titleStyle = plate;
        titleStyle.fontSize = Max(6, static_cast<Int32>(std::lround(plate.fontSize * _popup.scale)));
        titleStyle.padding = Max(1, static_cast<Int32>(std::lround(plate.padding * _popup.scale)));
        _popupTitle = LabelTile(title, Max(1, static_cast<Int32>(_popup.bounds.width - ScaleByDpi(16, _dpiScale, 16) * _popup.scale)),
            Max(1, static_cast<Int32>(std::lround(titleHeight * _popup.scale))), plate.background, plate.border,
            plate.foreground, _settings.transparency, titleStyle, false, nullptr, true, _dpiScale);
    }
    Bool UpdateSelection(Float x, Float y)
    {
        const MenuSelection before = _hit;
        const double screenX = _placement.x + x * _placement.scale, screenY = _placement.y + y * _placement.scale;
        const Bool sectors = !PlacementMoved(_originX, _originY, _placement) && _viewScreen.Contains(screenX, screenY);
        _hit = SelectMenu(x, y, _deadZone, _targets, _hit.open, _popup, sectors);
        if (before.open != _hit.open)
        {
            if (_hit.open >= 0)
            {
                OpenPopup(_hit.open); _popupNeedsMotion = true; _popupOriginX = x; _popupOriginY = y;
            }
            else ClearPopup();
        }
        if (_popupNeedsMotion)
        {
            if (CrossedThreshold(x - _popupOriginX, y - _popupOriginY, ScaleByDpi(4, _dpiScale, 4))) _popupNeedsMotion = false;
            else _hit.child = -1;
        }
        return before.root != _hit.root || before.child != _hit.child || before.open != _hit.open;
    }
    const Slot* SelectedCommand() const
    {
        if (_hit.root < 0 || _hit.root >= static_cast<Int32>(_slots.size())) return nullptr;
        const Slot& parent = _slots[_hit.root];
        if (IsSubmenu(parent.action))
        {
            if (_hit.open != _hit.root || _hit.child < 0 || _hit.child >= static_cast<Int32>(parent.children.size()) ||
                _hit.child >= static_cast<Int32>(_childAvailable.size()) || !_childAvailable[_hit.child]) return nullptr;
            return &parent.children[_hit.child];
        }
        return _hit.root < static_cast<Int32>(_available.size()) && _available[_hit.root] ? &parent : nullptr;
    }

public:
    ~MenuSession() { _visible = false; ClearAllTiles(); _overlay.Reset(); }

    void StartPreview(BaseDocument* doc, const Settings& settings, Int32 profile, Int32 parent, Int32 mode)
    {
        if (!doc) return;
        BaseDraw* view = doc->GetActiveBaseDraw(); if (!view) return;
        ButtonRect screenView{};
        if (!ViewportScreenRect(view, screenView) ||
            !ConfigureScreen(view, screenView.x + screenView.width * 0.30, screenView.y + screenView.height * 0.33)) return;
        _view = view;
        _preview = true;
        Prepare(settings, profile, mode, 0);
        _dx = _dy = 0; _hit = MenuSelection(); _visible = _preview = true;
        if (parent < 0) for (Int32 i = 0; i < static_cast<Int32>(_slots.size()); ++i)
            if (IsSubmenu(_slots[i].action)) { parent = i; break; }
        if (parent >= 0 && parent < static_cast<Int32>(_slots.size()) && IsSubmenu(_slots[parent].action))
        { _hit = {parent, -1, parent}; OpenPopup(parent); }
        g_previewEnd = static_cast<UInt32>(GeGetTimer()) + 3000;
        g_previewActive = true;
        g_previewDocument = doc;
        PaintOverlay();
        SpecialEventAdd(kDispatcherId);
    }

    void EndPreview()
    {
        if (!_preview) return;
        _preview = _visible = false;
        _overlay.Hide();
        ClearPopup();
        _cachedRootKey = RootCacheKey();
        _view = nullptr;
    }

    Bool OnMouseInput(BaseSceneHook*, BaseDocument* doc, BaseDraw* bd, EditorWindow* win, const BaseContainer& msg)
    {
        RecordViewportHwndAtCursor();
        const Int32 channel = msg.GetInt32(BFM_INPUT_CHANNEL);
        if (_preview && (channel == BFM_INPUT_MOUSELEFT || channel == BFM_INPUT_MOUSERIGHT ||
            channel == BFM_INPUT_MOUSEMIDDLE || channel == BFM_INPUT_MOUSEX1 || channel == BFM_INPUT_MOUSEX2))
            StopPreview();

        int activeMouse = -1;
        Int32 dragKey = KEY_MRIGHT;
        switch (channel)
        {
            case BFM_INPUT_MOUSERIGHT: activeMouse = kMouseRight; dragKey = KEY_MRIGHT; break;
            case BFM_INPUT_MOUSEMIDDLE: activeMouse = kMouseMiddle; dragKey = KEY_MMIDDLE; break;
            case BFM_INPUT_MOUSEX1: activeMouse = kMouseX1; dragKey = KEY_MX1; break;
            case BFM_INPUT_MOUSEX2: activeMouse = kMouseX2; dragKey = KEY_MX2; break;
            default: return false;
        }
        if (g_nativeDragActive) return true;
        if (g_inputStatus) ++g_inputStatus->rightClicks;
        if (!g_settings || !g_settings->enabled || !doc || !bd || !win || !g_inputStatus)
        { InputResult("菜单未启用", "Menu disabled"); return false; }

        Int32 qualifiers = msg.GetInt32(BFM_INPUT_QUALIFIER);
        BaseContainer keyboard;
        if (GetInputState(BFM_INPUT_KEYBOARD, QCTRL, keyboard)) qualifiers = keyboard.GetInt32(BFM_INPUT_QUALIFIER);
        const int activeMods = ((qualifiers & QCTRL) ? kModCtrl : 0) |
            ((qualifiers & QSHIFT) ? kModShift : 0) |
            ((qualifiers & QALT) ? kModAlt : 0);

        const Int32 mode = DocumentMode(doc);
        const Settings settings = *g_settings;
        const UInt64 revision = g_settingsRevision;
        std::vector<TriggerBinding> triggers;
        std::vector<bool> enabled;
        triggers.reserve(settings.shortcutSets.size());
        enabled.reserve(settings.shortcutSets.size());
        for (const auto& set : settings.shortcutSets)
        {
            triggers.push_back(set.trigger);
            enabled.push_back(set.modes[mode].enabled != 0);
        }
        const Int32 profile = FindBestTriggerMatch(triggers, enabled, activeMouse, activeMods, IsVirtualKeyDown);
        if (profile < 0) return false;

        const TriggerBinding matchedTrigger = settings.shortcutSets[profile].trigger;
        InputResult("已捕获快捷触发", "Shortcut captured");
        StopPreview();

        double screenX = 0, screenY = 0;
        if (!ScreenPointer(screenX, screenY) || !ConfigureScreen(bd, screenX, screenY))
        { InputResult("浮层不可用：保留原生行为", "Overlay unavailable: Native behavior"); return false; }

        _preview = false;
        g_previewActive = false;
        _cx = std::round(msg.GetFloat(BFM_INPUT_X)); _cy = std::round(msg.GetFloat(BFM_INPUT_Y));
        _dx = _dy = 0; _hit = MenuSelection(); _view = bd; _visible = false;

        Bool prepared = false;
        const auto ensurePrepared = [&]() {
            if (!prepared) { Prepare(settings, profile, mode, revision); prepared = true; }
        };
        if (settings.delay == 0)
        {
            ensurePrepared();
            _visible = true;
        }

        Bool crossed = false, cancelled = false;
        Float dx = 0, dy = 0, gestureX = 0, gestureY = 0;
        BaseContainer channels;
        const UInt32 start = static_cast<UInt32>(GeGetTimer());
        win->MouseDragStart(dragKey, _cx, _cy, MOUSEDRAGFLAGS::DONTHIDEMOUSE | MOUSEDRAGFLAGS::NOMOVE);
        if (_visible) PaintOverlay();

        while (win->MouseDrag(&dx, &dy, &channels) == MOUSEDRAGRESULT::CONTINUE)
        {
            gestureX += dx; gestureY += dy;
            double pointerX = _originX, pointerY = _originY;
            ScreenPointer(pointerX, pointerY);
            if (!crossed && (CrossedThreshold(gestureX, gestureY, 10) ||
                CrossedThreshold((pointerX - _originX) / _dpiScale, (pointerY - _originY) / _dpiScale, 10)))
            {
                crossed = true;
            }
            if (!HostInForeground() || _displayFailed) { cancelled = true; break; }
            const Bool show = crossed || static_cast<UInt32>(GeGetTimer()) - start >= static_cast<UInt32>(settings.delay);
            if (show)
            {
                ensurePrepared();
                _dx = (pointerX - _placement.x) / _placement.scale;
                _dy = (pointerY - _placement.y) / _placement.scale;
                const Bool changed = crossed ? UpdateSelection(_dx, _dy) : false;
                if (!_visible || changed) { _visible = true; PaintOverlay(); }
            }
            if (dx == 0 && dy == 0) GeSleep(8);
        }
        const MOUSEDRAGRESULT result = win->MouseDragEnd();
        if (crossed && !cancelled)
        {
            ensurePrepared();
            double pointerX = _originX, pointerY = _originY;
            ReadPointer(pointerX, pointerY);
            UpdateSelection(_dx, _dy);
        }
        _visible = false; _view = nullptr; _overlay.Hide();

        if (cancelled || _displayFailed || result != MOUSEDRAGRESULT::FINISHED)
        {
            ClearPopup();
            InputResult("已取消", "Cancelled");
            return true;
        }
        if (!crossed)
        {
            ClearPopup();
            const Bool native = IsPlainRightClick(matchedTrigger) && settings.keepClick;
            if (native) InputResult("短按：打开原生菜单", "Short click: Native menu");
            else InputResult("中心取消", "Cancelled at center");
            return !native;
        }
        const Slot* command = SelectedCommand();
        const Bool unavailable = Unavailable();
        Int32 chosenAction = 0, chosenSubId = 0;
        if (command) { chosenAction = command->action; chosenSubId = command->subId; }
        ClearPopup();
        if (!command)
        {
            if (unavailable) InputResult("当前功能不可用", "Command unavailable");
            else InputResult("已取消", "Cancelled");
            return true;
        }
        g_pending.action = chosenAction; g_pending.subId = chosenSubId; g_pending.document = doc;
        SpecialEventAdd(kDispatcherId);
        return true;
    }

    // Handles MMB / Mouse X1 / Mouse X2 viewport triggers captured via Win32 WH_GETMESSAGE,
    // because Cinema 4D's SceneHookData::MouseInput does not dispatch MMB or X1/X2 events.
    void RunNativeMouseSession(const PendingNativeTrigger& trig)
    {
        if (!g_settings || !g_settings->enabled || !trig.document || trig.document != GetActiveDocument() || !trig.view)
            return;

        if (g_inputStatus) ++g_inputStatus->rightClicks;
        InputResult("已捕获快捷触发", "Shortcut captured");
        StopPreview();

        if (!ConfigureScreen(trig.view, trig.originX, trig.originY))
        {
            InputResult("浮层不可用：保留原生行为", "Overlay unavailable: Native behavior");
            return;
        }

        const Settings settings = *g_settings;
        const UInt64 revision = g_settingsRevision;
        _preview = false;
        g_previewActive = false;
        _dx = _dy = 0;
        _hit = MenuSelection();
        _view = trig.view;
        _visible = false;

        Bool prepared = false;
        const auto ensurePrepared = [&]() {
            if (!prepared) { Prepare(settings, trig.profile, trig.mode, revision); prepared = true; }
        };
        if (settings.delay == 0)
        {
            ensurePrepared();
            _visible = true;
            PaintOverlay();
        }

        HWND captureWnd = (trig.hwnd && IsWindow(trig.hwnd)) ? trig.hwnd : nullptr;
        if (captureWnd) SetCapture(captureWnd);

        Bool crossed = false, cancelled = false, sawReleaseMsg = false;
        double lastX = _originX, lastY = _originY;
        const UInt32 start = static_cast<UInt32>(GeGetTimer());

        while (!cancelled && !sawReleaseMsg && IsVirtualKeyDown(trig.vk))
        {
            MSG queued{};
            while (PeekMessageW(&queued, nullptr, WM_MOUSEFIRST, WM_MOUSELAST, PM_REMOVE))
            {
                DecodedNativeMouseEvent ev{};
                if (DecodeExtraMouseMessage(queued.message, static_cast<uintptr_t>(queued.wParam), ev) &&
                    !ev.isDown && ev.mouse == trig.mouse)
                {
                    sawReleaseMsg = true;
                    g_swallowUpMouse = -1;
                }
            }
            if (IsVirtualKeyDown(VK_ESCAPE) || !HostInForeground() || _displayFailed)
            {
                cancelled = true;
                break;
            }
            double pointerX = lastX, pointerY = lastY;
            ScreenPointer(pointerX, pointerY);
            if (!crossed && CrossedThreshold((pointerX - _originX) / _dpiScale, (pointerY - _originY) / _dpiScale, 10))
                crossed = true;

            const Bool show = crossed || static_cast<UInt32>(GeGetTimer()) - start >= static_cast<UInt32>(settings.delay);
            if (show)
            {
                ensurePrepared();
                _dx = (pointerX - _placement.x) / _placement.scale;
                _dy = (pointerY - _placement.y) / _placement.scale;
                const Bool changed = crossed ? UpdateSelection(_dx, _dy) : false;
                if (!_visible || changed) { _visible = true; PaintOverlay(); }
            }

            if (pointerX == lastX && pointerY == lastY) GeSleep(6);
            lastX = pointerX;
            lastY = pointerY;
        }

        if (captureWnd && GetCapture() == captureWnd) ReleaseCapture();

        // Drain any immediately queued release message for this button so C4D never receives an orphan UP.
        MSG drain{};
        while (PeekMessageW(&drain, nullptr, WM_MOUSEFIRST, WM_MOUSELAST, PM_REMOVE))
        {
            DecodedNativeMouseEvent ev{};
            if (DecodeExtraMouseMessage(drain.message, static_cast<uintptr_t>(drain.wParam), ev) &&
                !ev.isDown && ev.mouse == trig.mouse)
            {
                sawReleaseMsg = true;
                g_swallowUpMouse = -1;
            }
        }
        if (!sawReleaseMsg && g_swallowUpMouse == trig.mouse)
            g_swallowUpDeadline = static_cast<UInt32>(GeGetTimer()) + 500;

        double finalX = _originX, finalY = _originY;
        if (ScreenPointer(finalX, finalY) && !crossed &&
            CrossedThreshold((finalX - _originX) / _dpiScale, (finalY - _originY) / _dpiScale, 10))
        {
            crossed = true;
        }
        if (crossed && !cancelled)
        {
            ensurePrepared();
            ReadPointer(finalX, finalY);
            UpdateSelection(_dx, _dy);
        }
        _visible = false;
        _view = nullptr;
        _overlay.Hide();

        if (cancelled || _displayFailed)
        {
            ClearPopup();
            InputResult("已取消", "Cancelled");
            return;
        }
        if (!crossed)
        {
            ClearPopup();
            InputResult("中心取消", "Cancelled at center");
            return;
        }
        const Slot* command = SelectedCommand();
        const Bool unavailable = Unavailable();
        Int32 chosenAction = 0, chosenSubId = 0;
        if (command) { chosenAction = command->action; chosenSubId = command->subId; }
        ClearPopup();
        if (!command)
        {
            if (unavailable) InputResult("当前功能不可用", "Command unavailable");
            else InputResult("已取消", "Cancelled");
            return;
        }
        g_pending.action = chosenAction;
        g_pending.subId = chosenSubId;
        g_pending.document = trig.document;
    }
};

MenuSession* g_session = nullptr;

LRESULT CALLBACK ViewportMouseGetMsgProc(int code, WPARAM wParam, LPARAM lParam)
{
    if (code == HC_ACTION && wParam == PM_REMOVE && lParam != 0 && GeIsMainThread())
    {
        MSG* msg = reinterpret_cast<MSG*>(lParam);
        DecodedNativeMouseEvent ev{};
        if (DecodeExtraMouseMessage(msg->message, static_cast<uintptr_t>(msg->wParam), ev))
        {
            if (!ev.isDown)
            {
                if (!g_nativeDragActive && g_swallowUpMouse == ev.mouse)
                {
                    if (static_cast<Int32>(static_cast<UInt32>(GeGetTimer()) - g_swallowUpDeadline) < 0)
                        msg->message = WM_NULL;
                    g_swallowUpMouse = -1;
                }
            }
            else if (!g_nativeDragActive && !g_nativeTrigger.active && g_settings && g_settings->enabled && g_session)
            {
                if (g_previewActive) StopPreview();
                BaseDocument* doc = GetActiveDocument();
                if (doc)
                {
                    const Int32 mode = DocumentMode(doc);
                    const int activeMods = ActiveModifiersWin32();
                    std::vector<TriggerBinding> triggers;
                    std::vector<bool> enabled;
                    triggers.reserve(g_settings->shortcutSets.size());
                    enabled.reserve(g_settings->shortcutSets.size());
                    for (const auto& set : g_settings->shortcutSets)
                    {
                        triggers.push_back(set.trigger);
                        enabled.push_back(set.modes[mode].enabled != 0);
                    }
                    const Int32 profile = FindBestTriggerMatch(triggers, enabled, ev.mouse, activeMods, IsVirtualKeyDown);
                    if (profile >= 0)
                    {
                        POINT pt = msg->pt;
                        GetCursorPos(&pt);
                        if (BaseDraw* hitBd = FindViewportForNativeClick(doc, msg->hwnd, pt))
                        {
                            msg->message = WM_NULL;
                            g_swallowUpMouse = ev.mouse;
                            g_swallowUpDeadline = static_cast<UInt32>(GeGetTimer()) + 30000;
                            g_nativeTrigger = {true, ev.mouse, ev.vk, profile, mode,
                                static_cast<double>(pt.x), static_cast<double>(pt.y), doc, hitBd, msg->hwnd};
                            SpecialEventAdd(kDispatcherId);
                        }
                    }
                }
            }
        }
    }
    return CallNextHookEx(g_mouseHook, code, wParam, lParam);
}

inline void EnsureMouseHookInstalled()
{
    if (!g_mouseHook && GeIsMainThread())
        g_mouseHook = SetWindowsHookExW(WH_GETMESSAGE, &ViewportMouseGetMsgProc, nullptr, GetCurrentThreadId());
}

class Dispatcher : public MessageData
{
public:
    Int32 GetTimer() override { return g_previewActive ? 50 : 0; }
    Bool CoreMessage(Int32 id, const BaseContainer&) override
    {
        if (id == MSG_TIMER && g_previewActive)
        {
            BaseContainer keyboard;
            const Bool escape = GetInputState(BFM_INPUT_KEYBOARD, KEY_ESC, keyboard) && keyboard.GetInt32(BFM_INPUT_VALUE) != 0;
            if (escape || !HostInForeground() || GetActiveDocument() != g_previewDocument ||
                static_cast<Int32>(static_cast<UInt32>(GeGetTimer()) - g_previewEnd) >= 0)
            {
                StopPreview();
            }
        }
        if (id != kDispatcherId) return true;
        if (g_nativeTrigger.active && g_session && !g_nativeDragActive)
        {
            const PendingNativeTrigger trig = g_nativeTrigger;
            g_nativeTrigger = PendingNativeTrigger();
            g_nativeDragActive = true;
            g_session->RunNativeMouseSession(trig);
            g_nativeDragActive = false;
        }
        if (!g_pending.action) return true;
        const PendingCommand pending = g_pending; g_pending = PendingCommand();
        BaseDocument* doc = GetActiveDocument();
        if (!doc || doc != pending.document) return true;
        StopAllThreads();
        switch (pending.action)
        {
            case kPoints: doc->SetMode(Mpoints); break;
            case kEdges: doc->SetMode(Medges); break;
            case kPolygons: doc->SetMode(Mpolygons); break;
            case kModel: doc->SetMode(Mmodel); break;
            case kObject: doc->SetMode(Mobject); break;
            default:
                if (pending.action <= 0 || !IsCommandEnabled(pending.action)) { InputResult("当前功能不可用", "Command unavailable"); return true; }
                CallCommand(pending.action, pending.subId); break;
        }
        EventAdd(); ActionResult(pending.action); return true;
    }
};

class MarkingSceneHook : public SceneHookData
{
public:
    static NodeData* Alloc() { return NewObjClear(MarkingSceneHook); }
    Bool GetCursorInfo(BaseSceneHook* node, BaseDocument* doc, BaseDraw* bd, Float x, Float y, BaseContainer& bc) override
    {
        EnsureMouseHookInstalled();
        RecordViewportHwndAtCursor();
        return SceneHookData::GetCursorInfo(node, doc, bd, x, y, bc);
    }
    Bool MouseInput(BaseSceneHook* node, BaseDocument* doc, BaseDraw* bd, EditorWindow* win, const BaseContainer& msg) override
    {
        EnsureMouseHookInstalled();
        if (g_session && g_session->OnMouseInput(node, doc, bd, win, msg)) return true;
        return SceneHookData::MouseInput(node, doc, bd, win, msg);
    }
};

void StopPreview()
{
    g_previewActive = false; g_previewDocument = nullptr;
    if (g_session) g_session->EndPreview();
}

void ShowPreview(const Settings& settings, Int32 profile, Int32 parent, Int32 mode)
{
    BaseDocument* doc = GetActiveDocument(); if (!doc || !g_session) return;
    StopPreview();
    BaseContainer encoded; Encode(settings, encoded); Settings normalized; Decode(encoded, normalized);
    const Int32 maxProfile = Max(0, static_cast<Int32>(normalized.shortcutSets.size()) - 1);
    g_session->StartPreview(doc, normalized, ClampValue(profile, 0, maxProfile), parent, ClampValue(mode, 0, kModeCount - 1));
}

Bool Register()
{
    g_factoryDefaults = NewObjClear(Settings);
    g_settings = NewObjClear(Settings);
    g_inputStatus = NewObjClear(InputStatus);
    g_buttonClipboard = NewObjClear(ButtonFunctionClipboard<Slot>);
    g_session = NewObjClear(MenuSession);
    if (!g_factoryDefaults || !g_settings || !g_inputStatus || !g_buttonClipboard || !g_session) return false;
    ReadConfiguration(BuiltInConfiguration(), *g_factoryDefaults);
    DetectHostLanguage();
    Defaults(*g_settings);
    LoadSavedConfiguration(*g_settings);
    ++g_settingsRevision;
    if (!RegisterMessagePlugin(kDispatcherId, "Marking Menu Dispatcher"_s, 0, NewObjClear(Dispatcher))) return false;
    if (!RegisterSceneHookPlugin(kSceneHookId, "C4D Marking Menu"_s, 0, MarkingSceneHook::Alloc, kInteractionPriority, 0)) return false;
    if (!RegisterCommandPlugin(kSettingsId, Text("右键滑动菜单 · 设置", "Marking Menu · Settings", g_settings->language), 0, nullptr,
        Text("配置右键快捷菜单", "Configure viewport marking menus", g_settings->language), NewObjClear(SettingsCommand))) return false;
    EnsureMouseHookInstalled();
    GePrint(String("[C4D Marking Menu] v") + String(kPluginVersion) + String(" (") + String(kPluginLicense) +
        String(") loaded — Plugin IDs ") + String::IntToString(kSettingsId) + String("/") +
        String::IntToString(kSceneHookId) + String("/") + String::IntToString(kDispatcherId) +
        String(", SDK ") + String::IntToString(API_VERSION) + String(" / Windows."));
    return true;
}
}

Bool MARKING_CINEMA_SCOPE PluginStart() { return marking::Register(); }
void MARKING_CINEMA_SCOPE PluginEnd()
{
    if (marking::g_mouseHook)
    {
        UnhookWindowsHookEx(marking::g_mouseHook);
        marking::g_mouseHook = nullptr;
    }
    marking::g_nativeTrigger = marking::PendingNativeTrigger();
    marking::g_nativeDragActive = false;
    marking::g_swallowUpMouse = -1;
    marking::g_viewportHwnds.clear();
    marking::StopPreview();
    marking::g_pending = marking::PendingCommand();
    DeleteObj(marking::g_session);
    DeleteObj(marking::g_settings);
    DeleteObj(marking::g_factoryDefaults);
    DeleteObj(marking::g_inputStatus);
    DeleteObj(marking::g_buttonClipboard);
    DeleteObj(marking::g_sharedCatalog);
}
Bool MARKING_CINEMA_SCOPE PluginMessage(Int32 id, void*)
{
    if (id == C4DPL_INIT_SYS) return g_resource.Init();
    return false;
}
