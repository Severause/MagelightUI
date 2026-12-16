#pragma once
// Read folders (1.12.0): the folders under Data that a manifest mod's pages may read with magelight.files, and the
// paths a page asks for. Lexical and std only, so it is testable off the game (tools/readfolder-test); the disk half
// (links refused, the reads themselves) is MagelightFiles.cpp's. Paths here are relative to the game's Data folder.

#include "PageRootCore.h"

#include <cstddef>
#include <cstdint>
#include <cwctype>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace Magelight::ReadFolders {

    inline constexpr std::size_t kMaxFolders = 16;             // a manifest's "readFolders" entries
    inline constexpr std::size_t kMaxPathBytes = 512;          // one path, UTF-8
    inline constexpr std::size_t kMaxRequestBytes = 2048;      // one page message
    inline constexpr std::uintmax_t kMaxReadBytes = 8u << 20;  // one read; base64 makes the page's text a third larger
    inline constexpr std::size_t kMaxEntries = 4096;           // one listing; the rest is cut off and the reply says so
    inline constexpr std::size_t kMaxScanned = 65536;          // entries read (and sorted) before the cut
    inline constexpr std::size_t kMaxInFlight = 16;            // one view's requests not yet answered

    namespace Detail {
        inline bool IsSep(wchar_t c) { return c == L'/' || c == L'\\'; }

        // CON, PRN, AUX, NUL, COM0-9 and LPT0-9 (and COM / LPT with a superscript 1-3), with or without an
        // extension: Windows opens the device, whatever folder the name sits in.
        inline bool IsDeviceName(std::wstring_view seg)
        {
            const std::wstring_view stem = seg.substr(0, seg.find(L'.'));
            auto eq = [&](std::wstring_view n) {
                if (stem.size() != n.size()) return false;
                for (std::size_t i = 0; i < n.size(); ++i)
                    if (std::towupper(stem[i]) != n[i]) return false;
                return true;
            };
            if (eq(L"CON") || eq(L"PRN") || eq(L"AUX") || eq(L"NUL")) return true;
            if (stem.size() == 4 && (std::iswdigit(stem[3]) || stem[3] == L'\u00B9' || stem[3] == L'\u00B2' ||
                                     stem[3] == L'\u00B3')) {
                const std::wstring_view head = stem.substr(0, 3);
                auto headEq = [&](std::wstring_view n) {
                    for (std::size_t i = 0; i < 3; ++i)
                        if (std::towupper(head[i]) != n[i]) return false;
                    return true;
                };
                return headEq(L"COM") || headEq(L"LPT");
            }
            return false;
        }
    }

    // `text` as a path relative to Data: separators made backslashes, "." and empty parts dropped. Returns why it is
    // refused, or nullptr with `out` set (empty when the text names Data itself; the callers decide whether that is
    // allowed). Refused: an absolute or drive path, a stream (':'), "..", a character Windows does not allow in a
    // name, a part ending in a dot or a space (Windows drops them, so the name on disk is another), a device name.
    inline const char* Clean(std::wstring_view text, std::filesystem::path& out)
    {
        out.clear();
        if (!text.empty() && Detail::IsSep(text.front())) return "the path must be relative to the Data folder";
        std::wstring joined;
        std::size_t i = 0;
        while (i <= text.size()) {
            std::size_t j = i;
            while (j < text.size() && !Detail::IsSep(text[j])) ++j;
            const std::wstring_view seg = text.substr(i, j - i);
            i = j + 1;
            if (seg.empty() || seg == L".") continue;
            if (seg == L"..") return "the path may not use \"..\"";
            for (wchar_t c : seg) {
                if (c == L':') return "the path may not name a drive or a stream (\":\")";
                if (c < 0x20 || c == L'*' || c == L'?' || c == L'"' || c == L'<' || c == L'>' || c == L'|')
                    return "the path holds a character Windows does not allow in a name";
            }
            if (seg.back() == L'.' || seg.back() == L' ') return "a name in the path ends with a dot or a space";
            if (Detail::IsDeviceName(seg)) return "the path names a Windows device";
            if (!joined.empty()) joined += L'\\';
            joined.append(seg);
        }
        out = std::filesystem::path(joined);
        return nullptr;
    }

    // Why a manifest's "readFolders" entry is refused, or nullptr with `out` set to the cleaned folder. Data itself,
    // SKSE and SKSE\Plugins are too wide: they hold every SKSE plugin's settings, API keys among them.
    inline const char* EntryProblem(std::wstring_view text, std::filesystem::path& out)
    {
        if (const char* why = Clean(text, out)) return why;
        if (out.empty()) return "the folder is the Data folder itself; name a folder inside it";
        if (PageRootRules::Under(std::filesystem::path(L"SKSE\\Plugins"), out))
            return "the folder holds every SKSE plugin's files; name the one folder your data is in";
        return nullptr;
    }

    // The deepest of `folders` (cleaned) that holds `request` (cleaned), or -1 when none does: a request reads only
    // inside a folder its mod declared, the folder itself included.
    inline int FolderOf(const std::vector<std::filesystem::path>& folders, const std::filesystem::path& request)
    {
        int best = -1;
        for (std::size_t k = 0; k < folders.size(); ++k) {
            if (folders[k].empty() || !PageRootRules::Under(request, folders[k])) continue;
            if (best < 0 || folders[k].native().size() > folders[static_cast<std::size_t>(best)].native().size())
                best = static_cast<int>(k);
        }
        return best;
    }

    // Magelight.json "readFolders": { "deny": [modId, ...] } names `modId` (ASCII letter case aside).
    inline bool Denied(const std::vector<std::string>& deny, std::string_view modId)
    {
        for (const auto& d : deny) {
            if (d.size() != modId.size()) continue;
            bool same = true;
            for (std::size_t i = 0; i < d.size() && same; ++i) {
                char a = d[i], b = modId[i];
                if (a >= 'A' && a <= 'Z') a = static_cast<char>(a - 'A' + 'a');
                if (b >= 'A' && b <= 'Z') b = static_cast<char>(b - 'A' + 'a');
                same = a == b;
            }
            if (same) return true;
        }
        return false;
    }

    // Standard base64 (RFC 4648, padded).
    inline std::string Base64(std::string_view bytes)
    {
        static constexpr char kAlpha[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
        std::string out;
        out.reserve((bytes.size() + 2) / 3 * 4);
        std::size_t i = 0;
        for (; i + 3 <= bytes.size(); i += 3) {
            const std::uint32_t n = (static_cast<std::uint8_t>(bytes[i]) << 16) |
                                    (static_cast<std::uint8_t>(bytes[i + 1]) << 8) | static_cast<std::uint8_t>(bytes[i + 2]);
            out += kAlpha[(n >> 18) & 63];
            out += kAlpha[(n >> 12) & 63];
            out += kAlpha[(n >> 6) & 63];
            out += kAlpha[n & 63];
        }
        if (const std::size_t rest = bytes.size() - i; rest) {
            std::uint32_t n = static_cast<std::uint8_t>(bytes[i]) << 16;
            if (rest == 2) n |= static_cast<std::uint8_t>(bytes[i + 1]) << 8;
            out += kAlpha[(n >> 18) & 63];
            out += kAlpha[(n >> 12) & 63];
            out += rest == 2 ? kAlpha[(n >> 6) & 63] : '=';
            out += '=';
        }
        return out;
    }

    // Text as a page reads it: a UTF-8 byte order mark dropped.
    inline std::string_view WithoutBom(std::string_view bytes)
    {
        if (bytes.size() >= 3 && static_cast<unsigned char>(bytes[0]) == 0xEF &&
            static_cast<unsigned char>(bytes[1]) == 0xBB && static_cast<unsigned char>(bytes[2]) == 0xBF)
            bytes.remove_prefix(3);
        return bytes;
    }

}  // namespace Magelight::ReadFolders
