#ifndef MARKING_OVERLAY_PIXELS_H
#define MARKING_OVERLAY_PIXELS_H
#include <cstdint>
namespace marking
{
inline uint32_t PremultipliedPixel(unsigned r,unsigned g,unsigned b,unsigned a)
{ return (a<<24) | ((r*a+127)/255<<16) | ((g*a+127)/255<<8) | ((b*a+127)/255); }
inline uint32_t AlphaOver(uint32_t foreground,uint32_t background)
{
    const unsigned inverse=255-(foreground>>24);
    const auto blend=[&](int shift) { return ((foreground>>shift)&255)+(((background>>shift)&255)*inverse+127)/255; };
    return (blend(24)<<24) | (blend(16)<<16) | (blend(8)<<8) | blend(0);
}
}
#endif
