#include "querycore/dataset.hpp"

namespace arrowfusion {

DataFrame::DataFrame(LogicalPlanPtr plan, const TableCatalog& catalog, const Optimizer& optimizer)
    : plan_(std::move(plan)), catalog_(catalog), optimizer_(optimizer) {}

LogicalPlanPtr DataFrame::optimized_plan() const {
    return optimizer_.optimize(plan_);
}

DataFrame DataFrame::select(std::vector<ExprPtr> exprs) const {
    return DataFrame(std::make_shared<ProjectionPlan>(std::move(exprs), plan_), catalog_, optimizer_);
}

DataFrame DataFrame::filter(ExprPtr predicate) const {
    return DataFrame(std::make_shared<FilterPlan>(std::move(predicate), plan_), catalog_, optimizer_);
}

DataFrame DataFrame::aggregate(std::vector<ExprPtr> group_by, std::vector<ExprPtr> aggrs) const {
    return DataFrame(std::make_shared<AggregatePlan>(std::move(group_by), std::move(aggrs), plan_), catalog_, optimizer_);
}

DataFrame DataFrame::sort(std::vector<SortExpr> exprs) const {
    return DataFrame(std::make_shared<SortPlan>(std::move(exprs), plan_), catalog_, optimizer_);
}

DataFrame DataFrame::limit(size_t n) const {
    return DataFrame(std::make_shared<LimitPlan>(n, plan_), catalog_, optimizer_);
}

std::string DataFrame::explain() const {
    auto opt = optimized_plan();
    auto phys = PhysicalPlanner(catalog_).create_physical_plan(opt);
    return "=== Logical Plan ===\n" + opt->explain() + "\n=== Physical Plan ===\n" + phys->explain();
}

ColumnarTable DataFrame::collect() const {
    auto opt = optimized_plan();
    auto phys = PhysicalPlanner(catalog_).create_physical_plan(opt);
    return phys->execute();
}

void DataFrame::show(size_t max_rows) const {
    collect().print_table(max_rows);
}

} // namespace arrowfusion
