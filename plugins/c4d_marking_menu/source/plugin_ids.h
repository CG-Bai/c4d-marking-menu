#ifndef MARKING_PLUGIN_IDS_H
#define MARKING_PLUGIN_IDS_H

namespace marking
{
inline constexpr const char* kPluginVersion = "0.15.0";

// Primary CommandData & WorldPluginData ID assigned on Maxon PluginCafe.
inline constexpr int kSettingsId = 1075310;

// Pre-v0.15.0 local development ID, checked read-only once for seamless migration.
inline constexpr int kLegacySettingsId = 1000001;

// Internal SceneHookData and MessageData registration IDs.
// Generate two additional IDs on Maxon PluginCafe to replace 1000002 / 1000003 if distributing publicly.
inline constexpr int kSceneHookId = 1000002;
inline constexpr int kDispatcherId = 1000003;

inline constexpr int kSchema = 11;
// RMB dispatch needs interaction priority >= 2000 in some C4D tools (Maxon forum topic 14149).
inline constexpr int kInteractionPriority = 2500;
}

#endif
