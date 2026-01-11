#pragma once

#include "exec_node.hpp"
#include "plan_rewriter.hpp"
#include "query_plan.hpp"
#include "schema_registry.hpp"
#include <string>
#include <vector>

namespace arrowfusion {

class DataFrame {
public:
    DataFrame(LogicalPlanPtr plan, const TableCatalog& catalog, const Optimizer& optimizer);

    LogicalPlanPtr logical_plan() const { return plan_; }
    LogicalPlanPtr optimized_plan() const;

    DataFrame select(std::vector<ExprPtr> exprs) const;
    DataFrame filter(ExprPtr predicate) const;
    DataFrame aggregate(std::vector<ExprPtr> group_by, std::vector<ExprPtr> aggrs) const;
    DataFrame sort(std::vector<SortExpr> exprs) const;
    DataFrame limit(size_t n) const;

    std::string explain() const;
    ColumnarTable collect() const;
    void show(size_t max_rows = 20) const;

private:
    LogicalPlanPtr plan_;
    const TableCatalog& catalog_;
    const Optimizer& optimizer_;
};

} // namespace arrowfusion
