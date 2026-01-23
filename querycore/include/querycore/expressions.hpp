#pragma once

#include "types.hpp"
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <utility>

namespace arrowfusion {

struct Expr;
using ExprPtr = std::shared_ptr<const Expr>;

struct Expr {
    virtual ~Expr() = default;
    virtual std::set<std::string> referenced_columns() const { return {}; }
    virtual std::string output_name() const = 0;
    virtual std::string to_string() const = 0;
};

struct ColumnExpr : Expr {
    std::string name;
    std::optional<std::string> relation;

    explicit ColumnExpr(std::string n, std::optional<std::string> rel = std::nullopt)
        : name(std::move(n)), relation(std::move(rel)) {}

    std::set<std::string> referenced_columns() const override { return {name}; }
    std::string output_name() const override { return name; }
    std::string to_string() const override {
        return relation ? (*relation + "." + name) : name;
    }
};

struct LiteralExpr : Expr {
    Value value;
    explicit LiteralExpr(Value v) : value(std::move(v)) {}
    std::string output_name() const override { return value_to_string(value); }
    std::string to_string() const override {
        if (std::holds_alternative<std::string>(value)) {
            return "'" + std::get<std::string>(value) + "'";
        }
        return value_to_string(value);
    }
};

struct WildcardExpr : Expr {
    std::optional<std::string> relation;
    explicit WildcardExpr(std::optional<std::string> rel = std::nullopt)
        : relation(std::move(rel)) {}
    std::string output_name() const override { return "*"; }
    std::string to_string() const override { return relation ? (*relation + ".*") : "*"; }
};

struct UnaryExpr : Expr {
    std::string op;
    ExprPtr expr;
    UnaryExpr(std::string o, ExprPtr e) : op(std::move(o)), expr(std::move(e)) {}
    std::set<std::string> referenced_columns() const override { return expr->referenced_columns(); }
    std::string output_name() const override { return op + "(" + expr->output_name() + ")"; }
    std::string to_string() const override { return op + " " + expr->to_string(); }
};

struct BinaryExpr : Expr {
    ExprPtr left;
    std::string op;
    ExprPtr right;
    BinaryExpr(ExprPtr l, std::string o, ExprPtr r)
        : left(std::move(l)), op(std::move(o)), right(std::move(r)) {}
    std::set<std::string> referenced_columns() const override {
        auto s = left->referenced_columns();
        auto r = right->referenced_columns();
        s.insert(r.begin(), r.end());
        return s;
    }
    std::string output_name() const override {
        return "(" + left->output_name() + " " + op + " " + right->output_name() + ")";
    }
    std::string to_string() const override {
        return "(" + left->to_string() + " " + op + " " + right->to_string() + ")";
    }
};

struct AggregateExpr : Expr {
    std::string func;
    ExprPtr expr;
    bool distinct = false;
    AggregateExpr(std::string f, ExprPtr e, bool d = false)
        : func(std::move(f)), expr(std::move(e)), distinct(d) {}
    std::set<std::string> referenced_columns() const override {
        if (std::dynamic_pointer_cast<const WildcardExpr>(expr)) return {};
        return expr->referenced_columns();
    }
    std::string output_name() const override {
        return func + "_" + expr->output_name();
    }
    std::string to_string() const override {
        return func + "(" + (distinct ? "DISTINCT " : "") + expr->to_string() + ")";
    }
};

struct AliasExpr : Expr {
    ExprPtr expr;
    std::string alias;
    AliasExpr(ExprPtr e, std::string a) : expr(std::move(e)), alias(std::move(a)) {}
    std::set<std::string> referenced_columns() const override { return expr->referenced_columns(); }
    std::string output_name() const override { return alias; }
    std::string to_string() const override { return expr->to_string() + " AS " + alias; }
};

struct SortExpr {
    ExprPtr expr;
    bool ascending = true;
    std::string to_string() const {
        return expr->to_string() + (ascending ? " ASC" : " DESC");
    }
};

inline ExprPtr col(const std::string& name) { return std::make_shared<ColumnExpr>(name); }
inline ExprPtr lit(Value v) { return std::make_shared<LiteralExpr>(std::move(v)); }
inline ExprPtr alias(ExprPtr e, const std::string& name) { return std::make_shared<AliasExpr>(std::move(e), name); }
inline ExprPtr count(ExprPtr e = std::make_shared<WildcardExpr>()) { return std::make_shared<AggregateExpr>("COUNT", std::move(e)); }
inline ExprPtr sum_(ExprPtr e) { return std::make_shared<AggregateExpr>("SUM", std::move(e)); }
inline ExprPtr avg(ExprPtr e) { return std::make_shared<AggregateExpr>("AVG", std::move(e)); }
inline ExprPtr min_(ExprPtr e) { return std::make_shared<AggregateExpr>("MIN", std::move(e)); }
inline ExprPtr max_(ExprPtr e) { return std::make_shared<AggregateExpr>("MAX", std::move(e)); }
inline ExprPtr eq(ExprPtr l, ExprPtr r) { return std::make_shared<BinaryExpr>(std::move(l), "=", std::move(r)); }
inline ExprPtr gt(ExprPtr l, ExprPtr r) { return std::make_shared<BinaryExpr>(std::move(l), ">", std::move(r)); }
inline ExprPtr gte(ExprPtr l, ExprPtr r) { return std::make_shared<BinaryExpr>(std::move(l), ">=", std::move(r)); }

} // namespace arrowfusion
