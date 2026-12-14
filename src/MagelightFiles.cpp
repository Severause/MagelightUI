// magelight.files - see MagelightFiles.h.

#include <SKSE/SKSE.h>

#include "MagelightFiles.h"
#include "MagelightApi4.h"
#include "PageCoreScript.h"
#include "ReadFolderCore.h"

#include <windows.h>

#include "PathTextCore.h"   // after windows.h

#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace Magelight::Files {

    namespace fs = std::filesystem;
    namespace RF = Magelight::ReadFolders;

    static_assert(RF::kMaxRequestBytes == PageCore::kFilesMaxRequestBytes,
                  "the page core refuses what the host would drop unanswered");

    namespace {

        std::atomic<bool> s_enabled{ true };
        std::mutex s_denyMutex;   // leaf
        std::vector<std::string> s_deny;
        std::set<std::string> s_deniedLogged;

        struct Job {
            ViewId view = 0;
            std::int64_t q = 0;
            std::string op;   // "list", "stat" or "read"
            bool base64 = false;
            fs::path rel;     // cleaned, relative to Data, inside `folder`
            fs::path folder;  // the declared folder that holds it
        };

        // The reader thread's queue and each view's count of requests not yet answered. Leaf: nothing is called
        // with it held.
        std::mutex s_queueMutex;
        std::condition_variable s_queueCv;
        std::deque<Job> s_jobs;
        std::map<ViewId, std::size_t> s_inFlight;
        bool s_readerStarted = false;

        void Reply(ViewId view, std::int64_t q, const std::string& op, nlohmann::json body)
        {
            body["q"] = q;
            body["op"] = op;
            // Invalid UTF-8 in a file read as text becomes U+FFFD rather than failing the whole reply.
            Magelight::InteropCall(view, "__files", body.dump(-1, ' ', false, nlohmann::json::error_handler_t::replace));
        }

        void Fail(ViewId view, std::int64_t q, const std::string& op, const char* code, const std::string& message)
        {
            Reply(view, q, op, { { "ok", false }, { "code", code }, { "message", message } });
        }

        // MSVC's file_clock counts FILETIME ticks (100 ns since 1601). Converted by hand: clock_cast goes through the
        // time-zone database, which loads icu.dll and throws where it is missing.
        std::int64_t UnixMs(const fs::file_time_type& t)
        {
            constexpr std::int64_t kUnixEpochTicks = 116444736000000000;
            const std::int64_t ticks = t.time_since_epoch().count();
            return ticks > kUnixEpochTicks ? (ticks - kUnixEpochTicks) / 10000 : 0;
        }

        // A size that could not be read is 0, not uintmax_t(-1).
        std::uint64_t SizeOr0(std::uintmax_t size, const std::error_code& ec)
        {
            return ec ? 0 : static_cast<std::uint64_t>(size);
        }

        // `a` and `b` name the same folder (letter case aside).
        bool Same(const fs::path& a, const fs::path& b)
        {
            return Magelight::PageRootRules::Under(a, b) && Magelight::PageRootRules::Under(b, a);
        }

        // Every folder strictly inside the declared `folder` on the way to `rel` must exist and be no link: a junction
        // there would let a page read wherever it points. The declared folder itself, and the folders above it, are the
        // player's layout and may be links; so may the file read (some mod managers deploy every file as a link).
        // Returns an error code, or nullptr.
        const char* CheckFolders(const fs::path& data, const fs::path& folder, const fs::path& rel, std::string& message)
        {
            fs::path walk;
            for (const auto& part : rel.parent_path()) {
                walk /= part;
                if (!Magelight::PageRootRules::Under(walk, folder) || Same(walk, folder)) continue;
                const DWORD a = ::GetFileAttributesW((data / walk).c_str());
                if (a == INVALID_FILE_ATTRIBUTES) { message = "no such folder"; return "not-found"; }
                if (!(a & FILE_ATTRIBUTE_DIRECTORY)) { message = "a name in the path is a file"; return "not-found"; }
                if (a & FILE_ATTRIBUTE_REPARSE_POINT) {
                    message = "a folder in the path is a link, which a page may not follow";
                    return "link";
                }
            }
            return nullptr;
        }

        void Run(const Job& job)
        {
            const fs::path data = (Magelight::GameRootPath() / L"Data").lexically_normal();
            const fs::path full = data / job.rel;
            std::string message;
            if (const char* code = CheckFolders(data, job.folder, job.rel, message))
                return Fail(job.view, job.q, job.op, code, message);
            const DWORD attrs = ::GetFileAttributesW(full.c_str());
            if (attrs == INVALID_FILE_ATTRIBUTES) return Fail(job.view, job.q, job.op, "not-found", "no such file or folder");
            const bool isDir = (attrs & FILE_ATTRIBUTE_DIRECTORY) != 0;
            if (isDir && (attrs & FILE_ATTRIBUTE_REPARSE_POINT) && !Same(job.rel, job.folder))
                return Fail(job.view, job.q, job.op, "link", "the folder is a link, which a page may not follow");

            std::error_code ec;
            if (job.op == "stat") {
                nlohmann::json st{ { "dir", isDir } };
                std::error_code sizeEc, timeEc;
                st["size"] = isDir ? 0 : SizeOr0(fs::file_size(full, sizeEc), sizeEc);
                const auto mt = fs::last_write_time(full, timeEc);
                st["modified"] = timeEc ? 0 : UnixMs(mt);
                return Reply(job.view, job.q, job.op, { { "ok", true }, { "stat", std::move(st) } });
            }
            if (job.op == "list") {
                if (!isDir) return Fail(job.view, job.q, job.op, "not-a-folder", "the path names a file");
                // Every entry up to kMaxScanned is read and sorted before the cut, so a cut listing is the first
                // kMaxEntries by name whatever order the file system enumerates in.
                nlohmann::json entries = nlohmann::json::array();
                bool truncated = false;
                for (fs::directory_iterator it(full, fs::directory_options::skip_permission_denied, ec), end;
                     !ec && it != end; it.increment(ec)) {
                    if (entries.size() >= RF::kMaxScanned) { truncated = true; break; }
                    std::error_code dirEc, sizeEc, timeEc;
                    const bool dir = it->is_directory(dirEc);
                    nlohmann::json row{ { "name", Magelight::PathText::ToUtf8(it->path().filename()) }, { "dir", dir } };
                    row["size"] = dir ? 0 : SizeOr0(it->file_size(sizeEc), sizeEc);
                    const auto mt = it->last_write_time(timeEc);
                    row["modified"] = timeEc ? 0 : UnixMs(mt);
                    entries.push_back(std::move(row));
                }
                if (ec) return Fail(job.view, job.q, job.op, "io", "the folder could not be read: " + ec.message());
                std::sort(entries.begin(), entries.end(), [](const nlohmann::json& a, const nlohmann::json& b) {
                    return a["name"].get_ref<const std::string&>() < b["name"].get_ref<const std::string&>();
                });
                if (entries.size() > RF::kMaxEntries) {
                    entries.erase(entries.begin() + static_cast<std::ptrdiff_t>(RF::kMaxEntries), entries.end());
                    truncated = true;
                }
                return Reply(job.view, job.q, job.op,
                             { { "ok", true }, { "entries", std::move(entries) }, { "truncated", truncated } });
            }
            // read
            if (isDir) return Fail(job.view, job.q, job.op, "not-a-file", "the path names a folder");
            const std::uintmax_t size = fs::file_size(full, ec);
            if (ec) return Fail(job.view, job.q, job.op, "io", "the file could not be read: " + ec.message());
            if (size > RF::kMaxReadBytes)
                return Fail(job.view, job.q, job.op, "too-large",
                            "the file is " + std::to_string(size) + " bytes; a read takes at most " +
                                std::to_string(RF::kMaxReadBytes));
            std::string bytes(static_cast<std::size_t>(size), '\0');
            std::ifstream in(full, std::ios::binary);
            if (!in || !in.read(bytes.data(), static_cast<std::streamsize>(bytes.size())))
                return Fail(job.view, job.q, job.op, "io", "the file could not be read");
            if (job.base64) return Reply(job.view, job.q, job.op, { { "ok", true }, { "data", RF::Base64(bytes) } });
            return Reply(job.view, job.q, job.op, { { "ok", true }, { "data", std::string(RF::WithoutBom(bytes)) } });
        }

        void ReaderLoop()
        {
            for (;;) {
                Job job;
                {
                    std::unique_lock lk(s_queueMutex);
                    s_queueCv.wait(lk, [] { return !s_jobs.empty(); });
                    job = std::move(s_jobs.front());
                    s_jobs.pop_front();
                }
                try {
                    Run(job);
                } catch (const std::exception& e) {
                    Fail(job.view, job.q, job.op, "io", std::string("the read failed: ") + e.what());
                }
                std::lock_guard lk(s_queueMutex);
                if (auto it = s_inFlight.find(job.view); it != s_inFlight.end() && --it->second == 0) s_inFlight.erase(it);
            }
        }

        bool Denied(const std::string& modId)
        {
            std::lock_guard lk(s_denyMutex);
            if (!RF::Denied(s_deny, modId)) return false;
            if (s_deniedLogged.insert(modId).second)
                SKSE::log::info("Magelight[files]: '{}' pages may not read files (Magelight.json readFolders.deny)", modId);
            return true;
        }

    }  // namespace

    void Configure(bool enabled, std::vector<std::string> deny)
    {
        s_enabled.store(enabled);
        if (!enabled) SKSE::log::info("Magelight[files]: page reads are off (Magelight.json readFolders)");
        std::lock_guard lk(s_denyMutex);
        s_deny = std::move(deny);
        if (!s_deny.empty())
            SKSE::log::info("Magelight[files]: {} mod{} may not read files (Magelight.json readFolders.deny)",
                            s_deny.size(), s_deny.size() == 1 ? "" : "s");
    }

    bool Enabled() { return s_enabled.load(); }

    // Runs inside a JavaScript callback on the page thread, so nothing here may throw: every key is read through
    // Text(), never json::value, which throws on a key of another type.
    void OnPageRequest(ViewId view, const std::string& arg)
    {
        // The page core refuses a longer request itself; a hand-made one has no q to be answered by.
        if (arg.size() > RF::kMaxRequestBytes) return;
        const auto j = nlohmann::json::parse(arg, nullptr, false);
        if (!j.is_object()) return;
        const auto qi = j.find("q");
        if (qi == j.end() || !qi->is_number_integer()) return;
        const std::int64_t q = qi->get<std::int64_t>();
        const auto Text = [&](const char* key) {
            const auto it = j.find(key);
            return it != j.end() && it->is_string() ? it->get<std::string>() : std::string();
        };
        const std::string op = Text("op");
        if (op != "list" && op != "stat" && op != "read")
            return Fail(view, q, op, "bad-request", "op must be \"list\", \"stat\" or \"read\"");
        if (!Enabled()) return Fail(view, q, op, "off", "the player turned page reads off");

        std::string modId;
        std::vector<fs::path> folders;
        if (!Api4::ReadFoldersOfView(view, modId, folders))
            return Fail(view, q, op, "not-declared", "this page's mod declares no readFolders in its manifest");
        if (Denied(modId)) return Fail(view, q, op, "denied", "the player turned this mod's file reads off");

        const std::string text = Text("path");
        if (text.size() > RF::kMaxPathBytes) return Fail(view, q, op, "bad-path", "the path is too long");
        fs::path rel;
        if (const char* why = RF::Clean(Magelight::PathText::FromUtf8(text).native(), rel))
            return Fail(view, q, op, "bad-path", why);
        const int k = RF::FolderOf(folders, rel);
        if (k < 0) return Fail(view, q, op, "outside", "the path is not inside a folder the mod's readFolders names");

        Job job;
        job.view = view;
        job.q = q;
        job.op = op;
        job.base64 = Text("as") == "base64";
        job.rel = std::move(rel);
        job.folder = folders[static_cast<std::size_t>(k)];
        bool busy = false;
        {
            std::lock_guard lk(s_queueMutex);
            std::size_t& n = s_inFlight[view];
            busy = n >= RF::kMaxInFlight;
            if (!busy) {
                ++n;
                s_jobs.push_back(std::move(job));
                if (!s_readerStarted) {
                    s_readerStarted = true;
                    std::thread(&ReaderLoop).detach();   // lives for the process
                }
            }
        }
        if (busy) return Fail(view, q, op, "busy", "too many requests not yet answered; wait for some");
        s_queueCv.notify_one();
    }

}  // namespace Magelight::Files
