#pragma once

#include "expressions.hpp"
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>

namespace arrowfusion {

struct LogicalPlan;
using LogicalPlanPtr = std::shared_ptr<const LogicalPlan>;

struct LogicalPlan {
    virtual ~LogicalPlan() = default;
    virtual std::vector<LogicalPlanPtr> children() const { return {}; }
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

struct TableScanPlan : LogicalPlan {
    std::string table_name;
    std::vector<std::string> projection;

    explicit TableScanPlan(std::string tbl, std::vector<std::string> proj = {})
        : table_name(std::move(tbl)), projection(std::move(proj)) {}

    std::string format_node() const override {
        if (projection.empty()) return "TableScan: " + table_name;
        std::string p;
        for (size_t i = 0; i < projection.size(); ++i) {
            if (i > 0) p += ", ";
            p += projection[i];
        }
        return "TableScan: " + table_name + ", projection=[" + p + "]";
    }
};

struct FilterPlan : LogicalPlan {
    ExprPtr predicate;
    LogicalPlanPtr input;
    FilterPlan(ExprPtr pred, LogicalPlanPtr in) : predicate(std::move(pred)), input(std::move(in)) {}
    std::vector<LogicalPlanPtr> children() const override { return {input}; }
    std::string format_node() const override { return "Filter: " + predicate->to_string(); }
};

struct ProjectionPlan : LogicalPlan {
    std::vector<ExprPtr> exprs;
    LogicalPlanPtr input;
    bool distinct = false;
    ProjectionPlan(std::vector<ExprPtr> e, LogicalPlanPtr in, bool d = false)
        : exprs(std::move(e)), input(std::move(in)), distinct(d) {}
    std::vector<LogicalPlanPtr> children() const override { return {input}; }
    std::string format_node() const override {
        std::string s = "Projection: ";
        if (distinct) s += "DISTINCT ";
        s += "[";
        for (size_t i = 0; i < exprs.size(); ++i) {
            if (i > 0) s += ", ";
            s += exprs[i]->to_string();
        }
        return s + "]";
    }
};

struct AggregatePlan : LogicalPlan {
    std::vector<ExprPtr> group_exprs;
    std::vector<ExprPtr> aggr_exprs;
    LogicalPlanPtr input;
    AggregatePlan(std::vector<ExprPtr> g, std::vector<ExprPtr> a, LogicalPlanPtr in)
        : group_exprs(std::move(g)), aggr_exprs(std::move(a)), input(std::move(in)) {}
    std::vector<LogicalPlanPtr> children() const override { return {input}; }
    std::string format_node() const override {
        std::string g, a;
        for (size_t i = 0; i < group_exprs.size(); ++i) {
            if (i > 0) g += ", ";
            g += group_exprs[i]->to_string();
        }
        for (size_t i = 0; i < aggr_exprs.size(); ++i) {
            if (i > 0) a += ", ";
            a += aggr_exprs[i]->to_string();
        }
        return "Aggregate: groupBy=[" + g + "], aggr=[" + a + "]";
    }
};

struct JoinPlan : LogicalPlan {
    LogicalPlanPtr left;
    LogicalPlanPtr right;
    std::string join_type;
    std::vector<std::pair<std::string, std::string>> on;
    JoinPlan(LogicalPlanPtr l, LogicalPlanPtr r, std::string jt,
             std::vector<std::pair<std::string, std::string>> cond)
        : left(std::move(l)), right(std::move(r)), join_type(std::move(jt)), on(std::move(cond)) {}
    std::vector<LogicalPlanPtr> children() const override { return {left, right}; }
    std::string format_node() const override {
        std::string c;
        for (size_t i = 0; i < on.size(); ++i) {
            if (i > 0) c += ", ";
            c += on[i].first + "=" + on[i].second;
        }
        return "Join: " + join_type + " ON [" + c + "]";
    }
};

struct SortPlan : LogicalPlan {
    std::vector<SortExpr> exprs;
    LogicalPlanPtr input;
    SortPlan(std::vector<SortExpr> e, LogicalPlanPtr in) : exprs(std::move(e)), input(std::move(in)) {}
    std::vector<LogicalPlanPtr> children() const override { return {input}; }
    std::string format_node() const override {
        std::string s = "Sort: [";
        for (size_t i = 0; i < exprs.size(); ++i) {
            if (i > 0) s += ", ";
            s += exprs[i].to_string();
        }
        return s + "]";
    }
};

struct LimitPlan : LogicalPlan {
    size_t n;
    LogicalPlanPtr input;
    LimitPlan(size_t limit_n, LogicalPlanPtr in) : n(limit_n), input(std::move(in)) {}
    std::vector<LogicalPlanPtr> children() const override { return {input}; }
    std::string format_node() const override { return "Limit: " + std::to_string(n); }
};

struct ExplainPlan : LogicalPlan {
    LogicalPlanPtr inner;
    explicit ExplainPlan(LogicalPlanPtr p) : inner(std::move(p)) {}
    std::vector<LogicalPlanPtr> children() const override { return {inner}; }
    std::string format_node() const override { return "Explain"; }
};

} // namespace arrowfusion
