#include "MagelightLog.h"
#include "MagelightSysInfo.h"

#include <spdlog/sinks/base_sink.h>

#include <share.h>

#include <cstdio>
#include <memory>
#include <mutex>
#include <stdexcept>

namespace Magelight::Log
{
    // A file sink opened by its wide path. spdlog's file sinks take a narrow name and open it through the ANSI code page,
    // and path::string() throws for a profile folder that code page cannot spell, which ended the game below.
    class WideFileSink final : public spdlog::sinks::base_sink<std::mutex>
    {
    public:
        explicit WideFileSink(const std::filesystem::path& path) : m_file(_wfsopen(path.c_str(), L"wb", _SH_DENYNO))
        {
            if (!m_file) throw std::runtime_error("cannot open " + SysInfo::ForLog(path));
        }
        ~WideFileSink() override { std::fclose(m_file); }

    protected:
        void sink_it_(const spdlog::details::log_msg& msg) override
        {
            spdlog::memory_buf_t buf;
            formatter_->format(msg, buf);
            std::fwrite(buf.data(), 1, buf.size(), m_file);
        }
        void flush_() override { std::fflush(m_file); }

    private:
        std::FILE* m_file;
    };

    void Open(const std::filesystem::path& path)
    {
        auto sink = std::make_shared<WideFileSink>(path);
        auto log = std::make_shared<spdlog::logger>("global log", std::move(sink));
        // Info by default (Magelight.json "logLevel" changes it); every line is flushed, so a crash keeps it.
        log->set_level(spdlog::level::info);
        log->flush_on(spdlog::level::trace);
        spdlog::set_default_logger(std::move(log));
        // The thread id makes the one-thread rules (invariants 1 and 2) checkable from a log.
        spdlog::set_pattern("[%Y-%m-%d %H:%M:%S.%e] [%L] [%t] %v");
    }
}
