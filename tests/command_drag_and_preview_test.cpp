#include "../plugins/c4d_marking_menu/source/command_drag.h"
#include "../plugins/c4d_marking_menu/source/live_preview_area.h"
#include "../plugins/c4d_marking_menu/source/mode_edit_logic.h"
#include "../plugins/c4d_marking_menu/source/button_function_clipboard.h"
#include "../plugins/c4d_marking_menu/source/trigger_binding.h"
#include "../plugins/c4d_marking_menu/source/native_mouse_hook.h"
#include <cstdint>
#include <cstdio>
#include <set>
#include <string>
#include <vector>

namespace
{
struct TestSlot
{
    int action = 0, subId = 0, uid = 0, columns = 2;
    std::string label, labelEn;
    bool autoName = true;
    std::vector<TestSlot> children;
};
struct TestMenu
{
    int radialMask = 0xFF;
    TestSlot slots[8];
    std::vector<TestSlot> extras;
};
}

int main()
{
    int failures = 0;
    const auto check = [&](bool ok, const char* name) {
        if (!ok) { std::printf("FAIL: %s\n", name); ++failures; }
    };

    // 1. ParseCommandIdText
    check(marking::ParseCommandIdText("PLUGIN_CMD_12101") == 12101, "parse PLUGIN_CMD_ prefix");
    check(marking::ParseCommandIdText("PLUGIN_CMD_450000011") == 450000011, "parse large PLUGIN_CMD_ id");
    check(marking::ParseCommandIdText("14039") == 14039, "parse numeric command id");
    check(marking::ParseCommandIdText("") == 0, "empty string rejected");
    check(marking::ParseCommandIdText("PLUGIN_CMD_") == 0, "empty suffix rejected");
    check(marking::ParseCommandIdText("PLUGIN_CMD_12a") == 0, "non-digit suffix rejected");
    check(marking::ParseCommandIdText("9999999999999") == 0, "int32 overflow rejected");

    // 2. ScanReadableBufferForCommandId
    const auto isValidCmd = [](int id) { return id == 12101 || id == 14039 || id == 450000011; };
    const auto noLivePtrs = [](const void*, std::size_t) { return false; };

    {
        std::int32_t directId = 14039;
        check(marking::ScanReadableBufferForCommandId(&directId, sizeof(directId), isValidCmd, noLivePtrs) == 14039,
            "direct Int32* command id");
    }
    {
        struct OffsetStruct { std::int32_t flags; std::int32_t cmdId; std::int32_t extra; };
        OffsetStruct s{7, 450000011, 0};
        check(marking::ScanReadableBufferForCommandId(&s, sizeof(s), isValidCmd, noLivePtrs) == 450000011,
            "offset Int32 inside struct");
    }
    {
        // Regression: 64-bit live pointer at offset 0 whose low 32 bits match a valid command ID
        // must be skipped rather than misinterpreted as a command ID.
        struct PtrAndCmd { std::uint64_t livePtr; std::int32_t cmdId; std::int32_t pad; };
        const std::uint64_t fakeLivePtr = (0x000001A2ULL << 32) | 12101ULL;
        PtrAndCmd s{fakeLivePtr, 14039, 0};
        const auto ptrCheck = [&](const void* p, std::size_t) {
            return reinterpret_cast<std::uintptr_t>(p) == static_cast<std::uintptr_t>(fakeLivePtr);
        };
        check(marking::ScanReadableBufferForCommandId(&s, sizeof(s), isValidCmd, ptrCheck) == 14039,
            "skip 64-bit live pointer whose low 32 bits match valid command id");
    }
    {
        std::int32_t invalid = 999;
        check(marking::ScanReadableBufferForCommandId(&invalid, sizeof(invalid), isValidCmd, noLivePtrs) == 0,
            "invalid command id returns 0");
        check(marking::ScanReadableBufferForCommandId(nullptr, 16, isValidCmd, noLivePtrs) == 0,
            "null buffer returns 0");
    }

    // 3. HitTestPreviewGeometry
    marking::PreviewHitGeometry geom;
    for (int r = 0; r < 8; ++r)
    {
        const auto pos = marking::MenuPosition(r, 110);
        geom.radialRects[r] = {pos.x - 50.0, pos.y - 15.0, 100.0, 30.0};
        geom.radialPresent[r] = (r != 1); // Up-Right missing
    }
    geom.lowerRects = {
        {-80.0, 140.0, 160.0, 30.0},
        {-80.0, 174.0, 160.0, 30.0},
    };
    geom.lowerUids = {101, 202};
    geom.addLowerRect = {-90.0, 212.0, 180.0, 30.0};

    {
        const auto hit = marking::HitTestPreviewGeometry(geom, 0.0, -110.0, false, true);
        check(hit.kind == marking::PreviewTargetKind::Radial && hit.index == 0, "hit present radial up");
    }
    {
        const auto pos1 = marking::MenuPosition(1, 110);
        const auto hit = marking::HitTestPreviewGeometry(geom, pos1.x, pos1.y, false, true);
        check(hit.kind == marking::PreviewTargetKind::MissingRadial && hit.index == 1, "hit missing radial up-right");
    }
    {
        const auto hit = marking::HitTestPreviewGeometry(geom, 10.0, 185.0, false, true);
        check(hit.kind == marking::PreviewTargetKind::Lower && hit.index == 1 && hit.uid == 202, "hit lower button with uid");
    }
    {
        const auto hit = marking::HitTestPreviewGeometry(geom, 0.0, 225.0, false, true);
        check(hit.kind == marking::PreviewTargetKind::AddLower, "hit add-lower drop zone");
    }
    {
        const auto hit = marking::HitTestPreviewGeometry(geom, 0.0, 0.0, false, true);
        check(hit.kind == marking::PreviewTargetKind::None, "center click without fallback is none");
    }
    {
        const auto hit = marking::HitTestPreviewGeometry(geom, 0.0, 0.0, true, true);
        check(hit.kind == marking::PreviewTargetKind::AddLower, "drag fallback on empty canvas adds lower");
    }
    {
        const auto hit = marking::HitTestPreviewGeometry(geom, 0.0, 225.0, true, false);
        check(hit.kind == marking::PreviewTargetKind::None, "add-lower disabled when at max capacity");
    }
    {
        const marking::PreviewTarget a{marking::PreviewTargetKind::Lower, -1, 202};
        const marking::PreviewTarget b{marking::PreviewTargetKind::Lower, 1, 202};
        check(a.SameSlot(b), "lower SameSlot matches by stable uid regardless of index");
    }

    // 4. InsertRelative + cross-shortcut-set copy/cut/paste above/below
    {
        marking::BatchMenuStore<TestMenu, TestSlot> store;
        store.selected = marking::kEveryModeMask;
        TestSlot s1; s1.action = 12101; s1.label = "A";
        TestSlot s2; s2.action = 14039; s2.label = "B";
        check(store.Add(0, s1, 32), "add s1 in set 0");
        const int uid1 = store.lastIssuedUid;
        check(store.Add(0, s2, 32), "add s2 in set 0");
        const int uid2 = store.lastIssuedUid;

        // Copy s1 from set 0, add an anchor in set 1, paste below anchor in set 1
        marking::ButtonFunctionClipboard<TestSlot> clip;
        clip.Copy(store.MenuAt(0, 0).extras[0]);
        TestSlot targetAnchor; targetAnchor.action = 450000011;
        check(store.Add(1, targetAnchor, 32), "add anchor in set 1");
        const int anchorUid = store.lastIssuedUid;
        TestSlot pasted;
        check(clip.Paste(pasted), "paste from clipboard");
        int insertedBelowUid = 0;
        check(store.InsertRelative(1, anchorUid, true, pasted, 32, &insertedBelowUid), "paste below anchor in set 1");
        check(insertedBelowUid > 0, "minted fresh uid on insert below");
        for (int m = 0; m < marking::kModeCount; ++m)
        {
            const auto& extras = store.MenuAt(1, m).extras;
            check(extras.size() == 2 && extras[0].uid == anchorUid && extras[1].uid == insertedBelowUid && extras[1].action == 12101,
                "paste below placed at index 1 in every selected mode");
        }

        // Insert above uid2 in set 0
        TestSlot blank; blank.action = 0;
        int insertedAboveUid = 0;
        check(store.InsertRelative(0, uid2, false, blank, 32, &insertedAboveUid), "insert above uid2 in set 0");
        const auto& set0Extras = store.MenuAt(0, 0).extras;
        check(set0Extras.size() == 3 && set0Extras[0].uid == uid1 && set0Extras[1].uid == insertedAboveUid && set0Extras[2].uid == uid2,
            "insert above placed strictly between uid1 and uid2");
    }

    // 5. 5-row QWERTY hold-key grid covers every single kHoldKeyChoices exactly once
    {
        std::set<int> expected;
        for (const auto& c : marking::kHoldKeyChoices) expected.insert(c.vk);
        std::set<int> inGrid;
        int gridTotal = 0;
        for (const auto& row : marking::kHoldKeyRows)
        {
            for (int i = 0; i < row.count; ++i)
            {
                inGrid.insert(row.vks[i]);
                ++gridTotal;
            }
        }
        check(gridTotal == static_cast<int>(expected.size()), "grid key count matches kHoldKeyChoices with no duplicates");
        check(inGrid == expected, "grid contains exact 1-to-1 set of kHoldKeyChoices");
    }

    // 6. Drag-to-reorder lower buttons (e.g. 5th -> 2nd, 2nd -> 5th) and swap/move radial slots
    {
        marking::BatchMenuStore<TestMenu, TestSlot> store;
        store.selected = marking::kEveryModeMask;
        int uids[5] = {};
        for (int i = 0; i < 5; ++i)
        {
            TestSlot s; s.action = 10000 + i;
            check(store.Add(0, s, 32), "add lower button for reorder");
            uids[i] = store.lastIssuedUid;
        }
        // Drag 5th (index 4, uids[4]) up to 2nd (index 1, uids[1]) => after=false
        check(store.ReorderLower(0, uids[4], uids[1], false), "reorder 5th to 2nd");
        for (int m = 0; m < marking::kModeCount; ++m)
        {
            const auto& ex = store.MenuAt(0, m).extras;
            check(ex.size() == 5 && ex[0].uid == uids[0] && ex[1].uid == uids[4] &&
                  ex[2].uid == uids[1] && ex[3].uid == uids[2] && ex[4].uid == uids[3],
                  "5th button placed at index 1 across all modes");
        }
        // Drag 2nd (index 1, uids[4]) back down to 5th (index 4, uids[3]) => after=true
        check(store.ReorderLower(0, uids[4], uids[3], true), "reorder 2nd back to 5th");
        const auto& restored = store.MenuAt(0, 0).extras;
        check(restored[0].uid == uids[0] && restored[1].uid == uids[1] && restored[4].uid == uids[4],
            "2nd button placed at index 4");

        // Swap two present radial slots (0 and 2), then move 2 into missing slot 1
        store.MenuAt(0, 0).slots[0].action = 111;
        store.MenuAt(0, 0).slots[2].action = 222;
        store.MenuAt(0, 0).radialMask = 0xFF & ~(1 << 1); // dir 1 missing
        check(store.SwapOrMoveRadial(0, 0, 2), "swap radial 0 and 2");
        check(store.MenuAt(0, 0).slots[0].action == 222 && store.MenuAt(0, 0).slots[2].action == 111,
            "radial 0 and 2 swapped actions");
        check(store.SwapOrMoveRadial(0, 2, 1), "move radial 2 into missing radial 1");
        check((store.MenuAt(0, 0).radialMask & (1 << 1)) != 0 &&
              (store.MenuAt(0, 0).radialMask & (1 << 2)) == 0 &&
              store.MenuAt(0, 0).slots[1].action == 111,
              "radial moved cleanly into missing slot");
    }

    // 7. ComputeLowerDropIndex vertical mapping
    {
        check(marking::ComputeLowerDropIndex(geom, 100.0) == 0, "above first clamps to 0");
        check(marking::ComputeLowerDropIndex(geom, 155.0) == 0, "inside first returns 0");
        check(marking::ComputeLowerDropIndex(geom, 185.0) == 1, "inside second returns 1");
        check(marking::ComputeLowerDropIndex(geom, 300.0) == 1, "below last clamps to N-1");
    }

    // 8. Native Win32 MMB / X1 / X2 message decoding and keyboard+mouse trigger matching
    {
        marking::DecodedNativeMouseEvent ev{};
        check(marking::DecodeExtraMouseMessage(marking::kWmMButtonDown, 0, ev) &&
              ev.mouse == marking::kMouseMiddle && ev.vk == marking::kVkMouseMiddle && ev.isDown,
              "decode WM_MBUTTONDOWN");
        check(marking::DecodeExtraMouseMessage(marking::kWmMButtonDblClk, 0, ev) &&
              ev.mouse == marking::kMouseMiddle && ev.isDown,
              "decode WM_MBUTTONDBLCLK");
        check(marking::DecodeExtraMouseMessage(marking::kWmMButtonUp, 0, ev) &&
              ev.mouse == marking::kMouseMiddle && !ev.isDown,
              "decode WM_MBUTTONUP");
        check(marking::DecodeExtraMouseMessage(marking::kWmXButtonDown, static_cast<uintptr_t>(marking::kXButton1Flag) << 16, ev) &&
              ev.mouse == marking::kMouseX1 && ev.vk == marking::kVkMouseX1 && ev.isDown,
              "decode WM_XBUTTONDOWN X1");
        check(marking::DecodeExtraMouseMessage(marking::kWmXButtonDblClk, static_cast<uintptr_t>(marking::kXButton2Flag) << 16, ev) &&
              ev.mouse == marking::kMouseX2 && ev.vk == marking::kVkMouseX2 && ev.isDown,
              "decode WM_XBUTTONDBLCLK X2");
        check(marking::DecodeExtraMouseMessage(marking::kWmXButtonUp, static_cast<uintptr_t>(marking::kXButton2Flag) << 16, ev) &&
              ev.mouse == marking::kMouseX2 && !ev.isDown,
              "decode WM_XBUTTONUP X2");
        check(!marking::DecodeExtraMouseMessage(0x0204u /* WM_RBUTTONDOWN */, 0, ev),
              "ignore WM_RBUTTONDOWN in extra mouse hook");

        const std::vector<marking::TriggerBinding> triggers = {
            {marking::kMouseRight, marking::kModNone, 0},
            {marking::kMouseMiddle, marking::kModNone, 'X'},
            {marking::kMouseX1, marking::kModNone, 'Z'},
            {marking::kMouseX2, marking::kModCtrl, 'Q'}
        };
        const std::vector<bool> enabled = {true, true, true, true};
        auto noKeys = [](int) { return false; };
        check(marking::FindBestTriggerMatch(triggers, enabled, marking::kMouseMiddle, marking::kModNone, noKeys) == -1,
              "plain MMB passes through when only X+MMB is bound");
        check(marking::FindBestTriggerMatch(triggers, enabled, marking::kMouseMiddle, marking::kModNone,
              [](int vk) { return vk == 'X'; }) == 1,
              "X+MMB matches shortcut 1");
        check(marking::FindBestTriggerMatch(triggers, enabled, marking::kMouseX1, marking::kModNone,
              [](int vk) { return vk == 'Z'; }) == 2,
              "Z+X1 matches shortcut 2");
        check(marking::FindBestTriggerMatch(triggers, enabled, marking::kMouseX2, marking::kModCtrl,
              [](int vk) { return vk == 'Q'; }) == 3,
              "Ctrl+Q+X2 matches shortcut 3");
    }

    if (failures)
    {
        std::printf("command_drag_and_preview_test FAILED (%d)\n", failures);
        return 1;
    }
    std::printf("command_drag_and_preview_test PASSED\n");
    return 0;
}
