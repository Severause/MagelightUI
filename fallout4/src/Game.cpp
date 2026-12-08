// Fallout 4 (1.10.163, 1.10.984, 1.11.x) under the host (src/Game.h), through CommonLibF4RD.

#include "Game.h"
#include "GamepadCore.h"

#include <mutex>
#include <string>
#include <vector>

#include <windows.h>
#include <xinput.h>

namespace Magelight::Game
{
    namespace
    {
        RE::BSFixedString NameOf(Menu menu)
        {
            switch (menu) {
            case Menu::Focus: return kFocusMenuName;
            case Menu::Overlay: return kOverlayMenuName;
            case Menu::Cursor: return "CursorMenu";
            case Menu::Main: return "MainMenu";
            case Menu::Loading: return "LoadingMenu";
            case Menu::Hud: return "HUDMenu";
            case Menu::Console: return "Console";
            }
            return {};
        }
    }

    bool IsVR() { return false; }

    const wchar_t* ExtenderFolder() { return L"F4SE"; }

    std::optional<std::filesystem::path> UserDirectory() { return F4SE::log::log_directory(); }

    bool TasksReady() { return F4SE::GetTaskInterface() != nullptr; }

    void AddTask(std::function<void()> task) { F4SE::GetTaskInterface()->AddTask(std::move(task)); }

    bool UiReady() { return RE::UI::GetSingleton() != nullptr; }

    bool MenuQueueReady() { return RE::UIMessageQueue::GetSingleton() != nullptr; }

    bool IsMenuOpen(Menu menu)
    {
        auto* ui = RE::UI::GetSingleton();
        return ui && ui->GetMenuOpen(NameOf(menu));
    }

    void QueueMenu(Menu menu, bool show)
    {
        if (menu == Menu::Cursor) return;   // HasCursorMenu
        if (auto* queue = RE::UIMessageQueue::GetSingleton())
            queue->AddMessage(NameOf(menu), show ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide);
    }

    void ShowHudMessage(const char* text) { RE::SendHUDMessage::ShowHUDMessage(text, nullptr, true, true); }

    bool IsPaused() { return PauseCount() > 0; }

    std::uint32_t PauseCount()
    {
        auto* ui = RE::UI::GetSingleton();
        return ui ? ui->menuMode : 0;
    }

    void AddPauseCount(int delta)
    {
        if (auto* ui = RE::UI::GetSingleton()) ui->menuMode += delta;
    }

    namespace
    {
        RE::UI_MENU_FLAGS FlagOf(MenuFlag flag)
        {
            return flag == MenuFlag::PausesGame ? RE::UI_MENU_FLAGS::kPausesGame : RE::UI_MENU_FLAGS::kFreezeFrameBackground;
        }

        RE::Scaleform::Ptr<RE::IMenu> Find(Menu menu)
        {
            auto* ui = RE::UI::GetSingleton();
            return ui ? ui->GetMenu(NameOf(menu)) : nullptr;
        }
    }

    bool MenuExists(Menu menu) { return Find(menu) != nullptr; }

    bool MenuHasFlag(Menu menu, MenuFlag flag)
    {
        const auto m = Find(menu);
        return m && m->menuFlags.all(FlagOf(flag));
    }

    void SetMenuFlag(Menu menu, MenuFlag flag, bool on)
    {
        if (const auto m = Find(menu)) m->UpdateFlag(FlagOf(flag), on);
    }

    bool ControlsReady() { return RE::ControlMap::GetSingleton() != nullptr; }

    // not raised on this game yet: while a page holds UI mode the game gets no input at all (EngineKeyboard.inl)
    void AllowTextInput(bool) {}

    std::uint32_t TextEntryCount()
    {
        auto* cm = RE::ControlMap::GetSingleton();
        return cm && cm->byTextEntryCount > 0 ? static_cast<std::uint32_t>(cm->byTextEntryCount) : 0;
    }

    bool RendererReady() { return RE::BSGraphics::RendererData::GetSingleton() != nullptr; }

    IDXGISwapChain* SwapChain()
    {
        auto* data = RE::BSGraphics::RendererData::GetSingleton();
        return data ? data->renderWindow[0].swapChain : nullptr;
    }

    ID3D11Device* Device()
    {
        auto* data = RE::BSGraphics::RendererData::GetSingleton();
        return data ? data->device : nullptr;
    }

    ID3D11RenderTargetView* FramebufferView()
    {
        auto* data = RE::BSGraphics::RendererData::GetSingleton();
        return data ? data->renderWindow[0].swapChainRenderTarget.rtView : nullptr;
    }

    std::optional<std::uint32_t> UiAdapter()
    {
        if (const auto* data = RE::BSGraphics::RendererData::GetSingleton()) return data->adapter;
        return std::nullopt;
    }

    // The pointer is the game layer's own, moved by the mouse events the input hooks read: the game's Cursor Menu is
    // not opened for a page. It starts at the middle of the game's window.
    namespace
    {
        std::mutex s_cursorMutex;
        CursorPos s_cursor;
        bool s_cursorPlaced = false;
    }

    bool HasCursorMenu() { return false; }

    bool GetCursor(CursorPos& pos)
    {
        std::lock_guard<std::mutex> lk(s_cursorMutex);
        if (!s_cursorPlaced) {
            const auto* data = RE::BSGraphics::RendererData::GetSingleton();
            if (!data || data->renderWindow[0].windowWidth <= 0) return false;
            s_cursor = { data->renderWindow[0].windowWidth / 2.0f, data->renderWindow[0].windowHeight / 2.0f };
            s_cursorPlaced = true;
        }
        pos = s_cursor;
        return true;
    }

    void SetCursor(const CursorPos& pos)
    {
        std::lock_guard<std::mutex> lk(s_cursorMutex);
        s_cursor = pos;
        s_cursorPlaced = true;
    }

    std::optional<int> CursorShowCount() { return std::nullopt; }

    bool MouseIsNonExclusive() { return false; }

    // Sounds play by a sound descriptor's EditorID here (UIUtils::PlayMenuSound), so a sound's id is its place in
    // the names asked for so far.
    namespace
    {
        struct Builtin { const char* name; const char* editorId; };
        // Fallout4.esm SNDR records, read from the ESM 2026-12-08. It has no blade open and close pair.
        constexpr Builtin kBuiltins[] = {
            { "ok", "UIMenuOK" },             { "click", "UIMenuOK" },
            { "cancel", "UIMenuCancel" },     { "prevnext", "UIMenuPrevNext" },
            { "focus", "UIMenuFocus" },       { "hover", "UIMenuFocus" },
            { "open", "UIMenuPopUpGeneric" }, { "close", "UIMenuCancel" },
            { "inactive", "UIMenuInactive" },
        };

        std::mutex s_soundsMutex;
        std::vector<std::string> s_sounds;

        std::uint32_t SoundId(const char* editorId)
        {
            if (!editorId || !*editorId) return 0;
            std::lock_guard<std::mutex> lk(s_soundsMutex);
            for (std::size_t i = 0; i < s_sounds.size(); ++i)
                if (_stricmp(s_sounds[i].c_str(), editorId) == 0) return static_cast<std::uint32_t>(i + 1);
            s_sounds.emplace_back(editorId);
            return static_cast<std::uint32_t>(s_sounds.size());
        }
    }

    std::uint32_t FindBuiltinSound(const std::string& lowercaseName)
    {
        for (const auto& b : kBuiltins) if (lowercaseName == b.name) return SoundId(b.editorId);
        // any sound descriptor by its EditorID
        const auto* sound = RE::TESForm::GetFormByEditorID<RE::BGSSoundDescriptorForm>(lowercaseName);
        return sound ? SoundId(sound->GetFormEditorID()) : 0;
    }

    const char* BuiltinSoundNames() { return "ok click cancel prevnext focus hover open close inactive"; }

    std::uint32_t FindSound(const std::string& plugin, std::uint32_t localFormId)
    {
        auto* data = RE::TESDataHandler::GetSingleton();
        const auto* sound = data ? data->LookupForm<RE::BGSSoundDescriptorForm>(localFormId, plugin) : nullptr;
        return sound ? SoundId(sound->GetFormEditorID()) : 0;
    }

    void PlaySound(std::uint32_t id)
    {
        std::string name;
        {
            std::lock_guard<std::mutex> lk(s_soundsMutex);
            if (id == 0 || id > s_sounds.size()) return;
            name = s_sounds[id - 1];
        }
        RE::UIUtils::PlayMenuSound(name.c_str());
    }

    bool GamepadConnected()
    {
        auto* devices = RE::BSInputDeviceManager::GetSingleton();
        return devices && devices->IsGamepadConnected();
    }

    // the first pad XInput reports, which is the one the game reads
    void ReadGamepad(Gamepad::PadSnapshot& pad)
    {
        for (DWORD user = 0; user < XUSER_MAX_COUNT; ++user) {
            XINPUT_STATE state{};
            if (XInputGetState(user, &state) != ERROR_SUCCESS) continue;
            const auto& g = state.Gamepad;
            pad = { g.wButtons, g.bLeftTrigger, g.bRightTrigger, g.sThumbLX, g.sThumbLY, g.sThumbRX, g.sThumbRY };
            return;
        }
    }

    // Nothing to take: while a page holds UI mode the input hooks hand the game no event (EngineKeyboard.inl).
    void SuspendControls(bool, bool) {}
    bool ControlsWatchDue() { return false; }
    void WatchFreeCameraCopy() {}
    void ForgetFreeCameraCopy() {}
    std::string InputContextStackText() { return "none"; }

    bool PlayerInLoadedWorld()
    {
        auto* pc = RE::PlayerCharacter::GetSingleton();
        return pc && pc->GetParentCell() && pc->Get3D();
    }

    PlayerSummary Player()
    {
        PlayerSummary p;
        auto* pc = RE::PlayerCharacter::GetSingleton();
        if (!pc) return p;
        if (const auto name = RE::TESFullName::GetFullName(*pc, false); !name.empty()) p.name = name;
        p.gold = static_cast<int>(pc->GetGoldAmount());
        p.level = pc->GetLevel();
        if (const auto* values = RE::ActorValue::GetSingleton(); values && values->health) {
            p.health = static_cast<int>(pc->GetActorValue(*values->health));
            p.healthMax = static_cast<int>(pc->GetPermanentActorValue(*values->health));
        }
        if (const auto* location = pc->GetCurrentLocation()) {
            if (const auto name = RE::TESFullName::GetFullName(*location, false); !name.empty()) p.location = name;
        }
        return p;
    }
}
