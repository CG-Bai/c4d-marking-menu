#include "../plugins/c4d_marking_menu/source/mode_edit_logic.h"
#include <cstdio>
#include <string>

struct Item
{
    int uid = 0, action = 0, style = 0;
    std::string zh, en;
    std::vector<int> children;
};
struct Menu { bool enabled = true; int radialMask = 0xFF; Item slots[8]; std::vector<Item> extras; };
struct PrimaryPresetData { int radialMask = 0xFF; Item slots[8]; std::vector<Item> extras; };

int main()
{
    using namespace marking;
    int failures = 0;
    const auto check = [&](bool okay, const char* message) { if (!okay) { std::printf("FAIL: %s\n", message); ++failures; } };
    BatchMenuStore<Menu, Item> editor;
    for (int m = 0; m < kModeCount; ++m) for (int p = 0; p < 3; ++p)
    {
        editor.MenuAt(p, m).slots[0].action = 100 + m;
        editor.MenuAt(p, m).slots[4].action = 200 + m;
        editor.MenuAt(p, m).slots[2].action = 300;
        editor.MenuAt(p, m).slots[6].action = 400;
        editor.MenuAt(p, m).slots[0].en = "mode " + std::to_string(m);
    }
    editor.selected = (1 << kPointMode) | (1 << kEdgeMode);
    check(editor.Mixed(0, {0, 0}, [](const Item& a, const Item& b) { return a.action == b.action; }), "different upper functions are mixed");
    check(!editor.Mixed(0, {2, 0}, [](const Item& a, const Item& b) { return a.action == b.action; }), "identical right functions are common");
    Item added; added.action = 14039; added.zh = "Optimize";
    check(editor.Add(0, added, 32), "append to both selected modes");
    const int uid = editor.MenuAt(0, 0).extras[0].uid;
    for (int m = 0; m < kModeCount; ++m)
    {
        check(editor.MenuAt(0, m).slots[0].action == 100 + m && editor.MenuAt(0, m).slots[4].action == 200 + m, "adding preserves differing upper and lower radial functions");
        check(editor.MenuAt(0, m).extras.size() == (m < 2 ? 1u : 0u), "addition leaves unselected modes untouched");
    }
    check(editor.MenuAt(0, 1).extras[0].uid == uid, "added copies share one stable identity");
    editor.Apply(0, {0, 0}, [](Item& item) { item.zh = "My label"; });
    check(editor.MenuAt(0, 0).slots[0].action == 100 && editor.MenuAt(0, 1).slots[0].action == 101, "renaming mixed functions preserves both command bindings");
    check(editor.MenuAt(0, 0).slots[0].en == "mode 0" && editor.MenuAt(0, 1).slots[0].en == "mode 1", "single-language patch preserves differing other-language values");
    for (int mask = 1; mask <= kEveryModeMask; ++mask)
    {
        auto copy = editor; copy.selected = mask;
        copy.Apply(0, {6, 0}, [](Item& item) { item.action = 999; });
        for (int m = 0; m < kModeCount; ++m)
        {
            check(copy.MenuAt(0, m).slots[6].action == ((mask & (1 << m)) ? 999 : 400), "all 15 selection masks patch only selected modes");
            check(copy.MenuAt(1, m).slots[6].action == 400 && copy.MenuAt(2, m).slots[6].action == 400, "other mouse shortcuts are isolated");
            check(copy.MenuAt(0, m).slots[0].action == 100 + m, "unrelated mixed rows are preserved");
        }
    }
    {
        auto paused = editor; paused.selected = 0;
        paused.Apply(0, {0, 0}, [](Item& item) { item.action = 12345; });
        check(!paused.Add(0, added, 32), "no selected modes cannot add a lower button");
        paused.Remove(0, {-1, uid}); paused.Move(0, {-1, uid}, -1);
        for (int m = 0; m < kModeCount; ++m)
        {
            check(paused.MenuAt(0, m).slots[0].action == editor.MenuAt(0, m).slots[0].action, "no selected modes cannot modify a radial binding");
            check(paused.MenuAt(0, m).extras.size() == editor.MenuAt(0, m).extras.size(), "no selected modes cannot remove or add existing copies");
        }
    }
    Item unique; unique.uid = 99; unique.action = 500;
    editor.MenuAt(0, 1).extras.insert(editor.MenuAt(0, 1).extras.begin(), unique);
    check(editor.Rows(0).size() == 10, "union retains shared and mode-specific rows without using row indices");
    check(editor.Present(0, {-1, 99}) == (1 << kEdgeMode), "unique lower button reports only its owning mode");
    editor.Apply(0, {-1, uid}, [](Item& item) { item.action = 600; });
    check(editor.MenuAt(0, 0).extras[0].action == 600 && editor.MenuAt(0, 1).extras[1].action == 600, "shared button edits follow identity despite different row positions");
    check(editor.MenuAt(0, 1).extras[0].action == 500, "mode-specific row does not receive its neighbor's patch");
    editor.Move(0, {-1, uid}, -1);
    check(editor.MenuAt(0, 0).extras[0].uid == uid && editor.MenuAt(0, 1).extras[0].uid == uid, "moving applies separately within each existing list");
    editor.Remove(0, {-1, uid});
    check(editor.MenuAt(0, 0).extras.empty() && editor.MenuAt(0, 1).extras.size() == 1 && editor.MenuAt(0, 1).extras[0].uid == 99, "removal retains unrelated unique buttons");
    editor.MenuAt(0, 1).extras.resize(32);
    check(!editor.Add(0, added, 32) && editor.MenuAt(0, 0).extras.empty(), "one full target prevents a partial multi-mode addition");
    editor.selected = kEveryModeMask;
    for (int m = 0; m < kModeCount; ++m)
    {
        editor.MenuAt(0, m).extras.clear();
        for (int i = 0; i < 32; ++i) { Item item; item.uid = 1 + m * 32 + i; editor.MenuAt(0, m).extras.push_back(item); }
    }
    check(editor.Rows(0).size() == 136, "maximum union contains all 128 different lower buttons plus 8 radial rows");
    check(editor.NextUid() == 129, "new identity is above every mode's existing identities");

    // Dynamic shortcut sets (4th, 5th, 6th sets) and deletion-safe CapturedMenuTarget.
    {
        auto dyn = editor;
        const int idx4 = dyn.AddBank();
        const int idx5 = dyn.AddBank();
        check(dyn.SetCount() == 5 && idx4 == 3 && idx5 == 4, "adding 4th and 5th shortcut sets succeeds");
        dyn.selected = (1 << kPointMode) | (1 << kPolygonMode);
        const CapturedMenuTarget<Item> capturedOnSet5(dyn, idx5, {0, 0});
        check(dyn.RemoveBank(idx4) && dyn.SetCount() == 4, "removing 4th set shifts 5th set index cleanly");
        check(capturedOnSet5.Valid(dyn, [](const Item& a, const Item& b) { return a.action == b.action; }),
            "captured target tracks shortcut set by stable setUid even after earlier set deletion");
        capturedOnSet5.Apply(dyn, [](Item& item) { item.action = 777; });
        check(dyn.MenuAt(3, kPointMode).slots[0].action == 777 && dyn.MenuAt(3, kPolygonMode).slots[0].action == 777 &&
            dyn.MenuAt(3, kEdgeMode).slots[0].action == 0,
            "captured target updates shifted set's original modes accurately");
        check(dyn.RemoveBank(3), "removing target set succeeds");
        check(!capturedOnSet5.Valid(dyn, [](const Item&, const Item&) { return true; }),
            "deleting a shortcut set invalidates pending editors targeting that set");
        while (dyn.SetCount() > 1) dyn.RemoveBank(dyn.SetCount() - 1);
        check(!dyn.RemoveBank(0) && dyn.SetCount() == 1, "cannot delete the final remaining shortcut set");
    }

    // Primary menu preset application across selected modes.
    {
        auto store = editor;
        store.selected = (1 << kEdgeMode) | (1 << kPolygonMode);
        PrimaryPresetData preset;
        for (int r = 0; r < 8; ++r) preset.slots[r].action = 8000 + r;
        Item e1; e1.action = 9001; e1.zh = "Lower A";
        Item e2; e2.action = 9002; e2.zh = "Lower B";
        preset.extras = {e1, e2};
        check(store.ApplyPrimaryPreset(1, preset, 32), "primary menu preset applies to selected modes");
        check(store.MenuAt(1, kEdgeMode).slots[0].action == 8000 && store.MenuAt(1, kPolygonMode).slots[7].action == 8007,
            "primary preset replaces all 8 radial slots in selected modes");
        check(store.MenuAt(1, kPointMode).slots[0].action == 100 && store.MenuAt(2, kEdgeMode).slots[0].action == 101,
            "primary preset leaves unselected modes and other shortcut sets untouched");
        check(store.MenuAt(1, kEdgeMode).extras.size() == 2 && store.MenuAt(1, kPolygonMode).extras.size() == 2 &&
            store.MenuAt(1, kEdgeMode).extras[0].uid == store.MenuAt(1, kPolygonMode).extras[0].uid &&
            store.MenuAt(1, kEdgeMode).extras[0].uid > 0,
            "primary preset mints fresh shared UIDs across selected modes");
    }

    // Removing and re-adding any of the 8 radial direction buttons.
    {
        auto rad = editor;
        rad.selected = (1 << kPointMode) | (1 << kEdgeMode);
        check(rad.MissingRadialMask(0) == 0, "all 8 radial buttons are initially present");
        rad.Remove(0, {1, 0}); // Up Right
        rad.Remove(0, {5, 0}); // Down Left
        check((rad.MenuAt(0, kPointMode).radialMask & (1 << 1)) == 0 && (rad.MenuAt(0, kEdgeMode).radialMask & (1 << 5)) == 0,
            "removing radial rows clears radialMask bits in selected modes");
        check((rad.MenuAt(0, kPolygonMode).radialMask & (1 << 1)) != 0,
            "removing radial rows leaves unselected modes intact");
        check(rad.MissingRadialMask(0) == ((1 << 1) | (1 << 5)), "MissingRadialMask reports removed directions accurately");
        check(rad.Find(0, {1, 0}, kPointMode) == nullptr && rad.Find(0, {1, 0}, kPolygonMode) != nullptr,
            "Find returns nullptr for removed radial directions");
        check(rad.AddRadial(0, 1) && (rad.MenuAt(0, kPointMode).radialMask & (1 << 1)) != 0,
            "AddRadial restores a removed direction across selected modes");
        check(rad.AddAllMissingRadials(0) && rad.MissingRadialMask(0) == 0,
            "AddAllMissingRadials restores all remaining missing directions");
    }

    std::printf("Mode selection, dynamic shortcut sets, primary presets and stable identities: %s\n", failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}
