// Skyrim's side of the host: the engine's end-of-frame call. Included by src/Magelight.cpp, inside namespace Magelight.

    using EngineEndFn = void (*)(std::uint32_t);
    static EngineEndFn s_engineEndNext = nullptr;

    static void EngineEndThunk(std::uint32_t a)
    {
        s_engineEndNext(a);
        if (s_engineComposite.load()) {
            UiPassComposite();
        } else if (s_endOfFrameFallback.load() && !s_carrierOpen.load() && GetCurrentThreadId() == s_mainThreadId &&
                   s_lastUiPassFrame.load() != s_compositeFrames.load()) {
            // Only the thread FrameWork composites on (loading screens and the main menu present from another),
            // and only once a frame: Present bumps s_compositeFrames after this call.
            UiPassComposite(true);
        }
    }

    // Flat only. Refused unless the bytes at the site are a call, so a game version that moved it keeps the other
    // paths. Installed at most once; the caller sets which composite it serves.
    static bool InstallEngineEndHook()
    {
        if (Game::IsVR()) return false;
        if (s_engineEndNext) return true;
        const std::uintptr_t site = REL::RelocationID(75461, 77246).address() + 0x9;
        if (*reinterpret_cast<const std::uint8_t*>(site) != 0xE8) {
            Log::warn("Magelight: the engine's end-of-frame call was not found");
            return false;
        }
        SKSE::AllocTrampoline(32);
        s_engineEndNext = reinterpret_cast<EngineEndFn>(
            SKSE::GetTrampoline().write_call<5>(site, reinterpret_cast<std::uintptr_t>(&EngineEndThunk)));
        return true;
    }
