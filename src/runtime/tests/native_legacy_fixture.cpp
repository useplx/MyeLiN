#include <mln/sdk/native/abi.hpp>

namespace {
    struct Signature {
            std::uint32_t argument_count;
            const Mln::Sdk::Native::Value::Kind* arguments;
            std::uint32_t result_count;
            const Mln::Sdk::Native::Value::Kind* results;
    };

    void increment(Mln::Sdk::Native::Context*, Mln::Sdk::Native::Call* call) {
        call->results[0] = call->args[0] + 1;
    }

    constexpr Mln::Sdk::Native::Value::Kind arguments[]{
        Mln::Sdk::Native::Value::Kind::i32};
    constexpr Mln::Sdk::Native::Value::Kind results[]{
        Mln::Sdk::Native::Value::Kind::i32};
    constexpr Signature signature{1, arguments, 1, results};
    const Mln::Sdk::Native::Symbol symbols[]{
        {"increment", 1, increment,
         reinterpret_cast<const Mln::Sdk::Native::Signature*>(&signature)}};
    const Mln::Sdk::Native::Module module{
        6, sizeof(Mln::Sdk::Native::Module), "legacy", 1, symbols};
}

extern "C" const Mln::Sdk::Native::Module* mln_native_module() {
    return &module;
}
