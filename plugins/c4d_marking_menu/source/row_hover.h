#ifndef MARKING_ROW_HOVER_H
#define MARKING_ROW_HOVER_H
#include "sdk_compat.h"
#include <initializer_list>
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#endif
namespace marking
{
using namespace cinema;
inline Vector DialogColor(GeDialog& dialog,Int32 id)
{
    Int32 r=0,g=0,b=0; dialog.GetColorRGB(id,r,g,b);
    return Vector(r/255.0,g/255.0,b/255.0);
}
inline BaseContainer SharedColumns(std::initializer_list<Float> columns)
{
    BaseContainer weights; weights.SetInt32(GROUPWEIGHTS_PERCENT_W_CNT,static_cast<Int32>(columns.size()));
    Int32 index=0; for (Float value:columns) weights.SetFloat(GROUPWEIGHTS_PERCENT_W_VAL+index++,value);
    return weights;
}
inline void BeginHoverRow(GeDialog& dialog,Int32 group,Int32 columns,const Vector& normal)
{
    // Rounded background is a group flag (sixth argument), not a layout flag.
    dialog.GroupBegin(group,BFH_SCALEFIT | BFV_TOP,columns,1,String(),
#if API_VERSION >= 2024000
        BFV_GRIDGROUP_ROUNDED_BACKGROUND
#else
        0
#endif
    );
    dialog.GroupSpace(4,0); dialog.GroupBorderSpace(4,4,4,4);
#if API_VERSION >= 2024000
    dialog.SetDefaultColor(group,COLOR_BG_GROUP_ROUNDED,normal);
#endif
    dialog.SetDefaultColor(group,COLOR_BG,normal);
}
inline void RowBackground(GeDialog& dialog,Int32 group,Bool highlight,const Vector& normal,const Vector& highlightColor=Vector(0.44))
{
    // A single parent background owns the highlight. Do not remap button,
    // combo or edit gadget palettes, which can retain their cached colors.
    const Vector fill=highlight ? highlightColor : normal;
#if API_VERSION >= 2024000
    dialog.SetDefaultColor(group,COLOR_BG_GROUP_ROUNDED,fill);
#endif
    // Child gadgets paint their corner backdrop using COLOR_BG. Match the
    // row fill so rectangular fallback backdrops do not hide native corners.
    dialog.SetDefaultColor(group,COLOR_BG,fill);
    dialog.LayoutChanged(group);
}
inline Int32 HoveredRow(GeDialog& dialog,Int32 groupBase,Int32 count,Int32 page)
{
    Int32 mx=0,my=0;
#if defined(_WIN32)
    // Mouse-move is an event channel, not a reliable polled button state.
    // Read the current screen position without consuming C4D input events.
    POINT cursor{}; if (!GetCursorPos(&cursor)) return -1;
    mx=cursor.x; my=cursor.y;
    if (!dialog.Screen2Local(&mx,&my)) return -1;
#else
    BaseContainer input;
    if (!dialog.GetInputState(BFM_INPUT_MOUSE,BFM_INPUT_MOUSELEFT,input)) return -1;
    mx=static_cast<Int32>(input.GetFloat(BFM_INPUT_X)); my=static_cast<Int32>(input.GetFloat(BFM_INPUT_Y));
    if (!dialog.Global2Local(&mx,&my)) return -1;
#endif
    Int32 x=0,y=0,w=0,h=0;
    // The scroll viewport excludes clipped rows beneath the fixed toolbar.
    if (!dialog.GetItemDim(page,&x,&y,&w,&h) || mx<x || mx>=x+w || my<y || my>=y+h) return -1;
    for (Int32 i=0;i<count;++i)
    {
        if (dialog.GetItemDim(groupBase+i,&x,&y,&w,&h) && mx>=x && mx<x+w && my>=y && my<y+h) return i;
    }
    return -1;
}
}
#endif
