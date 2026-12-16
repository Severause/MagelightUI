#pragma once
// Each document owns one mailbox, allocated on its first request. Only the page thread
// reserves and consumes. The reader posts through a weak pointer so reload and hibernation
// can discard old work without touching the new document or waiting for disk.
#include "ReadFolderCore.h"

#include <atomic>
#include <deque>
#include <memory>
#include <mutex>
#include <string>

namespace Magelight::Files {
    class Mailbox {
    public:
        static constexpr std::size_t kMaxPending = 256;        // all documents, including the reader queue
        static constexpr std::size_t kMaxBytes = 64u << 20;   // encoded replies, across all views
        static constexpr std::size_t kFrameBytes = 1u << 20;  // always allow one, even if larger

        ~Mailbox()
        {
            pending_.fetch_sub(count_);
            bytes_.fetch_sub(held_);
        }

        bool Reserve()
        {
            if (count_ >= ReadFolders::kMaxInFlight) return false;
            if (pending_.fetch_add(1) >= kMaxPending) {
                pending_.fetch_sub(1);
                return false;
            }
            ++count_;
            return true;
        }

        void Cancel()
        {
            --count_;
            pending_.fetch_sub(1);
        }

        // A full byte budget still leaves each reservation room for a small busy refusal.
        // Only the reader completes large replies. No script, serialization or I/O under mutex_.
        bool Post(std::string&& text, bool refusal = false)
        {
            const auto size = text.size();
            if (bytes_.fetch_add(size) + size > kMaxBytes && !refusal) {
                bytes_.fetch_sub(size);
                return false;
            }
            try {
                auto message = std::make_shared<const std::string>(std::move(text));
                std::lock_guard lock(mutex_);
                ready_.push_back(std::move(message));
                held_ += size;
            } catch (...) {
                bytes_.fetch_sub(size);
                throw;
            }
            return true;
        }

        std::shared_ptr<const std::string> Front()
        {
            if (!count_) return {};
            std::lock_guard lock(mutex_);
            return ready_.empty() ? nullptr : ready_.front();
        }

        // Drain only the initial reservations. Replies submitted reentrantly must not
        // make this loop unbounded. Return false if the frame cannot fit the next reply.
        template <class Deliver>
        bool Drain(std::size_t& used, Deliver deliver)
        {
            auto remaining = count_;
            while (remaining--) {
                const auto reply = Front();
                if (!reply) break;
                if (used && used + reply->size() > kFrameBytes) return false;
                if (!deliver(*reply)) break;
                used += reply->size();
                Delivered();
            }
            return true;
        }

        void Delivered()
        {
            std::lock_guard lock(mutex_);
            const auto size = ready_.front()->size();
            held_ -= size;
            bytes_.fetch_sub(size);
            ready_.pop_front();
            Cancel();
        }

    private:
        inline static std::atomic<std::size_t> pending_{ 0 }, bytes_{ 0 };
        std::size_t count_ = 0;   // page thread
        std::mutex mutex_;
        std::size_t held_ = 0;
        std::deque<std::shared_ptr<const std::string>> ready_;
    };
}
