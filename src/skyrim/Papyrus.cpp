// The Papyrus tier on Skyrim: the natives registered with SKSE, and its events as ModEvents.

#include "Game.h"
#include "MagelightLog.h"
#include "MagelightPapyrus.h"
#include "MagelightPapyrusNatives.h"

namespace Magelight::Game
{
    void SendScriptEvent(const std::string& name, const std::string& text, float number)
    {
        SKSE::ModCallbackEvent e{ RE::BSFixedString(name.c_str()), RE::BSFixedString(text.c_str()), number, nullptr };
        if (auto* src = SKSE::GetModCallbackEventSource()) src->SendEvent(&e);
    }
}

namespace Magelight::Papyrus
{
    namespace
    {
        constexpr const char* kScript = "Magelight";

        bool RegisterFuncs(RE::BSScript::IVirtualMachine* vm)
        {
            if (!vm) return false;
            int registered = 0;
            BindNatives<RE::StaticFunctionTag*, RE::BSFixedString>([&](std::string_view name, auto fn) {
                vm->RegisterFunction(name, kScript, fn);
                ++registered;
            });
            Log::info("Magelight[papyrus]: {} natives registered on script '{}'", registered, kScript);
            return true;
        }
    }

    void Register()
    {
        if (auto* papyrus = SKSE::GetPapyrusInterface()) papyrus->Register(RegisterFuncs);
        else Log::warn("Magelight[papyrus]: no Papyrus interface — script natives unavailable");
    }
}
