// Fallout 4's side of the host: the engine menu UI mode opens. It is there for what only a menu can ask of the
// engine, the pause and the world freeze: it takes no cursor and no input (EngineKeyboard.inl holds input).
// Included by src/Magelight.cpp, inside namespace Magelight.

    class MagelightFocusMenu final : public RE::GameMenuBase
    {
    public:
        MagelightFocusMenu()
        {
            using F = RE::UI_MENU_FLAGS;
            depthPriority = RE::UI_DEPTH_PRIORITY::kStandard;
            menuFlags.set(F::kAllowSaving);
            if (s_focusMenuPause.load()) menuFlags.set(F::kPausesGame);
            // with the pause it depends on (invariant 18)
            if (s_focusMenuPause.load() && s_focusMenuFreeze.load()) {
                menuFlags.set(F::kFreezeFrameBackground);
                Log::info("Magelight: world freeze ON (focus menu open)");
            }
            auto* scaleform = RE::BSScaleformManager::GetSingleton();
            if (!scaleform || !scaleform->LoadMovie(*this, uiMovie, "magelightfocus"))
                Log::error("Magelight: the focus menu's movie (Interface/magelightfocus.swf) did not load");
        }

        static RE::IMenu* Create(const RE::UIMessage&) { return new MagelightFocusMenu(); }

        RE::UI_MESSAGE_RESULTS ProcessMessage(RE::UIMessage& msg) override
        {
            GameTask::Scope pumpScope;
            // the game closing the menu (a load, a force-close): UI mode follows once the queue has run
            if (*msg.type == RE::UI_MESSAGE_TYPE::kHide && s_focused.load()) {
                s_focusMenuHideSeen.store(true);
                ArmFocusMenuCloseCheck();
            }
            return RE::GameMenuBase::ProcessMessage(msg);
        }
    };

    static bool EngineRegisterFocusMenu()
    {
        auto* ui = RE::UI::GetSingleton();
        if (!ui) return false;
        ui->RegisterMenu(Game::kFocusMenuName, MagelightFocusMenu::Create);
        return true;
    }
