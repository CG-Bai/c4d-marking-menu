#include "../plugins/c4d_marking_menu/source/plugin_ids.h"
#include "../plugins/c4d_marking_menu/source/trigger_binding.h"
#include "../plugins/c4d_marking_menu/source/configuration_logic.h"
#include "../plugins/c4d_marking_menu/source/search_ranking.h"
#include "../plugins/c4d_marking_menu/source/overlay_pixels.h"
#include "../plugins/c4d_marking_menu/source/screen_layout.h"
#include <cstdio>
#include <cstring>
#include <string>
#include <vector>

namespace
{
struct PresetItem
{
    int action = 0;
    int uid = 0;
    bool autoName = true;
    std::string label;
    std::string labelEn;
    int payload = 0;
};
}

int main()
{
    using namespace marking;
    int failures = 0;
    const auto check = [&](bool ok, const char* msg) {
        if (!ok) { std::printf("FAIL: %s\n", msg); ++failures; }
    };

    // 1. Official Plugin ID & metadata invariants.
    check(kSettingsId == 1075310, "official Maxon PluginCafe ID 1075310 is active");
    check(kSceneHookId == 1075321 && kDispatcherId == 1075322, "official Maxon PluginCafe SceneHook and Dispatcher IDs are active");
    check(kLegacySettingsId == 1000001 && kLegacySettingsId != kSettingsId, "legacy migration ID remains distinct");
    check(kSettingsId != kSceneHookId && kSettingsId != kDispatcherId && kSceneHookId != kDispatcherId,
        "all registered plugin hooks have distinct IDs");
    check(std::strlen(kPluginVersion) >= 5 && std::strcmp(kPluginLicense, "GPL-3.0") == 0,
        "central plugin version and GPL-3.0 license metadata are populated");

    // 2. Bilingual preset library deduplication, normalization, and silent-overwrite prevention.
    {
        constexpr int kSubmenuAction = -6;
        std::vector<PresetItem> library;

        PresetItem nativeDerived;
        nativeDerived.action = -8; // e.g., Spline category modified by user
        nativeDerived.uid = 42;
        nativeDerived.autoName = true;
        nativeDerived.payload = 1;

        // English-only saves with distinct names must NEVER overwrite each other.
        check(UpsertSubmenuPreset(library, nativeDerived, std::string(), std::string("Modeling Kit"), kSubmenuAction, 64, false, true),
            "single-language English preset is accepted");
        nativeDerived.payload = 2;
        check(UpsertSubmenuPreset(library, nativeDerived, std::string(), std::string("UV Kit"), kSubmenuAction, 64, false, true),
            "second English-only preset creates a second entry instead of overwriting the first");
        check(library.size() == 2 && library[0].labelEn == "Modeling Kit" && library[1].labelEn == "UV Kit",
            "both English-only presets coexist safely");
        check(library[0].action == kSubmenuAction && !library[0].autoName && library[0].uid == 0,
            "native-category preset normalizes action to kSubmenu, disables autoName, and clears uid");

        // Same-name update in place works for both bilingual and single-language updates.
        nativeDerived.payload = 99;
        check(UpsertSubmenuPreset(library, nativeDerived, std::string(), std::string("UV Kit"), kSubmenuAction, 64, false, true),
            "saving with the same English name updates that preset in place");
        check(library.size() == 2 && library[1].payload == 99 && library[0].payload == 1,
            "in-place update touches only the matching preset");

        PresetItem bilingual;
        bilingual.action = kSubmenuAction;
        bilingual.payload = 10;
        check(UpsertSubmenuPreset(library, bilingual, std::string("常用建模"), std::string("Common Modeling"), kSubmenuAction, 64, true, true),
            "bilingual preset is added");
        bilingual.payload = 20;
        check(UpsertSubmenuPreset(library, bilingual, std::string("常用建模"), std::string("Updated Modeling"), kSubmenuAction, 64, true, true),
            "same Chinese name updates its existing bilingual entry");
        check(library.size() == 3 && library[2].labelEn == "Updated Modeling" && library[2].payload == 20,
            "updated bilingual entry preserves library size and updates English title");

        // Cross-entry name collision (Chinese of entry 2 + English of entry 0) must be rejected.
        check(!UpsertSubmenuPreset(library, bilingual, std::string("常用建模"), std::string("Modeling Kit"), kSubmenuAction, 64, true, true),
            "cross-entry Chinese/English collision is rejected instead of creating duplicate English titles");

        // Empty names are rejected.
        check(!UpsertSubmenuPreset(library, bilingual, std::string(), std::string(), kSubmenuAction, 64, false, false),
            "unnamed preset is rejected");

        // UpdateLibraryPresetAt checks both Chinese and English uniqueness across other entries.
        PresetItem edited = library[2];
        edited.labelEn = "Modeling Kit"; // Collides with library[0].labelEn
        check(!UpdateLibraryPresetAt(library, 2, edited, kSubmenuAction, 64, true, true),
            "preset manager rejects editing English name to collide with another entry");
        edited.labelEn = "Unique Modeling";
        check(UpdateLibraryPresetAt(library, 2, edited, kSubmenuAction, 64, true, true) && library[2].labelEn == "Unique Modeling",
            "preset manager accepts conflict-free bilingual rename");
    }

    // 3. Search relevance ranking & multi-token matching.
    {
        const auto moveTokens = SplitSearchTokens("  Move ");
        check(moveTokens.size() == 1 && moveTokens[0] == "move", "search query tokenizer trims whitespace and lowercases ASCII");

        const int exactId = ScoreSearchFields(SplitSearchTokens("14039"), "14039", "optimize", "优化", "optimize", "c4d command", "weld close points");
        const int idInHelp = ScoreSearchFields(SplitSearchTokens("14039"), "99999", "other", "其他", "other", "c4d command", "see command 14039");
        check(exactId > idInHelp && idInHelp > 0, "exact command ID match outranks incidental mention in help text");

        const int exactName = ScoreSearchFields(moveTokens, "200000088", "move", "移动", "move", "tool", "move selected elements");
        const int prefixName = ScoreSearchFields(moveTokens, "1001", "move uv", "移动uv", "move uv", "tool", "uv move");
        const int boundaryName = ScoreSearchFields(moveTokens, "1002", "axis move", "轴移动", "axis move", "tool", "axis");
        const int substringName = ScoreSearchFields(moveTokens, "1003", "remove unused", "移除未用", "remove unused", "command", "cleanup");
        const int helpOnly = ScoreSearchFields(moveTokens, "1004", "slide", "滑动", "slide", "tool", "move points along edges");
        check(exactName > prefixName && prefixName > boundaryName && boundaryName > substringName && substringName > helpOnly && helpOnly > 0,
            "search ranks exact > prefix > word-boundary > mid-word substring > help description");

        const int multiMatch = ScoreSearchFields(SplitSearchTokens("optimize 14039"), "14039", "optimize", "优化", "optimize", "command", "points");
        const int multiMiss = ScoreSearchFields(SplitSearchTokens("optimize 99999"), "14039", "optimize", "优化", "optimize", "command", "points");
        check(multiMatch > 0 && multiMiss == 0, "multi-keyword search requires every token to match");
    }

    // 4. Premultiplied bilinear sampling & High-DPI scaling helpers.
    {
        const uint32_t pOpaque = PremultipliedPixel(200, 100, 50, 255);
        const uint32_t grid[4] = {0, pOpaque, 0, pOpaque};
        check(SampleBilinearPremultiplied(grid, 2, 2, 0.5, 0.5) == 0, "bilinear center of transparent pixel stays transparent");
        check(SampleBilinearPremultiplied(grid, 2, 2, 1.5, 0.5) == pOpaque, "bilinear center of opaque pixel is exact");
        const uint32_t mid = SampleBilinearPremultiplied(grid, 2, 2, 1.0, 1.0);
        const unsigned midA = (mid >> 24) & 255u;
        const unsigned midR = (mid >> 16) & 255u;
        check(midA >= 127 && midA <= 128 && midR >= 99 && midR <= 101,
            "bilinear midpoint between transparent and premultiplied opaque interpolates smoothly without dark halo");

        check(ClampDpiScale(1.0) == 1.0 && ClampDpiScale(0.0) == 1.0 && ClampDpiScale(2.0) == 2.0,
            "DPI scale clamps invalid values safely to 1.0 and preserves High-DPI factors");
        check(ScaleByDpi(32, 1.0) == 32 && ScaleByDpi(32, 1.5) == 48 && ScaleByDpi(13, 2.0) == 26,
            "DPI scaling enlarges logical dimensions proportionally on 150% and 200% displays");
    }

    // 5. Custom trigger matching, specificity, hold keys, side buttons, and primary preset naming.
    {
        const std::vector<TriggerBinding> triggers = {
            {kMouseRight, kModNone, 0},       // 0: RMB
            {kMouseRight, kModCtrl, 0},       // 1: Ctrl+RMB
            {kMouseRight, kModShift, 0},      // 2: Shift+RMB
            {kMouseRight, kModNone, 'X'},     // 3: X+RMB
            {kMouseX2, kModNone, 0},          // 4: Mouse X2
            {kMouseRight, kModCtrl, 'X'}      // 5: Ctrl+X+RMB
        };
        const std::vector<bool> allEnabled(triggers.size(), true);
        const auto noKeys = [](int) { return false; };
        const auto xDown = [](int vk) { return vk == 'X'; };

        check(FindBestTriggerMatch(triggers, allEnabled, kMouseRight, kModNone, noKeys) == 0, "plain RMB matches set 0");
        check(FindBestTriggerMatch(triggers, allEnabled, kMouseRight, kModNone, xDown) == 3, "X+RMB outranks plain RMB by specificity");
        check(FindBestTriggerMatch(triggers, allEnabled, kMouseRight, kModCtrl, xDown) == 5, "Ctrl+X+RMB outranks Ctrl+RMB");
        check(FindBestTriggerMatch(triggers, allEnabled, kMouseRight, kModAlt, noKeys) == -1, "Alt+RMB never matches plain RMB (preserves C4D zoom)");
        check(FindBestTriggerMatch(triggers, allEnabled, kMouseX2, kModNone, noKeys) == 4, "Mouse X2 side button matches set 4");

        // Disabling plain RMB lets native C4D RMB drag-select pass through while X+RMB still triggers.
        std::vector<bool> noPlainRmb = allEnabled; noPlainRmb[0] = false;
        check(FindBestTriggerMatch(triggers, noPlainRmb, kMouseRight, kModNone, noKeys) == -1,
            "disabling plain RMB allows native C4D RMB slide-select to pass through");
        check(FindBestTriggerMatch(triggers, noPlainRmb, kMouseRight, kModNone, xDown) == 3,
            "X+RMB still works cleanly when plain RMB is disabled");

        check(FormatTriggerBinding({kMouseRight, kModCtrl, 'X'}, true) == "Ctrl+X+右键", "Chinese trigger formatting");
        check(FormatTriggerBinding({kMouseRight, kModNone, 'X'}, false) == "X+RMB", "English trigger formatting");
        const TriggerBinding suggested = SuggestNextTrigger(triggers);
        check(std::find(triggers.begin(), triggers.end(), suggested) == triggers.end(),
            "SuggestNextTrigger selects a non-conflicting binding for new shortcut sets");

        // Primary preset bilingual upsert and rename uniqueness.
        struct PrimaryEntry { std::string label, labelEn; int tag = 0; };
        std::vector<PrimaryEntry> primaries;
        check(UpsertNamedPreset(primaries, PrimaryEntry{{}, {}, 1}, std::string("建模主力"), std::string("Modeling Main"), 64, true, true),
            "save primary menu preset");
        check(UpsertNamedPreset(primaries, PrimaryEntry{{}, {}, 2}, std::string(), std::string("UV Workflow"), 64, false, true),
            "save English-only primary preset without overwriting first");
        check(!RenameNamedPresetAt(primaries, 1, std::string("UV流程"), std::string("Modeling Main"), true, true),
            "rename primary preset rejects duplicate English name");
        check(RenameNamedPresetAt(primaries, 1, std::string("UV流程"), std::string("UV Main"), true, true) && primaries[1].labelEn == "UV Main",
            "rename primary preset accepts unique bilingual names");
    }

    std::printf("Plugin IDs, custom triggers, bilingual preset libraries, search ranking, bilinear sampling and DPI scaling: %s\n",
        failures ? "FAILED" : "PASSED");
    return failures ? 1 : 0;
}
