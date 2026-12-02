#ifndef MARKING_SUBMENU_LAYOUT_H
#define MARKING_SUBMENU_LAYOUT_H
#include "menu_layout.h"
#include "gesture_math.h"
#include <vector>

namespace marking
{
struct RootTarget { ButtonRect rect; bool submenu=false; bool visible=true; };
struct PopupLayout
{
    ButtonRect bounds{};
    std::vector<ButtonRect> buttons;
    double scale=1;
};
inline PopupLayout SubmenuLayout(const std::vector<MenuOffset>& sizes,int columns,
    const ButtonRect& parent,const ButtonRect& roots,const ButtonRect& view,int header=36,bool fitToScreen=false)
{
    PopupLayout layout;
    constexpr int padding=8;
    const int count=static_cast<int>(sizes.size());
    columns=std::clamp(columns,1,std::max(1,count));
    if (fitToScreen && count)
    {
        int maxWidth=96,maxHeight=24;
        for (const auto& size:sizes) { maxWidth=std::max(maxWidth,size.x); maxHeight=std::max(maxHeight,size.y); }
        const int maxRows=std::max(1,static_cast<int>((view.height-8-padding*2-header+kListGap)/(maxHeight+kListGap)));
        const int maxColumns=std::max(1,static_cast<int>((view.width-8-padding*2+kListGap)/(maxWidth+kListGap)));
        columns=std::min(maxColumns,std::max(columns,(count+maxRows-1)/maxRows));
    }
    const int rows=(count+columns-1)/columns;
    std::vector<int> widths(columns,96),heights(rows,24);
    for (int i=0;i<count;++i)
    {
        widths[i%columns]=std::max(widths[i%columns],sizes[i].x);
        heights[i/columns]=std::max(heights[i/columns],sizes[i].y);
    }
    int width=padding*2+(columns-1)*kListGap,height=padding*2+header;
    for (int w:widths) width+=w;
    for (int h:heights) height+=h;
    height+=std::max(0,rows-1)*kListGap;
    if (!count) height+=32;
    width+=width%2; height+=height%2;
    if (fitToScreen) layout.scale=std::min({1.0,std::max(1.0,view.width-8)/width,std::max(1.0,view.height-8)/height});
    const double displayedWidth=width*layout.scale,displayedHeight=height*layout.scale;
    const double right=roots.x+roots.width+kTileGap,left=roots.x-kTileGap-displayedWidth;
    bool useRight=parent.x+parent.width/2>=0;
    if (useRight && right+displayedWidth>view.x+view.width-4 && left>=view.x+4) useRight=false;
    else if (!useRight && left<view.x+4 && right+displayedWidth<=view.x+view.width-4) useRight=true;
    const double x=std::clamp(useRight ? right : left,view.x+4,std::max(view.x+4,view.x+view.width-displayedWidth-4));
    const double y=std::clamp(parent.y+parent.height/2-displayedHeight/2,view.y+4,std::max(view.y+4,view.y+view.height-displayedHeight-4));
    layout.bounds={x,y,displayedWidth,displayedHeight};
    double rowY=padding+header;
    for (int row=0;row<rows;++row)
    {
        double colX=padding;
        for (int col=0;col<columns;++col)
        {
            const int i=row*columns+col;
            if (i<count) layout.buttons.push_back({x+(colX+(widths[col]-sizes[i].x)/2.0)*layout.scale,
                y+(rowY+(heights[row]-sizes[i].y)/2.0)*layout.scale,sizes[i].x*layout.scale,sizes[i].y*layout.scale});
            colX+=widths[col]+kListGap;
        }
        rowY+=heights[row]+kListGap;
    }
    return layout;
}
inline bool SubmenuBridgeContains(const ButtonRect& parent,const ButtonRect& popup,double x,double y)
{
    double start=0,end=0,t=0;
    if (popup.x>=parent.x+parent.width) { start=parent.x+parent.width; end=popup.x; }
    else if (popup.x+popup.width<=parent.x) { start=parent.x; end=popup.x+popup.width; }
    else return false;
    if (std::abs(end-start)<0.001) return false;
    t=(x-start)/(end-start);
    if (t<0 || t>1) return false;
    const double top=parent.y*(1-t)+popup.y*t;
    const double bottom=(parent.y+parent.height)*(1-t)+(popup.y+popup.height)*t;
    return y>=top && y<bottom;
}
struct MenuSelection { int root=-1,child=-1,open=-1; };
inline MenuSelection SelectMenu(double x,double y,int deadZone,const std::vector<RootTarget>& roots,
    int currentOpen,const PopupLayout& popup,bool allowSectors=true)
{
    // A screen-fitted palette can overlap the root area. Its visible children
    // take priority over covered root buttons and the cancel circle.
    if (currentOpen>=0 && currentOpen<static_cast<int>(roots.size()) && popup.bounds.Contains(x,y))
    {
        for (int i=0;i<static_cast<int>(popup.buttons.size());++i)
            if (popup.buttons[i].Contains(x,y)) return {currentOpen,i,currentOpen};
        return {currentOpen,-1,currentOpen};
    }
    if (Direction(x,y,deadZone)<0) return {};
    if (currentOpen>=0 && currentOpen<static_cast<int>(roots.size()))
    {
        if (roots[currentOpen].rect.Contains(x,y)) return {currentOpen,-1,currentOpen};
        if (popup.bounds.Contains(x,y))
        {
            for (int i=0;i<static_cast<int>(popup.buttons.size());++i)
                if (popup.buttons[i].Contains(x,y)) return {currentOpen,i,currentOpen};
            return {currentOpen,-1,currentOpen};
        }
        if (SubmenuBridgeContains(roots[currentOpen].rect,popup.bounds,x,y)) return {currentOpen,-1,currentOpen};
        // Sector dispatch is suspended while travelling to a child. Only an
        // actual different root button can switch away from the open submenu.
        for (int i=0;i<static_cast<int>(roots.size());++i)
            if (roots[i].visible && roots[i].rect.Contains(x,y)) return {i,-1,roots[i].submenu ? i : -1};
        return {-1,-1,currentOpen};
    }
    for (int i=0;i<static_cast<int>(roots.size());++i)
        if (roots[i].visible && roots[i].rect.Contains(x,y)) return {i,-1,roots[i].submenu ? i : -1};
    if (roots.size()>8 && y>=roots[8].rect.y) return {};
    if (!allowSectors) return {};
    const int dir=Direction(x,y,deadZone);
    return (dir>=0 && dir<static_cast<int>(roots.size()) && roots[dir].visible) ? MenuSelection{dir,-1,-1} : MenuSelection{};
}
}
#endif
