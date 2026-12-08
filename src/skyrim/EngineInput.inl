// Skyrim's side of the host: the input and menu sinks. Included by src/Magelight.cpp, inside namespace Magelight.

    // Menu sink only: there the menu map may be read in place (MenuNamed).
    static void NoteMenuForGamepad(const RE::BSFixedString& name, bool opening)
    {
        const std::string_view n(name.c_str() ? name.c_str() : "");
        if (n.empty() || n == MagelightFocusMenu::MENU_NAME || n == MagelightOverlayMenu::MENU_NAME ||
            n == RE::CursorMenu::MENU_NAME)
            return;
        bool takesPad = false;
        if (opening) {
            auto* ui = RE::UI::GetSingleton();
            const RE::IMenu* m = ui ? MenuNamed(ui, name) : nullptr;
            takesPad = m && m->UsesMenuContext() && m->depthPriority >= MagelightFocusMenu::kDepth;
        }
        std::lock_guard<std::mutex> lk(s_padMenusMutex);
        if (takesPad) s_padMenus.insert(std::string(n));
        else s_padMenus.erase(std::string(n));
        s_padMenuCount.store(static_cast<int>(s_padMenus.size()));
    }

    class InputSink final : public RE::BSTEventSink<RE::InputEvent*> {
    public:
        static InputSink* GetSingleton()
        {
            static InputSink sink;
            return &sink;
        }
        RE::BSEventNotifyControl ProcessEvent(
            RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
        {
            GameTask::Scope pumpScope;   // posts from here go through the pump (MagelightGameTask.h)
            if (!a_events) return RE::BSEventNotifyControl::kContinue;
            const bool focused = s_focused.load() && !s_renderDead.load();
            // While UI mode is on, keyboard button events END here: the page
            // already received the key through the window proc, and every
            // sink registered after ours (other mods' hotkeys) would
            // otherwise act on a key that was typed into a text field. The
            // event chain is relinked in place — the engine's own sinks run
            // before ours and are unaffected (menu context handles them).
            // Mouse events pass through; the gamepad is GamepadSink's, which
            // runs before the engine's sinks (1.6.0).
            RE::InputEvent* prev = nullptr;
            for (auto* e = *a_events; e; ) {
                RE::InputEvent* next = e->next;
                const auto type = e->GetEventType();
                if (type == RE::INPUT_EVENT_TYPE::kButton) {
                    const auto* b = e->AsButtonEvent();
                    if (!b) { prev = e; e = next; continue; }
                    if (b->GetDevice() == RE::INPUT_DEVICE::kKeyboard) {
                        const auto code = b->GetIDCode();
                        bool consumed = false;   // toggle key / Escape / a bound hotkey: never typed
                        if (b->IsDown()) {
                            if (code == s_toggleKey.load()) { ToggleVisible(); consumed = true; }
                            else if (focused && code == 0x01) {
                                // Escape through the SINK: the window-proc
                                // Escape needs OS focus (VR mirror window,
                                // alt-tabbed game). Idempotent with it.
                                if (EscapeCapturedByUiView()) {
                                    // The page owns Escape (0.28.0). On VR the sink IS the
                                    // key path, so hand it the key; on flat the window proc
                                    // already queued it.
                                    if (VR::IsVRRuntime()) {
                                        QueueInput(WM_KEYDOWN, VK_ESCAPE, Input::SyntheticKeyLParam(VK_ESCAPE, false));
                                        QueueInput(WM_KEYUP, VK_ESCAPE, Input::SyntheticKeyLParam(VK_ESCAPE, true));
                                    }
                                } else {
                                    Log::info("Magelight: Escape via sink — leaving UI mode");
                                    GameTask::Post([]() { SetUIMode(false); });
                                }
                                consumed = true;
                            }
                            else consumed = Api4::DispatchHotkey(code);   // v4 / manifest hotkey bindings
                        } else if (code == s_toggleKey.load() || code == 0x01) {
                            consumed = true;   // the release of a key we swallowed on press
                        }
                        // VR only: the window gets no key messages, so the page
                        // is typed from the engine device instead. On flat the
                        // window proc already does this — never both.
                        // Presses and releases are noted outside UI mode too, so a key held
                        // across an entry never repeats into a page that did not get its press.
                        if (VR::IsLive()) {
                            const bool deliver = focused && !consumed;
                            if (b->IsDown()) {
                                NoteVrKeyPress(code, deliver);
                                if (deliver) QueueScancodeAsText(code, KeyPhase::Down);
                            } else if (!b->IsPressed()) {
                                NoteVrKeyPress(code, false);
                                if (deliver) QueueScancodeAsText(code, KeyPhase::Up);
                            } else if (deliver && VrKeyRepeatDue(code, b->HeldDuration())) {
                                QueueScancodeAsText(code, KeyPhase::Repeat);
                            }
                        }
                        if (focused) {
                            // unlink: keys typed into a page stay in the page
                            if (prev) prev->next = next;
                            else *const_cast<RE::InputEvent**>(a_events) = next;
                            e = next;
                            continue;
                        }
                        prev = e; e = next;
                        continue;
                    }
                    // VR controllers (kVivePrimary..kWMRSecondary): record the
                    // edge for the VR presenter's laser (VR-3) and give the
                    // headset a way OUT of UI mode — B/Y on either hand closes,
                    // the VR twin of Escape. Events pass through untouched.
                    {
                        const int dev = static_cast<int>(b->GetDevice());
                        if (dev >= static_cast<int>(RE::INPUT_DEVICE::kVivePrimary) &&
                            dev <= static_cast<int>(RE::INPUT_DEVICE::kWMRSecondary)) {
                            const auto vrcode = b->GetIDCode();
                            VR::NoteButton(dev, vrcode, b->Value());   // analog LEVEL, not IsDown (see MagelightVR.h)
                            if (focused && b->IsDown() && vrcode == RE::BSOpenVRControllerDevice::Keys::kBY) {
                                // A mod that bound B/Y (bare or chorded) for the
                                // UI-mode view owns open/close on it — its callback
                                // fires from the hotkey tick, and running our exit
                                // as well turned one Grip+B/Y into close + re-open
                                // (SA, VR field log 2026-09-12 14:20). Everyone else
                                // keeps the built-in way out.
                                const auto uiView = static_cast<ViewId>(s_uiModeView.load());
                                if (VR::ViewBindsButton(uiView, VR::kButtonApplicationMenu)) {
                                    Log::info("Magelight: controller B/Y (device {}) — view {} binds it; built-in exit skipped", dev, uiView);
                                } else {
                                    Log::info("Magelight: controller B/Y (device {}) — leaving UI mode", dev);
                                    GameTask::Post([]() { SetUIMode(false); });
                                }
                            }
                            // M7: while a page is focused the trigger CLICKS the
                            // panel (via the laser's queued WM_LBUTTON*) and must
                            // not also swing the weapon — unlink it so no later
                            // sink sees it. B/Y stays linked (its exit is queued
                            // above); every other control passes through.
                            if (focused && vrcode == RE::BSOpenVRControllerDevice::Keys::kTrigger) {
                                if (prev) prev->next = next;
                                else *const_cast<RE::InputEvent**>(a_events) = next;
                                e = next;
                                continue;
                            }
                            prev = e; e = next;
                            continue;
                        }
                    }
                    if (!focused || b->GetDevice() != RE::INPUT_DEVICE::kMouse) { prev = e; e = next; continue; }
                    if (VR::IsLive()) { prev = e; e = next; continue; }   // VR: the laser is the only pointer
                    using MK = RE::BSWin32MouseDevice::Key;
                    const LPARAM pos = PackCursorPos();
                    switch (b->GetIDCode()) {
                    case MK::kLeftButton:
                        if (b->IsDown()) { QueueInput(WM_LBUTTONDOWN, 0, pos); s_mouseDown.store(true); }
                        else if (b->IsUp()) { QueueInput(WM_LBUTTONUP, 0, pos); s_mouseDown.store(false); }
                        break;
                    case MK::kRightButton:
                        if (b->IsDown()) QueueInput(WM_RBUTTONDOWN, 0, pos);
                        else if (b->IsUp()) QueueInput(WM_RBUTTONUP, 0, pos);
                        break;
                    case MK::kMiddleButton:
                        if (b->IsDown()) QueueInput(WM_MBUTTONDOWN, 0, pos);
                        else if (b->IsUp()) QueueInput(WM_MBUTTONUP, 0, pos);
                        break;
                    case MK::kButton3:   // the side buttons, back then forward (DIMOUSESTATE2 order)
                    case MK::kButton4: {
                        const WORD x = b->GetIDCode() == MK::kButton3 ? XBUTTON1 : XBUTTON2;
                        if (b->IsDown()) {
                            QueueInput(WM_XBUTTONDOWN, MAKEWPARAM(0, x), pos);
                            static std::atomic<bool> s_logged{ false };
                            if (!s_logged.exchange(true))
                                Log::info("Magelight: mouse button {} pressed over a page (sent as {})",
                                    b->GetIDCode() == MK::kButton3 ? 4 : 5, x == XBUTTON1 ? "back" : "forward");
                        } else if (b->IsUp()) {
                            QueueInput(WM_XBUTTONUP, MAKEWPARAM(0, x), pos);
                        }
                        break;
                    }
                    case MK::kWheelUp:
                        if (b->IsDown()) QueueInput(WM_MOUSEWHEEL, MAKEWPARAM(0, WHEEL_DELTA), pos);
                        break;
                    case MK::kWheelDown:
                        if (b->IsDown())
                            QueueInput(WM_MOUSEWHEEL,
                                MAKEWPARAM(0, static_cast<WORD>(-WHEEL_DELTA)), pos);
                        break;
                    default:
                        break;
                    }
                } else if (focused && type == RE::INPUT_EVENT_TYPE::kMouseMove && !VR::IsLive()) {
                    const auto* mm = e->AsMouseMoveEvent();
                    QueueInput(WM_MOUSEMOVE, 0,
                        PackCursorPos(mm ? mm->mouseInputX : 0, mm ? mm->mouseInputY : 0));
                } else if (type == RE::INPUT_EVENT_TYPE::kThumbstick) {
                    if (const auto* ts = e->AsThumbstickEvent()) {
                        const int dev = static_cast<int>(ts->GetDevice());
                        if (dev >= static_cast<int>(RE::INPUT_DEVICE::kVivePrimary) &&
                            dev <= static_cast<int>(RE::INPUT_DEVICE::kWMRSecondary)) {
                            VR::NoteThumbstick(dev, ts->xValue, ts->yValue);
                            // M7: don't let the stick turn/move the player while a
                            // page is focused (VR-3.1 will map it to scroll).
                            if (focused) {
                                if (prev) prev->next = next;
                                else *const_cast<RE::InputEvent**>(a_events) = next;
                                e = next;
                                continue;
                            }
                        }
                    }
                }
                prev = e; e = next;
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // 1.11.0: the pad chord that opens the mod list (Magelight.json launcher.padChord). GamepadSink only. True: the
    // event is the chord's and the game must not act on it - the press that completed the chord, then that button's
    // held repeats and its release. Only with no page up: the chord opens the list, and B closes it like any page.
    // The modifier's own press reached the game before the chord was known.
    static bool ListPadChordTakes(Gamepad::Control c, const RE::ButtonEvent& b)
    {
        static bool s_taken = false;   // the chord's button is still down from the press that opened the list
        const std::uint32_t chord = s_listPadChord.load();
        const std::uint32_t button = chord & 0xFF, modifier = chord >> 8;
        if (!button || Gamepad::Index(c) != button) return false;
        if (b.IsDown()) {
            s_taken = false;
            if (s_focused.load() || !(s_gamepadHeld.load() & (1u << modifier))) return false;
            s_taken = true;
            Launcher::Toggle("gamepad");
            return true;
        }
        if (!s_taken) return false;
        if (b.IsUp()) s_taken = false;
        return true;
    }

    // The gamepad layer's sink (1.6.0), put AHEAD of the engine's own input sinks (PrependEventSink): a pad event the
    // router consumes is unlinked before MenuControls and PlayerControls see it, so the game never acts on a button
    // the page owns. The engine names pad buttons from the top input context, which while a page is open is the
    // Cursor Menu's: B never arrives as Cancel there, and the gameplay names it falls back to reach PlayerControls.
    // Every engine pad event passes the router whether or not a view holds the pad, or its press/release bookkeeping
    // breaks. Mouse events are only noted here (the device in use) and stay InputSink's.
    class GamepadSink final : public RE::BSTEventSink<RE::InputEvent*> {
    public:
        static GamepadSink* GetSingleton()
        {
            static GamepadSink sink;
            return &sink;
        }
        RE::BSEventNotifyControl ProcessEvent(
            RE::InputEvent* const* a_events, RE::BSTEventSource<RE::InputEvent*>*) override
        {
            GameTask::Scope pumpScope;   // posts from here go through the pump (MagelightGameTask.h)
            if (!a_events || !BeginGamepadBatch(*a_events == nullptr)) return RE::BSEventNotifyControl::kContinue;
            s_mouseLeftInBatch = false;
            RE::InputEvent* prev = nullptr;
            for (auto* e = *a_events; e; ) {
                RE::InputEvent* next = e->next;
                bool consumed = false;
                const auto type = e->GetEventType();
                if (type == RE::INPUT_EVENT_TYPE::kButton) {
                    const auto* b = e->AsButtonEvent();
                    if (b && b->GetDevice() == RE::INPUT_DEVICE::kGamepad) {
                        if (s_gamepadTuning.trace && (b->IsDown() || b->IsUp()))
                            Log::info("Magelight: gamepad button {} value {:.2f} user event '{}' contexts [{}]",
                                b->GetIDCode(), b->Value(), b->QUserEvent().c_str() ? b->QUserEvent().c_str() : "",
                                Game::InputContextStackText());
                        const auto control = Gamepad::FromSkseKeycode(SKSE::InputMap::GamepadMaskToKeycode(b->GetIDCode()));
                        NoteGamepadControl(control, b->Value() >= 0.1f);
                        consumed = s_gamepadRouter.Button(control, b->Value());
                        if (ListPadChordTakes(control, *b)) consumed = true;
                    } else if (b && b->GetDevice() == RE::INPUT_DEVICE::kMouse && b->IsDown()) {
                        if (b->GetIDCode() == RE::BSWin32MouseDevice::Key::kLeftButton) s_mouseLeftInBatch = true;
                        s_gamepadRouter.OtherDeviceActivity();
                        ReleaseGamepadCursorPress();   // before InputSink queues this button's own press
                    }
                } else if (type == RE::INPUT_EVENT_TYPE::kMouseMove) {
                    const auto* mm = e->AsMouseMoveEvent();
                    if (mm && (mm->mouseInputX || mm->mouseInputY)) s_gamepadRouter.OtherDeviceActivity();
                } else if (type == RE::INPUT_EVENT_TYPE::kThumbstick) {
                    const auto* ts = e->AsThumbstickEvent();
                    if (ts && ts->GetDevice() == RE::INPUT_DEVICE::kGamepad)
                        consumed = s_gamepadRouter.Stick(
                            ts->IsLeft() ? Gamepad::Control::LeftStick : Gamepad::Control::RightStick, ts->xValue, ts->yValue);
                }
                if (consumed) {
                    if (prev) prev->next = next;
                    else *const_cast<RE::InputEvent**>(a_events) = next;
                } else {
                    prev = e;
                }
                e = next;
            }
            EndGamepadBatch();
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    // Menu traffic while UI mode is on: which engine menus open and close
    // around us. The cursor only moves while a kUsesCursor menu is topmost,
    // so a stray open/close is the first thing to look at when it freezes.
    // Every menu's depth is noted the first time it opens (NoteMenuDepth).
    // The engine sends these from the thread processing UI messages, which is
    // not always the main thread (field logs show job threads on AE).
    class MenuSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent> {
    public:
        static MenuSink* GetSingleton() { static MenuSink s; return &s; }
        RE::BSEventNotifyControl ProcessEvent(
            const RE::MenuOpenCloseEvent* e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            if (e && e->opening) {
                if (auto* ui = RE::UI::GetSingleton()) NoteMenuDepth(e->menuName, MenuNamed(ui, e->menuName));
            }
            if (e) NoteMenuForGamepad(e->menuName, e->opening);
            if (e && e->menuName == RE::MainMenu::MENU_NAME) s_mainMenuOpen.store(e->opening);
            if (e && e->menuName == RE::LoadingMenu::MENU_NAME) {
                if (e->opening) s_loadingOpens.fetch_add(1);
                s_loadingMenuOpen.store(e->opening);
            }
            if (e && !s_focused.load() && e->menuName.c_str() &&
                GetTickCount64() - s_uiModeExitedMs.load() < 3000) {
                const std::string_view name(e->menuName.c_str());
                if (name == RE::CursorMenu::MENU_NAME || name == MagelightFocusMenu::MENU_NAME ||
                    name == MagelightOverlayMenu::MENU_NAME)
                    Log::info("Magelight: menu '{}' {} after UI mode ended", name, e->opening ? "OPENED" : "CLOSED");
            }
            if (e && s_focused.load()) {
                Log::info("Magelight: menu '{}' {} while UI mode is on",
                    e->menuName.c_str() ? e->menuName.c_str() : "?", e->opening ? "OPENED" : "CLOSED");
                // A reopened Cursor Menu is a new movie, shown: hide it now, not at the next once-a-second pass. The
                // sink can run off the main thread, so the hide is posted (and FrameWork repeats it a few frames);
                // with skipGameCursor the sprite is not drawn meanwhile anyway.
                // With the AdvanceMovie hook, a new movie may sit at the old one's address: its root is hidden again.
                if (e->opening && e->menuName.c_str() && CursorHiddenInAdvance() &&
                    std::string_view(e->menuName.c_str()) == RE::CursorMenu::MENU_NAME)
                    s_cursorRootStale.store(true);
                if (e->opening && e->menuName.c_str() && !CursorHiddenInAdvance() &&
                    std::string_view(e->menuName.c_str()) == RE::CursorMenu::MENU_NAME && !Game::IsVR()) {
                    GameTask::Scope scope;
                    s_cursorRehideFrames.store(8);
                    GameTask::Post([]() { if (s_focused.load()) HideVanillaCursor(true); });
                }
            }
            return RE::BSEventNotifyControl::kContinue;
        }
    };
    // sinks run in registration order; GamepadSink goes ahead of MenuControls and PlayerControls
    static bool EngineRegisterInputSinks()
    {
        auto* mgr = RE::BSInputDeviceManager::GetSingleton();
        if (!mgr) return false;
        mgr->AddEventSink(InputSink::GetSingleton());
        mgr->PrependEventSink(GamepadSink::GetSingleton());
        return true;
    }

    static void EngineRegisterMenuSink()
    {
        if (auto* ui = RE::UI::GetSingleton()) ui->AddEventSink(MenuSink::GetSingleton());
    }
