// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_NATIVE_MOUSE_HOOK_H
#define MARKING_NATIVE_MOUSE_HOOK_H

#include "trigger_binding.h"
#include <cstdint>

namespace marking
{

// Win32 message & virtual-key constants kept self-contained so pure unit tests
// can compile and verify decoding logic without requiring <windows.h>.
inline constexpr unsigned int kWmMButtonDown   = 0x0207u;
inline constexpr unsigned int kWmMButtonUp     = 0x0208u;
inline constexpr unsigned int kWmMButtonDblClk = 0x0209u;
inline constexpr unsigned int kWmXButtonDown   = 0x020Bu;
inline constexpr unsigned int kWmXButtonUp     = 0x020Cu;
inline constexpr unsigned int kWmXButtonDblClk = 0x020Du;

inline constexpr unsigned int kXButton1Flag = 0x0001u;
inline constexpr unsigned int kXButton2Flag = 0x0002u;

inline constexpr int kVkMouseMiddle = 0x04; // VK_MBUTTON
inline constexpr int kVkMouseX1     = 0x05; // VK_XBUTTON1
inline constexpr int kVkMouseX2     = 0x06; // VK_XBUTTON2

struct DecodedNativeMouseEvent
{
    int mouse = -1;       // kMouseMiddle, kMouseX1, kMouseX2
    int vk = 0;           // VK_MBUTTON, VK_XBUTTON1, VK_XBUTTON2
    bool isDown = false;  // true for *DOWN / *DBLCLK, false for *UP
};

inline bool DecodeExtraMouseMessage(unsigned int message, uintptr_t wParam, DecodedNativeMouseEvent& out)
{
    out = {};
    switch (message)
    {
        case kWmMButtonDown:
        case kWmMButtonDblClk:
            out = {kMouseMiddle, kVkMouseMiddle, true};
            return true;
        case kWmMButtonUp:
            out = {kMouseMiddle, kVkMouseMiddle, false};
            return true;
        case kWmXButtonDown:
        case kWmXButtonDblClk:
        case kWmXButtonUp:
        {
            const unsigned int xbtn = static_cast<unsigned int>((wParam >> 16) & 0xFFFFu);
            const bool isDown = (message != kWmXButtonUp);
            if (xbtn == kXButton1Flag)
            {
                out = {kMouseX1, kVkMouseX1, isDown};
                return true;
            }
            if (xbtn == kXButton2Flag)
            {
                out = {kMouseX2, kVkMouseX2, isDown};
                return true;
            }
            return false;
        }
        default:
            return false;
    }
}

inline int VirtualKeyForTriggerMouse(int triggerMouse)
{
    switch (triggerMouse)
    {
        case kMouseMiddle: return kVkMouseMiddle;
        case kMouseX1:     return kVkMouseX1;
        case kMouseX2:     return kVkMouseX2;
        default:           return 0x02; // VK_RBUTTON
    }
}

} // namespace marking

#endif
