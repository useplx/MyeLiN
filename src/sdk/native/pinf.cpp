#include <mln/sdk/native/pinf.hpp>

#include <algorithm>
#include <cstring>
#include <limits>
#include <map>
#include <stdexcept>
#include <unordered_map>

namespace Mln::Sdk::Native::Pinf {
    namespace {
        struct Buffers {
                std::unordered_map<uint32_t, std::vector<uint8_t>> values;
                std::unordered_map<uint32_t, bool> mutable_ids;
                uint32_t next = 0x80000000u;

                uint32_t allocate(uint32_t size) {
                    if (next == std::numeric_limits<uint32_t>::max())
                        throw std::length_error("PINF buffer identifier space exhausted");
                    const uint32_t id = next++;
                    values[id].resize(size);
                    mutable_ids[id] = true;
                    return id;
                }

                std::vector<uint8_t>& at(uint32_t id) {
                    const auto found = values.find(id);
                    if (found == values.end())
                        throw std::out_of_range("PINF plugin used an unknown buffer");
                    return found->second;
                }

                bool writable(uint32_t id) const {
                    const auto found = mutable_ids.find(id);
                    return found != mutable_ids.end() && found->second;
                }
        };

        uint32_t allocate(void* state, uint32_t size) {
            return static_cast<Buffers*>(state)->allocate(size);
        }

        void release(void* state, uint32_t id) {
            auto& values = static_cast<Buffers*>(state)->values;
            if (id >= 0x80000000u) values.erase(id);
        }

        uint32_t length(void* state, uint32_t id) {
            const auto& bytes = static_cast<Buffers*>(state)->at(id);
            if (bytes.size() > std::numeric_limits<uint32_t>::max())
                throw std::length_error("PINF plugin buffer exceeds the MyeLiN ABI limit");
            return static_cast<uint32_t>(bytes.size());
        }

        void read(void* state, uint32_t id, uint32_t offset, void* destination, uint32_t size) {
            const auto& bytes = static_cast<Buffers*>(state)->at(id);
            if (offset > bytes.size() || size > bytes.size() - offset)
                throw std::out_of_range("PINF plugin buffer read is out of bounds");
            if (size) std::memcpy(destination, bytes.data() + offset, size);
        }

        void write(void* state, uint32_t id, uint32_t offset, const void* source, uint32_t size) {
            auto& bytes = static_cast<Buffers*>(state)->at(id);
            if (!static_cast<Buffers*>(state)->writable(id) ||
                offset > bytes.size() || size > bytes.size() - offset)
                throw std::out_of_range("PINF plugin buffer write is out of bounds");
            if (size) std::memcpy(bytes.data() + offset, source, size);
        }

        const void* data(void* state, uint32_t id) {
            return static_cast<Buffers*>(state)->at(id).data();
        }

        const ::Mln::Sdk::Native::Module* module() {
            const ::Mln::Sdk::Native::Module* value = mln_native_module();
            if (!value)
                throw std::runtime_error("MyeLiN native module table is null in PINF plugin");
            if (!value->name || (value->symbol_count && !value->symbols) ||
                value->abi_version < MIN_COMPATIBLE_ABI_VERSION ||
                value->abi_version > ABI_VERSION ||
                value->struct_size < sizeof(::Mln::Sdk::Native::Module))
                throw std::runtime_error("invalid MyeLiN native module table in PINF plugin " +
                    std::string(value->name ? value->name : "<unnamed>") + " (abi=" +
                    std::to_string(value->abi_version) + ", size=" +
                    std::to_string(value->struct_size) + ", expected=" +
                    std::to_string(sizeof(::Mln::Sdk::Native::Module)) + ")");
            return value;
        }

        const ::Mln::Sdk::Native::Symbol* find_symbol(
            const ::Mln::Sdk::Native::Module& value, std::string_view name) {
            for (uint32_t i = 0; i < value.symbol_count; ++i)
                if (value.symbols[i].name && value.symbols[i].name == name)
                    return &value.symbols[i];
            return nullptr;
        }

        std::vector<uint8_t> flags(const uint8_t* source, uint32_t count) {
            if (count && !source)
                throw std::runtime_error("missing native buffer flags in PINF plugin");
            return count ? std::vector<uint8_t>(source, source + count)
                         : std::vector<uint8_t>{};
        }

        template<class T>
        std::vector<T> copy(const T* source, uint32_t count) {
            if (count && !source)
                throw std::runtime_error("missing native signature in PINF plugin");
            return count ? std::vector<T>(source, source + count) : std::vector<T>{};
        }
    }

    std::vector<uint8_t> invoke(const Invocation& request) {
        const auto* provider = module();
        const auto* symbol = find_symbol(*provider, request.symbol);
        if (!symbol || !symbol->function || !symbol->signature)
            throw std::runtime_error("PINF plugin export is missing: " + request.symbol);
        const Signature& signature = *symbol->signature;
        if (request.arguments.size() != signature.argument_count)
            throw std::runtime_error("PINF plugin argument count mismatch for " + request.symbol +
                ": expected " + std::to_string(signature.argument_count) + ", received " +
                std::to_string(request.arguments.size()));
        auto argument_flags = flags(signature.argument_flags, signature.argument_count);
        auto result_flags = flags(signature.result_flags, signature.result_count);
        std::vector<uint64_t> arguments = request.arguments;
        std::vector<uint64_t> results(signature.result_count);
        Buffers buffers;
        for (const Buffer& input : request.buffers) {
            auto [found, inserted] = buffers.values.emplace(input.id, input.bytes);
            if (!inserted && found->second != input.bytes)
                throw std::runtime_error("conflicting duplicate buffer in PINF invocation");
            buffers.mutable_ids[input.id] = buffers.mutable_ids[input.id] || input.mutable_access;
        }
        for (std::size_t index = 0; index < arguments.size(); ++index) {
            if (argument_flags[index] & BUFFER_ARGUMENT) {
                const auto id = static_cast<uint32_t>(arguments[index]);
                if (!buffers.values.contains(id))
                    throw std::runtime_error("PINF invocation is missing an input buffer");
                if (argument_flags[index] & MUTABLE_BUFFER_ARGUMENT)
                    buffers.mutable_ids[id] = true;
            }
        }

        Context context{&buffers,
                        {allocate, release, length, read, write, data}};
        Call call{arguments.data(), static_cast<uint32_t>(arguments.size()), results.data(),
                  static_cast<uint32_t>(results.size())};
        symbol->function(&context, &call);

        Result response;
        response.values = std::move(results);
        std::unordered_map<uint32_t, bool> collect;
        for (std::size_t index = 0; index < argument_flags.size(); ++index)
            if (argument_flags[index] & MUTABLE_BUFFER_ARGUMENT)
                collect.insert_or_assign(static_cast<uint32_t>(arguments[index]), true);
        for (std::size_t index = 0; index < result_flags.size(); ++index)
            if (result_flags[index] & BUFFER_RESULT)
                collect.insert_or_assign(static_cast<uint32_t>(response.values[index]), true);
        response.buffers.reserve(collect.size());
        for (const auto& [id, unused] : collect) {
            (void)unused;
                response.buffers.push_back({id, buffers.writable(id), buffers.at(id)});
        }
        return encode(response);
    }

    std::vector<uint8_t> describe() {
        const auto* provider = module();
        Module description;
        description.name = provider->name;
        description.symbols.reserve(provider->symbol_count);
        for (uint32_t index = 0; index < provider->symbol_count; ++index) {
            const auto& source = provider->symbols[index];
            if (!source.name || !source.function || !source.signature)
                throw std::runtime_error("invalid native export in PINF plugin");
            Symbol target;
            target.name = source.name;
            const auto argument_kinds = copy(source.signature->arguments,
                                             source.signature->argument_count);
            const auto result_kinds = copy(source.signature->results,
                                           source.signature->result_count);
            target.arguments.reserve(argument_kinds.size());
            for (const auto kind : argument_kinds)
                target.arguments.push_back(static_cast<uint8_t>(kind));
            target.results.reserve(result_kinds.size());
            for (const auto kind : result_kinds)
                target.results.push_back(static_cast<uint8_t>(kind));
            target.argument_flags = flags(source.signature->argument_flags,
                                          source.signature->argument_count);
            target.result_flags = flags(source.signature->result_flags,
                                        source.signature->result_count);
            description.symbols.push_back(std::move(target));
        }
        return encode(description);
    }
}
