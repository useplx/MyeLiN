#include "native_registry.hpp"

#include <stdexcept>

int main(int argc, char** argv) {
    if (argc != 2) return 1;
    Mln::Native::Registry registry;
    registry.load(argv[1]);
    const auto* symbol = registry.resolve("legacy", "increment");
    if (!symbol || !symbol->signature || symbol->signature->argument_count != 1 ||
        symbol->signature->result_count != 1 || symbol->signature->argument_flags[0] != 0 ||
        symbol->signature->result_flags[0] != 0)
        return 2;
    const std::uint64_t input[]{41};
    std::uint64_t output{};
    Mln::Sdk::Native::Call call{input, 1, &output, 1};
    Mln::Sdk::Native::Context context{};
    registry.invoke("legacy", "increment", &context, &call);
    return output == 42 ? 0 : 3;
}
