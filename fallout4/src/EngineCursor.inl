// Fallout 4's side of the host: the game's Cursor Menu is never opened for a page, so there is nothing of it to hide.
// Included by src/Magelight.cpp, inside namespace Magelight.

    static std::atomic<std::uint32_t> s_gameCursorSkips{ 0 };
    static bool CursorHiddenInAdvance() { return false; }
    static bool GameCursorSkipped() { return false; }
    static void HideVanillaCursor(bool) {}
    static void InstallCursorAdvanceHide() {}
    static void InstallGameCursorSkip() {}
    static void InstallCursorMenuPin() {}

    static std::string DescribeCursorSpriteNow(bool* shows, const void** movie)
    {
        if (shows) *shows = false;
        if (movie) *movie = nullptr;
        return "no Cursor Menu";
    }
