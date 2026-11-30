#ifndef MARKING_STYLE_DIALOG_H
#define MARKING_STYLE_DIALOG_H
#include "settings_model.h"
#include "menu_preview_dialog.h"
#include "async_dialog.h"

namespace marking
{
enum StyleGadget { S_INHERIT=300,S_AUTO,S_ICONS,S_ICON_FOLLOW,S_THEME,S_WIDTH,S_HEIGHT,S_FONT,S_ICON_SIZE,S_PADDING,S_CORNER,
    S_BACKGROUND,S_FOREGROUND,S_BORDER,S_HIGHLIGHT,S_RESET,S_SAMPLE };

class ButtonStyleDialog : public AsyncDialog
{
    ButtonStyle _value,_base;
    Bool _single=false,_inherit=false;
    Int32 _language=0;
    String _title;
    MenuPreviewArea _sample;
    String T(const Char* zh,const Char* en) const { return Text(zh,en,_language); }
    void Refresh()
    {
        if (_single) GetBool(S_INHERIT,_inherit);
        Bool automatic=true,icons=true,theme=true;
        GetBool(S_AUTO,automatic); GetBool(S_ICONS,icons); GetBool(S_THEME,theme);
        for (Int32 id=S_AUTO;id<=S_HIGHLIGHT;++id) Enable(id,!_inherit);
        Enable(S_WIDTH,!_inherit && !automatic); Enable(S_ICON_SIZE,!_inherit && icons);
        Enable(S_ICON_FOLLOW,!_inherit && icons);
        Enable(S_HIGHLIGHT,!_inherit && !theme);
    }
    void Read(Int32 changed=0)
    {
        const Int32 oldIcon=EffectiveIconSize(_value);
        Bool follow=_value.iconsFollowFont;
        GetBool(S_ICON_FOLLOW,follow);
        GetBool(S_AUTO,_value.autoWidth); GetBool(S_ICONS,_value.icons); GetBool(S_THEME,_value.profileAccent);
        GetInt32(S_WIDTH,_value.width); GetInt32(S_HEIGHT,_value.height); GetInt32(S_FONT,_value.fontSize);
        if (changed==S_ICON_SIZE)
        {
            GetInt32(S_ICON_SIZE,_value.iconSize);
            _value.iconReferenceFont=_value.fontSize;
        }
        else if (follow!=_value.iconsFollowFont)
        {
            _value.iconSize=oldIcon; _value.iconReferenceFont=_value.fontSize;
        }
        _value.iconsFollowFont=follow;
        GetInt32(S_PADDING,_value.padding); GetInt32(S_CORNER,_value.corner);
        Float brightness=1;
        GetColorField(S_BACKGROUND,_value.background,brightness); _value.background=UiColor(_value.background*brightness);
        GetColorField(S_FOREGROUND,_value.foreground,brightness); _value.foreground=UiColor(_value.foreground*brightness);
        GetColorField(S_BORDER,_value.border,brightness); _value.border=UiColor(_value.border*brightness);
        GetColorField(S_HIGHLIGHT,_value.highlight,brightness); _value.highlight=UiColor(_value.highlight*brightness);
        _value=DecodeStyle(EncodeStyle(_value));
        SetInt32(S_ICON_SIZE,EffectiveIconSize(_value),12,64);
    }
    void Preview()
    {
        _sample.Button(_inherit ? _base : _value,_language);
        LayoutChanged(S_SAMPLE); _sample.Redraw();
    }
public:
    ButtonStyleDialog(const ButtonStyle& value,const ButtonStyle& base,Bool single,Bool inherit,Int32 language,const String& title)
        : _value(value),_base(base),_single(single),_inherit(inherit),_language(language),_title(title) { DialogLanguage(language); }
    const ButtonStyle& Value() const { return _value; }
    Bool Custom() const { return !_inherit; }
    Bool CreateLayout() override
    {
        SetTitle(_title);
        ScrollGroupBegin(29,BFH_SCALEFIT | BFV_SCALEFIT,SCROLLGROUP_VERT | SCROLLGROUP_HORIZ);
        GroupBegin(30,BFH_SCALEFIT | BFV_TOP,1,0,String(),0); GroupBorderSpace(12,12,12,12); GroupSpace(8,8);
        if (_single) AddCheckbox(S_INHERIT,BFH_LEFT,0,0,T("继承统一样式","Inherit Default Style"));
        AddCheckbox(S_AUTO,BFH_LEFT,0,0,T("宽度随名称自动调整","Fit Width to Name"));
        AddCheckbox(S_ICONS,BFH_LEFT,0,0,T("显示 C4D 内置图标","Show Cinema 4D Icons"));
        AddCheckbox(S_ICON_FOLLOW,BFH_LEFT,0,0,T("图标大小跟随文字大小","Scale Icons with Font Size"));
        GroupBegin(31,BFH_SCALEFIT | BFV_TOP,4,0,String(),0);
        const Int32 ids[]={S_WIDTH,S_HEIGHT,S_FONT,S_ICON_SIZE,S_PADDING,S_CORNER};
        const String labels[]={T("固定宽度 (px)","Fixed Width (px)"),T("按钮高度 (px)","Button Height (px)"),
            T("文字大小","Font Size"),T("图标大小 (px)","Icon Size (px)"),T("左右留白 (px)","Side Padding (px)"),T("圆角半径 (px)","Corner Radius (px)")};
        for (Int32 i=0;i<6;++i) { AddStaticText(0,BFH_LEFT,0,0,labels[i],0); AddEditNumberArrows(ids[i],BFH_LEFT,70); }
        GroupEnd(); AddSeparatorH(0);
        GroupBegin(32,BFH_SCALEFIT | BFV_TOP,2,0,String(),0);
        const Int32 colors[]={S_BACKGROUND,S_FOREGROUND,S_BORDER,S_HIGHLIGHT};
        const String names[]={T("背景颜色","Background Color"),T("文字颜色","Text Color"),T("描边颜色","Border Color"),T("高亮颜色","Highlight Color")};
        const Int32 colorFlags=DR_COLORFIELD_NO_BRIGHTNESS
#if API_VERSION >= 2024900
            | DR_COLORFIELD_AS_UI_COLOR
#endif
            ;
        for (Int32 i=0;i<4;++i) { AddStaticText(0,BFH_LEFT,0,0,names[i],0); AddColorField(colors[i],BFH_SCALEFIT,180,18,colorFlags); }
        GroupEnd();
        AddCheckbox(S_THEME,BFH_LEFT,0,0,T("高亮跟随菜单主题色","Use Menu Accent for Highlight"));
        AddUserArea(S_SAMPLE,BFH_SCALEFIT,340,112); AttachUserArea(_sample,S_SAMPLE);
        AddStaticText(0,BFH_LEFT,0,0,T("高度会至少容纳文字和图标；圆角不会超过按钮高度的一半。","Height accommodates text and icons. Corners are limited to half the button height."),0);
        GroupEnd(); GroupEnd();
        GroupBegin(33,BFH_SCALEFIT | BFV_BOTTOM,3,1,String(),0); GroupBorderSpace(12,8,12,12);
        AddButton(S_RESET,BFH_LEFT,100,0,T("恢复默认","Reset Style"));
        AddButton(IDC_OK,BFH_LEFT,100,0,T("确定","OK")); AddButton(IDC_CANCEL,BFH_LEFT,100,0,T("取消","Cancel"));
        GroupEnd(); return true;
    }
    Bool InitValues() override
    {
        if (_single) SetBool(S_INHERIT,_inherit);
        SetBool(S_AUTO,_value.autoWidth); SetBool(S_ICONS,_value.icons); SetBool(S_THEME,_value.profileAccent);
        SetBool(S_ICON_FOLLOW,_value.iconsFollowFont);
        SetInt32(S_WIDTH,_value.width,44,480); SetInt32(S_HEIGHT,_value.height,24,96);
        SetInt32(S_FONT,_value.fontSize,10,28); SetInt32(S_ICON_SIZE,EffectiveIconSize(_value),12,64);
        SetInt32(S_PADDING,_value.padding,6,32); SetInt32(S_CORNER,_value.corner,0,48);
        SetColorField(S_BACKGROUND,_value.background,1,1,DR_COLORFIELD_NO_BRIGHTNESS);
        SetColorField(S_FOREGROUND,_value.foreground,1,1,DR_COLORFIELD_NO_BRIGHTNESS);
        SetColorField(S_BORDER,_value.border,1,1,DR_COLORFIELD_NO_BRIGHTNESS);
        SetColorField(S_HIGHLIGHT,_value.highlight,1,1,DR_COLORFIELD_NO_BRIGHTNESS);
        Refresh(); Preview(); return true;
    }
    Bool Command(Int32 id,const BaseContainer&) override
    {
        if (id==IDC_OK) { Read(); Finish(true); }
        else if (id==IDC_CANCEL) Finish(false);
        else if (id==S_RESET) { _value=_single ? _base : ButtonStyle(); _inherit=_single; InitValues(); }
        else if (id>=S_INHERIT && id<=S_HIGHLIGHT) { Refresh(); Read(id); Preview(); }
        return true;
    }
};
}
#endif
