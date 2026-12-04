#include "memory.hpp"

#include <filesystem>
#include <fstream>
#include <stdexcept>

int main() {
    namespace fs = std::filesystem;
    const auto parsed = Mln::Memory::mem_available(
        "MemTotal:       16384 kB\nMemAvailable:    4096 kB\n");
    if (!parsed || *parsed != 4096ULL * 1024)
        throw std::runtime_error("MemAvailable parsing failed");

    const fs::path root = fs::temp_directory_path() / "mln-memory-test";
    fs::remove_all(root);
    fs::create_directories(root / "proc/self");
    fs::create_directories(root / "cgroup/workload");
    std::ofstream(root / "proc/meminfo") << "MemAvailable: 8192 kB\n";
    std::ofstream(root / "proc/self/cgroup") << "0::/workload\n";
    std::ofstream(root / "cgroup/workload/memory.max") << "6291456\n";
    std::ofstream(root / "cgroup/workload/memory.current") << "2097152\n";

    const auto availability = Mln::Memory::availability(root / "proc", root / "cgroup");
    if (!availability.host || !availability.cgroup || !availability.effective() ||
        *availability.effective() != 4194304)
        throw std::runtime_error("cgroup-aware availability failed");
    fs::remove_all(root);
}
