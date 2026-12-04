#include "memory.hpp"

#include <algorithm>
#include <charconv>
#include <fstream>
#include <limits>
#include <string>

namespace Mln::Memory {
    namespace {
        std::optional<std::uint64_t> unsigned_value(std::string_view value) {
            while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
                value.remove_prefix(1);
            while (!value.empty() && (value.back() == '\n' || value.back() == '\r' ||
                                      value.back() == ' ' || value.back() == '\t'))
                value.remove_suffix(1);
            if (value.empty() || value == "max")
                return std::nullopt;
            std::uint64_t result = 0;
            const auto parsed = std::from_chars(value.data(), value.data() + value.size(), result);
            if (parsed.ec != std::errc{} || parsed.ptr != value.data() + value.size())
                return std::nullopt;
            return result;
        }

        std::optional<std::string> read(const std::filesystem::path &path) {
            std::ifstream stream(path);
            if (!stream)
                return std::nullopt;
            return std::string(std::istreambuf_iterator<char>(stream),
                               std::istreambuf_iterator<char>());
        }

        std::filesystem::path unified_path(std::string_view cgroup) {
            std::size_t line = 0;
            while (line < cgroup.size()) {
                const std::size_t end = cgroup.find('\n', line);
                const std::string_view entry = cgroup.substr(
                    line, end == std::string_view::npos ? cgroup.size() - line : end - line);
                if (entry.starts_with("0::")) {
                    std::string_view path = entry.substr(3);
                    while (!path.empty() && path.front() == '/')
                        path.remove_prefix(1);
                    return std::filesystem::path(path);
                }
                if (end == std::string_view::npos)
                    break;
                line = end + 1;
            }
            return {};
        }
    }

    std::optional<std::uint64_t> Availability::effective() const noexcept {
        if (host && cgroup)
            return std::min(*host, *cgroup);
        return host ? host : cgroup;
    }

    std::optional<std::uint64_t> mem_available(std::string_view text) {
        constexpr std::string_view key = "MemAvailable:";
        const std::size_t position = text.find(key);
        if (position == std::string_view::npos ||
            (position != 0 && text[position - 1] != '\n'))
            return std::nullopt;
        std::string_view value = text.substr(position + key.size());
        const std::size_t end = value.find('\n');
        if (end != std::string_view::npos)
            value = value.substr(0, end);
        while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
            value.remove_prefix(1);
        const std::size_t split = value.find_first_of(" \t");
        const auto kib = unsigned_value(value.substr(0, split));
        if (!kib || *kib > std::numeric_limits<std::uint64_t>::max() / 1024)
            return std::nullopt;
        if (split != std::string_view::npos) {
            value.remove_prefix(split);
            while (!value.empty() && (value.front() == ' ' || value.front() == '\t'))
                value.remove_prefix(1);
            if (!value.starts_with("kB"))
                return std::nullopt;
        }
        return *kib * 1024;
    }

    Availability availability(const std::filesystem::path &proc,
                              const std::filesystem::path &cgroup) {
        Availability result;
        if (const auto text = read(proc / "meminfo"))
            result.host = mem_available(*text);

        const auto membership = read(proc / "self/cgroup");
        if (!membership)
            return result;
        const std::filesystem::path relative = unified_path(*membership);
        const auto maximum = read(cgroup / relative / "memory.max");
        const auto current = read(cgroup / relative / "memory.current");
        if (!maximum || !current)
            return result;
        const auto maximum_value = unsigned_value(*maximum);
        const auto current_value = unsigned_value(*current);
        if (maximum_value && current_value)
            result.cgroup = *current_value >= *maximum_value ? 0 : *maximum_value - *current_value;
        return result;
    }
}
