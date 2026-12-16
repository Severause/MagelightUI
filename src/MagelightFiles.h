#pragma once
// magelight.files (1.12.0): a manifest mod's pages list and read the files in the folders its "readFolders" key names
// (read-only; the path rules are ReadFolderCore.h's). docs/MANIFEST.md has the key and the player's settings,
// docs/SDK.md the page's calls.

#include "Magelight.h"
#include "FileReplies.h"

#include <string>
#include <vector>

namespace Magelight::Files {

    // Magelight.json "readFolders": false | { "enabled": bool, "deny": [modId, ...] }. Settings load.
    void Configure(bool enabled, std::vector<std::string> deny);

    // False once Magelight.json turned page reads off for every mod. Any thread.
    bool Enabled();

    // The page's '__files' message, from the thread pages run on. Every request is answered on the page's '__files'
    // channel: a refusal at once, a list, stat or read from the reader thread, never the game or the page thread.
    // False means no slot was accepted. The page rejects immediately in that case.
    bool OnPageRequest(ViewId view, const std::string& arg, const std::shared_ptr<Mailbox>& replies) noexcept;

}  // namespace Magelight::Files
