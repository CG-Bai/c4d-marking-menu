// SPDX-License-Identifier: GPL-3.0-or-later
#ifndef MARKING_COMMAND_DRAG_H
#define MARKING_COMMAND_DRAG_H
#include <cstdint>
#include <cstring>
#include <string_view>

namespace marking
{
struct DroppedCommand
{
    int commandId = 0;
    int subId = 0;
    bool valid() const { return commandId > 0; }
};

// Pure helpers shared with standalone unit tests (no Cinema 4D SDK headers required).
inline bool IsLikelyCanonicalUserPointer(std::uint64_t q)
{
    // On 64-bit Windows user-mode pointers are >= 4 GB or in canonical user space (<= 0x00007FFFFFFFFFFF)
    // with non-zero upper 32 bits, or low-4GB pointers checked separately via OS readability.
    return (q >> 32) != 0 && (q >> 48) == 0;
}

inline int ParseCommandIdText(std::string_view text)
{
    if (text.empty()) return 0;
    constexpr std::string_view prefix = "PLUGIN_CMD_";
    if (text.size() > prefix.size() && text.substr(0, prefix.size()) == prefix)
        text.remove_prefix(prefix.size());
    std::int64_t value = 0;
    bool anyDigit = false;
    for (char c : text)
    {
        if (c < '0' || c > '9') return 0;
        anyDigit = true;
        value = value * 10 + (c - '0');
        if (value > 0x7FFFFFFF) return 0;
    }
    return anyDigit ? static_cast<int>(value) : 0;
}

// Scans a safely-readable byte buffer for an aligned Int32 command ID, skipping
// 8-byte aligned 64-bit pointers so the low 32 bits of a pointer are never
// mistaken for a command ID.
template<class Validator, class PtrReadable>
inline int ScanReadableBufferForCommandId(const void* ptr, std::size_t readableBytes,
    Validator&& isValidCommand, PtrReadable&& isPtrReadable)
{
    if (!ptr || readableBytes < sizeof(std::int32_t)) return 0;
    const auto* bytes = static_cast<const std::uint8_t*>(ptr);
    const std::size_t limit = readableBytes < 96 ? readableBytes : 96;

    // Pass 1: check offset 0 directly if not a 64-bit pointer (covers Int32* and {Int32 id; ...}).
    if (limit >= sizeof(std::int32_t))
    {
        bool firstIsPtr = false;
        if (limit >= sizeof(std::uint64_t))
        {
            std::uint64_t q0 = 0;
            std::memcpy(&q0, bytes, sizeof(q0));
            if (IsLikelyCanonicalUserPointer(q0) && isPtrReadable(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(q0)), 4))
                firstIsPtr = true;
        }
        if (!firstIsPtr)
        {
            std::int32_t v0 = 0;
            std::memcpy(&v0, bytes, sizeof(v0));
            if (isValidCommand(v0)) return v0;
        }
    }

    // Pass 2: scan subsequent aligned 32-bit fields, skipping 8-byte aligned live pointers.
    for (std::size_t off = 0; off + sizeof(std::int32_t) <= limit; off += sizeof(std::int32_t))
    {
        if ((off & 7u) == 0 && off + sizeof(std::uint64_t) <= limit)
        {
            std::uint64_t q = 0;
            std::memcpy(&q, bytes + off, sizeof(q));
            if (IsLikelyCanonicalUserPointer(q) && isPtrReadable(reinterpret_cast<const void*>(static_cast<std::uintptr_t>(q)), 4))
            {
                off += sizeof(std::int32_t); // skip both halves of this 64-bit pointer
                continue;
            }
        }
        if (off == 0) continue;
        std::int32_t v = 0;
        std::memcpy(&v, bytes + off, sizeof(v));
        if (isValidCommand(v)) return v;
    }
    return 0;
}
} // namespace marking

#ifdef C4D_H__
#include "sdk_compat.h"
#include "settings_model.h"
#include "command_search.h"
#if defined(_WIN32)
#ifndef NOMINMAX
#define NOMINMAX
#endif
#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef DrawText
#undef DrawText
#endif
#endif

namespace marking
{
using namespace cinema;
inline Bool IsValidDroppedCommandId(Int32 id)
{
    if (id <= 0 || id == 100004788 || IsToolHistoryCommand(id)) return false;
    return CleanCommandName(GetCommandName(id)).IsPopulated();
}

inline std::size_t SafeReadableBytes(const void* ptr, std::size_t maxBytes = 128)
{
    if (!ptr) return 0;
#if defined(_WIN32)
    const auto addr = reinterpret_cast<std::uintptr_t>(ptr);
    if (addr < 0x10000u) return 0;
    MEMORY_BASIC_INFORMATION mbi{};
    if (!VirtualQuery(ptr, &mbi, sizeof(mbi))) return 0;
    if (mbi.State != MEM_COMMIT) return 0;
    const DWORD prot = mbi.Protect & 0xFFu;
    if ((mbi.Protect & (PAGE_GUARD | PAGE_NOACCESS)) != 0) return 0;
    const bool readable = prot == PAGE_READONLY || prot == PAGE_READWRITE ||
        prot == PAGE_WRITECOPY || prot == PAGE_EXECUTE_READ ||
        prot == PAGE_EXECUTE_READWRITE || prot == PAGE_EXECUTE_WRITECOPY;
    if (!readable) return 0;
    const auto base = reinterpret_cast<std::uintptr_t>(mbi.BaseAddress);
    const auto end = base + mbi.RegionSize;
    if (addr < base || addr >= end) return 0;
    const std::size_t avail = static_cast<std::size_t>(end - addr);
    return avail < maxBytes ? avail : maxBytes;
#else
    (void)maxBytes;
    return 0;
#endif
}

inline Bool IsCommandDragType(Int32 dragType)
{
    return dragType == DRAGTYPE_COMMAND || dragType == DRAGTYPE_CMDPALETTE || dragType == DRAGTYPE_ICON;
}

inline Bool ExtractCommandFromString(const String& str, DroppedCommand& out)
{
    if (!str.IsPopulated()) return false;
    const Int32 nativeId = NativeCommandId(str);
    if (IsValidDroppedCommandId(nativeId))
    {
        out = {nativeId, 0};
        return true;
    }
    const std::string utf8 = ToUtf8StdString(str);
    const Int32 parsed = ParseCommandIdText(utf8);
    if (IsValidDroppedCommandId(parsed))
    {
        out = {parsed, 0};
        return true;
    }
    return false;
}

inline Bool ExtractCommandFromContainer(const BaseContainer& bc, DroppedCommand& out, Int32 depth = 0, Bool isDragMsg = false);

inline Bool ExtractCommandFromGeData(const GeData& data, DroppedCommand& out, Int32 depth = 0)
{
    if (depth > 8) return false;
    switch (data.GetType())
    {
        case DA_LONG:
        {
            const Int32 v = data.GetInt32();
            if (IsValidDroppedCommandId(v)) { out = {v, 0}; return true; }
            return false;
        }
        case DA_LLONG:
        {
            const Int64 v = data.GetInt64();
            if (v > 0 && v <= 0x7FFFFFFF && IsValidDroppedCommandId(static_cast<Int32>(v)))
            {
                out = {static_cast<Int32>(v), 0};
                return true;
            }
            return false;
        }
        case DA_STRING:
            return ExtractCommandFromString(data.GetString(), out);
        case DA_CONTAINER:
            if (const BaseContainer* sub = data.GetContainer())
                return ExtractCommandFromContainer(*sub, out, depth + 1, false);
            return false;
        default:
            return false;
    }
}

inline Bool ExtractCommandFromContainer(const BaseContainer& bc, DroppedCommand& out, Int32 depth, Bool isDragMsg)
{
    if (depth > 8) return false;

    // 1. Check high-signal known keys first.
    const Int32 knownKeys[] = {MENURESOURCE_COMMAND, SHORTCUT_PLUGINID, BFM_DRAG_DATA_NEW, BFM_DRAG_DATA_};
    for (Int32 key : knownKeys)
    {
        if (const GeData* d = bc.GetDataPointer(key))
            if (ExtractCommandFromGeData(*d, out, depth + 1)) return true;
    }

    // 2. Browse container entries, skipping drag-message coordinate/state fields at top level.
    BaseContainer copy = bc;
    BrowseContainer browse(&copy);
    Int32 id = 0;
    GeData* data = nullptr;
    while (browse.GetNext(&id, &data))
    {
        if (!data) continue;
        if (isDragMsg && (id == BFM_DRAG_SCREENX || id == BFM_DRAG_SCREENY || id == BFM_DRAG_FINISHED ||
            id == BFM_DRAG_PRIVATE || id == BFM_DRAG_LOST || id == BFM_DRAG_TYPE_NEW || id == BFM_DRAG_ESC))
            continue;
        if (ExtractCommandFromGeData(*data, out, depth + 1)) return true;
    }

    // 3. Fallback: container ID itself (only for nested non-message containers).
    if (!isDragMsg && IsValidDroppedCommandId(bc.GetId()))
    {
        out = {bc.GetId(), 0};
        return true;
    }
    return false;
}

inline Bool IsKnownNonCommandDragType(Int32 dragType)
{
    if (dragType == DRAGTYPE_FILES || dragType == DRAGTYPE_ATOMARRAY || dragType == DRAGTYPE_DESCID ||
        dragType == DRAGTYPE_FILENAME_IMAGE || dragType == DRAGTYPE_FILENAME_SCENE ||
        dragType == DRAGTYPE_FILENAME_OTHER || dragType == DRAGTYPE_RGB ||
        dragType == DRAGTYPE_RGB_ARRAY || dragType == DRAGTYPE_RGBA_ARRAY)
        return true;
    // Exclude Asset Browser (200001016) and XPresso GVNode (400007000..400007003) drag types.
    if (dragType == 200001016 || (dragType >= 400007000 && dragType <= 400007003))
        return true;
    return false;
}

inline Bool ExtractCommandFromDragPayload(Int32 dragType, void* dragObject, const BaseContainer& msg, DroppedCommand& out)
{
    out = DroppedCommand{};
    if (IsKnownNonCommandDragType(dragType)) return false;

    // Step 1: Safe BaseContainer / GeData extraction from msg (no raw pointer deref).
    if (ExtractCommandFromContainer(msg, out, 0, true)) return true;

    if (!dragObject)
    {
        // Try BFM_DRAG_DATA_NEW / BFM_DRAG_DATA_ void pointer if GetDragObject returned nullptr.
        if (const GeData* d = msg.GetDataPointer(BFM_DRAG_DATA_NEW); d && d->GetType() == DA_VOID)
            dragObject = const_cast<void*>(d->GetVoid());
        else if (const GeData* d2 = msg.GetDataPointer(BFM_DRAG_DATA_); d2 && d2->GetType() == DA_VOID)
            dragObject = const_cast<void*>(d2->GetVoid());
    }
    if (!dragObject) return false;

    // Step 2a: Integer command ID cast directly into void* (e.g., (void*)(Int)cmdId).
    const auto raw = reinterpret_cast<std::uintptr_t>(dragObject);
    const std::size_t avail = SafeReadableBytes(dragObject, 128);
    if (avail == 0)
    {
        if (raw > 0 && raw <= 0x7FFFFFFFu)
        {
            const Int32 candidate = static_cast<Int32>(raw);
            if (IsValidDroppedCommandId(candidate))
            {
                out = {candidate, 0};
                return true;
            }
        }
        return false;
    }

    // Only scan raw memory structs for command-related drag types.
    if (!IsCommandDragType(dragType)) return false;

    // Step 2b: Readable memory buffer (Int32*, small command drag struct, or palette item struct).
    const auto ptrCheck = [](const void* p, std::size_t n) -> bool { return SafeReadableBytes(p, n) >= n; };
    const int direct = ScanReadableBufferForCommandId(dragObject, avail, IsValidDroppedCommandId, ptrCheck);
    if (direct > 0)
    {
        out = {direct, 0};
        return true;
    }

    // Step 2c: Bounded 1- and 2-level pointer indirection (e.g., wrapper or internal container struct).
    const auto* bytes = static_cast<const std::uint8_t*>(dragObject);
    const std::size_t ptrScanLimit = avail < 48 ? avail : 48;
    for (std::size_t off = 0; off + sizeof(std::uint64_t) <= ptrScanLimit; off += sizeof(std::uint64_t))
    {
        std::uint64_t q = 0;
        std::memcpy(&q, bytes + off, sizeof(q));
        if (!IsLikelyCanonicalUserPointer(q)) continue;
        const void* inner = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(q));
        const std::size_t innerAvail = SafeReadableBytes(inner, 96);
        if (innerAvail < sizeof(std::int32_t)) continue;
        const int nested = ScanReadableBufferForCommandId(inner, innerAvail, IsValidDroppedCommandId, ptrCheck);
        if (nested > 0)
        {
            out = {nested, 0};
            return true;
        }
        const auto* innerBytes = static_cast<const std::uint8_t*>(inner);
        const std::size_t hop2Limit = innerAvail < 32 ? innerAvail : 32;
        for (std::size_t off2 = 0; off2 + sizeof(std::uint64_t) <= hop2Limit; off2 += sizeof(std::uint64_t))
        {
            std::uint64_t q2 = 0;
            std::memcpy(&q2, innerBytes + off2, sizeof(q2));
            if (!IsLikelyCanonicalUserPointer(q2)) continue;
            const void* inner2 = reinterpret_cast<const void*>(static_cast<std::uintptr_t>(q2));
            const std::size_t inner2Avail = SafeReadableBytes(inner2, 96);
            if (inner2Avail < sizeof(std::int32_t)) continue;
            const int nested2 = ScanReadableBufferForCommandId(inner2, inner2Avail, IsValidDroppedCommandId, ptrCheck);
            if (nested2 > 0)
            {
                out = {nested2, 0};
                return true;
            }
        }
    }

    // Diagnostic trace (throttled) if C4D sends an unexpected internal drag layout.
    static Int32 lastLoggedType = 0;
    static std::uintptr_t lastLoggedPtr = 0;
    if (dragType != lastLoggedType || raw != lastLoggedPtr)
    {
        lastLoggedType = dragType;
        lastLoggedPtr = raw;
        const GeData* dNew = msg.GetDataPointer(BFM_DRAG_DATA_NEW);
        const GeData* dOld = msg.GetDataPointer(BFM_DRAG_DATA_);
        GePrint(String("[C4D Marking Menu] Unparsed command drag: type=") + String::IntToString(dragType) +
            String(" dataNewType=") + String::IntToString(dNew ? dNew->GetType() : -1) +
            String(" dataOldType=") + String::IntToString(dOld ? dOld->GetType() : -1) +
            String(" readable=") + String::IntToString(static_cast<Int32>(avail)));
    }
    return false;
}

template<class Host>
inline Bool ExtractDraggedCommand(Host& host, const BaseContainer& msg, DroppedCommand& out, Int32* outDragType = nullptr)
{
    Int32 dragType = 0;
    void* dragObject = nullptr;
    if (!host.GetDragObject(msg, &dragType, &dragObject))
    {
        dragType = msg.GetInt32(BFM_DRAG_TYPE_NEW);
    }
    if (outDragType) *outDragType = dragType;
    return ExtractCommandFromDragPayload(dragType, dragObject, msg, out);
}

inline void ApplyDroppedCommandToSlot(Slot& slot, const DroppedCommand& dropped)
{
    slot.action = dropped.commandId;
    slot.subId = Max(0, dropped.subId);
    slot.children.clear();
    slot.autoName = true;
    slot.label = String();
    slot.labelEn = String();
}
} // namespace marking
#endif // C4D_H__
#endif // MARKING_COMMAND_DRAG_H
