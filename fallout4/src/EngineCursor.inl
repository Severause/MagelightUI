// Fallout 4's side of the host: the game's Cursor Menu is never opened for a page, so there is nothing of it to hide.
// Included by src/Magelight.cpp, inside namespace Magelight.

    static std::atomic<std::uint32_t> s_gameCursorSkips{ 0 };
    static bool CursorHiddenInAdvance() { return false; }
    static bool GameCursorSkipped() { return false; }
    static void HideVanillaCursor(bool) {}
    static void InstallCursorAdvanceHide() {}
    static void InstallGameCursorSkip() {}
    static void InstallCursorMenuPin() {}

    // While a page holds the mouse a menu cursor is registered with the game, as the game's own menus do: with none
    // registered the game keeps the Windows cursor inside the middle half of its window. Main thread.
    static void HoldMenuCursor(bool hold)
    {
        static bool s_held = false;
        if (hold == s_held) return;
        auto* cursor = RE::MenuCursor::GetSingleton();
        if (!cursor) return;
        s_held = hold;
        const auto before = cursor->registeredCursors;
        if (hold) cursor->RegisterCursor();
        else cursor->UnregisterCursor();
        static int s_logged = 0;
        if (s_logged < 4) {
            ++s_logged;
            Log::info("Magelight: menu cursor {} the game ({} registered, {} before)", hold ? "registered with" : "given back to",
                cursor->registeredCursors, before);
        }
    }

    static std::string DescribeCursorSpriteNow(bool* shows, const void** movie)
    {
        if (shows) *shows = false;
        if (movie) *movie = nullptr;
        return "no Cursor Menu";
    }
