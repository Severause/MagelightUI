// Skyrim's side of the host: the engine menu UI mode opens. Included by src/Magelight.cpp, inside namespace Magelight.

    // SimpleIME types its IME's result as Scaleform char events that reach the top menus, its menu (depth 13) first,
    // as its "Compatibility & Mod Author Guide" describes. While the page's field has SimpleIME's IME on
    // (s_fieldTextEntry), one reaching this menu goes into that field. SimpleIME frees the event after the frame, so it
    // is only read here. True: taken. Control characters are taken but not typed: their keys reach the page through
    // the key fallback. Game thread (the focus menu).
    static bool TakeImeHostChar(const RE::UIMessage& msg)
    {
        if (!s_fieldTextEntry.load() || !s_focused.load()) return false;
        const auto* d = static_cast<const RE::BSUIScaleformData*>(msg.data);
        if (!d || !d->scaleformEvent || d->scaleformEvent->type != RE::GFxEvent::EventType::kCharEvent) return false;
        // Scaleform's GFxCharEvent, which CommonLib does not declare: the UTF-16 unit follows the 4-byte event type.
        std::uint32_t code = 0;
        std::memcpy(&code, reinterpret_cast<const std::byte*>(d->scaleformEvent) + sizeof(RE::GFxEvent), sizeof(code));
        if (code < 0x20 || code == 0x7F || code > 0xFFFF) return true;
        static wchar_t s_high = 0;   // a high surrogate, until its low half comes
        wchar_t units[2]{};
        if (const std::size_t n = EditState::PairUnit(s_high, static_cast<wchar_t>(code), units)) QueueTypedText(units, n);
        s_imeHostCharGen.store(s_fieldEntryGen.load());
        static std::uint32_t s_loggedSession = ~0u;
        if (s_loggedSession != s_keySession.load()) {
            s_loggedSession = s_keySession.load();
            Log::info("Magelight: text from SimpleIME reaches the page's field");
        }
        return true;
    }

    class MagelightFocusMenu final : public RE::IMenu
    {
    public:
        static constexpr const char* MENU_NAME = "MagelightFocus";
        static constexpr std::int8_t kDepth = 10;   // above SA's carrier (0), below the CursorMenu

        MagelightFocusMenu()
        {
            using F = RE::UI_MENU_FLAGS;
            depthPriority = kDepth;
            inputContext  = RE::UserEvents::INPUT_CONTEXT_ID::kMenuMode;
            menuFlags.set(F::kUsesCursor, F::kUsesMenuContext, F::kDontHideCursorWhenTopmost,
                          F::kCustomRendering, F::kAllowSaving);
            if (s_focusMenuPause.load()) menuFlags.set(F::kPausesGame);
            // The world freeze opens with the pause it depends on, as the Journal's does. Never
            // kTopmostRenderedMenu: it stops the menus below this one drawing, and MagelightOverlay's
            // PostDisplay is the UI-pass composite (the page would fall back to Present, which frame
            // generation drops).
            if (s_focusMenuPause.load() && s_focusMenuFreeze.load()) {
                menuFlags.set(F::kFreezeFrameBackground);
                Log::info("Magelight: world freeze ON (focus menu open)");
            }
            if (auto* sm = RE::BSScaleformManager::GetSingleton()) {
                sm->LoadMovie(this, uiMovie, "magelightfocus");
            }
        }

        static RE::IMenu* Create() { return new MagelightFocusMenu(); }

        RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& msg) override
        {
            GameTask::Scope pumpScope;   // posts from here go through the pump (MagelightGameTask.h)
            if (msg.type == RE::UI_MESSAGE_TYPE::kUserEvent) {
                if (auto* d = static_cast<RE::BSUIMessageData*>(msg.data)) {
                    if (d->fixedStr == "Cancel") {
                        // Escape / gamepad B through the engine: exit UI mode
                        // (idempotent with the WndProc Escape path). A page
                        // that captured Escape (0.28.0) keeps it on THIS path
                        // too: on VR the keyboard poll is not muted, so a
                        // physical Escape reaches the engine's MenuControls as
                        // Cancel and closed the UI under a modal that had
                        // asked for the key (review 2026-09-09).
                        // A view holding the pad gets B from the gamepad router, which closes it itself. On flat
                        // the keyboard device is muted while UI mode is on, so this Cancel is the pad's.
                        if (UiModeViewHoldsPad()) return RE::UI_MESSAGE_RESULTS::kHandled;
                        // On VR it can be the physical Escape, which follows the keyboard; on flat it is the pad's,
                        // which stays the holder's (invariant 30).
                        if (!(VR::IsVRRuntime() ? EscapeCapturedByUiView() : EscapeCapturedByHolder())) {
                            Log::info("Magelight: Cancel through the focus menu - leaving UI mode");
                            GameTask::Post([]() { SetUIMode(false); });
                        }
                        return RE::UI_MESSAGE_RESULTS::kHandled;
                    }
                    // Every other menu-mode user event (Backspace, Enter,
                    // arrows, F-keys — the controlmap's 0x10 group) is the
                    // page's business and was already delivered through the
                    // window proc. Swallow it here so it cannot fall through
                    // to whatever engine menu sits beneath us (field
                    // 2026-09-03: the cursor froze right after Backspace).
                    static std::unordered_set<std::string> s_seen;
                    const std::string ev = d->fixedStr.c_str() ? d->fixedStr.c_str() : "";
                    if (s_seen.insert(ev).second)
                        Log::info("Magelight: menu user event '{}' swallowed by the focus menu", ev);
                    return RE::UI_MESSAGE_RESULTS::kHandled;
                }
            } else if (msg.type == RE::UI_MESSAGE_TYPE::kScaleformEvent) {
                if (TakeImeHostChar(msg)) return RE::UI_MESSAGE_RESULTS::kHandled;
            } else if (msg.type == RE::UI_MESSAGE_TYPE::kHide) {
                // Engine-initiated close (loading screen, force-close): UI mode must follow, decided once the
                // queue has run (CheckFocusMenuClosed): a hide of our own while UI mode is on (the held menu
                // closed before a re-entry's show) leaves the menu open again by then.
                if (s_focused.load()) {
                    s_focusMenuHideSeen.store(true);
                    ArmFocusMenuCloseCheck();
                }
            }
            return RE::IMenu::ProcessMessage(msg);
        }

        void PostDisplay() override {}  // kCustomRendering: nothing to draw

        // ── Skyrim VR object layout (0.17.2) ─────────────────────────────
        // IMenu is 0x30 bytes on SE/AE but 0x40 on VR: the VR engine keeps
        // unk30 (set through the VR-only vfunc 09), unk34 and a
        // BSFixedString menuName at 0x38 on EVERY menu. CommonLibSSE-NG's
        // cross-runtime build leaves those out of the struct and reaches
        // them by relocation (GetVRRuntimeData -> this+0x30), so an object
        // allocated at the SE size hands the VR engine garbage past its end:
        // opening this menu crashed SkyrimVR.exe reading menuName on the
        // first F10 in the headset (2026-09-03, VR-2 field pass). These
        // members reproduce the VR tail exactly; on SE they are dead weight
        // the engine never looks at.
        REX::EnumSet<RE::UI_MENU_Unk09, std::uint32_t> vrUnk30{ RE::UI_MENU_Unk09::kNone };   // 30
        std::byte                                      vrUnk34{ 1 };                          // 34
        RE::BSFixedString                              vrMenuName{ MENU_NAME };               // 38
    };
    static_assert(sizeof(MagelightFocusMenu) == 0x40, "MagelightFocusMenu must match the VR IMenu size (0x40)");
    static bool EngineRegisterFocusMenu()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui) return false;
        ui->Register(MagelightFocusMenu::MENU_NAME, MagelightFocusMenu::Create);
        return true;
    }
