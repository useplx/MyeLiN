#include <mln/pinf.hpp>

#include <string>

struct InvoiceRequest {
    std::string text;
    std::uint32_t sequence{};
    friend bool operator==(const InvoiceRequest&, const InvoiceRequest&) = default;
};

template<>
struct Mln::Runtime::Argument<InvoiceRequest> {
    using Writer = Mln::Sdk::Native::Return<void>::Writer;
    static void write(Writer& writer, const InvoiceRequest& value) {
        writer.write_field(value.text);
        writer.write_field(value.sequence);
    }
};

template<>
struct Mln::Runtime::Return<InvoiceRequest> {
    using Reader = Mln::Sdk::Native::Argument<void>::Reader;
    static InvoiceRequest read(Reader& reader) {
        return {reader.read_field<std::string>(), reader.read_field<std::uint32_t>()};
    }
};

template<>
struct pinf::wire::Codec<InvoiceRequest> : Mln::Pinf::Codec<InvoiceRequest> {};

int main() {
    constexpr char text[] = "custom value\0with embedded zero";
    const InvoiceRequest source{std::string(text, sizeof(text) - 1), 0x12345678};
    InvoiceRequest decoded;
    const auto bytes = pinf::wire::encode(source);
    if (!pinf::wire::decode(bytes, decoded)) return 1;
    if (decoded.text != source.text || decoded.sequence != source.sequence) return 2;
    auto truncated = bytes;
    truncated.pop_back();
    return pinf::wire::decode(truncated, decoded) ? 3 : 0;
}
