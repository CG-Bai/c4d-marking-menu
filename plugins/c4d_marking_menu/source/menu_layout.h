#ifndef MARKING_MENU_LAYOUT_H
#define MARKING_MENU_LAYOUT_H
#include <algorithm>
#include <cmath>
#include <vector>

namespace marking
{
constexpr int kTileWidth = 128;
constexpr int kTileHeight = 30;
constexpr int kTileGap = 8;
constexpr int kListGap = 4;
constexpr double kDiagonal = 0.70710678118654752440;

struct MenuOffset { int x, y; };

inline int ScaledIconSize(int size,int referenceFont,int font,bool follow)
{
    const double scale=follow ? static_cast<double>(font)/std::max(1,referenceFont) : 1.0;
    return std::clamp(static_cast<int>(std::lround(size*scale)),12,64);
}
inline void UniformButtonSizes(std::vector<MenuOffset>& sizes,size_t first=0)
{
    MenuOffset largest{0,0};
    for (size_t i=first;i<sizes.size();++i)
    { largest.x=std::max(largest.x,sizes[i].x); largest.y=std::max(largest.y,sizes[i].y); }
    for (size_t i=first;i<sizes.size();++i) sizes[i]=largest;
}

inline int MenuRadius(int requested, int deadZone, int maxWidth = kTileWidth, int maxHeight = kTileHeight)
{
    // Separate adjacent cards vertically and keep the center clear even at
    // the largest supported dead zone. A small saved radius expands safely.
    const int adjacent = static_cast<int>(std::ceil((maxHeight + kTileGap) / (1.0 - kDiagonal)))+1;
    const int diagonals = static_cast<int>(std::ceil((maxWidth + kTileGap) / (2.0 * kDiagonal))) + 1;
    return std::max({requested, adjacent, diagonals, deadZone + maxWidth / 2 + kTileGap});
}

inline MenuOffset MenuPosition(int index, int radius)
{
    const int diagonal = static_cast<int>(std::lround(radius * kDiagonal));
    const MenuOffset positions[8] = {{0, -radius}, {diagonal, -diagonal},
        {radius, 0}, {diagonal, diagonal}, {0, radius}, {-diagonal, diagonal},
        {-radius, 0}, {-diagonal, -diagonal}};
    return positions[index];
}

struct ButtonRect
{
    double x, y, width, height;
    bool Contains(double px, double py) const
    {
        return px >= x && px < x + width && py >= y && py < y + height;
    }
};
inline ButtonRect ExtraButtonRect(int index, int radius, int width, int height=kTileHeight)
{
    return {-width / 2.0, radius + height / 2.0 + kTileGap + index * (height + kListGap),
        static_cast<double>(width), static_cast<double>(height)};
}
// Sample the rounded/circular plate separately from its text mask, so only
// the background opacity changes and glyphs remain readable.
inline double RoundedCoverage(double x, double y, int width, int height, double corner)
{
    const double hx=width/2.0, hy=height/2.0;
    corner=std::clamp(corner,0.0,std::min(hx,hy));
    const double qx=std::abs(x-hx)-(hx-corner), qy=std::abs(y-hy)-(hy-corner);
    const double distance=std::hypot(std::max(qx,0.0),std::max(qy,0.0)) + std::min(std::max(qx,qy),0.0)-corner;
    return std::clamp(0.5-distance,0.0,1.0);
}
}
#endif
