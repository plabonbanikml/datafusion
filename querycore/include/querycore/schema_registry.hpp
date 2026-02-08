#pragma once

#include "table_store.hpp"
#include <filesystem>
#include <optional>
#include <string>
#include <unordered_map>
#include <vector>

namespace arrowfusion {

struct TableSource {
    std::string name;
    ColumnarTable table;
    std::string source_type;
    std::string location;
};

class TableCatalog {
public:
    explicit TableCatalog(std::optional<std::filesystem::path> allowed_base_dir = std::nullopt);

    void register_table(const std::string& name, ColumnarTable table);
    void register_csv(const std::string& name, const std::filesystem::path& path);
    const TableSource& get(const std::string& name) const;
    std::vector<std::string> list_tables() const;

private:
    std::unordered_map<std::string, TableSource> tables_;
    std::optional<std::filesystem::path> allowed_base_dir_;
};

} // namespace arrowfusion
