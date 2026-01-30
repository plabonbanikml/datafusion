#pragma once

#include <filesystem>
#include <optional>
#include <stdexcept>
#include <string>

namespace arrowfusion {

class SecurityPathError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

void validate_identifier(const std::string& name);
std::filesystem::path validate_safe_path(
    const std::filesystem::path& path,
    const std::optional<std::filesystem::path>& allowed_base_dir);

} // namespace arrowfusion
