#include "native_registry.hpp"
#include "mln/error.hpp"
#include "mln/runtime/errors.hpp"
#if defined(MLN_ENABLE_PINF_PLUGIN)
#include <pinf/format.hpp>
#endif

#include <algorithm>
#include <cstring>
#include <format>
#include <limits>
#include <stdexcept>
#include <utility>

namespace Mln {
    void Native::Registry::load(std::string_view path) {
        register_provider(Library::open(path), path);
    }

    void Native::Registry::load_memory(std::string_view name, std::span<const uint8_t> bytes) {
        register_provider(Library::open(name, bytes), std::format("package:{}", name));
    }

#if defined(MLN_ENABLE_PINF_PLUGIN)
    namespace {
        void pinf_symbol_placeholder(Sdk::Native::Context*, Sdk::Native::Call*) {}
    }

    void Native::Registry::load_pinf(std::span<const uint8_t> bytes,
                                     std::span<const std::string> trusted) {
        std::vector<pinf::Record> records;
        try {
            records = pinf::read(bytes);
        } catch (const std::exception& error) {
            raise(Runtime::Errors::Native::Module::Null, "PINF artifact", error.what());
        }
        std::vector<pinf::Artifact> artifacts;
        for (const auto& record : records) {
            if (record.type != pinf::Section::native && record.type != pinf::Section::wasm)
                continue;
            pinf::Artifact artifact;
            try {
                artifact = pinf::inspect(record.bytes);
            } catch (const std::exception& error) {
                raise(Runtime::Errors::Native::Module::Null, "PINF module", error.what());
            }
            if (artifact.kind != pinf::Kind::native || record.type != pinf::Section::native)
                raise(Runtime::Errors::Native::Module::Abi::Incompatible, "PINF artifact",
                      artifact.id, Sdk::Native::MIN_COMPATIBLE_ABI_VERSION,
                      Sdk::Native::ABI_VERSION, 0);
            artifacts.push_back(std::move(artifact));
        }
        if (artifacts.empty())
            raise(Runtime::Errors::Native::Module::Null, "PINF artifact", "no native modules");
        for (const auto& artifact : artifacts)
            if (std::ranges::find(trusted, artifact.id) == trusted.end())
                raise(Runtime::Errors::Native::Module::Abi::Incompatible, "PINF authorization",
                      artifact.id, 1, 1, 0);

        auto package = std::make_unique<pinf::Package>(bytes, std::span<const pinf::Route>{},
                                                        trusted);
        std::map<std::string, std::unique_ptr<PinfModule>, std::less<>> additions;
        std::unordered_map<std::string, Sdk::Native::Symbol> symbols;
        for (const auto& artifact : artifacts) {
            if (pinf_modules_.contains(artifact.id) || additions.contains(artifact.id))
                raise(Runtime::Errors::Native::Symbol::Conflict, "PINF artifact", artifact.id);
            auto module = std::make_unique<PinfModule>();
            module->artifact = artifact.id;
            const auto encoded = package->call(artifact.id, "describe");
            if (!Sdk::Native::Pinf::decode(encoded, module->description) ||
                module->description.name.empty() || module->description.symbols.empty())
                raise(Runtime::Errors::Native::Module::Null, artifact.id,
                      "invalid MyeLiN module descriptor");
            const auto& description = module->description;
            module->arguments.reserve(description.symbols.size());
            module->results.reserve(description.symbols.size());
            module->signatures.reserve(description.symbols.size());
            module->symbols.reserve(description.symbols.size());
            for (const auto& item : description.symbols) {
                if (item.name.empty() || item.arguments.size() != item.argument_flags.size() ||
                    item.results.size() != item.result_flags.size())
                    raise(Runtime::Errors::Native::Symbol::Signature::Invalid, artifact.id,
                          description.name, item.name);
                std::vector<Sdk::Native::Value::Kind> args, results;
                for (uint8_t kind : item.arguments) {
                    if (kind > static_cast<uint8_t>(Sdk::Native::Value::Kind::f64))
                        raise(Runtime::Errors::Native::Symbol::Signature::Invalid, artifact.id,
                              description.name, item.name);
                    args.push_back(static_cast<Sdk::Native::Value::Kind>(kind));
                }
                for (uint8_t kind : item.results) {
                    if (kind > static_cast<uint8_t>(Sdk::Native::Value::Kind::f64))
                        raise(Runtime::Errors::Native::Symbol::Signature::Invalid, artifact.id,
                              description.name, item.name);
                    results.push_back(static_cast<Sdk::Native::Value::Kind>(kind));
                }
                for (std::size_t index = 0; index < item.argument_flags.size(); ++index) {
                    const uint8_t flags = item.argument_flags[index];
                    if ((flags & ~(Sdk::Native::BUFFER_ARGUMENT |
                                   Sdk::Native::MUTABLE_BUFFER_ARGUMENT)) ||
                        ((flags & Sdk::Native::MUTABLE_BUFFER_ARGUMENT) &&
                         !(flags & Sdk::Native::BUFFER_ARGUMENT)) ||
                        ((flags & Sdk::Native::BUFFER_ARGUMENT) &&
                         args[index] != Sdk::Native::Value::Kind::i32))
                        raise(Runtime::Errors::Native::Symbol::Signature::Invalid, artifact.id,
                              description.name, item.name);
                }
                for (std::size_t index = 0; index < item.result_flags.size(); ++index)
                    if ((item.result_flags[index] & ~Sdk::Native::BUFFER_RESULT) ||
                        ((item.result_flags[index] & Sdk::Native::BUFFER_RESULT) &&
                         results[index] != Sdk::Native::Value::Kind::i32))
                        raise(Runtime::Errors::Native::Symbol::Signature::Invalid, artifact.id,
                              description.name, item.name);
                module->arguments.push_back(std::move(args));
                module->results.push_back(std::move(results));
            }
            for (std::size_t index = 0; index < description.symbols.size(); ++index) {
                const auto& item = description.symbols[index];
                module->signatures.push_back({
                    static_cast<uint32_t>(module->arguments[index].size()),
                    module->arguments[index].data(),
                    static_cast<uint32_t>(module->results[index].size()),
                    module->results[index].data(), item.argument_flags.data(),
                    item.result_flags.data()});
                module->symbols.push_back({item.name.c_str(), 1, pinf_symbol_placeholder,
                                           &module->signatures.back()});
            }
            const std::string logical_name = description.name;
            for (const auto& symbol : module->symbols) {
                std::string key = logical_name + '.' + symbol.name;
                if (symbols_.contains(key) || !symbols.emplace(key, symbol).second)
                    raise(Runtime::Errors::Native::Symbol::Conflict, "PINF artifact", key);
            }
            additions.emplace(artifact.id, std::move(module));
        }
        package_ = std::move(package);
        for (auto& [id, module] : additions) {
            (void)id;
            for (std::size_t index = 0; index < module->symbols.size(); ++index) {
                const std::string key = module->description.name + '.' +
                                        module->description.symbols[index].name;
                symbols_.emplace(key, module->symbols[index]);
            }
        }
        pinf_modules_.merge(additions);
    }
#endif

    void Native::Registry::register_provider(Library library, std::string_view origin) {

        struct PreviousSignature {
                uint32_t argument_count;
                const Sdk::Native::Value::Kind* arguments;
                uint32_t result_count;
                const Sdk::Native::Value::Kind* results;
        };

        using Function = const Mln::Sdk::Native::Module *(*)();
        void *raw = library.symbol("mln_native_module");
        if (!raw) {
            raise(Runtime::Errors::Native::Module::Symbol::Missing, origin, Library::error());
        }

        const Mln::Sdk::Native::Module *module = reinterpret_cast<Function>(raw)();
        if (!module) {
            raise(Runtime::Errors::Native::Module::Null, origin);
        }
        if (module->struct_size < sizeof(Mln::Sdk::Native::Module)) {
            raise(Runtime::Errors::Native::Module::Abi::Incompatible, origin, "<unknown>",
                  Mln::Sdk::Native::MIN_COMPATIBLE_ABI_VERSION,
                  Mln::Sdk::Native::ABI_VERSION, module->abi_version);
        }
        if (!module->name) {
            raise(Runtime::Errors::Native::Module::Name::Null, origin);
        }
        if (module->abi_version < Mln::Sdk::Native::MIN_COMPATIBLE_ABI_VERSION ||
            module->abi_version > Mln::Sdk::Native::ABI_VERSION) {
            std::string name = module->name;
            raise(Runtime::Errors::Native::Module::Abi::Incompatible, origin, name,
                  Mln::Sdk::Native::MIN_COMPATIBLE_ABI_VERSION, Mln::Sdk::Native::ABI_VERSION,
                  module->abi_version);
        }
        if (module->symbol_count > 0 && !module->symbols) {
            std::string name = module->name;
            raise(Runtime::Errors::Native::Symbol::Table::Null, origin, name);
        }

        std::vector<std::string> keys;
        std::vector<Sdk::Native::Symbol> normalized(module->symbol_count);
        std::vector<std::unique_ptr<SignatureStorage>> legacy;
        keys.reserve(module->symbol_count);
        for (uint32_t i = 0; i < module->symbol_count; i++) {
            const Mln::Sdk::Native::Symbol &symbol = module->symbols[i];
            if (!symbol.name || !symbol.function) {
                std::string name = module->name;
                raise(Runtime::Errors::Native::Symbol::Invalid, origin, name, i);
            }
            normalized[i] = symbol;
            if (symbol.signature) {
                if (module->abi_version < 7) {
                    PreviousSignature previous{};
                    std::memcpy(&previous, symbol.signature, sizeof(previous));
                    if ((previous.argument_count && !previous.arguments) ||
                        (previous.result_count && !previous.results)) {
                        raise(Runtime::Errors::Native::Symbol::Signature::Invalid, origin,
                              module->name, symbol.name);
                    }
                    auto storage = std::make_unique<SignatureStorage>();
                    if (previous.argument_count)
                        storage->arguments.assign(previous.arguments,
                            previous.arguments + previous.argument_count);
                    if (previous.result_count)
                        storage->results.assign(previous.results,
                            previous.results + previous.result_count);
                    storage->argument_flags.resize(storage->arguments.size());
                    storage->result_flags.resize(storage->results.size());
                    storage->signature = {
                        static_cast<uint32_t>(storage->arguments.size()),
                        storage->arguments.data(), static_cast<uint32_t>(storage->results.size()),
                        storage->results.data(), storage->argument_flags.data(),
                        storage->result_flags.data()};
                    normalized[i].signature = &storage->signature;
                    legacy.push_back(std::move(storage));
                } else if ((symbol.signature->argument_count > 0 && !symbol.signature->arguments) ||
                           (symbol.signature->result_count > 0 && !symbol.signature->results) ||
                           (symbol.signature->argument_count > 0 && !symbol.signature->argument_flags) ||
                           (symbol.signature->result_count > 0 && !symbol.signature->result_flags)) {
                    raise(Runtime::Errors::Native::Symbol::Signature::Invalid, origin,
                          module->name, symbol.name);
                }
            }
            std::string key(module->name);
            key += '.';
            key.append(symbol.name);
            if (symbols_.contains(key) || std::find(keys.begin(), keys.end(), key) != keys.end()) {
                raise(Runtime::Errors::Native::Symbol::Conflict, origin, key);
            }
            keys.push_back(std::move(key));
        }

        for (uint32_t i = 0; i < module->symbol_count; ++i)
            symbols_.emplace(keys[i], normalized[i]);

        for (auto& signature : legacy) legacy_signatures_.push_back(std::move(signature));
        libraries_.push_back(std::move(library));
    }

    const Mln::Sdk::Native::Symbol *Native::Registry::resolve(std::string_view module,
                                                              std::string_view symbol) const {
        std::string key(module);
        key += '.';
        key.append(symbol);
        const auto it = symbols_.find(key);
        return it != symbols_.end() ? &it->second : nullptr;
    }

    void Native::Registry::invoke(std::string_view module, std::string_view symbol,
                                  Sdk::Native::Context *context,
                                  Sdk::Native::Call *call) const {
        if (!context || !call || (call->argc && !call->args) ||
            (call->resultc && !call->results))
            throw std::invalid_argument("invalid MyeLiN native call frame");
#if defined(MLN_ENABLE_PINF_PLUGIN)
        const auto mapped = std::ranges::find_if(pinf_modules_, [&](const auto& item) {
            return item.second->description.name == module;
        });
        if (mapped != pinf_modules_.end()) {
            const auto* descriptor = resolve(module, symbol);
            if (!descriptor || !descriptor->signature)
                throw std::runtime_error("PINF export is missing: " + std::string(module) +
                                         "." + std::string(symbol));
            const auto& signature = *descriptor->signature;
            if (call->argc != signature.argument_count || call->resultc != signature.result_count)
                throw std::runtime_error("PINF call arity mismatch for " + std::string(module) +
                    "." + std::string(symbol) + ": expected " +
                    std::to_string(signature.argument_count) + "/" +
                    std::to_string(signature.result_count) + ", received " +
                    std::to_string(call->argc) + "/" + std::to_string(call->resultc));
            Sdk::Native::Pinf::Invocation request;
            request.symbol = symbol;
            request.arguments.assign(call->args, call->args + call->argc);
            for (uint32_t index = 0; index < call->argc; ++index) {
                const uint8_t flags = signature.argument_flags[index];
                if (!(flags & Sdk::Native::BUFFER_ARGUMENT)) continue;
                const uint32_t id = static_cast<uint32_t>(call->args[index]);
                const uint32_t size = context->buffer.length(context->user_data, id);
                Sdk::Native::Pinf::Buffer buffer;
                buffer.id = id;
                buffer.mutable_access = (flags & Sdk::Native::MUTABLE_BUFFER_ARGUMENT) != 0;
                buffer.bytes.resize(size);
                if (size)
                    context->buffer.read(context->user_data, id, 0, buffer.bytes.data(), size);
                request.buffers.push_back(std::move(buffer));
            }
            const auto wire = pinf::wire::encode(request);
            const auto response_bytes = package_->call(mapped->second->artifact, "invoke", wire);
            Sdk::Native::Pinf::Result response;
            if (!Sdk::Native::Pinf::decode(response_bytes, response))
                throw std::runtime_error("PINF returned an invalid MyeLiN response");
            if (!response.error.empty()) throw std::runtime_error(response.error);
            if (response.values.size() != call->resultc)
                throw std::runtime_error("PINF returned an unexpected result count");
            for (const auto& buffer : response.buffers) {
                const bool mutable_input = std::ranges::any_of(request.buffers,
                    [&](const auto& input) { return input.id == buffer.id && input.mutable_access; });
                if (mutable_input) {
                    if (buffer.bytes.size() > std::numeric_limits<uint32_t>::max())
                        throw std::length_error("PINF mutable buffer exceeds MyeLiN ABI limit");
                    const uint32_t old_size = context->buffer.length(context->user_data, buffer.id);
                    if (old_size != buffer.bytes.size())
                        throw std::runtime_error("PINF mutable buffers cannot change allocation size");
                    if (!buffer.bytes.empty())
                        context->buffer.write(context->user_data, buffer.id, 0,
                                              buffer.bytes.data(),
                                              static_cast<uint32_t>(buffer.bytes.size()));
                }
            }
            for (uint32_t index = 0; index < call->resultc; ++index) {
                call->results[index] = response.values[index];
                if (!(signature.result_flags[index] & Sdk::Native::BUFFER_RESULT)) continue;
                const uint32_t source_id = static_cast<uint32_t>(response.values[index]);
                const auto output = std::ranges::find(response.buffers, source_id,
                                                       &Sdk::Native::Pinf::Buffer::id);
                if (output == response.buffers.end() ||
                    output->bytes.size() > std::numeric_limits<uint32_t>::max())
                    throw std::runtime_error("PINF omitted a returned result buffer");
                const uint32_t id = context->buffer.allocate(
                    context->user_data, static_cast<uint32_t>(output->bytes.size()));
                if (!output->bytes.empty())
                    context->buffer.write(context->user_data, id, 0, output->bytes.data(),
                                          static_cast<uint32_t>(output->bytes.size()));
                call->results[index] = id;
            }
            return;
        }
#endif
        const auto* resolved = resolve(module, symbol);
        if (!resolved || !resolved->function)
            throw std::runtime_error("native export is missing: " + std::string(module) + "." +
                                     std::string(symbol));
        resolved->function(context, call);
    }
} // namespace Mln
