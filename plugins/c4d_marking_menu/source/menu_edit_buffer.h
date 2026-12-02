// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_MENU_EDIT_BUFFER_H
#define MARKING_MENU_EDIT_BUFFER_H
#include "settings_model.h"
#include "mode_edit_logic.h"

namespace marking
{
struct MenuEditBuffer : BatchMenuStore<Profile, Slot>
{
    void Load(const Settings& saved)
    {
        Settings copy = saved;
        EnsureShortcutSets(copy);
        banks.clear();
        banks.reserve(copy.shortcutSets.size());
        for (const auto& set : copy.shortcutSets)
        {
            Bank bank;
            bank.setUid = set.uid;
            if (set.uid > lastIssuedSetUid) lastIssuedSetUid = set.uid;
            for (Int32 m = 0; m < kModeCount; ++m)
            {
                bank.modes[m] = set.modes[m];
                for (const auto& extra : bank.modes[m].extras)
                    if (extra.uid > lastIssuedUid) lastIssuedUid = extra.uid;
            }
            banks.push_back(std::move(bank));
        }
    }
    void BuildApplied(const Settings& saved, Settings& output) const
    {
        Settings result = saved;
        EnsureShortcutSets(result);
        const size_t count = std::min(result.shortcutSets.size(), banks.size());
        result.shortcutSets.resize(count);
        for (size_t s = 0; s < count; ++s)
        {
            result.shortcutSets[s].uid = banks[s].setUid;
            for (Int32 m = 0; m < kModeCount; ++m) result.shortcutSets[s].modes[m] = banks[s].modes[m];
        }
        output = std::move(result);
    }
};

struct EditorSnapshot
{
    BaseContainer settings;
    Bool initialized = false;
    void Capture(const Settings& draft, const MenuEditBuffer& editing)
    {
        Settings applied; editing.BuildApplied(draft, applied);
        settings.FlushAll();
        Encode(applied, settings); initialized = true;
    }
    Bool Changed(const Settings& draft, const MenuEditBuffer& editing) const
    {
        if (!initialized) return false;
        Settings applied; editing.BuildApplied(draft, applied);
        BaseContainer current; Encode(applied, current);
        return current != settings;
    }
};
}
#endif
