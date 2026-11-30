#ifndef MARKING_MODE_EDIT_LOGIC_H
#define MARKING_MODE_EDIT_LOGIC_H
#include "configuration_logic.h"

namespace marking
{
constexpr int kEveryModeMask=(1<<kModeCount)-1;
struct ModeRow { int radial=-1,uid=0; };

// Shared by the SDK editor and the standalone regression tests. A lower
// button keeps its identity when modes reorder or remove their own copies.
template<class Menu,class Item> struct BatchMenuStore
{
    Menu menus[kModeCount][3];
    int selected=kEveryModeMask;
    int lastIssuedUid=0;
    bool Selected(int mode) const { return (selected & (1<<mode))!=0; }
    int FirstMode() const { for (int m=0;m<kModeCount;++m) if (Selected(m)) return m; return kObjectMode; }
    Item* Find(int profile,const ModeRow& row,int mode)
    {
        if (row.radial>=0) return &menus[mode][profile].slots[row.radial];
        for (auto& item:menus[mode][profile].extras) if (item.uid==row.uid) return &item;
        return nullptr;
    }
    const Item* Find(int profile,const ModeRow& row,int mode) const
    { return const_cast<BatchMenuStore*>(this)->Find(profile,row,mode); }
    int Present(int profile,const ModeRow& row) const
    {
        int mask=0; for (int m=0;m<kModeCount;++m) if (Selected(m) && Find(profile,row,m)) mask|=1<<m;
        return mask;
    }
    const Item& Representative(int profile,const ModeRow& row) const
    {
        for (int m=0;m<kModeCount;++m) if (Selected(m)) if (const Item* item=Find(profile,row,m)) return *item;
        return menus[FirstMode()][profile].slots[0];
    }
    std::vector<ModeRow> Rows(int profile) const
    {
        std::vector<ModeRow> rows; for (int r=0;r<8;++r) rows.push_back({r,0});
        for (int m=0;m<kModeCount;++m) if (Selected(m)) for (const auto& item:menus[m][profile].extras)
        {
            bool exists=false; for (const auto& row:rows) if (row.radial<0 && row.uid==item.uid) { exists=true; break; }
            if (!exists) rows.push_back({-1,item.uid});
        }
        return rows;
    }
    template<class Equal> bool Mixed(int profile,const ModeRow& row,Equal equal) const
    {
        const Item& first=Representative(profile,row);
        for (int m=0;m<kModeCount;++m) if (Selected(m)) if (const Item* item=Find(profile,row,m)) if (!equal(first,*item)) return true;
        return false;
    }
    template<class Patch> void Apply(int profile,const ModeRow& row,Patch patch)
    { for (int m=0;m<kModeCount;++m) if (Selected(m)) if (Item* item=Find(profile,row,m)) patch(*item); }
    bool CanAdd(int profile,int limit) const
    { for (int m=0;m<kModeCount;++m) if (Selected(m) && menus[m][profile].extras.size()>=static_cast<size_t>(limit)) return false; return selected!=0; }
    int NextUid() const
    {
        int uid=lastIssuedUid; for (const auto& bank:menus) for (const auto& menu:bank) for (const auto& item:menu.extras) uid=std::max(uid,item.uid);
        return uid+1;
    }
    bool Add(int profile,Item item,int limit)
    {
        if (!CanAdd(profile,limit)) return false;
        item.uid=NextUid(); lastIssuedUid=item.uid; for (int m=0;m<kModeCount;++m) if (Selected(m)) menus[m][profile].extras.push_back(item);
        return true;
    }
    void Remove(int profile,const ModeRow& row)
    {
        if (row.radial>=0) return;
        for (int m=0;m<kModeCount;++m) if (Selected(m))
        {
            auto& items=menus[m][profile].extras;
            items.erase(std::remove_if(items.begin(),items.end(),[&](const Item& item){ return item.uid==row.uid; }),items.end());
        }
    }
    bool CanMove(int profile,const ModeRow& row,int delta) const
    {
        if (row.radial>=0) return false;
        for (int m=0;m<kModeCount;++m) if (Selected(m))
        {
            const auto& items=menus[m][profile].extras;
            for (int i=0;i<static_cast<int>(items.size());++i) if (items[i].uid==row.uid && i+delta>=0 && i+delta<static_cast<int>(items.size())) return true;
        }
        return false;
    }
    void Move(int profile,const ModeRow& row,int delta)
    {
        if (row.radial>=0) return;
        for (int m=0;m<kModeCount;++m) if (Selected(m))
        {
            auto& items=menus[m][profile].extras;
            for (int i=0;i<static_cast<int>(items.size());++i) if (items[i].uid==row.uid) { MoveListItem(items,i,delta); break; }
        }
    }
};
// A non-modal editor belongs to the modes/shortcut/button it was opened for,
// regardless of later selection changes or lower-button reordering.
template<class Item> struct CapturedMenuTarget
{
    int profile=0,mask=0;
    ModeRow row;
    Item before[kModeCount];
    template<class Store> CapturedMenuTarget(const Store& store,int shortcut,const ModeRow& target)
        : profile(shortcut),mask(store.Present(shortcut,target)),row(target)
    { for (int m=0;m<kModeCount;++m) if (mask & (1<<m)) before[m]=*store.Find(profile,row,m); }
    template<class Store,class Equal> bool Valid(const Store& store,Equal equal) const
    {
        if (!mask) return false;
        for (int m=0;m<kModeCount;++m) if (mask & (1<<m))
        { const Item* current=store.Find(profile,row,m); if (!current || !equal(before[m],*current)) return false; }
        return true;
    }
    template<class Store,class Patch> void Apply(Store& store,Patch patch) const
    { for (int m=0;m<kModeCount;++m) if (mask & (1<<m)) if (Item* item=store.Find(profile,row,m)) patch(*item); }
};
}
#endif
