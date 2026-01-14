#pragma once

#include "dataset.hpp"
#include "plan_rewriter.hpp"
#include "schema_registry.hpp"
#include <filesystem>
#include <optional>
#include <string>

namespace arrowfusion {

class SessionContext {
public:
    explicit SessionContext(std::optional<std::filesystem::path> allowed_base_dir = std::nullopt);

    void register_table(const std::string& name, ColumnarTable table);
    void register_csv(const std::string& name, const std::filesystem::path& path);

    DataFrame table(const std::string& name) const;
    DataFrame sql(const std::string& query) const;

private:
    TableCatalog catalog_;
    Optimizer optimizer_;
};

} // namespace arrowfusion
