#pragma once

#include <cstddef>
#include <cstdint>
#include <filesystem>
#include <map>
#include <optional>
#include <string>
#include <string_view>
#include <variant>
#include <vector>

namespace Mln::Configuration {
    enum class Scheduler { Static, Adaptive, Latency, Throughput };
    enum class ParameterMode { Resident, Streamed, Cached };
    enum class VariantLoading { Lazy, Eager };
    enum class ModuleLoading { Lazy, Eager };

    struct ParameterPolicy {
            std::string path;
            ParameterMode mode = ParameterMode::Resident;
    };

    struct Backend {
            using Value = std::variant<bool, std::int64_t, double, std::string>;
            std::string device;
            int ordinal = 0;
            std::optional<std::size_t> threads;
            std::vector<std::uint32_t> cpu_ids;
            std::map<std::string, Value, std::less<>> options;
    };

    struct Runtime {
            struct Profile {
                    std::string output;
                    bool device_timing = false;
            };
            std::optional<std::size_t> memory;
            std::optional<std::size_t> parameter_cache;
            std::optional<std::string> parameter_trace;
            std::optional<ParameterMode> parameter_mode;
            std::vector<ParameterPolicy> parameter_policies;
            std::optional<std::size_t> parameter_prefetch;
            Scheduler scheduler = Scheduler::Static;
            VariantLoading variant_loading = VariantLoading::Lazy;
            ModuleLoading module_loading = ModuleLoading::Lazy;
            std::optional<std::size_t> max_concurrency;
            bool profiling = false;
            std::optional<Profile> profile;
            std::size_t variants = 16;
            std::map<std::string, Backend, std::less<>> backends;
            std::vector<std::string> trusted_native_modules;
    };

    Runtime load(const std::filesystem::path &path);
    std::optional<std::filesystem::path> discover();
} // namespace Mln::Configuration
