// AddressResolver.cpp -- see AddressResolver.h. RED4ext answers first, so 2.5 is unchanged; our table answers only a
// hash RED4ext lacks on 2.51, where the game's address list dropped 24 of the SDK's 129. 2.51's bodies and RVAs are
// NightCityNet's (native/src/rtti/system/AddressResolver.cpp, read in 2.51's disassembly): the same SDK pin.
#include "AddressResolver.h"

#include <array>
#include <atomic>
#include <intrin.h>
#include <string>

#include <windows.h>

#include <RED4ext/Detail/AddressHashes.hpp>

namespace {
// An engine function's address by hash through RED4ext's export, 0 when this build lacks it.
std::uintptr_t SoftResolve(std::uint32_t hash) {
    using ResolveFn = std::uintptr_t (*)(std::uint32_t);
    static ResolveFn fn = []() -> ResolveFn {
        HMODULE mod = GetModuleHandleW(L"RED4ext.dll");
        return mod ? reinterpret_cast<ResolveFn>(GetProcAddress(mod, "RED4ext_ResolveAddress")) : nullptr;
    }();
    return fn ? fn(hash) : 0;
}
}  // namespace

namespace mlcp::addr {
namespace {

std::atomic<bool> g_is251{false};

[[noreturn]] void Fail(std::uint32_t hash) {
    const std::wstring msg = L"MagelightCP: no address for the hash " + std::to_wstring(hash) +
                             L" on this game patch.\nThe game will close to avoid running with a missing function.";
    MessageBoxW(nullptr, msg.c_str(), L"MagelightCP: Address Resolver", MB_ICONERROR | MB_OK);
    TerminateProcess(GetCurrentProcess(), 1);
    __assume(false);
}

char* At(std::uintptr_t rva) {
    static const auto base = reinterpret_cast<char*>(GetModuleHandleW(nullptr));
    return base + rva;
}

// A 2.51 callee that kept its hash: by hash, never an RVA.
template<typename F>
F ByHash(std::uint32_t hash) {
    const auto a = SoftResolve(hash);
    if (!a) Fail(hash);
    return reinterpret_cast<F>(a);
}

template<typename F>
F ByRva(std::uintptr_t rva) {
    return reinterpret_cast<F>(At(rva));
}

// 2.51 RVAs with no hash: functions and globals.
namespace rva {
constexpr std::uintptr_t kNativeGlobalFunctionVtbl = 0x4416f90;
constexpr std::uintptr_t kNativeFunctionCounter    = 0x4f41bc4;   // u32
constexpr std::uintptr_t kNativeFunctionTable      = 0x4f41e30;   // void*[idx]
constexpr std::uintptr_t kStackFrameMapDtor        = 0x306430;    // the hash map at frame+0x68
constexpr std::uintptr_t kTweakDB                  = 0x523a528;   // TweakDB*
constexpr std::uintptr_t kFreeRefCount             = 0x28da70;    // Free<PoolRefCount>(void*)
constexpr std::uintptr_t kVaultFreeSmall           = 0x28ea00;
constexpr std::uintptr_t kVaultFreeMedium          = 0x28ee60;
constexpr std::uintptr_t kVaultFreeLarge           = 0x28f300;
constexpr std::uintptr_t kJobDispatcher            = 0x4fd3cf8;   // Dispatcher*
constexpr std::uintptr_t kEmptyJob                 = 0x28c3f0;
constexpr std::uintptr_t kWaitJobFamily            = 0x4d3c170;
constexpr std::uintptr_t kIoFlags                  = 0x4fd3ce8;   // u32, bit 3 = no cancel
constexpr std::uintptr_t kDefaultOomHandler        = 0x4ffb7f8;
}  // namespace rva

// 2.51 callees that kept their hash.
namespace hash {
constexpr std::uint32_t kFunctionCtor        = 3595897725;   // rtti::Function::Function(CName, CName, u32)
constexpr std::uint32_t kInitTweakDB         = 2614037038;
constexpr std::uint32_t kStringSet           = 3540716276;   // red::String::Set(const char*, u32)
constexpr std::uint32_t kBuilderCtor         = 2193429752;   // job::Builder(Priority, EAsyncPriority, const void*)
constexpr std::uint32_t kRunJob              = 2621709954;   // job::Dispatcher::RunJob
constexpr std::uint32_t kCounterCtor         = 2098989227;   // job::Counter::Counter(const void*)
constexpr std::uint32_t kCounterDtor         = 1552942997;   // job::Counter::~Counter, 2.5's Counter::Release
constexpr std::uint32_t kIssueLoadingRequest = 2365013187;   // ResourceLoader::IssueLoadingRequest(request)
constexpr std::uint32_t kPoolAllocateFailure = 1055528953;   // PoolOOMHandler::HandlePoolAllocateFailure
constexpr std::uint32_t kMemberFunctionCtor  = 1613572595;   // rtti::NativeMemberFunction ctor; flags |= 1
constexpr std::uint32_t kDispatchFence       = 2318930076;   // job::Builder::DispatchFenceExplicitly, 2.5's Sync_NoGuard
}  // namespace hash

struct Block {   // the SDK's Memory::AllocationResult: 16 bytes, returned through a hidden pointer like it
    void*         memory;
    std::uint64_t size;
};

// ---- the bodies, each with its SDK call site's signature ----

void* GlobalFunctionCtor(void* self, std::uint64_t fullName, std::uint64_t shortName, void* fn) {
    static const auto ctor = ByHash<void* (*)(void*, std::uint64_t, std::uint64_t, std::uint32_t)>(hash::kFunctionCtor);
    ctor(self, fullName, shortName, 3);
    *static_cast<void**>(self) = At(rva::kNativeGlobalFunctionVtbl);
    auto* counter = reinterpret_cast<std::uint32_t*>(At(rva::kNativeFunctionCounter));
    const std::uint32_t idx = *counter + 0xFF;   // plain, not atomic: as the game does it
    *counter += 1;
    reinterpret_cast<void**>(At(rva::kNativeFunctionTable))[idx] = fn;
    *reinterpret_cast<std::uint32_t*>(static_cast<char*>(self) + 0xF0) = idx;
    return self;
}

// 2.5's static ctor is the member ctor with flags |= 3: the member ctor's own |= 1 plus our 2 gives the same.
void* StaticFunctionCtor(void* self, void* parent, std::uint64_t fullName, std::uint64_t shortName, void* fn,
                         std::uint32_t flags) {
    static const auto ctor =
        ByHash<void* (*)(void*, void*, std::uint64_t, std::uint64_t, void*, std::uint32_t)>(hash::kMemberFunctionCtor);
    return ctor(self, parent, fullName, shortName, fn, flags | 2);
}

void StackFrameDtor(void* frame) {
    ByRva<void (*)(void*)>(rva::kStackFrameMapDtor)(static_cast<char*>(frame) + 0x68);
}

void* TweakDBGet() {
    auto* db = reinterpret_cast<void**>(At(rva::kTweakDB));
    if (!*db) {
        static const auto init = ByHash<void (*)()>(hash::kInitTweakDB);
        init();
    }
    return *db;
}

void DecWeakRef(void* shared) {
    auto** refCount = reinterpret_cast<char**>(static_cast<char*>(shared) + 8);
    char*  rc       = *refCount;
    if (rc && _InterlockedExchangeAdd(reinterpret_cast<volatile long*>(rc + 4), -1) == 1) {
        if (*refCount) ByRva<void (*)(void*)>(rva::kFreeRefCount)(*refCount);
        *refCount = nullptr;
    }
}

void VaultFree(void* vault, Block& block) {
    auto*           s  = static_cast<char*>(vault);
    const auto      p  = reinterpret_cast<std::uintptr_t>(block.memory);
    const auto      a0 = *reinterpret_cast<std::uintptr_t*>(s + 0xC900);
    const auto      a1 = *reinterpret_cast<std::uintptr_t*>(s + 0xC908);
    const auto      m0 = *reinterpret_cast<std::uintptr_t*>(s + 0xCDA8);
    const auto      m1 = *reinterpret_cast<std::uintptr_t*>(s + 0xCDB0);
    using FreeFn = void (*)(void*, Block*);
    if (p - a0 < a1 - a0) ByRva<FreeFn>(rva::kVaultFreeSmall)(s, &block);
    else if (p - m0 < m1 - m0) ByRva<FreeFn>(rva::kVaultFreeMedium)(s + 0xCD80, &block);
    else ByRva<FreeFn>(rva::kVaultFreeLarge)(s + 0xCE40, &block);
}

void* StringCtorSpan(void* self, const char* text, std::uint32_t length) {
    auto* s = static_cast<char*>(self);
    *reinterpret_cast<std::uint64_t*>(s + 0x18) = 0;
    *s                                          = 0;
    *reinterpret_cast<std::uint32_t*>(s + 0x14) = 0;
    static const auto set = ByHash<void* (*)(void*, const char*, std::uint32_t)>(hash::kStringSet);
    set(self, text, length);
    return self;
}

void* JobQueueFromGroup(void* queue, const void* group) {
    const auto* g = static_cast<const char*>(group);
    const char* e = **reinterpret_cast<char* const* const*>(g + 0x20);   // the counter's entry
    static const auto builder =
        ByHash<void* (*)(void*, std::uint8_t, std::uint8_t, const void*)>(hash::kBuilderCtor);
    builder(queue, *reinterpret_cast<const std::uint8_t*>(g + 0x30), *reinterpret_cast<const std::uint8_t*>(e + 0x21),
            *reinterpret_cast<void* const*>(e + 0x10));
    *reinterpret_cast<std::uint64_t*>(static_cast<char*>(queue) + 0x20) =
        *reinterpret_cast<const std::uint64_t*>(g + 0x20);
    return queue;
}

void JobHandleJoin(void* self, const void* other) {
    auto* wait = *static_cast<char* const*>(other);
    if (*reinterpret_cast<std::uint32_t*>(wait + 0x18) == 0) return;
    struct JobDecl {   // 0x20 bytes
        void*         fn;
        std::uint64_t zero;
        void*         family;
        std::uint32_t d;
        std::uint16_t w;   // +0x1C
    };
    static_assert(sizeof(JobDecl) == 0x20);
    JobDecl           decl{At(rva::kEmptyJob), 0, At(rva::kWaitJobFamily), 0, 1};
    static const auto runJob = ByHash<void (*)(void*, JobDecl*, std::uint8_t, void*, void*)>(hash::kRunJob);
    runJob(*reinterpret_cast<void**>(At(rva::kJobDispatcher)), &decl, 3, wait, *static_cast<void**>(self));
}

void* JobHandleAcquire(void*, std::uintptr_t param) {
    void*             h    = nullptr;
    static const auto ctor = ByHash<void* (*)(void**, const void*)>(hash::kCounterCtor);
    ctor(&h, reinterpret_cast<const void*>(param));
    return h;
}

std::uintptr_t IssueLoadingRequestByPath(void* loader, void* outToken, std::uint64_t path) {
    alignas(8) std::uint8_t req[0x30] = {};
    *reinterpret_cast<std::uint64_t*>(req + 0x00) = path;
    *reinterpret_cast<std::uint16_t*>(req + 0x18) = 0x100;
    *reinterpret_cast<std::uint32_t*>(req + 0x20) = 0xFFFFFFFF;   // archive handle: none
    static const auto issue = ByHash<std::uintptr_t (*)(void*, void*, void*)>(hash::kIssueLoadingRequest);
    return issue(loader, outToken, req);
}

void RequestCancel(void* ioContext) {
    auto* io = static_cast<char*>(ioContext);
    if (*reinterpret_cast<std::uint32_t*>(At(rva::kIoFlags)) & 8) return;
    if (*reinterpret_cast<std::int64_t*>(io + 0x88) == -1) return;
    if (*reinterpret_cast<std::uint8_t*>(io + 0x96)) return;
    auto** impl                                  = *reinterpret_cast<void***>(io + 0x38);
    *reinterpret_cast<std::uint8_t*>(io + 0x96) = 1;
    if (impl) reinterpret_cast<void (*)(void*)>(static_cast<void**>(*impl)[2])(static_cast<void*>(impl));   // std::function's call
}

Block PoolOom(void* storage, std::uint64_t size, std::uint32_t align) {
    auto*       s       = static_cast<char*>(storage);
    void*       handler = *reinterpret_cast<void**>(s + 0x18);   // PoolStorage::oomHandler
    if (!handler) handler = At(rva::kDefaultOomHandler);
    static const auto fail =
        ByHash<void (*)(void*, std::uint32_t, std::uint32_t, std::uint64_t, std::uint32_t)>(hash::kPoolAllocateFailure);
    fail(handler, *reinterpret_cast<std::uint32_t*>(s + 0x20), *reinterpret_cast<std::uint32_t*>(s + 0x24), size,
         align);
    return {};
}

std::uintptr_t Fn(auto f) { return reinterpret_cast<std::uintptr_t>(f); }

struct Entry {
    std::uint32_t  hash;
    std::uintptr_t (*address)();
};

// The SDK hashes our code reaches that 2.51's list lacks. Nine more are missing and never reached:
// CClass_sub_80/88, CRTTIScriptReferenceType_ctor/Set, ObjectPackageReader_ctor, ResourceReference_Fetch,
// ResourceToken_dtor, CommandListContext_FlushPendingBarriers, Allocator_CreateResource -- one ends the process in Fail.
namespace sdk = RED4ext::Detail::AddressHashes;
const std::array<Entry, 15> kTable251{{
    {sdk::CGlobalFunction_ctor, [] { return Fn(&GlobalFunctionCtor); }},
    {sdk::CClassStaticFunction_ctor, [] { return Fn(&StaticFunctionCtor); }},
    {sdk::JobQueue_SyncWait, [] { return SoftResolve(hash::kDispatchFence); }},   // the same body in 2.51
    {sdk::CStackFrame_dtor, [] { return Fn(&StackFrameDtor); }},
    {sdk::TweakDB_Get, [] { return Fn(&TweakDBGet); }},
    {sdk::Handle_DecWeakRef, [] { return Fn(&DecWeakRef); }},
    {sdk::Memory_Vault_Free, [] { return Fn(&VaultFree); }},
    {sdk::CString_ctor_span, [] { return Fn(&StringCtorSpan); }},
    {sdk::JobQueue_ctor_FromGroup, [] { return Fn(&JobQueueFromGroup); }},
    {sdk::JobHandle_Join, [] { return Fn(&JobHandleJoin); }},
    {sdk::JobInternalHandle_Acquire, [] { return Fn(&JobHandleAcquire); }},
    {sdk::JobHandle_dtor, [] { return SoftResolve(hash::kCounterDtor); }},   // still a function in 2.51
    {sdk::ResourceLoader_IssueLoadingRequestByPath, [] { return Fn(&IssueLoadingRequestByPath); }},
    {sdk::ResourceToken_CancelUnk38, [] { return Fn(&RequestCancel); }},
    {sdk::Memory_PoolStorage_OOM, [] { return Fn(&PoolOom); }},
}};

}  // namespace

void SetPatch(int major, int minor, int patch) {
    g_is251.store(major == 2 && minor == 5 && patch == 1, std::memory_order_release);
}

std::uintptr_t Resolve(std::uint32_t hash) {
    if (const auto a = SoftResolve(hash)) return a;
    if (g_is251.load(std::memory_order_acquire)) {
        for (const auto& e : kTable251) {
            if (e.hash == hash) {
                if (const auto a = e.address()) return a;
            }
        }
    }
    Fail(hash);
}

}  // namespace mlcp::addr
