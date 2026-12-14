// Read folders (src/ReadFolderCore.h): the path rules for a manifest's "readFolders" and a page's requests, which
// declared folder a request reads, the player's deny list and base64. Exit 0 when every check passes.
#include "ReadFolderCore.h"
#include "FileReplies.h"

#include <cstdio>
#include <filesystem>
#include <string>
#include <vector>

namespace RF = Magelight::ReadFolders;
using std::filesystem::path;

namespace
{
    int g_fails = 0;

    void Check(bool ok, const char* what)
    {
        std::printf("%s  %s\n", ok ? "PASS" : "FAIL", what);
        if (!ok) ++g_fails;
    }

    // The cleaned path, or "!" when refused.
    std::wstring Cleaned(const wchar_t* text)
    {
        path out;
        return RF::Clean(text, out) ? L"!" : out.native();
    }

    bool Refused(const wchar_t* text) { return Cleaned(text) == L"!"; }

    bool EntryRefused(const wchar_t* text)
    {
        path out;
        return RF::EntryProblem(text, out) != nullptr;
    }

    int FolderOf(const std::vector<path>& folders, const wchar_t* request)
    {
        path r;
        if (RF::Clean(request, r)) return -2;
        return RF::FolderOf(folders, r);
    }
}

int main()
{
    // Cleaning.
    Check(Cleaned(L"SKSE/Plugins/MyTool") == LR"(SKSE\Plugins\MyTool)", "forward slashes become backslashes");
    Check(Cleaned(LR"(SKSE\\Plugins\.\MyTool\)") == LR"(SKSE\Plugins\MyTool)",
          "empty parts, \".\" and a trailing separator are dropped");
    Check(Cleaned(L"") == L"" && Cleaned(L"./") == L"", "an empty path names Data itself");
    Check(Cleaned(L"Logs/Ünïcode фото.json") == LR"(Logs\Ünïcode фото.json)", "names outside ASCII are kept");

    // Refusals.
    Check(Refused(L"/SKSE") && Refused(LR"(\SKSE)"), "a rooted path is refused");
    Check(Refused(LR"(C:\Games\Data)") && Refused(L"C:SKSE"), "a drive is refused");
    Check(Refused(L"SKSE/../.."), "\"..\" is refused");
    Check(Refused(L"a/../b"), "\"..\" is refused even when it stays inside");
    Check(Refused(L"file.txt:secret"), "an alternate data stream is refused");
    Check(Refused(L"a/*.json") && Refused(L"a/b?") && Refused(L"a/<b>") && Refused(L"a|b") && Refused(L"a\"b"),
          "wildcards and the other characters Windows refuses in a name");
    Check(Refused(L"a/b\x01"), "a control character is refused");
    Check(Refused(L"SKSE./x") && Refused(L"SKSE /x") && Refused(L"x/name."),
          "a name ending in a dot or a space is refused");
    Check(Refused(L"a/CON") && Refused(L"a/nul.txt") && Refused(L"Com1") && Refused(L"lpt9.log"),
          "device names are refused, with or without an extension");
    Check(Refused(L"a/COM\u00B9") && Refused(L"a/lpt\u00B3.txt"), "COM and LPT with a superscript digit are devices too");
    Check(!Refused(L"a/CONSOLE") && !Refused(L"a/com10") && !Refused(L"a/COMX") && !Refused(L"a/nullable.txt"),
          "names that only start like a device are kept");

    // Manifest entries.
    Check(!EntryRefused(L"SKSE/Plugins/MyTool/data"), "a folder inside Data is a valid entry");
    Check(EntryRefused(L"") && EntryRefused(L".") && EntryRefused(L"/"), "Data itself is not a valid entry");
    Check(EntryRefused(L"../Skyrim.ini"), "an entry outside Data is refused");
    Check(EntryRefused(L"SKSE") && EntryRefused(L"skse/plugins/") && EntryRefused(L"SKSE\\Plugins"),
          "SKSE and SKSE/Plugins are too wide to declare");
    Check(!EntryRefused(L"SKSE/Plugins/MyTool") && !EntryRefused(L"SKSE/PluginsData"),
          "a folder inside SKSE/Plugins, or one whose name only starts the same, is fine");

    // Which folder a request reads.
    const std::vector<path> folders = { LR"(SKSE\Plugins\MyTool)", LR"(SKSE\Plugins\MyTool\data)",
                                        LR"(Magelight\MyViewer\cache)" };
    Check(FolderOf(folders, L"SKSE/Plugins/MyTool/data/memories.json") == 1, "the deepest declared folder wins");
    Check(FolderOf(folders, L"skse/plugins/mytool/config.yaml") == 0, "letter case does not matter");
    Check(FolderOf(folders, L"SKSE/Plugins/MyTool") == 0, "the folder itself can be listed");
    Check(FolderOf(folders, L"SKSE/Plugins/MyToolX/a.json") == -1, "a sibling whose name starts the same is outside");
    Check(FolderOf(folders, L"SKSE/Plugins") == -1, "the folder above a declared one is outside");
    Check(FolderOf(folders, L"") == -1, "Data itself is outside every folder");
    Check(FolderOf(folders, L"SKSE/Plugins/MyTool/../MyTool.ini") == -2, "\"..\" never reaches the folder test");
    Check(FolderOf({}, L"SKSE/Plugins/MyTool/a") == -1, "a mod that declared nothing reads nothing");

    // The player's deny list.
    Check(RF::Denied({ "MyViewer", "Other" }, "myviewer"), "a denied mod, letter case aside");
    Check(!RF::Denied({ "MyViewer" }, "MyViewerPlus") && !RF::Denied({}, "MyViewer"), "only the mods named");

    // Base64 (RFC 4648 test vectors).
    Check(RF::Base64("") == "" && RF::Base64("f") == "Zg==" && RF::Base64("fo") == "Zm8=" && RF::Base64("foo") == "Zm9v" &&
              RF::Base64("foob") == "Zm9vYg==" && RF::Base64("fooba") == "Zm9vYmE=" && RF::Base64("foobar") == "Zm9vYmFy",
          "base64 matches RFC 4648's vectors");
    Check(RF::Base64(std::string("\xff\x00\xfe", 3)) == "/wD+", "base64 of bytes above 127 and a zero");

    // The page owns reservations until delivery, even after the reader finishes.
    using Box = Magelight::Files::Mailbox;
    {
        auto box = std::make_shared<Box>();
        std::weak_ptr<Box> old = box;
        for (std::size_t i = 0; i < RF::kMaxInFlight; ++i)
            Check(box->Reserve() && box->Post(std::to_string(i)), "accepted and queued");
        Check(!box->Reserve() && *box->Front() == "0", "queued replies still count against admission");
        box->Delivered();
        Check(box->Reserve() && *box->Front() == "1", "delivery frees exactly one slot, FIFO");
        box->Cancel();
        box = std::make_shared<Box>();
        Check(old.expired() && !box->Front(), "replacing the document cancels queued and outstanding replies");
        Check(box->Reserve() && box->Post(std::string(Box::kMaxBytes, 'x')), "encoded budget inclusive");
        Box other;
        Check(other.Reserve() && !other.Post("x") && other.Post("busy", true), "full budget still allows refusal");
        other.Delivered();
        box.reset();
        Check(other.Reserve() && other.Post("next"), "destroying a document returns its budget");
        other.Delivered();
    }
    {
        std::vector<Box> boxes(Box::kMaxPending / RF::kMaxInFlight + 1);
        std::size_t accepted = 0;
        for (auto& box : boxes)
            while (box.Reserve()) ++accepted;
        Check(accepted == Box::kMaxPending, "bounded across documents");
    }

    {
        Box box;
        for (int i = 0; i < 3; ++i) {
            box.Reserve();
            box.Post(std::string(i == 2 ? Box::kFrameBytes + 1 : 1, 'x'));
        }
        std::size_t used = 0;
        int calls = 0;
        const auto deliver = [&](const std::string&) { ++calls; return true; };
        Check(!box.Drain(used, deliver) && calls == 2 && used == 2, "small replies share a frame");
        used = 0;
        box.Drain(used, [](const std::string&) { return false; });
        Check(!used && box.Front(), "a temporarily unavailable context keeps its reply");
        Check(box.Drain(used, deliver) && used > Box::kFrameBytes && calls == 3 && !box.Front(),
              "a single oversized reply makes progress");
    }

    // Text.
    Check(RF::WithoutBom("\xEF\xBB\xBFhi") == "hi" && RF::WithoutBom("hi") == "hi" && RF::WithoutBom("\xEF\xBB") == "\xEF\xBB",
          "a UTF-8 byte order mark is dropped, nothing else");

    std::printf("%s (%d failed)\n", g_fails ? "FAILED" : "ALL PASSED", g_fails);
    return g_fails ? 1 : 0;
}
