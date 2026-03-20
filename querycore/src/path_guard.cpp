#include "querycore/path_guard.hpp"

#include <cctype>

namespace arrowfusion {

void validate_identifier(const std::string& name) {
    if (name.empty()) {
        throw std::invalid_argument("Table identifier cannot be empty");
    }
    for (unsigned char c : name) {
        if (!std::isalnum(c) && c != '_') {
            throw std::invalid_argument("Invalid table identifier: " + name);
        }
    }
}

std::filesystem::path validate_safe_path(
    const std::filesystem::path& path,
    const std::optional<std::filesystem::path>& allowed_base_dir) {
    for (const auto& part : path) {
        if (part == "..") {
            throw SecurityPathError("Path traversal ('..') is not allowed: " + path.string());
        }
    }
    std::error_code ec;
    auto resolved = std::filesystem::canonical(path, ec);
    if (ec) {
        throw std::runtime_error("Data file not found: " + path.string());
    }
    if (!std::filesystem::is_regular_file(resolved)) {
        throw std::runtime_error("Target is not a regular file: " + resolved.string());
    }
    if (allowed_base_dir) {
        auto base = *allowed_base_dir;
        auto rel = resolved.lexically_relative(base);
        if (rel.empty() || *rel.begin() == "..") {
            throw SecurityPathError("Access denied: '" + resolved.string() + "' is outside allowed base directory '" + base.string() + "'");
        }
    }
    return resolved;
}

} // namespace arrowfusion
