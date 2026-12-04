#pragma once

#include "mln/sdk/native/abi.hpp"
#include "mln/sdk/native/serialization.hpp"

#include <pinf/metadata.hpp>
#include <pinf/methods.hpp>
#include <pinf/native.hpp>

#include <algorithm>
#include <cstring>
#include <map>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

namespace Mln::Sdk::Native::Pinf {
    struct Buffer {
            uint32_t id{};
            bool mutable_access{};
            std::vector<uint8_t> bytes;
    };

    struct Invocation {
            std::string symbol;
            std::vector<uint64_t> arguments;
            std::vector<Buffer> buffers;
    };

    struct Result {
            std::vector<uint64_t> values;
            std::vector<Buffer> buffers;
            std::string error;
    };

    struct Symbol {
            std::string name;
            std::vector<uint8_t> arguments;
            std::vector<uint8_t> results;
            std::vector<uint8_t> argument_flags;
            std::vector<uint8_t> result_flags;
    };

    struct Module {
            std::string name;
            std::vector<Symbol> symbols;
    };

    template<class T>
    std::vector<uint8_t> encode(const T& value) {
        Return<void>::Writer writer;
        writer.write(value);
        std::vector<uint8_t> bytes(writer.size());
        std::transform(writer.bytes().begin(), writer.bytes().end(), bytes.begin(),
                       [](std::byte byte) { return std::to_integer<uint8_t>(byte); });
        return bytes;
    }

    template<class T>
    bool decode(std::span<const uint8_t> bytes, T& value) {
        try {
            Argument<void>::Reader reader(std::as_bytes(bytes));
            T result = reader.template read<T>();
            if (!reader.empty()) return false;
            value = std::move(result);
            return true;
        } catch (...) {
            return false;
        }
    }

    std::vector<uint8_t> invoke(const Invocation& call);
    std::vector<uint8_t> describe();

}

template<>
struct Mln::Sdk::Native::Return<Mln::Sdk::Native::Pinf::Buffer> {
    static void write(Return<void>::Writer& writer,
                      const Mln::Sdk::Native::Pinf::Buffer& value) {
        writer.write_field(value.id);
        writer.write_field(static_cast<uint8_t>(value.mutable_access));
        writer.write_field(value.bytes);
    }
};

template<>
struct Mln::Sdk::Native::Argument<Mln::Sdk::Native::Pinf::Buffer> {
    static Mln::Sdk::Native::Pinf::Buffer read(Argument<void>::Reader& reader) {
        return {reader.read_field<uint32_t>(), reader.read_field<uint8_t>() != 0,
                reader.read_field<std::vector<uint8_t>>()};
    }
};

template<>
struct Mln::Sdk::Native::Return<Mln::Sdk::Native::Pinf::Invocation> {
    static void write(Return<void>::Writer& writer,
                      const Mln::Sdk::Native::Pinf::Invocation& value) {
        writer.write_field(value.symbol);
        writer.write_field(value.arguments);
        writer.write_field(value.buffers);
    }
};

template<>
struct Mln::Sdk::Native::Argument<Mln::Sdk::Native::Pinf::Invocation> {
    static Mln::Sdk::Native::Pinf::Invocation read(Argument<void>::Reader& reader) {
        return {reader.read_field<std::string>(),
                reader.read_field<std::vector<uint64_t>>(),
                reader.read_field<std::vector<Mln::Sdk::Native::Pinf::Buffer>>()};
    }
};

template<>
struct Mln::Sdk::Native::Return<Mln::Sdk::Native::Pinf::Result> {
    static void write(Return<void>::Writer& writer,
                      const Mln::Sdk::Native::Pinf::Result& value) {
        writer.write_field(value.values);
        writer.write_field(value.buffers);
        writer.write_field(value.error);
    }
};

template<>
struct Mln::Sdk::Native::Argument<Mln::Sdk::Native::Pinf::Result> {
    static Mln::Sdk::Native::Pinf::Result read(Argument<void>::Reader& reader) {
        return {reader.read_field<std::vector<uint64_t>>(),
                reader.read_field<std::vector<Mln::Sdk::Native::Pinf::Buffer>>(),
                reader.read_field<std::string>()};
    }
};

template<>
struct Mln::Sdk::Native::Return<Mln::Sdk::Native::Pinf::Symbol> {
    static void write(Return<void>::Writer& writer,
                      const Mln::Sdk::Native::Pinf::Symbol& value) {
        writer.write_field(value.name);
        writer.write_field(value.arguments);
        writer.write_field(value.results);
        writer.write_field(value.argument_flags);
        writer.write_field(value.result_flags);
    }
};

template<>
struct Mln::Sdk::Native::Argument<Mln::Sdk::Native::Pinf::Symbol> {
    static Mln::Sdk::Native::Pinf::Symbol read(Argument<void>::Reader& reader) {
        return {reader.read_field<std::string>(),
                reader.read_field<std::vector<uint8_t>>(),
                reader.read_field<std::vector<uint8_t>>(),
                reader.read_field<std::vector<uint8_t>>(),
                reader.read_field<std::vector<uint8_t>>()};
    }
};

template<>
struct Mln::Sdk::Native::Return<Mln::Sdk::Native::Pinf::Module> {
    static void write(Return<void>::Writer& writer,
                      const Mln::Sdk::Native::Pinf::Module& value) {
        writer.write_field(value.name);
        writer.write_field(value.symbols);
    }
};

template<>
struct Mln::Sdk::Native::Argument<Mln::Sdk::Native::Pinf::Module> {
    static Mln::Sdk::Native::Pinf::Module read(Argument<void>::Reader& reader) {
        return {reader.read_field<std::string>(),
                reader.read_field<std::vector<Mln::Sdk::Native::Pinf::Symbol>>()};
    }
};

#define MLN_NATIVE_PINF_CODEC(Type) \
    template<> struct pinf::wire::Codec<Type> { \
        static std::vector<uint8_t> encode(const Type& value) { \
            return Mln::Sdk::Native::Pinf::encode(value); \
        } \
        static bool decode(std::span<const uint8_t> bytes, Type& value) { \
            return Mln::Sdk::Native::Pinf::decode(bytes, value); \
        } \
    }
MLN_NATIVE_PINF_CODEC(Mln::Sdk::Native::Pinf::Invocation);
MLN_NATIVE_PINF_CODEC(Mln::Sdk::Native::Pinf::Result);
MLN_NATIVE_PINF_CODEC(Mln::Sdk::Native::Pinf::Module);
#undef MLN_NATIVE_PINF_CODEC

#define MLN_NATIVE_PINF_METHODS(method) \
    method(invoke, bytes, bytes) method(describe, bytes)
PINF_INTERFACE(MlnNativePlugin, "org.useplx.myelin.native/1", MLN_NATIVE_PINF_METHODS);
#undef MLN_NATIVE_PINF_METHODS

namespace Mln::Sdk::Native::Pinf {
    class Bridge final : public ::MlnNativePlugin {
    public:
        std::vector<uint8_t> invoke(std::vector<uint8_t> bytes) override {
            Invocation request;
            Result result;
            if (!decode(bytes, request)) {
                result.error = "invalid PLeX native invocation";
            } else {
                try {
                    const auto response = Pinf::invoke(request);
                    if (!decode(response, result))
                        result.error = "invalid PLeX native result";
                } catch (const std::exception& error) {
                    result.error = error.what();
                } catch (...) {
                    result.error = "unknown PLeX native provider error";
                }
            }
            return encode(result);
        }

        std::vector<uint8_t> describe() override { return Pinf::describe(); }
    };
}


