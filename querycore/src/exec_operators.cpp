#include "querycore/exec_node.hpp"
#include "querycore/expr_eval.hpp"

#include <algorithm>
#include <set>

namespace arrowfusion {

namespace {

struct ScanExec : ExecutionPlan {
    std::string table_name;
    const TableCatalog& catalog;
    std::vector<std::string> projection;

    ScanExec(std::string t, const TableCatalog& c, std::vector<std::string> p)
        : table_name(std::move(t)), catalog(c), projection(std::move(p)) {}

    std::string format_node() const override {
        if (projection.empty()) return "ScanExec: table=" + table_name;
        std::string p;
        for (size_t i = 0; i < projection.size(); ++i) {
            if (i > 0) p += ", ";
            p += projection[i];
        }
        return "ScanExec: table=" + table_name + ", projection=[" + p + "]";
    }

    ColumnarTable execute() const override {
        const auto& tbl = catalog.get(table_name).table;
        if (!projection.empty()) {
            std::vector<std::string> cols;
            for (const auto& c : projection) {
                if (tbl.has_column(c)) cols.push_back(c);
            }
            if (!cols.empty()) return tbl.select(cols);
        }
        return tbl;
    }
};

struct FilterExec : ExecutionPlan {
    ExprPtr predicate;
    ExecutionPlanPtr input;
    FilterExec(ExprPtr p, ExecutionPlanPtr in) : predicate(std::move(p)), input(std::move(in)) {}
    std::vector<ExecutionPlanPtr> children() const override { return {input}; }
    std::string format_node() const override { return "FilterExec: " + predicate->to_string(); }

    ColumnarTable execute() const override {
        auto tbl = input->execute();
        if (tbl.num_rows() == 0) return tbl;
        auto vals = eval_expr_columnar(predicate, tbl);
        std::vector<bool> mask;
        mask.reserve(vals.size());
        for (const auto& v : vals) mask.push_back(value_to_bool(v));
        return tbl.filter_mask(mask);
    }
};

struct ProjectionExec : ExecutionPlan {
    std::vector<ExprPtr> exprs;
    ExecutionPlanPtr input;
    bool distinct;
    ProjectionExec(std::vector<ExprPtr> e, ExecutionPlanPtr in, bool d)
        : exprs(std::move(e)), input(std::move(in)), distinct(d) {}
    std::vector<ExecutionPlanPtr> children() const override { return {input}; }
    std::string format_node() const override {
        std::string s = "ProjectionExec: [";
        for (size_t i = 0; i < exprs.size(); ++i) {
            if (i > 0) s += ", ";
            s += exprs[i]->to_string();
        }
        return s + "]";
    }

    ColumnarTable execute() const override {
        auto tbl = input->execute();
        std::vector<std::string> names;
        std::unordered_map<std::string, std::vector<Value>> out;
        for (const auto& e : exprs) {
            if (std::dynamic_pointer_cast<const WildcardExpr>(e)) {
                for (const auto& cn : tbl.column_names()) {
                    names.push_back(cn);
                    out[cn] = tbl.column(cn);
                }
            } else {
                std::string nm = e->output_name();
                names.push_back(nm);
                out[nm] = eval_expr_columnar(e, tbl);
            }
        }
        ColumnarTable res(names, std::move(out));
        if (distinct && res.num_rows() > 0) {
            std::vector<size_t> keep;
            std::set<std::vector<std::string>> seen;
            for (size_t r = 0; r < res.num_rows(); ++r) {
                std::vector<std::string> key;
                key.reserve(names.size());
                for (const auto& cn : names) key.push_back(value_to_string(res.column(cn)[r]));
                if (seen.insert(key).second) keep.push_back(r);
            }
            return res.take(keep);
        }
        return res;
    }
};

struct SortExec : ExecutionPlan {
    std::vector<SortExpr> exprs;
    ExecutionPlanPtr input;
    SortExec(std::vector<SortExpr> e, ExecutionPlanPtr in) : exprs(std::move(e)), input(std::move(in)) {}
    std::vector<ExecutionPlanPtr> children() const override { return {input}; }
    std::string format_node() const override { return "SortExec"; }

    ColumnarTable execute() const override {
        auto tbl = input->execute();
        if (tbl.num_rows() == 0) return tbl;
        std::vector<size_t> indices(tbl.num_rows());
        for (size_t i = 0; i < indices.size(); ++i) indices[i] = i;

        std::stable_sort(indices.begin(), indices.end(), [&](size_t a, size_t b) {
            for (const auto& s : exprs) {
                const auto& col_vec = tbl.column(s.expr->output_name());
                int cmp = value_compare(col_vec[a], col_vec[b]);
                if (cmp != 0) return s.ascending ? (cmp < 0) : (cmp > 0);
            }
            return false;
        });
        return tbl.take(indices);
    }
};

struct LimitExec : ExecutionPlan {
    size_t n;
    ExecutionPlanPtr input;
    LimitExec(size_t limit_n, ExecutionPlanPtr in) : n(limit_n), input(std::move(in)) {}
    std::vector<ExecutionPlanPtr> children() const override { return {input}; }
    std::string format_node() const override { return "LimitExec: " + std::to_string(n); }
    ColumnarTable execute() const override { return input->execute().slice(0, n); }
};

struct ExplainExec : ExecutionPlan {
    std::string logical_str;
    ExecutionPlanPtr phys;
    ExplainExec(std::string l, ExecutionPlanPtr p) : logical_str(std::move(l)), phys(std::move(p)) {}
    std::vector<ExecutionPlanPtr> children() const override { return {phys}; }
    std::string format_node() const override { return "ExplainExec"; }
    ColumnarTable execute() const override {
        return ColumnarTable(
            {"plan_type", "plan"},
            {{"plan_type", {std::string("logical_plan"), std::string("physical_plan")}},
             {"plan", {logical_str, phys->explain()}}});
    }
};

} // namespace

ExecutionPlanPtr make_scan_exec(std::string table_name, const TableCatalog& catalog, std::vector<std::string> proj) {
    return std::make_shared<ScanExec>(std::move(table_name), catalog, std::move(proj));
}
ExecutionPlanPtr make_filter_exec(ExprPtr predicate, ExecutionPlanPtr input) {
    return std::make_shared<FilterExec>(std::move(predicate), std::move(input));
}
ExecutionPlanPtr make_projection_exec(std::vector<ExprPtr> exprs, ExecutionPlanPtr input, bool distinct) {
    return std::make_shared<ProjectionExec>(std::move(exprs), std::move(input), distinct);
}
ExecutionPlanPtr make_sort_exec(std::vector<SortExpr> exprs, ExecutionPlanPtr input) {
    return std::make_shared<SortExec>(std::move(exprs), std::move(input));
}
ExecutionPlanPtr make_limit_exec(size_t n, ExecutionPlanPtr input) {
    return std::make_shared<LimitExec>(n, std::move(input));
}
ExecutionPlanPtr make_explain_exec(std::string logical_str, ExecutionPlanPtr phys) {
    return std::make_shared<ExplainExec>(std::move(logical_str), std::move(phys));
}

} // namespace arrowfusion
