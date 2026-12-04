#pragma once

#include <mln/package.hpp>
#include <mln/runtime/runtime.hpp>
#include <pinf/runtime.hpp>
#include <pinf/wire.hpp>

#include <algorithm>
#include <cstddef>
#include <cstdint>
#include <span>
#include <utility>
#include <vector>

namespace Mln::Pinf {
template<class T>
struct Codec {
    static std::vector<std::uint8_t> encode(const T& value) {
        typename Runtime::Argument<T>::Writer writer;
        Runtime::Argument<T>::write(writer, value);
        const auto bytes = writer.bytes();
        std::vector<std::uint8_t> result(bytes.size());
        std::transform(bytes.begin(), bytes.end(), result.begin(), [](std::byte byte) {
            return std::to_integer<std::uint8_t>(byte);
        });
        return result;
    }

    static bool decode(std::span<const std::uint8_t> bytes, T& value) {
        try {
            typename Runtime::Return<T>::Reader reader(std::as_bytes(bytes));
            auto decoded = Runtime::Return<T>::read(reader);
            if (!reader.empty()) return false;
            value = std::move(decoded);
            return true;
        } catch (...) {
            return false;
        }
    }
};
}

#define MLN_PINF_CODEC(Type) \
    template<> struct pinf::wire::Codec<Type> : ::Mln::Pinf::Codec<Type> {};

namespace Mln::Package {
    inline pinf::Package plugins(const File &file, std::string_view asset,
                                 std::span<const pinf::Route> routes,
                                 std::span<const std::string> trusted = {},
                                 pinf::Limits limits = {}) {
        const auto section = file.required(Section::Type::Asset, asset);
        return pinf::Package(section.bytes, routes, trusted, limits);
    }
}
