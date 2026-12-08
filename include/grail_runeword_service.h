// Copyright (c) 2026 MadMike. MIT License.
#pragma once
#include <cstdint>
#include <type_traits>

namespace MadMike::GrailRunewords {
inline constexpr char Provider[] = "grail-on";
inline constexpr char ServiceName[] = "runeword-candidates-v1";
inline constexpr std::uint32_t Version = 1;
enum class Result : std::uint32_t { Success, Unavailable, InvalidArgument, Failed };
inline constexpr std::uint32_t Stored = 1;
// Strings and entry are borrowed only during the callback. Copy anything retained.
struct Entry {
    std::uint32_t structSize;
    std::uint32_t flags;
    std::int32_t recipeRow;
    std::uint32_t reserved;
    const char* key;
    const char* name;
    const char* runes;
};
using Visitor = bool(__cdecl*)(const Entry*, void*) noexcept;
// UI thread only. No item handles/pointers cross plugin ownership boundaries.
// The provider snapshots under its lock, then releases the lock before visiting.
using Enumerate = Result(__cdecl*)(std::uint32_t baseCode, std::uint32_t sockets, Visitor visitor, void* user) noexcept;
struct Service { std::uint32_t structSize; std::uint32_t version; Enumerate enumerate; };
static_assert(sizeof(Entry) == 40 && sizeof(Service) == 16);
static_assert(std::is_standard_layout_v<Entry> && std::is_trivially_copyable_v<Entry>);
}
