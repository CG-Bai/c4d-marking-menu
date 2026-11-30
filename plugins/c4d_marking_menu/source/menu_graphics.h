#ifndef MARKING_MENU_GRAPHICS_H
#define MARKING_MENU_GRAPHICS_H
#include "sdk_compat.h"
#include "lib_clipmap.h"
#include "lib_iconcollection.h"
#include "settings_model.h"
#include "menu_layout.h"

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
            if (const NativeMenuPreset* p=NativePreset(action)) return p->count ? p->commands[0] : RESOURCEIMAGE_FOLDER;
            return action>0 ? action : RESOURCEIMAGE_DEFAULTOPERATOR;
    }
}
inline BaseBitmap* NativeIcon(Int32 id)
{
    IconData icon;
    if (!GetIcon(id,&icon) || !icon.bmp)
        if (!GetIcon(RESOURCEIMAGE_DEFAULTOPERATOR,&icon) || !icon.bmp) return nullptr;
    return icon.GetClonePart();
}
inline Bool ApplyTextFont(GeClipMap& map,Int32 size)
{
    // Use an explicit system font description: the default/null font path can
    // keep its default height instead of applying the requested size.
    BaseContainer font;
    if (!GeClipMap::GetDefaultFont(GE_FONT_DEFAULT_SYSTEM,&font)) map.GetFont(&font);
    GeClipMap::SetFontSize(&font,GE_FONT_SIZE_INTERNAL,static_cast<Float>(size));
    return map.SetFont(&font,static_cast<Float>(size));
}
inline Int32 LabelWidth(GeClipMap& measure,const String& text,const ButtonStyle& style,Bool hasIcon)
{
    ApplyTextFont(measure,style.fontSize);
    const Int32 iconSpace=hasIcon ? EffectiveIconSize(style)+6 : 0;
    Int32 width=style.autoWidth ? measure.GetTextWidth(text)+2*style.padding+iconSpace : style.width;
    width=ClampValue(Max(width,2*style.padding+iconSpace+12),44,480);
    return width+width%2;
}
inline MenuOffset LabelSize(GeClipMap& measure,const String& text,const ButtonStyle& style,Bool hasIcon)
{
    const Int32 width=LabelWidth(measure,text,style,hasIcon);
    Int32 height=Max(style.height,measure.GetTextHeight()+8);
    if (hasIcon) height=Max(height,EffectiveIconSize(style)+8);
    return {width,height+height%2};
}
inline std::vector<MenuOffset> SlotButtonSizes(GeClipMap& measure,const std::vector<Slot>& slots,const Settings& settings,Bool arrows=false)
{
    std::vector<MenuOffset> sizes;
    for (const Slot& slot:slots)
    {
        const ButtonStyle& style=slot.overrideStyle ? slot.style : settings.style;
        AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(slot.action)) : nullptr);
        const String label=SlotName(slot,settings.language)+(arrows && IsSubmenu(slot.action) ? String("  ▸") : String());
        sizes.push_back(LabelSize(measure,label,style,icon!=nullptr));
    }
    return sizes;
}
inline BaseBitmap* LabelTile(const String& text, Int32 width, Int32 height,
    const Vector& background, const Vector& border, const Vector& foreground,
    Int32 transparency,const ButtonStyle& style,Bool circle=false,const BaseBitmap* icon=nullptr,Bool enabled=true)
{
    AutoAlloc<GeClipMap> mask;
    AutoAlloc<BaseBitmap> bitmap;
    if (!mask || !bitmap || mask->Init(width,height,32)!=IMAGERESULT::OK ||
        bitmap->Init(width,height,24)!=IMAGERESULT::OK) return nullptr;
    BaseBitmap* alpha=bitmap->AddChannel(true,true);
    if (!alpha) return nullptr;
    mask->BeginDraw();
    ApplyTextFont(*mask,style.fontSize);
    mask->SetColor(0,0,0); mask->FillRect(0,0,width-1,height-1);
    String label=text;
    const Int32 iconSize=icon ? Min(EffectiveIconSize(style),Min(width,height)-8) : 0;
    const Int32 iconSpace=icon && !circle ? iconSize+6 : 0;
    const Int32 available=circle ? width-8 : Max(0,width-2*style.padding-iconSpace);
    if (mask->GetTextWidth(label)>available)
    {
        Int32 count=label.GetLength();
        do { --count; label=text.SubStr(0,count)+String("…"); }
        while (count>0 && mask->GetTextWidth(label)>available);
    }
    mask->SetColor(255,255,255);
    const Int32 contentWidth=iconSpace+mask->GetTextWidth(label);
    const Int32 contentX=(width-contentWidth)/2;
    mask->TextAt(contentX+iconSpace,(height-mask->GetTextHeight())/2,label);
    mask->EndDraw();
    AutoAlloc<BaseBitmap> scaledIcon;
    if (icon && scaledIcon && scaledIcon->Init(iconSize,iconSize,32)==IMAGERESULT::OK)
    {
        scaledIcon->AddChannel(true,true);
        icon->ScaleIt(scaledIcon,256,true,true);
    }
    const Int32 iconX=circle ? (width-iconSize)/2 : contentX,iconY=(height-iconSize)/2;
    const double opacity=(100-transparency)/100.0;
    for (Int32 y=0; y<height; ++y)
        for (Int32 x=0; x<width; ++x)
        {
            const double corner=circle ? width/2.0 : style.corner;
            const double outer=RoundedCoverage(x+0.5,y+0.5,width,height,corner);
            const double inner=RoundedCoverage(x-0.5,y-0.5,width-2,height-2,corner-1.0);
            const double edge=std::max(0.0,outer-inner);
            UInt16 r=0,g=0,b=0;
            mask->GetBitmap()->GetPixel(x,y,&r,&g,&b);
            const double glyph=std::max({r,g,b})/255.0 * outer;
            const double plateAlpha=inner*opacity+edge;
            const double textAlpha=glyph;
            double finalAlpha=textAlpha+plateAlpha*(1-textAlpha);
            const Vector plate=plateAlpha>0 ? (border*edge+background*(inner*opacity))/plateAlpha : Vector();
            Vector rgb=finalAlpha>0 ?
                (foreground*textAlpha+plate*(plateAlpha*(1-textAlpha)))/finalAlpha : Vector();
            if (icon && scaledIcon && scaledIcon->GetBw()==iconSize && x>=iconX && x<iconX+iconSize && y>=iconY && y<iconY+iconSize)
            {
                UInt16 ir=0,ig=0,ib=0,ia=255;
                scaledIcon->GetPixel(x-iconX,y-iconY,&ir,&ig,&ib);
                if (BaseBitmap* channel=scaledIcon->GetInternalChannel()) scaledIcon->GetAlphaPixel(channel,x-iconX,y-iconY,&ia);
                const double a=ia/255.0*outer*(enabled ? 1.0 : 0.45);
                const double combined=a+finalAlpha*(1-a);
                if (combined>0) rgb=(Vector(ir/255.0,ig/255.0,ib/255.0)*a+rgb*(finalAlpha*(1-a)))/combined;
                finalAlpha=combined;
            }
            bitmap->SetPixel(x,y,static_cast<Int32>(ClampValue(rgb.x,0.0,1.0)*255),
                static_cast<Int32>(ClampValue(rgb.y,0.0,1.0)*255),static_cast<Int32>(ClampValue(rgb.z,0.0,1.0)*255));
            bitmap->SetAlphaPixel(alpha,x,y,static_cast<Int32>(finalAlpha*255));
        }
    return bitmap.Release();
}
inline void DrawTile(BaseDraw* bd, const BaseBitmap* tile, Float cx, Float cy)
{
    if (!tile) return;
    const Float w=tile->GetBw(),h=tile->GetBh(),x=cx-w/2,y=cy-h/2;
    const Vector points[4]={Vector(x,y,0),Vector(x+w,y,0),Vector(x+w,y+h,0),Vector(x,y+h,0)};
    const Vector uv[4]={Vector(0,0,0),Vector(1,0,0),Vector(1,1,0),Vector(0,1,0)};
    const Vector colors[4]={Vector(1.0),Vector(1.0),Vector(1.0),Vector(1.0)};
    bd->SetMatrix_Screen();
    bd->DrawTexture(tile,points,colors,nullptr,uv,4,DRAW_ALPHA::NORMAL,
        DRAW_TEXTUREFLAGS::INTERPOLATION_NEAREST | DRAW_TEXTUREFLAGS::TEMPORARY);
}
}
#endif
