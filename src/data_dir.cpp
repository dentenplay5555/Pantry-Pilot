#include "pantry/data_dir.hpp"
#include <cstdlib>
#include <system_error>

namespace pantry {

std::optional<std::filesystem::path> find_data_dir() {
    namespace fs = std::filesystem;
    if (const char* configured = std::getenv("PANTRY_DATA_DIR"); configured && *configured)
        return fs::path(configured);
#ifdef __linux__
    std::error_code ec;
    const fs::path executable = fs::read_symlink("/proc/self/exe", ec);
    if (ec) return std::nullopt;
    const fs::path dir = executable.parent_path();
    for (const fs::path& candidate : {dir / "data", dir / ".." / "share" / "pantry"})
        if (fs::exists(candidate / "recipes.json", ec)) return candidate.lexically_normal();
#endif
    return std::nullopt;
}

}  // namespace pantry
