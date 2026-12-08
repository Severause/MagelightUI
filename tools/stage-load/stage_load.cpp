// Loads a staged Skyrim host DLL with no game and no Ultralight runtime in reach, as tools/check_stage.ps1's last check
// does: check.py copies the DLL to a folder of its own, runs this three times and judges the lines it prints.
//
//   stage_load <Magelight.dll> attach    the DLL loads (ends with TerminateProcess: only the attach is judged)
//   stage_load <Magelight.dll> exit      and the process exits cleanly (ExitProcess runs the static destructors)
//   stage_load <Magelight.dll> create    and the v1 table's CreateView returns a view without reaching the runtime

#include <windows.h>

#include <cstdio>
#include <cwchar>

#include "../../api/MagelightUI_API.h"

int wmain(int argc, wchar_t** argv)
{
    if (argc < 3) return 2;
    const HMODULE host = LoadLibraryExW(argv[1], nullptr, 0);
    if (!host) {
        std::printf("error %lu\n", GetLastError());
        std::fflush(stdout);
        TerminateProcess(GetCurrentProcess(), 3);
    }
    std::printf("loaded\n");
    if (GetProcAddress(host, "SKSEPlugin_Version")) std::printf("plugin entry SKSEPlugin_Version\n");
    std::fflush(stdout);

    UINT code = 0;
    if (std::wcscmp(argv[2], L"create") == 0) {
        using RequestFn = void* (*)(std::uint32_t);
        const auto request = reinterpret_cast<RequestFn>(GetProcAddress(host, "Magelight_RequestApi"));
        const auto* api = request ? static_cast<const MAGELIGHT_API::MagelightApi1*>(request(MAGELIGHT_API::kApiVersion1)) : nullptr;
        if (!api) {
            std::printf("no v1 API\n");
            code = 5;
        } else if (api->CreateView("views/check.html", 0, 0, 64, 64, nullptr, false, false) != 0) {
            std::printf("created (host %s)\n", api->hostVersion);
        } else {
            std::printf("CreateView returned 0\n");
            code = 5;
        }
        std::fflush(stdout);
    }
    if (std::wcscmp(argv[2], L"exit") == 0) ExitProcess(code);
    TerminateProcess(GetCurrentProcess(), code);
    return 4;
}
