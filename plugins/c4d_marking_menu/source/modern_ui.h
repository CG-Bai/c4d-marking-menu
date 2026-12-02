// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_MODERN_UI_H
#define MARKING_MODERN_UI_H
#include "settings_model.h"
#include "menu_edit_buffer.h"
#include <array>
#include <functional>
#include <vector>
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

namespace marking::ui
{
using namespace cinema;

// Cinema 4D 2026/2027 neutral charcoal gray palette (monochrome, low-noise, pro-app contrast)
inline Vector Rgb(Int32 r, Int32 g, Int32 b) { return Vector(r / 255.0, g / 255.0, b / 255.0); }

inline const Vector kCanvas = Rgb(33, 33, 33);         // #212121 (C4D 2027 base canvas)
inline const Vector kSurface = Rgb(39, 39, 39);        // #272727 (headers, sidebar, footers)
inline const Vector kCard = Rgb(46, 46, 46);           // #2E2E2E (cards, buttons, pills)
inline const Vector kCardHover = Rgb(58, 58, 58);      // #3A3A3A (hovered controls)
inline const Vector kRowNormal = Rgb(38, 38, 38);      // #262626
inline const Vector kRowAlt = Rgb(35, 35, 35);         // #232323
inline const Vector kRowHover = Rgb(54, 54, 54);       // #363636
inline const Vector kBorder = Rgb(62, 62, 62);         // #3E3E3E (1px crisp hairline)
inline const Vector kBorderLight = Rgb(86, 86, 86);    // #565656 (hover hairline)

// Active / selected / primary button neutral gray elevations
inline const Vector kActiveFill = Rgb(64, 64, 64);     // #404040
inline const Vector kActiveFillHover = Rgb(76, 76, 76);// #4C4C4C
inline const Vector kActiveBorder = Rgb(114, 114, 114);// #727272
inline const Vector kPrimaryFill = Rgb(78, 78, 78);    // #4E4E4E (primary CTA)
inline const Vector kPrimaryFillHover = Rgb(94, 94, 94);// #5E5E5E
inline const Vector kPrimaryBorder = Rgb(134, 134, 134);// #868686

// Neutral monochrome status dots & text hierarchy
inline const Vector kDotOn = Rgb(224, 224, 224);       // #E0E0E0
inline const Vector kDotOff = Rgb(92, 92, 92);         // #5C5C5C
inline const Vector kText = Rgb(236, 236, 236);        // #ECECEC
inline const Vector kTextMuted = Rgb(158, 158, 158);   // #9E9E9E
inline const Vector kTextDim = Rgb(108, 108, 108);     // #6C6C6C

// Helper to style a native GeDialog card group cleanly with C4D 2027 charcoal background
inline void StyleDarkCard(GeDialog& dlg, Int32 groupId, const Vector& bg = kCard)
{
#if API_VERSION >= 2024000
    dlg.SetDefaultColor(groupId, COLOR_BG_GROUP_ROUNDED, bg);
#endif
    dlg.SetDefaultColor(groupId, COLOR_BG, bg);
}

inline Int32 RoundedGroupFlag()
{
#if API_VERSION >= 2024000
    return BFV_GRIDGROUP_ROUNDED_BACKGROUND;
#else
    return 0;
#endif
}

// Vector drawing helpers (cubic Bezier rounded rects & circles, crisp at any DPI)
inline void BuildRoundedRect(Float x, Float y, Float w, Float h, Float radius, Vector2d& start, std::array<BezierPoint, 8>& pts)
{
    const Float r = ClampValue(radius, 0.0, Min(w, h) * 0.5);
    const Float k = r * 0.55228475;
    const Float x1 = x + w, y1 = y + h;
    start = Vector2d(x + r, y);
    pts[0] = BezierPoint(Vector2d(x + r, y), Vector2d(x1 - r, y), Vector2d(x1 - r, y));
    pts[1] = BezierPoint(Vector2d(x1 - r + k, y), Vector2d(x1, y + r - k), Vector2d(x1, y + r));
    pts[2] = BezierPoint(Vector2d(x1, y + r), Vector2d(x1, y1 - r), Vector2d(x1, y1 - r));
    pts[3] = BezierPoint(Vector2d(x1, y1 - r + k), Vector2d(x1 - r + k, y1), Vector2d(x1 - r, y1));
    pts[4] = BezierPoint(Vector2d(x1 - r, y1), Vector2d(x + r, y1), Vector2d(x + r, y1));
    pts[5] = BezierPoint(Vector2d(x + r - k, y1), Vector2d(x, y1 - r + k), Vector2d(x, y1 - r));
    pts[6] = BezierPoint(Vector2d(x, y1 - r), Vector2d(x, y + r), Vector2d(x, y + r));
    pts[7] = BezierPoint(Vector2d(x, y + r - k), Vector2d(x + r - k, y), Vector2d(x + r, y));
}

inline void FillRoundedRect(GeUserArea& ua, Int32 x, Int32 y, Int32 w, Int32 h, Float r, const Vector& fill)
{
    if (w <= 0 || h <= 0) return;
    Vector2d start; std::array<BezierPoint, 8> pts;
    BuildRoundedRect(static_cast<Float>(x), static_cast<Float>(y), static_cast<Float>(w), static_cast<Float>(h), r, start, pts);
    ua.DrawSetPen(fill);
    ua.DrawBezierFill(start, maxon::Block<const BezierPoint>(pts.data(), static_cast<Int>(pts.size())), true);
}

inline void StrokeRoundedRect(GeUserArea& ua, Int32 x, Int32 y, Int32 w, Int32 h, Float r, const Vector& stroke, Float lineWidth = 1.0)
{
    if (w <= 1 || h <= 1) return;
    Vector2d start; std::array<BezierPoint, 8> pts;
    BuildRoundedRect(x + 0.5, y + 0.5, w - 1.0, h - 1.0, r, start, pts);
    ua.DrawSetPen(stroke);
    ua.DrawBezierLine(start, maxon::Block<const BezierPoint>(pts.data(), static_cast<Int>(pts.size())), true, lineWidth);
}

inline void DrawCard(GeUserArea& ua, Int32 x, Int32 y, Int32 w, Int32 h, Float r, const Vector& fill, const Vector& border, Float lineWidth = 1.0)
{
    FillRoundedRect(ua, x, y, w, h, r, fill);
    StrokeRoundedRect(ua, x, y, w, h, r, border, lineWidth);
}

inline void FillCircle(GeUserArea& ua, Float cx, Float cy, Float r, const Vector& fill)
{
    if (r <= 0.0) return;
    const Float k = r * 0.55228475;
    const Vector2d start(cx, cy - r);
    const std::array<BezierPoint, 4> pts = {
        BezierPoint(Vector2d(cx + k, cy - r), Vector2d(cx + r, cy - k), Vector2d(cx + r, cy)),
        BezierPoint(Vector2d(cx + r, cy + k), Vector2d(cx + k, cy + r), Vector2d(cx, cy + r)),
        BezierPoint(Vector2d(cx - k, cy + r), Vector2d(cx - r, cy + k), Vector2d(cx - r, cy)),
        BezierPoint(Vector2d(cx - r, cy - k), Vector2d(cx - k, cy - r), Vector2d(cx, cy - r))
    };
    ua.DrawSetPen(fill);
    ua.DrawBezierFill(start, maxon::Block<const BezierPoint>(pts.data(), static_cast<Int>(pts.size())), true);
}

inline String FitText(GeUserArea& ua, const String& text, Int32 maxWidth)
{
    if (maxWidth <= 8 || !text.IsPopulated()) return String();
    if (ua.DrawGetTextWidth(text) <= maxWidth) return text;
    const String ell("…");
    const Int32 ellW = ua.DrawGetTextWidth(ell);
    if (ellW >= maxWidth) return String();
    Int32 lo = 0, hi = text.GetLength();
    while (lo < hi)
    {
        const Int32 mid = (lo + hi + 1) / 2;
        if (ua.DrawGetTextWidth(text.SubStr(0, mid)) + ellW <= maxWidth) lo = mid;
        else hi = mid - 1;
    }
    return lo > 0 ? text.SubStr(0, lo) + ell : ell;
}

inline void DrawLabel(GeUserArea& ua, const String& text, Int32 x, Int32 y, Int32 maxWidth, const Vector& fg, Bool bold = false, Int32 halign = DRAWTEXT_HALIGN_LEFT)
{
    ua.DrawSetFont(bold ? FONT_BOLD : FONT_STANDARD);
    ua.DrawSetTextCol(fg, COLOR_TRANS);
    const String fitted = maxWidth > 0 ? FitText(ua, text, maxWidth) : text;
    ua.DrawText(fitted, x, y, halign | DRAWTEXT_VALIGN_CENTER);
}

inline void DrawPill(GeUserArea& ua, Int32 x, Int32 y, Int32 w, Int32 h, Float r, const String& text,
    const Vector& fill, const Vector& border, const Vector& fg, Bool bold = false)
{
    DrawCard(ua, x, y, w, h, r, fill, border);
    DrawLabel(ua, text, x + w / 2, y + h / 2, w - 10, fg, bold, DRAWTEXT_HALIGN_CENTER);
}

// Compact monochrome vector icons
inline void DrawIconBolt(GeUserArea& ua, Int32 cx, Int32 cy, const Vector& color)
{
    ua.DrawSetPen(color);
    ua.DrawLine(cx + 1, cy - 6, cx - 3, cy + 1, 1.4);
    ua.DrawLine(cx - 3, cy + 1, cx + 1, cy + 1, 1.4);
    ua.DrawLine(cx + 1, cy + 1, cx - 1, cy + 6, 1.4);
    ua.DrawLine(cx - 1, cy + 6, cx + 4, cy - 1, 1.4);
    ua.DrawLine(cx + 4, cy - 1, cx, cy - 1, 1.4);
    ua.DrawLine(cx, cy - 1, cx + 1, cy - 6, 1.4);
}

inline void DrawIconLayers(GeUserArea& ua, Int32 cx, Int32 cy, const Vector& color)
{
    ua.DrawSetPen(color);
    ua.DrawLine(cx, cy - 5, cx + 6, cy - 2, 1.3);
    ua.DrawLine(cx + 6, cy - 2, cx, cy + 1, 1.3);
    ua.DrawLine(cx, cy + 1, cx - 6, cy - 2, 1.3);
    ua.DrawLine(cx - 6, cy - 2, cx, cy - 5, 1.3);
    ua.DrawLine(cx - 5, cy + 2, cx, cy + 5, 1.3);
    ua.DrawLine(cx, cy + 5, cx + 5, cy + 2, 1.3);
}

inline void DrawIconSliders(GeUserArea& ua, Int32 cx, Int32 cy, const Vector& color)
{
    ua.DrawSetPen(color);
    ua.DrawLine(cx - 6, cy - 4, cx + 6, cy - 4, 1.3);
    ua.DrawLine(cx - 6, cy, cx + 6, cy, 1.3);
    ua.DrawLine(cx - 6, cy + 4, cx + 6, cy + 4, 1.3);
    FillCircle(ua, static_cast<Float>(cx - 2), static_cast<Float>(cy - 4), 2.0, color);
    FillCircle(ua, static_cast<Float>(cx + 3), static_cast<Float>(cy), 2.0, color);
    FillCircle(ua, static_cast<Float>(cx - 1), static_cast<Float>(cy + 4), 2.0, color);
}

// Base interactive GeUserArea with hit-testing, pointer cursor, hover transitions, and wheel support
class InteractiveArea : public GeUserArea
{
protected:
    struct HitRect
    {
        Int32 x = 0, y = 0, w = 0, h = 0;
        Int32 action = -1, payload = 0;
        Bool enabled = true;
        Bool wheelable = false;
    };
    std::vector<HitRect> _hits;
    Int32 _hoverAction = -1, _hoverPayload = -1;
    std::function<void(Int32, Int32)> _onClick;
    std::function<void(Int32, Int32, Int32)> _onWheel;

    void ResetHits() { _hits.clear(); }
    void AddHit(Int32 x, Int32 y, Int32 w, Int32 h, Int32 action, Int32 payload = 0, Bool enabled = true, Bool wheelable = false)
    {
        _hits.push_back({x, y, w, h, action, payload, enabled, wheelable});
    }
    Bool IsHovered(Int32 action, Int32 payload = 0) const { return _hoverAction == action && _hoverPayload == payload; }

    const HitRect* FindHit(Int32 x, Int32 y, Bool requireEnabled = true) const
    {
        for (Int32 i = static_cast<Int32>(_hits.size()) - 1; i >= 0; --i)
        {
            const auto& r = _hits[i];
            if (x >= r.x && x < r.x + r.w && y >= r.y && y < r.y + r.h)
            {
                if (!requireEnabled || r.enabled) return &r;
                return nullptr;
            }
        }
        return nullptr;
    }

public:
    void SetClickHandler(std::function<void(Int32, Int32)> fn) { _onClick = std::move(fn); }
    void SetWheelHandler(std::function<void(Int32, Int32, Int32)> fn) { _onWheel = std::move(fn); }

    void ClearStaleHover()
    {
        if (_hoverAction < 0) return;
#if defined(_WIN32)
        POINT pt{};
        if (!GetCursorPos(&pt)) return;
        Int32 lx = pt.x, ly = pt.y;
        if (!Screen2Local(&lx, &ly) || lx < 0 || ly < 0 || lx >= GetWidth() || ly >= GetHeight())
        {
            _hoverAction = -1; _hoverPayload = -1; Redraw();
        }
#endif
    }

    Int32 Message(const BaseContainer& msg, BaseContainer& result) override
    {
        if (msg.GetId() == BFM_GETCURSORINFO)
        {
            Int32 mx = msg.GetInt32(BFM_DRAG_SCREENX), my = msg.GetInt32(BFM_DRAG_SCREENY);
            Screen2Local(&mx, &my);
            const HitRect* hit = FindHit(mx, my, true);
            const Int32 nextAction = hit ? hit->action : -1;
            const Int32 nextPayload = hit ? hit->payload : -1;
            if (nextAction != _hoverAction || nextPayload != _hoverPayload)
            {
                _hoverAction = nextAction; _hoverPayload = nextPayload;
                Redraw();
            }
            if (hit)
            {
                result.SetId(BFM_GETCURSORINFO);
                result.SetInt32(RESULT_CURSOR, MOUSE_POINT_HAND);
                return 1;
            }
        }
        return GeUserArea::Message(msg, result);
    }

    Bool InputEvent(const BaseContainer& msg) override
    {
        if (msg.GetInt32(BFM_INPUT_DEVICE) != BFM_INPUT_MOUSE) return false;
        const Int32 channel = msg.GetInt32(BFM_INPUT_CHANNEL);
        Int32 mx = msg.GetInt32(BFM_INPUT_X), my = msg.GetInt32(BFM_INPUT_Y);
        Global2Local(&mx, &my);
        if (channel == BFM_INPUT_MOUSELEFT)
        {
            if (const HitRect* hit = FindHit(mx, my, true))
            {
                if (_onClick) _onClick(hit->action, hit->payload);
                return true;
            }
        }
        else if (channel == BFM_INPUT_MOUSEWHEEL)
        {
            const Int32 delta = msg.GetInt32(BFM_INPUT_VALUE);
            if (delta != 0 && _onWheel)
            {
                for (Int32 i = static_cast<Int32>(_hits.size()) - 1; i >= 0; --i)
                {
                    const auto& r = _hits[i];
                    if (r.wheelable && mx >= r.x && mx < r.x + r.w && my >= r.y && my < r.y + r.h)
                    {
                        _onWheel(r.action, r.payload, delta > 0 ? 1 : -1);
                        return true;
                    }
                }
                _onWheel(-1, 0, delta > 0 ? 1 : -1);
                return true;
            }
        }
        return false;
    }
};

// ===================== Shared Secondary Dialog Chrome =====================

class DialogHeaderArea : public InteractiveArea
{
    String _title, _subtitle, _badge;
public:
    void Sync(const String& title, const String& subtitle = String(), const String& badge = String())
    {
        _title = title; _subtitle = subtitle; _badge = badge;
    }
    Bool GetMinSize(Int32& w, Int32& h) override { w = 320; h = _subtitle.IsPopulated() ? 54 : 44; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kSurface); DrawRectangle(0, 0, W, H);
        DrawSetPen(kBorder); DrawLine(0, H - 1, W, H - 1);

        Int32 rightLimit = W - 16;
        if (_badge.IsPopulated())
        {
            DrawSetFont(FONT_STANDARD);
            const Int32 bw = Max(56, DrawGetTextWidth(_badge) + 20);
            const Int32 bx = W - 14 - bw;
            DrawPill(*this, bx, (H - 24) / 2, bw, 24, 5.0, _badge, kCard, kBorder, kTextMuted, false);
            rightLimit = bx - 12;
        }
        const Int32 maxW = Max(80, rightLimit - 16);
        if (_subtitle.IsPopulated())
        {
            DrawLabel(*this, _title, 16, 18, maxW, kText, true);
            DrawLabel(*this, _subtitle, 16, 38, maxW, kTextMuted, false);
        }
        else
        {
            DrawLabel(*this, _title, 16, H / 2, maxW, kText, true);
        }
    }
};

struct FooterButton
{
    Int32 action = 0;
    String label;
    Bool primary = false;
    Bool enabled = true;
    Int32 minWidth = 96;
};

class DialogFooterArea : public InteractiveArea
{
    String _status;
    Bool _showDot = false;
    Bool _dotActive = false;
    std::vector<FooterButton> _buttons;
public:
    void Sync(const String& status, std::vector<FooterButton> buttons, Bool showDot = false, Bool dotActive = false)
    {
        _status = status; _buttons = std::move(buttons); _showDot = showDot; _dotActive = dotActive;
    }
    void SetStatus(const String& status, Bool dotActive = false)
    {
        _status = status; _dotActive = dotActive; Redraw();
    }
    Bool GetMinSize(Int32& w, Int32& h) override { w = 320; h = 46; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kSurface); DrawRectangle(0, 0, W, H);
        DrawSetPen(kBorder); DrawLine(0, 0, W, 0);

        Int32 rx = W - 14;
        for (Int32 i = static_cast<Int32>(_buttons.size()) - 1; i >= 0; --i)
        {
            const auto& b = _buttons[i];
            DrawSetFont(b.primary ? FONT_BOLD : FONT_STANDARD);
            const Int32 bw = Max(b.minWidth, DrawGetTextWidth(b.label) + 28);
            rx -= bw;
            const Bool hov = IsHovered(b.action, 0);
            const Vector fill = !b.enabled ? kSurface :
                (b.primary ? (hov ? kPrimaryFillHover : kPrimaryFill) : (hov ? kCardHover : kCard));
            const Vector border = !b.enabled ? kBorder :
                (b.primary ? kPrimaryBorder : (hov ? kBorderLight : kBorder));
            const Vector fg = !b.enabled ? kTextDim : (b.primary ? kText : (hov ? kText : kTextMuted));
            DrawPill(*this, rx, 8, bw, 30, 5.0, b.label, fill, border, fg, b.primary);
            AddHit(rx, 8, bw, 30, b.action, 0, b.enabled);
            rx -= 8;
        }

        const Int32 statusX = _showDot ? 30 : 16;
        if (_showDot) FillCircle(*this, 18.0, H / 2.0, 3.5, _dotActive ? kDotOn : kDotOff);
        if (_status.IsPopulated())
            DrawLabel(*this, _status, statusX, H / 2, Max(40, rx - statusX - 6), kTextMuted, false);
    }
};

struct StripButton
{
    Int32 action = 0;
    String label;
    Bool accent = false;
    Bool enabled = true;
    Bool rightAligned = false;
};

class ActionStripArea : public InteractiveArea
{
    std::vector<StripButton> _buttons;
    String _hint;
    Vector _bg = kCanvas;
public:
    void Sync(std::vector<StripButton> buttons, const String& hint = String(), const Vector& bg = kCanvas)
    {
        _buttons = std::move(buttons); _hint = hint; _bg = bg;
    }
    Bool GetMinSize(Int32& w, Int32& h) override { w = 320; h = 38; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(_bg); DrawRectangle(0, 0, W, H);

        Int32 lx = 12, rx = W - 12;
        for (const auto& b : _buttons)
        {
            if (b.rightAligned) continue;
            DrawSetFont(b.accent ? FONT_BOLD : FONT_STANDARD);
            const Int32 bw = Max(76, DrawGetTextWidth(b.label) + 24);
            const Bool hov = IsHovered(b.action, 0);
            const Vector fill = !b.enabled ? kSurface :
                (b.accent ? (hov ? kActiveFillHover : kActiveFill) : (hov ? kCardHover : kCard));
            const Vector border = !b.enabled ? kBorder :
                (b.accent ? kActiveBorder : (hov ? kBorderLight : kBorder));
            const Vector fg = !b.enabled ? kTextDim : (b.accent ? kText : (hov ? kText : kTextMuted));
            DrawPill(*this, lx, 5, bw, 28, 5.0, b.label, fill, border, fg, b.accent);
            AddHit(lx, 5, bw, 28, b.action, 0, b.enabled);
            lx += bw + 8;
        }
        for (Int32 i = static_cast<Int32>(_buttons.size()) - 1; i >= 0; --i)
        {
            const auto& b = _buttons[i];
            if (!b.rightAligned) continue;
            DrawSetFont(b.accent ? FONT_BOLD : FONT_STANDARD);
            const Int32 bw = Max(76, DrawGetTextWidth(b.label) + 24);
            rx -= bw;
            const Bool hov = IsHovered(b.action, 0);
            const Vector fill = !b.enabled ? kSurface :
                (b.accent ? (hov ? kActiveFillHover : kActiveFill) : (hov ? kCardHover : kCard));
            const Vector border = !b.enabled ? kBorder :
                (b.accent ? kActiveBorder : (hov ? kBorderLight : kBorder));
            const Vector fg = !b.enabled ? kTextDim : (b.accent ? kText : (hov ? kText : kTextMuted));
            DrawPill(*this, rx, 5, bw, 28, 5.0, b.label, fill, border, fg, b.accent);
            AddHit(rx, 5, bw, 28, b.action, 0, b.enabled);
            rx -= 8;
        }
        if (_hint.IsPopulated() && rx - lx > 40)
            DrawLabel(*this, _hint, lx + 4, H / 2, rx - lx - 8, kTextDim, false);
    }
};

// ===================== 1. Top Navigation Bar (C4D 2027 Neutral Charcoal) =====================
enum TopBarAction { TOP_TAB = 1, TOP_TOGGLE_ENABLED, TOP_TOGGLE_KEEP_CLICK, TOP_LANG, TOP_HELP };

class TopNavBarArea : public InteractiveArea
{
    Int32 _activeTab = 0;
    Int32 _language = 0;
    Bool _enabled = true;
    Bool _keepClick = true;
    Int32 _presetCount = 0;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
public:
    void Sync(Int32 activeTab, Int32 language, Bool enabled, Bool keepClick, Int32 presetCount)
    {
        _activeTab = activeTab; _language = language; _enabled = enabled; _keepClick = keepClick; _presetCount = presetCount;
    }
    Bool GetMinSize(Int32& w, Int32& h) override { w = 780; h = 48; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kSurface); DrawRectangle(0, 0, W, H);
        DrawSetPen(kBorder); DrawLine(0, H - 1, W, H - 1);

        // Left navigation tabs (clean rectangular C4D 2027 charcoal)
        Int32 x = 14;
        const Int32 tabY = 8, tabH = 32;
        struct TabDef { Int32 id; String label; };
        const String presetTab = T("预设库 (", "Presets (") + String::IntToString(_presetCount) + String(")");
        const TabDef tabs[3] = {
            {0, T("菜单配置", "Menu Editor")},
            {2, presetTab},
            {1, T("常规与外观", "General & Style")}
        };
        for (const auto& t : tabs)
        {
            DrawSetFont(FONT_BOLD);
            const Int32 tw = DrawGetTextWidth(t.label);
            const Int32 w = tw + 42;
            const Bool active = _activeTab == t.id;
            const Bool hover = IsHovered(TOP_TAB, t.id);
            const Vector fill = active ? kActiveFill : (hover ? kCard : kSurface);
            const Vector border = active ? kActiveBorder : (hover ? kBorder : kSurface);
            const Vector fg = active ? kText : (hover ? kText : kTextMuted);
            if (active || hover) DrawCard(*this, x, tabY, w, tabH, 5.0, fill, border);
            if (t.id == 0) DrawIconBolt(*this, x + 16, tabY + tabH / 2, fg);
            else if (t.id == 2) DrawIconLayers(*this, x + 16, tabY + tabH / 2, fg);
            else DrawIconSliders(*this, x + 16, tabY + tabH / 2, fg);
            DrawLabel(*this, t.label, x + 30, tabY + tabH / 2, w - 36, fg, active);
            AddHit(x, tabY, w, tabH, TOP_TAB, t.id);
            x += w + 8;
        }

        // Right controls: Help icon, Language segmented control, Enable Plugin toggle, Native RMB toggle
        Int32 rx = W - 14;
        const Int32 helpW = 30;
        rx -= helpW;
        const Bool helpHover = IsHovered(TOP_HELP, 0);
        DrawCard(*this, rx, 9, helpW, 30, 5.0, helpHover ? kCardHover : kCard, helpHover ? kBorderLight : kBorder);
        DrawLabel(*this, "?"_s, rx + helpW / 2, 24, 24, helpHover ? kText : kTextMuted, true, DRAWTEXT_HALIGN_CENTER);
        AddHit(rx, 9, helpW, 30, TOP_HELP, 0);

        // Segmented Language Control: Auto | 中 | EN
        rx -= 8;
        const Int32 segW[3] = {46, 30, 32};
        const Int32 langTotal = segW[0] + segW[1] + segW[2] + 4;
        rx -= langTotal;
        DrawCard(*this, rx, 9, langTotal, 30, 5.0, kCanvas, kBorder);
        const String langLabels[3] = {T("自动", "Auto"), "中"_s, "EN"_s};
        Int32 lx = rx + 2;
        for (Int32 l = 0; l < 3; ++l)
        {
            const Bool sel = _language == l;
            const Bool hov = IsHovered(TOP_LANG, l);
            if (sel) DrawCard(*this, lx, 11, segW[l], 26, 4.0, kActiveFill, kActiveBorder);
            else if (hov) FillRoundedRect(*this, lx, 11, segW[l], 26, 4.0, kCard);
            DrawLabel(*this, langLabels[l], lx + segW[l] / 2, 24, segW[l] - 4, sel ? kText : (hov ? kText : kTextMuted), sel, DRAWTEXT_HALIGN_CENTER);
            AddHit(lx, 11, segW[l], 26, TOP_LANG, l);
            lx += segW[l];
        }

        // Toggle 1: Enable Plugin (启用插件: 开/关)
        rx -= 8;
        const String stText = _enabled ? T("启用插件: 开", "Plugin: ON") : T("启用插件: 关", "Plugin: OFF");
        DrawSetFont(FONT_STANDARD);
        const Int32 stW = DrawGetTextWidth(stText) + 22;
        rx -= stW;
        if (rx > x + 10)
        {
            const Bool hov = IsHovered(TOP_TOGGLE_ENABLED, 0);
            const Vector fill = _enabled ? (hov ? kActiveFillHover : kActiveFill) : (hov ? kCardHover : kCard);
            const Vector border = _enabled ? kActiveBorder : (hov ? kBorderLight : kBorder);
            DrawPill(*this, rx, 9, stW, 30, 5.0, stText, fill, border, _enabled ? kText : kTextMuted, _enabled);
            AddHit(rx, 9, stW, 30, TOP_TOGGLE_ENABLED, 0);
        }

        // Toggle 2: Native RMB Context Menu (原生右键菜单: 开/关)
        rx -= 8;
        const String rmbText = _keepClick ? T("原生右键菜单: 开", "Native RMB: ON") : T("原生右键菜单: 关", "Native RMB: OFF");
        DrawSetFont(FONT_STANDARD);
        const Int32 rmbW = DrawGetTextWidth(rmbText) + 22;
        rx -= rmbW;
        if (rx > x + 10)
        {
            const Bool hov = IsHovered(TOP_TOGGLE_KEEP_CLICK, 0);
            const Vector fill = _keepClick ? (hov ? kActiveFillHover : kActiveFill) : (hov ? kCardHover : kCard);
            const Vector border = _keepClick ? kActiveBorder : (hov ? kBorderLight : kBorder);
            DrawPill(*this, rx, 9, rmbW, 30, 5.0, rmbText, fill, border, _keepClick ? kText : kTextMuted, _keepClick);
            AddHit(rx, 9, rmbW, 30, TOP_TOGGLE_KEEP_CLICK, 0);
        }
    }
};

// ===================== 2. Shortcut Sets Left Sidebar (C4D 2027 Neutral Charcoal) =====================
enum SidebarAction { SB_SELECT = 10, SB_TOGGLE_ENABLE, SB_ADD, SB_EDIT_TRIGGER, SB_DELETE };

class ShortcutSidebarArea : public InteractiveArea
{
    struct Item
    {
        String title, trigger, countText;
        Bool enabled = true;
        Bool mixedEnable = false;
    };
    std::vector<Item> _items;
    Int32 _selected = 0;
    Int32 _language = 0;
    Int32 _scrollY = 0;
    Bool _canAdd = true, _canDelete = true;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
public:
    void Sync(const Settings& draft, const MenuEditBuffer& editing, Int32 selected, Int32 previewMode)
    {
        _language = draft.language;
        _selected = selected;
        _canAdd = static_cast<Int32>(draft.shortcutSets.size()) < kMaxShortcutSets;
        _canDelete = draft.shortcutSets.size() > 1;
        _items.clear();
        for (Int32 i = 0; i < static_cast<Int32>(draft.shortcutSets.size()); ++i)
        {
            const auto& set = draft.shortcutSets[i];
            Item it;
            const String& custom = Chinese(_language) ? set.nameZh : set.nameEn;
            const String& fallback = Chinese(_language) ? set.nameEn : set.nameZh;
            const String customName = custom.IsPopulated() ? custom : fallback;
            const String trig = TriggerText(set.trigger, _language);
            it.title = String::IntToString(i + 1) + String(". ") + (customName.IsPopulated() ? customName : trig);
            it.trigger = customName.IsPopulated() ? trig : String();
            const Int32 refMode = editing.selected ? editing.FirstMode() : previewMode;
            const Profile& refMenu = editing.MenuAt(i, refMode);
            it.enabled = refMenu.enabled;
            it.mixedEnable = false;
            for (Int32 m = 0; m < kModeCount; ++m)
                if (editing.Selected(m) && editing.MenuAt(i, m).enabled != it.enabled) it.mixedEnable = true;
            it.countText = String::IntToString(CountRadialMask(refMenu.radialMask)) + String("+") + String::IntToString(static_cast<Int32>(refMenu.extras.size()));
            _items.push_back(std::move(it));
        }
        const Int32 maxScroll = Max(0, static_cast<Int32>(_items.size()) * 50 - 300);
        _scrollY = ClampValue(_scrollY, 0, maxScroll);
    }

    void ScrollBy(Int32 delta)
    {
        const Int32 listH = Max(100, GetHeight() - 96);
        const Int32 maxScroll = Max(0, static_cast<Int32>(_items.size()) * 50 - listH);
        _scrollY = ClampValue(_scrollY - delta * 40, 0, maxScroll);
        Redraw();
    }

    Bool GetMinSize(Int32& w, Int32& h) override { w = 256; h = 360; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kSurface); DrawRectangle(0, 0, W, H);
        DrawSetPen(kBorder); DrawLine(W - 1, 0, W - 1, H);

        // Header
        const Int32 headerH = 42;
        DrawLabel(*this, T("快捷键组合", "SHORTCUT SETS"), 14, headerH / 2, 130, kTextMuted, true);
        const String cnt = String::IntToString(static_cast<Int32>(_items.size()));
        DrawPill(*this, 112, 11, 28, 20, 4.0, cnt, kCard, kBorder, kTextMuted, false);

        const Int32 addW = 70;
        const Bool addHov = IsHovered(SB_ADD, 0);
        DrawPill(*this, W - addW - 12, 8, addW, 26, 5.0, T("+ 新增", "+ Add"),
            _canAdd ? (addHov ? kActiveFillHover : kActiveFill) : kCard,
            _canAdd ? kActiveBorder : kBorder, _canAdd ? kText : kTextDim, true);
        AddHit(W - addW - 12, 8, addW, 26, SB_ADD, 0, _canAdd);
        DrawSetPen(kBorder); DrawLine(10, headerH, W - 11, headerH);

        // List area
        const Int32 footerH = 52;
        const Int32 listTop = headerH + 8;
        const Int32 listBottom = H - footerH;
        const Int32 rowH = 44, gap = 5;
        const Int32 maxScroll = Max(0, static_cast<Int32>(_items.size()) * (rowH + gap) - (listBottom - listTop));
        _scrollY = ClampValue(_scrollY, 0, maxScroll);

        for (Int32 i = 0; i < static_cast<Int32>(_items.size()); ++i)
        {
            const Int32 ry = listTop + i * (rowH + gap) - _scrollY;
            if (ry + rowH < listTop || ry > listBottom) continue;
            const auto& it = _items[i];
            const Bool sel = i == _selected;
            const Bool hov = IsHovered(SB_SELECT, i);
            const Bool togHov = IsHovered(SB_TOGGLE_ENABLE, i);
            const Vector fill = sel ? kActiveFill : (hov ? kCardHover : kCard);
            const Vector border = sel ? kActiveBorder : (hov ? kBorderLight : kBorder);
            DrawCard(*this, 10, ry, W - 20, rowH, 5.0, fill, border);

            // Clean left indicator bar on selected item (no confusing diamond icon)
            if (sel) FillRoundedRect(*this, 13, ry + 10, 3, rowH - 20, 1.5, kDotOn);

            // Count badge on right
            const Int32 countW = 38;
            const Int32 countX = W - 18 - countW;
            DrawPill(*this, countX, ry + (rowH - 22) / 2, countW, 22, 4.0, it.countText,
                sel ? kSurface : kCanvas, sel ? kActiveBorder : kBorder, sel ? kText : kTextMuted, false);

            // Clear text toggle next to count: 开 / 关 (ON / OFF)
            const Int32 togW = Chinese(_language) ? 34 : 38;
            const Int32 togX = countX - togW - 5;
            const String togText = it.mixedEnable ? T("部分", "Mix") : (it.enabled ? T("开", "ON") : T("关", "OFF"));
            const Vector togFill = it.enabled ? (togHov ? kPrimaryFillHover : kPrimaryFill) : (togHov ? kCardHover : kSurface);
            const Vector togBorder = it.enabled ? kActiveBorder : (togHov ? kBorderLight : kBorder);
            const Vector togFg = it.enabled ? kText : kTextDim;
            DrawPill(*this, togX, ry + (rowH - 22) / 2, togW, 22, 4.0, togText, togFill, togBorder, togFg, it.enabled);

            // Title & optional trigger subline
            const Int32 textX = sel ? 22 : 18;
            const Int32 textMaxW = togX - textX - 6;
            if (it.trigger.IsPopulated())
            {
                DrawLabel(*this, it.title, textX, ry + 14, textMaxW, it.enabled ? kText : kTextMuted, sel);
                DrawLabel(*this, it.trigger, textX, ry + 31, textMaxW, sel ? kTextMuted : kTextDim, false);
            }
            else
            {
                DrawLabel(*this, it.title, textX, ry + rowH / 2, textMaxW, it.enabled ? kText : kTextMuted, sel);
            }

            AddHit(10, ry, W - 20, rowH, SB_SELECT, i, true, true);
            AddHit(togX, ry + (rowH - 22) / 2, togW, 22, SB_TOGGLE_ENABLE, i, true, false);
        }

        // Bottom sidebar footer (Edit Trigger + Delete)
        DrawSetPen(kSurface); DrawRectangle(0, listBottom, W - 1, H);
        DrawSetPen(kBorder); DrawLine(10, listBottom, W - 11, listBottom);
        const Int32 btnY = listBottom + 11, btnH = 30;
        const Int32 delW = 68;
        const Int32 editW = W - 20 - delW - 8;
        const Bool editHov = IsHovered(SB_EDIT_TRIGGER, 0);
        const Bool delHov = IsHovered(SB_DELETE, 0);
        DrawPill(*this, 10, btnY, editW, btnH, 5.0, T("修改快捷键…", "Edit Trigger…"),
            editHov ? kActiveFillHover : kActiveFill, kActiveBorder, kText, true);
        AddHit(10, btnY, editW, btnH, SB_EDIT_TRIGGER, 0);

        DrawPill(*this, 10 + editW + 8, btnY, delW, btnH, 5.0, T("删除", "Delete"),
            _canDelete ? (delHov ? kCardHover : kCard) : kSurface,
            _canDelete ? (delHov ? kBorderLight : kBorder) : kBorder,
            _canDelete ? (delHov ? kText : kTextMuted) : kTextDim, false);
        AddHit(10 + editW + 8, btnY, delW, btnH, SB_DELETE, 0, _canDelete);
    }
};

// ===================== 3. Menu Workspace Toolbar (C4D 2027 Neutral Charcoal) =====================
enum ToolbarAction { TB_MODE = 30, TB_PREVIEW_MODE, TB_PREVIEW, TB_CLOSE_PREVIEW, TB_ADD_RADIAL, TB_ADD_BTN, TB_LOAD_PRESET, TB_SAVE_PRESET, TB_RESET };

class MenuToolbarArea : public InteractiveArea
{
    Int32 _selectedMask = kEveryModeMask;
    Int32 _previewMode = kObjectMode;
    Int32 _language = 0;
    Int32 _primaryCount = 0;
    Bool _canAddRadial = false, _canAdd = true, _previewActive = false;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
public:
    void Sync(Int32 selectedMask, Int32 previewMode, Int32 language, Int32 primaryCount, Bool canAddRadial, Bool canAdd, Bool previewActive)
    {
        _selectedMask = selectedMask; _previewMode = previewMode; _language = language;
        _primaryCount = primaryCount; _canAddRadial = canAddRadial; _canAdd = canAdd; _previewActive = previewActive;
    }
    Bool GetMinSize(Int32& w, Int32& h) override { w = 680; h = 84; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kCanvas); DrawRectangle(0, 0, W, H);
        DrawCard(*this, 8, 6, W - 16, H - 10, 6.0, kSurface, kBorder);

        // Row 1: Mode Segmented Buttons + Preview Controls
        Int32 x = 20;
        const Int32 row1Y = 14, pillH = 26;
        DrawLabel(*this, T("编辑模式", "Modes"), x, row1Y + pillH / 2, 70, kTextMuted, false);
        DrawSetFont(FONT_STANDARD);
        x += DrawGetTextWidth(T("编辑模式", "Modes")) + 10;

        const Bool allOn = _selectedMask == kEveryModeMask;
        struct ModeChip { Int32 modeIdx; String label; Bool on; };
        const ModeChip chips[5] = {
            {kAllModes, T("全部", "All"), allOn},
            {0, T("点", "Point"), (_selectedMask & (1 << 0)) != 0},
            {1, T("边", "Edge"), (_selectedMask & (1 << 1)) != 0},
            {2, T("面", "Poly"), (_selectedMask & (1 << 2)) != 0},
            {3, T("对象", "Object"), (_selectedMask & (1 << 3)) != 0}
        };
        Int32 trackW = 4;
        Int32 chipWidths[5];
        for (Int32 i = 0; i < 5; ++i)
        {
            DrawSetFont(chips[i].on ? FONT_BOLD : FONT_STANDARD);
            chipWidths[i] = Max(42, DrawGetTextWidth(chips[i].label) + 18);
            trackW += chipWidths[i] + 2;
        }
        DrawCard(*this, x, row1Y - 1, trackW, pillH + 2, 5.0, kCanvas, kBorder);
        Int32 cx = x + 3;
        for (Int32 i = 0; i < 5; ++i)
        {
            const Bool hov = IsHovered(TB_MODE, chips[i].modeIdx);
            if (chips[i].on) DrawCard(*this, cx, row1Y + 1, chipWidths[i], pillH - 2, 4.0, hov ? kActiveFillHover : kActiveFill, kActiveBorder);
            else if (hov) FillRoundedRect(*this, cx, row1Y + 1, chipWidths[i], pillH - 2, 4.0, kCard);
            DrawLabel(*this, chips[i].label, cx + chipWidths[i] / 2, row1Y + pillH / 2, chipWidths[i] - 6,
                chips[i].on ? kText : (hov ? kText : kTextMuted), chips[i].on, DRAWTEXT_HALIGN_CENTER);
            AddHit(cx, row1Y + 1, chipWidths[i], pillH - 2, TB_MODE, chips[i].modeIdx);
            cx += chipWidths[i] + 2;
        }

        // Right side of Row 1: Preview Mode Selector + Preview / Close Preview
        Int32 rx = W - 20;
        const Int32 closeW = 76;
        rx -= closeW;
        const Bool closeHov = IsHovered(TB_CLOSE_PREVIEW, 0);
        DrawPill(*this, rx, row1Y, closeW, pillH, 5.0, T("关闭预览", "Close"),
            _previewActive ? (closeHov ? kActiveFillHover : kActiveFill) : kCanvas,
            _previewActive ? kActiveBorder : kBorder, _previewActive ? kText : kTextDim, false);
        AddHit(rx, row1Y, closeW, pillH, TB_CLOSE_PREVIEW, 0, _previewActive);

        rx -= 6;
        const Int32 prevW = 84;
        rx -= prevW;
        const Bool prevHov = IsHovered(TB_PREVIEW, 0);
        DrawPill(*this, rx, row1Y, prevW, pillH, 5.0, T("▶ 预览", "▶ Preview"),
            prevHov ? kActiveFillHover : kActiveFill, kActiveBorder, kText, true);
        AddHit(rx, row1Y, prevW, pillH, TB_PREVIEW, 0);

        rx -= 8;
        const String pmLabel = ModeName(_previewMode, _language) + String(" ▾");
        DrawSetFont(FONT_STANDARD);
        const Int32 pmW = Max(94, DrawGetTextWidth(pmLabel) + 22);
        rx -= pmW;
        if (rx > x + trackW + 12)
        {
            const Bool pmHov = IsHovered(TB_PREVIEW_MODE, 0);
            DrawPill(*this, rx, row1Y, pmW, pillH, 5.0, pmLabel, pmHov ? kCardHover : kCard, pmHov ? kBorderLight : kBorder, kText, false);
            AddHit(rx, row1Y, pmW, pillH, TB_PREVIEW_MODE, 0);
        }

        // Row 2: Primary Menu Actions
        const Int32 row2Y = 47;
        Int32 ax = 20;
        const Bool editable = _selectedMask != 0;

        const String addRadTxt = T("+ 添加方向按钮 ▾", "+ Add Direction ▾");
        DrawSetFont(_canAddRadial ? FONT_BOLD : FONT_STANDARD);
        const Int32 addRadW = DrawGetTextWidth(addRadTxt) + 22;
        const Bool addRadHov = IsHovered(TB_ADD_RADIAL, 0);
        DrawPill(*this, ax, row2Y, addRadW, pillH, 5.0, addRadTxt,
            _canAddRadial ? (addRadHov ? kActiveFillHover : kActiveFill) : kCanvas,
            _canAddRadial ? kActiveBorder : kBorder, _canAddRadial ? kText : kTextDim, _canAddRadial);
        AddHit(ax, row2Y, addRadW, pillH, TB_ADD_RADIAL, 0, _canAddRadial);
        ax += addRadW + 8;

        const String addTxt = T("+ 添加下方按钮", "+ Add Lower");
        DrawSetFont(FONT_BOLD);
        const Int32 addBtnW = DrawGetTextWidth(addTxt) + 22;
        const Bool addHov = IsHovered(TB_ADD_BTN, 0);
        DrawPill(*this, ax, row2Y, addBtnW, pillH, 5.0, addTxt,
            _canAdd ? (addHov ? kActiveFillHover : kActiveFill) : kCanvas,
            _canAdd ? kActiveBorder : kBorder, _canAdd ? kText : kTextDim, true);
        AddHit(ax, row2Y, addBtnW, pillH, TB_ADD_BTN, 0, _canAdd);
        ax += addBtnW + 8;

        const String loadTxt = T("载入一级预设 (", "Load Preset (") + String::IntToString(_primaryCount) + String(") ▾");
        DrawSetFont(FONT_STANDARD);
        const Int32 loadW = DrawGetTextWidth(loadTxt) + 24;
        const Bool canLoad = editable && _primaryCount > 0;
        const Bool loadHov = IsHovered(TB_LOAD_PRESET, 0);
        DrawPill(*this, ax, row2Y, loadW, pillH, 5.0, loadTxt,
            canLoad ? (loadHov ? kCardHover : kCard) : kCanvas,
            canLoad ? (loadHov ? kBorderLight : kBorder) : kBorder, canLoad ? kText : kTextDim, false);
        AddHit(ax, row2Y, loadW, pillH, TB_LOAD_PRESET, 0, canLoad);
        ax += loadW + 8;

        const String saveTxt = T("存为一级预设…", "Save as Preset…");
        const Int32 saveW = DrawGetTextWidth(saveTxt) + 24;
        const Bool saveHov = IsHovered(TB_SAVE_PRESET, 0);
        DrawPill(*this, ax, row2Y, saveW, pillH, 5.0, saveTxt,
            saveHov ? kCardHover : kCard, saveHov ? kBorderLight : kBorder, kText, false);
        AddHit(ax, row2Y, saveW, pillH, TB_SAVE_PRESET, 0);

        const String resetTxt = T("当前菜单恢复默认", "Reset This Menu");
        const Int32 resetW = DrawGetTextWidth(resetTxt) + 22;
        const Int32 resetX = W - 20 - resetW;
        if (resetX > ax + saveW + 10)
        {
            const Bool resetHov = IsHovered(TB_RESET, 0);
            DrawPill(*this, resetX, row2Y, resetW, pillH, 5.0, resetTxt,
                editable ? (resetHov ? kCardHover : kCard) : kCanvas,
                editable ? (resetHov ? kBorderLight : kBorder) : kBorder,
                editable ? kTextMuted : kTextDim, false);
            AddHit(resetX, row2Y, resetW, pillH, TB_RESET, 0, editable);
        }
    }
};

// ===================== 4. General & Style Tab Top/Bottom Areas =====================
enum GeneralAction { GEN_LANG = 50, GEN_ENABLED, GEN_KEEP_CLICK, GEN_DEFAULT_STYLE, GEN_EXPORT, GEN_IMPORT };

class GeneralTopArea : public InteractiveArea
{
    Settings _snapshot;
    String T(const Char* zh, const Char* en) const { return Text(zh, en, _snapshot.language); }
public:
    void Sync(const Settings& draft) { _snapshot = draft; }
    Bool GetMinSize(Int32& w, Int32& h) override { w = 680; h = 232; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kCanvas); DrawRectangle(0, 0, W, H);

        const Int32 contentW = Min(920, Max(560, W - 48));
        const Int32 left = (W - contentW) / 2;
        Int32 y = 16;

        auto drawToggleRow = [&](const String& title, const String& sub, const String& value, Bool active, Int32 action)
        {
            const Int32 rowH = 56;
            const Bool hov = IsHovered(action, 0);
            DrawCard(*this, left, y, contentW, rowH, 6.0, hov ? kCardHover : kCard, hov ? kBorderLight : kBorder);
            DrawLabel(*this, title, left + 16, y + 19, contentW - 250, kText, true);
            DrawLabel(*this, sub, left + 16, y + 39, contentW - 250, kTextMuted, false);
            const Int32 pillW = 196;
            DrawPill(*this, left + contentW - pillW - 14, y + (rowH - 28) / 2, pillW, 28, 5.0, value,
                active ? kActiveFill : kSurface, active ? kActiveBorder : kBorder, active ? kText : kTextMuted, active);
            AddHit(left, y, contentW, rowH, action, 0);
            y += rowH + 10;
        };

        const String langVal = _snapshot.language == 0 ? T("跟随 Cinema 4D", "Follow Cinema 4D") :
            (_snapshot.language == 1 ? T("简体中文", "Chinese") : String("English"));
        drawToggleRow(
            String("界面语言 / Language"),
            T("切换设置页与菜单显示语言，立即生效（点击切换）。", "Switch UI and marking menu language immediately (click to cycle)."),
            langVal, true, GEN_LANG);

        drawToggleRow(
            T("启用 3D 视图滑动菜单", "Enable 3D Viewport Marking Menu"),
            T("关闭后插件不拦截任何视口鼠标按键，保留全部已保存配置。", "Disable all viewport gesture interception while keeping saved menus."),
            _snapshot.enabled ? T("● 已启用", "● Enabled") : T("○ 已停用", "○ Disabled"),
            _snapshot.enabled, GEN_ENABLED);

        drawToggleRow(
            T("纯右键短按：保留 C4D 原生右键菜单", "Short Plain RMB Click: Keep Native Context Menu"),
            T("若想保留 C4D 原生纯右键滑动加选，可在「菜单配置」将第 1 组改为 X+右键 或鼠标侧键。",
              "To keep C4D native RMB drag-select, rebind Set 1 to X+RMB or a side mouse button in Menu Editor."),
            _snapshot.keepClick ? T("● 已开启", "● On") : T("○ 已关闭", "○ Off"),
            _snapshot.keepClick, GEN_KEEP_CLICK);

        DrawLabel(*this, T("手势与显示参数（可直接输入数值或使用上下箭头微调）", "Gesture & Display Parameters (Type Numbers Directly or Use Arrows)"),
            left + 2, y + 8, contentW, kTextMuted, true);
    }
};

class GeneralBottomArea : public InteractiveArea
{
    Int32 _language = 0;
    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
public:
    void Sync(Int32 language) { _language = language; }
    Bool GetMinSize(Int32& w, Int32& h) override { w = 680; h = 92; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kCanvas); DrawRectangle(0, 0, W, H);

        const Int32 contentW = Min(920, Max(560, W - 48));
        const Int32 left = (W - contentW) / 2;
        const Int32 y = 10;

        const Int32 btnGap = 12;
        const Int32 btnW = (contentW - 2 * btnGap) / 3;
        const Int32 btnH = 42;
        struct ActionBtn { Int32 id; String label; Bool primary; };
        const ActionBtn btns[3] = {
            {GEN_DEFAULT_STYLE, T("统一按钮外观样式…", "Default Button Style…"), true},
            {GEN_EXPORT, T("导出全部配置…", "Export Full Config…"), false},
            {GEN_IMPORT, T("导入配置 (.c4dmenu)…", "Import Config…"), false}
        };
        for (Int32 i = 0; i < 3; ++i)
        {
            const Int32 bx = left + i * (btnW + btnGap);
            const Bool hov = IsHovered(btns[i].id, 0);
            const Vector fill = btns[i].primary ? (hov ? kPrimaryFillHover : kPrimaryFill) : (hov ? kCardHover : kCard);
            const Vector border = btns[i].primary ? kPrimaryBorder : (hov ? kBorderLight : kBorder);
            DrawPill(*this, bx, y, btnW, btnH, 6.0, btns[i].label, fill, border, kText, btns[i].primary);
            AddHit(bx, y, btnW, btnH, btns[i].id, 0);
        }
        DrawLabel(*this, T("导出的 .c4dmenu 文件包含全部自定义快捷键组、四模式按钮、样式以及一级与二级预设库。",
            "Exported .c4dmenu files include all custom shortcut sets, 4-mode menus, styles, and primary & submenu preset libraries."),
            left + contentW / 2, y + btnH + 20, contentW, kTextDim, false, DRAWTEXT_HALIGN_CENTER);
    }
};

// ===================== 5. Preset Library Tab (C4D 2027 Neutral Charcoal) =====================
enum PresetAction { PRE_NEW_PRI = 70, PRE_APPLY_PRI, PRE_RENAME_PRI, PRE_DEL_PRI, PRE_NEW_SUB, PRE_EDIT_SUB, PRE_DEL_SUB };

class PresetLibraryArea : public InteractiveArea
{
    struct PriRow { String zh, en, count; };
    struct SubRow { String zh, en, count; };
    std::vector<PriRow> _primary;
    std::vector<SubRow> _submenus;
    Int32 _language = 0;
    Bool _canApply = true;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
    Int32 ContentHeight() const
    {
        const Int32 priH = _primary.empty() ? 56 : static_cast<Int32>(_primary.size()) * 54;
        const Int32 subH = _submenus.empty() ? 56 : static_cast<Int32>(_submenus.size()) * 54;
        return 36 + 44 + priH + 28 + 44 + subH + 36;
    }
public:
    void Sync(const Settings& draft, Bool canApply)
    {
        _language = draft.language;
        _canApply = canApply;
        _primary.clear();
        for (const auto& p : draft.primaryLibrary)
        {
            _primary.push_back({
                p.label.IsPopulated() ? p.label : p.labelEn,
                p.labelEn.IsPopulated() ? p.labelEn : p.label,
                String::IntToString(CountRadialMask(p.radialMask)) + String(" + ") + String::IntToString(static_cast<Int32>(p.extras.size()))
            });
        }
        _submenus.clear();
        for (const auto& s : draft.submenuLibrary)
        {
            _submenus.push_back({
                SlotName(s, 1),
                SlotName(s, 2),
                String::IntToString(static_cast<Int32>(s.children.size())) + T(" 项", " items")
            });
        }
    }

    Bool GetMinSize(Int32& w, Int32& h) override { w = 720; h = Max(460, ContentHeight()); return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kCanvas); DrawRectangle(0, 0, W, H);

        const Int32 contentW = Min(980, Max(620, W - 48));
        const Int32 left = (W - contentW) / 2;
        Int32 y = 18;

        // ---- Section 1: Primary Menu Presets ----
        FillCircle(*this, static_cast<Float>(left + 6), static_cast<Float>(y + 15), 4.0, kDotOn);
        DrawLabel(*this, T("一级菜单预设（8 方向 + 全部下方按钮）", "Primary Menu Presets (8 Radial + All Lower Buttons)"),
            left + 18, y + 15, contentW - 260, kText, true);
        const String priCnt = String::IntToString(static_cast<Int32>(_primary.size())) + String(" / 64");
        DrawSetFont(FONT_BOLD);
        const Int32 priTitleW = DrawGetTextWidth(T("一级菜单预设（8 方向 + 全部下方按钮）", "Primary Menu Presets (8 Radial + All Lower Buttons)"));
        const Int32 newPriW = 152;
        const Int32 priBadgeX = Min(left + 26 + priTitleW, left + contentW - newPriW - 68);
        DrawPill(*this, priBadgeX, y + 5, 56, 20, 4.0, priCnt, kCard, kBorder, kTextMuted, false);
        const Bool newPriHov = IsHovered(PRE_NEW_PRI, 0);
        DrawPill(*this, left + contentW - newPriW, y, newPriW, 30, 5.0, T("+ 新增一级预设…", "+ New Primary Preset…"),
            newPriHov ? kActiveFillHover : kActiveFill, kActiveBorder, kText, true);
        AddHit(left + contentW - newPriW, y, newPriW, 30, PRE_NEW_PRI, 0);
        y += 42;

        if (_primary.empty())
        {
            DrawCard(*this, left, y, contentW, 48, 6.0, kSurface, kBorder);
            DrawLabel(*this, T("还没有保存的一级菜单预设。点击右上角「+ 新增一级预设…」保存当前菜单。",
                "No saved primary presets yet. Click '+ New Primary Preset…' to save the current menu."),
                left + contentW / 2, y + 24, contentW - 24, kTextDim, false, DRAWTEXT_HALIGN_CENTER);
            y += 58;
        }
        else
        {
            for (Int32 i = 0; i < static_cast<Int32>(_primary.size()); ++i)
            {
                const Int32 rowH = 46;
                const Bool rowHov = IsHovered(PRE_APPLY_PRI, i) || IsHovered(PRE_RENAME_PRI, i) || IsHovered(PRE_DEL_PRI, i);
                DrawCard(*this, left, y, contentW, rowH, 6.0, rowHov ? kRowHover : kCard, rowHov ? kBorderLight : kBorder);

                DrawLabel(*this, String::IntToString(i + 1), left + 18, y + rowH / 2, 24, kTextDim, false, DRAWTEXT_HALIGN_CENTER);
                DrawPill(*this, left + 34, y + 12, 42, 22, 4.0, "PRI"_s, kSurface, kBorder, kTextMuted, true);

                const Int32 delW = 62, renW = 82, appW = 122, cntW = 64;
                const Int32 delX = left + contentW - 12 - delW;
                const Int32 renX = delX - 8 - renW;
                const Int32 appX = renX - 8 - appW;
                const Int32 cntX = appX - 10 - cntW;

                const Int32 nameArea = cntX - (left + 90);
                DrawLabel(*this, _primary[i].zh, left + 88, y + rowH / 2, nameArea / 2 - 6, kText, true);
                DrawLabel(*this, _primary[i].en, left + 88 + nameArea / 2, y + rowH / 2, nameArea / 2 - 6, kTextMuted, false);

                DrawPill(*this, cntX, y + 12, cntW, 22, 4.0, _primary[i].count, kSurface, kBorder, kTextMuted, false);

                const Bool appHov = IsHovered(PRE_APPLY_PRI, i);
                DrawPill(*this, appX, y + 9, appW, 28, 5.0, T("应用到当前菜单", "Apply to Menu"),
                    _canApply ? (appHov ? kActiveFillHover : kActiveFill) : kSurface,
                    _canApply ? kActiveBorder : kBorder, _canApply ? kText : kTextDim, true);
                AddHit(appX, y + 9, appW, 28, PRE_APPLY_PRI, i, _canApply);

                const Bool renHov = IsHovered(PRE_RENAME_PRI, i);
                DrawPill(*this, renX, y + 9, renW, 28, 5.0, T("重命名…", "Rename…"),
                    renHov ? kCardHover : kSurface, renHov ? kBorderLight : kBorder, kText, false);
                AddHit(renX, y + 9, renW, 28, PRE_RENAME_PRI, i);

                const Bool delHov = IsHovered(PRE_DEL_PRI, i);
                DrawPill(*this, delX, y + 9, delW, 28, 5.0, T("删除", "Delete"),
                    delHov ? kCardHover : kSurface, delHov ? kBorderLight : kBorder, delHov ? kText : kTextMuted, false);
                AddHit(delX, y + 9, delW, 28, PRE_DEL_PRI, i);

                y += rowH + 8;
            }
        }

        // ---- Section 2: Submenu Presets ----
        y += 20;
        FillCircle(*this, static_cast<Float>(left + 6), static_cast<Float>(y + 15), 4.0, kTextMuted);
        DrawLabel(*this, T("二级菜单组合", "Saved Submenu Groups"), left + 18, y + 15, contentW - 260, kText, true);
        const String subCnt = String::IntToString(static_cast<Int32>(_submenus.size())) + String(" / 64");
        DrawSetFont(FONT_BOLD);
        const Int32 subTitleW = DrawGetTextWidth(T("二级菜单组合", "Saved Submenu Groups"));
        const Int32 newSubW = 152;
        const Int32 subBadgeX = Min(left + 26 + subTitleW, left + contentW - newSubW - 68);
        DrawPill(*this, subBadgeX, y + 5, 56, 20, 4.0, subCnt, kCard, kBorder, kTextMuted, false);
        const Bool newSubHov = IsHovered(PRE_NEW_SUB, 0);
        DrawPill(*this, left + contentW - newSubW, y, newSubW, 30, 5.0, T("+ 新增二级预设…", "+ New Submenu Preset…"),
            newSubHov ? kActiveFillHover : kActiveFill, kActiveBorder, kText, true);
        AddHit(left + contentW - newSubW, y, newSubW, 30, PRE_NEW_SUB, 0);
        y += 42;

        if (_submenus.empty())
        {
            DrawCard(*this, left, y, contentW, 48, 6.0, kSurface, kBorder);
            DrawLabel(*this, T("还没有保存的二级菜单组合。点击右上角「+ 新增二级预设…」创建。",
                "No saved submenu presets yet. Click '+ New Submenu Preset…' to create one."),
                left + contentW / 2, y + 24, contentW - 24, kTextDim, false, DRAWTEXT_HALIGN_CENTER);
        }
        else
        {
            for (Int32 i = 0; i < static_cast<Int32>(_submenus.size()); ++i)
            {
                const Int32 rowH = 46;
                const Bool rowHov = IsHovered(PRE_EDIT_SUB, i) || IsHovered(PRE_DEL_SUB, i);
                DrawCard(*this, left, y, contentW, rowH, 6.0, rowHov ? kRowHover : kCard, rowHov ? kBorderLight : kBorder);

                DrawLabel(*this, String::IntToString(i + 1), left + 18, y + rowH / 2, 24, kTextDim, false, DRAWTEXT_HALIGN_CENTER);
                DrawPill(*this, left + 34, y + 12, 42, 22, 4.0, "SUB"_s, kSurface, kBorder, kTextMuted, true);

                const Int32 delW = 62, editW = 112, cntW = 68;
                const Int32 delX = left + contentW - 12 - delW;
                const Int32 editX = delX - 8 - editW;
                const Int32 cntX = editX - 10 - cntW;

                const Int32 nameArea = cntX - (left + 90);
                DrawLabel(*this, _submenus[i].zh, left + 88, y + rowH / 2, nameArea / 2 - 6, kText, true);
                DrawLabel(*this, _submenus[i].en, left + 88 + nameArea / 2, y + rowH / 2, nameArea / 2 - 6, kTextMuted, false);

                DrawPill(*this, cntX, y + 12, cntW, 22, 4.0, _submenus[i].count, kSurface, kBorder, kTextMuted, false);

                const Bool editHov = IsHovered(PRE_EDIT_SUB, i);
                DrawPill(*this, editX, y + 9, editW, 28, 5.0, T("修改预设…", "Edit Preset…"),
                    editHov ? kActiveFillHover : kActiveFill, kActiveBorder, kText, true);
                AddHit(editX, y + 9, editW, 28, PRE_EDIT_SUB, i);

                const Bool delHov = IsHovered(PRE_DEL_SUB, i);
                DrawPill(*this, delX, y + 9, delW, 28, 5.0, T("删除", "Delete"),
                    delHov ? kCardHover : kSurface, delHov ? kBorderLight : kBorder, delHov ? kText : kTextMuted, false);
                AddHit(delX, y + 9, delW, 28, PRE_DEL_SUB, i);

                y += rowH + 8;
            }
        }
    }
};

// ===================== 6. Bottom Status & Save CTA Bar (C4D 2027 Neutral Charcoal) =====================
enum BottomAction { BOT_SAVE = 90 };

class BottomStatusBarArea : public InteractiveArea
{
    String _status;
    Int32 _language = 0;
    Bool _dirty = false;

    String T(const Char* zh, const Char* en) const { return Text(zh, en, _language); }
public:
    void Sync(const String& status, Int32 language, Bool dirty)
    {
        _status = status; _language = language; _dirty = dirty;
    }
    Bool GetMinSize(Int32& w, Int32& h) override { w = 780; h = 44; return true; }

    void DrawMsg(Int32 x1, Int32 y1, Int32 x2, Int32 y2, const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1, y1, x2, y2);
        ResetHits();
        const Int32 W = GetWidth(), H = GetHeight();
        DrawSetPen(kSurface); DrawRectangle(0, 0, W, H);
        DrawSetPen(kBorder); DrawLine(0, 0, W, 0);

        Int32 rx = W - 14;
        const Int32 saveW = 136;
        rx -= saveW;
        const Bool saveHov = IsHovered(BOT_SAVE, 0);
        const Vector saveFill = _dirty ? (saveHov ? kPrimaryFillHover : kPrimaryFill) : (saveHov ? kActiveFillHover : kActiveFill);
        const Vector saveBorder = _dirty ? kPrimaryBorder : kActiveBorder;
        DrawPill(*this, rx, 7, saveW, 30, 5.0, T("保存并应用", "Save & Apply"), saveFill, saveBorder, kText, true);
        AddHit(rx, 7, saveW, 30, BOT_SAVE, 0);

        rx -= 10;
        const Int32 schW = 76;
        rx -= schW;
        DrawPill(*this, rx, 11, schW, 22, 4.0, String("Schema ") + String::IntToString(kSchema), kCard, kBorder, kTextMuted, false);

        rx -= 6;
        const Int32 verW = 62;
        rx -= verW;
        DrawPill(*this, rx, 11, verW, 22, 4.0, String("v") + String(kPluginVersion), kCard, kBorder, kTextMuted, false);

        FillCircle(*this, 18.0, H / 2.0, 3.5, _dirty ? kDotOn : kDotOff);
        DrawLabel(*this, _status, 30, H / 2, Max(80, rx - 46), _dirty ? kText : kTextMuted, false);
    }
};
}
#endif
