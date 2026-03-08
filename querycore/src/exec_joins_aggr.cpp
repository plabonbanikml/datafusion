#include "querycore/exec_node.hpp"
#include "querycore/expr_eval.hpp"

#include <algorithm>
#include <map>
#include <stdexcept>

namespace arrowfusion {

namespace {

struct HashAggregateExec : ExecutionPlan {
    std::vector<ExprPtr> group_exprs;
    std::vector<ExprPtr> aggr_exprs;
    ExecutionPlanPtr input;

    HashAggregateExec(std::vector<ExprPtr> g, std::vector<ExprPtr> a, ExecutionPlanPtr in)
        : group_exprs(std::move(g)), aggr_exprs(std::move(a)), input(std::move(in)) {}
    std::vector<ExecutionPlanPtr> children() const override { return {input}; }
    std::string format_node() const override { return "HashAggregateExec"; }

    static Value compute_single_aggr(const AggregateExpr& aggr, const ColumnarTable& tbl) {
        if (aggr.func == "COUNT" && std::dynamic_pointer_cast<const WildcardExpr>(aggr.expr)) {
            return static_cast<int64_t>(tbl.num_rows());
        }
        auto raw = eval_expr_columnar(aggr.expr, tbl);
        std::vector<Value> vals;
        for (const auto& v : raw) {
            if (!value_is_null(v)) vals.push_back(v);
        }
        if (aggr.func == "COUNT") return static_cast<int64_t>(vals.size());
        if (vals.empty()) return std::monostate{};

        if (aggr.func == "SUM") {
            double total = 0.0;
            for (const auto& v : vals) total += value_to_double(v);
            return total;
        }
        if (aggr.func == "AVG") {
            double total = 0.0;
            for (const auto& v : vals) total += value_to_double(v);
            return total / static_cast<double>(vals.size());
        }
        if (aggr.func == "MIN") {
            return *std::min_element(vals.begin(), vals.end(),
                                     [](const Value& a, const Value& b) { return value_compare(a, b) < 0; });
        }
        if (aggr.func == "MAX") {
            return *std::max_element(vals.begin(), vals.end(),
                                     [](const Value& a, const Value& b) { return value_compare(a, b) < 0; });
        }
        throw std::runtime_error("Unsupported aggregate function: " + aggr.func);
    }

    ColumnarTable execute() const override {
        auto tbl = input->execute();
        std::vector<std::pair<std::string, std::shared_ptr<const AggregateExpr>>> unwrapped;
        for (const auto& e : aggr_exprs) {
            if (auto al = std::dynamic_pointer_cast<const AliasExpr>(e)) {
                if (auto ag = std::dynamic_pointer_cast<const AggregateExpr>(al->expr)) {
                    unwrapped.push_back({al->alias, ag});
                    continue;
                }
            }
            if (auto ag = std::dynamic_pointer_cast<const AggregateExpr>(e)) {
                unwrapped.push_back({ag->output_name(), ag});
                continue;
            }
            throw std::runtime_error("Expected AggregateExpr in HashAggregateExec");
        }

        if (group_exprs.empty()) {
            std::vector<std::string> names;
            std::unordered_map<std::string, std::vector<Value>> data;
            for (const auto& p : unwrapped) {
                names.push_back(p.first);
                data[p.first] = {compute_single_aggr(*p.second, tbl)};
            }
            return ColumnarTable(std::move(names), std::move(data));
        }

        std::vector<std::string> gnames;
        std::vector<std::vector<Value>> gcols;
        for (const auto& g : group_exprs) {
            gnames.push_back(g->output_name());
            gcols.push_back(eval_expr_columnar(g, tbl));
        }

        std::vector<std::string> out_names = gnames;
        for (const auto& p : unwrapped) out_names.push_back(p.first);

        std::unordered_map<std::string, std::vector<Value>> out_data;
        for (const auto& n : out_names) out_data[n] = {};

        if (tbl.num_rows() == 0) {
            return ColumnarTable(std::move(out_names), std::move(out_data));
        }

        std::map<std::vector<std::string>, std::vector<size_t>> groups;
        for (size_t r = 0; r < tbl.num_rows(); ++r) {
            std::vector<std::string> k;
            for (size_t c = 0; c < gnames.size(); ++c) {
                k.push_back(value_to_string(gcols[c][r]));
            }
            groups[k].push_back(r);
        }

        for (const auto& grp : groups) {
            size_t first_idx = grp.second[0];
            for (size_t c = 0; c < gnames.size(); ++c) {
                out_data[gnames[c]].push_back(gcols[c][first_idx]);
            }
            auto sub = tbl.take(grp.second);
            for (const auto& p : unwrapped) {
                out_data[p.first].push_back(compute_single_aggr(*p.second, sub));
            }
        }
        return ColumnarTable(std::move(out_names), std::move(out_data));
    }
};

struct HashJoinExec : ExecutionPlan {
    ExecutionPlanPtr left;
    ExecutionPlanPtr right;
    std::string join_type;
    std::vector<std::pair<std::string, std::string>> on;

    HashJoinExec(ExecutionPlanPtr l, ExecutionPlanPtr r, std::string jt,
                 std::vector<std::pair<std::string, std::string>> cond)
        : left(std::move(l)), right(std::move(r)), join_type(std::move(jt)), on(std::move(cond)) {}
    std::vector<ExecutionPlanPtr> children() const override { return {left, right}; }
    std::string format_node() const override { return "HashJoinExec: " + join_type; }

    ColumnarTable execute() const override {
        auto ltbl = left->execute();
        auto rtbl = right->execute();
        std::string lk = on[0].first;
        std::string rk = on[0].second;

        std::unordered_map<std::string, std::vector<size_t>> r_index;
        const auto& rkey_col = rtbl.column(rk);
        for (size_t r = 0; r < rtbl.num_rows(); ++r) {
            r_index[value_to_string(rkey_col[r])].push_back(r);
        }

        std::vector<std::string> right_only;
        for (const auto& rc : rtbl.column_names()) {
            if (!ltbl.has_column(rc)) right_only.push_back(rc);
        }
        std::vector<std::string> all_cols = ltbl.column_names();
        all_cols.insert(all_cols.end(), right_only.begin(), right_only.end());

        std::unordered_map<std::string, std::vector<Value>> out;
        for (const auto& c : all_cols) out[c] = {};

        bool is_left = (join_type == "LEFT");
        const auto& lkey_col = ltbl.column(lk);
        for (size_t lr = 0; lr < ltbl.num_rows(); ++lr) {
            std::string key = value_to_string(lkey_col[lr]);
            auto it = r_index.find(key);
            if (it != r_index.end()) {
                for (size_t rr : it->second) {
                    for (const auto& lc : ltbl.column_names()) out[lc].push_back(ltbl.column(lc)[lr]);
                    for (const auto& rc : right_only) out[rc].push_back(rtbl.column(rc)[rr]);
                }
            } else if (is_left) {
                for (const auto& lc : ltbl.column_names()) out[lc].push_back(ltbl.column(lc)[lr]);
                for (const auto& rc : right_only) out[rc].push_back(std::monostate{});
            }
        }
        return ColumnarTable(std::move(all_cols), std::move(out));
    }
};

} // namespace

ExecutionPlanPtr PhysicalPlanner::create_physical_plan(const LogicalPlanPtr& plan) const {
    if (auto ts = std::dynamic_pointer_cast<const TableScanPlan>(plan)) {
        return make_scan_exec(ts->table_name, catalog_, ts->projection);
    }
    if (auto f = std::dynamic_pointer_cast<const FilterPlan>(plan)) {
        return make_filter_exec(f->predicate, create_physical_plan(f->input));
    }
    if (auto p = std::dynamic_pointer_cast<const ProjectionPlan>(plan)) {
        return make_projection_exec(p->exprs, create_physical_plan(p->input), p->distinct);
    }
    if (auto a = std::dynamic_pointer_cast<const AggregatePlan>(plan)) {
        return std::make_shared<HashAggregateExec>(a->group_exprs, a->aggr_exprs, create_physical_plan(a->input));
    }
    if (auto j = std::dynamic_pointer_cast<const JoinPlan>(plan)) {
        return std::make_shared<HashJoinExec>(
            create_physical_plan(j->left), create_physical_plan(j->right), j->join_type, j->on);
    }
    if (auto s = std::dynamic_pointer_cast<const SortPlan>(plan)) {
        return make_sort_exec(s->exprs, create_physical_plan(s->input));
    }
    if (auto l = std::dynamic_pointer_cast<const LimitPlan>(plan)) {
        return make_limit_exec(l->n, create_physical_plan(l->input));
    }
    if (auto e = std::dynamic_pointer_cast<const ExplainPlan>(plan)) {
        return make_explain_exec(e->inner->explain(), create_physical_plan(e->inner));
    }
    throw std::runtime_error("Unsupported LogicalPlan node");
}

} // namespace arrowfusion
