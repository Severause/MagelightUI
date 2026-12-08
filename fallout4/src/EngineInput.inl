// Fallout 4's side of the host: the menu sink. The input hooks are EngineKeyboard.inl's. Included by src/Magelight.cpp,
// inside namespace Magelight.

    class MenuSink final : public RE::BSTEventSink<RE::MenuOpenCloseEvent> {
    public:
        static MenuSink* GetSingleton() { static MenuSink s; return &s; }
        RE::BSEventNotifyControl ProcessEvent(const RE::MenuOpenCloseEvent& e, RE::BSTEventSource<RE::MenuOpenCloseEvent>*) override
        {
            const char* raw = e.menuName.c_str();
            const std::string_view name(raw ? raw : "");
            {
                static std::mutex s_seenMutex;
                static std::unordered_set<std::string> s_seen;
                std::lock_guard<std::mutex> lk(s_seenMutex);
                if (s_seen.insert(std::string(name)).second) Log::info("Magelight: menu '{}' seen", name);
            }
            if (name == "MainMenu") s_mainMenuOpen.store(e.opening);
            if (name == "LoadingMenu") {
                if (e.opening) s_loadingOpens.fetch_add(1);
                s_loadingMenuOpen.store(e.opening);
            }
            if (s_focused.load())
                Log::info("Magelight: menu '{}' {} while UI mode is on", name, e.opening ? "OPENED" : "CLOSED");
            return RE::BSEventNotifyControl::kContinue;
        }
    };

    static bool EngineRegisterInputSinks() { return true; }

    static void EngineRegisterMenuSink()
    {
        if (auto* ui = RE::UI::GetSingleton()) ui->RegisterSink<RE::MenuOpenCloseEvent>(MenuSink::GetSingleton());
    }
