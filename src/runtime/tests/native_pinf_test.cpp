#include "native_registry.hpp"

#include <mln/package.hpp>
#include <mln/runtime/runtime.hpp>
#include <mln/runtime/metadata.hpp>
#include <mln/sdk/native/serialization.hpp>
#include <pinf/format.hpp>

#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <stdexcept>

namespace {
    struct Buffers {
        std::map<std::uint32_t, std::vector<std::uint8_t>> values;
        std::uint32_t next = 100;
    };

    std::uint32_t allocate(void* user, std::uint32_t size) {
        auto& buffers = *static_cast<Buffers*>(user);
        const auto id = buffers.next++;
        buffers.values[id].resize(size);
        return id;
    }

    void release(void* user, std::uint32_t id) {
        static_cast<Buffers*>(user)->values.erase(id);
    }

    std::uint32_t length(void* user, std::uint32_t id) {
        return static_cast<std::uint32_t>(static_cast<Buffers*>(user)->values.at(id).size());
    }

    void read(void* user, std::uint32_t id, std::uint32_t offset, void* dst,
              std::uint32_t size) {
        const auto& bytes = static_cast<Buffers*>(user)->values.at(id);
        if (offset > bytes.size() || size > bytes.size() - offset)
            throw std::out_of_range("buffer read");
        std::copy_n(bytes.data() + offset, size, static_cast<std::uint8_t*>(dst));
    }

    void write(void* user, std::uint32_t id, std::uint32_t offset, const void* src,
               std::uint32_t size) {
        auto& bytes = static_cast<Buffers*>(user)->values.at(id);
        if (offset > bytes.size() || size > bytes.size() - offset)
            throw std::out_of_range("buffer write");
        std::copy_n(static_cast<const std::uint8_t*>(src), size, bytes.data() + offset);
    }

    const void* data(void* user, std::uint32_t id) {
        return static_cast<Buffers*>(user)->values.at(id).data();
    }
}

int main(int argc, char** argv) {
    if (argc != 3) return 1;
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) return 2;
    std::vector<std::uint8_t> module(std::istreambuf_iterator<char>(input), {});
    const std::array records{pinf::Record{pinf::Section::native, module}};
    pinf::write(argv[2], records);
    std::ifstream package_file(argv[2], std::ios::binary);
    std::vector<std::uint8_t> package_bytes(std::istreambuf_iterator<char>(package_file), {});

    Mln::Native::Registry registry;
    const std::array trusted{std::string("test.pinf.native")};
    registry.load_pinf(package_bytes, trusted);
    const auto* scalar = registry.resolve("pinf_fixture", "add");
    const auto* custom = registry.resolve("pinf_fixture", "echo");
    if (!scalar || !custom || !custom->signature) return 3;

    Buffers buffers;
    Mln::Sdk::Native::Context context{
        &buffers, {allocate, release, length, read, write, data}};
    const std::uint64_t scalar_args[]{35};
    std::uint64_t scalar_result{};
    Mln::Sdk::Native::Call scalar_call{scalar_args, 1, &scalar_result, 1};
    registry.invoke("pinf_fixture", "add", &context, &scalar_call);
    if (scalar_result != 42) return 4;

    const std::string request_text = "payload";
    const std::vector<std::uint8_t> request_payload{1, 0, 2, 3};
    Mln::Sdk::Native::Return<void>::Writer writer;
    writer.write_field(request_text);
    writer.write_field(request_payload);
    const auto id = allocate(&buffers, static_cast<std::uint32_t>(writer.size()));
    write(&buffers, id, 0, writer.bytes().data(), static_cast<std::uint32_t>(writer.size()));
    const std::uint64_t custom_args[]{id};
    std::uint64_t custom_result{};
    Mln::Sdk::Native::Call custom_call{custom_args, 1, &custom_result, 1};
    registry.invoke("pinf_fixture", "echo", &context, &custom_call);
    const auto result_id = static_cast<std::uint32_t>(custom_result);
    const auto& result_bytes = buffers.values.at(result_id);
    Mln::Sdk::Native::Argument<void>::Reader reader(std::as_bytes(std::span(result_bytes)));
    const auto result_text = reader.read_field<std::string>();
    const auto result_payload = reader.read_field<std::vector<std::uint8_t>>();
    if (!reader.empty() || result_text != "payload / bridged" ||
        result_payload != std::vector<std::uint8_t>{1, 0, 2, 3, 0xa5}) return 5;

    bool rejected = false;
    try {
        Mln::Native::Registry untrusted;
        untrusted.load_pinf(package_bytes, {});
    } catch (const std::exception&) {
        rejected = true;
    }
    if (!rejected) return 6;

    auto artifact_path = std::filesystem::path(argv[2]);
    artifact_path += ".mln";
    const std::string entrypoint = "forward\tnative\tpinf_fixture\tforward\n";
    Mln::Package::Builder artifact_builder;
    artifact_builder.add(Mln::Package::Section::Type::Asset, "plugins.pinf", package_bytes);
    artifact_builder.add(Mln::Package::Section::Type::ApplicationEntrypoints, "public",
        std::vector<std::uint8_t>(entrypoint.begin(), entrypoint.end()));
    artifact_builder.add(Mln::Package::Section::Type::Requirements, "runtime",
        Mln::encode_requirements({.runtime_abi = 1,
                                  .native_abi = Mln::Sdk::Native::ABI_VERSION,
                                  .driver_abi = 0,
                                  .platform = Mln::current_platform()}));
    artifact_builder.write(artifact_path.string());

    auto config_path = artifact_path;
    config_path += ".toml";
    {
        std::ofstream config(config_path);
        config << "[runtime.native]\ntrusted = [\"test.pinf.native\"]\n";
    }
    Mln::Runtime runtime(config_path);
    auto session = runtime.session();
    session.load(artifact_path.string());
    Mln::Buffer input_buffer(5);
    const std::array<std::byte, 5> expected{
        std::byte{0x61}, std::byte{0}, std::byte{0x62}, std::byte{0xff}, std::byte{0x7f}};
    input_buffer.write(expected);
    std::vector<std::byte> actual;
    session.invoke("forward", input_buffer, [&](std::span<const std::uint8_t> output) {
        actual.assign(reinterpret_cast<const std::byte*>(output.data()),
                      reinterpret_cast<const std::byte*>(output.data() + output.size()));
    });
    if (actual != std::vector<std::byte>(expected.begin(), expected.end())) return 7;

    std::filesystem::remove(config_path);
    std::filesystem::remove(artifact_path);
    std::filesystem::remove(argv[2]);
    return 0;
}
