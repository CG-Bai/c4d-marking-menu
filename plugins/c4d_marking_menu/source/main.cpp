#include "sdk_compat.h"
#include "c4d_resource.h"
#include "c4d_scenehookdata.h"
#include "c4d_messagedata.h"
#include "gesture_math.h"
#include "settings_model.h"
#include "settings_dialog.h"
#include "menu_graphics.h"
#include "submenu_layout.h"
#include "native_overlay.h"
#include <array>
using namespace cinema;
namespace marking
{
// Local development IDs. Replace before distribution. RMB dispatch needs
// interaction priority >= 2000 in some C4D tools (Maxon forum topic 14149).
constexpr Int32 kPreviewMessage=1000005,kEndPreviewMessage=1000006;
struct PreviewRequest { const Settings* settings; Int32 profile,parent,mode; };
struct PendingCommand { Int32 action=0,subId=0; BaseDocument* document=nullptr; };
Settings* g_settings=nullptr;
InputStatus* g_inputStatus=nullptr;
ButtonFunctionClipboard<Slot>* g_buttonClipboard=nullptr;
PendingCommand g_pending;
Bool g_previewActive=false;
UInt32 g_previewEnd=0;
BaseDocument* g_previewDocument=nullptr;
void InputResult(const Char* zh,const Char* en)
{
    if (g_inputStatus) { g_inputStatus->resultZh=String(zh); g_inputStatus->resultEn=String(en); }
}
void ActionResult(Int32 action)
{
    if (!g_inputStatus) return;
    g_inputStatus->resultZh=String("已执行：")+ActionName(action,1);
    g_inputStatus->resultEn=String("Executed: ")+ActionName(action,2);
}
class Dispatcher : public MessageData
{
public:
    Int32 GetTimer() override { return 50; }
    Bool CoreMessage(Int32 id,const BaseContainer&) override
    {
        if (id==MSG_TIMER && g_previewActive)
        {
            BaseContainer keyboard;
            const Bool escape=GetInputState(BFM_INPUT_KEYBOARD,KEY_ESC,keyboard) && keyboard.GetInt32(BFM_INPUT_VALUE)!=0;
            if (escape || !HostInForeground() || GetActiveDocument()!=g_previewDocument || static_cast<Int32>(static_cast<UInt32>(GeGetTimer())-g_previewEnd)>=0) StopPreview();
        }
        if (id!=kDispatcherId || !g_pending.action) return true;
        const PendingCommand pending=g_pending; g_pending=PendingCommand();
        BaseDocument* doc=GetActiveDocument();
        if (!doc || doc!=pending.document) return true;
        StopAllThreads();
        switch (pending.action)
        {
            case kPoints: doc->SetMode(Mpoints); break;
            case kEdges: doc->SetMode(Medges); break;
            case kPolygons: doc->SetMode(Mpolygons); break;
            case kModel: doc->SetMode(Mmodel); break;
            case kObject: doc->SetMode(Mobject); break;
            default:
                if (pending.action<=0 || !IsCommandEnabled(pending.action)) { InputResult("当前功能不可用","Command unavailable"); return true; }
                CallCommand(pending.action,pending.subId); break;
        }
        EventAdd(); ActionResult(pending.action); return true;
    }
};
class MarkingSceneHook : public SceneHookData
{
    Bool _visible=false,_preview=false;
    BaseDraw* _view=nullptr;
    Float _cx=0,_cy=0,_dx=0,_dy=0;
    Int32 _radius=100,_deadZone=24,_profile=0;
    Settings _settings;
    MenuSelection _hit;
    std::vector<RootTarget> _targets;
    ButtonRect _rootBounds{};
    PopupLayout _popup;
    std::vector<std::array<BaseBitmap*,2>> _childTiles;
    std::vector<Bool> _childAvailable;
    BaseBitmap* _popupPlate=nullptr,*_popupTitle=nullptr;
    std::vector<Slot> _slots;
    std::vector<Bool> _available;
    std::vector<std::array<BaseBitmap*,2>> _tiles;
    std::vector<ButtonRect> _extras;
    BaseBitmap* _center[2]={},*_footer[2]={};
    Float _footerY=0;
    NativeOverlay _overlay;
    ButtonRect _work{};
    ButtonRect _viewScreen{};
    ButtonRect _fullBounds{};
    ScreenPlacement _placement;
    double _originX=0,_originY=0;
    Bool _displayFailed=false;
    Bool _popupNeedsMotion=false;
    double _popupOriginX=0,_popupOriginY=0;
    Bool ConfigureScreen(BaseDraw* view,double x,double y)
    {
        _originX=x; _originY=y; _displayFailed=false;
        if (!ViewportScreenRect(view,_viewScreen)) return false;
        return _overlay.Configure(x,y,_work);
    }
    void ReadPointer()
    {
        double x=0,y=0;
        if (ScreenPointer(x,y)) { _dx=(x-_placement.x)/_placement.scale; _dy=(y-_placement.y)/_placement.scale; }
    }
    Bool Unavailable() const
    {
        return (_hit.child>=0 && _hit.child<static_cast<Int32>(_childAvailable.size()) && !_childAvailable[_hit.child]) ||
            (_hit.root>=0 && _hit.root<static_cast<Int32>(_available.size()) && !_available[_hit.root]);
    }
    void PaintOverlay()
    {
        if (!_visible) { _overlay.Hide(); return; }
        ButtonRect allBounds=_fullBounds;
        if (_hit.open>=0) allBounds=UnionBounds(allBounds,_popup.bounds);
        if (!_overlay.Begin(allBounds,_placement)) { _displayFailed=true; return; }
        for (Int32 i=0;i<static_cast<Int32>(_tiles.size());++i)
        {
            const auto& rect=_targets[i].rect;
            const Bool selected=(i==_hit.root || i==_hit.open) && _available[i];
            _overlay.Tile(_tiles[i][selected ? 1 : 0],rect.x+rect.width/2,rect.y+rect.height/2);
        }
        _overlay.Tile(_center[_hit.root<0 ? 1 : 0],0,0);
        _overlay.Tile(_footer[Unavailable() ? 1 : 0],0,_footerY);
        if (_hit.open>=0)
        {
            const auto& bounds=_popup.bounds;
            _overlay.Tile(_popupPlate,bounds.x+bounds.width/2,bounds.y+bounds.height/2,bounds.width,bounds.height);
            _overlay.Tile(_popupTitle,bounds.x+bounds.width/2,bounds.y+8*_popup.scale+(_popupTitle ? _popupTitle->GetBh()/2.0 : 14));
            for (Int32 i=0;i<static_cast<Int32>(_childTiles.size()) && i<static_cast<Int32>(_popup.buttons.size());++i)
            {
                const auto& r=_popup.buttons[i];
                _overlay.Tile(_childTiles[i][i==_hit.child && _childAvailable[i] ? 1 : 0],r.x+r.width/2,r.y+r.height/2,r.width,r.height);
            }
        }
        if (!_overlay.Present()) _displayFailed=true;
    }
    Vector Accent() const
    {
        return _profile==1 ? Vector(0.82,0.45,0.17) :
            (_profile==2 ? Vector(0.25,0.67,0.43) : Vector(0.20,0.55,0.85));
    }
    void Redraw(BaseDraw* bd)
    {
        (void)bd; PaintOverlay();
    }
    void ClearPopup()
    {
        _overlay.ClearCache();
        _popupNeedsMotion=false;
        for (auto& pair:_childTiles) for (auto& tile:pair) BaseBitmap::Free(tile);
        _childTiles.clear(); _childAvailable.clear(); _popup=PopupLayout();
        BaseBitmap::Free(_popupPlate); BaseBitmap::Free(_popupTitle);
    }
    void ClearTiles()
    {
        _overlay.Hide(); _overlay.ClearCache();
        for (auto& pair:_tiles) for (auto& tile:pair) BaseBitmap::Free(tile);
        _tiles.clear(); _extras.clear(); _targets.clear(); ClearPopup();
        for (auto& tile:_center) BaseBitmap::Free(tile);
        for (auto& tile:_footer) BaseBitmap::Free(tile);
    }
    void Prepare(const Settings& settings,Int32 profile,Int32 mode)
    {
        ClearTiles(); _profile=profile; _deadZone=settings.deadZone; _settings=settings; _hit=MenuSelection();
        const Profile& menu=ModeMenu(settings,mode,profile);
        _slots.assign(menu.slots,menu.slots+8); _slots.insert(_slots.end(),menu.extras.begin(),menu.extras.end());
        _available.clear(); _tiles.resize(_slots.size());
        AutoAlloc<GeClipMap> measure;
        if (!measure || measure->Init(1,1,32)!=IMAGERESULT::OK) return;
        measure->BeginDraw();
        std::vector<MenuOffset> sizes=SlotButtonSizes(*measure,_slots,settings,true);
        UniformButtonSizes(sizes,8);
        const Vector accent=Accent();
        Int32 maxWidth=44,maxHeight=24;
        for (Int32 i=0;i<static_cast<Int32>(_slots.size());++i)
        {
            const Slot& slot=_slots[i];
            const Bool available=IsSubmenu(slot.action) || (slot.action>=kObject && slot.action<0) || (slot.action>0 && IsCommandEnabled(slot.action));
            _available.push_back(available);
            const String name=SlotName(slot,settings.language)+(IsSubmenu(slot.action) ? String("  ▸") : String());
            const ButtonStyle& style=slot.overrideStyle ? slot.style : settings.style;
            AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(slot.action)) : nullptr);
            const Int32 width=sizes[i].x,height=sizes[i].y;
            if (i<8) { maxWidth=Max(maxWidth,width); maxHeight=Max(maxHeight,height); }
            const Vector highlight=style.profileAccent ? accent : style.highlight;
            _tiles[i][0]=LabelTile(name,width,height,style.background,style.border,
                available ? style.foreground : style.foreground*0.45,settings.transparency,style,false,icon,available);
            if (available) _tiles[i][1]=LabelTile(name,width,height,highlight*0.65,highlight,style.foreground,
                settings.transparency,style,false,icon,true);
        }
        _radius=MenuRadius(settings.radius,_deadZone,maxWidth,maxHeight);
        Float listTop=_radius+maxHeight/2+kTileGap;
        std::vector<MenuOffset> lowerSizes(sizes.begin()+8,sizes.end());
        // Leave space for the radial controls above and the hint below.
        _extras=LowerButtonsOnScreen(lowerSizes,listTop,_work.height-16-(_radius+maxHeight/2)-listTop-44);
        double minX=0,minY=0,maxX=0,maxY=0;
        for (Int32 i=0;i<static_cast<Int32>(_slots.size());++i)
        {
            const Int32 w=_tiles[i][0] ? _tiles[i][0]->GetBw() : maxWidth;
            const Int32 h=_tiles[i][0] ? _tiles[i][0]->GetBh() : maxHeight;
            const MenuOffset pos=MenuPosition(i<8 ? i : 4,_radius);
            const ButtonRect rect=i<8 ? ButtonRect{pos.x-w/2.0,pos.y-h/2.0,static_cast<double>(w),static_cast<double>(h)} : _extras[i-8];
            _targets.push_back({rect,static_cast<bool>(IsSubmenu(_slots[i].action))});
            minX=std::min(minX,rect.x); minY=std::min(minY,rect.y);
            maxX=std::max(maxX,rect.x+rect.width); maxY=std::max(maxY,rect.y+rect.height);
        }
        _rootBounds={minX,minY,maxX-minX,maxY-minY};
        AutoAlloc<BaseBitmap> cancelIcon; cancelIcon.Assign(settings.style.icons ? NativeIcon(RESOURCEIMAGE_CLOSERRELEASED) : nullptr);
        const String cancel=cancelIcon ? String() : (_deadZone<24 ? "×"_s : Text("取消","Cancel",settings.language));
        const Vector centerAccent=settings.style.profileAccent ? accent : settings.style.highlight;
        for (Int32 i=0;i<2;++i)
            _center[i]=LabelTile(cancel,_deadZone*2,_deadZone*2,settings.style.background,
                i ? centerAccent : settings.style.border,settings.style.foreground,settings.transparency,settings.style,true,cancelIcon);
        const String hint[2]={_preview ? Text("预览 3 秒 · Esc / 点击关闭","Preview: 3s · Esc / Click to Close",settings.language) :
                Text("松开执行 · Esc 取消","Release to Run · Esc to Cancel",settings.language),
            Text("当前状态不可用","Command Unavailable",settings.language)};
        ButtonStyle hintStyle=settings.style; hintStyle.fontSize=13; hintStyle.autoWidth=true; hintStyle.icons=false;
        for (Int32 i=0;i<2;++i)
        {
            const Int32 width=LabelWidth(*measure,hint[i],hintStyle,false);
            _footer[i]=LabelTile(hint[i],width,28,hintStyle.background,hintStyle.border,hintStyle.foreground,settings.transparency,hintStyle);
        }
        measure->EndDraw();
        double listBottom=listTop;
        for (const auto& r:_extras) listBottom=std::max(listBottom,r.y+r.height);
        _footerY=listBottom+kTileGap+14;
        _fullBounds=UnionBounds(_rootBounds,{-static_cast<double>(_deadZone),-static_cast<double>(_deadZone),_deadZone*2.0,_deadZone*2.0});
        for (const auto* footer:_footer) if (footer)
            _fullBounds=UnionBounds(_fullBounds,{-footer->GetBw()/2.0,_footerY-14.0,static_cast<double>(footer->GetBw()),28});
        _placement=PlaceOnScreen(_originX,_originY,_fullBounds,_work);
    }
    void OpenPopup(Int32 parent)
    {
        ClearPopup();
        if (parent<0 || parent>=static_cast<Int32>(_slots.size()) || !_view) return;
        const Slot& menu=_slots[parent];
        AutoAlloc<GeClipMap> measure;
        if (!measure || measure->Init(1,1,32)!=IMAGERESULT::OK) return;
        measure->BeginDraw();
        std::vector<MenuOffset> sizes=SlotButtonSizes(*measure,menu.children,_settings);
        UniformButtonSizes(sizes);
        _childTiles.resize(menu.children.size());
        for (Int32 i=0;i<static_cast<Int32>(menu.children.size());++i)
        {
            const Slot& child=menu.children[i];
            const Bool enabled=(child.action>=kObject && child.action<0) || (child.action>0 && IsCommandEnabled(child.action));
            _childAvailable.push_back(enabled);
            const ButtonStyle& style=child.overrideStyle ? child.style : _settings.style;
            AutoAlloc<BaseBitmap> icon; icon.Assign(style.icons ? NativeIcon(CommandIconId(child.action)) : nullptr);
            const String name=SlotName(child,_settings.language);
            const Int32 width=sizes[i].x,height=sizes[i].y;
            const Vector highlight=style.profileAccent ? Accent() : style.highlight;
            _childTiles[i][0]=LabelTile(name,width,height,style.background,style.border,
                enabled ? style.foreground : style.foreground*0.45,_settings.transparency,style,false,icon,enabled);
            if (enabled) _childTiles[i][1]=LabelTile(name,width,height,highlight*0.65,highlight,
                style.foreground,_settings.transparency,style,false,icon,true);
        }
        ApplyTextFont(*measure,_settings.style.fontSize);
        const Int32 titleHeight=Max(28,measure->GetTextHeight()+8);
        measure->EndDraw();
        const ButtonRect view=ScreenToMenu(_work,_placement);
        _popup=SubmenuLayout(sizes,menu.columns,_targets[parent].rect,_rootBounds,view,titleHeight+8,true);
        ButtonStyle plate=_settings.style; plate.corner=Max(7,plate.corner);
        _popupPlate=LabelTile(String(),static_cast<Int32>(_popup.bounds.width),static_cast<Int32>(_popup.bounds.height),
            plate.background,plate.border,plate.foreground,_settings.transparency,plate);
        String title=SlotName(menu,_settings.language);
        if (menu.children.empty()) title+=Text(" · 无子项"," · Empty",_settings.language);
        ButtonStyle titleStyle=plate;
        titleStyle.fontSize=Max(6,static_cast<Int32>(std::lround(plate.fontSize*_popup.scale)));
        titleStyle.padding=Max(1,static_cast<Int32>(std::lround(plate.padding*_popup.scale)));
        _popupTitle=LabelTile(title,Max(1,static_cast<Int32>(_popup.bounds.width-16*_popup.scale)),
            Max(1,static_cast<Int32>(std::lround(titleHeight*_popup.scale))),plate.background,plate.border,
            plate.foreground,_settings.transparency,titleStyle);
    }
    Bool UpdateSelection(Float x,Float y)
    {
        const MenuSelection before=_hit;
        const double screenX=_placement.x+x*_placement.scale,screenY=_placement.y+y*_placement.scale;
        const Bool sectors=!PlacementMoved(_originX,_originY,_placement) && _viewScreen.Contains(screenX,screenY);
        _hit=SelectMenu(x,y,_deadZone,_targets,_hit.open,_popup,sectors);
        if (before.open!=_hit.open)
        {
            if (_hit.open>=0)
            {
                OpenPopup(_hit.open); _popupNeedsMotion=true; _popupOriginX=x; _popupOriginY=y;
            }
            else ClearPopup();
        }
        // A palette may have to overlap its parent on a small screen. Merely
        // revealing a child under a stationary pointer must not execute it.
        if (_popupNeedsMotion)
        {
            if (CrossedThreshold(x-_popupOriginX,y-_popupOriginY,4)) _popupNeedsMotion=false;
            else _hit.child=-1;
        }
        return before.root!=_hit.root || before.child!=_hit.child || before.open!=_hit.open;
    }
    const Slot* SelectedCommand() const
    {
        if (_hit.root<0 || _hit.root>=static_cast<Int32>(_slots.size())) return nullptr;
        const Slot& parent=_slots[_hit.root];
        if (IsSubmenu(parent.action))
        {
            if (_hit.open!=_hit.root || _hit.child<0 || _hit.child>=static_cast<Int32>(parent.children.size()) ||
                _hit.child>=static_cast<Int32>(_childAvailable.size()) || !_childAvailable[_hit.child]) return nullptr;
            return &parent.children[_hit.child];
        }
        return _hit.root<static_cast<Int32>(_available.size()) && _available[_hit.root] ? &parent : nullptr;
    }
public:
    static NodeData* Alloc() { return NewObjClear(MarkingSceneHook); }
    ~MarkingSceneHook() override { _visible=false; ClearTiles(); }
    Bool Message(GeListNode* node,Int32 type,void* data) override
    {
        if (type==kPreviewMessage && data)
        {
            const PreviewRequest& request=*static_cast<PreviewRequest*>(data);
            BaseDocument* doc=node->GetDocument();
            if (!doc || !request.settings) return false;
            _view=doc->GetActiveBaseDraw(); if (!_view) return false;
            ButtonRect screenView{};
            if (!ViewportScreenRect(_view,screenView) ||
                !ConfigureScreen(_view,screenView.x+screenView.width*0.30,screenView.y+screenView.height*0.33)) return false;
            _preview=true; Prepare(*request.settings,request.profile,request.mode);
            Int32 left=0,top=0,right=0,bottom=0; _view->GetFrame(&left,&top,&right,&bottom);
            _cx=std::round(left+(right-left)*0.30); _cy=std::round(top+(bottom-top)*0.33);
            _dx=_dy=0; _hit=MenuSelection(); _visible=_preview=true;
            Int32 parent=request.parent;
            if (parent<0) for (Int32 i=0;i<static_cast<Int32>(_slots.size());++i)
                if (IsSubmenu(_slots[i].action)) { parent=i; break; }
            if (parent>=0 && parent<static_cast<Int32>(_slots.size()) && IsSubmenu(_slots[parent].action))
            { _hit={parent,-1,parent}; OpenPopup(parent); }
            g_previewEnd=static_cast<UInt32>(GeGetTimer())+3000; g_previewActive=true; g_previewDocument=doc;
            Redraw(_view); return true;
        }
        if (type==kEndPreviewMessage)
        {
            if (_preview)
            {
                _preview=_visible=false;
                if (_view) Redraw(_view);
                _view=nullptr;
            }
            return true;
        }
        return SceneHookData::Message(node,type,data);
    }
    Bool MouseInput(BaseSceneHook* node,BaseDocument* doc,BaseDraw* bd,EditorWindow* win,const BaseContainer& msg) override
    {
        const auto fallback=[&]() { return SceneHookData::MouseInput(node,doc,bd,win,msg); };
        const Int32 channel=msg.GetInt32(BFM_INPUT_CHANNEL);
        if (_preview && (channel==BFM_INPUT_MOUSELEFT || channel==BFM_INPUT_MOUSERIGHT || channel==BFM_INPUT_MOUSEMIDDLE)) StopPreview();
        if (msg.GetInt32(BFM_INPUT_CHANNEL)!=BFM_INPUT_MOUSERIGHT) return fallback();
        if (g_inputStatus) ++g_inputStatus->rightClicks;
        if (!g_settings || !g_settings->enabled || !doc || !bd || !win || !g_inputStatus)
        { InputResult("菜单未启用","Menu disabled"); return fallback(); }
        Int32 qualifiers=msg.GetInt32(BFM_INPUT_QUALIFIER); BaseContainer keyboard;
        if (GetInputState(BFM_INPUT_KEYBOARD,QCTRL,keyboard)) qualifiers=keyboard.GetInt32(BFM_INPUT_QUALIFIER);
        if ((qualifiers & QALT) || ((qualifiers & QCTRL) && (qualifiers & QSHIFT)))
        { InputResult("导航组合键：保留原行为","Navigation combination: Native behavior"); return fallback(); }
        const Int32 profile=qualifiers & QCTRL ? 1 : (qualifiers & QSHIFT ? 2 : 0);
        const Int32 mode=DocumentMode(doc);
        if (!ModeMenu(*g_settings,mode,profile).enabled) { InputResult("当前这套菜单未启用","This menu is disabled"); return fallback(); }
        InputResult("已捕获右键","RMB captured");
        const Settings settings=*g_settings; StopPreview(); StopAllThreads();
        double screenX=0,screenY=0;
        if (!ScreenPointer(screenX,screenY) || !ConfigureScreen(bd,screenX,screenY))
        { InputResult("浮层不可用：保留原生菜单","Overlay unavailable: Native menu"); return fallback(); }
        _preview=false; Prepare(settings,profile,mode);
        g_previewActive=false;
        _cx=std::round(msg.GetFloat(BFM_INPUT_X)); _cy=std::round(msg.GetFloat(BFM_INPUT_Y));
        _dx=_dy=0; _hit=MenuSelection(); _view=bd; _visible=settings.delay==0;
        Bool crossed=false,cancelled=false; Float dx=0,dy=0,gestureX=0,gestureY=0; BaseContainer channels;
        const UInt32 start=static_cast<UInt32>(GeGetTimer());
        win->MouseDragStart(KEY_MRIGHT,_cx,_cy,MOUSEDRAGFLAGS::DONTHIDEMOUSE | MOUSEDRAGFLAGS::NOMOVE);
        if (_visible) Redraw(bd);
        while (win->MouseDrag(&dx,&dy,&channels)==MOUSEDRAGRESULT::CONTINUE)
        {
            gestureX+=dx; gestureY+=dy; ReadPointer();
            if (CrossedThreshold(gestureX,gestureY,10)) crossed=true;
            if (!HostInForeground() || _displayFailed) { cancelled=true; break; }
            const Bool show=crossed || static_cast<UInt32>(GeGetTimer())-start>=static_cast<UInt32>(settings.delay);
            const Bool changed=crossed ? UpdateSelection(_dx,_dy) : false;
            if (show && (!_visible || changed || dx!=0 || dy!=0)) { _visible=true; Redraw(bd); }
            if (dx==0 && dy==0) GeSleep(8);
        }
        const MOUSEDRAGRESULT result=win->MouseDragEnd();
        ReadPointer(); if (crossed && !cancelled) UpdateSelection(_dx,_dy);
        const Bool shown=_visible; _visible=false; _view=nullptr; _overlay.Hide();
        if (shown) Redraw(bd);
        if (cancelled || _displayFailed || result!=MOUSEDRAGRESULT::FINISHED) { InputResult("已取消","Cancelled"); return true; }
        if (!crossed)
        {
            const Bool native=profile==0 && settings.keepClick;
            if (native) InputResult("短按：打开原生菜单","Short click: Native menu"); else InputResult("中心取消","Cancelled at center");
            return native ? fallback() : true;
        }
        const Slot* command=SelectedCommand();
        if (!command)
        {
            const Bool unavailable=(_hit.child>=0 && _hit.child<static_cast<Int32>(_childAvailable.size()) && !_childAvailable[_hit.child]) ||
                (_hit.root>=0 && _hit.root<static_cast<Int32>(_available.size()) && !_available[_hit.root]);
            if (unavailable) InputResult("当前功能不可用","Command unavailable"); else InputResult("已取消","Cancelled");
            return true;
        }
        g_pending.action=command->action; g_pending.subId=command->subId; g_pending.document=doc;
        SpecialEventAdd(kDispatcherId); return true;
    }

};
void StopPreview()
{
    g_previewActive=false; g_previewDocument=nullptr;
    // Clear the original document as well if the user changed document tabs.
    for (BaseDocument* doc=GetFirstDocument();doc;doc=doc->GetNext())
        if (BaseSceneHook* hook=doc->FindSceneHook(kSceneHookId)) hook->Message(kEndPreviewMessage);
}
void ShowPreview(const Settings& settings,Int32 profile,Int32 parent,Int32 mode)
{
    BaseDocument* doc=GetActiveDocument(); if (!doc) return;
    BaseSceneHook* hook=doc->FindSceneHook(kSceneHookId); if (!hook) return;
    StopPreview();
    // Preview the same normalized data that would be read after saving.
    BaseContainer encoded; Encode(settings,encoded); Settings normalized; Decode(encoded,normalized);
    PreviewRequest request{&normalized,ClampValue(profile,0,2),parent,ClampValue(mode,0,kModeCount-1)}; hook->Message(kPreviewMessage,&request);
}
Bool Register()
{
    g_settings=NewObjClear(Settings); g_inputStatus=NewObjClear(InputStatus);
    g_buttonClipboard=NewObjClear(ButtonFunctionClipboard<Slot>);
    if (!g_settings || !g_inputStatus || !g_buttonClipboard) return false;
    DetectHostLanguage(); Defaults(*g_settings);
    if (const BaseContainer* stored=GetWorldPluginData(kSettingsId)) Decode(*stored,*g_settings);
    if (!RegisterMessagePlugin(kDispatcherId,"Marking Menu Dispatcher"_s,0,NewObjClear(Dispatcher))) return false;
    if (!RegisterSceneHookPlugin(kSceneHookId,"C4D Marking Menu"_s,0,MarkingSceneHook::Alloc,kInteractionPriority,0)) return false;
    if (!RegisterCommandPlugin(kSettingsId,Text("右键滑动菜单 · 设置","Marking Menu · Settings",g_settings->language),0,nullptr,
        Text("配置右键快捷菜单","Configure viewport marking menus",g_settings->language),NewObjClear(SettingsCommand))) return false;
    GePrint(String("[C4D Marking Menu] v0.14.1 loaded (SDK ")+String::IntToString(API_VERSION)+String(" / Windows).")); return true;
}
}
Bool MARKING_CINEMA_SCOPE PluginStart() { return marking::Register(); }
void MARKING_CINEMA_SCOPE PluginEnd()
{
    marking::g_pending=marking::PendingCommand(); DeleteObj(marking::g_settings); DeleteObj(marking::g_inputStatus);
    DeleteObj(marking::g_buttonClipboard);
}
Bool MARKING_CINEMA_SCOPE PluginMessage(Int32 id,void*)
{
    if (id==C4DPL_INIT_SYS) return g_resource.Init();
    return false;
}
