#include "querycore/plan_rewriter.hpp"

namespace arrowfusion {

namespace {

ExprPtr fold_expr(const ExprPtr& expr) {
    if (auto b = std::dynamic_pointer_cast<const BinaryExpr>(expr)) {
        auto l = fold_expr(b->left);
        auto r = fold_expr(b->right);
        auto ll = std::dynamic_pointer_cast<const LiteralExpr>(l);
        auto rl = std::dynamic_pointer_cast<const LiteralExpr>(r);
        if (ll && rl && !value_is_null(ll->value) && !value_is_null(rl->value)) {
            if (b->op == "=") return lit(value_compare(ll->value, rl->value) == 0);
            if (b->op == "!=") return lit(value_compare(ll->value, rl->value) != 0);
            if (b->op == "<") return lit(value_compare(ll->value, rl->value) < 0);
            if (b->op == "<=") return lit(value_compare(ll->value, rl->value) <= 0);
            if (b->op == ">") return lit(value_compare(ll->value, rl->value) > 0);
            if (b->op == ">=") return lit(value_compare(ll->value, rl->value) >= 0);
            if (b->op == "AND") return lit(value_to_bool(ll->value) && value_to_bool(rl->value));
            if (b->op == "OR") return lit(value_to_bool(ll->value) || value_to_bool(rl->value));
            try {
                double da = value_to_double(ll->value);
                double db = value_to_double(rl->value);
                bool both_int = std::holds_alternative<int64_t>(ll->value) && std::holds_alternative<int64_t>(rl->value);
                if (b->op == "+") {
                    return both_int ? lit(std::get<int64_t>(ll->value) + std::get<int64_t>(rl->value)) : lit(da + db);
                }
                if (b->op == "-") {
                    return both_int ? lit(std::get<int64_t>(ll->value) - std::get<int64_t>(rl->value)) : lit(da - db);
                }
                if (b->op == "*") {
                    return both_int ? lit(std::get<int64_t>(ll->value) * std::get<int64_t>(rl->value)) : lit(da * db);
                }
                if (b->op == "/" && db != 0.0) {
                    return lit(da / db);
                }
            } catch (...) {}
        }
        return std::make_shared<BinaryExpr>(l, b->op, r);
    }
    if (auto u = std::dynamic_pointer_cast<const UnaryExpr>(expr)) {
        auto inner = fold_expr(u->expr);
        if (u->op == "NOT") {
            if (auto l = std::dynamic_pointer_cast<const LiteralExpr>(inner)) {
                if (!value_is_null(l->value)) return lit(!value_to_bool(l->value));
            }
        }
        return std::make_shared<UnaryExpr>(u->op, inner);
    }
    return expr;
}

} // namespace

LogicalPlanPtr apply_constant_folding(const LogicalPlanPtr& plan) {
    if (auto f = std::dynamic_pointer_cast<const FilterPlan>(plan)) {
        return std::make_shared<FilterPlan>(fold_expr(f->predicate), apply_constant_folding(f->input));
    }
    if (auto p = std::dynamic_pointer_cast<const ProjectionPlan>(plan)) {
        std::vector<ExprPtr> folded;
        folded.reserve(p->exprs.size());
        for (const auto& e : p->exprs) folded.push_back(fold_expr(e));
        return std::make_shared<ProjectionPlan>(std::move(folded), apply_constant_folding(p->input), p->distinct);
    }
    if (auto a = std::dynamic_pointer_cast<const AggregatePlan>(plan)) {
        return std::make_shared<AggregatePlan>(a->group_exprs, a->aggr_exprs, apply_constant_folding(a->input));
    }
    if (auto j = std::dynamic_pointer_cast<const JoinPlan>(plan)) {
        return std::make_shared<JoinPlan>(
            apply_constant_folding(j->left), apply_constant_folding(j->right), j->join_type, j->on);
    }
    if (auto s = std::dynamic_pointer_cast<const SortPlan>(plan)) {
        return std::make_shared<SortPlan>(s->exprs, apply_constant_folding(s->input));
    }
    if (auto l = std::dynamic_pointer_cast<const LimitPlan>(plan)) {
        return std::make_shared<LimitPlan>(l->n, apply_constant_folding(l->input));
    }
    if (auto e = std::dynamic_pointer_cast<const ExplainPlan>(plan)) {
        return std::make_shared<ExplainPlan>(apply_constant_folding(e->inner));
    }
    return plan;
}

} // namespace arrowfusion
