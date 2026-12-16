#pragma once
// The SDK's address-hash lookup, ours. Forced into every MagelightCP file (CMakeLists.txt /FI), ahead of RED4ext.hpp,
// so each file sees the same override (Relocation-inl.hpp's `if constexpr`). On 2.51 a hash the game's address list
// dropped answers from our table; every other hash goes to RED4ext as before (docs/CYBERPUNK.md §2.1).

#include <cstdint>
#include <type_traits>

#include <RED4ext/Detail/Memory.hpp>

namespace mlcp::addr {
// The running patch, from Main before anything resolves: our table is 2.51's and is read on 2.51 only.
void SetPatch(int major, int minor, int patch);

// The address of `hash`: our table on a patch that has one, else RED4ext's. Never 0: a miss ends the process with
// the hash named, as the SDK's own resolver does.
std::uintptr_t Resolve(std::uint32_t hash);
}  // namespace mlcp::addr

namespace RED4ext::Detail {
template<>
struct AddressResolverOverride<std::uint32_t> : std::true_type {
    static std::uintptr_t Resolve(std::uint32_t aHash) { return mlcp::addr::Resolve(aHash); }
};
}  // namespace RED4ext::Detail
