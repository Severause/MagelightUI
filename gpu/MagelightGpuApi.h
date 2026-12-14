#pragma once
// Magelight UI — public C ABI of the GPU backend DLL (MagelightGPU.dll).
//
// This header is part of the HOST project: it only DESCRIBES the boundary. The
// backend behind it is adapted from the Ultralight SDK's reference D3D11 driver
// (Zlib) and lives in its own dynamically-loaded DLL, so the host can run without
// it (CPU surfaces) and the backend can be rebuilt on its own — see gpu/README.md.
//
// The host resolves these via GetProcAddress after preloading the (namespaced)
// Ultralight runtime; MagelightGPU.dll's own imports bind against the modules
// already in the process.

#include <cstdint>

struct ID3D11Device;
struct ID3D11DeviceContext;
struct ID3D11ShaderResourceView;
struct ID3D11CommandList;

#ifdef MGGPU_BUILD
#  define MGGPU_API __declspec(dllexport)
#else
#  define MGGPU_API
#endif

// The C ABI's revision: bump it whenever an MgGpu_* signature or meaning changes. The host refuses a backend built
// with another revision. A backend exports every function below; the host treats a missing one as a broken build.
#define MGGPU_CONTRACT 5u

extern "C" {

    // What a backend was built with, for the host's version check (MgGpu_GetInfo). A backend built for another
    // Ultralight SDK reads every command at the wrong offsets, and a crash inside a frame is the first sign, so the
    // host compares the command sizes too, not only the version text. Fields may be appended, never reordered:
    // `size` tells the host how much of the struct the backend filled.
    struct MgGpuInfo {
        std::uint32_t size;               // sizeof(MgGpuInfo) in the backend's build
        std::uint32_t contract;           // MGGPU_CONTRACT in the backend's build
        std::uint32_t gpuStateSize;       // sizeof(ultralight::GPUState) in the backend's build
        std::uint32_t commandSize;        // sizeof(ultralight::Command) in the backend's build
        const char*   ultralightVersion;  // ULTRALIGHT_VERSION of the SDK headers it was built against
    };
    // Static data, valid for the DLL's lifetime; any thread. A backend without this export predates the check.
    MGGPU_API const MgGpuInfo* MgGpu_GetInfo();

    // Create a driver bound to the GAME's device/context (not owned). `log`
    // receives human-readable errors (may be null). Returns an opaque handle,
    // or null on failure. Contract 3: the context may be a deferred context of
    // that device (the host's page thread). Every call below then records into
    // it, and the host runs the list on the immediate context; only the thread
    // that owns Ultralight calls the driver, whichever context it was given.
    typedef void (*MgGpuLogFn)(const char* message);
    MGGPU_API void* MgGpu_Create(ID3D11Device* device, ID3D11DeviceContext* context, MgGpuLogFn log);

    MGGPU_API void MgGpu_Destroy(void* handle);

    // The ultralight::GPUDriver* to hand to Platform::set_gpu_driver. Valid
    // for the handle's lifetime. (A C++ interface pointer is safe across this
    // boundary: both DLLs are built together with the same toolchain and link
    // the same Ultralight module.)
    MGGPU_API void* MgGpu_GetGPUDriver(void* handle);

    // Frame execution: after Renderer::Render() has buffered commands.
    MGGPU_API int  MgGpu_HasCommandsPending(void* handle);
    MGGPU_API void MgGpu_DrawCommandList(void* handle);

    // MSAA sample count (1, 2, 4 or 8) for antialiased render targets created
    // from now on; a count the device cannot do steps down. Returns the count in
    // effect, 0 for a null handle. Render thread. Call it BEFORE handing the
    // driver to Platform::set_gpu_driver: the engine reads the driver's MSAA
    // capability once (GetDeviceCaps), so a count raised after that read is
    // clamped to what the engine was told (1 = MSAA was reported unsupported).
    MGGPU_API int MgGpu_SetSampleCount(void* handle, int samples);

    // ID3D11ShaderResourceView* for a driver texture id (a View's
    // render_target().texture_id) — what the host's compositor samples.
    // Null if unknown. Not a plain getter: with MSAA on, this call records
    // the resolve on the driver's context (the immediate one, or under
    // contract 3 the page thread's deferred one, run with its list), so its
    // contents are current only as of this call. Render thread only, after DrawCommandList, once per
    // frame whose pixels you read; the pointer is stable for the texture's
    // life, but never reuse it across frames without calling again (a cached
    // or before-draw read shows a stale frame).
    MGGPU_API void* MgGpu_GetTextureSRV(void* handle, std::uint32_t texture_id);

    // Contract 3, a deferred context only: the driver splits its recording at
    // each CommandType::Flush, where the in-frame driver flushes the immediate
    // context (some driver stacks, desktop NVIDIA among them, lose the order of
    // a texture drawn into, sampled and drawn into again without one). This
    // hands over the oldest part not yet taken, with its reference, or null.
    // The host runs the parts in order, flushing the immediate context after
    // each, then the list it finishes itself. Always null on an immediate
    // context. The thread that calls the driver.
    MGGPU_API ID3D11CommandList* MgGpu_TakeCommandList(void* handle);

    // ── External textures (Ultralight ImageSource) ──────────────────────
    // Register an SRV the HOST (or an embedding mod) owns under a fresh
    // driver texture id — the id an ImageSource::CreateFromTexture refers
    // to. Ultralight never uploads, resizes or destroys it; its FillType_
    // Image draws simply bind this SRV. The driver AddRef's the SRV. All
    // three run on the render thread only (the driver's texture map is not
    // locked). Returns 0 on failure.
    MGGPU_API std::uint32_t MgGpu_RegisterExternalTexture(void* handle, ID3D11ShaderResourceView* srv);
    // Re-point an external id at a new SRV (resize/recreate). 1 = ok.
    MGGPU_API int MgGpu_SetExternalTextureSRV(void* handle, std::uint32_t texture_id, ID3D11ShaderResourceView* srv);
    // Drop the driver entry. Only safe once no page can still reference the id.
    MGGPU_API void MgGpu_UnregisterExternalTexture(void* handle, std::uint32_t texture_id);

    // ── What the engine asked for (contract 2) ──────────────────────────
    // Counts kept by the backend. The host's memory line reads renderTargets, msaaSurfaces, msaaBytes and
    // antialiasedCreated: whether the engine asked for antialiased targets, which Ultralight's memory report does not
    // say (its render-target bytes include any multisample surface). The other fields serve diagnostics and offline
    // probes. Bytes are what the backend allocated. Fields may be appended, never reordered: the caller sets `size` to
    // sizeof(MgGpuStats) of its build, and the backend fills at most that much and sets `size` to what it filled.
    struct MgGpuStats {
        std::uint32_t size;
        std::uint32_t renderTargets;         // render-target textures alive now
        std::uint32_t antialiasedTargets;    // of those, created with kGPUTextureFlag_Antialiased
        std::uint32_t msaaSurfaces;          // of those, drawn into a multisample surface (sample count above 1)
        std::uint64_t targetsCreated;        // render-target textures created since MgGpu_Create
        std::uint64_t antialiasedCreated;    // of those, created with kGPUTextureFlag_Antialiased
        std::uint64_t textureBytes;          // live textures that are not render targets (external ones excluded)
        std::uint64_t targetBytes;           // live render-target textures, single-sample
        std::uint64_t msaaBytes;             // live multisample surfaces
        std::uint64_t flushes;               // CommandType::Flush commands since MgGpu_Create (a flush, or on a deferred context a split)
    };
    // 1 when filled, 0 for a null handle or `out`. Render thread (the counters are the driver's, unlocked); on an
    // async handle any thread (the counts as of the last MgGpu_AsyncDrain).
    MGGPU_API int MgGpu_GetStats(void* handle, MgGpuStats* out);

    // ── The async path (contract 4) ─────────────────────────────────────
    // A driver in two halves. MgGpu_GetGPUDriver hands back a recorder (the SDK's GPUDriverAsync): the thread that
    // owns Ultralight calls it, every call becomes part of a frame, and that thread makes no device or context call. The game
    // thread runs the frames in order on `immediate` with MgGpu_AsyncDrain. Create it on the game thread, which also
    // fixes the MSAA sample count (MgGpu_SetSampleCount only reports it afterwards). On such a handle
    // MgGpu_HasCommandsPending is 0, MgGpu_DrawCommandList and MgGpu_TakeCommandList do nothing, the three
    // external-texture calls may come from any thread (they take effect once the frames queued before them have
    // run), and MgGpu_GetTextureSRV belongs to the game thread, after a drain: a texture is known only once the
    // frame that made it has run.
    MGGPU_API void* MgGpu_CreateAsync(ID3D11Device* device, ID3D11DeviceContext* immediate, int samples, MgGpuLogFn log);

    // Game thread (the replay side: one thread at a time; the host also calls it from the loading screen's thread, never
    // at once with the game thread's call): run queued frames in order until none is left or the budget is spent (0 = no limit for that
    // part). The budget is tested between operations, so one operation (a frame's whole command list, one upload) may
    // overrun it: the first of a call always runs, a frame's destroys always follow its commands, and a frame cut
    // short resumes at its next operation on the next call. Returns the id of the last frame run completely (ids count up from 1; 0 = none yet). Uploads and state
    // changes outside a frame's commands are not saved and restored here: the caller brackets the call as it
    // brackets Renderer::Render on the in-frame path.
    MGGPU_API std::uint64_t MgGpu_AsyncDrain(void* handle, double maxMs, std::uint64_t maxBytes);

    struct MgGpuAsyncState {
        std::uint32_t size;
        std::uint32_t ready;            // the SDK's pacing hint: 1 with fewer than 2 frames in flight (the host paces on framesInFlight)
        std::uint32_t framesInFlight;   // queued or being run
        std::uint64_t lastQueued;       // id of the last frame recorded
        std::uint64_t lastExecuted;     // id of the last frame run completely
        std::uint64_t memoryInUse;      // bytes the queued frames hold
        std::uint64_t cutShort;         // MgGpu_AsyncDrain calls the budget stopped inside a frame
        std::uint32_t externalPending;  // external-texture calls waiting for the frames recorded before them
    };
    // Any thread. 1 when filled, 0 for a handle that is not async. `size` as MgGpuStats'.
    MGGPU_API int MgGpu_AsyncGetState(void* handle, MgGpuAsyncState* out);

    // Optional diagnostic export. On the presenting thread, enable timing for subsequent drains
    // and take the slowest operation since the last call, in CPU ms and upload bytes.
    MGGPU_API double MgGpu_AsyncProfile(void* handle, std::uint64_t* uploadBytes);

    // Optional, same presenting-thread sample and reset as AsyncProfile. A null operation
    // means no sample. The driver owns the static name for its DLL lifetime.
    struct MgGpuAsyncPeak {
        std::uint32_t size;
        const char* operation;
        double ms;
        std::uint64_t uploadBytes;
        std::uint64_t commands;
    };
    MGGPU_API int MgGpu_AsyncTakePeak(void* handle, MgGpuAsyncPeak* out);

    // Contract 5. The thread that owns Ultralight (the recorder's): give back the recorder's idle CPU memory, its pooled
    // frames, idle upload chunks and cached readback block (GPUDriverAsync::PurgeMemory); what queued frames hold
    // stays. 1 when done, 0 for a handle that is not async.
    MGGPU_API int MgGpu_AsyncPurge(void* handle);

}  // extern "C"
