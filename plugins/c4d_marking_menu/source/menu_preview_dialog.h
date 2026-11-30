#ifndef MARKING_MENU_PREVIEW_DIALOG_H
#define MARKING_MENU_PREVIEW_DIALOG_H
#include "menu_graphics.h"
#include "submenu_layout.h"
#include "async_dialog.h"

namespace marking
{
class MenuPreviewArea : public GeUserArea
{
    std::vector<BaseBitmap*> _tiles;
    std::vector<ButtonRect> _rects;
    Int32 _width=320,_height=112;
    Bool _sample=false;
    void Clear()
    {
        for (auto& tile:_tiles) BaseBitmap::Free(tile);
        _tiles.clear(); _rects.clear();
    }
    void Add(BaseBitmap* tile,const ButtonRect& rect) { _tiles.push_back(tile); _rects.push_back(rect); }
public:
    ~MenuPreviewArea() override { Clear(); }
    void Button(const ButtonStyle& style,Int32 language)
    {
        Clear(); _sample=true;
        AutoAlloc<GeClipMap> measure;
        if (!measure || measure->Init(1,1,32)!=IMAGERESULT::OK) return;
        measure->BeginDraw();
        const String name=Text("Aa 字体预览","Aa Font Preview",language);
        AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(RESOURCEIMAGE_FOLDER) : nullptr);
        const MenuOffset size=LabelSize(*measure,name,style,icon!=nullptr);
        const Int32 width=size.x,height=size.y;
        measure->EndDraw();
        _width=Max(320,width+16); _height=112;
        Add(LabelTile(name,width,height,style.background,style.border,style.foreground,20,style,false,icon),
            {(_width-width)/2.0,(_height-height)/2.0,static_cast<double>(width),static_cast<double>(height)});
    }
    void Submenu(const Settings& settings,const Slot& menu)
    {
        Clear(); _sample=false;
        AutoAlloc<GeClipMap> measure;
        if (!measure || measure->Init(1,1,32)!=IMAGERESULT::OK) return;
        measure->BeginDraw();
        std::vector<MenuOffset> sizes=SlotButtonSizes(*measure,menu.children,settings);
        UniformButtonSizes(sizes);
        std::vector<BaseBitmap*> children;
        for (Int32 i=0;i<static_cast<Int32>(menu.children.size());++i)
        {
            const Slot& child=menu.children[i];
            const ButtonStyle& style=child.overrideStyle ? child.style : settings.style;
            AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(child.action)) : nullptr);
            const String name=SlotName(child,settings.language);
            const Int32 width=sizes[i].x,height=sizes[i].y;
            const Bool enabled=(child.action>=kObject && child.action<0) || (child.action>0 && IsCommandEnabled(child.action));
            children.push_back(LabelTile(name,width,height,style.background,style.border,
                enabled ? style.foreground : style.foreground*0.45,settings.transparency,style,false,icon,enabled));
        }
        ApplyTextFont(*measure,settings.style.fontSize);
        const Int32 titleHeight=Max(28,measure->GetTextHeight()+8);
        measure->EndDraw();
        PopupLayout layout=SubmenuLayout(sizes,menu.columns,{0,0,0,0},{0,0,0,0},{0,0,8192,16384},titleHeight+8);
        _width=static_cast<Int32>(layout.bounds.width)+16; _height=static_cast<Int32>(layout.bounds.height)+16;
        const ButtonStyle& style=settings.style;
        Add(LabelTile(String(),_width-16,_height-16,style.background,style.border,style.foreground,settings.transparency,style),
            {8,8,static_cast<double>(_width-16),static_cast<double>(_height-16)});
        const String title=SlotName(menu,settings.language)+(menu.children.empty() ? Text(" · 无子项"," · Empty",settings.language) : String());
        Add(LabelTile(title,_width-32,titleHeight,style.background,style.border,style.foreground,settings.transparency,style),
            {16,16,static_cast<double>(_width-32),static_cast<double>(titleHeight)});
        for (Int32 i=0;i<static_cast<Int32>(children.size());++i)
        {
            ButtonRect r=layout.buttons[i]; r.x+=8-layout.bounds.x; r.y+=8-layout.bounds.y;
            Add(children[i],r);
        }
    }
    Bool GetMinSize(Int32& w,Int32& h) override { w=_width; h=_height; return true; }
    void DrawMsg(Int32 x1,Int32 y1,Int32 x2,Int32 y2,const BaseContainer&) override
    {
        OffScreenOn(); SetClippingRegion(x1,y1,x2,y2);
        DrawSetPen(COLOR_BG); DrawRectangle(0,0,GetWidth()-1,GetHeight()-1);
        const Int32 offsetX=_sample ? Max(0,(GetWidth()-_width)/2) : 0;
        for (Int32 i=0;i<static_cast<Int32>(_tiles.size());++i)
            if (BaseBitmap* tile=_tiles[i])
            {
                const ButtonRect& r=_rects[i];
                DrawBitmap(tile,static_cast<Int32>(r.x)+offsetX,static_cast<Int32>(r.y),tile->GetBw(),tile->GetBh(),
                    0,0,tile->GetBw(),tile->GetBh(),BMP_NORMAL | BMP_ALLOWALPHA);
            }
    }
};
class MenuPreviewDialog : public AsyncDialog
{
    Settings _settings;
    Slot _menu;
    MenuPreviewArea _area;
public:
    MenuPreviewDialog(const Settings& settings,const Slot& menu) : _settings(settings),_menu(menu) { DialogLanguage(settings.language); ReadOnlyWindow(); }
    Bool CreateLayout() override
    {
        SetTitle(Text("二级菜单预览 · ","Submenu Preview · ",_settings.language)+SlotName(_menu,_settings.language));
        GroupBegin(70,BFH_SCALEFIT | BFV_SCALEFIT,1,0,String(),0); GroupBorderSpace(8,8,8,8);
        AddStaticText(0,BFH_LEFT,0,0,Text("预览当前草稿；不会执行命令。","Preview of the current draft. Commands are not executed.",_settings.language),0);
        ScrollGroupBegin(71,BFH_SCALEFIT | BFV_SCALEFIT,SCROLLGROUP_VERT | SCROLLGROUP_HORIZ);
        _area.Submenu(_settings,_menu);
        AddUserArea(72,BFH_SCALEFIT | BFV_TOP); AttachUserArea(_area,72); GroupEnd();
        AddButton(IDC_CANCEL,BFH_LEFT,120,0,Text("关闭预览","Close Preview",_settings.language)); GroupEnd(); return true;
    }
    Bool Command(Int32 id,const BaseContainer&) override { if (id==IDC_CANCEL) Finish(false); return true; }
};
}
#endif
