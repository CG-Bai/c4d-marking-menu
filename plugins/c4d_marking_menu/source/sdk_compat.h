#ifndef MARKING_SDK_COMPAT_H
#define MARKING_SDK_COMPAT_H
#include "c4d.h"
#include "operatingsystem.h"

// The Cinema API moved into its own namespace with the 2025 SDK.
#if API_VERSION >= 2024900
#define MARKING_CINEMA_SCOPE cinema::
#else
namespace cinema {}
#define MARKING_CINEMA_SCOPE
#endif

#if API_VERSION < 2024000
// Maxon corrected this constant's spelling in the 2024 API.
#define MENURESOURCE_SEPARATOR MENURESOURCE_SEPERATOR
#endif

namespace marking
{
inline void HostCommandInventory(
    MARKING_CINEMA_SCOPE BaseContainer& inventory)
{
#if API_VERSION < 2024000
    if (C4DOS.Ge && C4DOS.Ge->CreateCommandLayoutList)
        C4DOS.Ge->CreateCommandLayoutList(inventory,false);
#else
    if (MARKING_CINEMA_SCOPE C4DOS_Ge && MARKING_CINEMA_SCOPE C4DOS_Ge->CreateCommandLayoutList)
        MARKING_CINEMA_SCOPE C4DOS_Ge->CreateCommandLayoutList(inventory,false);
#endif
}
}

#endif
