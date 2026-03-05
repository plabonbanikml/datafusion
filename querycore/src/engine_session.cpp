#include "querycore/engine_session.hpp"
#include "querycore/ast_parser.hpp"

namespace arrowfusion {

SessionContext::SessionContext(std::optional<std::filesystem::path> allowed_base_dir)
    : catalog_(std::move(allowed_base_dir)) {}

void SessionContext::register_table(const std::string& name, ColumnarTable table) {
    catalog_.register_table(name, std::move(table));
}

void SessionContext::register_csv(const std::string& name, const std::filesystem::path& path) {
    catalog_.register_csv(name, path);
}

DataFrame SessionContext::table(const std::string& name) const {
    catalog_.get(name);
    return DataFrame(std::make_shared<TableScanPlan>(name), catalog_, optimizer_);
}

DataFrame SessionContext::sql(const std::string& query) const {
    return DataFrame(parse_sql(query), catalog_, optimizer_);
}

} // namespace arrowfusion
