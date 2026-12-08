// Magelight UI on Fallout 4: the F4SE plugin entry.

#include <spdlog/sinks/basic_file_sink.h>

#include <cstdint>
#include <exception>
#include <filesystem>
#include <memory>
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
        constexpr std::string_view author = "Severause";
        for (std::size_t i = 0; i < author.size() && i < std::size(data.author) - 1; ++i) data.author[i] = author[i];
        data.addressIndependence = F4SE::PluginVersionData::kAddressIndependence_Signatures;
        data.structureIndependence = F4SE::PluginVersionData::kStructureIndependence_1_10_980Layout |
                                     F4SE::PluginVersionData::kStructureIndependence_1_11_137Layout;
        return data;
    }

    bool InitializeLogging()
    {
        auto dir = F4SE::log::log_directory();
        if (!dir) return false;
        try {
            auto sink = std::make_shared<spdlog::sinks::basic_file_sink_mt>((*dir / PLUGIN_NAME ".log").string(), true);
            auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));
            log->set_level(spdlog::level::info);
            log->flush_on(spdlog::level::trace);
            spdlog::set_default_logger(std::move(log));
            spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%L] [%t] %v");
        } catch (const std::exception&) {
            return false;
        }
        return true;
    }

    void OnF4SEMessage(F4SE::MessagingInterface::Message* msg)
    {
        if (msg) F4SE::log::info("Magelight: F4SE message {}", msg->type);
    }
}

extern "C" __declspec(dllexport) constinit F4SE::PluginVersionData F4SEPlugin_Version = MakeVersionData();

extern "C" __declspec(dllexport) bool F4SEAPI F4SEPlugin_Load(const F4SE::LoadInterface* a_f4se)
{
    if (a_f4se->IsEditor() || !InitializeLogging()) return false;
    F4SE::log::info("{} v{} loading on Fallout 4 {} (built {} {})", PLUGIN_NAME, PLUGIN_VERSION,
                    a_f4se->RuntimeVersion().string(), __DATE__, __TIME__);

    F4SE::Init(a_f4se);
    if (const auto* messaging = F4SE::GetMessagingInterface()) messaging->RegisterListener(OnF4SEMessage);
    return true;
}
