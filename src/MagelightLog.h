#pragma once

// Magelight.log: spdlog's default logger, which each game's plugin entry sets.

#include <spdlog/spdlog.h>

namespace Magelight::Log
{
    using spdlog::error;
    using spdlog::info;
    using spdlog::warn;
}
