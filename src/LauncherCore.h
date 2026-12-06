#pragma once
// The mod list's rules (MagelightLauncher.h): what a listed view's title may hold, which entries the player hid, the
// order of the list, the message the list page gets, the pick it sends back, the chords that open it without a
// keyboard and what is listed at the main menu. std only, no game and no Ultralight: tools/launcher-test runs it.

#include "GamepadCore.h"

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace Magelight::Launcher {

    inline constexpr std::size_t kMaxTitleChars = 48;            // code points
    inline constexpr std::size_t kMaxEntries = 256;              // rows one open sends
    inline constexpr std::uintmax_t kMaxIconBytes = 256 * 1024;

    struct Entry {
        std::uint64_t view = 0;
        std::string key;       // "modid/viewname", ASCII lower case: the spelling Magelight.json's "hide" uses
        std::string title;     // cleaned (CleanTitle)
        std::string modName;   // cleaned
        std::string iconUrl;   // "" = the page draws a letter tile
    };

    inline std::string LowerAscii(std::string_view s)
    {
        std::string out(s);
        for (char& c : out)
            if (c >= 'A' && c <= 'Z') c = static_cast<char>(c - 'A' + 'a');
        return out;
    }

    inline std::string KeyOf(std::string_view modId, std::string_view viewName)
    {
        return LowerAscii(modId) + "/" + LowerAscii(viewName);
    }

    // Another mod's text, made safe to show as one line: well-formed UTF-8 only (a broken sequence is dropped), control
    // characters and the line and paragraph separators become spaces, zero-width and direction-control characters
    // are left out, runs of spaces collapse, the ends are trimmed and the result holds at most kMaxTitleChars code
    // points.
    inline std::string CleanTitle(std::string_view raw)
    {
        std::string out;
        std::size_t chars = 0;
        bool pendingSpace = false;
        for (std::size_t i = 0; i < raw.size() && chars < kMaxTitleChars;) {
            const unsigned char c = static_cast<unsigned char>(raw[i]);
            std::size_t len = c < 0x80 ? 1 : (c >> 5) == 0x6 ? 2 : (c >> 4) == 0xE ? 3 : (c >> 3) == 0x1E ? 4 : 0;
            if (len == 0 || i + len > raw.size()) { ++i; continue; }
            std::uint32_t cp = len == 1 ? c : c & (0xFF >> (len + 1));
            bool ok = true;
            for (std::size_t k = 1; k < len; ++k) {
                const unsigned char t = static_cast<unsigned char>(raw[i + k]);
                if ((t & 0xC0) != 0x80) { ok = false; break; }
                cp = (cp << 6) | (t & 0x3F);
            }
            // Overlong forms, surrogates and values past U+10FFFF are not text.
            static constexpr std::uint32_t kMin[5] = { 0, 0, 0x80, 0x800, 0x10000 };
            if (!ok || cp < kMin[len] || (cp >= 0xD800 && cp <= 0xDFFF) || cp > 0x10FFFF) { ++i; continue; }
            // Zero-width and direction-control characters could make one title read as another: left out.
            const bool hidden = (cp >= 0x200B && cp <= 0x200F) || (cp >= 0x202A && cp <= 0x202E) ||
                                (cp >= 0x2060 && cp <= 0x2069) || cp == 0xFEFF;
            const bool space = cp <= 0x20 || (cp >= 0x7F && cp <= 0xA0) || cp == 0x2028 || cp == 0x2029;
            if (hidden) {
            } else if (space) {
                pendingSpace = !out.empty();
            } else {
                if (pendingSpace) {
                    if (chars + 1 >= kMaxTitleChars) break;   // no room for the space and a character after it
                    out += ' ';
                    ++chars;
                    pendingSpace = false;
                }
                out.append(raw.substr(i, len));
                ++chars;
            }
            i += len;
        }
        return out;
    }

    // hide: Magelight.json's list, any letter case.
    inline bool IsHidden(const std::vector<std::string>& hide, std::string_view key)
    {
        for (const std::string& h : hide)
            if (LowerAscii(h) == key) return true;
        return false;
    }

    // The icon kinds the list page is known to draw. Compared on the file name's extension, any letter case.
    inline bool IconKindOk(std::string_view path)
    {
        const std::size_t dot = path.find_last_of('.');
        if (dot == std::string_view::npos || path.find_first_of("/\\", dot) != std::string_view::npos) return false;
        const std::string ext = LowerAscii(path.substr(dot));
        return ext == ".png" || ext == ".jpg" || ext == ".jpeg";
    }

    // By title, ASCII letter case aside, then by key so two views with one title keep a fixed order.
    inline void Sort(std::vector<Entry>& entries)
    {
        std::sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) {
            const std::string ta = LowerAscii(a.title), tb = LowerAscii(b.title);
            return ta != tb ? ta < tb : a.key < b.key;
        });
    }

    inline void AppendJsonString(std::string& out, std::string_view s)
    {
        static constexpr char kHex[] = "0123456789abcdef";
        out += '"';
        for (const char ch : s) {
            const unsigned char c = static_cast<unsigned char>(ch);
            if (c == '"' || c == '\\') { out += '\\'; out += ch; }
            else if (c < 0x20 || c == '<' || c == '>' || c == '&') {   // also inert if a page ever puts it in markup
                out += "\\u00";
                out += kHex[c >> 4];
                out += kHex[c & 0xF];
            }
            else out += ch;
        }
        out += '"';
    }

    // The list page's message: {"v":1,"open":N,"entries":[{"t":title,"m":mod name,"i":icon URL}]}. A pick carries
    // only N and an entry's place in the array, so the page cannot name a view to open. (An icon's URL does show its
    // mod's folder.)
    inline std::string PayloadJson(const std::vector<Entry>& entries, std::uint32_t open)
    {
        std::string out = "{\"v\":1,\"open\":" + std::to_string(open) + ",\"entries\":[";
        for (std::size_t i = 0; i < entries.size(); ++i) {
            if (i) out += ',';
            out += "{\"t\":";
            AppendJsonString(out, entries[i].title);
            out += ",\"m\":";
            AppendJsonString(out, entries[i].modName);
            out += ",\"i\":";
            AppendJsonString(out, entries[i].iconUrl);
            out += '}';
        }
        out += "]}";
        return out;
    }

    // The page's pick: "<open>:<index>", decimal digits only. False for anything else.
    inline bool ParsePick(std::string_view arg, std::uint32_t& open, std::size_t& index)
    {
        const std::size_t colon = arg.find(':');
        if (colon == std::string_view::npos || colon == 0 || colon + 1 >= arg.size()) return false;
        const auto number = [](std::string_view s, std::uint64_t& out) {
            if (s.empty() || s.size() > 9) return false;
            out = 0;
            for (const char c : s) {
                if (c < '0' || c > '9') return false;
                out = out * 10 + static_cast<std::uint64_t>(c - '0');
            }
            return true;
        };
        std::uint64_t o = 0, n = 0;
        if (!number(arg.substr(0, colon), o) || !number(arg.substr(colon + 1), n)) return false;
        open = static_cast<std::uint32_t>(o);
        index = static_cast<std::size_t>(n);
        return true;
    }

    // ── Chords (Magelight.json "launcher": "vrChord" / "padChord"): one control held, one pressed ──
    inline constexpr std::uint32_t kUnknownName = 0xFFFFFFFFu;

    // A VR controller button's name -> MAGELIGHT_API::kVRButton* (OpenVR's button ids). 0 for "" and "none",
    // kUnknownName for a name that is none of them. Any letter case.
    inline std::uint32_t VRButtonFromName(std::string_view raw)
    {
        const std::string s = LowerAscii(raw);
        if (s.empty() || s == "none") return 0;
        if (s == "menu" || s == "b" || s == "y" || s == "by") return 1;
        if (s == "grip" || s == "squeeze") return 2;
        if (s == "a" || s == "x" || s == "ax") return 7;
        if (s == "stick" || s == "stickclick" || s == "thumbstick") return 32;
        if (s == "trigger") return 33;
        if (s == "touchpad" || s == "pad") return 35;
        return kUnknownName;
    }

    // A pad control's name (Gamepad::ControlName: "start", "leftShoulder", "south", ..) -> Gamepad::Control's value.
    // The buttons and the two triggers only: a stick's axes are no press, so "leftStick" is unknown ("leftThumb" is
    // its click). 0 for "" and "none". Any letter case.
    inline std::uint32_t PadControlFromName(std::string_view raw)
    {
        const std::string s = LowerAscii(raw);
        if (s.empty() || s == "none") return 0;
        for (std::uint32_t i = 1; i <= static_cast<std::uint32_t>(Gamepad::Control::RightTrigger); ++i)
            if (LowerAscii(Gamepad::ControlName(static_cast<Gamepad::Control>(i))) == s) return i;
        return kUnknownName;
    }

    // Why a chord cannot be used; nullptr when it can. A chord has both halves: a bare button would open the list
    // on every ordinary press of it.
    inline const char* ChordProblem(std::uint32_t button, std::uint32_t modifier)
    {
        if (button == kUnknownName) return "'button' is not a known name";
        if (modifier == kUnknownName) return "'modifier' is not a known name";
        if (!button) return "'button' is missing";
        if (!modifier) return "'modifier' is missing (a chord is one control held and one pressed)";
        if (button == modifier) return "'button' and 'modifier' are the same control";
        return nullptr;
    }

    // The VR chord's own rule on top: B / Y ("menu") is the way out of every page, so a chord holding it would close
    // the page that is up and open the list in one press.
    inline const char* VRChordProblem(std::uint32_t button, std::uint32_t modifier)
    {
        if (const char* why = ChordProblem(button, modifier)) return why;
        if (button == 1 || modifier == 1) return "'menu' (B / Y) leaves every page, so it cannot be part of the chord";
        return nullptr;
    }

    // Over the main menu a page opens only when its mod made it a main-menu page, so only those are listed there.
    inline bool ListedHere(bool atMainMenu, bool mainMenuPage)
    {
        return !atMainMenu || mainMenuPage;
    }

}  // namespace Magelight::Launcher
