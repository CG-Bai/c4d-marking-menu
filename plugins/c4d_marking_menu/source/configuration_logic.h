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

// Bilingual preset library helpers shared by C4D settings model and unit tests.
// Ensures both Chinese and English names stay unique and normalized.
template<class Item,class StringType>
bool UpsertSubmenuPreset(std::vector<Item>& library,Item menu,const StringType& zh,const StringType& en,
    int submenuAction,size_t maxLibrarySize,bool zhPopulated,bool enPopulated)
{
    if (!zhPopulated && !enPopulated) return false;
    menu.label=zhPopulated ? zh : en;
    menu.labelEn=enPopulated ? en : zh;
    menu.action=submenuAction;
    menu.autoName=false;
    menu.uid=0;

    int matchZh=-1,matchEn=-1;
    for (int i=0;i<static_cast<int>(library.size());++i)
    {
        if (library[i].label==menu.label) matchZh=i;
        if (library[i].labelEn==menu.labelEn) matchEn=i;
    }
    if (matchZh>=0 && matchEn>=0 && matchZh!=matchEn) return false;
    // Update in place when the explicitly supplied language matches an entry,
    // without allowing the other language to collide with a second entry.
    int target=-1;
    if (zhPopulated && matchZh>=0) target=matchZh;
    else if (!zhPopulated && enPopulated && matchEn>=0) target=matchEn;
    else if (matchZh>=0) target=matchZh;
    else if (matchEn>=0) target=matchEn;

    if (target>=0)
    {
        for (int i=0;i<static_cast<int>(library.size());++i)
            if (i!=target && (library[i].label==menu.label || library[i].labelEn==menu.labelEn)) return false;
        library[target]=menu;
        return true;
    }
    if (library.size()>=maxLibrarySize) return false;
    library.push_back(menu);
    return true;
}

template<class Item>
bool UpdateLibraryPresetAt(std::vector<Item>& library,int index,Item menu,int submenuAction,size_t maxLibrarySize,bool hasLabel,bool hasLabelEn)
{
    if (index<-1 || index>=static_cast<int>(library.size()) || (!hasLabel && !hasLabelEn)) return false;
    if (!hasLabel) menu.label=menu.labelEn;
    if (!hasLabelEn) menu.labelEn=menu.label;
    for (int i=0;i<static_cast<int>(library.size());++i)
        if (i!=index && (library[i].label==menu.label || library[i].labelEn==menu.labelEn)) return false;
    menu.action=submenuAction;
    menu.autoName=false;
    menu.uid=0;
    if (index<0)
    {
        if (library.size()>=maxLibrarySize) return false;
        library.push_back(menu);
    }
    else
    {
        library[index]=menu;
    }
    return true;
}
}
#endif
