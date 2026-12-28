// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_MODE_EDIT_LOGIC_H
#define MARKING_MODE_EDIT_LOGIC_H
#include "configuration_logic.h"

namespace marking
{
constexpr int kEveryModeMask = (1 << kModeCount) - 1;
struct ModeRow { int radial = -1, uid = 0; };

// Shared by the SDK editor and standalone regression tests.
// Supports dynamic shortcut sets (1..16) identified by stable setUid, and lower
// buttons that keep their uid when individual modes reorder or remove copies.
template<class Menu, class Item> struct BatchMenuStore
{
    struct Bank
    {
        int setUid = 0;
        Menu modes[kModeCount];
    };

    std::vector<Bank> banks;
    int selected = kEveryModeMask;
    int lastIssuedUid = 0;
    int lastIssuedSetUid = 0;

    BatchMenuStore() { ResetCount(3); }

    void ResetCount(int count)
    {
        banks.clear();
        banks.resize(std::max(1, count));
        for (int i = 0; i < static_cast<int>(banks.size()); ++i)
            banks[i].setUid = ++lastIssuedSetUid;
    }

    int SetCount() const { return static_cast<int>(banks.size()); }
    bool ValidProfile(int profile) const { return profile >= 0 && profile < SetCount(); }
    int SetUidAt(int profile) const { return ValidProfile(profile) ? banks[profile].setUid : 0; }
    int IndexBySetUid(int setUid) const
    {
        for (int i = 0; i < SetCount(); ++i) if (banks[i].setUid == setUid) return i;
        return -1;
    }

    Menu& MenuAt(int profile, int mode) { return banks[profile].modes[mode]; }
    const Menu& MenuAt(int profile, int mode) const { return banks[profile].modes[mode]; }

    int AddBank(int explicitUid = 0)
    {
        Bank bank;
        bank.setUid = explicitUid > 0 ? explicitUid : ++lastIssuedSetUid;
        if (bank.setUid > lastIssuedSetUid) lastIssuedSetUid = bank.setUid;
        banks.push_back(std::move(bank));
        return SetCount() - 1;
    }

    bool RemoveBank(int profile)
    {
        if (SetCount() <= 1 || !ValidProfile(profile)) return false;
        banks.erase(banks.begin() + profile);
        return true;
    }

    bool Selected(int mode) const { return (selected & (1 << mode)) != 0; }
    int FirstMode() const
    {
        for (int m = 0; m < kModeCount; ++m) if (Selected(m)) return m;
        return kObjectMode;
    }

    Item* Find(int profile, const ModeRow& row, int mode)
    {
        if (!ValidProfile(profile)) return nullptr;
        if (row.radial >= 0)
        {
            if (row.radial >= 8 || (banks[profile].modes[mode].radialMask & (1 << row.radial)) == 0) return nullptr;
            return &banks[profile].modes[mode].slots[row.radial];
        }
        for (auto& item : banks[profile].modes[mode].extras) if (item.uid == row.uid) return &item;
        return nullptr;
    }
    const Item* Find(int profile, const ModeRow& row, int mode) const
    {
        return const_cast<BatchMenuStore*>(this)->Find(profile, row, mode);
    }

    int Present(int profile, const ModeRow& row) const
    {
        int mask = 0;
        for (int m = 0; m < kModeCount; ++m) if (Selected(m) && Find(profile, row, m)) mask |= 1 << m;
        return mask;
    }

    const Item& Representative(int profile, const ModeRow& row) const
    {
        for (int m = 0; m < kModeCount; ++m) if (Selected(m)) if (const Item* item = Find(profile, row, m)) return *item;
        return banks[std::clamp(profile, 0, SetCount() - 1)].modes[FirstMode()].slots[0];
    }

    std::vector<ModeRow> Rows(int profile) const
    {
        std::vector<ModeRow> rows;
        if (!ValidProfile(profile)) return rows;
        for (int r = 0; r < 8; ++r)
        {
            bool present = false;
            for (int m = 0; m < kModeCount; ++m)
                if (Selected(m) && (banks[profile].modes[m].radialMask & (1 << r)) != 0) { present = true; break; }
            if (present) rows.push_back({r, 0});
        }
        for (int m = 0; m < kModeCount; ++m) if (Selected(m)) for (const auto& item : banks[profile].modes[m].extras)
        {
            bool exists = false;
            for (const auto& row : rows) if (row.radial < 0 && row.uid == item.uid) { exists = true; break; }
            if (!exists) rows.push_back({-1, item.uid});
        }
        return rows;
    }

    int MissingRadialMask(int profile) const
    {
        if (!ValidProfile(profile) || selected == 0) return 0;
        int missing = 0;
        for (int m = 0; m < kModeCount; ++m)
            if (Selected(m)) missing |= (~banks[profile].modes[m].radialMask) & 0xFF;
        return missing;
    }

    bool AddRadial(int profile, int dir)
    {
        if (!ValidProfile(profile) || selected == 0 || dir < 0 || dir >= 8) return false;
        bool changed = false;
        const int bit = 1 << dir;
        for (int m = 0; m < kModeCount; ++m)
            if (Selected(m) && (banks[profile].modes[m].radialMask & bit) == 0)
            {
                banks[profile].modes[m].radialMask |= bit;
                banks[profile].modes[m].slots[dir] = Item();
                changed = true;
            }
        return changed;
    }

    bool AddAllMissingRadials(int profile)
    {
        bool changed = false;
        for (int r = 0; r < 8; ++r) if (AddRadial(profile, r)) changed = true;
        return changed;
    }

    template<class Equal> bool Mixed(int profile, const ModeRow& row, Equal equal) const
    {
        const Item& first = Representative(profile, row);
        for (int m = 0; m < kModeCount; ++m) if (Selected(m)) if (const Item* item = Find(profile, row, m)) if (!equal(first, *item)) return true;
        return false;
    }

    template<class Patch> void Apply(int profile, const ModeRow& row, Patch patch)
    {
        for (int m = 0; m < kModeCount; ++m) if (Selected(m)) if (Item* item = Find(profile, row, m)) patch(*item);
    }

    bool CanAdd(int profile, int limit) const
    {
        if (!ValidProfile(profile) || selected == 0) return false;
        for (int m = 0; m < kModeCount; ++m)
            if (Selected(m) && banks[profile].modes[m].extras.size() >= static_cast<size_t>(limit)) return false;
        return true;
    }

    int NextUid() const
    {
        int uid = lastIssuedUid;
        for (const auto& bank : banks)
            for (const auto& menu : bank.modes)
                for (const auto& item : menu.extras) uid = std::max(uid, item.uid);
        return uid + 1;
    }

    bool Add(int profile, Item item, int limit)
    {
        if (!CanAdd(profile, limit)) return false;
        item.uid = NextUid(); lastIssuedUid = item.uid;
        for (int m = 0; m < kModeCount; ++m) if (Selected(m)) banks[profile].modes[m].extras.push_back(item);
        return true;
    }

    bool InsertRelative(int profile, int anchorUid, bool after, Item item, int limit, int* outUid = nullptr)
    {
        if (!CanAdd(profile, limit)) return false;
        item.uid = NextUid(); lastIssuedUid = item.uid;
        if (outUid) *outUid = item.uid;
        for (int m = 0; m < kModeCount; ++m) if (Selected(m))
        {
            auto& items = banks[profile].modes[m].extras;
            auto it = std::find_if(items.begin(), items.end(), [&](const Item& e) { return e.uid == anchorUid; });
            if (it != items.end())
            {
                if (after) ++it;
                items.insert(it, item);
            }
            else
            {
                items.push_back(item);
            }
        }
        return true;
    }

    void Remove(int profile, const ModeRow& row)
    {
        if (!ValidProfile(profile)) return;
        if (row.radial >= 0 && row.radial < 8)
        {
            const int bit = 1 << row.radial;
            for (int m = 0; m < kModeCount; ++m) if (Selected(m))
            {
                banks[profile].modes[m].radialMask &= ~bit;
                banks[profile].modes[m].slots[row.radial] = Item();
            }
            return;
        }
        for (int m = 0; m < kModeCount; ++m) if (Selected(m))
        {
            auto& items = banks[profile].modes[m].extras;
            items.erase(std::remove_if(items.begin(), items.end(), [&](const Item& item) { return item.uid == row.uid; }), items.end());
        }
    }

    bool CanMove(int profile, const ModeRow& row, int delta) const
    {
        if (!ValidProfile(profile) || row.radial >= 0) return false;
        for (int m = 0; m < kModeCount; ++m) if (Selected(m))
        {
            const auto& items = banks[profile].modes[m].extras;
            for (int i = 0; i < static_cast<int>(items.size()); ++i)
                if (items[i].uid == row.uid && i + delta >= 0 && i + delta < static_cast<int>(items.size())) return true;
        }
        return false;
    }

    void Move(int profile, const ModeRow& row, int delta)
    {
        if (!ValidProfile(profile) || row.radial >= 0) return;
        for (int m = 0; m < kModeCount; ++m) if (Selected(m))
        {
            auto& items = banks[profile].modes[m].extras;
            for (int i = 0; i < static_cast<int>(items.size()); ++i)
                if (items[i].uid == row.uid) { MoveListItem(items, i, delta); break; }
        }
    }

    bool ReorderLower(int profile, int sourceUid, int targetUid, bool after)
    {
        if (!ValidProfile(profile) || selected == 0 || sourceUid <= 0 || targetUid <= 0 || sourceUid == targetUid)
            return false;
        bool changed = false;
        for (int m = 0; m < kModeCount; ++m) if (Selected(m))
        {
            auto& items = banks[profile].modes[m].extras;
            auto srcIt = std::find_if(items.begin(), items.end(), [&](const Item& e) { return e.uid == sourceUid; });
            auto dstIt = std::find_if(items.begin(), items.end(), [&](const Item& e) { return e.uid == targetUid; });
            if (srcIt == items.end() || dstIt == items.end()) continue;
            const int srcIdx = static_cast<int>(srcIt - items.begin());
            const int dstIdx = static_cast<int>(dstIt - items.begin());
            Item moved = std::move(*srcIt);
            items.erase(srcIt);
            auto newDst = std::find_if(items.begin(), items.end(), [&](const Item& e) { return e.uid == targetUid; });
            if (newDst == items.end()) continue;
            if (after) ++newDst;
            const int insertIdx = static_cast<int>(newDst - items.begin());
            items.insert(newDst, std::move(moved));
            if (insertIdx != srcIdx || dstIdx != srcIdx) changed = true;
        }
        return changed;
    }

    bool SwapOrMoveRadial(int profile, int fromDir, int toDir)
    {
        if (!ValidProfile(profile) || selected == 0 || fromDir < 0 || fromDir >= 8 || toDir < 0 || toDir >= 8 || fromDir == toDir)
            return false;
        bool changed = false;
        const int fromBit = 1 << fromDir;
        const int toBit = 1 << toDir;
        for (int m = 0; m < kModeCount; ++m) if (Selected(m))
        {
            Menu& menu = banks[profile].modes[m];
            const bool hasFrom = (menu.radialMask & fromBit) != 0;
            const bool hasTo = (menu.radialMask & toBit) != 0;
            if (!hasFrom && !hasTo) continue;
            std::swap(menu.slots[fromDir], menu.slots[toDir]);
            if (hasFrom) menu.radialMask |= toBit; else menu.radialMask &= ~toBit;
            if (hasTo) menu.radialMask |= fromBit; else menu.radialMask &= ~fromBit;
            changed = true;
        }
        return changed;
    }

    bool SetLowerColumns(int profile, int cols)
    {
        if (!ValidProfile(profile) || selected == 0) return false;
        const int clamped = std::clamp(cols, 1, 4);
        bool changed = false;
        for (int m = 0; m < kModeCount; ++m) if (Selected(m))
        {
            if (banks[profile].modes[m].lowerColumns != clamped)
            {
                banks[profile].modes[m].lowerColumns = clamped;
                changed = true;
            }
        }
        return changed;
    }

    int LowerColumns(int profile, int fallbackMode = kObjectMode) const
    {
        if (!ValidProfile(profile)) return 1;
        const int m = selected ? FirstMode() : std::clamp(fallbackMode, 0, kModeCount - 1);
        return std::clamp(banks[profile].modes[m].lowerColumns, 1, 4);
    }

    template<class M, class P>
    static auto CopyLowerColumns(M& dst, const P& src, int) -> decltype((void)(dst.lowerColumns = src.lowerColumns))
    {
        dst.lowerColumns = std::clamp(src.lowerColumns, 1, 4);
    }
    template<class M, class P>
    static void CopyLowerColumns(M&, const P&, long) {}

    // Apply a primary menu preset (8 radial slots + lower extras) to all selected modes of `profile`.
    // Fresh shared UIDs are minted for extras so multi-mode editing stays synchronized.
    template<class PrimarySource>
    bool ApplyPrimaryPreset(int profile, const PrimarySource& preset, int extraLimit)
    {
        if (!ValidProfile(profile) || selected == 0) return false;
        std::vector<Item> mintedExtras;
        const size_t count = std::min(preset.extras.size(), static_cast<size_t>(extraLimit));
        mintedExtras.reserve(count);
        for (size_t i = 0; i < count; ++i)
        {
            Item copy = preset.extras[i];
            copy.uid = NextUid();
            lastIssuedUid = copy.uid;
            mintedExtras.push_back(std::move(copy));
        }
        for (int m = 0; m < kModeCount; ++m) if (Selected(m))
        {
            Menu& dst = banks[profile].modes[m];
            dst.radialMask = preset.radialMask & 0xFF;
            CopyLowerColumns(dst, preset, 0);
            for (int r = 0; r < 8; ++r) dst.slots[r] = preset.slots[r];
            dst.extras = mintedExtras;
        }
        return true;
    }
};

// A non-modal editor belongs to the modes/shortcut-set/button it was opened for,
// regardless of later selection changes, shortcut-set additions/deletions, or reordering.
template<class Item> struct CapturedMenuTarget
{
    int setUid = 0, mask = 0;
    ModeRow row;
    Item before[kModeCount];

    template<class Store> CapturedMenuTarget(const Store& store, int profile, const ModeRow& target)
        : setUid(store.SetUidAt(profile)), mask(store.Present(profile, target)), row(target)
    {
        for (int m = 0; m < kModeCount; ++m)
            if (mask & (1 << m)) before[m] = *store.Find(profile, row, m);
    }

    template<class Store, class Equal> bool Valid(const Store& store, Equal equal) const
    {
        const int profile = store.IndexBySetUid(setUid);
        if (profile < 0 || !mask) return false;
        for (int m = 0; m < kModeCount; ++m) if (mask & (1 << m))
        {
            const Item* current = store.Find(profile, row, m);
            if (!current || !equal(before[m], *current)) return false;
        }
        return true;
    }

    template<class Store, class Patch> void Apply(Store& store, Patch patch) const
    {
        const int profile = store.IndexBySetUid(setUid);
        if (profile < 0) return;
        for (int m = 0; m < kModeCount; ++m)
            if (mask & (1 << m)) if (Item* item = store.Find(profile, row, m)) patch(*item);
    }
};
}
#endif
