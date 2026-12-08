#pragma once

// The Papyrus tier's natives (MagelightPapyrus.cpp) in types that name no engine, and their binding to an engine's.

#include <cstdint>
#include <string>

namespace Magelight::Papyrus {

    namespace Natives {
        std::int32_t GetVersion();
        std::string GetVersionString();
        bool IsReady();
        bool RegisterMod(const std::string& modId, const std::string& displayName);
        std::int32_t CreateView(const std::string& modId, const std::string& name, const std::string& htmlPath, std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, const std::string& layer, const std::string& anchor, bool clickThrough, bool startVisible);
        std::int32_t FindView(const std::string& modId, const std::string& name);
        void DestroyView(std::int32_t view);
        void ShowView(std::int32_t view, bool show);
        bool IsVisible(std::int32_t view);
        bool RequestUIMode(std::int32_t view, bool pauseGame);
        bool ReleaseUIMode(const std::string& modId);
        bool IsUIModeActive();
        std::int32_t GetUIModeView();
        void ReloadView(std::int32_t view);
        void Call(std::int32_t view, const std::string& function, const std::string& argument);
        void Eval(std::int32_t view, const std::string& script);
        void EvalAsync(std::int32_t view, const std::string& script, const std::string& token);
        bool BindHotkey(std::int32_t view, std::int32_t dxScancode, std::int32_t action);
        void SetCutout(std::int32_t view, std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h);
        void SetHibernate(std::int32_t view, std::int32_t idleMs);
        bool SetFreezeWorld(std::int32_t view, bool freeze);
        bool SetCursor(std::int32_t view, const std::string& state, const std::string& imagePath, float hotX, float hotY, std::int32_t height, bool press);
        void ClearCursor(std::int32_t view);
        bool RegisterListener(std::int32_t view, const std::string& name);
        std::string GetLastError(const std::string& modId);
        void PlaySound(std::int32_t view, const std::string& name);
        bool SetNetworkPolicy(const std::string& modId, const std::string& policy);
        void LogMemoryUsage();
        bool SetLauncherEntry(std::int32_t view, const std::string& title, const std::string& iconPath, bool pauseGame, bool openEvent);
        void ClearLauncherEntry(std::int32_t view);
    }

    // Calls bind(name, function) once per native. Tag is the engine's first parameter of a global native; String is
    // its string type, built from a const char* and read through c_str().
    template <class Tag, class String, class Bind>
    void BindNatives(Bind&& bind)
    {
        static constexpr auto Text = [](const String& s) { const char* text = s.c_str(); return std::string(text ? text : ""); };
        bind("GetVersion", +[](Tag) { return Natives::GetVersion(); });
        bind("GetVersionString", +[](Tag) { return String(Natives::GetVersionString().c_str()); });
        bind("IsReady", +[](Tag) { return Natives::IsReady(); });
        bind("RegisterMod", +[](Tag, String modId, String displayName) { return Natives::RegisterMod(Text(modId), Text(displayName)); });
        bind("CreateView", +[](Tag, String modId, String name, String htmlPath, std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h, String layer, String anchor, bool clickThrough, bool startVisible) { return Natives::CreateView(Text(modId), Text(name), Text(htmlPath), x, y, w, h, Text(layer), Text(anchor), clickThrough, startVisible); });
        bind("FindView", +[](Tag, String modId, String name) { return Natives::FindView(Text(modId), Text(name)); });
        bind("DestroyView", +[](Tag, std::int32_t view) { Natives::DestroyView(view); });
        bind("ShowView", +[](Tag, std::int32_t view, bool show) { Natives::ShowView(view, show); });
        bind("IsVisible", +[](Tag, std::int32_t view) { return Natives::IsVisible(view); });
        bind("RequestUIMode", +[](Tag, std::int32_t view, bool pauseGame) { return Natives::RequestUIMode(view, pauseGame); });
        bind("ReleaseUIMode", +[](Tag, String modId) { return Natives::ReleaseUIMode(Text(modId)); });
        bind("IsUIModeActive", +[](Tag) { return Natives::IsUIModeActive(); });
        bind("GetUIModeView", +[](Tag) { return Natives::GetUIModeView(); });
        bind("ReloadView", +[](Tag, std::int32_t view) { Natives::ReloadView(view); });
        bind("Call", +[](Tag, std::int32_t view, String function, String argument) { Natives::Call(view, Text(function), Text(argument)); });
        bind("Eval", +[](Tag, std::int32_t view, String script) { Natives::Eval(view, Text(script)); });
        bind("EvalAsync", +[](Tag, std::int32_t view, String script, String token) { Natives::EvalAsync(view, Text(script), Text(token)); });
        bind("BindHotkey", +[](Tag, std::int32_t view, std::int32_t dxScancode, std::int32_t action) { return Natives::BindHotkey(view, dxScancode, action); });
        bind("SetCutout", +[](Tag, std::int32_t view, std::int32_t x, std::int32_t y, std::int32_t w, std::int32_t h) { Natives::SetCutout(view, x, y, w, h); });
        bind("SetHibernate", +[](Tag, std::int32_t view, std::int32_t idleMs) { Natives::SetHibernate(view, idleMs); });
        bind("SetFreezeWorld", +[](Tag, std::int32_t view, bool freeze) { return Natives::SetFreezeWorld(view, freeze); });
        bind("SetCursor", +[](Tag, std::int32_t view, String state, String imagePath, float hotX, float hotY, std::int32_t height, bool press) { return Natives::SetCursor(view, Text(state), Text(imagePath), hotX, hotY, height, press); });
        bind("ClearCursor", +[](Tag, std::int32_t view) { Natives::ClearCursor(view); });
        bind("RegisterListener", +[](Tag, std::int32_t view, String name) { return Natives::RegisterListener(view, Text(name)); });
        bind("GetLastError", +[](Tag, String modId) { return String(Natives::GetLastError(Text(modId)).c_str()); });
        bind("PlaySound", +[](Tag, std::int32_t view, String name) { Natives::PlaySound(view, Text(name)); });
        bind("SetNetworkPolicy", +[](Tag, String modId, String policy) { return Natives::SetNetworkPolicy(Text(modId), Text(policy)); });
        bind("LogMemoryUsage", +[](Tag) { Natives::LogMemoryUsage(); });
        bind("SetLauncherEntry", +[](Tag, std::int32_t view, String title, String iconPath, bool pauseGame, bool openEvent) { return Natives::SetLauncherEntry(view, Text(title), Text(iconPath), pauseGame, openEvent); });
        bind("ClearLauncherEntry", +[](Tag, std::int32_t view) { Natives::ClearLauncherEntry(view); });
    }

}  // namespace Magelight::Papyrus
