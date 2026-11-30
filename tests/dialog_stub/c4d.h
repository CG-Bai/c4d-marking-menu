// Minimal host adapter for exercising the real asynchronous ownership class.
// Native geometry, focus and resizing are verified separately in Cinema 4D.
#pragma once
#include <string>
namespace cinema
{
using Bool=bool;
using Int32=int;
using String=std::string;
enum class DLG_TYPE { ASYNC,ASYNC_POPUP_RESIZEABLE };
inline DLG_TYPE lastOpenedType=DLG_TYPE::ASYNC_POPUP_RESIZEABLE;
inline int notices=0;
inline bool failNextOpen=false;
inline String Text(const char* zh,const char*,Int32) { return zh; }
inline void MessageDialog(const String&) { ++notices; }
class GeDialog
{
    bool _open=false;
public:
    virtual ~GeDialog()=default;
    virtual Bool AskClose() { return false; }
    Bool IsOpen() { return _open; }
    Bool Open(DLG_TYPE type,Int32,Int32,Int32,Int32,Int32)
    { lastOpenedType=type; if (failNextOpen) { failNextOpen=false; return false; } _open=true; return true; }
    Bool Close() { if (!_open || AskClose()) return false; _open=false; return true; }
};
}
