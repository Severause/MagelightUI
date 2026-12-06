#pragma once
#include <Ultralight/Ultralight.h>

#include <filesystem>
#include <string>

// Ultralight's platform: files from the mods folder and the plugin's resources only, a logger, the renderer.
namespace mlcp::platform {

// file:///<ModId>/<path> reads <modsRoot>/<ModId>/<path>; resources/ reads the plugin's own resources folder.
ultralight::RefPtr<ultralight::Renderer> CreateRenderer(const std::filesystem::path& pluginDir,
                                                        const std::filesystem::path& modsRoot);

// The file a page's request reads, by the rule above; empty for a path that leaves its root. `request` is the URL's
// path as Ultralight passes it ("MyMod/icon.png", a query still on it).
std::filesystem::path MapRequest(const std::filesystem::path& pluginDir, const std::filesystem::path& modsRoot,
                                 const std::string& request);

// Only file:// requests leave a page: Magelight's default network policy ("file").
ultralight::NetworkListener* FileOnly();
}
