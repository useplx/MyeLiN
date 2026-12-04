#include "configuration.hpp"

#include "mln/error.hpp"
#include "mln/runtime/errors.hpp"
#include "iree/task/topology.h"

#include <toml++/toml.hpp>

#include <algorithm>
#include <array>
#include <charconv>
#include <limits>
#include <set>
#include <system_error>
#include <type_traits>

namespace Mln::Configuration {
    namespace {
        using Keys = std::set<std::string, std::less<>>;

        struct Registration {
                std::string_view name;
                Keys keys;
                bool threads = false;
                bool cpu_ids = false;
        };

        const std::array registrations{
            Registration{"local", {"device", "ordinal", "threads", "cpu_ids"}, true, true},
            Registration{"cuda", {"device", "ordinal"}},
            Registration{"vulkan", {"device", "ordinal"}},
            Registration{"hip", {"device", "ordinal"}},
            Registration{"metal", {"device", "ordinal"}},
        };

        const toml::table *optional_table(const toml::table &parent, std::string_view key,
                                          std::string_view location) {
            const toml::node *node = parent.get(key);
            if (!node)
                return nullptr;
            const toml::table *table = node->as_table();
            if (!table)
                raise(Mln::Runtime::Errors::Configuration::Type::Invalid, location);
            return table;
        }

        template <typename T>
        std::optional<T> optional_value(const toml::table &table, std::string_view key,
                                        std::string_view location) {
            const toml::node *node = table.get(key);
            if (!node)
                return std::nullopt;
            const auto value = node->value<T>();
            if (!value)
                raise(Mln::Runtime::Errors::Configuration::Type::Invalid, location);
            return *value;
        }

        Backend::Value backend_value(const toml::node &node, std::string_view location) {
            if (const auto value = node.value<bool>())
                return *value;
            if (const auto value = node.value<std::int64_t>())
                return *value;
            if (const auto value = node.value<double>())
                return *value;
            if (const auto value = node.value<std::string>())
                return *value;
            raise(Mln::Runtime::Errors::Configuration::Type::Invalid, location);
        }

        std::size_t memory(std::string_view input) {
            if (input.empty())
                raise(Mln::Runtime::Errors::Configuration::Memory::Invalid, input);
            std::size_t split = 0;
            while (split < input.size() && input[split] >= '0' && input[split] <= '9')
                ++split;
            std::uint64_t value = 0;
            const auto parsed = std::from_chars(input.data(), input.data() + split, value);
            if (parsed.ec != std::errc{} || parsed.ptr != input.data() + split)
                raise(Mln::Runtime::Errors::Configuration::Memory::Invalid, input);
            const std::string_view suffix = input.substr(split);
            std::uint64_t multiplier = 1;
            if (suffix == "KiB")
                multiplier = 1024ULL;
            else if (suffix == "MiB")
                multiplier = 1024ULL * 1024ULL;
            else if (suffix == "GiB")
                multiplier = 1024ULL * 1024ULL * 1024ULL;
            else if (!suffix.empty() && suffix != "B")
                raise(Mln::Runtime::Errors::Configuration::Memory::Invalid, input);
            if (value > std::numeric_limits<std::size_t>::max() / multiplier)
                raise(Mln::Runtime::Errors::Configuration::Memory::Invalid, input);
            return static_cast<std::size_t>(value * multiplier);
        }

        Scheduler scheduler(std::string_view value) {
            if (value == "static")
                return Scheduler::Static;
            if (value == "adaptive")
                return Scheduler::Adaptive;
            if (value == "latency")
                return Scheduler::Latency;
            if (value == "throughput")
                return Scheduler::Throughput;
            raise(Mln::Runtime::Errors::Configuration::Scheduler::Invalid, value);
        }

        VariantLoading variant_loading(std::string_view value) {
            if (value == "lazy")
                return VariantLoading::Lazy;
            if (value == "eager")
                return VariantLoading::Eager;
            raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                  "runtime.variant_loading");
        }

        ModuleLoading module_loading(std::string_view value) {
            if (value == "lazy")
                return ModuleLoading::Lazy;
            if (value == "eager")
                return ModuleLoading::Eager;
            raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                  "runtime.module_loading");
        }

        ParameterMode parameter_mode(std::string_view value, std::string_view location) {
            if (value == "resident")
                return ParameterMode::Resident;
            if (value == "streamed")
                return ParameterMode::Streamed;
            if (value == "cached")
                return ParameterMode::Cached;
            raise(Mln::Runtime::Errors::Configuration::Type::Invalid, location);
        }

        bool valid_parameter_path(std::string_view path) {
            std::size_t offset = 0;
            while (offset <= path.size()) {
                const std::size_t end = path.find('.', offset);
                const std::string_view component = path.substr(
                    offset, (end == std::string_view::npos ? path.size() : end) - offset);
                if (component.empty() ||
                    (component.find('*') != std::string_view::npos && component != "*"))
                    return false;
                if (end == std::string_view::npos)
                    return true;
                offset = end + 1;
            }
            return false;
        }

        void validate_keys(const toml::table &table, const Keys &keys,
                           std::string_view location) {
            for (const auto &[key, value] : table) {
                (void)value;
                if (!keys.contains(std::string(key.str())))
                    raise(Mln::Runtime::Errors::Configuration::Key::Unknown, key.str(), location);
            }
        }
    } // namespace

    std::optional<std::filesystem::path> discover() {
        const std::filesystem::path candidate = std::filesystem::current_path() / "myelin.toml";
        std::error_code error;
        if (std::filesystem::is_regular_file(candidate, error) && !error)
            return candidate;
        return std::nullopt;
    }

    Runtime load(const std::filesystem::path &path) {
        toml::table document;
        try {
            document = toml::parse_file(path.string());
        } catch (const toml::parse_error &error) {
            raise(Mln::Runtime::Errors::Configuration::Parse::Failed, path.string(),
                  error.description());
        }

        validate_keys(document, {"runtime", "backend"}, "root");
        Runtime result;
        if (const toml::table *runtime = optional_table(document, "runtime", "runtime")) {
            validate_keys(*runtime,
                          {"memory", "parameter_cache", "parameter_trace",
                           "parameter_prefetch", "parameter_mode", "parameter_policies",
                           "scheduler", "variant_loading", "module_loading", "profiling",
                           "max_concurrency", "variants", "profile", "native"},
                          "runtime");
            if (const toml::table* native = optional_table(*runtime, "native", "runtime.native")) {
                validate_keys(*native, {"trusted"}, "runtime.native");
                if (const toml::array* trusted = native->get_as<toml::array>("trusted")) {
                    std::set<std::string, std::less<>> seen;
                    for (const toml::node& item : *trusted) {
                        const auto id = item.value<std::string>();
                        if (!id || id->empty() || id->find_first_of("\t\r\n") != std::string::npos ||
                            !seen.insert(*id).second)
                            raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                                  "runtime.native.trusted");
                        result.trusted_native_modules.push_back(*id);
                    }
                } else if (native->get("trusted")) {
                    raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                          "runtime.native.trusted");
                }
            }
            if (const auto value = optional_value<std::string>(*runtime, "memory", "runtime.memory"))
                result.memory = memory(*value);
            if (const auto value = optional_value<std::string>(*runtime, "parameter_cache",
                                                               "runtime.parameter_cache"))
                result.parameter_cache = memory(*value);
            if (const auto value = optional_value<std::string>(*runtime, "parameter_trace",
                                                               "runtime.parameter_trace")) {
                if (value->empty())
                    raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                          "runtime.parameter_trace");
                result.parameter_trace = *value;
            }
            if (const auto value = optional_value<std::string>(*runtime, "parameter_mode",
                                                               "runtime.parameter_mode"))
                result.parameter_mode = parameter_mode(*value, "runtime.parameter_mode");
            if (const toml::array *policies = runtime->get_as<toml::array>("parameter_policies")) {
                for (const toml::node &node : *policies) {
                    const toml::table *policy = node.as_table();
                    if (!policy)
                        raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                              "runtime.parameter_policies");
                    validate_keys(*policy, {"path", "mode"}, "runtime.parameter_policies");
                    const std::string policy_path = optional_value<std::string>(
                        *policy, "path", "runtime.parameter_policies.path").value_or("");
                    const std::string mode = optional_value<std::string>(
                        *policy, "mode", "runtime.parameter_policies.mode").value_or("");
                    if (!valid_parameter_path(policy_path) || mode.empty())
                        raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                              "runtime.parameter_policies");
                    result.parameter_policies.push_back(
                        {policy_path, parameter_mode(mode, "runtime.parameter_policies.mode")});
                }
            } else if (runtime->get("parameter_policies")) {
                raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                      "runtime.parameter_policies");
            }
            if (const auto value = optional_value<std::int64_t>(
                    *runtime, "parameter_prefetch", "runtime.parameter_prefetch")) {
                if (*value < 0 || static_cast<std::uint64_t>(*value) > 1024)
                    raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                          "runtime.parameter_prefetch");
                result.parameter_prefetch = static_cast<std::size_t>(*value);
            }
            if (const auto value = optional_value<std::string>(*runtime, "scheduler",
                                                               "runtime.scheduler"))
                result.scheduler = scheduler(*value);
            if (const auto value = optional_value<std::string>(*runtime, "variant_loading",
                                                               "runtime.variant_loading"))
                result.variant_loading = variant_loading(*value);
            if (const auto value = optional_value<std::string>(*runtime, "module_loading",
                                                               "runtime.module_loading"))
                result.module_loading = module_loading(*value);
            if (const auto value = optional_value<std::int64_t>(
                    *runtime, "max_concurrency", "runtime.max_concurrency")) {
                if (*value <= 0 || static_cast<std::uint64_t>(*value) >
                                       std::numeric_limits<std::size_t>::max())
                    raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                          "runtime.max_concurrency");
                result.max_concurrency = static_cast<std::size_t>(*value);
            }
            if (const auto value = optional_value<bool>(*runtime, "profiling",
                                                        "runtime.profiling"))
                result.profiling = *value;
            if (const auto value = optional_value<std::int64_t>(*runtime, "variants",
                                                                "runtime.variants")) {
                if (*value <= 0 || static_cast<std::uint64_t>(*value) >
                                       std::numeric_limits<std::size_t>::max())
                    raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                          "runtime.variants");
                result.variants = static_cast<std::size_t>(*value);
            }
            if (const toml::table *profile = optional_table(*runtime, "profile", "runtime.profile")) {
                validate_keys(*profile, {"output", "device_timing"}, "runtime.profile");
                Configuration::Runtime::Profile value;
                value.output = optional_value<std::string>(*profile, "output",
                                                           "runtime.profile.output")
                                   .value_or("");
                if (value.output.empty())
                    raise(Mln::Runtime::Errors::Configuration::Type::Invalid,
                          "runtime.profile.output");
                value.device_timing = optional_value<bool>(*profile, "device_timing",
                                                            "runtime.profile.device_timing")
                                          .value_or(false);
                result.profile = std::move(value);
            }
            const bool cached_default =
                result.parameter_mode == ParameterMode::Cached;
            const bool cached_policy = std::ranges::any_of(
                result.parameter_policies, [](const ParameterPolicy &policy) {
                    return policy.mode == ParameterMode::Cached;
                });
            if ((cached_default || cached_policy) && !result.parameter_cache)
                raise(Mln::Runtime::Errors::ParameterCache::Required);
        }

        if (const toml::table *backends = optional_table(document, "backend", "backend")) {
            for (const auto &[name, node] : *backends) {
                const toml::table *table = node.as_table();
                if (!table)
                    raise(Mln::Runtime::Errors::Configuration::Backend::Invalid, name.str());
                const Registration *registered = nullptr;
                for (const Registration &candidate : registrations)
                    if (candidate.name == name.str()) {
                        registered = &candidate;
                        break;
                    }
                const std::string location = std::string("backend.") + std::string(name.str());
                if (registered)
                    validate_keys(*table, registered->keys, location);
                Backend backend;
                backend.device = optional_value<std::string>(*table, "device", location + ".device")
                                     .value_or(std::string(name.str()));
                const std::int64_t ordinal =
                    optional_value<std::int64_t>(*table, "ordinal", location + ".ordinal")
                        .value_or(0);
                if (ordinal < 0 || ordinal > std::numeric_limits<int>::max())
                    raise(Mln::Runtime::Errors::Configuration::Backend::Ordinal::Invalid,
                          name.str());
                backend.ordinal = static_cast<int>(ordinal);
                if (const auto threads =
                        optional_value<std::int64_t>(*table, "threads", location + ".threads")) {
                    if (!registered || !registered->threads || *threads <= 0 ||
                        static_cast<std::uint64_t>(*threads) >
                            std::numeric_limits<std::size_t>::max())
                        raise(Mln::Runtime::Errors::Configuration::Backend::Threads::Invalid,
                              name.str());
                    backend.threads = static_cast<std::size_t>(*threads);
                }
                if (const toml::node *cpu_ids_node = table->get("cpu_ids")) {
                    const toml::array *cpu_ids = cpu_ids_node->as_array();
                    if (!registered || !registered->cpu_ids || !cpu_ids || cpu_ids->empty() ||
                        cpu_ids->size() > IREE_TASK_TOPOLOGY_MAX_GROUP_COUNT || backend.threads)
                        raise(Mln::Runtime::Errors::Configuration::Backend::CpuIds::Invalid,
                              name.str());
                    std::set<std::uint32_t> unique_cpu_ids;
                    for (const toml::node &cpu_id_node : *cpu_ids) {
                        const auto cpu_id = cpu_id_node.value<std::int64_t>();
                        if (!cpu_id || *cpu_id < 0 ||
                            static_cast<std::uint64_t>(*cpu_id) >
                                std::numeric_limits<std::uint32_t>::max() ||
                            !unique_cpu_ids.insert(static_cast<std::uint32_t>(*cpu_id)).second)
                            raise(Mln::Runtime::Errors::Configuration::Backend::CpuIds::Invalid,
                                  name.str());
                        backend.cpu_ids.push_back(static_cast<std::uint32_t>(*cpu_id));
                    }
                }
                if (!registered) {
                    for (const auto &[key, value] : *table) {
                        const std::string option(key.str());
                        if (option == "device" || option == "ordinal")
                            continue;
                        backend.options.emplace(
                            option, backend_value(value, location + "." + option));
                    }
                }
                result.backends.emplace(name.str(), std::move(backend));
            }
        }
        return result;
    }
} // namespace Mln::Configuration
