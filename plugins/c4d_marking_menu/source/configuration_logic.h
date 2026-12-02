#ifndef MARKING_CONFIGURATION_LOGIC_H
#define MARKING_CONFIGURATION_LOGIC_H
#include <vector>
#include <algorithm>
#include <cstddef>

namespace marking
{
enum MenuMode { kPointMode = 0, kEdgeMode, kPolygonMode, kObjectMode, kModeCount };
constexpr int kAllModes = kModeCount, kConfigurationModeCount = kModeCount + 1;

inline int ModeContextFor(int mode, int points, int edges, int polygons)
{
    return mode == points ? kPointMode : (mode == edges ? kEdgeMode : (mode == polygons ? kPolygonMode : kObjectMode));
}

inline size_t MenuMarkerPrefix(const char* text)
{
    if (!text) return 0;
    size_t end = 0;
    while (text[end] == '#' && text[end + 1] == '$')
    {
        size_t next = end + 2;
        while (text[next] >= '0' && text[next] <= '9') ++next;
        if (next == end + 2) break;
        while (text[next] == ' ' || text[next] == '\t') ++next;
        end = next;
    }
    return end;
}

template<class T> bool MoveListItem(std::vector<T>& items, int index, int delta)
{
    const int next = index + delta;
    if (index < 0 || index >= static_cast<int>(items.size()) || next < 0 || next >= static_cast<int>(items.size()) || (delta != -1 && delta != 1)) return false;
    std::swap(items[index], items[next]); return true;
}

// Generic bilingual named-entry upsert (shared by both primary menu presets and submenu presets).
template<class Entry, class StringType>
bool UpsertNamedPreset(std::vector<Entry>& library, Entry entry, const StringType& zh, const StringType& en,
    size_t maxLibrarySize, bool zhPopulated, bool enPopulated)
{
    if (!zhPopulated && !enPopulated) return false;
    entry.label = zhPopulated ? zh : en;
    entry.labelEn = enPopulated ? en : zh;

    int matchZh = -1, matchEn = -1;
    for (int i = 0; i < static_cast<int>(library.size()); ++i)
    {
        if (library[i].label == entry.label) matchZh = i;
        if (library[i].labelEn == entry.labelEn) matchEn = i;
    }
    if (matchZh >= 0 && matchEn >= 0 && matchZh != matchEn) return false;
    int target = -1;
    if (zhPopulated && matchZh >= 0) target = matchZh;
    else if (!zhPopulated && enPopulated && matchEn >= 0) target = matchEn;
    else if (matchZh >= 0) target = matchZh;
    else if (matchEn >= 0) target = matchEn;

    if (target >= 0)
    {
        for (int i = 0; i < static_cast<int>(library.size()); ++i)
            if (i != target && (library[i].label == entry.label || library[i].labelEn == entry.labelEn)) return false;
        library[target] = std::move(entry);
        return true;
    }
    if (library.size() >= maxLibrarySize) return false;
    library.push_back(std::move(entry));
    return true;
}

template<class Entry, class StringType>
bool RenameNamedPresetAt(std::vector<Entry>& library, int index, const StringType& zh, const StringType& en,
    bool zhPopulated, bool enPopulated)
{
    if (index < 0 || index >= static_cast<int>(library.size()) || (!zhPopulated && !enPopulated)) return false;
    const StringType nextZh = zhPopulated ? zh : en;
    const StringType nextEn = enPopulated ? en : zh;
    for (int i = 0; i < static_cast<int>(library.size()); ++i)
        if (i != index && (library[i].label == nextZh || library[i].labelEn == nextEn)) return false;
    library[index].label = nextZh;
    library[index].labelEn = nextEn;
    return true;
}

// Bilingual submenu preset helpers shared by C4D settings model and unit tests.
template<class Item, class StringType>
bool UpsertSubmenuPreset(std::vector<Item>& library, Item menu, const StringType& zh, const StringType& en,
    int submenuAction, size_t maxLibrarySize, bool zhPopulated, bool enPopulated)
{
    menu.action = submenuAction;
    menu.autoName = false;
    menu.uid = 0;
    return UpsertNamedPreset(library, std::move(menu), zh, en, maxLibrarySize, zhPopulated, enPopulated);
}

template<class Item>
bool UpdateLibraryPresetAt(std::vector<Item>& library, int index, Item menu, int submenuAction, size_t maxLibrarySize, bool hasLabel, bool hasLabelEn)
{
    if (index < -1 || index >= static_cast<int>(library.size()) || (!hasLabel && !hasLabelEn)) return false;
    if (!hasLabel) menu.label = menu.labelEn;
    if (!hasLabelEn) menu.labelEn = menu.label;
    for (int i = 0; i < static_cast<int>(library.size()); ++i)
        if (i != index && (library[i].label == menu.label || library[i].labelEn == menu.labelEn)) return false;
    menu.action = submenuAction;
    menu.autoName = false;
    menu.uid = 0;
    if (index < 0)
    {
        if (library.size() >= maxLibrarySize) return false;
        library.push_back(std::move(menu));
    }
    else
    {
        library[index] = std::move(menu);
    }
    return true;
}
}
#endif
