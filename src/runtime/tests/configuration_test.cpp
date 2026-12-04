#include "configuration.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>

int main() {
    namespace fs = std::filesystem;
    const fs::path path = fs::temp_directory_path() / "mln-configuration-test.toml";
    const auto load = [&](const char *source) {
        std::ofstream(path, std::ios::trunc) << source;
        return Mln::Configuration::load(path);
    };

    if (load("[runtime]\n").parameter_prefetch)
        throw std::runtime_error("artifact prefetch policy was overridden by default");
    if (load("[runtime]\nparameter_prefetch = 0\n").parameter_prefetch != 0)
        throw std::runtime_error("explicit prefetch disable was lost");
    if (load("[runtime]\nparameter_prefetch = 2\n").parameter_prefetch != 2)
        throw std::runtime_error("explicit prefetch lookahead was lost");
    const auto trusted = load("[runtime.native]\ntrusted = [\"qwen35\", \"yolo26\"]\n");
    if (trusted.trusted_native_modules != std::vector<std::string>{"qwen35", "yolo26"})
        throw std::runtime_error("trusted native PINF modules were not loaded");
    for (const char* invalid : {
             "[runtime.native]\ntrusted = [\"qwen35\", \"qwen35\"]\n",
             "[runtime.native]\ntrusted = [\"bad\\nid\"]\n",
             "[runtime.native]\ntrusted = \"qwen35\"\n"}) {
        bool rejected = false;
        try {
            (void)load(invalid);
        } catch (const std::exception&) {
            rejected = true;
        }
        if (!rejected) throw std::runtime_error("invalid native PINF trust policy was accepted");
    }
    fs::remove(path);
}
