#ifndef MARKING_MENU_GRAPHICS_H
#define MARKING_MENU_GRAPHICS_H
#include "sdk_compat.h"
#include "lib_clipmap.h"
#include "lib_iconcollection.h"
#include "settings_model.h"
#include "menu_layout.h"
#include "screen_layout.h"

namespace marking
{
using namespace cinema;
inline Int32 CommandIconId(Int32 action)
{
    // Verified against the installed C4D 2026 interface_icons.txt.
    switch (action)
    {
        case kPoints: return 12139;
        case kEdges: return 16351;
        case kPolygons: return 12187;
        case kModel: return 12298;
        case kObject: return 12101;
        case kSubmenu: return RESOURCEIMAGE_FOLDER;
        case kFields: return Flinear;
        default:
            if (const NativeMenuPreset* p = NativePreset(action)) return p->count ? p->commands[0] : RESOURCEIMAGE_FOLDER;
            return action > 0 ? action : RESOURCEIMAGE_DEFAULTOPERATOR;
    }
}
inline BaseBitmap* NativeIcon(Int32 id)
{
    IconData icon;
    if (!GetIcon(id, &icon) || !icon.bmp)
        if (!GetIcon(RESOURCEIMAGE_DEFAULTOPERATOR, &icon) || !icon.bmp) return nullptr;
    return icon.GetClonePart();
}
inline ButtonStyle ScaleStyleForDpi(ButtonStyle s, double dpiScale)
{
    const double d = ClampDpiScale(dpiScale);
    if (std::abs(d - 1.0) < 0.01) return s;
    s.width = ScaleByDpi(s.width, d, 44);
    s.height = ScaleByDpi(s.height, d, 24);
    s.fontSize = ScaleByDpi(s.fontSize, d, 10);
    s.iconSize = ScaleByDpi(s.iconSize, d, 12);
    s.iconReferenceFont = ScaleByDpi(s.iconReferenceFont, d, 10);
    s.padding = ScaleByDpi(s.padding, d, 6);
    s.corner = s.corner > 0 ? ScaleByDpi(s.corner, d, 1) : 0;
    return s;
}
inline Settings ScaleSettingsForDpi(Settings s, double dpiScale)
{
    const double d = ClampDpiScale(dpiScale);
    if (std::abs(d - 1.0) < 0.01) return s;
    s.deadZone = ScaleByDpi(s.deadZone, d, 12);
    s.radius = ScaleByDpi(s.radius, d, 70);
    s.style = ScaleStyleForDpi(s.style, d);
    const auto scaleSlot = [&](Slot& slot) {
        if (slot.overrideStyle) slot.style = ScaleStyleForDpi(slot.style, d);
        for (auto& child : slot.children) if (child.overrideStyle) child.style = ScaleStyleForDpi(child.style, d);
    };
    for (Int32 m = 0; m < kModeCount; ++m) for (Int32 p = 0; p < 3; ++p)
    {
        Profile& menu = ModeMenu(s, m, p);
        for (auto& slot : menu.slots) scaleSlot(slot);
        for (auto& slot : menu.extras) scaleSlot(slot);
    }
    return s;
}
inline Int32 EffectiveIconSizeDpi(const ButtonStyle& s, double dpiScale = 1.0)
{
    const double scale = s.iconsFollowFont ? static_cast<double>(s.fontSize) / std::max(1, s.iconReferenceFont) : 1.0;
    const int maxIcon = ScaleByDpi(64, dpiScale, 64);
    return std::clamp(static_cast<Int32>(std::lround(s.iconSize * scale)), 12, maxIcon);
}
inline Bool ApplyTextFont(GeClipMap& map, Int32 size)
{
    // Use an explicit system font description: the default/null font path can
    // keep its default height instead of applying the requested size.
    BaseContainer font;
    if (!GeClipMap::GetDefaultFont(GE_FONT_DEFAULT_SYSTEM, &font)) map.GetFont(&font);
    GeClipMap::SetFontSize(&font, GE_FONT_SIZE_INTERNAL, static_cast<Float>(size));
    return map.SetFont(&font, static_cast<Float>(size));
}
inline Int32 LabelWidth(GeClipMap& measure, const String& text, const ButtonStyle& style, Bool hasIcon, double dpiScale = 1.0)
{
    ApplyTextFont(measure, style.fontSize);
    const Int32 iconSpace = hasIcon ? EffectiveIconSizeDpi(style, dpiScale) + ScaleByDpi(6, dpiScale, 6) : 0;
    Int32 width = style.autoWidth ? measure.GetTextWidth(text) + 2 * style.padding + iconSpace : style.width;
    const Int32 minWidth = ScaleByDpi(44, dpiScale, 44);
    const Int32 maxWidth = ScaleByDpi(480, dpiScale, 480);
    width = ClampValue(Max(width, 2 * style.padding + iconSpace + ScaleByDpi(12, dpiScale, 12)), minWidth, maxWidth);
    return width + width % 2;
}
inline MenuOffset LabelSize(GeClipMap& measure, const String& text, const ButtonStyle& style, Bool hasIcon, double dpiScale = 1.0)
{
    const Int32 width = LabelWidth(measure, text, style, hasIcon, dpiScale);
    const Int32 pad = ScaleByDpi(8, dpiScale, 8);
    Int32 height = Max(style.height, measure.GetTextHeight() + pad);
    if (hasIcon) height = Max(height, EffectiveIconSizeDpi(style, dpiScale) + pad);
    return {width, height + height % 2};
}
inline std::vector<MenuOffset> SlotButtonSizes(GeClipMap& measure, const std::vector<Slot>& slots, const Settings& settings, Bool arrows = false, double dpiScale = 1.0)
{
    std::vector<MenuOffset> sizes;
    sizes.reserve(slots.size());
    for (const Slot& slot : slots)
    {
        const ButtonStyle& style = slot.overrideStyle ? slot.style : settings.style;
        AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(slot.action)) : nullptr);
        const String label = SlotName(slot, settings.language) + (arrows && IsSubmenu(slot.action) ? String("  ▸") : String());
        sizes.push_back(LabelSize(measure, label, style, icon != nullptr, dpiScale));
    }
    return sizes;
}
inline BaseBitmap* LabelTile(const String& text, Int32 width, Int32 height,
    const Vector& background, const Vector& border, const Vector& foreground,
    Int32 transparency, const ButtonStyle& style, Bool circle = false, const BaseBitmap* icon = nullptr, Bool enabled = true, double dpiScale = 1.0)
{
    if (width < 1 || height < 1) return nullptr;
    AutoAlloc<BaseBitmap> bitmap;
    if (!bitmap || bitmap->Init(width, height, 24) != IMAGERESULT::OK) return nullptr;
    BaseBitmap* alpha = bitmap->AddChannel(true, true);
    if (!alpha) return nullptr;

    const Bool hasText = text.IsPopulated();
    AutoAlloc<GeClipMap> mask;
    const Int32 pad8 = ScaleByDpi(8, dpiScale, 8);
    const Int32 iconSize = icon ? Max(1, Min(EffectiveIconSizeDpi(style, dpiScale), Min(width, height) - pad8)) : 0;
    const Int32 iconSpace = icon && !circle ? iconSize + ScaleByDpi(6, dpiScale, 6) : 0;
    Int32 contentX = (width - iconSpace) / 2;

    if (hasText)
    {
        if (!mask || mask->Init(width, height, 32) != IMAGERESULT::OK) return nullptr;
        mask->BeginDraw();
        ApplyTextFont(*mask, style.fontSize);
        mask->SetColor(0, 0, 0); mask->FillRect(0, 0, width - 1, height - 1);
        String label = text;
        const Int32 available = circle ? Max(0, width - pad8) : Max(0, width - 2 * style.padding - iconSpace);
        if (mask->GetTextWidth(label) > available)
        {
            Int32 low = 0, high = label.GetLength();
            while (low < high)
            {
                const Int32 mid = (low + high + 1) / 2;
                if (mask->GetTextWidth(text.SubStr(0, mid) + String("…")) <= available) low = mid;
                else high = mid - 1;
            }
            label = low > 0 ? text.SubStr(0, low) + String("…") : String();
        }
        mask->SetColor(255, 255, 255);
        const Int32 contentWidth = iconSpace + mask->GetTextWidth(label);
        contentX = (width - contentWidth) / 2;
        mask->TextAt(contentX + iconSpace, (height - mask->GetTextHeight()) / 2, label);
        mask->EndDraw();
    }

    AutoAlloc<BaseBitmap> scaledIcon;
    if (icon && iconSize > 0 && scaledIcon && scaledIcon->Init(iconSize, iconSize, 32) == IMAGERESULT::OK)
    {
        scaledIcon->AddChannel(true, true);
        icon->ScaleIt(scaledIcon, 256, true, true);
    }
    const Bool validIcon = icon && scaledIcon && scaledIcon->GetBw() == iconSize;
    BaseBitmap* iconAlpha = validIcon ? scaledIcon->GetInternalChannel() : nullptr;
    BaseBitmap* maskBmp = hasText ? mask->GetBitmap() : nullptr;
    const Int32 iconX = circle ? (width - iconSize) / 2 : contentX, iconY = (height - iconSize) / 2;
    const double opacity = (100 - transparency) / 100.0;
    const double corner = circle ? width / 2.0 : static_cast<double>(style.corner);
    const Int32 safePad = circle ? Max(width, height) : static_cast<Int32>(std::ceil(corner + 2.0));
    const Int32 safeX0 = safePad, safeX1 = width - safePad;
    const Int32 safeY0 = safePad, safeY1 = height - safePad;

    const Int32 bgR = static_cast<Int32>(ClampValue(background.x, 0.0, 1.0) * 255);
    const Int32 bgG = static_cast<Int32>(ClampValue(background.y, 0.0, 1.0) * 255);
    const Int32 bgB = static_cast<Int32>(ClampValue(background.z, 0.0, 1.0) * 255);
    const Int32 bgA = static_cast<Int32>(opacity * 255);

    for (Int32 y = 0; y < height; ++y)
    {
        const Bool interiorY = !circle && y >= safeY0 && y < safeY1;
        for (Int32 x = 0; x < width; ++x)
        {
            const Bool interior = interiorY && x >= safeX0 && x < safeX1;
            if (interior && !maskBmp && !validIcon)
            {
                bitmap->SetPixel(x, y, bgR, bgG, bgB);
                bitmap->SetAlphaPixel(alpha, x, y, bgA);
                continue;
            }
            const double outer = interior ? 1.0 : RoundedCoverage(x + 0.5, y + 0.5, width, height, corner);
            const double inner = interior ? 1.0 : RoundedCoverage(x - 0.5, y - 0.5, width - 2, height - 2, corner - 1.0);
            const double edge = interior ? 0.0 : std::max(0.0, outer - inner);
            double glyph = 0.0;
            if (maskBmp && outer > 0.0)
            {
                UInt16 r = 0, g = 0, b = 0;
                maskBmp->GetPixel(x, y, &r, &g, &b);
                glyph = std::max({r, g, b}) / 255.0 * outer;
            }
            const double plateAlpha = inner * opacity + edge;
            const double textAlpha = glyph;
            double finalAlpha = textAlpha + plateAlpha * (1 - textAlpha);
            const Vector plate = plateAlpha > 0 ? (border * edge + background * (inner * opacity)) / plateAlpha : Vector();
            Vector rgb = finalAlpha > 0 ?
                (foreground * textAlpha + plate * (plateAlpha * (1 - textAlpha))) / finalAlpha : Vector();
            if (validIcon && x >= iconX && x < iconX + iconSize && y >= iconY && y < iconY + iconSize && outer > 0.0)
            {
                UInt16 ir = 0, ig = 0, ib = 0, ia = 255;
                scaledIcon->GetPixel(x - iconX, y - iconY, &ir, &ig, &ib);
                if (iconAlpha) scaledIcon->GetAlphaPixel(iconAlpha, x - iconX, y - iconY, &ia);
                const double a = ia / 255.0 * outer * (enabled ? 1.0 : 0.45);
                const double combined = a + finalAlpha * (1 - a);
                if (combined > 0) rgb = (Vector(ir / 255.0, ig / 255.0, ib / 255.0) * a + rgb * (finalAlpha * (1 - a))) / combined;
                finalAlpha = combined;
            }
            bitmap->SetPixel(x, y, static_cast<Int32>(ClampValue(rgb.x, 0.0, 1.0) * 255),
                static_cast<Int32>(ClampValue(rgb.y, 0.0, 1.0) * 255), static_cast<Int32>(ClampValue(rgb.z, 0.0, 1.0) * 255));
            bitmap->SetAlphaPixel(alpha, x, y, static_cast<Int32>(finalAlpha * 255));
        }
    }
    return bitmap.Release();
}
}
#endif
