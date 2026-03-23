#include "querycore/schema_registry.hpp"
#include "querycore/path_guard.hpp"

#include <algorithm>
#include <cctype>

namespace arrowfusion {

namespace {
std::string to_lower(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return s;
}
} // namespace

TableCatalog::TableCatalog(std::optional<std::filesystem::path> allowed_base_dir)
    : allowed_base_dir_(allowed_base_dir ? std::optional<std::filesystem::path>(std::filesystem::weakly_canonical(*allowed_base_dir)) : std::nullopt) {}

void TableCatalog::register_table(const std::string& name, ColumnarTable table) {
    validate_identifier(name);
    std::string key = to_lower(name);
    tables_[key] = TableSource{key, std::move(table), "memory", ""};
}

void TableCatalog::register_csv(const std::string& name, const std::filesystem::path& path) {
    validate_identifier(name);
    auto safe = validate_safe_path(path, allowed_base_dir_);
    auto tbl = ColumnarTable::from_csv(safe);
    std::string key = to_lower(name);
    tables_[key] = TableSource{key, std::move(tbl), "csv", safe.string()};
}

const TableSource& TableCatalog::get(const std::string& name) const {
    auto it = tables_.find(to_lower(name));
    if (it == tables_.end()) {
        throw std::out_of_range("Table not found in catalog: " + name);
    }
    return it->second;
}

std::vector<std::string> TableCatalog::list_tables() const {
    std::vector<std::string> names;
    names.reserve(tables_.size());
    for (const auto& kv : tables_) {
        names.push_back(kv.first);
    }
    std::sort(names.begin(), names.end());
    return names;
}

} // namespace arrowfusion
