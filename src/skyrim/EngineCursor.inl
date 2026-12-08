// Skyrim's side of the host: the game's Cursor Menu while a page holds the mouse, and the menu map. Included by src/Magelight.cpp, inside namespace Magelight.

    // The Cursor Menu's own AdvanceMovie hides its movie while a page holds UI mode and shows it again after,
    // as PrismaUI does, so the movie's state is only changed where the game updates it, never from a task (a mod reads
    // it from its input hook, and two threads in the movie at once crash). The hide is set after the advance: the game
    // shows the movie again earlier in the frame, and nothing between the advance and the menu's PostDisplay does.
    // PrismaUI's own hook on this slot sets visibility before its call through, so ours is last in either order.
    // s_hiddenCursorMovie is the movie it last hid; a new movie at the same address is shown anyway. On VR the root is
    // made transparent too, once per movie (the engine never resets the root), as SeverActions 4.5 does for its own
    // pages, the one hide of the VR quill known to work; whether hiding the movie alone would do there is untested.
    // s_cursorRootStale: the Cursor Menu reopened, so the movie the hook sees may be a new one at the old address.
    static std::atomic<bool> s_cursorRootStale{ false };
    // VR: the root shows again (another writer: SeverActions before 1.6.1 restores it when its own page closes, even
    // with another mod's page up). Read every 15th advance, on the advance's own thread.
    static bool CursorRootShown(RE::GFxMovieView* movie)
    {
        static std::uint32_t s_n = 0;
        if (!Game::IsVR() || ++s_n % 15) return false;
        RE::GFxValue visible;
        return movie->GetVariable(&visible, "_root._visible") && visible.IsBool() && visible.GetBool();
    }
    static void SetCursorRootHidden(RE::GFxMovieView* movie, bool hide)
    {
        if (!Game::IsVR()) return;
        movie->SetVariableDouble("_root._alpha", hide ? 0.0 : 100.0);
        movie->SetVariable("_root._visible", RE::GFxValue(!hide));
    }
    using CursorAdvanceMovieFn = void (*)(RE::IMenu*, float, std::uint32_t);
    static CursorAdvanceMovieFn s_origCursorAdvanceMovie = nullptr;
    static bool CursorHiddenInAdvance() { return s_origCursorAdvanceMovie != nullptr; }
    static void Hook_CursorAdvanceMovie(RE::IMenu* self, float interval, std::uint32_t currentTime)
    {
        if (s_origCursorAdvanceMovie) s_origCursorAdvanceMovie(self, interval, currentTime);
        RE::GFxMovieView* movie = self ? self->uiMovie.get() : nullptr;
        if (!movie) return;
        if (s_focused.load()) {
            if (movie->GetVisible()) movie->SetVisible(false);
            const bool stale = s_cursorRootStale.exchange(false);
            if (s_hiddenCursorMovie.exchange(movie) != movie || stale || CursorRootShown(movie))
                SetCursorRootHidden(movie, true);
        } else if (s_hiddenCursorMovie.load() == movie) {
            movie->SetVisible(true);
            SetCursorRootHidden(movie, false);
            s_hiddenCursorMovie.store(nullptr);
        }
    }

    static void InstallCursorAdvanceHide()
    {
        static bool s_done = false;
        if (s_done) return;
        s_done = true;
        // VR too (1.6.1): the vanilla quill showed at the pages' edges. The pin patches slot 4 of this vtable on VR too.
        REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_CursorMenu[0] };
        s_origCursorAdvanceMovie = reinterpret_cast<CursorAdvanceMovieFn>(vtbl.write_vfunc(0x5, &Hook_CursorAdvanceMovie));
        Log::info("Magelight: the game's cursor is hidden in its own menu's update while a page holds the mouse "
                        "(Cursor Menu AdvanceMovie)");
    }

    // Game thread. The fallback for Hook_CursorAdvanceMovie, which does nothing here once it is installed.
    // The CursorMenu stays OPEN while UI mode is on (it drives the MenuCursor position) but its sprite
    // must not draw: at Present it lands under the overlay, but in the UI pass the CursorMenu draws after us, on top.
    // The sprite is the menu's movie, whose root is made transparent (flat only: VR keeps its own pointer path): the
    // engine re-shows the movie itself every frame, which made GFxMovieView::SetVisible blink, but never touches the
    // root's own _alpha/_visible, and a reskinned cursor movie hides the same way. FrameWork re-asserts this shortly
    // after entry, every second, and for a few frames after the Cursor Menu reopens (s_cursorRehideFrames: with
    // "pinGameCursor" false it is not kept open, so another menu's open that makes the engine close and re-show it
    // builds a new, visible movie, which drew over the pages until the next second); exit restores the root.
    // The Windows cursor is left to the engine, which keeps it hidden over the game (a minimize and restore hides a
    // stray one again). Never call MenuCursor::SetCursorVisibility here: its show is a forced ShowCursor(TRUE) loop
    // until the count is >= 0, not a restore of the earlier state, so the Windows cursor stayed up beside the game's
    // after a page closed. Whether ShowCursor's per-thread count also played a part is suspected, not verified;
    // SampleCursorState logs the threads.
    static void HideVanillaCursor(bool hide)
    {
        if (Game::IsVR() || CursorHiddenInAdvance()) return;
        if (!hide) s_hiddenCursorMovie.store(nullptr);
        if (auto* ui = RE::UI::GetSingleton()) {
            if (const auto menu = ui->GetMenu(RE::CursorMenu::MENU_NAME); menu && menu->uiMovie) {
                menu->uiMovie->SetVariableDouble("_root._alpha", hide ? 0.0 : 100.0);
                menu->uiMovie->SetVariable("_root._visible", RE::GFxValue(!hide));
                if (hide) s_hiddenCursorMovie.store(menu->uiMovie.get());
            }
        }
    }

    // The game draws its cursor in the Cursor Menu's PostDisplay (a kCustomRendering menu). While a page holds UI mode
    // on flat that draw is skipped, so nothing that shows the sprite again (a cursor replacer's script, another mod, a
    // rebuilt menu) can put the game's cursor over Magelight's. The menu stays open and keeps moving the MenuCursor;
    // Hook_CursorAdvanceMovie hides the movie as well. "skipGameCursor": false installs nothing. Main thread (the UI pass).
    using CursorPostDisplayFn = void (*)(RE::IMenu*);
    static CursorPostDisplayFn s_origCursorPostDisplay = nullptr;
    // Draws skipped since the last watchdog pass (it logs the first count of a session: proof the skip works).
    static std::atomic<std::uint32_t> s_gameCursorSkips{ 0 };
    static bool GameCursorSkipped() { return s_origCursorPostDisplay && s_focused.load() && !s_renderDead.load(); }
    static void Hook_CursorPostDisplay(RE::IMenu* self)
    {
        if (GameCursorSkipped()) {
            s_gameCursorSkips.fetch_add(1);
            return;
        }
        if (s_origCursorPostDisplay) s_origCursorPostDisplay(self);
    }

    static void InstallGameCursorSkip()
    {
        static bool s_done = false;
        if (s_done) return;
        s_done = true;
        // Not on VR: the headset has its own pointer path and HideVanillaCursor leaves VR alone too.
        if (Game::IsVR() || !s_skipGameCursor) {
            Log::info("Magelight: the game's cursor draw is left alone ({})",
                            Game::IsVR() ? "VR" : "Magelight.json skipGameCursor false");
            return;
        }
        REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_CursorMenu[0] };
        s_origCursorPostDisplay = reinterpret_cast<CursorPostDisplayFn>(vtbl.write_vfunc(0x6, &Hook_CursorPostDisplay));
        Log::info("Magelight: the game's cursor is not drawn while a page holds the mouse (Cursor Menu PostDisplay)");
    }

    // While a page holds UI mode the Cursor Menu is not closed. When another menu opens over a page, the engine closes
    // the Cursor Menu and opens a new one within a frame or two, and a mod that reads the cursor's movie every frame
    // (a gamepad cursor hide reading "_root" from its input hook) crashes on the half-built or half-torn-down one.
    // Only kHide is refused, as PrismaUI does for its own focus, and only while the page's menu still holds the cursor:
    // the exit's hide arrives after s_focused is cleared, and when the game closes the focus menu itself (UI mode then
    // follows a frame later, CheckFocusMenuClosed) the menu is off the stack by the time the cursor's hide is read.
    // kForceHide always passes. "pinGameCursor": false installs nothing. Runs on the thread processing UI messages (on
    // AE not always the main thread, see MenuSink): it reads atomics and the menu stack only.
    static bool FocusMenuHoldsCursor()
    {
        if (!s_focusMenuRegistered) return true;   // no focus menu: Magelight shows and hides the cursor itself
        return Game::IsMenuOpen(Game::Menu::Focus);
    }
    using CursorProcessMessageFn = RE::UI_MESSAGE_RESULTS (*)(RE::IMenu*, RE::UIMessage&);
    static CursorProcessMessageFn     s_origCursorProcessMessage = nullptr;
    static std::atomic<std::uint64_t> s_cursorPinLoggedMs{ 0 };   // GetTickCount64 of the last kept-open log line
    static RE::UI_MESSAGE_RESULTS Hook_CursorProcessMessage(RE::IMenu* self, RE::UIMessage& msg)
    {
        if (msg.type == RE::UI_MESSAGE_TYPE::kHide && s_focused.load() && FocusMenuHoldsCursor()) {
            const std::uint64_t now = GetTickCount64();
            if (now - s_cursorPinLoggedMs.load() > 10000) {
                s_cursorPinLoggedMs.store(now);
                Log::info("Magelight: the Cursor Menu kept open while a page holds UI mode (the engine asked to "
                                "close it, as it does when another menu opens over the page)");
            }
            return RE::UI_MESSAGE_RESULTS::kIgnore;
        }
        return s_origCursorProcessMessage ? s_origCursorProcessMessage(self, msg) : RE::UI_MESSAGE_RESULTS::kPassOn;
    }

    static void InstallCursorMenuPin()
    {
        static bool s_done = false;
        if (s_done) return;
        s_done = true;
        if (!s_pinGameCursor) {
            Log::info("Magelight: the game's Cursor Menu is left to the engine (Magelight.json pinGameCursor false)");
            return;
        }
        REL::Relocation<std::uintptr_t> vtbl{ RE::VTABLE_CursorMenu[0] };
        s_origCursorProcessMessage =
            reinterpret_cast<CursorProcessMessageFn>(vtbl.write_vfunc(0x4, &Hook_CursorProcessMessage));
        Log::info("Magelight: the game's Cursor Menu stays open while a page holds UI mode (Cursor Menu ProcessMessage)");
    }

    // Menu depth diagnostics. In the UI-pass composite the views draw in MagelightOverlay's PostDisplay, so every
    // menu the engine renders after it in its stack (a higher depthPriority, or the same one opened later) draws
    // over the pages and the cursor; something drawn at Present (an ImGui overlay) is not a menu and is not listed.
    // Each menu's depth and flags are logged once per process, the first time it is seen open, which builds the
    // table a depth choice needs. Game thread only: the menu sink (VR too), and on flat the UI-mode entry task and
    // the once-a-second watchdog (LogMenusOverPages).
    static std::string MenuFlagNames(REX::EnumSet<RE::UI_MENU_FLAGS, std::uint32_t> flags)
    {
        using F = RE::UI_MENU_FLAGS;
        static constexpr std::pair<F, const char*> kNames[] = {
            { F::kPausesGame, "pauses" },          { F::kAlwaysOpen, "alwaysOpen" },
            { F::kUsesCursor, "usesCursor" },      { F::kModal, "modal" },
            { F::kTopmostRenderedMenu, "topmostRendered" }, { F::kCustomRendering, "customRendering" },
            { F::kRendersOffscreenTargets, "offscreenTargets" }, { F::kApplicationMenu, "application" },
            { F::kDontHideCursorWhenTopmost, "keepsCursor" }, { F::kAssignCursorToRenderer, "cursorToRenderer" },
            { F::kSkipRenderDuringFreezeFrameScreenshot, "skipsFreezeCapture" },
        };
        std::string names;
        for (const auto& [flag, name] : kNames) {
            if (!flags.all(flag)) continue;
            if (!names.empty()) names += ',';
            names += name;
        }
        return names;
    }

    static void NoteMenuDepth(const RE::BSFixedString& name, const RE::IMenu* menu)
    {
        static std::unordered_set<std::string> seen;
        if (!menu || !name.c_str() || !seen.insert(name.c_str()).second) return;
        Log::info("Magelight: menu '{}' depth {} flags 0x{:X} [{}]", name.c_str(),
                        static_cast<int>(menu->depthPriority), menu->menuFlags.underlying(),
                        MenuFlagNames(menu->menuFlags));
    }

    // The menu registered under `name`, or nullptr; the map entry read in place (the sink runs inside the engine's
    // menu dispatch).
    static const RE::IMenu* MenuNamed(RE::UI* ui, const RE::BSFixedString& name)
    {
        const auto it = ui->menuMap.find(name);
        return it != ui->menuMap.end() ? it->second.menu.get() : nullptr;
    }

    // The name `menu` is registered under, or nullptr.
    static const RE::BSFixedString* MenuNameOf(RE::UI* ui, const RE::IMenu* menu)
    {
        for (const auto& [name, entry] : ui->menuMap) {
            if (entry.menu.get() == menu) return &name;
        }
        return nullptr;
    }

    // The game's cursor sprite as the log describes it: the Cursor Menu open or not, its depth, whether its movie is
    // hidden (the movie's visible flag with Hook_CursorAdvanceMovie; its root's _alpha and _visible with the fallback
    // HideVanillaCursor) and the movie it loads (a cursor replacer names its own). shows: the sprite draws; movie: the
    // movie read. Game thread. With the hook it reads no ActionScript variable: a task must not.
    static std::string DescribeCursorSprite(RE::UI* ui, bool* shows = nullptr, const void** movie = nullptr)
    {
        if (shows) *shows = false;
        if (movie) *movie = nullptr;
        const auto menu = ui ? ui->GetMenu(RE::CursorMenu::MENU_NAME) : nullptr;
        if (!menu) return "no Cursor Menu";
        const bool open = ui->IsMenuOpen(RE::CursorMenu::MENU_NAME);
        const int depth = static_cast<int>(menu->depthPriority);
        if (!menu->uiMovie) return fmt::format("{}, depth {}, no movie", open ? "open" : "closed", depth);
        const auto* def = menu->uiMovie->GetMovieDef();
        const char* url = def ? def->GetFileURL() : nullptr;
        if (CursorHiddenInAdvance()) {
            // The movie's own visible flag, which the hook sets: no _root read from this thread (see the hook).
            const bool shown = menu->uiMovie->GetVisible();
            const bool drawnNow = open && shown;
            if (shows) *shows = drawnNow;
            if (movie) *movie = menu->uiMovie.get();
            const char* hookState = GameCursorSkipped() ? (drawnNow ? "shown but not drawn (skipGameCursor)" : "hidden, not drawn (skipGameCursor)")
                                                        : (drawnNow ? "DRAWN" : "hidden");
            return fmt::format("{}, depth {}, {} (movie visible {}), movie '{}'", open ? "open" : "closed", depth,
                               hookState, shown, url ? url : "?");
        }
        const double alpha = menu->uiMovie->GetVariableDouble("_root._alpha");
        RE::GFxValue v;
        const bool visible = menu->uiMovie->GetVariable(&v, "_root._visible") && v.IsBool() && v.GetBool();
        const bool drawn = open && visible && alpha > 0.0;
        if (shows) *shows = drawn;
        if (movie) *movie = menu->uiMovie.get();
        // With skipGameCursor the sprite's own state does not matter: its draw is skipped.
        const char* state = GameCursorSkipped() ? (drawn ? "shown but not drawn (skipGameCursor)" : "hidden, not drawn (skipGameCursor)")
                                                : (drawn ? "DRAWN" : "hidden");
        return fmt::format("{}, depth {}, {} (_alpha {:.0f}, _visible {}), movie '{}'", open ? "open" : "closed", depth,
                           state, alpha, visible, url ? url : "?");
    }
    static std::string DescribeCursorSpriteNow(bool* shows, const void** movie)
    {
        return DescribeCursorSprite(RE::UI::GetSingleton(), shows, movie);
    }
