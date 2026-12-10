#pragma once

// The game under the host, in types that name no engine. Each game's plugin links one implementation:
// src/skyrim/Game.cpp or fallout4/src/Game.cpp.

#include <cstdint>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>

struct ID3D11Device;
struct ID3D11RenderTargetView;
struct IDXGISwapChain;

namespace Magelight::Gamepad { struct PadSnapshot; }

namespace Magelight::Game
{
    inline constexpr const char* kFocusMenuName = "MagelightFocus";
    inline constexpr const char* kOverlayMenuName = "MagelightOverlay";

    enum class Menu : std::uint8_t { Focus, Overlay, Cursor, Main, Loading, Hud, Console };

    [[nodiscard]] bool IsVR();
    [[nodiscard]] const wchar_t* ExtenderFolder();   // the script extender's folder under Data: SKSE, F4SE
    // the script extender's folder under My Games: the log, Magelight.json and the cache
    [[nodiscard]] std::optional<std::filesystem::path> UserDirectory();

    // false: the script extender has no task interface yet
    [[nodiscard]] bool TasksReady();
    void AddTask(std::function<void()> task);

    [[nodiscard]] bool UiReady();          // the menu registry exists
    [[nodiscard]] bool MenuQueueReady();   // its message queue exists
    [[nodiscard]] bool IsMenuOpen(Menu menu);
    void QueueMenu(Menu menu, bool show);
    void ShowHudMessage(const char* text);
    [[nodiscard]] bool IsPaused();
    [[nodiscard]] std::uint32_t PauseCount();   // menus open that pause the game
    void AddPauseCount(int delta);              // with SetMenuFlag(PausesGame) on a live menu, which the engine counted at its open
    // a menu that is built, open or not. Game thread.
    enum class MenuFlag : std::uint8_t { PausesGame, FreezeFrameBackground };
    [[nodiscard]] bool MenuExists(Menu menu);
    [[nodiscard]] bool MenuHasFlag(Menu menu, MenuFlag flag);
    void SetMenuFlag(Menu menu, MenuFlag flag, bool on);

    [[nodiscard]] bool ControlsReady();
    void AllowTextInput(bool allow);
    [[nodiscard]] std::uint32_t TextEntryCount();   // the game's own text fields and every AllowTextInput(true)
    // The controls UI mode takes from the game, and gives back. fightingToo: with no menu of the host's open, whose
    // input context would keep attack and block from the game. Game thread.
    void SuspendControls(bool suspend, bool fightingToo);
    // a few times a second while ControlsWatchDue; ForgetFreeCameraCopy at a load
    [[nodiscard]] bool ControlsWatchDue();
    void WatchFreeCameraCopy();
    void ForgetFreeCameraCopy();
    [[nodiscard]] std::string InputContextStackText();   // bottom to top, for the gamepad trace

    [[nodiscard]] bool RendererReady();
    // engine-owned, never Released
    [[nodiscard]] IDXGISwapChain* SwapChain();
    [[nodiscard]] ID3D11Device* Device();
    [[nodiscard]] ID3D11RenderTargetView* FramebufferView();
    [[nodiscard]] std::optional<std::uint32_t> UiAdapter();

    // false: the game layer keeps the pointer itself, and Menu::Cursor is never opened
    [[nodiscard]] bool HasCursorMenu();
    // the pointer, in back-buffer pixels: the engine's menu cursor where there is one
    struct CursorPos { float x = 0, y = 0; };
    [[nodiscard]] bool GetCursor(CursorPos& pos);
    void SetCursor(const CursorPos& pos);
    [[nodiscard]] std::optional<int> CursorShowCount();
    [[nodiscard]] bool MouseIsNonExclusive();

    // UI sounds. A sound's id is the game layer's to choose (a form id on Skyrim); 0 is no sound. Game thread.
    [[nodiscard]] std::uint32_t FindBuiltinSound(const std::string& lowercaseName);   // the game's own, by short name or EditorID
    [[nodiscard]] const char* BuiltinSoundNames();                                    // the short names, for the log
    [[nodiscard]] std::uint32_t FindSound(const std::string& plugin, std::uint32_t localFormId);
    void PlaySound(std::uint32_t id);

    [[nodiscard]] bool GamepadConnected();              // connected and enabled
    void ReadGamepad(Gamepad::PadSnapshot& pad);        // left alone when the device cannot be read

    // An event of the Papyrus tier to the scripts listening for `name`: a ModEvent on Skyrim, an F4SE external event
    // on Fallout 4. Game thread.
    void SendScriptEvent(const std::string& name, const std::string& text, float number);

    [[nodiscard]] bool PlayerInLoadedWorld();
    struct PlayerSummary {
        std::string name = "?", location;
        int gold = 0, level = 0, health = 0, healthMax = 0;
    };
    [[nodiscard]] PlayerSummary Player();
}
