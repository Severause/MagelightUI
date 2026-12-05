// The mod list's rules (src/LauncherCore.h): a title's cleaning and clamp, the hide list, the icon kinds, the order,
// the page's message and its pick, the chords and the main-menu rule. Exit 0 when every check passes.
#include "LauncherCore.h"

#include <cstdio>
#include <string>
#include <vector>

namespace L = Magelight::Launcher;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }

    L::Entry Row(const char* title, const char* key)
    {
        L::Entry e;
        e.title = title;
        e.key = key;
        return e;
    }
}

int main()
{
    // Titles
    Check(L::CleanTitle("Compass Plus") == "Compass Plus", "a plain title is kept");
    Check(L::CleanTitle("  two   words \t") == "two words", "spaces are trimmed and runs collapse");
    Check(L::CleanTitle("line\none\r\ntwo") == "line one two", "line breaks become one space");
    Check(L::CleanTitle(std::string("a\0b", 3)) == "a b", "a NUL is a space, not an end");
    Check(L::CleanTitle("\x01\x02\x7f") == "", "only control characters leaves nothing");
    Check(L::CleanTitle("caf\xC3\xA9") == "caf\xC3\xA9", "two-byte UTF-8 is kept");
    Check(L::CleanTitle("\xE6\x97\xA5\xE6\x9C\xAC") == "\xE6\x97\xA5\xE6\x9C\xAC", "three-byte UTF-8 is kept");
    Check(L::CleanTitle("\xF0\x9F\x99\x82") == "\xF0\x9F\x99\x82", "four-byte UTF-8 is kept");
    Check(L::CleanTitle("a\xC3" "b") == "ab", "a lead byte with no tail is dropped");
    Check(L::CleanTitle("a\xA9" "b") == "ab", "a stray continuation byte is dropped");
    Check(L::CleanTitle("a\xC0\xAF" "b") == "ab", "an overlong form is dropped");
    Check(L::CleanTitle("a\xED\xA0\x80" "b") == "ab", "a surrogate is dropped");
    Check(L::CleanTitle("a\xE2\x80\xAE" "b") == "ab", "a right-to-left override is left out");
    Check(L::CleanTitle("a\xE2\x80\x8B" "b") == "ab", "a zero-width space is left out");
    Check(L::CleanTitle("a\xC2\xA0" "b") == "a b", "a no-break space is a space");
    Check(L::CleanTitle("a\xE2\x80\xA8" "b") == "a b", "a line separator is a space");
    Check(L::CleanTitle("trail\xE6\x97") == "trail", "a sequence cut by the end is dropped");
    {
        const std::string longAscii(200, 'x');
        Check(L::CleanTitle(longAscii).size() == L::kMaxTitleChars, "a long title is cut at the limit");
        std::string longWide;
        for (int i = 0; i < 100; ++i) longWide += "\xE6\x97\xA5";
        Check(L::CleanTitle(longWide).size() == L::kMaxTitleChars * 3, "the limit counts characters, not bytes");
        // 47 letters, a space, then more: the space would be the 48th character with nothing after it.
        const std::string edge = std::string(47, 'x') + " yyy";
        Check(L::CleanTitle(edge) == std::string(47, 'x'), "a cut never leaves a trailing space");
        const std::string fits = std::string(46, 'x') + " yyy";
        Check(L::CleanTitle(fits) == std::string(46, 'x') + " y", "a space and one character fill the last two places");
    }

    // Keys and the hide list
    Check(L::KeyOf("CompassPlus", "Config") == "compassplus/config", "a key is lower case");
    {
        const std::vector<std::string> hide = { "SomeMod/Config", "other/hud" };
        Check(L::IsHidden(hide, L::KeyOf("somemod", "config")), "a hidden entry matches, letter case aside");
        Check(L::IsHidden(hide, "other/hud"), "a second hidden entry matches");
        Check(!L::IsHidden(hide, "somemod/config2"), "a longer name is another entry");
        Check(!L::IsHidden(hide, "somemod"), "a mod's name alone hides nothing");
        Check(!L::IsHidden({}, "somemod/config"), "an empty list hides nothing");
    }

    // Icons
    Check(L::IconKindOk("icon.png"), "a PNG is an icon");
    Check(L::IconKindOk("art/Icon.JPG"), "a JPEG is an icon, any letter case");
    Check(L::IconKindOk("a.b/icon.jpeg"), "a dot in a folder name is not the extension");
    Check(!L::IconKindOk("icon.svg"), "an SVG is not accepted yet");
    Check(!L::IconKindOk("icon"), "no extension is refused");
    Check(!L::IconKindOk("icons.png/readme"), "an extension on a folder is not the file's");
    Check(!L::IconKindOk("icon.png.exe"), "only the last extension counts");

    // Order
    {
        std::vector<L::Entry> v = { Row("beta", "m/b"), Row("Alpha", "m/a"), Row("alpha", "a/a"), Row("Gamma", "m/g") };
        L::Sort(v);
        Check(v[0].key == "a/a" && v[1].key == "m/a", "one title in two cases is ordered by key");
        Check(v[2].title == "beta" && v[3].title == "Gamma", "titles are ordered letter case aside");
    }

    // The page's message
    {
        std::vector<L::Entry> v;
        Check(L::PayloadJson(v, 7) == "{\"v\":1,\"open\":7,\"entries\":[]}", "an empty list is a valid message");
        L::Entry e;
        e.title = "Say \"hi\" \\ <b>&";
        e.modName = "Mod";
        e.iconUrl = "file:///C:/x/icon.png";
        v.push_back(e);
        v.push_back(Row("Two", "m/two"));
        const std::string j = L::PayloadJson(v, 3);
        Check(j == "{\"v\":1,\"open\":3,\"entries\":[{\"t\":\"Say \\\"hi\\\" \\\\ \\u003cb\\u003e\\u0026\",\"m\":\"Mod\","
                   "\"i\":\"file:///C:/x/icon.png\"},{\"t\":\"Two\",\"m\":\"\",\"i\":\"\"}]}",
              "quotes, backslashes and markup characters are escaped");
        Check(j.find("m/two") == std::string::npos && j.find("view") == std::string::npos,
              "the message names no view and no key");
    }

    // The pick
    {
        std::uint32_t open = 0;
        std::size_t index = 0;
        Check(L::ParsePick("12:3", open, index) && open == 12 && index == 3, "a pick is read");
        Check(L::ParsePick("1:0", open, index) && open == 1 && index == 0, "the first row is index 0");
        Check(!L::ParsePick("", open, index), "an empty pick is refused");
        Check(!L::ParsePick("12", open, index), "a pick with no index is refused");
        Check(!L::ParsePick(":3", open, index), "a pick with no open number is refused");
        Check(!L::ParsePick("12:", open, index), "a pick with an empty index is refused");
        Check(!L::ParsePick("12:-1", open, index), "a negative index is refused");
        Check(!L::ParsePick("1 2:3", open, index), "a space is refused");
        Check(!L::ParsePick("12:3:4", open, index), "a second colon is refused");
        Check(!L::ParsePick("12:0x3", open, index), "a hex index is refused");
        Check(!L::ParsePick("1:9999999999", open, index), "an index too long to be one is refused");
    }

    // The chords that open the list without a keyboard
    {
        Check(L::VRButtonFromName("Grip") == 2 && L::VRButtonFromName("a") == 7 && L::VRButtonFromName("MENU") == 1 &&
                  L::VRButtonFromName("stick") == 32 && L::VRButtonFromName("trigger") == 33 &&
                  L::VRButtonFromName("touchpad") == 35,
              "the VR button names give OpenVR's ids, any letter case");
        Check(L::VRButtonFromName("") == 0 && L::VRButtonFromName("none") == 0, "no VR button is 0");
        Check(L::VRButtonFromName("shoulder") == L::kUnknownName, "an unknown VR button is reported");
        Check(L::PadControlFromName("start") == 5 && L::PadControlFromName("LeftShoulder") == 9 &&
                  L::PadControlFromName("south") == 11 && L::PadControlFromName("rightTrigger") == 16,
              "the pad control names give Gamepad::Control's values");
        Check(L::PadControlFromName("leftStick") == L::kUnknownName && L::PadControlFromName("select") == L::kUnknownName,
              "a stick's axes and an unknown name are no pad button");
        Check(L::ChordProblem(5, 9) == nullptr, "a held control and a pressed one make a chord");
        Check(L::ChordProblem(5, 0) != nullptr, "a bare button is refused");
        Check(L::ChordProblem(0, 9) != nullptr, "a chord with no button is refused");
        Check(L::ChordProblem(5, 5) != nullptr, "one control twice is refused");
        Check(L::ChordProblem(L::kUnknownName, 9) != nullptr && L::ChordProblem(5, L::kUnknownName) != nullptr,
              "an unknown name is refused");
        Check(L::VRChordProblem(7, 2) == nullptr, "grip held and A pressed is a VR chord");
        Check(L::VRChordProblem(1, 2) != nullptr && L::VRChordProblem(7, 1) != nullptr,
              "B / Y is no half of a VR chord: it leaves every page");
        Check(L::VRChordProblem(7, 0) != nullptr, "a VR chord needs both halves too");
    }

    // The main menu
    {
        Check(L::ListedHere(false, false) && L::ListedHere(false, true), "in the game every listed view is shown");
        Check(L::ListedHere(true, true) && !L::ListedHere(true, false), "over the main menu only main-menu pages are");
    }

    std::printf(g_fails ?"\n%d check(s) FAILED\n" : "\nALL PASSED\n", g_fails);
    return g_fails ? 1 : 0;
}
