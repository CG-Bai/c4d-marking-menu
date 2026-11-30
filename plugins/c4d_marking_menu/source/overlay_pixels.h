#ifndef MARKING_OVERLAY_PIXELS_H
#define MARKING_OVERLAY_PIXELS_H
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace marking
{
inline uint32_t PremultipliedPixel(unsigned r, unsigned g, unsigned b, unsigned a)
{
    return (a << 24) | (((r * a + 127) / 255) << 16) | (((g * a + 127) / 255) << 8) | ((b * a + 127) / 255);
}

inline uint32_t AlphaOver(uint32_t foreground, uint32_t background)
{
    const unsigned alpha = foreground >> 24;
    if (alpha == 0) return background;
    if (alpha == 255) return foreground;
    const unsigned inverse = 255 - alpha;
    const auto blend = [&](int shift) {
        return ((foreground >> shift) & 255) + ((((background >> shift) & 255) * inverse + 127) / 255);
    };
    return (blend(24) << 24) | (blend(16) << 16) | (blend(8) << 8) | blend(0);
}

// Bilinear sampling directly in premultiplied ARGB space prevents dark fringes
// when scaling down large submenus or menus on small screens.
inline uint32_t SampleBilinearPremultiplied(const uint32_t* pixels, int width, int height, double sx, double sy)
{
    if (!pixels || width <= 0 || height <= 0) return 0;
    const double u = std::clamp(sx - 0.5, 0.0, static_cast<double>(width - 1));
    const double v = std::clamp(sy - 0.5, 0.0, static_cast<double>(height - 1));
    const int x0 = static_cast<int>(u);
    const int y0 = static_cast<int>(v);
    const int x1 = std::min(x0 + 1, width - 1);
    const int y1 = std::min(y0 + 1, height - 1);
    const unsigned fx = static_cast<unsigned>((u - x0) * 256.0 + 0.5);
    const unsigned fy = static_cast<unsigned>((v - y0) * 256.0 + 0.5);
    const unsigned w00 = (256 - fx) * (256 - fy);
    const unsigned w10 = fx * (256 - fy);
    const unsigned w01 = (256 - fx) * fy;
    const unsigned w11 = fx * fy;

    const uint32_t p00 = pixels[static_cast<size_t>(y0) * width + x0];
    const uint32_t p10 = pixels[static_cast<size_t>(y0) * width + x1];
    const uint32_t p01 = pixels[static_cast<size_t>(y1) * width + x0];
    const uint32_t p11 = pixels[static_cast<size_t>(y1) * width + x1];
    if (p00 == p10 && p00 == p01 && p00 == p11) return p00;

    const auto channel = [&](int shift) -> uint32_t {
        const unsigned sum =
            ((p00 >> shift) & 255u) * w00 +
            ((p10 >> shift) & 255u) * w10 +
            ((p01 >> shift) & 255u) * w01 +
            ((p11 >> shift) & 255u) * w11;
        return (sum + 32768u) >> 16;
    };
    return (channel(24) << 24) | (channel(16) << 16) | (channel(8) << 8) | channel(0);
}
}
#endif
