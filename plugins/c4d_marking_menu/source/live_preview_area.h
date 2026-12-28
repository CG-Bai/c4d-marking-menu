// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_LIVE_PREVIEW_AREA_H
#define MARKING_LIVE_PREVIEW_AREA_H
#include "menu_layout.h"
#include <vector>

namespace marking
{
enum class PreviewTargetKind { None = 0, Radial, MissingRadial, Lower, AddLower };

struct PreviewTarget
{
    PreviewTargetKind kind = PreviewTargetKind::None;
    int index = -1; // 0..7 for Radial/MissingRadial, 0..N-1 for Lower
    int uid = 0;    // Stable extra button uid for Lower

    bool valid() const { return kind != PreviewTargetKind::None; }
    bool SameSlot(const PreviewTarget& o) const
    {
        if (kind != o.kind) return false;
        if (kind == PreviewTargetKind::Lower) return uid > 0 && uid == o.uid;
        return index == o.index;
    }
    bool operator==(const PreviewTarget& o) const { return kind == o.kind && index == o.index && uid == o.uid; }
    bool operator!=(const PreviewTarget& o) const { return !(*this == o); }
};

struct PreviewHitGeometry
{
    ButtonRect radialRects[8]{};
    bool radialPresent[8]{};
    std::vector<ButtonRect> lowerRects;
    std::vector<int> lowerUids;
    ButtonRect addLowerRect{};
};

// Pure geometry hit-testing shared by the live preview widget and standalone unit tests.
inline PreviewTarget HitTestPreviewGeometry(const PreviewHitGeometry& geom, double mx, double my,
    bool fallbackAddLower = false, bool canAddLower = true)
{
    for (int r = 0; r < 8; ++r)
    {
        if (geom.radialRects[r].Contains(mx, my))
            return {geom.radialPresent[r] ? PreviewTargetKind::Radial : PreviewTargetKind::MissingRadial, r, 0};
    }
    for (int i = 0; i < static_cast<int>(geom.lowerRects.size()); ++i)
    {
        if (geom.lowerRects[i].Contains(mx, my))
            return {PreviewTargetKind::Lower, i, i < static_cast<int>(geom.lowerUids.size()) ? geom.lowerUids[i] : 0};
    }
    if (canAddLower && (geom.addLowerRect.Contains(mx, my) || fallbackAddLower))
        return {PreviewTargetKind::AddLower, -1, 0};
    return {};
}

// Computes the destination slot index (0..N-1) when dragging a lower button in 1-column or multi-column grids.
inline int ComputeLowerDropIndex(const PreviewHitGeometry& geom, double px, double py)
{
    const int count = static_cast<int>(geom.lowerRects.size());
    if (count <= 0) return -1;
    // Detect whether buttons share the same X column (1-column vertical stack).
    bool singleColumn = true;
    for (int i = 1; i < count; ++i)
    {
        if (std::abs(geom.lowerRects[i].x - geom.lowerRects[0].x) > 1.0)
        {
            singleColumn = false;
            break;
        }
    }
    if (singleColumn)
    {
        if (py <= geom.lowerRects[0].y) return 0;
        for (int i = 0; i < count; ++i)
        {
            const auto& r = geom.lowerRects[i];
            if (py <= r.y + r.height + kListGap * 0.5) return i;
        }
        return count - 1;
    }
    // Multi-column grid: direct hit first, else nearest button center.
    for (int i = 0; i < count; ++i)
        if (geom.lowerRects[i].Contains(px, py)) return i;
    int best = 0;
    double bestDist = 1e30;
    for (int i = 0; i < count; ++i)
    {
        const auto& r = geom.lowerRects[i];
        const double dx = px - (r.x + r.width * 0.5);
        const double dy = py - (r.y + r.height * 0.5);
        const double d = dx * dx + dy * dy;
        if (d < bestDist) { bestDist = d; best = i; }
    }
    return best;
}

inline int ComputeLowerDropIndex(const PreviewHitGeometry& geom, double py)
{
    return ComputeLowerDropIndex(geom, 0.0, py);
}
} // namespace marking

#ifdef C4D_H__
#include "menu_graphics.h"
#include "modern_ui.h"
#include "command_drag.h"
#include <array>
#include <cmath>
#include <functional>

namespace marking::ui
{
using namespace cinema;

enum PreviewHeaderAction { PRV_MODE = 110, PRV_VIEWPORT, PRV_CLOSE_VIEWPORT };

class PreviewHeaderArea : public InteractiveArea
{
    Int32 _previewMode = kObjectMode;
    Int32 _language = 0;
    Bool _viewportPreviewActive = false;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
public:
    void Sync(Int32 previewMode, Int32 language, Bool viewportPreviewActive)
    {
        _previewMode = previewMode;
        _language = language;
        _viewportPreviewActive = viewportPreviewActive;
    }

    Bool GetMinSize(Int32& w, Int32& h) override { w = 220; h = 42; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kSurface); DrawRectangle(0, 0, W, H);
        DrawSetPen(kBorder);
        DrawLine(0, H - 1, W, H - 1);

        DrawLabel(*this, T("实时预览", "LIVE PREVIEW"), 14, H / 2, 110, kTextMuted, true);

        Int32 rx = W - 12;

        // Compact 3D viewport overlay preview toggle button
        const String vpText = _viewportPreviewActive ? T("关闭3D", "Close 3D") : T("▶ 3D预览", "▶ 3D");
        DrawSetFont(FONT_STANDARD);
        const Int32 vpW = Max(60, DrawGetTextWidth(vpText) + 18);
        rx -= vpW;
        const Int32 vpAction = _viewportPreviewActive ? PRV_CLOSE_VIEWPORT : PRV_VIEWPORT;
        const Bool vpHov = IsHovered(vpAction, 0);
        DrawPill(*this, rx, 8, vpW, 26, 5.0, vpText,
            _viewportPreviewActive ? (vpHov ? kPrimaryFillHover : kPrimaryFill) : (vpHov ? kCardHover : kCard),
            _viewportPreviewActive ? kPrimaryBorder : (vpHov ? kBorderLight : kBorder),
            _viewportPreviewActive ? kText : (vpHov ? kText : kTextMuted), _viewportPreviewActive);
        AddHit(rx, 8, vpW, 26, vpAction, 0);

        // Preview mode selector pill
        rx -= 6;
        const String pmLabel = ModeName(_previewMode, _language) + String(" ▾");
        const Int32 pmW = Max(84, DrawGetTextWidth(pmLabel) + 20);
        rx -= pmW;
        if (rx > 102)
        {
            const Bool pmHov = IsHovered(PRV_MODE, 0);
            DrawPill(*this, rx, 8, pmW, 26, 5.0, pmLabel,
                pmHov ? kCardHover : kCard, pmHov ? kBorderLight : kBorder, kText, false);
            AddHit(rx, 8, pmW, 26, PRV_MODE, 0);
        }
    }
};

class PreviewTipArea : public GeUserArea
{
    String _text;
    Bool _active = false;
    Bool _error = false;
public:
    void Sync(const String& text, Bool active = false, Bool error = false)
    {
        _text = text;
        _active = active;
        _error = error;
    }

    Bool GetMinSize(Int32& w, Int32& h) override { w = 220; h = 28; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kSurface); DrawRectangle(0, 0, W, H);
        DrawSetPen(kBorder);
        DrawLine(0, 0, W, 0);

        const Vector dotCol = _error ? Rgb(224, 96, 96) : (_active ? Rgb(92, 184, 255) : kDotOff);
        FillCircle(*this, 14.0, H / 2.0, 3.0, dotCol);
        const Vector textCol = _error ? Rgb(238, 130, 130) : (_active ? kText : kTextDim);
        DrawLabel(*this, _text, 24, H / 2, Max(40, W - 34), textCol, _active);
    }
};

class LivePreviewArea : public GeUserArea
{
    struct VisualSlot
    {
        BaseBitmap* tiles[2] = {};
        Bool available = true;
    };

    Settings _settings;
    Profile _menu;
    Vector _accent = Vector(0.20, 0.55, 0.85);
    Int32 _language = 0;
    Bool _editable = true;
    Bool _canAddLower = true;
    Bool _empty = false;

    BaseContainer _cacheKey;
    PreviewHitGeometry _geom;
    VisualSlot _radial[8];
    std::vector<VisualSlot> _lower;
    BaseBitmap* _center[2] = {};
    ButtonRect _contentBounds{-160, -160, 320, 380};
    Int32 _deadZone = 24;
    Int32 _minHeight = 420;
    double _lastScale = 1.0;

    PreviewTarget _hoverTarget;
    PreviewTarget _selectedTarget;
    PreviewTarget _dragTarget;
    DroppedCommand _dragCommand;
    Bool _dragging = false;

    Bool _reordering = false;
    PreviewTarget _reorderSource;
    Int32 _reorderLowerTarget = -1;
    Int32 _reorderRadialTarget = -1;

    std::function<void(const PreviewTarget&)> _onClick;
    std::function<void(const PreviewTarget&)> _onRightClick;
    std::function<void(const PreviewTarget&, const DroppedCommand&)> _onDrop;
    std::function<void(Int32, Int32, Bool)> _onReorderLower;
    std::function<void(Int32, Int32)> _onReorderRadial;
    std::function<void(const String&, Bool, Bool)> _onDragTip;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }

    void FreeTiles()
    {
        for (auto& r : _radial) for (auto& bmp : r.tiles) BaseBitmap::Free(bmp);
        for (auto& l : _lower) for (auto& bmp : l.tiles) BaseBitmap::Free(bmp);
        _lower.clear();
        for (auto& bmp : _center) BaseBitmap::Free(bmp);
    }

    static Bool SlotAvailable(const Slot& slot)
    {
        return IsSubmenu(slot.action) || (slot.action >= kObject && slot.action < 0) ||
            (slot.action > 0 && IsCommandEnabled(slot.action));
    }

    static BaseContainer BuildCacheKey(const Settings& settings, const Profile& menu, const Vector& accent)
    {
        BaseContainer key;
        key.SetInt32(1, settings.deadZone);
        key.SetInt32(2, settings.radius);
        key.SetInt32(3, settings.language);
        key.SetInt32(4, settings.transparency);
        key.SetBool(5, g_hostChinese);
        key.SetVector(6, accent);
        key.SetContainer(7, EncodeStyle(settings.style));
        key.SetContainer(8, EncodeProfile(menu));
        BaseContainer avail;
        for (Int32 r = 0; r < 8; ++r)
            avail.SetBool(r, (menu.radialMask & (1 << r)) != 0 && SlotAvailable(menu.slots[r]));
        for (Int32 i = 0; i < static_cast<Int32>(menu.extras.size()); ++i)
            avail.SetBool(100 + i, SlotAvailable(menu.extras[i]));
        key.SetContainer(9, avail);
        return key;
    }

    void RebuildTiles()
    {
        FreeTiles();
        _geom = PreviewHitGeometry{};
        _deadZone = _settings.deadZone;

        const Int32 radialMask = _menu.radialMask & 0xFF;
        std::vector<Slot> allSlots(_menu.slots, _menu.slots + 8);
        allSlots.insert(allSlots.end(), _menu.extras.begin(), _menu.extras.end());

        AutoAlloc<GeClipMap> measure;
        if (!measure || measure->Init(1, 1, 32) != IMAGERESULT::OK) return;
        measure->BeginDraw();
        std::vector<MenuOffset> sizes = SlotButtonSizes(*measure, allSlots, _settings, true, 1.0);
        UniformButtonSizes(sizes, 8);

        Int32 maxWidth = 44, maxHeight = 24;
        for (Int32 r = 0; r < 8; ++r)
        {
            const Bool present = (radialMask & (1 << r)) != 0;
            _geom.radialPresent[r] = present;
            if (!present)
            {
                maxWidth = Max(maxWidth, 92);
                maxHeight = Max(maxHeight, Max(28, _settings.style.height));
                continue;
            }
            const Slot& slot = _menu.slots[r];
            const Bool avail = SlotAvailable(slot);
            _radial[r].available = avail;
            const String name = SlotName(slot, _language) + (IsSubmenu(slot.action) ? String("  ▸") : String());
            const ButtonStyle& style = slot.overrideStyle ? slot.style : _settings.style;
            AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(slot.action)) : nullptr);
            const Int32 w = sizes[r].x, h = sizes[r].y;
            maxWidth = Max(maxWidth, w); maxHeight = Max(maxHeight, h);
            const Vector highlight = style.profileAccent ? _accent : style.highlight;
            _radial[r].tiles[0] = LabelTile(name, w, h, style.background, style.border,
                avail ? style.foreground : style.foreground * 0.45, _settings.transparency, style, false, icon, avail, 1.0);
            _radial[r].tiles[1] = LabelTile(name, w, h, highlight * 0.65, highlight, style.foreground,
                _settings.transparency, style, false, icon, true, 1.0);
        }

        _lower.resize(_menu.extras.size());
        _geom.lowerRects.resize(_menu.extras.size());
        _geom.lowerUids.resize(_menu.extras.size());
        for (Int32 i = 0; i < static_cast<Int32>(_menu.extras.size()); ++i)
        {
            const Slot& slot = _menu.extras[i];
            const Bool avail = SlotAvailable(slot);
            _lower[i].available = avail;
            _geom.lowerUids[i] = slot.uid;
            const String name = SlotName(slot, _language) + (IsSubmenu(slot.action) ? String("  ▸") : String());
            const ButtonStyle& style = slot.overrideStyle ? slot.style : _settings.style;
            AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(slot.action)) : nullptr);
            const Int32 w = sizes[8 + i].x, h = sizes[8 + i].y;
            const Vector highlight = style.profileAccent ? _accent : style.highlight;
            _lower[i].tiles[0] = LabelTile(name, w, h, style.background, style.border,
                avail ? style.foreground : style.foreground * 0.45, _settings.transparency, style, false, icon, avail, 1.0);
            _lower[i].tiles[1] = LabelTile(name, w, h, highlight * 0.65, highlight, style.foreground,
                _settings.transparency, style, false, icon, true, 1.0);
        }

        // Center cancel circle (matching live marking menu)
        AutoAlloc<BaseBitmap> cancelIcon; cancelIcon.Assign(_settings.style.icons ? NativeIcon(RESOURCEIMAGE_CLOSERRELEASED) : nullptr);
        const String cancel = cancelIcon ? String() : (_deadZone < 24 ? "×"_s : Text("取消", "Cancel", _language));
        const Vector centerAccent = _settings.style.profileAccent ? _accent : _settings.style.highlight;
        for (Int32 i = 0; i < 2; ++i)
            _center[i] = LabelTile(cancel, _deadZone * 2, _deadZone * 2, _settings.style.background,
                i ? centerAccent : _settings.style.border, _settings.style.foreground, _settings.transparency,
                _settings.style, true, cancelIcon, true, 1.0);
        measure->EndDraw();

        // Compute radial positions using the exact same MenuRadius/MenuPosition math as runtime
        const Int32 radius = MenuRadius(_settings.radius, _deadZone, maxWidth, maxHeight);
        double minX = -static_cast<double>(_deadZone), maxX = static_cast<double>(_deadZone);
        double minY = -static_cast<double>(_deadZone), maxY = static_cast<double>(_deadZone);
        const Int32 placeholderW = 92;
        const Int32 placeholderH = Max(28, _settings.style.height);

        for (Int32 r = 0; r < 8; ++r)
        {
            const MenuOffset pos = MenuPosition(r, radius);
            const Int32 w = _geom.radialPresent[r] && _radial[r].tiles[0] ? _radial[r].tiles[0]->GetBw() : placeholderW;
            const Int32 h = _geom.radialPresent[r] && _radial[r].tiles[0] ? _radial[r].tiles[0]->GetBh() : placeholderH;
            const ButtonRect rect{pos.x - w / 2.0, pos.y - h / 2.0, static_cast<double>(w), static_cast<double>(h)};
            _geom.radialRects[r] = rect;
            minX = std::min(minX, rect.x); minY = std::min(minY, rect.y);
            maxX = std::max(maxX, rect.x + rect.width); maxY = std::max(maxY, rect.y + rect.height);
        }

        // Arrange lower buttons in 1..4 centered columns below the radial wheel (matching runtime layout)
        const double listTop = radius + maxHeight / 2.0 + kTileGap + 4.0;
        const Int32 lowerCount = static_cast<Int32>(_menu.extras.size());
        const Int32 cols = lowerCount > 0 ? ClampValue(_menu.lowerColumns, 1, Min(4, lowerCount)) : 1;
        double tileW = _menu.extras.empty() ? 168.0 : static_cast<double>(sizes[8].x);
        double tileH = _menu.extras.empty() ? static_cast<double>(kTileHeight) : static_cast<double>(sizes[8].y);
        for (Int32 i = 0; i < lowerCount; ++i)
        {
            if (_lower[i].tiles[0])
            {
                tileW = std::max(tileW, static_cast<double>(_lower[i].tiles[0]->GetBw()));
                tileH = std::max(tileH, static_cast<double>(_lower[i].tiles[0]->GetBh()));
            }
        }
        const double totalLowerW = cols * tileW + (cols - 1) * kListGap;
        double listBottom = listTop;
        for (Int32 i = 0; i < lowerCount; ++i)
        {
            const Int32 col = i % cols;
            const Int32 row = i / cols;
            const ButtonRect rect{
                -totalLowerW / 2.0 + col * (tileW + kListGap),
                listTop + row * (tileH + kListGap),
                tileW, tileH};
            _geom.lowerRects[i] = rect;
            listBottom = std::max(listBottom, rect.y + rect.height + kListGap);
            minX = std::min(minX, rect.x); maxX = std::max(maxX, rect.x + rect.width);
            maxY = std::max(maxY, rect.y + rect.height);
        }

        // Bottom "+ Add Lower / Drop command here" pill
        const double addW = std::max(lowerCount > 0 ? std::min(totalLowerW, 240.0) : tileW, 184.0);
        const double addH = 30.0;
        _geom.addLowerRect = {-addW / 2.0, listBottom + 4.0, addW, addH};
        minX = std::min(minX, _geom.addLowerRect.x);
        maxX = std::max(maxX, _geom.addLowerRect.x + _geom.addLowerRect.width);
        maxY = std::max(maxY, _geom.addLowerRect.y + _geom.addLowerRect.height);

        _contentBounds = {minX, minY, std::max(1.0, maxX - minX), std::max(1.0, maxY - minY)};
        UpdateMinHeight(GetWidth());
    }

    void ComputeTransform(Int32 viewW, double& scale, double& originX, double& originY) const
    {
        const double padX = 14.0, padTop = 18.0;
        const double availW = std::max(120.0, static_cast<double>(viewW) - 2.0 * padX);
        scale = std::min(1.0, std::max(0.45, availW / std::max(1.0, _contentBounds.width)));
        originX = (static_cast<double>(viewW) - _contentBounds.width * scale) * 0.5 - _contentBounds.x * scale;
        originY = padTop - _contentBounds.y * scale;
    }

    void UpdateMinHeight(Int32 viewW)
    {
        const Int32 effectiveW = viewW > 80 ? viewW : 420;
        double scale = 1.0, ox = 0.0, oy = 0.0;
        ComputeTransform(effectiveW, scale, ox, oy);
        _lastScale = scale;
        _minHeight = Max(400, static_cast<Int32>(std::ceil(_contentBounds.height * scale + 38.0)));
    }

    String TargetTitle(const PreviewTarget& target) const
    {
        switch (target.kind)
        {
            case PreviewTargetKind::Radial:
            case PreviewTargetKind::MissingRadial:
                return DirectionName(target.index, _language);
            case PreviewTargetKind::Lower:
                return T("下方 ", "Lower ") + String::IntToString(target.index + 1);
            case PreviewTargetKind::AddLower:
                return T("新增下方按钮", "New Lower Button");
            default:
                return String();
        }
    }

    void ClearDragVisuals()
    {
        if (_dragging || _dragTarget.valid())
        {
            _dragging = false;
            _dragTarget = PreviewTarget{};
            _dragCommand = DroppedCommand{};
            if (_onDragTip) _onDragTip(String(), false, false);
            Redraw();
        }
    }

public:
    ~LivePreviewArea() override { FreeTiles(); }

    void SetClickHandler(std::function<void(const PreviewTarget&)> fn) { _onClick = std::move(fn); }
    void SetRightClickHandler(std::function<void(const PreviewTarget&)> fn) { _onRightClick = std::move(fn); }
    void SetDropHandler(std::function<void(const PreviewTarget&, const DroppedCommand&)> fn) { _onDrop = std::move(fn); }
    void SetReorderLowerHandler(std::function<void(Int32, Int32, Bool)> fn) { _onReorderLower = std::move(fn); }
    void SetReorderRadialHandler(std::function<void(Int32, Int32)> fn) { _onReorderRadial = std::move(fn); }
    void SetDragTipHandler(std::function<void(const String&, Bool, Bool)> fn) { _onDragTip = std::move(fn); }
    void SetSelectedTarget(const PreviewTarget& target)
    {
        if (target != _selectedTarget)
        {
            _selectedTarget = target;
            Redraw();
        }
    }
    const PreviewTarget& SelectedTarget() const { return _selectedTarget; }

    // Returns true if the required vertical content height changed (caller should LayoutChanged the scroll group).
    Bool Sync(const Settings& draft, const MenuEditBuffer& editing, Int32 profile, Int32 previewMode, Bool canAddLower)
    {
        _language = draft.language;
        _editable = editing.selected != 0;
        _canAddLower = canAddLower;
        const Int32 prevHeight = _minHeight;
        if (profile < 0 || profile >= static_cast<Int32>(draft.shortcutSets.size()))
        {
            _empty = true;
            _hoverTarget = PreviewTarget{};
            _selectedTarget = PreviewTarget{};
            _geom = PreviewHitGeometry{};
            _minHeight = 300;
            return _minHeight != prevHeight;
        }
        _empty = false;
        const Int32 clampedProfile = ClampValue(profile, 0, Max(0, static_cast<Int32>(draft.shortcutSets.size()) - 1));
        const Vector accent = UiColor(clampedProfile < static_cast<Int32>(draft.shortcutSets.size()) ?
            draft.shortcutSets[clampedProfile].accent : DefaultSetAccent(clampedProfile));
        const Profile& menu = editing.MenuAt(clampedProfile, ClampValue(previewMode, 0, kModeCount - 1));

        const BaseContainer nextKey = BuildCacheKey(draft, menu, accent);
        if (nextKey != _cacheKey)
        {
            _settings = draft;
            _menu = menu;
            _accent = accent;
            _cacheKey = nextKey;
            RebuildTiles();
        }
        else
        {
            UpdateMinHeight(GetWidth());
        }
        return _minHeight != prevHeight;
    }

    void ClearStaleHover()
    {
        if (!_hoverTarget.valid()) return;
#if defined(_WIN32)
        POINT pt{};
        if (!GetCursorPos(&pt)) return;
        Int32 lx = pt.x, ly = pt.y;
        if (!Screen2Local(&lx, &ly) || lx < 0 || ly < 0 || lx >= GetWidth() || ly >= GetHeight())
        {
            _hoverTarget = PreviewTarget{};
            Redraw();
        }
#endif
    }

    Bool GetMinSize(Int32& w, Int32& h) override
    {
        w = 220;
        h = _minHeight;
        return true;
    }

    void Sized(Int32 w, Int32) override
    {
        UpdateMinHeight(w);
    }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        const Int32 W = GetWidth(), H = GetHeight();

        // Dark 3D viewport-style backdrop with subtle grid
        DrawSetPen(Rgb(34, 34, 34));
        DrawRectangle(0, 0, W, H);
        DrawSetPen(Rgb(42, 42, 42));
        for (Int32 gx = 24; gx < W; gx += 32) DrawLine(gx, 0, gx, H);
        for (Int32 gy = 24; gy < H; gy += 32) DrawLine(0, gy, W, gy);

        if (_empty)
        {
            DrawLabel(*this, T("当前窗口暂无快捷键组合", "No shortcut sets in this window"),
                W / 2, H / 2 - 12, Max(80, W - 32), kTextMuted, true, DRAWTEXT_HALIGN_CENTER);
            DrawLabel(*this, T("请在左侧「快捷键组合」栏点「+ 新增」创建", "Click '+ Add' in Shortcut Sets on the left"),
                W / 2, H / 2 + 14, Max(80, W - 32), kTextDim, false, DRAWTEXT_HALIGN_CENTER);
            return;
        }

        double scale = 1.0, ox = 0.0, oy = 0.0;
        ComputeTransform(W, scale, ox, oy);

        const auto toScreenRect = [&](const ButtonRect& r, Int32& sx, Int32& sy, Int32& sw, Int32& sh)
        {
            sx = static_cast<Int32>(std::lround(ox + r.x * scale));
            sy = static_cast<Int32>(std::lround(oy + r.y * scale));
            sw = Max(1, static_cast<Int32>(std::lround(r.width * scale)));
            sh = Max(1, static_cast<Int32>(std::lround(r.height * scale)));
        };

        const Vector dropGlow = Rgb(92, 184, 255);
        const Vector accentStroke = _settings.style.profileAccent ? _accent : _settings.style.highlight;

        // Defer drop / reorder indicators until AFTER all DrawBitmap calls, and always
        // reset DrawSetPen before blitting bitmaps (C4D's BMP_ALLOWALPHA can otherwise
        // inherit the active pen color onto subsequent tiles).
        Bool hasRing = false;
        Int32 ringX = 0, ringY = 0, ringW = 0, ringH = 0;
        Float ringRadius = 6.0, ringWidth = 2.0;
        Vector ringColor = dropGlow;

        // 1. Center cancel circle
        if (BaseBitmap* cBmp = _center[1])
        {
            const ButtonRect cr{-static_cast<double>(_deadZone), -static_cast<double>(_deadZone),
                _deadZone * 2.0, _deadZone * 2.0};
            Int32 sx, sy, sw, sh;
            toScreenRect(cr, sx, sy, sw, sh);
            DrawSetPen(Rgb(34, 34, 34));
            DrawBitmap(cBmp, sx, sy, sw, sh, 0, 0, cBmp->GetBw(), cBmp->GetBh(), BMP_NORMAL | BMP_ALLOWALPHA);
        }

        // 2. 8 Radial compass slots (present buttons + subtle placeholders for missing directions)
        for (Int32 r = 0; r < 8; ++r)
        {
            Int32 sx, sy, sw, sh;
            toScreenRect(_geom.radialRects[r], sx, sy, sw, sh);
            const PreviewTarget thisTarget{_geom.radialPresent[r] ? PreviewTargetKind::Radial : PreviewTargetKind::MissingRadial, r, 0};
            const Bool isDrop = _dragging && _dragTarget == thisTarget;
            const Bool isReorderTarget = _reordering && _reorderSource.kind == PreviewTargetKind::Radial && _reorderRadialTarget == r;
            const Bool isReorderSrc = _reordering && _reorderSource.kind == PreviewTargetKind::Radial && _reorderSource.index == r;
            const Bool isHov = !_dragging && !_reordering && _hoverTarget == thisTarget;
            const Bool isSel = _selectedTarget.SameSlot(thisTarget);

            if (_geom.radialPresent[r])
            {
                BaseBitmap* bmp = ((isHov || isDrop || isSel || isReorderTarget || isReorderSrc) && _radial[r].tiles[1]) ? _radial[r].tiles[1] : _radial[r].tiles[0];
                if (bmp)
                {
                    DrawSetPen(Rgb(34, 34, 34));
                    DrawBitmap(bmp, sx, sy, sw, sh, 0, 0, bmp->GetBw(), bmp->GetBh(), BMP_NORMAL | BMP_ALLOWALPHA);
                }
                if (isDrop || isReorderTarget)
                {
                    hasRing = true; ringX = sx - 2; ringY = sy - 2; ringW = sw + 4; ringH = sh + 4;
                    ringRadius = static_cast<Float>(_settings.style.corner * scale + 2.0);
                    ringWidth = 2.0; ringColor = isDrop ? dropGlow : accentStroke;
                }
            }
            else
            {
                const Bool activeSlot = isDrop || isReorderTarget;
                const Vector fill = activeSlot ? Rgb(44, 70, 96) : (isHov && _editable ? Rgb(50, 52, 56) : Rgb(40, 40, 42));
                const Vector border = activeSlot ? (isDrop ? dropGlow : accentStroke) : (isHov && _editable ? kBorderLight : ((_dragging || _reordering) && _editable ? Rgb(86, 114, 140) : Rgb(60, 60, 64)));
                const Vector fg = activeSlot ? kText : (isHov && _editable ? kText : kTextDim);
                DrawCard(*this, sx, sy, sw, sh, static_cast<Float>(Max(4.0, _settings.style.corner * scale)), fill, border, activeSlot ? 2.0 : 1.0);
                DrawLabel(*this, String("+ ") + DirectionName(r, _language), sx + sw / 2, sy + sh / 2, sw - 8, fg, activeSlot, DRAWTEXT_HALIGN_CENTER);
            }
        }

        // 3. Lower buttons stack
        for (Int32 i = 0; i < static_cast<Int32>(_lower.size()); ++i)
        {
            Int32 sx, sy, sw, sh;
            toScreenRect(_geom.lowerRects[i], sx, sy, sw, sh);
            const PreviewTarget thisTarget{PreviewTargetKind::Lower, i, _geom.lowerUids[i]};
            const Bool isDrop = _dragging && _dragTarget == thisTarget;
            const Bool isReorderSrc = _reordering && _reorderSource.kind == PreviewTargetKind::Lower && _reorderSource.index == i;
            const Bool isHov = !_dragging && !_reordering && _hoverTarget == thisTarget;
            const Bool isSel = _selectedTarget.SameSlot(thisTarget);
            BaseBitmap* bmp = ((isHov || isDrop || isSel || isReorderSrc) && _lower[i].tiles[1]) ? _lower[i].tiles[1] : _lower[i].tiles[0];
            if (bmp)
            {
                DrawSetPen(Rgb(34, 34, 34));
                DrawBitmap(bmp, sx, sy, sw, sh, 0, 0, bmp->GetBw(), bmp->GetBh(), BMP_NORMAL | BMP_ALLOWALPHA);
            }
            if (isDrop)
            {
                hasRing = true; ringX = sx - 2; ringY = sy - 2; ringW = sw + 4; ringH = sh + 4;
                ringRadius = static_cast<Float>(_settings.style.corner * scale + 2.0);
                ringWidth = 2.0; ringColor = dropGlow;
            }
        }

        // 4. Bottom "+ Drop / Click to add lower button" slot
        {
            Int32 sx, sy, sw, sh;
            toScreenRect(_geom.addLowerRect, sx, sy, sw, sh);
            const PreviewTarget addTarget{PreviewTargetKind::AddLower, -1, 0};
            const Bool isDrop = _dragging && _dragTarget == addTarget;
            const Bool isHov = !_dragging && !_reordering && _hoverTarget == addTarget && _editable && _canAddLower;
            const Vector fill = isDrop ? Rgb(44, 70, 96) : (isHov ? kCardHover : Rgb(40, 41, 44));
            const Vector border = isDrop ? dropGlow : (isHov ? kBorderLight : (_dragging && _editable && _canAddLower ? Rgb(86, 114, 140) : Rgb(64, 64, 68)));
            const Vector fg = isDrop ? kText : (isHov ? kText : (_editable && _canAddLower ? kTextMuted : kTextDim));
            DrawCard(*this, sx, sy, sw, sh, static_cast<Float>(Max(4.0, _settings.style.corner * scale)), fill, border, isDrop ? 2.0 : 1.0);
            const String label = isDrop ? T("+ 松开添加到下方", "+ Drop to Add Lower") :
                T("+ 添加下方按钮 / 拖入命令", "+ Add Lower / Drop Command");
            DrawLabel(*this, label, sx + sw / 2, sy + sh / 2, sw - 12, fg, isDrop, DRAWTEXT_HALIGN_CENTER);
        }

        // 5. Overlay active drop / reorder indicator on top without tinting any bitmap
        if (hasRing)
            StrokeRoundedRect(*this, ringX, ringY, ringW, ringH, ringRadius, ringColor, ringWidth);

        if (_reordering && _reorderSource.kind == PreviewTargetKind::Lower &&
            _reorderLowerTarget >= 0 && _reorderLowerTarget < static_cast<Int32>(_geom.lowerRects.size()) &&
            _reorderLowerTarget != _reorderSource.index)
        {
            const ButtonRect& tr = _geom.lowerRects[_reorderLowerTarget];
            if (_menu.lowerColumns <= 1)
            {
                const Bool after = _reorderLowerTarget > _reorderSource.index;
                const double barMenuY = after ? (tr.y + tr.height + kListGap * 0.5) : (tr.y - kListGap * 0.5);
                const Int32 bx1 = static_cast<Int32>(std::lround(ox + (tr.x - 6.0) * scale));
                const Int32 bx2 = static_cast<Int32>(std::lround(ox + (tr.x + tr.width + 6.0) * scale));
                const Int32 by = static_cast<Int32>(std::lround(oy + barMenuY * scale));
                DrawSetPen(accentStroke);
                DrawLine(bx1, by, bx2, by, 2.5);
                FillCircle(*this, static_cast<Float>(bx1), static_cast<Float>(by), 3.5, accentStroke);
                FillCircle(*this, static_cast<Float>(bx2), static_cast<Float>(by), 3.5, accentStroke);
            }
            else
            {
                Int32 sx, sy, sw, sh;
                toScreenRect(tr, sx, sy, sw, sh);
                StrokeRoundedRect(*this, sx - 2, sy - 2, sw + 4, sh + 4,
                    static_cast<Float>(_settings.style.corner * scale + 2.0), accentStroke, 2.0);
            }
        }
    }

    Int32 Message(const BaseContainer& msg, BaseContainer& result) override
    {
        if (_empty) return GeUserArea::Message(msg, result);
        const Int32 id = msg.GetId();
        if (id == BFM_GETCURSORINFO)
        {
            Int32 mx = msg.GetInt32(BFM_DRAG_SCREENX), my = msg.GetInt32(BFM_DRAG_SCREENY);
            Screen2Local(&mx, &my);
            double scale = 1.0, ox = 0.0, oy = 0.0;
            ComputeTransform(GetWidth(), scale, ox, oy);
            const double px = (mx - ox) / scale, py = (my - oy) / scale;
            const PreviewTarget hit = HitTestPreviewGeometry(_geom, px, py, false, _editable && _canAddLower);
            const Bool actionable = hit.valid() &&
                (hit.kind == PreviewTargetKind::Radial || hit.kind == PreviewTargetKind::Lower || _editable);
            const PreviewTarget next = actionable ? hit : PreviewTarget{};
            if (next != _hoverTarget)
            {
                _hoverTarget = next;
                Redraw();
            }
            if (actionable)
            {
                result.SetId(BFM_GETCURSORINFO);
                result.SetInt32(RESULT_CURSOR, MOUSE_POINT_HAND);
                return 1;
            }
        }
        else if (id == BFM_DRAGRECEIVE)
        {
            if (msg.GetInt32(BFM_DRAG_ESC) || msg.GetInt32(BFM_DRAG_LOST))
            {
                ClearDragVisuals();
                return 1;
            }
            if (!CheckDropArea(msg, true, true))
            {
                ClearDragVisuals();
                return GeUserArea::Message(msg, result);
            }
            DroppedCommand dropped;
            if (!ExtractDraggedCommand(*this, msg, dropped))
            {
                ClearDragVisuals();
                return GeUserArea::Message(msg, result);
            }
            if (!_editable)
            {
                _dragging = false;
                _dragTarget = PreviewTarget{};
                if (_onDragTip) _onDragTip(T("请先勾选至少一个编辑模式再拖入命令", "Select at least one Edit Mode before dropping"), true, true);
                SetDragDestination(MOUSE_FORBIDDEN);
                return 1;
            }

            Int32 lx = 0, ly = 0;
            GetDragPosition(msg, &lx, &ly);
            double scale = 1.0, ox = 0.0, oy = 0.0;
            ComputeTransform(GetWidth(), scale, ox, oy);
            const double px = (lx - ox) / scale, py = (ly - oy) / scale;
            const PreviewTarget target = HitTestPreviewGeometry(_geom, px, py, true, _canAddLower);

            if (!target.valid())
            {
                _dragging = false;
                _dragTarget = PreviewTarget{};
                if (_onDragTip) _onDragTip(T("下方按钮数量已达上限（32 个）", "Lower button limit reached (max 32)"), true, true);
                SetDragDestination(MOUSE_FORBIDDEN);
                Redraw();
                return 1;
            }

            const Bool isAdd = target.kind == PreviewTargetKind::MissingRadial || target.kind == PreviewTargetKind::AddLower;
            if (!_dragging || target != _dragTarget || dropped.commandId != _dragCommand.commandId)
            {
                _dragging = true;
                _dragTarget = target;
                _dragCommand = dropped;
                if (_onDragTip)
                {
                    const String cmdName = ActionName(dropped.commandId, _language);
                    const String tip = isAdd
                        ? (T("松开添加「", "Drop to add \"") + TargetTitle(target) + T("」→ ", "\" → ") + cmdName)
                        : (T("松开替换「", "Drop to set \"") + TargetTitle(target) + T("」→ ", "\" → ") + cmdName);
                    _onDragTip(tip, true, false);
                }
                Redraw();
            }

            const Int32 cursor = isAdd ? MOUSE_INSERTCOPY : MOUSE_COPY;
            if (msg.GetInt32(BFM_DRAG_FINISHED))
            {
                const PreviewTarget finalTarget = target;
                const DroppedCommand finalCmd = dropped;
                ClearDragVisuals();
                if (_onDrop) _onDrop(finalTarget, finalCmd);
                SetDragDestination(cursor);
                return 1;
            }
            return SetDragDestination(cursor);
        }
        return GeUserArea::Message(msg, result);
    }

    Bool InputEvent(const BaseContainer& msg) override
    {
        if (_empty) return false;
        if (msg.GetInt32(BFM_INPUT_DEVICE) != BFM_INPUT_MOUSE) return false;
        const Int32 channel = msg.GetInt32(BFM_INPUT_CHANNEL);
        if (channel != BFM_INPUT_MOUSELEFT && channel != BFM_INPUT_MOUSERIGHT) return false;
        Int32 mx = msg.GetInt32(BFM_INPUT_X), my = msg.GetInt32(BFM_INPUT_Y);
        Global2Local(&mx, &my);
        double scale = 1.0, ox = 0.0, oy = 0.0;
        ComputeTransform(GetWidth(), scale, ox, oy);
        const double px = (mx - ox) / scale, py = (my - oy) / scale;
        const PreviewTarget hit = HitTestPreviewGeometry(_geom, px, py, false, _editable && _canAddLower);
        if (channel == BFM_INPUT_MOUSELEFT)
        {
            const Bool canDragReorder = _editable &&
                ((hit.kind == PreviewTargetKind::Lower && _geom.lowerRects.size() > 1) ||
                 hit.kind == PreviewTargetKind::Radial);
            if (!canDragReorder)
            {
                if (_onClick) _onClick(hit);
                return true;
            }

            // Hold & drag to reorder lower buttons (or swap/move radial buttons); quick click selects.
            Float curX = static_cast<Float>(mx), curY = static_cast<Float>(my);
            Float dx = 0.0, dy = 0.0;
            Bool moved = false;
            BaseContainer channels;
            MouseDragStart(KEY_MLEFT, curX, curY, MOUSEDRAGFLAGS::DONTHIDEMOUSE);
            while (MouseDrag(&dx, &dy, &channels) == MOUSEDRAGRESULT::CONTINUE)
            {
                curX += dx;
                curY += dy;
#if defined(_WIN32)
                POINT pt{};
                if (GetCursorPos(&pt))
                {
                    Int32 lx = pt.x, ly = pt.y;
                    if (Screen2Local(&lx, &ly)) { curX = static_cast<Float>(lx); curY = static_cast<Float>(ly); }
                }
#endif
                if (!moved && std::hypot(curX - mx, curY - my) >= 6.0)
                {
                    moved = true;
                    _reordering = true;
                    _reorderSource = hit;
                    _reorderLowerTarget = (hit.kind == PreviewTargetKind::Lower) ? hit.index : -1;
                    _reorderRadialTarget = -1;
                    Redraw();
                }
                if (moved)
                {
                    const double dragPx = (curX - ox) / scale;
                    const double dragPy = (curY - oy) / scale;
                    if (hit.kind == PreviewTargetKind::Lower)
                    {
                        const Int32 nextIdx = ComputeLowerDropIndex(_geom, dragPx, dragPy);
                        if (nextIdx != _reorderLowerTarget)
                        {
                            _reorderLowerTarget = nextIdx;
                            if (_onDragTip)
                            {
                                if (nextIdx >= 0 && nextIdx != hit.index)
                                    _onDragTip(T("松开移动到第 ", "Release to move to #") + String::IntToString(nextIdx + 1) + T(" 位", ""), true, false);
                                else
                                    _onDragTip(T("上下拖动调整按钮顺序", "Drag up or down to reorder"), true, false);
                            }
                            Redraw();
                        }
                    }
                    else if (hit.kind == PreviewTargetKind::Radial)
                    {
                        Int32 nextDir = -1;
                        for (Int32 r = 0; r < 8; ++r)
                            if (r != hit.index && _geom.radialRects[r].Contains(dragPx, dragPy)) { nextDir = r; break; }
                        if (nextDir != _reorderRadialTarget)
                        {
                            _reorderRadialTarget = nextDir;
                            if (_onDragTip)
                            {
                                if (nextDir >= 0)
                                {
                                    const String dir = DirectionName(nextDir, _language);
                                    _onDragTip(_geom.radialPresent[nextDir]
                                        ? (T("松开与「", "Release to swap with \"") + dir + T("」交换位置", "\""))
                                        : (T("松开移动到「", "Release to move to \"") + dir + T("」", "\"")), true, false);
                                }
                                else
                                {
                                    _onDragTip(T("拖到其他方向槽位可交换/移动位置", "Drag onto another direction to swap or move"), true, false);
                                }
                            }
                            Redraw();
                        }
                    }
                }
                if (dx == 0.0 && dy == 0.0) GeSleep(8);
            }
            const MOUSEDRAGRESULT dragRes = MouseDragEnd();
            const Int32 finalLower = _reorderLowerTarget;
            const Int32 finalRadial = _reorderRadialTarget;
            if (_reordering)
            {
                _reordering = false;
                _reorderSource = PreviewTarget{};
                _reorderLowerTarget = -1;
                _reorderRadialTarget = -1;
                if (_onDragTip) _onDragTip(String(), false, false);
                Redraw();
            }
            if (!moved)
            {
                if (_onClick) _onClick(hit);
            }
            else if (dragRes == MOUSEDRAGRESULT::FINISHED)
            {
                if (hit.kind == PreviewTargetKind::Lower && finalLower >= 0 && finalLower != hit.index &&
                    finalLower < static_cast<Int32>(_geom.lowerUids.size()))
                {
                    if (_onReorderLower) _onReorderLower(hit.uid, _geom.lowerUids[finalLower], finalLower > hit.index);
                }
                else if (hit.kind == PreviewTargetKind::Radial && finalRadial >= 0 && finalRadial != hit.index)
                {
                    if (_onReorderRadial) _onReorderRadial(hit.index, finalRadial);
                }
            }
            return true;
        }
        if (channel == BFM_INPUT_MOUSERIGHT && hit.valid())
        {
            if (_onRightClick) _onRightClick(hit);
            return true;
        }
        return false;
    }
};
} // namespace marking::ui
#endif // C4D_H__
#endif // MARKING_LIVE_PREVIEW_AREA_H
