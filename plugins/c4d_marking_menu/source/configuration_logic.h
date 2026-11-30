#ifndef MARKING_CONFIGURATION_LOGIC_H
#define MARKING_CONFIGURATION_LOGIC_H
#include <vector>
#include <algorithm>
#include <cstddef>
namespace marking
{
enum MenuMode { kPointMode=0,kEdgeMode,kPolygonMode,kObjectMode,kModeCount };
constexpr int kAllModes=kModeCount,kConfigurationModeCount=kModeCount+1;
inline int ModeContextFor(int mode,int points,int edges,int polygons)
{
    return mode==points ? kPointMode : (mode==edges ? kEdgeMode : (mode==polygons ? kPolygonMode : kObjectMode));
}
inline size_t MenuMarkerPrefix(const char* text)
{
    if (!text) return 0;
    size_t end=0;
    while (text[end]=='#' && text[end+1]=='$')
    {
        size_t next=end+2;
        while (text[next]>='0' && text[next]<='9') ++next;
        if (next==end+2) break;
        while (text[next]==' ' || text[next]=='\t') ++next;
        end=next;
    }
    return end;
}
template<class T> bool MoveListItem(std::vector<T>& items,int index,int delta)
{
    const int next=index+delta;
    if (index<0 || index>=static_cast<int>(items.size()) || next<0 || next>=static_cast<int>(items.size()) || (delta!=-1 && delta!=1)) return false;
    std::swap(items[index],items[next]); return true;
}
}
#endif
