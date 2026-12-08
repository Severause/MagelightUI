// Fallout 4's side of the host: input. The engine hands each poll's events to its receivers (PlayerControls in the
// frame they were polled, MenuControls and UI at the start of the next, and PlayerCamera); all four are hooked. A page's hotkeys are
// read there, and while a page holds UI mode the mouse goes to the page and the game is handed no key, button, stick
// or pointer event but the releases of what was already down. Typing rides the window's key messages, as on Skyrim.
// Included by src/Magelight.cpp, inside namespace Magelight's unnamed namespace.

        using InputProcessingFn = void (*)(RE::BSInputEventReceiver*, const RE::InputEvent*);
        constexpr int kReceivers = 4;
        constexpr const char* kReceiverNames[kReceivers] = { "PlayerControls", "MenuControls", "UI", "PlayerCamera" };
        InputProcessingFn s_origInputProcessing[kReceivers]{};

        // The batch being handed round, as the game gets it; s_gameListCut: it is not the engine's own list.
        std::vector<const RE::InputEvent*> s_gameList;
        bool s_gameListCut = false;
        // (device << 32 | id) of the keys and buttons down, by who saw the press: a release goes where its press went
        std::unordered_set<std::uint64_t> s_downInGame;
        std::unordered_set<std::uint64_t> s_downInPage;
        bool s_wasFocused = false;

        // The DirectInput code of a virtual key, the numbering hotkeys are bound in. 0: none.
        std::uint32_t DikOfVk(std::uint32_t vk)
        {
            const std::uint32_t scan = MapVirtualKeyW(vk, MAPVK_VK_TO_VSC) & 0xFF;
            if (!scan) return 0;
            switch (vk) {
            case VK_PRIOR: case VK_NEXT: case VK_END: case VK_HOME: case VK_LEFT: case VK_UP: case VK_RIGHT: case VK_DOWN:
            case VK_INSERT: case VK_DELETE: case VK_DIVIDE: case VK_RCONTROL: case VK_RMENU: case VK_LWIN: case VK_RWIN:
            case VK_APPS:
                return scan | 0x80;
            default:
                return scan;
            }
        }

        constexpr std::uint32_t kWheelUpId = 0x800, kWheelDownId = 0x900;

        void QueueMouseButton(std::uint32_t id, float value, bool down, bool up)
        {
            const LPARAM pos = PackCursorPos();
            switch (id) {
            case 0:
                if (down) { QueueInput(WM_LBUTTONDOWN, 0, pos); s_mouseDown.store(true); }
                else if (up) { QueueInput(WM_LBUTTONUP, 0, pos); s_mouseDown.store(false); }
                break;
            case 1:
                if (down) QueueInput(WM_RBUTTONDOWN, 0, pos);
                else if (up) QueueInput(WM_RBUTTONUP, 0, pos);
                break;
            case 2:
                if (down) QueueInput(WM_MBUTTONDOWN, 0, pos);
                else if (up) QueueInput(WM_MBUTTONUP, 0, pos);
                break;
            case 3:
            case 4:
                if (down) QueueInput(WM_XBUTTONDOWN, MAKEWPARAM(0, id == 3 ? XBUTTON1 : XBUTTON2), pos);
                else if (up) QueueInput(WM_XBUTTONUP, MAKEWPARAM(0, id == 3 ? XBUTTON1 : XBUTTON2), pos);
                break;
            case kWheelUpId:
            case kWheelDownId:
                // value is the notch's delta, signed; a 0 event follows each
                if (down) QueueInput(WM_MOUSEWHEEL, MAKEWPARAM(0, static_cast<WORD>(static_cast<short>(value))), pos);
                break;
            default:
                break;
            }
        }

        // The first events of a session, for a log that shows how this runtime reports input: so many of the
        // keyboard's, so many of the other devices'. Never which key.
        void LogInputEvent(int receiver, const RE::ButtonEvent& b)
        {
            static int s_keysLeft = 12, s_othersLeft = 60;
            const bool keyboard = *b.device == RE::INPUT_DEVICE::kKeyboard;
            int& left = keyboard ? s_keysLeft : s_othersLeft;
            if (left <= 0) return;
            --left;
            Log::info("Magelight: input via {}: device {} id {} value {:.2f} held {:.2f} timeCode {}",
                kReceiverNames[receiver], static_cast<int>(*b.device), keyboard ? -1 : b.idCode, b.value, b.heldDownSecs,
                b.timeCode);
        }

        // Once per batch of events, by whichever receiver gets it first, and with no events about once a frame for
        // what runs on time alone (the gamepad's repeats, the keys the window did not hear). Main thread.
        void ObserveBatch(int receiver, const RE::InputEvent* head)
        {
            const bool focused = s_focused.load() && !s_renderDead.load();
            const std::uint64_t now = GetTickCount64();
            if (focused && !s_wasFocused) {
                const auto session = s_keySession.load();
                if (session != s_lostKeysSession) {
                    s_lostKeysSession = session;
                    s_lostKeys.Begin(s_windowKeyPresses.load(), s_windowKeyRepeats.load(), Input::RepeatTiming::OfWindows());
                    LogKeyFocus("at UI mode entry");
                }
            }
            // A key's message reaches the window, and can close the page, before the engine's event for the same press
            // comes here: the keys down as UI mode ends were pressed into the page, whatever this has seen of them.
            if (!focused && s_wasFocused) {
                for (int vk = kFirstKeyVk; vk < 0xFF; ++vk) {
                    const std::uint64_t key = (static_cast<std::uint64_t>(RE::INPUT_DEVICE::kKeyboard) << 32) | static_cast<std::uint32_t>(vk);
                    // not one held since before the page opened: that release is the game's
                    if ((MlGetAsyncKeyState(vk) & 0x8000) && !s_downInGame.contains(key)) s_downInPage.insert(key);
                }
            }
            s_wasFocused = focused;
            if (head) {
                s_gameList.clear();
                s_gameListCut = false;
            }
            // The gamepad layer (GamepadCore.h): every pad event passes its router, whether or not a view holds the pad.
            const bool pad = BeginGamepadBatch(head == nullptr);
            if (pad) s_mouseLeftInBatch = false;
            for (const auto* e = head; e; e = e->next) {
                bool toGame = true;
                if (const auto* b = e->As<RE::ButtonEvent>()) {
                    const auto device = *b->device;
                    const auto id = static_cast<std::uint32_t>(b->idCode);
                    const bool down = b->value != 0.0f && b->heldDownSecs == 0.0f;
                    const bool up = b->value == 0.0f;
                    const std::uint64_t key = (static_cast<std::uint64_t>(device) << 32) | id;
                    // the wheel and the side buttons whatever they report: how this runtime sends them is not yet seen
                    if (down || up || (device == RE::INPUT_DEVICE::kMouse && id >= 3)) LogInputEvent(receiver, *b);
                    bool padTook = false;
                    if (pad && device == RE::INPUT_DEVICE::kGamepad) {
                        const auto control = Gamepad::FromXInputMask(id);
                        NoteGamepadControl(control, b->value >= 0.1f);
                        padTook = s_gamepadRouter.Button(control, b->value);
                        if (ListPadChordTakes(control, down, up)) padTook = true;
                    } else if (pad && device == RE::INPUT_DEVICE::kMouse && down) {
                        if (id == 0) s_mouseLeftInBatch = true;
                        s_gamepadRouter.OtherDeviceActivity();
                        ReleaseGamepadCursorPress();   // before this button's own press is queued
                    }
                    if (padTook) {
                        toGame = false;
                    } else if (!focused) {
                        if (s_downInPage.contains(key)) {
                            // pressed into a page that has closed since: the game sees none of it, up to its release
                            if (up) s_downInPage.erase(key);
                            toGame = false;
                        } else {
                            if (down) s_downInGame.insert(key);
                            else if (up) s_downInGame.erase(key);
                            if (down && device == RE::INPUT_DEVICE::kKeyboard) {
                                if (const std::uint32_t dik = DikOfVk(id)) {
                                    if (dik == s_toggleKey.load()) ToggleVisible();
                                    else Api4::DispatchHotkey(dik);
                                }
                            }
                        }
                    } else {
                        toGame = up && s_downInGame.erase(key) != 0;
                        if (down) s_downInPage.insert(key);
                        else if (up) s_downInPage.erase(key);
                        if (device == RE::INPUT_DEVICE::kMouse) {
                            QueueMouseButton(id, b->value, down, up);
                        } else if (device == RE::INPUT_DEVICE::kKeyboard && (down || up)) {
                            const std::uint32_t dik = DikOfVk(id);
                            if (dik && dik < 0x100) s_lostKeys.Note(static_cast<std::uint8_t>(dik), down, now);
                            // Escape closes from here too, whether or not the window hears keys: the same exit, once.
                            if (down && id == VK_ESCAPE && !EscapeCapturedByUiView()) {
                                Log::info("Magelight: Escape via the input receivers - leaving UI mode");
                                GameTask::Post([]() { SetUIMode(false); });
                            }
                        }
                    }
                } else if (const auto* stick = e->As<RE::ThumbstickEvent>(); pad && stick && *stick->device == RE::INPUT_DEVICE::kGamepad &&
                           s_gamepadRouter.Stick(stick->idCode == RE::ThumbstickEvent::kLeft ? Gamepad::Control::LeftStick
                                                                                             : Gamepad::Control::RightStick,
                                                 stick->xValue, stick->yValue)) {
                    toGame = false;
                } else if (focused) {
                    const auto type = *e->eventType;
                    if (const auto* mm = e->As<RE::MouseMoveEvent>(); mm && (mm->mouseInputX || mm->mouseInputY)) {
                        if (pad) s_gamepadRouter.OtherDeviceActivity();
                        const int bw = s_backbufferW.load(), bh = s_backbufferH.load();
                        if (Game::CursorPos c; Game::GetCursor(c) && bw > 0 && bh > 0) {
                            c.x = std::clamp(c.x + static_cast<float>(mm->mouseInputX), 0.0f, static_cast<float>(bw - 1));
                            c.y = std::clamp(c.y + static_cast<float>(mm->mouseInputY), 0.0f, static_cast<float>(bh - 1));
                            Game::SetCursor(c);
                        }
                        QueueInput(WM_MOUSEMOVE, 0, PackCursorPos(mm->mouseInputX, mm->mouseInputY));
                    }
                    // what is left for the game is not input: a device connecting, say
                    toGame = type != RE::INPUT_EVENT_TYPE::kMouseMove && type != RE::INPUT_EVENT_TYPE::kCursorMove &&
                             type != RE::INPUT_EVENT_TYPE::kChar && type != RE::INPUT_EVENT_TYPE::kThumbstick;
                }
                if (toGame) s_gameList.push_back(e);
                else s_gameListCut = true;
            }
            if (pad) EndGamepadBatch();
            if (focused) {
                static std::uint64_t s_asked = 0;
                if (now - s_asked >= 1000) { s_asked = now; AskKeyMessages(); }
                if (s_keyFallback) s_lostKeys.Poll(s_windowKeyPresses.load(), s_windowKeyRepeats.load(), now, PassLostKey);
            } else {
                GiveKeyMessagesBack();
            }
        }

        void ProcessInput(int receiver, RE::BSInputEventReceiver* self, const RE::InputEvent* head)
        {
            const auto orig = s_origInputProcessing[receiver];
            // A receiver called from inside another's processing gets the list that one was given: already cut.
            static int s_depth = 0;
            if (s_depth > 0) {
                if (orig) orig(self, head);
                return;
            }
            struct Depth { Depth() { ++s_depth; } ~Depth() { --s_depth; } } depth;
            GameTask::Scope pumpScope;
            // A batch of events is one poll's, named by the time code its events carry: the first receiver handed it
            // reads it for the host, and the others get what that reading left for the game. With no events the
            // timed work runs from PlayerControls, or from any receiver once that one has not been called for a while.
            static std::uint32_t s_batchTime = 0;
            static bool s_anyBatch = false;
            static std::uint64_t s_batchNo = 0;
            static std::chrono::steady_clock::time_point s_idleAt{}, s_playerAt{};
            const auto at = std::chrono::steady_clock::now();
            if (receiver == 0) s_playerAt = at;
            if (head) {
                if (!s_anyBatch || head->timeCode != s_batchTime) {
                    s_anyBatch = true;
                    s_batchTime = head->timeCode;
                    ++s_batchNo;
                    ObserveBatch(receiver, head);
                }
            } else if ((receiver == 0 || at - s_playerAt > std::chrono::milliseconds(100)) &&
                       at - s_idleAt > std::chrono::milliseconds(3)) {
                s_idleAt = at;
                ObserveBatch(receiver, nullptr);
            }
            {
                static bool s_seen[kReceivers]{};
                if (!s_seen[receiver]) {
                    s_seen[receiver] = true;
                    Log::info("Magelight: input receiver {} is called (batch {}, thread {})", kReceiverNames[receiver], s_batchNo,
                        GetCurrentThreadId());
                }
            }
            if (!orig) return;
            if (!head || !s_gameListCut) {
                orig(self, head);
                return;
            }
            // The engine's own list, relinked to the events the game still gets, and put back after the call.
            struct Link { RE::InputEvent* event; RE::InputEvent* next; };
            std::vector<Link> saved;
            saved.reserve(s_gameList.size());
            RE::InputEvent* first = nullptr;
            RE::InputEvent* last = nullptr;
            for (const auto* e : s_gameList) {
                auto* m = const_cast<RE::InputEvent*>(e);
                saved.push_back({ m, m->next });
                if (last) last->next = m;
                else first = m;
                last = m;
            }
            if (last) last->next = nullptr;
            orig(self, first);
            for (const auto& link : saved) link.event->next = link.next;
        }

        void Hook_PlayerInput(RE::BSInputEventReceiver* self, const RE::InputEvent* head) { ProcessInput(0, self, head); }
        void Hook_MenuInput(RE::BSInputEventReceiver* self, const RE::InputEvent* head) { ProcessInput(1, self, head); }
        void Hook_UiInput(RE::BSInputEventReceiver* self, const RE::InputEvent* head) { ProcessInput(2, self, head); }
        void Hook_CameraInput(RE::BSInputEventReceiver* self, const RE::InputEvent* head) { ProcessInput(3, self, head); }

        void InstallKeyboardMute()
        {
            static bool s_done = false;
            if (s_done) return;
            s_done = true;
            REL::Relocation<std::uintptr_t> player{ RE::VTABLE::PlayerControls[0] };
            REL::Relocation<std::uintptr_t> menus{ RE::VTABLE::MenuControls[0] };
            REL::Relocation<std::uintptr_t> ui{ RE::VTABLE::UI[0] };
            // PlayerCamera's second base: the third-person zoom reads the wheel here
            REL::Relocation<std::uintptr_t> camera{ RE::VTABLE::PlayerCamera[1] };
            s_origInputProcessing[0] = reinterpret_cast<InputProcessingFn>(player.write_vfunc(0, &Hook_PlayerInput));
            s_origInputProcessing[1] = reinterpret_cast<InputProcessingFn>(menus.write_vfunc(0, &Hook_MenuInput));
            s_origInputProcessing[2] = reinterpret_cast<InputProcessingFn>(ui.write_vfunc(0, &Hook_UiInput));
            s_origInputProcessing[3] = reinterpret_cast<InputProcessingFn>(camera.write_vfunc(0, &Hook_CameraInput));
            Log::info("Magelight: input receivers hooked (PlayerControls, MenuControls, UI, PlayerCamera): the game gets no input while "
                            "a page holds UI mode");
        }
