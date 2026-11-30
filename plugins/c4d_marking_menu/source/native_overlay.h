#ifndef MARKING_NATIVE_OVERLAY_H
#define MARKING_NATIVE_OVERLAY_H
#include "sdk_compat.h"
#include "screen_layout.h"
#include "overlay_pixels.h"
#include <unordered_map>
#include <cstring>
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#pragma comment(lib,"user32.lib")
#pragma comment(lib,"gdi32.lib")

namespace marking
{
using namespace cinema;
inline bool HostInForeground()
{
    DWORD process=0; GetWindowThreadProcessId(GetForegroundWindow(),&process);
    return process==GetCurrentProcessId();
}
inline bool ScreenPointer(double& x,double& y)
{ POINT p{}; if (!GetCursorPos(&p)) return false; x=p.x; y=p.y; return true; }
inline bool ViewportScreenRect(BaseDraw* view,ButtonRect& rect)
{
#if API_VERSION >= 2024900
    Float left=0,top=0,right=0,bottom=0,scale=1;
    if (view->GetFrameScreen(&left,&top,&right,&bottom,&scale)!=1) return false;
#else
    Int32 left=0,top=0,right=0,bottom=0;
    if (view->GetFrameScreen(&left,&top,&right,&bottom)!=1) return false;
#endif
    rect={static_cast<double>(left),static_cast<double>(top),static_cast<double>(right-left),static_cast<double>(bottom-top)};
    return true;
}

// An owned, non-activating, input-transparent popup is deliberately separate
// from BaseDraw: neighboring viewports and manager panels cannot clip it.
class NativeOverlay
{
    struct Sprite { int width=0,height=0; std::vector<uint32_t> pixels; };
    HWND _window=nullptr,_owner=nullptr;
    HINSTANCE _module=nullptr;
    HDC _dc=nullptr;
    HBITMAP _bitmap=nullptr;
    HGDIOBJ _oldBitmap=nullptr;
    uint32_t* _pixels=nullptr;
    int _width=0,_height=0,_left=0,_top=0;
    bool _classLease=false;
    ScreenPlacement _placement;
    std::unordered_map<const BaseBitmap*,Sprite> _sprites;
    static const wchar_t* ClassName() { return L"Baibai.Cinema4D.MarkingMenuOverlay.010"; }
    static int& WindowCount() { static int count=0; return count; }
    static LRESULT CALLBACK WindowProc(HWND window,UINT message,WPARAM w,LPARAM l)
    {
        if (message==WM_NCHITTEST) return HTTRANSPARENT;
        if (message==WM_MOUSEACTIVATE) return MA_NOACTIVATE;
        return DefWindowProcW(window,message,w,l);
    }
    bool EnsureWindow()
    {
        if (_window && IsWindow(_window)) return true;
        if (_classLease)
        {
            if (--WindowCount()==0) UnregisterClassW(ClassName(),_module);
            _classLease=false; _window=nullptr;
        }
        if (!HostInForeground()) return false;
        _owner=GetAncestor(GetForegroundWindow(),GA_ROOTOWNER);
        if (!_owner) return false;
        if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
            reinterpret_cast<LPCWSTR>(&WindowProc),&_module)) return false;
        WNDCLASSW description{}; description.lpfnWndProc=&WindowProc;
        description.hInstance=_module; description.lpszClassName=ClassName();
        if (!RegisterClassW(&description) && GetLastError()!=ERROR_CLASS_ALREADY_EXISTS) return false;
        _window=CreateWindowExW(WS_EX_LAYERED | WS_EX_TOOLWINDOW | WS_EX_NOACTIVATE | WS_EX_TRANSPARENT,
            ClassName(),L"C4D Marking Menu Overlay",WS_POPUP,0,0,1,1,_owner,nullptr,_module,nullptr);
        if (!_window) { if (!WindowCount()) UnregisterClassW(ClassName(),_module); return false; }
        ++WindowCount(); _classLease=true; return true;
    }
    void ClearSurface()
    {
        if (_dc && _oldBitmap) SelectObject(_dc,_oldBitmap);
        if (_bitmap) DeleteObject(_bitmap);
        if (_dc) DeleteDC(_dc);
        _dc=nullptr; _bitmap=nullptr; _oldBitmap=nullptr; _pixels=nullptr; _width=_height=0;
    }
    const Sprite& Cached(const BaseBitmap* bitmap)
    {
        auto found=_sprites.find(bitmap); if (found!=_sprites.end()) return found->second;
        Sprite sprite; sprite.width=bitmap->GetBw(); sprite.height=bitmap->GetBh();
        sprite.pixels.resize(static_cast<size_t>(sprite.width)*sprite.height);
        BaseBitmap* alpha=const_cast<BaseBitmap*>(bitmap->GetInternalChannel());
        for (int y=0;y<sprite.height;++y) for (int x=0;x<sprite.width;++x)
        {
            UInt16 r=0,g=0,b=0,a=255; bitmap->GetPixel(x,y,&r,&g,&b);
            if (alpha) bitmap->GetAlphaPixel(alpha,x,y,&a);
            sprite.pixels[static_cast<size_t>(y)*sprite.width+x]=PremultipliedPixel(r,g,b,a);
        }
        return _sprites.emplace(bitmap,std::move(sprite)).first->second;
    }
public:
    ~NativeOverlay() { Reset(); }
    NativeOverlay()=default;
    NativeOverlay(const NativeOverlay&)=delete;
    NativeOverlay& operator=(const NativeOverlay&)=delete;
    bool Configure(double x,double y,ButtonRect& work)
    {
        MONITORINFO monitor{}; monitor.cbSize=sizeof(monitor);
        const POINT point{static_cast<LONG>(std::lround(x)),static_cast<LONG>(std::lround(y))};
        if (!GetMonitorInfoW(MonitorFromPoint(point,MONITOR_DEFAULTTONEAREST),&monitor)) return false;
        const RECT& r=monitor.rcWork; work={static_cast<double>(r.left),static_cast<double>(r.top),
            static_cast<double>(r.right-r.left),static_cast<double>(r.bottom-r.top)};
        return EnsureWindow();
    }
    void Hide() { if (_window && IsWindow(_window)) ShowWindow(_window,SW_HIDE); }
    void ClearCache() { _sprites.clear(); }
    void Reset()
    {
        Hide(); ClearSurface(); ClearCache();
        if (_window && IsWindow(_window)) DestroyWindow(_window);
        _window=nullptr;
        if (_classLease && --WindowCount()==0) UnregisterClassW(ClassName(),_module);
        _classLease=false;
    }
    bool Begin(const ButtonRect& local,const ScreenPlacement& placement)
    {
        if (!EnsureWindow() || !HostInForeground()) { Hide(); return false; }
        _placement=placement;
        _left=static_cast<int>(std::floor(placement.x+local.x*placement.scale))-1;
        _top=static_cast<int>(std::floor(placement.y+local.y*placement.scale))-1;
        const int width=static_cast<int>(std::ceil(local.width*placement.scale))+3;
        const int height=static_cast<int>(std::ceil(local.height*placement.scale))+3;
        if (width<1 || height<1 || width>16384 || height>16384) return false;
        if (width!=_width || height!=_height)
        {
            ClearSurface(); _dc=CreateCompatibleDC(nullptr); if (!_dc) return false;
            BITMAPINFO info{}; info.bmiHeader.biSize=sizeof(BITMAPINFOHEADER);
            info.bmiHeader.biWidth=width; info.bmiHeader.biHeight=-height;
            info.bmiHeader.biPlanes=1; info.bmiHeader.biBitCount=32; info.bmiHeader.biCompression=BI_RGB;
            _bitmap=CreateDIBSection(_dc,&info,DIB_RGB_COLORS,reinterpret_cast<void**>(&_pixels),nullptr,0);
            if (!_bitmap || !_pixels) { ClearSurface(); return false; }
            _oldBitmap=SelectObject(_dc,_bitmap); _width=width; _height=height;
        }
        std::memset(_pixels,0,static_cast<size_t>(_width)*_height*sizeof(uint32_t)); return true;
    }
    void Tile(const BaseBitmap* bitmap,double cx,double cy,double width=0,double height=0)
    {
        if (!bitmap || !_pixels) return;
        const Sprite& sprite=Cached(bitmap);
        if (width<=0) width=sprite.width; if (height<=0) height=sprite.height;
        const double left=_placement.x+(cx-width/2)*_placement.scale-_left;
        const double top=_placement.y+(cy-height/2)*_placement.scale-_top;
        const double w=width*_placement.scale,h=height*_placement.scale;
        const int x0=std::max(0,static_cast<int>(std::floor(left))),y0=std::max(0,static_cast<int>(std::floor(top)));
        const int x1=std::min(_width,static_cast<int>(std::ceil(left+w))),y1=std::min(_height,static_cast<int>(std::ceil(top+h)));
        for (int y=y0;y<y1;++y) for (int x=x0;x<x1;++x)
        {
            const int sx=std::clamp(static_cast<int>((x+0.5-left)*sprite.width/w),0,sprite.width-1);
            const int sy=std::clamp(static_cast<int>((y+0.5-top)*sprite.height/h),0,sprite.height-1);
            uint32_t& pixel=_pixels[static_cast<size_t>(y)*_width+x];
            pixel=AlphaOver(sprite.pixels[static_cast<size_t>(sy)*sprite.width+sx],pixel);
        }
    }
    bool Present()
    {
        if (!_pixels || !HostInForeground()) { Hide(); return false; }
        POINT destination{_left,_top},source{0,0}; SIZE size{_width,_height};
        BLENDFUNCTION blend{AC_SRC_OVER,0,255,AC_SRC_ALPHA};
        if (!UpdateLayeredWindow(_window,nullptr,&destination,&size,_dc,&source,0,&blend,ULW_ALPHA)) { Hide(); return false; }
        SetWindowPos(_window,HWND_TOP,0,0,0,0,SWP_NOMOVE | SWP_NOSIZE | SWP_NOACTIVATE | SWP_SHOWWINDOW);
        return true;
    }
};
}
#endif
