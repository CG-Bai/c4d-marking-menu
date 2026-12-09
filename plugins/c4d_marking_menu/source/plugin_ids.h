// SPDX-License-Identifier: GPL-3.0-or-later
// Copyright (C) 2026 白岛主很优秀 (baibai)
// This file is part of C4D Marking Menu, licensed under the GNU General Public License v3.0.

#ifndef MARKING_PLUGIN_IDS_H
#define MARKING_PLUGIN_IDS_H

namespace marking
{
inline constexpr const char* kPluginVersion = "0.22.0";
inline constexpr const char* kPluginLicense = "GPL-3.0";

// Official unique Plugin IDs assigned on Maxon PluginCafe to 白岛主很优秀:
// - c4d_marking_menu (CommandData & WorldPluginData): 1075310
// - kSceneHookId     (SceneHookData viewport RMB):    1075321
// - kDispatcherId    (MessageData main-thread exec):  1075322
inline constexpr int kSettingsId = 1075310;
inline constexpr int kSceneHookId = 1075321;
inline constexpr int kDispatcherId = 1075322;

// Pre-v0.15.0 local development ID, checked read-only once for seamless preference migration.
inline constexpr int kLegacySettingsId = 1000001;

inline constexpr int kSchema = 12;
// RMB dispatch needs interaction priority >= 2000 in some C4D tools (Maxon forum topic 14149).
inline constexpr int kInteractionPriority = 2500;
}

#endif
