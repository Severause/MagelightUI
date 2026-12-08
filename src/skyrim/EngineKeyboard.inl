// Skyrim's side of the host: the keyboard device's poll, skipped while a page holds UI mode. Included by src/Magelight.cpp, inside namespace Magelight.

        using KeyboardPollFn = void(*)(RE::BSWin32KeyboardDevice*, float);
        KeyboardPollFn s_origKeyboardPoll = nullptr;

        void Hook_KeyboardPoll(RE::BSWin32KeyboardDevice* self, float dt)
        {
            // VR (0.17.3): the mute is NOT applied. Typing, Escape and the
            // close hotkey ride the window proc, which only delivers while
            // the game window owns OS focus — and the SkyrimVR desktop mirror
            // rarely does (field 2026-09-03: F10 opened the panel through the
            // sink, the mute then silenced the only path that could close
            // it). On VR the sink is the keyboard path: it handles Escape
            // and the view's own hotkey below and still unlinks every key
            // for the sinks after ours.
            if (s_focused.load() && !s_renderDead.load() && !VR::IsVRRuntime()) {
                // MUTED — but never idle. The engine reads DirectInput's BUFFERED
                // event queue (GetDeviceData, ten at a time) and applies it to
                // curState; a skipped Poll leaves every key typed into a page
                // queued in DirectInput, and the first real Poll after unfocus
                // replayed the lot into the game (field 2026-09-06: search-box
                // keystrokes opened journal/map/etc. the moment the menu closed).
                // Drain the queue ourselves and apply each event to BOTH state
                // arrays: the engine's held-key picture stays truthful, its
                // unmute diff has nothing to fire, and no button event is ever
                // generated for a key typed into a page. Both arrays carry
                // static offset asserts in CommonLib. (0.27.0)
                if (self) {
                    const std::uint64_t now = GetTickCount64();
                    // A key in the session's first read may already have been through the window, before Begin.
                    const auto session = s_keySession.load();
                    const bool firstRead = session != s_lostKeysSession;
                    if (firstRead) {
                        s_lostKeysSession = session;
                        s_lostKeys.Begin(s_windowKeyPresses.load(), s_windowKeyRepeats.load(),
                                         Input::RepeatTiming::OfWindows());
                        LogKeyFocus("at UI mode entry");
                    }
                    // Again and again: another plugin reacquiring a keyboard of its own would end them mid-page.
                    static std::uint64_t s_asked = 0;   // the poll's thread
                    if (firstRead || now - s_asked >= 1000) { s_asked = now; AskKeyMessages(); }
                    auto& rd = self->GetRuntimeData();
                    if (auto* dev = reinterpret_cast<REX::W32::IDirectInputDevice8A*>(rd.dInputDevice)) {
                        REX::W32::DIDEVICEOBJECTDATA buf[32];
                        bool lostEvents = false;   // not acquired, input lost or the device's buffer overflowed
                        for (int guard = 0; guard < 16; ++guard) {
                            std::uint32_t n = 32;
                            const auto hr = dev->GetDeviceData(sizeof(REX::W32::DIDEVICEOBJECTDATA), buf, &n, 0);
                            LogKeyDeviceRead(static_cast<std::int32_t>(hr));
                            if (hr != 0) lostEvents = true;
                            if (hr < 0 || n == 0) break;   // not acquired / input lost: nothing to drain
                            for (std::uint32_t i = 0; i < n; ++i) {
                                const std::uint32_t k = buf[i].ofs;
                                if (k >= 0x100) continue;
                                const bool down = (buf[i].data & 0x80) != 0;
                                rd.curState[k] = rd.prevState[k] = down ? 0x80 : 0;
                                if (!firstRead) s_lostKeys.Note(static_cast<std::uint8_t>(k), down, now);
                            }
                            if (n < 32) break;
                        }
                        if (lostEvents) s_lostKeys.StopRepeat();
                    }
                    if (s_keyFallback) {
                        const bool heard = s_lostKeys.WindowHeard();
                        s_lostKeys.Poll(s_windowKeyPresses.load(), s_windowKeyRepeats.load(), now, PassLostKey);
                        if (!heard && s_lostKeys.WindowHeard() && s_lostKeys.Passed() > 0)
                            Log::info("Magelight: the window hears keys again, after {} passed on",
                                            s_lostKeys.Passed());
                    }
                }
                return;
            }
            if (s_origKeyboardPoll) s_origKeyboardPoll(self, dt);
            GiveKeyMessagesBack();
        }

        void InstallKeyboardMute()
        {
            static bool s_done = false;
            if (s_done) return;
            s_done = true;
            // NOT ON VR (0.19.2). The mute exists to stop a key typed into a
            // page reaching other mods, and on VR it is already skipped in
            // Hook_KeyboardPoll (0.17.3: the window gets no key messages there,
            // so the sink IS the typing path). Installing it anyway left a
            // permanent vtable patch on a VR runtime for no behaviour at all —
            // and a vtable write is the one thing in our always-on path that
            // could corrupt memory if the address-library id resolved wrongly.
            // The sink's unlink still contains keys while a page is focused.
            if (Game::IsVR()) {
                Log::info("Magelight: keyboard device poll NOT hooked (VR — the sink is the typing path)");
                return;
            }
            REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_BSWin32KeyboardDevice[0] };
            s_origKeyboardPoll = reinterpret_cast<KeyboardPollFn>(vtbl.write_vfunc(0x2, &Hook_KeyboardPoll));
            Log::info("Magelight: keyboard device poll hooked (muted while UI mode is on)");
        }
