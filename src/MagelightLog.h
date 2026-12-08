#pragma once

// Magelight.log: spdlog's default logger, which each game's plugin entry sets.

#include <spdlog/spdlog.h>

#include <filesystem>

namespace Magelight::Log
{
    using spdlog::error;
    using spdlog::info;
    using spdlog::warn;

    // Makes `path` the log. Throws when the file cannot be opened.
    void Open(const std::filesystem::path& path);
}
