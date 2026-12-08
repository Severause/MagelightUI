// Magelight UI on Fallout 4: the F4SE plugin entry, src/main.cpp's twin. The host is the Skyrim host's (../../src).

#include "Magelight.h"
#include "MagelightGameTask.h"
#include "MagelightLog.h"
#include "MagelightPapyrus.h"
#include "MagelightSysInfo.h"

#include <cstdint>
#include <exception>
#include <filesystem>
#include <format>
#include <string_view>

namespace
{
    constexpr F4SE::PluginVersionData MakeVersionData() noexcept
    {
        F4SE::PluginVersionData data{};
        // packed as the game's own version: 8.8.12.4 bits
        data.pluginVersion = (PLUGIN_VERSION_MAJOR & 0xFFu) << 24 | (PLUGIN_VERSION_MINOR & 0xFFu) << 16 |
                             (PLUGIN_VERSION_PATCH & 0xFFFu) << 4;
        constexpr std::string_view name = PLUGIN_NAME;
        for (std::size_t i = 0; i < name.size() && i < std::size(data.name) - 1; ++i) data.name[i] = name[i];
        constexpr std::string_view author = PLUGIN_AUTHOR;
        for (std::size_t i = 0; i < author.size() && i < std::size(data.author) - 1; ++i) data.author[i] = author[i];
        data.addressIndependence = F4SE::PluginVersionData::kAddressIndependence_Signatures;
        data.structureIndependence = F4SE::PluginVersionData::kStructureIndependence_1_10_980Layout |
                                     F4SE::PluginVersionData::kStructureIndependence_1_11_137Layout;
        return data;
    }

    bool InitializeLogging()
    {
        std::filesystem::path path;
        if (const auto dir = F4SE::log::log_directory()) path = *dir / PLUGIN_NAME ".log";
        else path = std::filesystem::path("Data/F4SE/Plugins") / PLUGIN_NAME ".log";
        try {
            Magelight::Log::Open(path);
        } catch (const std::exception&) {
            return false;
        }
        return true;
    }

    void OnF4SEMessage(F4SE::MessagingInterface::Message* msg)
    {
        if (!msg) return;
        // The main thread, mid-load: a load-boundary exit's posts go through the pump (MagelightGameTask.h).
        Magelight::GameTask::Scope pumpScope;
        switch (msg->type) {
        case F4SE::MessagingInterface::kInputLoaded:
            Magelight::RegisterInputSink();
            break;
        case F4SE::MessagingInterface::kGameLoaded:
            // All Ultralight work happens lazily from inside the Present hook.
            Magelight::SysInfo::LogGraphicsAdapters();
            Magelight::DetectImeHosts();
            Magelight::InstallHook();
            Magelight::RegisterInputSink();
            break;
        case F4SE::MessagingInterface::kPreLoadGame:
            Magelight::ForceExitUIMode();
            break;
        case F4SE::MessagingInterface::kPostLoadGame:
        case F4SE::MessagingInterface::kNewGame:
            Magelight::ForceExitUIMode();
            Magelight::NotifyWorldReady();
            Magelight::ShowVersionGateIfNeeded();
            break;
        default:
            break;
        }
    }
}

extern "C" __declspec(dllexport) constinit F4SE::PluginVersionData F4SEPlugin_Version = MakeVersionData();

extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
    if (a_f4se->IsEditor() || !InitializeLogging()) return false;
    Magelight::Log::info("{} v{} loading (built {} {})", PLUGIN_NAME, PLUGIN_VERSION, __DATE__, __TIME__);

    F4SE::Init(a_f4se);
    Magelight::Papyrus::Register();   // before the runtime check: scripts must always find their natives

    Magelight::InstallCrashTelemetry();
    Magelight::SysInfo::LogPlatform(std::format("Fallout 4 {}, F4SE {}", a_f4se->RuntimeVersion().string(),
                                                a_f4se->F4SEVersion().string()));

    // The Ultralight runtime loads from Data/F4SE/Plugins/Magelight before any delay-loaded import fires. Without
    // it the plugin stays loaded but inert.
    if (!Magelight::PreloadRuntime()) {
        Magelight::Log::error("Magelight: Ultralight runtime unusable (see above) - overlay disabled this session");
        return true;
    }

    if (const auto* messaging = F4SE::GetMessagingInterface()) messaging->RegisterListener(OnF4SEMessage);

    Magelight::Log::info("Magelight: loaded; awaiting kGameLoaded to install the Present hook");
    return true;
}
