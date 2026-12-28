// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_TRIGGER_BINDING_H
#define MARKING_TRIGGER_BINDING_H
#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

namespace marking
{
enum TriggerMouse : int
{
    kMouseRight = 0,
    kMouseMiddle = 1,
    kMouseX1 = 2,
    kMouseX2 = 3,
    kMouseCount = 4
};

enum TriggerModifier : int
{
    kModNone = 0,
    kModCtrl = 1,
    kModShift = 2,
    kModAlt = 4,
    kModAll = 7
};

struct HoldKeyChoice
{
    int vk;
    const char* label;
};

inline constexpr HoldKeyChoice kHoldKeyChoices[] = {
    {0, ""},
    {'A', "A"}, {'B', "B"}, {'C', "C"}, {'D', "D"}, {'E', "E"}, {'F', "F"}, {'G', "G"},
    {'H', "H"}, {'I', "I"}, {'J', "J"}, {'K', "K"}, {'L', "L"}, {'M', "M"}, {'N', "N"},
    {'O', "O"}, {'P', "P"}, {'Q', "Q"}, {'R', "R"}, {'S', "S"}, {'T', "T"}, {'U', "U"},
    {'V', "V"}, {'W', "W"}, {'X', "X"}, {'Y', "Y"}, {'Z', "Z"},
    {'0', "0"}, {'1', "1"}, {'2', "2"}, {'3', "3"}, {'4', "4"},
    {'5', "5"}, {'6', "6"}, {'7', "7"}, {'8', "8"}, {'9', "9"},
    {0x20, "Space"}, {0x09, "Tab"}, {0xC0, "~"},
    {0x70, "F1"}, {0x71, "F2"}, {0x72, "F3"}, {0x73, "F4"},
    {0x74, "F5"}, {0x75, "F6"}, {0x76, "F7"}, {0x77, "F8"},
    {0x78, "F9"}, {0x79, "F10"}, {0x7A, "F11"}, {0x7B, "F12"},
    {0xBD, "-"}, {0xBB, "="}, {0xDB, "["}, {0xDD, "]"},
    {0xDC, "\\"}, {0xBA, ";"}, {0xDE, "'"}, {0xBC, ","}, {0xBE, "."}, {0xBF, "/"}
};

struct HoldKeyRow
{
    int count;
    int vks[13];
};

// Compact 5-row QWERTY layout covering all 62 kHoldKeyChoices without a giant dropdown.
inline constexpr HoldKeyRow kHoldKeyRows[5] = {
    {13, {0, 0x70, 0x71, 0x72, 0x73, 0x74, 0x75, 0x76, 0x77, 0x78, 0x79, 0x7A, 0x7B}},
    {13, {0xC0, '1', '2', '3', '4', '5', '6', '7', '8', '9', '0', 0xBD, 0xBB}},
    {13, {0x09, 'Q', 'W', 'E', 'R', 'T', 'Y', 'U', 'I', 'O', 'P', 0xDB, 0xDD}},
    {12, {'A', 'S', 'D', 'F', 'G', 'H', 'J', 'K', 'L', 0xBA, 0xDE, 0xDC, 0}},
    {11, {'Z', 'X', 'C', 'V', 'B', 'N', 'M', 0xBC, 0xBE, 0xBF, 0x20, 0, 0}}
};

inline bool ValidHoldKeyVk(int vk)
{
    for (const auto& choice : kHoldKeyChoices)
        if (choice.vk == vk) return true;
    return false;
}

inline const char* HoldKeyLabel(int vk)
{
    for (const auto& choice : kHoldKeyChoices)
        if (choice.vk == vk) return choice.label;
    return "";
}

inline const char* MouseTriggerLabel(int mouse, bool chinese)
{
    switch (mouse)
    {
        case kMouseMiddle: return chinese ? "中键" : "MMB";
        case kMouseX1: return chinese ? "鼠标侧键1" : "Mouse X1";
        case kMouseX2: return chinese ? "鼠标侧键2" : "Mouse X2";
        default: return chinese ? "右键" : "RMB";
    }
}

struct TriggerBinding
{
    int mouse = kMouseRight;
    int modifiers = kModNone;
    int holdKeyVk = 0;

    bool operator==(const TriggerBinding& other) const
    {
        return mouse == other.mouse && modifiers == other.modifiers && holdKeyVk == other.holdKeyVk;
    }
    bool operator!=(const TriggerBinding& other) const { return !(*this == other); }
};

inline TriggerBinding NormalizeTrigger(TriggerBinding t)
{
    if (t.mouse < 0 || t.mouse >= kMouseCount) t.mouse = kMouseRight;
    t.modifiers &= kModAll;
    if (!ValidHoldKeyVk(t.holdKeyVk)) t.holdKeyVk = 0;
    return t;
}

inline bool IsPlainRightClick(const TriggerBinding& t)
{
    return t.mouse == kMouseRight && t.modifiers == kModNone && t.holdKeyVk == 0;
}

inline std::string FormatTriggerBinding(const TriggerBinding& raw, bool chinese)
{
    const TriggerBinding t = NormalizeTrigger(raw);
    std::string result;
    const auto append = [&](const char* part) {
        if (!part || !*part) return;
        if (!result.empty()) result += "+";
        result += part;
    };
    if (t.modifiers & kModCtrl) append("Ctrl");
    if (t.modifiers & kModShift) append("Shift");
    if (t.modifiers & kModAlt) append("Alt");
    if (t.holdKeyVk) append(HoldKeyLabel(t.holdKeyVk));
    append(MouseTriggerLabel(t.mouse, chinese));
    return result;
}

inline int TriggerSpecificity(const TriggerBinding& t)
{
    int modCount = ((t.modifiers & kModCtrl) ? 1 : 0) +
        ((t.modifiers & kModShift) ? 1 : 0) +
        ((t.modifiers & kModAlt) ? 1 : 0);
    return (t.holdKeyVk ? 100 : 0) + modCount * 10;
}

template<class IsKeyDown>
bool TriggerMatches(const TriggerBinding& raw, int activeMouse, int activeModifiers, IsKeyDown isKeyDown)
{
    const TriggerBinding t = NormalizeTrigger(raw);
    if (t.mouse != activeMouse) return false;
    if (t.modifiers != (activeModifiers & kModAll)) return false;
    if (t.holdKeyVk != 0 && !isKeyDown(t.holdKeyVk)) return false;
    return true;
}

template<class IsKeyDown>
int FindBestTriggerMatch(const std::vector<TriggerBinding>& triggers, const std::vector<bool>& enabled,
    int activeMouse, int activeModifiers, IsKeyDown isKeyDown)
{
    int bestIndex = -1;
    int bestScore = -1;
    const size_t count = std::min(triggers.size(), enabled.size());
    for (size_t i = 0; i < count; ++i)
    {
        if (!enabled[i]) continue;
        if (!TriggerMatches(triggers[i], activeMouse, activeModifiers, isKeyDown)) continue;
        const int score = TriggerSpecificity(triggers[i]);
        if (score > bestScore)
        {
            bestScore = score;
            bestIndex = static_cast<int>(i);
        }
    }
    return bestIndex;
}

// Window-aware trigger matcher: prefers higher trigger specificity first, then narrower window scope
// (e.g., a Node Editor-specific RMB set overrides an All-Windows RMB set inside Node Editor).
template<class IsKeyDown>
int FindBestTriggerMatchForWindow(const std::vector<TriggerBinding>& triggers,
    const std::vector<bool>& enabled,
    const std::vector<int>& setWindowMasks,
    int activeWindowBit,
    int activeMouse,
    int activeModifiers,
    IsKeyDown isKeyDown)
{
    int bestIndex = -1;
    int bestScore = -1;
    const size_t count = std::min({triggers.size(), enabled.size(), setWindowMasks.size()});
    for (size_t i = 0; i < count; ++i)
    {
        if (!enabled[i]) continue;
        const int mask = setWindowMasks[i] & 0xFFFF;
        if (activeWindowBit != 0 && (mask & activeWindowBit) == 0) continue;
        if (!TriggerMatches(triggers[i], activeMouse, activeModifiers, isKeyDown)) continue;
        int bits = 0;
        for (int m = mask; m != 0; m &= (m - 1)) ++bits;
        const int winSpec = bits > 0 ? (17 - bits) : 0;
        const int score = TriggerSpecificity(triggers[i]) * 32 + winSpec;
        if (score > bestScore)
        {
            bestScore = score;
            bestIndex = static_cast<int>(i);
        }
    }
    return bestIndex;
}

inline TriggerBinding DefaultTriggerForIndex(int index)
{
    if (index == 0) return {kMouseRight, kModNone, 0};
    if (index == 1) return {kMouseRight, kModCtrl, 0};
    if (index == 2) return {kMouseRight, kModShift, 0};
    static constexpr int kFallbackKeys[] = {'X', 'Z', 'C', 'V', 'Q', 'G', 'F', 'B', 0xC0, '1', '2', '3', '4'};
    const int k = index - 3;
    if (k >= 0 && k < static_cast<int>(sizeof(kFallbackKeys) / sizeof(kFallbackKeys[0])))
        return {kMouseRight, kModNone, kFallbackKeys[k]};
    return {kMouseX2, kModNone, 0};
}

inline TriggerBinding SuggestNextTrigger(const std::vector<TriggerBinding>& existing, bool preferPlainRight = false)
{
    if (preferPlainRight)
    {
        const TriggerBinding plain{kMouseRight, kModNone, 0};
        if (std::find(existing.begin(), existing.end(), plain) == existing.end()) return plain;
        const TriggerBinding ctrl{kMouseRight, kModCtrl, 0};
        if (std::find(existing.begin(), existing.end(), ctrl) == existing.end()) return ctrl;
        const TriggerBinding shift{kMouseRight, kModShift, 0};
        if (std::find(existing.begin(), existing.end(), shift) == existing.end()) return shift;
    }
    const TriggerBinding candidates[] = {
        {kMouseRight, kModNone, 'X'},
        {kMouseRight, kModNone, 'Z'},
        {kMouseRight, kModNone, 'C'},
        {kMouseRight, kModNone, 'V'},
        {kMouseRight, kModNone, 'Q'},
        {kMouseRight, kModNone, 0xC0},
        {kMouseX2, kModNone, 0},
        {kMouseX1, kModNone, 0},
        {kMouseRight, kModCtrl, 'X'},
        {kMouseRight, kModShift, 'X'},
        {kMouseRight, kModCtrl | kModShift, 0},
        {kMouseMiddle, kModCtrl, 0},
        {kMouseMiddle, kModShift, 0},
        {kMouseRight, kModNone, 'F'},
        {kMouseRight, kModNone, 'G'},
        {kMouseRight, kModNone, 'B'}
    };
    for (const auto& candidate : candidates)
    {
        if (std::find(existing.begin(), existing.end(), candidate) == existing.end()) return candidate;
    }
    return {kMouseRight, kModNone, 'X'};
}
}
#endif
