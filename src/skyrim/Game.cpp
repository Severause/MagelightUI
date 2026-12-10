// Skyrim SE/AE/VR under the host (Game.h), through CommonLibSSE-NG.

#include "Game.h"
#include "GamepadCore.h"

namespace Magelight::Game
{
    namespace
    {
        RE::BSFixedString NameOf(Menu menu)
        {
            switch (menu) {
            case Menu::Focus: return kFocusMenuName;
            case Menu::Overlay: return kOverlayMenuName;
            case Menu::Cursor: return RE::CursorMenu::MENU_NAME;
            case Menu::Main: return RE::MainMenu::MENU_NAME;
            case Menu::Loading: return RE::LoadingMenu::MENU_NAME;
            case Menu::Hud: return RE::HUDMenu::MENU_NAME;
            case Menu::Console: return RE::Console::MENU_NAME;
            }
            return {};
        }
    }

    bool IsVR() { return REL::Module::IsVR(); }

    const wchar_t* ExtenderFolder() { return L"SKSE"; }

    std::optional<std::filesystem::path> UserDirectory() { return SKSE::log::log_directory(); }

    bool TasksReady() { return SKSE::GetTaskInterface() != nullptr; }

    void AddTask(std::function<void()> task) { SKSE::GetTaskInterface()->AddTask(std::move(task)); }

    bool UiReady() { return RE::UI::GetSingleton() != nullptr; }

    bool MenuQueueReady() { return RE::UIMessageQueue::GetSingleton() != nullptr; }

    bool IsMenuOpen(Menu menu)
    {
        auto* ui = RE::UI::GetSingleton();
        return ui && ui->IsMenuOpen(NameOf(menu));
    }

    void QueueMenu(Menu menu, bool show)
    {
        if (auto* queue = RE::UIMessageQueue::GetSingleton())
            queue->AddMessage(NameOf(menu), show ? RE::UI_MESSAGE_TYPE::kShow : RE::UI_MESSAGE_TYPE::kHide, nullptr);
    }

    void ShowHudMessage(const char* text) { RE::SendHUDMessage::ShowHUDMessage(text); }

    bool IsPaused()
    {
        auto* ui = RE::UI::GetSingleton();
        return ui && ui->GameIsPaused();
    }

    std::uint32_t PauseCount()
    {
        auto* ui = RE::UI::GetSingleton();
        return ui ? ui->numPausesGame : 0;
    }

    void AddPauseCount(int delta)
    {
        if (auto* ui = RE::UI::GetSingleton()) ui->numPausesGame += delta;
    }

    namespace
    {
        RE::UI_MENU_FLAGS FlagOf(MenuFlag flag)
        {
            return flag == MenuFlag::PausesGame ? RE::UI_MENU_FLAGS::kPausesGame : RE::UI_MENU_FLAGS::kFreezeFrameBackground;
        }

        RE::GPtr<RE::IMenu> Find(Menu menu)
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
        if (const auto m = Find(menu)) {
            if (on) m->menuFlags.set(FlagOf(flag));
            else m->menuFlags.reset(FlagOf(flag));
        }
    }

    bool ControlsReady() { return RE::ControlMap::GetSingleton() != nullptr; }

    void AllowTextInput(bool allow)
    {
        if (auto* cm = RE::ControlMap::GetSingleton()) cm->AllowTextInput(allow);
    }

    std::uint32_t TextEntryCount()
    {
        auto* cm = RE::ControlMap::GetSingleton();
        return cm ? static_cast<std::uint32_t>(cm->GetRuntimeData().textEntryCount) : 0;
    }

    bool RendererReady() { return RE::BSGraphics::Renderer::GetRendererDataSingleton() != nullptr; }

    IDXGISwapChain* SwapChain()
    {
        auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        return data ? reinterpret_cast<IDXGISwapChain*>(data->renderWindows[0].swapChain) : nullptr;
    }

    ID3D11Device* Device()
    {
        auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        return data ? reinterpret_cast<ID3D11Device*>(data->forwarder) : nullptr;
    }

    ID3D11RenderTargetView* FramebufferView()
    {
        auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton();
        return data ? reinterpret_cast<ID3D11RenderTargetView*>(data->renderTargets[RE::RENDER_TARGETS::kFRAMEBUFFER].RTV)
                    : nullptr;
    }

    std::optional<std::uint32_t> UiAdapter()
    {
        if (const auto* data = RE::BSGraphics::Renderer::GetRendererDataSingleton()) return data->uiAdapter;
        return std::nullopt;
    }

    bool HasCursorMenu() { return true; }

    bool GetCursor(CursorPos& pos)
    {
        auto* mc = RE::MenuCursor::GetSingleton();
        if (!mc) return false;
        const auto& rd = mc->GetRuntimeData();
        pos = { rd.cursorPosX, rd.cursorPosY };
        return true;
    }

    void SetCursor(const CursorPos& pos)
    {
        if (auto* mc = RE::MenuCursor::GetSingleton()) {
            auto& rd = mc->GetRuntimeData();
            rd.cursorPosX = pos.x;
            rd.cursorPosY = pos.y;
        }
    }

    std::optional<int> CursorShowCount()
    {
        if (const auto* mc = RE::MenuCursor::GetSingleton()) return mc->GetRuntimeData().showCursorCount;
        return std::nullopt;
    }

    bool MouseIsNonExclusive()
    {
        auto* devices = RE::BSInputDeviceManager::GetSingleton();
        return devices && devices->IsMouseBackground();
    }

    namespace
    {
        struct Builtin { const char* name; RE::FormID id; };
        // Skyrim.esm SNDR records — byte-verified against the ESM 2026-09-12;
        // these seven are ALL the UIMenu* descriptors it carries.
        constexpr Builtin kBuiltins[] = {
            { "ok",       0x03C751 },   // UIMenuOKSD
            { "click",    0x03C751 },   //   (alias)
            { "cancel",   0x03C752 },   // UIMenuCancelSD
            { "prevnext", 0x03C753 },   // UIMenuPrevNextSD
            { "focus",    0x03C759 },   // UIMenuFocus
            { "hover",    0x03C759 },   //   (alias)
            { "open",     0x03F2BD },   // UIMenuBladeOpenSD
            { "close",    0x03F2BF },   // UIMenuBladeCloseSD
            { "inactive", 0x057F93 },   // UIMenuInactiveSD
        };
        // The whole vanilla UI*/ITM* family by EditorID (lowercased), so a page
        // can say magelight.sound('UIJournalOpen') or 'ITMGoldUpSD' and get the
        // exact sound the vanilla menu uses there. Generated — see the .inc.
        constexpr Builtin kVanilla[] = {
#include "MagelightSoundTable.inc"
        };
    }

    std::uint32_t FindBuiltinSound(const std::string& lowercaseName)
    {
        for (const auto& b : kBuiltins) if (lowercaseName == b.name) return FindSound("Skyrim.esm", b.id);
        for (const auto& b : kVanilla)  if (lowercaseName == b.name) return FindSound("Skyrim.esm", b.id);
        return 0;
    }

    const char* BuiltinSoundNames() { return "ok click cancel prevnext focus hover open close inactive"; }

    std::uint32_t FindSound(const std::string& plugin, std::uint32_t localFormId)
    {
        auto* dh = RE::TESDataHandler::GetSingleton();
        if (!dh) return 0;
        auto* f = dh->LookupForm(static_cast<RE::FormID>(localFormId), plugin);
        return (f && f->Is(RE::FormType::SoundRecord)) ? f->GetFormID() : 0;
    }

    void PlaySound(std::uint32_t formId)
    {
        if (auto* am = RE::BSAudioManager::GetSingleton()) am->Play(formId);
    }

    bool GamepadConnected()
    {
        auto* mgr = RE::BSInputDeviceManager::GetSingleton();
        return mgr && mgr->IsGamepadConnected() && mgr->IsGamepadEnabled();
    }

    void ReadGamepad(Gamepad::PadSnapshot& pad)
    {
        auto* mgr = RE::BSInputDeviceManager::GetSingleton();
        if (!mgr) return;
        if (auto* device = skyrim_cast<RE::BSWin32GamepadDevice*>(mgr->GetGamepad())) {
            const auto& g = device->GetRuntimeData().currentState.gamepad;
            pad = { g.buttons, g.leftTrigger, g.rightTrigger, g.thumbLX, g.thumbLY, g.thumbRX, g.thumbRY };
        }
    }

    bool PlayerInLoadedWorld()
    {
        auto* pc = RE::PlayerCharacter::GetSingleton();
        return pc && pc->GetParentCell() && pc->Is3DLoaded();
    }

    PlayerSummary Player()
    {
        PlayerSummary p;
        auto* pc = RE::PlayerCharacter::GetSingleton();
        if (!pc) return p;
        if (const char* n = pc->GetDisplayFullName()) p.name = n;
        p.gold = pc->GetGoldAmount();
        p.level = static_cast<int>(pc->GetLevel());
        if (auto* avo = pc->AsActorValueOwner()) {
            p.health = static_cast<int>(avo->GetActorValue(RE::ActorValue::kHealth));
            p.healthMax = static_cast<int>(avo->GetPermanentActorValue(RE::ActorValue::kHealth));
        }
        if (auto* l = pc->GetCurrentLocation()) {
            if (l->GetName()) p.location = l->GetName();
        }
        if (p.location.empty()) {
            if (auto* cell = pc->GetParentCell()) {
                if (cell->GetFullName()) p.location = cell->GetFullName();
            }
        }
        return p;
    }
}
