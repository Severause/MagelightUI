// Skyrim's side of the host: which menus draw over the pages. Included by src/Magelight.cpp, inside namespace Magelight.

    // UI-mode entry, about 30 frames in, and every second while UI mode is on (the watchdog): notes the depth of
    // every open menu (one opened before the sink was registered has not been noted), then says what draws over the
    // pages. Logged again only when that changes. At entry it also says where the game's cursor sprite is and how
    // it stands (DescribeCursorSprite), once per change, since a second cursor over the page is its usual cause.
    // Flat only: SKSE VR also drains tasks on game job threads, which may run while the main thread changes the
    // menu stack, and the views are headset overlays there, never drawn among the menus.
    static void LogMenusOverPages(bool entry)
    {
        if (Game::IsVR()) return;
        auto* ui = RE::UI::GetSingleton();
        if (!ui) return;
        const RE::IMenu* overlay = MenuNamed(ui, MagelightOverlayMenu::MENU_NAME);
        // Ours, drawing nothing over the pages: the focus menu is an empty movie, and the vanilla cursor is kept
        // hidden while UI mode is on (HideVanillaCursor).
        const RE::IMenu* focus = MenuNamed(ui, MagelightFocusMenu::MENU_NAME);
        const RE::IMenu* cursor = MenuNamed(ui, RE::CursorMenu::MENU_NAME);
        bool past = false;
        bool cursorAfterPages = false;
        std::string over;
        for (const auto& menu : ui->menuStack) {
            const RE::IMenu* m = menu.get();
            if (!m) continue;
            const RE::BSFixedString* name = MenuNameOf(ui, m);
            if (name) NoteMenuDepth(*name, m);
            if (m == overlay) { past = true; continue; }
            if (m == cursor) cursorAfterPages = past;
            if (!past || m == focus || m == cursor) continue;
            if (!over.empty()) over += ", ";
            over += std::string(name && name->c_str() ? name->c_str() : "?") + " (" +
                    std::to_string(static_cast<int>(m->depthPriority)) + ")";
        }
        std::string line;
        if (s_engineComposite.load()) {
            line = "Magelight: the views draw after every menu (engine composite)";
        } else if (!UiPassActive() || !past) {
            line = s_endOfFrameFallback.load() && UiPassActive()
                       ? "Magelight: the views draw after every menu (the engine's end of frame, not in the UI pass)"
                       : "Magelight: the views draw after every menu (at Present, not in the UI pass)";
        } else {
            line = "Magelight: menus drawn over the pages: " + (over.empty() ? std::string("none") : over);
        }
        static std::string last;
        if (line != last) {
            last = line;
            Log::info("{}", line);
        }
        if (!entry) return;
        const bool uiPass = !s_engineComposite.load() && UiPassActive() && past;
        CURSORINFO ci;
        const bool windowsCursor = WindowsCursorOverGame(ci);
        const std::string cursorLine = fmt::format(
            "Magelight: the game's cursor while a page holds the mouse: {}, drawn {}; Windows' cursor {}",
            DescribeCursorSprite(ui), uiPass ? (cursorAfterPages ? "over the pages" : "under the pages") : "under the pages (the views draw last)",
            windowsCursor ? "SHOWS over the game" : "hidden over the game");
        static std::string lastCursor;
        if (cursorLine == lastCursor) return;
        lastCursor = cursorLine;
        Log::info("{}", cursorLine);
    }
