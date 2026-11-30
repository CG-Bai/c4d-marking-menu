#ifndef MARKING_CONFIGURATION_FILE_H
#define MARKING_CONFIGURATION_FILE_H
#include "settings_model.h"
#include "c4d_file.h"
namespace marking
{
constexpr Int32 kConfigurationFileId = 0x4D4D4346, kConfigurationFileVersion = 1;
inline Bool EncodedSlotValid(const BaseContainer& bc, Int32 schema, Bool child = false)
{
    if (bc.GetType(1) != DA_LONG) return false;
    const Int32 action = bc.GetInt32(1), count = schema >= 4 ? bc.GetInt32(8) : 0;
    if ((action < kObject && (child || !IsSubmenu(action))) || action == kCustom || count < 0 || count > kMaxSubmenuButtons || (child && count)) return false;
    if (bc.GetString(3).GetLength() > 512 || bc.GetString(4).GetLength() > 512) return false;
    for (Int32 i = 0; i < count; ++i)
    {
        const BaseContainer* item = bc.GetContainerInstance(100 + i);
        if (!item || !EncodedSlotValid(*item, schema, true)) return false;
    }
    return true;
}
inline Bool EncodedProfileValid(const BaseContainer& bc, Int32 schema)
{
    const Int32 count = schema == 1 ? 0 : bc.GetInt32(2);
    if (count < 0 || count > kMaxExtraButtons) return false;
    for (Int32 i = 0; i < 8 + count; ++i)
    {
        const BaseContainer* slot = bc.GetContainerInstance(i < 8 ? 100 + i : 200 + i - 8);
        if (!slot || !EncodedSlotValid(*slot, schema)) return false;
    }
    return true;
}
inline Bool EncodedConfigurationValid(const BaseContainer& bc)
{
    const Int32 schema = bc.GetInt32(1);
    if (bc.GetType(1) != DA_LONG || schema < 1 || schema > kSchema) return false;
    const Bool legacyBanks = (schema >= 7 && schema <= 9) || schema >= 11;
    for (Int32 mode = 0; mode < (legacyBanks ? (schema >= 8 && schema <= 9 ? kConfigurationModeCount : kModeCount) : 1); ++mode)
    {
        const BaseContainer* bank = legacyBanks ? bc.GetContainerInstance(100 + mode) : &bc;
        if (!bank) return false;
        for (Int32 p = 0; p < 3; ++p)
        {
            const BaseContainer* profile = bank->GetContainerInstance(100 + p);
            if (!profile || !EncodedProfileValid(*profile, schema)) return false;
        }
    }
    const Int32 count = schema >= 7 ? bc.GetInt32(20) : 0;
    if (count < 0 || count > kMaxLibraryMenus) return false;
    for (Int32 i = 0; i < count; ++i)
    {
        const BaseContainer* menu = bc.GetContainerInstance(500 + i);
        if (!menu || !IsSubmenu(menu->GetInt32(1)) || !EncodedSlotValid(*menu, schema)) return false;
    }
    return true;
}
inline Bool LoadSavedConfiguration(Settings& result)
{
    if (const BaseContainer* stored = GetWorldPluginData(kSettingsId))
    {
        if (EncodedConfigurationValid(*stored))
        {
            Decode(*stored, result);
            return true;
        }
    }
    // Seamless one-time upgrade from pre-v0.15.0 local development ID 1000001.
    // Validate the full container structure first so unrelated plugins' data is never misread.
    if (kLegacySettingsId != kSettingsId)
    {
        if (const BaseContainer* legacy = GetWorldPluginData(kLegacySettingsId))
        {
            if (EncodedConfigurationValid(*legacy))
            {
                Decode(*legacy, result);
                BaseContainer migrated; Encode(result, migrated);
                if (SetWorldPluginData(kSettingsId, migrated, false)) SaveWorldPreferences();
                return true;
            }
        }
    }
    return false;
}
inline Bool ExportConfiguration(const Filename& path, const Settings& settings)
{
    BaseContainer data; Encode(settings, data);
    if (!EncodedConfigurationValid(data)) return false;
    AutoAlloc<HyperFile> file;
    if (!file || !file->Open(kConfigurationFileId, path, FILEOPEN::WRITE, FILEDIALOG::NONE)) return false;
    const Bool written = file->WriteInt32(kConfigurationFileVersion) && file->WriteContainer(data);
    return file->Close() && written;
}
inline Bool ImportConfiguration(const Filename& path, Settings& result)
{
    AutoAlloc<BaseFile> size;
    if (!size || !size->Open(path, FILEOPEN::READ, FILEDIALOG::NONE)) return false;
    const Int64 bytes = size->GetLength(); size->Close();
    if (bytes <= 0 || bytes > 64 * 1024 * 1024) return false;
    AutoAlloc<HyperFile> file;
    if (!file || !file->Open(kConfigurationFileId, path, FILEOPEN::READ, FILEDIALOG::NONE)) return false;
    Int32 version = 0; BaseContainer data;
    const Bool read = file->ReadInt32(&version) && version == kConfigurationFileVersion && file->ReadContainer(&data, true);
    const Bool closed = file->Close();
    if (!read || !closed || !EncodedConfigurationValid(data)) return false;
    Settings imported; Decode(data, imported); result = imported; return true;
}
}
#endif
