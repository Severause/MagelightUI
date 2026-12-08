// Skyrim SE/AE/VR under the host (Game.h), through CommonLibSSE-NG.

#include "Game.h"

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
