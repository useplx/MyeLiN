#include <mln/sdk/native.hpp>
#include <mln/sdk/native/pinf.hpp>

#include <string>
#include <vector>

struct Message {
    std::string text;
    std::vector<std::uint8_t> bytes;
};

template<>
struct Mln::Sdk::Native::Return<Message> {
    using Writer = Mln::Sdk::Native::Return<void>::Writer;
    static void write(Writer& writer, const Message& value) {
        writer.write_field(value.text);
        writer.write_field(value.bytes);
    }
};

template<>
struct Mln::Sdk::Native::Argument<Message> {
    using Reader = Mln::Sdk::Native::Argument<void>::Reader;
    static Message read(Reader& reader) {
        return {reader.read_field<std::string>(),
                reader.read_field<std::vector<std::uint8_t>>()};
    }
};

PUBLISH(pinf_fixture, add, std::uint32_t, std::uint32_t value) {
    return value + 7;
}

PUBLISH(pinf_fixture, echo, Message, Message value) {
    value.text += " / bridged";
    value.bytes.push_back(0xa5);
    return value;
}

PUBLISH(pinf_fixture, forward, Mln::Buffer, std::uint32_t session_id,
        const Mln::Buffer& input) {
    (void)session_id;
    return input.clone();
}

namespace {
constexpr ::pinf::Metadata metadata{
    "test.pinf.native", "1.0.0", "org.useplx.myelin.native/1", "native", ""};

__attribute__((used, section(".pinf"), visibility("default")))
extern const auto descriptor = ::pinf::encode(
    metadata, ::pinf::InterfaceTraits<MlnNativePlugin>::descriptors);
}

PINF_EXPORT_NATIVE(::Mln::Sdk::Native::Pinf::Bridge,
                   ::pinf::InterfaceTraits<MlnNativePlugin>);
