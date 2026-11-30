#ifndef MARKING_MENU_GESTURE_MATH_H
#define MARKING_MENU_GESTURE_MATH_H
#include <cmath>

namespace marking
{
constexpr double kPi = 3.14159265358979323846;

// Screen coordinates: +x right, +y down. Sectors start north, clockwise.
inline int Direction(double dx, double dy, double deadZone)
{
    if (!std::isfinite(dx) || !std::isfinite(dy) ||
        dx * dx + dy * dy < deadZone * deadZone || (dx == 0.0 && dy == 0.0))
        return -1;
    double angle = std::atan2(dx, -dy);
    if (angle < 0.0)
        angle += 2.0 * kPi;
    return static_cast<int>(std::floor(angle / (kPi / 4.0) + 0.5)) % 8;
}

inline bool CrossedThreshold(double dx, double dy, double threshold)
{
    return dx * dx + dy * dy >= threshold * threshold;
}
}
#endif

