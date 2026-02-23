#include "querycore/plan_rewriter.hpp"

namespace arrowfusion {

LogicalPlanPtr apply_projection_pushdown(
    const LogicalPlanPtr& plan,
    const std::optional<std::set<std::string>>& required) {
    if (auto ts = std::dynamic_pointer_cast<const TableScanPlan>(plan)) {
        if (required && !required->empty()) {
            std::vector<std::string> proj(required->begin(), required->end());
            return std::make_shared<TableScanPlan>(ts->table_name, std::move(proj));
        }
        return ts;
    }
    if (auto f = std::dynamic_pointer_cast<const FilterPlan>(plan)) {
        std::optional<std::set<std::string>> needed = required;
        if (needed) {
            auto cols = f->predicate->referenced_columns();
            needed->insert(cols.begin(), cols.end());
        }
        return std::make_shared<FilterPlan>(f->predicate, apply_projection_pushdown(f->input, needed));
    }
    if (auto p = std::dynamic_pointer_cast<const ProjectionPlan>(plan)) {
        for (const auto& e : p->exprs) {
            if (std::dynamic_pointer_cast<const WildcardExpr>(e)) {
                return std::make_shared<ProjectionPlan>(
                    p->exprs, apply_projection_pushdown(p->input, std::nullopt), p->distinct);
            }
        }
        std::set<std::string> needed;
        for (const auto& e : p->exprs) {
            auto cols = e->referenced_columns();
            needed.insert(cols.begin(), cols.end());
        }
        return std::make_shared<ProjectionPlan>(
            p->exprs, apply_projection_pushdown(p->input, needed), p->distinct);
    }
    if (auto a = std::dynamic_pointer_cast<const AggregatePlan>(plan)) {
        std::set<std::string> needed;
        for (const auto& g : a->group_exprs) {
            auto cols = g->referenced_columns();
            needed.insert(cols.begin(), cols.end());
        }
        for (const auto& ag : a->aggr_exprs) {
            auto cols = ag->referenced_columns();
            needed.insert(cols.begin(), cols.end());
        }
        std::optional<std::set<std::string>> req =
            needed.empty() ? std::nullopt : std::optional<std::set<std::string>>(needed);
        return std::make_shared<AggregatePlan>(
            a->group_exprs, a->aggr_exprs, apply_projection_pushdown(a->input, req));
    }
    if (auto s = std::dynamic_pointer_cast<const SortPlan>(plan)) {
        std::optional<std::set<std::string>> needed = required;
        if (needed) {
            for (const auto& se : s->exprs) {
                auto cols = se.expr->referenced_columns();
                needed->insert(cols.begin(), cols.end());
            }
        }
        return std::make_shared<SortPlan>(s->exprs, apply_projection_pushdown(s->input, needed));
    }
    if (auto l = std::dynamic_pointer_cast<const LimitPlan>(plan)) {
        return std::make_shared<LimitPlan>(l->n, apply_projection_pushdown(l->input, required));
    }
    if (auto j = std::dynamic_pointer_cast<const JoinPlan>(plan)) {
        return std::make_shared<JoinPlan>(
            apply_projection_pushdown(j->left, std::nullopt),
            apply_projection_pushdown(j->right, std::nullopt),
            j->join_type, j->on);
    }
    if (auto e = std::dynamic_pointer_cast<const ExplainPlan>(plan)) {
        return std::make_shared<ExplainPlan>(apply_projection_pushdown(e->inner, std::nullopt));
    }
    return plan;
}

LogicalPlanPtr Optimizer::optimize(const LogicalPlanPtr& plan) const {
    auto folded = apply_constant_folding(plan);
    return apply_projection_pushdown(folded, std::nullopt);
}

} // namespace arrowfusion
