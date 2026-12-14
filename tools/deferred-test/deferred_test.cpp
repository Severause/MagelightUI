// deferred_test - MagelightGPU.dll on a deferred context (the page thread, invariant 27) against the immediate
// context (the in-frame path), pixel for pixel. One run renders one page and dumps the View's resolved target:
//
//   --mode immediate  Ultralight and the driver on the main thread, the driver on the immediate context (in-frame).
//   --mode thread     Ultralight on a page thread of its own (8 MB stack) that owns Renderer::Create; the driver on a
//                     deferred context there; each frame's lists (the parts split off at flushes, then its own) go to
//                     the main thread, which runs them on the immediate context the way the host does
//                     (PageThread::RunRecordedList, a flush between parts, the next page frame already started) and
//                     keeps an AddRef on the frame's target SRV.
//   --mode async      Ultralight on a page thread as above, but the driver it sees is the recorder of the async path
//                     (MgGpu_CreateAsync, contract 4): that thread makes no Direct3D call. The main thread runs the
//                     recorded frames on the immediate context with MgGpu_AsyncDrain, here under --budget (ms,bytes;
//                     0,0 = none), and reads the View's target once the frame that drew it has run.
//
// --case release: at frame 60 the View is released and made again on the same page; frame 59's lists run only once the
// driver's counts show a render target freed (the run fails if none is), and the main thread still copies from the
// old target's SRV for a few frames (what Ultralight frees while a frame that drew it waits). --case upload: the driver alone, a texture updated in a box away from its origin, checked
// against what was sent. --case state: objects bound on the immediate context in slots the driver never uses, as the
// game leaves them, must still be bound after every page frame. --warp runs on WARP, which prints its
// DriverCommandLists (0 exercises the emulated path).
//
//   deferred_test.exe <sdkDir> <page.html> --gpu <dir> --mode immediate|thread|async --out <file.raw> [--msaa N] [--warp]
//                     [--case release|upload|state] [--frames N] [--budget ms,bytes]
//   deferred_test.exe --compare a.raw b.raw     exit 0 when every byte matches

#define NOMINMAX
#include <windows.h>
#include <d3d11.h>

#include <condition_variable>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <fstream>
#include <mutex>
#include <sstream>
#include <string>
#include <vector>

#include <AppCore/Platform.h>
#include <Ultralight/Ultralight.h>

#include "MagelightGpuApi.h"
#include "PageThreadCore.h"

using namespace ultralight;

namespace
{
    std::string g_sdk, g_page, g_gpuDir, g_out, g_mode = "immediate", g_case;
    int         g_msaa = 1;
    int         g_frames = 180;
    bool        g_warp = false;
    double        g_budgetMs = 0.0;      // async mode: MgGpu_AsyncDrain's limits (0 = none)
    std::uint64_t g_budgetBytes = 0;

    using MgCreateFn = void* (*)(ID3D11Device*, ID3D11DeviceContext*, void (*)(const char*));
    using MgGetDrvFn = void* (*)(void*);
    using MgHasFn = int (*)(void*);
    using MgDrawFn = void (*)(void*);
    using MgSrvFn = void* (*)(void*, std::uint32_t);
    using MgSamplesFn = int (*)(void*, int);
    using MgTakeFn = ID3D11CommandList* (*)(void*);
    using MgStatsFn = int (*)(void*, MgGpuStats*);
    using MgInfoFn = const MgGpuInfo* (*)();
    using MgCreateAsyncFn = void* (*)(ID3D11Device*, ID3D11DeviceContext*, int, void (*)(const char*));
    using MgDrainFn = std::uint64_t (*)(void*, double, std::uint64_t);
    using MgAsyncStateFn = int (*)(void*, MgGpuAsyncState*);
    using MgAsyncPurgeFn = int (*)(void*);
    MgCreateAsyncFn g_mgCreateAsync = nullptr;
    MgAsyncPurgeFn  g_mgPurge = nullptr;   // contract 5
    MgDrainFn       g_mgDrain = nullptr;
    MgAsyncStateFn  g_mgAsyncState = nullptr;
    MgCreateFn  g_mgCreate = nullptr;
    MgGetDrvFn  g_mgDrv = nullptr;
    MgHasFn     g_mgHas = nullptr;
    MgDrawFn    g_mgDraw = nullptr;
    MgSrvFn     g_mgSrv = nullptr;
    MgSamplesFn g_mgSamples = nullptr;
    MgTakeFn    g_mgTake = nullptr;
    MgStatsFn   g_mgStats = nullptr;
    void*       g_mg = nullptr;

    ID3D11Device*        g_dev = nullptr;
    ID3D11DeviceContext* g_imm = nullptr;
    ID3D11DeviceContext* g_def = nullptr;   // thread mode: the page thread's context

    void GpuLog(const char* m) { std::printf("  MgGpu: %s\n", m); std::fflush(stdout); }

    LONG WINAPI OnCrash(EXCEPTION_POINTERS* ep)
    {
        std::printf("CRASH 0x%08lX at %p in thread %lu\n", ep->ExceptionRecord->ExceptionCode,
                    ep->ExceptionRecord->ExceptionAddress, GetCurrentThreadId());
        std::fflush(stdout);
        TerminateProcess(GetCurrentProcess(), ep->ExceptionRecord->ExceptionCode);
        return EXCEPTION_EXECUTE_HANDLER;
    }

    std::string ReadFile(const std::string& path)
    {
        std::ifstream in(path, std::ios::binary);
        std::stringstream ss;
        ss << in.rdbuf();
        return ss.str();
    }

    decltype(&MgGpu_AsyncProfile) g_profile = nullptr;
    decltype(&MgGpu_AsyncTakePeak) g_takePeak = nullptr;
    decltype(&MgGpu_RegisterExternalTexture) g_register = nullptr;
    decltype(&MgGpu_UnregisterExternalTexture) g_unregister = nullptr;
    decltype(&MgGpu_SetExternalTextureSRV) g_repoint = nullptr;

    bool LoadDriver()
    {
        const std::string dll = g_gpuDir + "\\MagelightGPU.dll";
        HMODULE gpu = LoadLibraryA(dll.c_str());
        if (!gpu) { std::printf("cannot load %s (%lu)\n", dll.c_str(), GetLastError()); return false; }
        const auto info = reinterpret_cast<MgInfoFn>(GetProcAddress(gpu, "MgGpu_GetInfo"));
        const MgGpuInfo* i = info ? info() : nullptr;
        if (!i || i->contract != MGGPU_CONTRACT) {
            std::printf("%s speaks contract %u, this test needs %u (set MG_BUILD_DIR to this branch's build)\n",
                        dll.c_str(), i ? i->contract : 0u, MGGPU_CONTRACT);
            return false;
        }
        g_profile = reinterpret_cast<decltype(g_profile)>(GetProcAddress(gpu, "MgGpu_AsyncProfile"));
        g_takePeak = reinterpret_cast<decltype(g_takePeak)>(GetProcAddress(gpu, "MgGpu_AsyncTakePeak"));
        if (!g_profile || !g_takePeak) return false;
        g_register = reinterpret_cast<decltype(g_register)>(GetProcAddress(gpu, "MgGpu_RegisterExternalTexture"));
        g_unregister = reinterpret_cast<decltype(g_unregister)>(GetProcAddress(gpu, "MgGpu_UnregisterExternalTexture"));
        g_repoint = reinterpret_cast<decltype(g_repoint)>(GetProcAddress(gpu, "MgGpu_SetExternalTextureSRV"));
        if (!g_register || !g_unregister || !g_repoint) return false;
        g_mgCreate = reinterpret_cast<MgCreateFn>(GetProcAddress(gpu, "MgGpu_Create"));
        g_mgDrv = reinterpret_cast<MgGetDrvFn>(GetProcAddress(gpu, "MgGpu_GetGPUDriver"));
        g_mgHas = reinterpret_cast<MgHasFn>(GetProcAddress(gpu, "MgGpu_HasCommandsPending"));
        g_mgDraw = reinterpret_cast<MgDrawFn>(GetProcAddress(gpu, "MgGpu_DrawCommandList"));
        g_mgSrv = reinterpret_cast<MgSrvFn>(GetProcAddress(gpu, "MgGpu_GetTextureSRV"));
        g_mgSamples = reinterpret_cast<MgSamplesFn>(GetProcAddress(gpu, "MgGpu_SetSampleCount"));
        g_mgTake = reinterpret_cast<MgTakeFn>(GetProcAddress(gpu, "MgGpu_TakeCommandList"));
        g_mgStats = reinterpret_cast<MgStatsFn>(GetProcAddress(gpu, "MgGpu_GetStats"));
        g_mgCreateAsync = reinterpret_cast<MgCreateAsyncFn>(GetProcAddress(gpu, "MgGpu_CreateAsync"));
        g_mgDrain = reinterpret_cast<MgDrainFn>(GetProcAddress(gpu, "MgGpu_AsyncDrain"));
        g_mgAsyncState = reinterpret_cast<MgAsyncStateFn>(GetProcAddress(gpu, "MgGpu_AsyncGetState"));
        g_mgPurge = reinterpret_cast<MgAsyncPurgeFn>(GetProcAddress(gpu, "MgGpu_AsyncPurge"));
        if (!g_mgCreateAsync || !g_mgDrain || !g_mgAsyncState || !g_mgPurge) {
            std::printf("MagelightGPU.dll lacks the async path\n");
            return false;
        }
        if (!g_mgCreate || !g_mgDrv || !g_mgHas || !g_mgDraw || !g_mgSrv || !g_mgSamples || !g_mgTake || !g_mgStats) {
            std::printf("MagelightGPU.dll lacks an export\n");
            return false;
        }
        return true;
    }

    // ---- the page side: every Ultralight call on one thread ----------------------------------------------------------
    RefPtr<Renderer> g_renderer;
    RefPtr<View>     g_view;
    bool             g_ready = false;

    class Loader : public LoadListener
    {
    public:
        void OnDOMReady(View*, uint64_t, bool isMainFrame, const String&) override
        {
            if (isMainFrame) g_ready = true;
        }
    } g_loader;

    void MakeView()
    {
        ViewConfig vc;
        vc.is_accelerated = true;
        vc.is_transparent = true;
        vc.initial_focus = false;
        g_view = g_renderer->CreateView(1280, 720, vc, nullptr);
        g_view->set_load_listener(&g_loader);
        g_ready = false;
        g_view->LoadHTML(String(ReadFile(g_page).c_str()));
    }

    bool InitDriver(ID3D11DeviceContext* ctx)
    {
        g_mg = g_mgCreate(g_dev, ctx, &GpuLog);
        if (!g_mg) { std::printf("MgGpu_Create refused the context\n"); return false; }
        const int got = g_mgSamples(g_mg, g_msaa);
        std::printf("  MSAA asked %d, got %d\n", g_msaa, got);
        return true;
    }

    // Exercise the same external image lifetime as the host. A driver must retire its
    // reference and leave an unknown id after the caller has detached its page.
    int RunExternal()
    {
        const bool async = g_mode == "async";
        if (g_mode == "thread" && FAILED(g_dev->CreateDeferredContext(0, &g_def))) return 2;
        if (async) g_mg = g_mgCreateAsync(g_dev, g_imm, 1, &GpuLog);
        else if (!InitDriver(g_def ? g_def : g_imm)) return 2;
        if (!g_mg) return 2;
        const auto drain = [&] { if (async) g_mgDrain(g_mg, 0, 0); };
        D3D11_TEXTURE2D_DESC d{};
        d.Width = d.Height = 128;
        d.MipLevels = d.ArraySize = d.SampleDesc.Count = 1;
        d.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        for (int i = 0; i < 128; ++i) {
            ID3D11Texture2D* tex = nullptr;
            ID3D11ShaderResourceView *a = nullptr, *b = nullptr;
            if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &tex)) ||
                FAILED(g_dev->CreateShaderResourceView(tex, nullptr, &a)) ||
                FAILED(g_dev->CreateShaderResourceView(tex, nullptr, &b))) return 2;
            const auto id = g_register(g_mg, a);
            if (!id) return 1;
            drain();
            if (g_mgSrv(g_mg, id) != a || !g_repoint(g_mg, id, b)) return 1;
            drain();
            if (g_mgSrv(g_mg, id) != b) return 1;
            g_unregister(g_mg, id);
            if (async && g_mgSrv(g_mg, id) != b) return 1;
            drain();
            if (g_mgSrv(g_mg, id) || a->Release() || b->Release() || tex->Release()) return 1;
        }
        std::printf("external: 128 images repointed and retired, no retained references\n");
        return 0;
    }

    bool InitPage(ID3D11DeviceContext* ctx)
    {
        Platform::instance().set_config(Config{});
        Platform::instance().set_font_loader(GetPlatformFontLoader());
        Platform::instance().set_file_system(GetPlatformFileSystem(String(g_sdk.c_str())));
        Platform::instance().set_logger(GetDefaultLogger("deferred_test_ul.log"));
        if (!g_mg && !InitDriver(ctx)) return false;   // async mode made its driver on the main thread
        Platform::instance().set_gpu_driver(static_cast<GPUDriver*>(g_mgDrv(g_mg)));
        g_renderer = Renderer::Create();
        if (!g_renderer) return false;
        MakeView();
        return true;
    }

    // --case release, on Ultralight's thread: at frame 60 the View is released and made again on the same page.
    // Ultralight keeps a released View's target in its caches; the purge frees it.
    void ReleaseCase(int frame)
    {
        if (g_case != "release" || frame != 60) return;
        g_view = nullptr;
        g_renderer->PurgeMemory();
        MakeView();
    }

    void LateContent(int frame)
    {
        // Glyphs and shapes the first paint did not have: Ultralight adds them to textures it already made, which is
        // the driver's UpdateTexture with a dirty box (the upload the emulated command lists place wrongly unless the
        // driver adjusts the source pointer). Every frame from here on draws them.
        if (frame == 40 || frame == 100)
            g_view->EvaluateScript(String(
                "document.body.insertAdjacentHTML('beforeend', '<div style=\"position:absolute;left:60px;top:"
                "' + (560 + document.querySelectorAll(\".late\").length * 70) + 'px;width:880px\" class=\"late\">"
                "<span style=\"font-size:31px;font-weight:bold\">Ωμέγα Ψυχή Жизнь Ğğ Łł Ŵŵ</span> "
                "<span style=\"font-size:19px;font-style:italic\">qwfpgjluy ;[]{}#~@ 9182736450</span>"
                "<span style=\"display:inline-block;width:60px;height:40px;margin-left:12px;border-radius:13px 4px;"
                "background:rgba(20,120,60,.6);box-shadow:0 0 9px #000\"></span></div>'); ''"));
    }

    // One page frame. Returns the View's target SRV, AddRef'ed (the host's snapshot), or nullptr.
    ID3D11ShaderResourceView* PageFrame(int frame)
    {
        ReleaseCase(frame);   // the main thread still holds the old target's SRV, and frame 59's lists that draw it wait
        LateContent(frame);
        g_renderer->Update();
        g_renderer->RefreshDisplay(0);
        g_renderer->Render();
        if (g_mgHas(g_mg)) g_mgDraw(g_mg);
        const RenderTarget rt = g_view->render_target();
        auto* srv = static_cast<ID3D11ShaderResourceView*>(g_mgSrv(g_mg, rt.texture_id));   // resolves MSAA
        if (srv) srv->AddRef();
        return srv;
    }

    // --case upload: the driver alone, no View. A texture made through the GPUDriver interface, then a box away from its
    // origin updated (the dirty box Ultralight passes when it adds to a texture it already made). Pages rarely make
    // one off the first row, so this is the case that proves the deferred upload lands where it should.
    constexpr std::uint32_t kUpW = 256, kUpH = 128;
    constexpr int kBoxL = 37, kBoxT = 21, kBoxR = 101, kBoxB = 77;
    constexpr std::uint32_t kUpBack = 0xFF2040C0u, kUpBox = 0xFF30D050u;   // BGRA in memory: two opaque colours

    ID3D11ShaderResourceView* UploadCase()
    {
        auto* drv = static_cast<GPUDriver*>(g_mgDrv(g_mg));
        RefPtr<Bitmap> bmp = Bitmap::Create(kUpW, kUpH, BitmapFormat::BGRA8_UNORM_SRGB);
        const auto fill = [&](bool box) {
            auto* p = static_cast<std::uint8_t*>(bmp->LockPixels());
            for (std::uint32_t y = 0; y < kUpH; ++y)
                for (std::uint32_t x = 0; x < kUpW; ++x) {
                    const bool in = box && x >= kBoxL && x < kBoxR && y >= kBoxT && y < kBoxB;
                    reinterpret_cast<std::uint32_t*>(p + static_cast<size_t>(y) * bmp->row_bytes())[x] = in ? kUpBox : kUpBack;
                }
            bmp->UnlockPixels();
        };
        fill(false);
        const std::uint32_t id = drv->NextTextureId();
        drv->CreateTexture(id, bmp, 0);
        fill(true);
        drv->UpdateTexture(id, bmp, IntRect{ kBoxL, kBoxT, kBoxR, kBoxB });
        auto* srv = static_cast<ID3D11ShaderResourceView*>(g_mgSrv(g_mg, id));
        if (srv) srv->AddRef();
        return srv;
    }

    // The upload case's dump against what was uploaded: the box in its colour, everything else in the other.
    int CheckUpload()
    {
        const std::string d = ReadFile(g_out);
        if (d.size() != 8 + static_cast<size_t>(kUpW) * kUpH * 4) { std::printf("upload: wrong dump size\n"); return 1; }
        int wrong = 0;
        for (std::uint32_t y = 0; y < kUpH; ++y)
            for (std::uint32_t x = 0; x < kUpW; ++x) {
                std::uint32_t v = 0;
                std::memcpy(&v, d.data() + 8 + (static_cast<size_t>(y) * kUpW + x) * 4, 4);
                const bool in = x >= kBoxL && x < kBoxR && y >= kBoxT && y < kBoxB;
                if (v != (in ? kUpBox : kUpBack)) ++wrong;
            }
        if (wrong) { std::printf("upload: %d texel(s) wrong\n", wrong); return 1; }
        std::printf("upload: the box landed where it was sent\n");
        return 0;
    }

    // ---- the main thread's side ------------------------------------------------------------------------------------
    // A GPU read of a texture the page side may have released: what the composite's draw is to the host.
    void TouchTarget(ID3D11ShaderResourceView* srv)
    {
        ID3D11Resource* res = nullptr;
        srv->GetResource(&res);
        ID3D11Texture2D* tex = nullptr;
        res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&tex));
        D3D11_TEXTURE2D_DESC d{};
        tex->GetDesc(&d);
        d.Usage = D3D11_USAGE_DEFAULT;
        d.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        d.CPUAccessFlags = 0;
        d.MiscFlags = 0;
        ID3D11Texture2D* copy = nullptr;
        if (SUCCEEDED(g_dev->CreateTexture2D(&d, nullptr, &copy))) {
            g_imm->CopyResource(copy, tex);
            copy->Release();
        }
        tex->Release();
        res->Release();
    }

    bool Dump(ID3D11ShaderResourceView* srv)
    {
        ID3D11Resource* res = nullptr;
        srv->GetResource(&res);
        ID3D11Texture2D* tex = nullptr;
        res->QueryInterface(__uuidof(ID3D11Texture2D), reinterpret_cast<void**>(&tex));
        res->Release();
        D3D11_TEXTURE2D_DESC d{};
        tex->GetDesc(&d);
        d.Usage = D3D11_USAGE_STAGING;
        d.BindFlags = 0;
        d.CPUAccessFlags = D3D11_CPU_ACCESS_READ;
        d.MiscFlags = 0;
        ID3D11Texture2D* staging = nullptr;
        if (FAILED(g_dev->CreateTexture2D(&d, nullptr, &staging))) { tex->Release(); return false; }
        g_imm->CopyResource(staging, tex);
        tex->Release();
        D3D11_MAPPED_SUBRESOURCE m{};
        if (FAILED(g_imm->Map(staging, 0, D3D11_MAP_READ, 0, &m))) { staging->Release(); return false; }
        std::ofstream out(g_out, std::ios::binary);
        const std::uint32_t wh[2] = { d.Width, d.Height };
        out.write(reinterpret_cast<const char*>(wh), sizeof wh);
        for (UINT y = 0; y < d.Height; ++y)
            out.write(static_cast<const char*>(m.pData) + static_cast<size_t>(y) * m.RowPitch, static_cast<std::streamsize>(d.Width) * 4);
        g_imm->Unmap(staging, 0);
        staging->Release();
        std::printf("  dumped %ux%u -> %s\n", d.Width, d.Height, g_out.c_str());
        return true;
    }

    // ---- --case state: the game's pipeline state around the page work -------------------------------------------
    // Objects bound in slots the driver never touches, as the game's renderer leaves them bound and rebinds only what it
    // believes changed: running a page frame (its lists, or in the frame its draws) must leave every one in place.
    ID3D11ShaderResourceView* g_sentinelSrv = nullptr;
    ID3D11SamplerState*       g_sentinelSampler = nullptr;
    ID3D11Buffer*             g_sentinelCb = nullptr;
    ID3D11Buffer*             g_sentinelVb = nullptr;
    int                       g_stateChecks = 0, g_stateLost = 0;

    bool MakeSentinels()
    {
        D3D11_TEXTURE2D_DESC td{};
        td.Width = td.Height = 4;
        td.MipLevels = td.ArraySize = 1;
        td.Format = DXGI_FORMAT_B8G8R8A8_UNORM;
        td.SampleDesc.Count = 1;
        td.Usage = D3D11_USAGE_DEFAULT;
        td.BindFlags = D3D11_BIND_SHADER_RESOURCE;
        ID3D11Texture2D* tex = nullptr;
        if (FAILED(g_dev->CreateTexture2D(&td, nullptr, &tex))) return false;
        const HRESULT hr = g_dev->CreateShaderResourceView(tex, nullptr, &g_sentinelSrv);
        tex->Release();
        D3D11_SAMPLER_DESC sd{};
        sd.Filter = D3D11_FILTER_MIN_MAG_MIP_POINT;
        sd.AddressU = sd.AddressV = sd.AddressW = D3D11_TEXTURE_ADDRESS_WRAP;
        sd.ComparisonFunc = D3D11_COMPARISON_NEVER;
        D3D11_BUFFER_DESC cb{};
        cb.ByteWidth = 64;
        cb.Usage = D3D11_USAGE_DEFAULT;
        cb.BindFlags = D3D11_BIND_CONSTANT_BUFFER;
        D3D11_BUFFER_DESC vb = cb;
        vb.BindFlags = D3D11_BIND_VERTEX_BUFFER;
        return SUCCEEDED(hr) && SUCCEEDED(g_dev->CreateSamplerState(&sd, &g_sentinelSampler))
            && SUCCEEDED(g_dev->CreateBuffer(&cb, nullptr, &g_sentinelCb)) && SUCCEEDED(g_dev->CreateBuffer(&vb, nullptr, &g_sentinelVb));
    }

    void BindSentinels()
    {
        g_imm->PSSetShaderResources(9, 1, &g_sentinelSrv);
        g_imm->VSSetShaderResources(9, 1, &g_sentinelSrv);
        g_imm->CSSetShaderResources(0, 1, &g_sentinelSrv);
        g_imm->PSSetSamplers(5, 1, &g_sentinelSampler);
        g_imm->PSSetConstantBuffers(3, 1, &g_sentinelCb);
        const UINT stride = 16, offset = 0;
        g_imm->IASetVertexBuffers(2, 1, &g_sentinelVb, &stride, &offset);
    }

    void CheckSentinels()
    {
        ID3D11ShaderResourceView* ps = nullptr;
        ID3D11ShaderResourceView* vs = nullptr;
        ID3D11ShaderResourceView* cs = nullptr;
        ID3D11SamplerState* smp = nullptr;
        ID3D11Buffer* cb = nullptr;
        ID3D11Buffer* vb = nullptr;
        UINT stride = 0, offset = 0;
        g_imm->PSGetShaderResources(9, 1, &ps);
        g_imm->VSGetShaderResources(9, 1, &vs);
        g_imm->CSGetShaderResources(0, 1, &cs);
        g_imm->PSGetSamplers(5, 1, &smp);
        g_imm->PSGetConstantBuffers(3, 1, &cb);
        g_imm->IAGetVertexBuffers(2, 1, &vb, &stride, &offset);
        const bool intact = ps == g_sentinelSrv && vs == g_sentinelSrv && cs == g_sentinelSrv && smp == g_sentinelSampler
                         && cb == g_sentinelCb && vb == g_sentinelVb;
        for (IUnknown* u : { static_cast<IUnknown*>(ps), static_cast<IUnknown*>(vs), static_cast<IUnknown*>(cs),
                             static_cast<IUnknown*>(smp), static_cast<IUnknown*>(cb), static_cast<IUnknown*>(vb) })
            if (u) u->Release();
        ++g_stateChecks;
        if (!intact) ++g_stateLost;
    }

    int StateVerdict(int r)
    {
        if (g_case != "state") return r;
        std::printf("state: %d page frame(s) checked, %d left the game's bindings changed\n", g_stateChecks, g_stateLost);
        return g_stateLost || !g_stateChecks ? 1 : r;
    }

    int RunImmediate()
    {
        if (g_case == "upload") {
            if (!InitDriver(g_imm)) return 2;
            ID3D11ShaderResourceView* srv = UploadCase();
            return srv && Dump(srv) ? CheckUpload() : 2;
        }
        if (g_case == "state" && !MakeSentinels()) return 2;
        if (!InitPage(g_imm)) return 2;
        ID3D11ShaderResourceView* held = nullptr;
        for (int f = 0; f < g_frames; ++f) {
            if (g_case == "state") BindSentinels();
            ID3D11ShaderResourceView* srv = PageFrame(f);
            if (g_case == "state") CheckSentinels();
            if (held && g_case == "release" && f >= 60 && f < 70) TouchTarget(held);
            if (srv) { if (held) held->Release(); held = srv; }
            Sleep(2);
        }
        if (!g_ready) { std::printf("the page never loaded\n"); return 2; }
        return StateVerdict(held && Dump(held) ? 0 : 2);
    }

    // Thread mode: the host's handoff (ThreadModeFrame), one frame in flight. The main thread lets page frame f start,
    // then runs frame f-1's lists while the page thread works, as the host lets the next page frame go before it runs
    // the lists it took. In the release case frame 60 releases the old View, and frame 59's lists (and each later
    // frame's, in order) wait until the driver's counts show Ultralight freed a render target, so they run after what
    // they draw is gone; a run that never sees the free fails. A frame's lists are the parts the driver split off at each flush
    // (MgGpu_TakeCommandList), with the immediate context flushed after each, then the frame's own.
    struct Packet {
        std::vector<ID3D11CommandList*> lists;
        ID3D11ShaderResourceView*       srv = nullptr;
        bool                            ready = false;
    };
    std::mutex              g_mx;
    std::condition_variable g_cv;
    Packet                  g_packet;
    int                     g_go = -1;   // the frame the page thread may run
    bool                    g_pageFailed = false;
    int                     g_parts = 0;   // lists split off at flushes

    DWORD WINAPI PageThread(void*)
    {
        SetThreadDescription(GetCurrentThread(), L"deferred_test page thread");
        ULONG g = 64 * 1024;
        SetThreadStackGuarantee(&g);
        const bool ok = InitPage(g_def);
        {
            std::lock_guard<std::mutex> lk(g_mx);
            g_pageFailed = !ok;
        }
        g_cv.notify_all();
        if (!ok) return 2;
        for (int f = 0; f < g_frames; ++f) {
            {
                std::unique_lock<std::mutex> lk(g_mx);
                g_cv.wait(lk, [&] { return g_go >= f; });
            }
            Packet p;
            p.srv = PageFrame(f);
            while (ID3D11CommandList* part = g_mgTake(g_mg)) {
                p.lists.push_back(part);
                ++g_parts;
            }
            ID3D11CommandList* list = nullptr;
            if (FAILED(g_def->FinishCommandList(FALSE, &list))) { std::printf("FinishCommandList failed\n"); return 2; }
            p.lists.push_back(list);
            p.ready = true;
            {
                std::lock_guard<std::mutex> lk(g_mx);
                g_packet = std::move(p);
            }
            g_cv.notify_all();
        }
        return 0;
    }

    DWORD WINAPI UploadThread(void*)
    {
        if (!InitDriver(g_def)) return 2;
        g_packet.srv = UploadCase();
        ID3D11CommandList* list = nullptr;
        if (FAILED(g_def->FinishCommandList(FALSE, &list))) return 2;
        g_packet.lists.push_back(list);
        return 0;
    }

    void RunLists(Packet& p)
    {
        for (std::size_t i = 0; i < p.lists.size(); ++i) {
            if (g_case == "state") BindSentinels();
            Magelight::PageThread::RunRecordedList(g_imm, p.lists[i]);
            if (g_case == "state") CheckSentinels();
            if (i + 1 < p.lists.size()) g_imm->Flush();
            p.lists[i]->Release();
        }
        p.lists.clear();
    }

    int RunThread()
    {
        if (FAILED(g_dev->CreateDeferredContext(0, &g_def))) { std::printf("no deferred context\n"); return 2; }
        if (g_case == "upload") {
            HANDLE u = CreateThread(nullptr, 0, UploadThread, nullptr, 0, nullptr);
            if (!u) return 2;
            WaitForSingleObject(u, INFINITE);
            DWORD code = 2;
            GetExitCodeThread(u, &code);
            if (code || g_packet.lists.empty() || !g_packet.srv) return 2;
            ID3D11ShaderResourceView* srv = g_packet.srv;
            RunLists(g_packet);
            return Dump(srv) ? CheckUpload() : 2;
        }
        if (g_case == "state" && !MakeSentinels()) return 2;
        HANDLE t = CreateThread(nullptr, static_cast<SIZE_T>(8) << 20, PageThread, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (!t) return 2;
        ID3D11ShaderResourceView* held = nullptr;
        Packet pending;   // the previous frame's, not yet run
        const auto adopt = [&](Packet& p) {
            RunLists(p);
            if (p.srv) { if (held) held->Release(); held = p.srv; p.srv = nullptr; }
        };
        // The release case: render targets freed since MgGpu_Create, read only while the page thread waits for its
        // next frame (the driver's counters are unlocked).
        const auto targetsFreed = [] {
            MgGpuStats st{};
            st.size = sizeof(st);
            g_mgStats(g_mg, &st);
            return st.targetsCreated - st.renderTargets;
        };
        std::vector<Packet> backlog;   // the release case's frames from 59 on, until the free
        bool holding = false;
        std::uint64_t freedBefore = 0;
        for (int f = 0; f < g_frames; ++f) {
            if (g_case == "release" && f == 60) {
                freedBefore = targetsFreed();
                holding = true;
            }
            {
                std::lock_guard<std::mutex> lk(g_mx);
                g_go = f;
            }
            g_cv.notify_all();
            if (holding) backlog.push_back(std::move(pending));
            else adopt(pending);
            pending = {};
            {
                std::unique_lock<std::mutex> lk(g_mx);
                g_cv.wait(lk, [&] { return g_packet.ready || g_pageFailed; });
                if (g_pageFailed) { std::printf("the page thread failed to start\n"); return 2; }
            }
            if (holding && targetsFreed() > freedBefore) {
                std::printf("  release: a render target was freed by frame %d; frames 59-%d run after it\n", f, f - 1);
                for (std::size_t i = 0; i < backlog.size(); ++i) {
                    adopt(backlog[i]);
                    if (i + 1 < backlog.size()) g_imm->Flush();   // as the host flushes between page frames
                }
                backlog.clear();
                holding = false;
            }
            {
                std::lock_guard<std::mutex> lk(g_mx);
                pending = std::move(g_packet);
                g_packet = {};
            }
            if (held && g_case == "release" && f >= 60 && f < 70) TouchTarget(held);
            Sleep(2);
        }
        if (holding) {
            std::printf("FAIL: the release case never saw Ultralight free the old View's target\n");
            return 1;
        }
        adopt(pending);
        WaitForSingleObject(t, INFINITE);
        if (!g_ready) { std::printf("the page never loaded\n"); return 2; }
        MgGpuStats st{};
        st.size = sizeof(st);
        g_mgStats(g_mg, &st);
        std::printf("  flushes %llu, lists split off at them %d\n", static_cast<unsigned long long>(st.flushes), g_parts);
        if (static_cast<std::uint64_t>(g_parts) != st.flushes) {
            std::printf("FAIL: every flush must split the recording (the host flushes between the parts)\n");
            return 1;
        }
        return StateVerdict(held && Dump(held) ? 0 : 2);
    }

    // ---- --mode async ----------------------------------------------------------------------------------------------
    // The page thread records; the main thread replays. A page frame's packet says which frame it recorded last and
    // which texture is the View's target, and the main thread shows that target only once that frame has run.
    struct AsyncPacket {
        std::uint64_t frameId = 0;
        std::uint32_t textureId = 0;
        bool          ready = false;
    };
    AsyncPacket g_asyncPacket;

    MgGpuAsyncState AsyncState()
    {
        MgGpuAsyncState st{};
        st.size = sizeof(st);
        g_mgAsyncState(g_mg, &st);
        return st;
    }

    DWORD WINAPI AsyncPageThread(void*)
    {
        SetThreadDescription(GetCurrentThread(), L"deferred_test page thread");
        ULONG g = 64 * 1024;
        SetThreadStackGuarantee(&g);
        const bool ok = InitPage(nullptr);
        {
            std::lock_guard<std::mutex> lk(g_mx);
            g_pageFailed = !ok;
        }
        g_cv.notify_all();
        if (!ok) return 2;
        for (int f = 0; f < g_frames; ++f) {
            {
                std::unique_lock<std::mutex> lk(g_mx);
                g_cv.wait(lk, [&] { return g_go >= f; });
            }
            ReleaseCase(f);
            LateContent(f);
            g_renderer->Update();
            g_renderer->RefreshDisplay(0);
            // Every frame renders, once the recorder takes one, so the run matches the other modes frame for frame (the
            // host renders regardless and stops only at a long backlog). The main thread keeps draining meanwhile.
            while (!AsyncState().ready) Sleep(0);
            g_renderer->Render();
            // Halfway, the recorder gives back its idle memory while the main thread drains (the host's idle purge and
            // a memory guard's rise): the frames after it must still match.
            if (f == g_frames / 2 && !g_mgPurge(g_mg)) std::printf("  MgGpu_AsyncPurge refused an async handle\n");
            AsyncPacket p;
            p.frameId = AsyncState().lastQueued;
            p.textureId = g_view->render_target().texture_id;
            p.ready = true;
            {
                std::lock_guard<std::mutex> lk(g_mx);
                g_asyncPacket = p;
            }
            g_cv.notify_all();
        }
        return 0;
    }

    // The upload case on the recorder: the same two calls, inside a synchronize pair so they make a frame.
    DWORD WINAPI AsyncUploadThread(void*)
    {
        auto* drv = static_cast<GPUDriver*>(g_mgDrv(g_mg));
        RefPtr<Bitmap> bmp = Bitmap::Create(kUpW, kUpH, BitmapFormat::BGRA8_UNORM_SRGB);
        const auto fill = [&](bool box) {
            auto* p = static_cast<std::uint8_t*>(bmp->LockPixels());
            for (std::uint32_t y = 0; y < kUpH; ++y)
                for (std::uint32_t x = 0; x < kUpW; ++x) {
                    const bool in = box && x >= kBoxL && x < kBoxR && y >= kBoxT && y < kBoxB;
                    reinterpret_cast<std::uint32_t*>(p + static_cast<size_t>(y) * bmp->row_bytes())[x] = in ? kUpBox : kUpBack;
                }
            bmp->UnlockPixels();
        };
        fill(false);
        const std::uint32_t id = drv->NextTextureId();
        drv->BeginSynchronize();
        drv->CreateTexture(id, bmp, 0);
        drv->EndSynchronize();
        fill(true);
        drv->BeginSynchronize();
        drv->UpdateTexture(id, bmp, IntRect{ kBoxL, kBoxT, kBoxR, kBoxB });
        drv->EndSynchronize();
        g_asyncPacket.textureId = id;
        return 0;
    }

    int RunAsync()
    {
        g_mg = g_mgCreateAsync(g_dev, g_imm, g_msaa, &GpuLog);
        if (!g_mg) { std::printf("MgGpu_CreateAsync refused the context\n"); return 2; }
        std::printf("  MSAA asked %d, got %d; budget %.2f ms, %llu bytes\n", g_msaa, g_mgSamples(g_mg, g_msaa), g_budgetMs,
                    static_cast<unsigned long long>(g_budgetBytes));
        MgGpuAsyncPeak peak{};
        peak.size = sizeof(peak);
        if (!g_takePeak(g_mg, &peak) || peak.operation || peak.ms != 0) return 1;
        if (g_case == "upload") {
            std::uint64_t bytes = 0;
            HANDLE u = CreateThread(nullptr, 0, AsyncUploadThread, nullptr, 0, nullptr);
            if (!u) return 2;
            WaitForSingleObject(u, INFINITE);
            while (g_mgDrain(g_mg, g_budgetMs, g_budgetBytes) < AsyncState().lastQueued) {}
            peak.size = sizeof(peak) - 1;
            if (g_takePeak(g_mg, &peak) || g_takePeak(g_mg, nullptr)) return 1;
            peak.size = sizeof(peak);
            if (!g_takePeak(g_mg, &peak) || !peak.operation || peak.ms <= 0 || !peak.uploadBytes || peak.commands ||
                (std::string(peak.operation) != "create texture" && std::string(peak.operation) != "update texture") ||
                g_profile(g_mg, &bytes) != 0.0 || bytes) {
                std::printf("FAIL: peak operation size, duration or reset\n");
                return 1;
            }
            auto* srv = static_cast<ID3D11ShaderResourceView*>(g_mgSrv(g_mg, g_asyncPacket.textureId));
            return srv && Dump(srv) ? CheckUpload() : 2;
        }
        if (g_case == "state" && !MakeSentinels()) return 2;
        HANDLE t = CreateThread(nullptr, static_cast<SIZE_T>(8) << 20, AsyncPageThread, nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
        if (!t) return 2;
        std::uint64_t drains = 0;
        const auto drain = [&] {
            if (g_case == "state") BindSentinels();
            const std::uint64_t done = g_mgDrain(g_mg, g_budgetMs, g_budgetBytes);
            if (g_case == "state") CheckSentinels();
            ++drains;
            return done;
        };
        AsyncPacket newest;
        for (int f = 0; f < g_frames; ++f) {
            {
                std::lock_guard<std::mutex> lk(g_mx);
                g_go = f;
            }
            g_cv.notify_all();
            for (;;) {
                drain();   // the page frame records while this runs what is queued, as the host's Present does
                std::unique_lock<std::mutex> lk(g_mx);
                if (g_pageFailed) { std::printf("the page thread failed to start\n"); return 2; }
                if (g_asyncPacket.ready) {
                    newest = g_asyncPacket;
                    g_asyncPacket = {};
                    break;
                }
                lk.unlock();
                Sleep(0);
            }
            Sleep(2);   // the other modes' pace: the page loads over the first frames, before the late content is added
        }
        WaitForSingleObject(t, INFINITE);
        if (!g_ready) { std::printf("the page never loaded\n"); return 2; }
        while (drain() < newest.frameId) {}
        std::uint64_t bytes = 0;
        if (g_profile(g_mg, &bytes) <= 0 || !g_takePeak(g_mg, &peak) || peak.operation || peak.ms || peak.commands ||
            peak.uploadBytes) {
            std::printf("FAIL: legacy and detailed profiling must consume the same interval\n");
            return 1;
        }
        const MgGpuAsyncState st = AsyncState();
        std::printf("  frames recorded %llu, run %llu; %llu drains, %llu stopped inside a frame by the budget\n",
                    static_cast<unsigned long long>(st.lastQueued), static_cast<unsigned long long>(st.lastExecuted),
                    static_cast<unsigned long long>(drains), static_cast<unsigned long long>(st.cutShort));
        if (st.lastExecuted != st.lastQueued || st.framesInFlight != 0) {
            std::printf("FAIL: frames are left over (%u in flight)\n", st.framesInFlight);
            return 1;
        }
        if ((g_budgetMs > 0.0 || g_budgetBytes) && !st.cutShort) {
            std::printf("FAIL: the budget never stopped a drain inside a frame, so the resume was not exercised\n");
            return 1;
        }
        auto* srv = static_cast<ID3D11ShaderResourceView*>(g_mgSrv(g_mg, newest.textureId));   // resolves MSAA
        return StateVerdict(srv && Dump(srv) ? 0 : 2);
    }

    int Compare(const std::string& a, const std::string& b)
    {
        const std::string x = ReadFile(a), y = ReadFile(b);
        if (x.size() < 8 || y.size() < 8) { std::printf("compare: missing dump\n"); return 2; }
        if (x.size() != y.size() || std::memcmp(x.data(), y.data(), 8) != 0) {
            std::printf("compare: sizes differ\n");
            return 1;
        }
        std::uint32_t w = 0;
        std::memcpy(&w, x.data(), 4);
        size_t drawn = 0;
        for (size_t i = 8 + 3; i < x.size(); i += 4)
            if (x[i]) ++drawn;
        if (!drawn) { std::printf("compare: nothing was drawn\n"); return 1; }
        size_t diff = 0, first = SIZE_MAX;
        for (size_t i = 8; i < x.size(); ++i)
            if (x[i] != y[i]) { ++diff; if (first == SIZE_MAX) first = i; }
        if (!diff) { std::printf("compare: identical\n"); return 0; }
        const size_t px = (first - 8) / 4;
        std::printf("compare: %zu byte(s) differ, first at pixel (%zu, %zu)\n", diff, px % w, px / w);
        return 1;
    }
}

int main(int argc, char** argv)
{
    SetErrorMode(SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX);
    SetUnhandledExceptionFilter(&OnCrash);
    if (argc == 4 && std::string(argv[1]) == "--compare") return Compare(argv[2], argv[3]);
    if (argc < 3) {
        std::printf("usage: deferred_test <sdkDir> <page.html> --gpu dir --mode immediate|thread|async --out file.raw "
                    "[--msaa N] [--warp] [--case release|upload|state] [--frames N] [--budget ms,bytes]\n"
                    "       deferred_test --compare a.raw b.raw\n");
        return 2;
    }
    g_sdk = argv[1];
    g_page = argv[2];
    for (int i = 3; i < argc; ++i) {
        const std::string a = argv[i];
        const auto next = [&] { return i + 1 < argc ? std::string(argv[++i]) : std::string(); };
        if (a == "--gpu") g_gpuDir = next();
        else if (a == "--mode") g_mode = next();
        else if (a == "--out") g_out = next();
        else if (a == "--msaa") g_msaa = std::atoi(next().c_str());
        else if (a == "--warp") g_warp = true;
        else if (a == "--case") g_case = next();
        else if (a == "--frames") g_frames = std::atoi(next().c_str());
        else if (a == "--budget") {
            const std::string b = next();
            g_budgetMs = std::atof(b.c_str());
            if (const auto comma = b.find(','); comma != std::string::npos) g_budgetBytes = std::strtoull(b.c_str() + comma + 1, nullptr, 10);
        }
        else { std::printf("unknown option %s\n", a.c_str()); return 2; }
    }
    if (ReadFile(g_page).empty()) { std::printf("could not read %s\n", g_page.c_str()); return 2; }
    D3D_FEATURE_LEVEL fl;
    if (FAILED(D3D11CreateDevice(nullptr, g_warp ? D3D_DRIVER_TYPE_WARP : D3D_DRIVER_TYPE_HARDWARE, nullptr,
                                 D3D11_CREATE_DEVICE_BGRA_SUPPORT, nullptr, 0, D3D11_SDK_VERSION, &g_dev, &fl, &g_imm))) {
        std::printf("no D3D11 device\n");
        return 2;
    }
    D3D11_FEATURE_DATA_THREADING th{};
    g_dev->CheckFeatureSupport(D3D11_FEATURE_THREADING, &th, sizeof th);
    std::printf("%s, %s, DriverCommandLists %d, msaa %d%s: %s\n", g_mode.c_str(), g_warp ? "WARP" : "hardware",
                th.DriverCommandLists, g_msaa, g_case.empty() ? "" : (", case " + g_case).c_str(), g_page.c_str());
    std::fflush(stdout);
    if (!LoadDriver()) return 2;
    const int r = g_case == "external" ? RunExternal() : g_mode == "thread" ? RunThread() : g_mode == "async" ? RunAsync() : RunImmediate();
    std::fflush(stdout);
    // Ultralight's objects belong to the page thread: leave them, as the host does at exit.
    TerminateProcess(GetCurrentProcess(), static_cast<UINT>(r));
    return r;
}
