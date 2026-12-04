#include <mln/pinf.hpp>

#include <array>
#include <fstream>
#include <iterator>
#include <string>
#include <utility>

struct Receipt {
    std::string vendor;
    std::vector<std::uint8_t> payload;
};

template<>
struct Mln::Runtime::Argument<Receipt> {
    using Writer = Mln::Sdk::Native::Return<void>::Writer;
    static void write(Writer& writer, const Receipt& value) {
        writer.write_field(value.vendor);
        writer.write(value.payload);
    }
};

template<>
struct Mln::Runtime::Return<Receipt> {
    using Reader = Mln::Sdk::Native::Argument<void>::Reader;
    static Receipt read(Reader& reader) {
        return {reader.read_field<std::string>(), reader.read<std::vector<std::uint8_t>>()};
    }
};

template<>
struct pinf::wire::Codec<Receipt> : Mln::Pinf::Codec<Receipt> {};

int main(int argc, char **argv) {
    if (argc != 3) return 1;
    std::ifstream input(argv[1], std::ios::binary);
    if (!input) return 2;
    std::vector<std::uint8_t> bytes(std::istreambuf_iterator<char>(input), {});
    Mln::Package::Builder builder;
    builder.add(Mln::Package::Section::Type::Asset, "plugins.pinf", std::move(bytes));
    builder.write(argv[2]);
    const auto archive = Mln::Package::File::open(argv[2]);
    const std::array trusted{std::string("example.counter"), std::string("example.receipt")};
    const std::array routes{pinf::Route{"example.counter.wasm", "counter/value",
                                       "example.counter", "get"}};
    auto plugins = Mln::Package::plugins(*archive, "plugins.pinf", routes, trusted);
    const std::array<std::uint8_t, 4> delta{37, 0, 0, 0};
    (void)plugins.call("example.counter", "add", delta);
    if (plugins.call("example.counter.wasm", "host") !=
        std::vector<std::uint8_t>(delta.begin(), delta.end())) return 3;

    Receipt request{"Pague Menos", std::vector<std::uint8_t>(96 * 1024, 0x42)};
    request.payload[23] = 0;
    const auto wire = pinf::wire::encode(request);
    const auto response_bytes = plugins.call("example.receipt", "forward", wire);
    Receipt response;
    if (!pinf::wire::decode(response_bytes, response) ||
        response.vendor != "Pague Menos / fulfilled" ||
        response.payload.size() != request.payload.size() + 1 ||
        response.payload[23] != 0 || response.payload.back() != 0xa5) return 4;
    return 0;
}
