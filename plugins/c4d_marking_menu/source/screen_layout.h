#ifndef MARKING_SCREEN_LAYOUT_H
#define MARKING_SCREEN_LAYOUT_H
#include "menu_layout.h"

namespace marking
{
struct ScreenPlacement { double x = 0, y = 0, scale = 1; };

inline double ClampDpiScale(double scale)
{
    return (!std::isfinite(scale) || scale <= 0.1) ? 1.0 : std::clamp(scale, 1.0, 4.0);
}

inline int ScaleByDpi(int value, double dpiScale, int minimum = 1)
{
    return std::max(minimum, static_cast<int>(std::lround(value * ClampDpiScale(dpiScale))));
}

inline ButtonRect UnionBounds(const ButtonRect& a, const ButtonRect& b)
{
    const double x = std::min(a.x, b.x), y = std::min(a.y, b.y);
    return {x, y, std::max(a.x + a.width, b.x + b.width) - x, std::max(a.y + a.height, b.y + b.height) - y};
}
inline ScreenPlacement PlaceOnScreen(double x, double y, const ButtonRect& menu, const ButtonRect& work, double margin = 8)
{
    const double width = std::max(1.0, work.width - 2 * margin), height = std::max(1.0, work.height - 2 * margin);
    const double scale = std::min({1.0, width / std::max(1.0, menu.width), height / std::max(1.0, menu.height)});
    const double left = work.x + margin - menu.x * scale, top = work.y + margin - menu.y * scale;
    const double right = work.x + work.width - margin - (menu.x + menu.width) * scale;
    const double bottom = work.y + work.height - margin - (menu.y + menu.height) * scale;
    return {std::clamp(x, left, std::max(left, right)), std::clamp(y, top, std::max(top, bottom)), scale};
}
inline ButtonRect ScreenToMenu(const ButtonRect& screen, const ScreenPlacement& p)
{
    return {(screen.x - p.x) / p.scale, (screen.y - p.y) / p.scale, screen.width / p.scale, screen.height / p.scale};
}
inline bool PlacementMoved(double x, double y, const ScreenPlacement& p)
{
    return std::abs(p.x - x) > 0.5 || std::abs(p.y - y) > 0.5 || std::abs(p.scale - 1) > 0.001;
}
// Long lower lists use another column before reducing the whole menu's scale.
inline std::vector<ButtonRect> LowerButtonsOnScreen(const std::vector<MenuOffset>& sizes, double top, double availableHeight, int listGap = kListGap, int requestedColumns = 1)
{
    std::vector<ButtonRect> result;
    if (sizes.empty()) return result;
    int width = 1, height = 1;
    for (const auto& size : sizes) { width = std::max(width, size.x); height = std::max(height, size.y); }
    const int count = static_cast<int>(sizes.size());
    const int minCols = std::clamp(requestedColumns, 1, std::min(4, count));
    const int rows = std::max(1, std::min(count, static_cast<int>((availableHeight + listGap) / (height + listGap))));
    const int overflowCols = (count + rows - 1) / rows;
    const int columns = std::max(minCols, overflowCols);
    const double total = columns * width + (columns - 1) * listGap;
    for (int i = 0; i < count; ++i)
        result.push_back({-total / 2 + (i % columns) * (width + listGap), top + (i / columns) * (height + listGap),
            static_cast<double>(width), static_cast<double>(height)});
    return result;
}
}
#endif
