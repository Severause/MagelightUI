#pragma once
#include <algorithm>
#include <array>
#include <cstddef>
#include <format>
#include <string>
#include <string_view>

namespace Magelight {
    // One writer per series. Bounded storage and nearest-rank percentiles of the last
    // 512 observations in a reporting interval. Called only with devMode enabled.
    template <std::size_t N>
    class StageTimings {
    public:
        void Add(const std::array<double, N>& ms)
        {
            for (std::size_t i = 0; i < N; ++i) samples_[i][count_ % capacity] = ms[i];
            ++count_;
        }
        std::string Report(const std::array<std::string_view, N>& names)
        {
            const auto n = (std::min)(count_, capacity);
            count_ = 0;
            if (!n) return {};
            std::string text = std::format("p95/p99 ms ({} samples)", n);
            for (std::size_t i = 0; i < N; ++i) {
                auto& s = samples_[i];
                std::sort(s.begin(), s.begin() + n);
                text += std::format(" {} {:.3f}/{:.3f}", names[i], s[(95 * n - 1) / 100], s[(99 * n - 1) / 100]);
            }
            return text;
        }
    private:
        static constexpr std::size_t capacity = 512;
        std::array<std::array<double, capacity>, N> samples_{};
        std::size_t count_ = 0;
    };
}
