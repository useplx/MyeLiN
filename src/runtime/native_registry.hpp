#pragma once

#include "mln/sdk/native/abi.hpp"
#include "library.hpp"
#if defined(MLN_ENABLE_PINF_PLUGIN)
#include "mln/sdk/native/pinf.hpp"
#include <pinf/runtime.hpp>
#endif

#include <cstdint>
#include <memory>
#include <map>
#include <span>
#include <string>
#include <string_view>
#include <unordered_map>
#include <vector>

namespace Mln::Native {
    class Registry {
        public:
            Registry() = default;
            Registry(const Registry &) = delete;
            Registry &operator=(const Registry &) = delete;
            Registry(Registry &&) noexcept = default;
            Registry &operator=(Registry &&) noexcept = default;
            ~Registry() = default;

            void load(std::string_view path);
            void load_memory(std::string_view name, std::span<const std::uint8_t> bytes);
#if defined(MLN_ENABLE_PINF_PLUGIN)
            void load_pinf(std::span<const std::uint8_t> bytes,
                           std::span<const std::string> trusted);
#endif
            [[nodiscard]] const Sdk::Native::Symbol *resolve(std::string_view module,
                                                             std::string_view symbol) const;
            void invoke(std::string_view module, std::string_view symbol,
                        Sdk::Native::Context *context, Sdk::Native::Call *call) const;

        private:
            void register_provider(Library library, std::string_view origin);

            struct SignatureStorage {
                    std::vector<Sdk::Native::Value::Kind> arguments;
                    std::vector<Sdk::Native::Value::Kind> results;
                    std::vector<uint8_t> argument_flags;
                    std::vector<uint8_t> result_flags;
                    Sdk::Native::Signature signature{};
            };
            std::vector<std::unique_ptr<SignatureStorage>> legacy_signatures_;

#if defined(MLN_ENABLE_PINF_PLUGIN)
            struct PinfModule {
                    std::string artifact;
                    Sdk::Native::Pinf::Module description;
                    std::vector<std::vector<Sdk::Native::Value::Kind>> arguments;
                    std::vector<std::vector<Sdk::Native::Value::Kind>> results;
                    std::vector<Sdk::Native::Signature> signatures;
                    std::vector<Sdk::Native::Symbol> symbols;
            };
            std::unique_ptr<pinf::Package> package_;
            std::map<std::string, std::unique_ptr<PinfModule>, std::less<>> pinf_modules_;
#endif

            std::vector<Library> libraries_;
            std::unordered_map<std::string, Sdk::Native::Symbol> symbols_;
    };
} // namespace Mln::Native
