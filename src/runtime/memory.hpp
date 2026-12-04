#pragma once

#include <cstdint>
#include <filesystem>
#include <optional>
#include <string_view>

namespace Mln::Memory {
    struct Availability {
            std::optional<std::uint64_t> host;
            std::optional<std::uint64_t> cgroup;

            [[nodiscard]] std::optional<std::uint64_t> effective() const noexcept;
    };

    [[nodiscard]] std::optional<std::uint64_t> mem_available(std::string_view text);
    [[nodiscard]] Availability availability(
        const std::filesystem::path &proc = "/proc",
        const std::filesystem::path &cgroup = "/sys/fs/cgroup");
}
