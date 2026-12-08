// Skyrim's side of the host: the carrier menu of the UI-pass composite. Included by src/Magelight.cpp, inside namespace Magelight.

    // The carrier: an invisible menu that exists for its PostDisplay, open only while an interactive view is
    // visible. In the menu stack it reads to the engine as an open menu, so Escape no longer opens the Journal
    // while it is up: it must never stay open over plain gameplay, and a click-through HUD view draws from the
    // end-of-frame hook instead behind a wrapper (s_endOfFrameFallback), else at Present. It takes no input: user
    // events and Scaleform events (the mouse and the keys a menu's movie reads) pass on to the menus below it.
    class MagelightOverlayMenu final : public RE::IMenu
    {
    public:
        static constexpr const char* MENU_NAME = "MagelightOverlay";

        MagelightOverlayMenu()
        {
            using F = RE::UI_MENU_FLAGS;
            depthPriority = 9;  // over the game's menus (3) and HUD, under the focus menu (10), which stays topmost
            // kAssignCursorToRenderer, as the HUD has: when a menu closes, the engine keeps or hides the cursor by the
            // topmost menu without it, and this menu (no kUsesCursor) would hide the cursor of the Journal or the
            // Inventory under it.
            menuFlags.set(F::kAllowSaving, F::kAssignCursorToRenderer);
            // Out of the capture the world freeze shows as its background, or a translucent page would show
            // its own stale copy under itself. Only while the freeze is enabled: "freezeWorld": false gives
            // back 0.30.6's carrier flags.
            if (s_freezeWorldCfg.load() && s_freezeSkipCapture.load())
                menuFlags.set(F::kSkipRenderDuringFreezeFrameScreenshot);
            if (auto* sm = RE::BSScaleformManager::GetSingleton()) {
                sm->LoadMovie(this, uiMovie, "magelightfocus");
            }
            s_carrierOpen.store(true);
        }

        ~MagelightOverlayMenu() override { s_carrierOpen.store(false); }

        static RE::IMenu* Create() { return new MagelightOverlayMenu(); }

        RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& msg) override
        {
            // IMenu::ProcessMessage feeds a Scaleform event to this menu's own movie and answers handled, which
            // would take the mouse and keys from every menu under depth 9 (the Tween, Stats and Level Up menus).
            if (msg.type == RE::UI_MESSAGE_TYPE::kUserEvent || msg.type == RE::UI_MESSAGE_TYPE::kScaleformEvent)
                return RE::UI_MESSAGE_RESULTS::kPassOn;
            return RE::IMenu::ProcessMessage(msg);
        }

        void PostDisplay() override { if (!s_engineComposite.load()) UiPassComposite(); }

        // VR object layout: see MagelightFocusMenu.
        REX::EnumSet<RE::UI_MENU_Unk09, std::uint32_t> vrUnk30{ RE::UI_MENU_Unk09::kNone };   // 30
        std::byte                                      vrUnk34{ 1 };                          // 34
        RE::BSFixedString                              vrMenuName{ MENU_NAME };               // 38
    };
    static_assert(sizeof(MagelightOverlayMenu) == 0x40, "MagelightOverlayMenu must match the VR IMenu size (0x40)");
    static bool EngineRegisterOverlayMenu()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui) return false;
        ui->Register(MagelightOverlayMenu::MENU_NAME, MagelightOverlayMenu::Create);
        return true;
    }
