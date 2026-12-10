// The Papyrus tier on Fallout 4: the natives registered with F4SE, and its events as F4SE external events
// (ScriptObject.RegisterForExternalEvent).

#include "Game.h"
#include "MagelightLog.h"
#include "MagelightPapyrus.h"
#include "MagelightPapyrusNatives.h"

namespace Magelight::Game
{
    namespace
    {
        struct ScriptEvent {
            RE::BSFixedString name, text;
            float number;
        };

        // one registration of the event: calls callback(String name, String text, Float number) on that script
        void F4SEAPI CallRegistrant(std::uint64_t handle, const char* scriptName, const char* callbackName, void* data)
        {
            const auto* game = RE::GameVM::GetSingleton();
            const auto vm = game ? game->GetVM() : nullptr;
            if (!vm) return;
            const auto& e = *static_cast<const ScriptEvent*>(data);
            using Pack = bool(RE::BSScrapArray<RE::BSScript::Variable>&);
            const auto pack = [&e](RE::BSScrapArray<RE::BSScript::Variable>& args) {
                args.resize(3);
                args[0] = e.name;
                args[1] = e.text;
                args[2] = e.number;
                return true;
            };
            const RE::BSTSmartPointer<RE::BSScript::IStackCallbackFunctor> noCallback;
            // the game's std::function changed layout with 1.10.980: the callable is built in the running one's
            if (REL::Module::get().is_og()) {
                const auto fn = RE::msvc::function<Pack>::make(pack);
                vm->DispatchMethodCall(handle, scriptName, callbackName, fn, noCallback);
            } else {
                const auto fn = RE::msvc::function_ngae<Pack>::make(pack);
                vm->DispatchMethodCall(handle, scriptName, callbackName, reinterpret_cast<const RE::msvc::function<Pack>&>(fn),
                                       noCallback);
            }
        }
    }

    void SendScriptEvent(const std::string& name, const std::string& text, float number)
    {
        const auto* papyrus = F4SE::GetPapyrusInterface();
        if (!papyrus) return;
        ScriptEvent e{ name.c_str(), text.c_str(), number };
        papyrus->GetExternalEventRegistrations(name, &e, CallRegistrant);
    }
}

namespace Magelight::Papyrus
{
    namespace
    {
        constexpr const char* kScript = "Magelight";

        bool F4SEAPI RegisterFuncs(RE::BSScript::IVirtualMachine* vm)
        {
            if (!vm) return false;
            int registered = 0;
            BindNatives<std::monostate, RE::BSFixedString>([&](std::string_view name, auto fn) {
                // not callable from tasklets: the natives run with the game's main thread, as on Skyrim
                vm->BindNativeMethod(kScript, name, fn, false);
                ++registered;
            });
            Log::info("Magelight[papyrus]: {} natives registered on script '{}'", registered, kScript);
            return true;
        }
    }

    void Register()
    {
        const auto* papyrus = F4SE::GetPapyrusInterface();
        if (!papyrus || !papyrus->Register(RegisterFuncs)) Log::warn("Magelight[papyrus]: no Papyrus interface - script natives unavailable");
    }
}
