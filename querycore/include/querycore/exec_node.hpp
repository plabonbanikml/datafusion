#pragma once

#include "query_plan.hpp"
#include "schema_registry.hpp"
#include <memory>
#include <sstream>
#include <string>
#include <vector>

namespace arrowfusion {

struct ExecutionPlan;
using ExecutionPlanPtr = std::shared_ptr<const ExecutionPlan>;

struct ExecutionPlan {
    virtual ~ExecutionPlan() = default;
    virtual ColumnarTable execute() const = 0;
    virtual std::vector<ExecutionPlanPtr> children() const { return {}; }
    virtual std::string format_node() const = 0;

    std::string explain(int indent = 0) const {
        std::ostringstream oss;
        for (int i = 0; i < indent; ++i) oss << "  ";
        oss << format_node() << "\n";
        for (const auto& c : children()) {
            oss << c->explain(indent + 1);
        }
        return oss.str();
    }
};

class PhysicalPlanner {
public:
    explicit PhysicalPlanner(const TableCatalog& catalog) : catalog_(catalog) {}
    ExecutionPlanPtr create_physical_plan(const LogicalPlanPtr& plan) const;

private:
    const TableCatalog& catalog_;
};

ExecutionPlanPtr make_scan_exec(std::string table_name, const TableCatalog& catalog, std::vector<std::string> proj);
ExecutionPlanPtr make_filter_exec(ExprPtr predicate, ExecutionPlanPtr input);
ExecutionPlanPtr make_projection_exec(std::vector<ExprPtr> exprs, ExecutionPlanPtr input, bool distinct);
ExecutionPlanPtr make_sort_exec(std::vector<SortExpr> exprs, ExecutionPlanPtr input);
ExecutionPlanPtr make_limit_exec(size_t n, ExecutionPlanPtr input);
ExecutionPlanPtr make_explain_exec(std::string logical_str, ExecutionPlanPtr phys);

} // namespace arrowfusion
