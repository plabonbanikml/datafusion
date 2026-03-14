#include "querycore/expr_eval.hpp"

#include <regex>
#include <stdexcept>

namespace arrowfusion {

namespace {
std::regex like_to_regex(const std::string& pattern) {
    if (pattern.size() > MAX_LIKE_PATTERN_LEN) {
        throw std::invalid_argument("LIKE pattern exceeds maximum length");
    }
    std::string rx = "^";
    for (char ch : pattern) {
        if (ch == '%') rx += ".*";
        else if (ch == '_') rx += ".";
        else {
            if (std::string(".^$|()[]{}*+?\\").find(ch) != std::string::npos) {
                rx.push_back('\\');
            }
            rx.push_back(ch);
        }
    }
    rx += "$";
    return std::regex(rx);
}
} // namespace

std::vector<Value> eval_expr_columnar(const ExprPtr& expr, const ColumnarTable& table) {
    size_t n = table.num_rows();
    if (auto c = std::dynamic_pointer_cast<const ColumnExpr>(expr)) {
        if (table.has_column(c->name)) return table.column(c->name);
        if (c->relation) {
            std::string prefixed = *c->relation + "." + c->name;
            if (table.has_column(prefixed)) return table.column(prefixed);
        }
        throw std::out_of_range("Column not found: " + c->name);
    }
    if (auto l = std::dynamic_pointer_cast<const LiteralExpr>(expr)) {
        return std::vector<Value>(n, l->value);
    }
    if (auto al = std::dynamic_pointer_cast<const AliasExpr>(expr)) {
        if (table.has_column(al->alias)) return table.column(al->alias);
        return eval_expr_columnar(al->expr, table);
    }
    if (auto ag = std::dynamic_pointer_cast<const AggregateExpr>(expr)) {
        std::string nm = ag->output_name();
        if (table.has_column(nm)) return table.column(nm);
    }
    if (auto u = std::dynamic_pointer_cast<const UnaryExpr>(expr)) {
        auto vals = eval_expr_columnar(u->expr, table);
        std::vector<Value> out;
        out.reserve(n);
        for (const auto& v : vals) {
            if (u->op == "NOT") out.push_back(value_is_null(v) ? Value(std::monostate{}) : Value(!value_to_bool(v)));
            else if (u->op == "-") {
                if (value_is_null(v)) out.push_back(std::monostate{});
                else if (std::holds_alternative<int64_t>(v)) out.push_back(-std::get<int64_t>(v));
                else out.push_back(-value_to_double(v));
            }
            else if (u->op == "IS NULL") out.push_back(value_is_null(v));
            else if (u->op == "IS NOT NULL") out.push_back(!value_is_null(v));
            else throw std::runtime_error("Unsupported unary operator: " + u->op);
        }
        return out;
    }
    if (auto b = std::dynamic_pointer_cast<const BinaryExpr>(expr)) {
        if (b->op == "LIKE") {
            auto rlit = std::dynamic_pointer_cast<const LiteralExpr>(b->right);
            if (!rlit || !std::holds_alternative<std::string>(rlit->value)) {
                throw std::runtime_error("LIKE right operand must be a string literal");
            }
            auto rx = like_to_regex(std::get<std::string>(rlit->value));
            auto lvals = eval_expr_columnar(b->left, table);
            std::vector<Value> out;
            out.reserve(n);
            for (const auto& v : lvals) {
                out.push_back(!value_is_null(v) && std::regex_match(value_to_string(v), rx));
            }
            return out;
        }
        auto lvals = eval_expr_columnar(b->left, table);
        auto rvals = eval_expr_columnar(b->right, table);
        std::vector<Value> out;
        out.reserve(n);
        for (size_t i = 0; i < n; ++i) {
            const auto& lv = lvals[i];
            const auto& rv = rvals[i];
            if (b->op == "AND") { out.push_back(value_to_bool(lv) && value_to_bool(rv)); continue; }
            if (b->op == "OR") { out.push_back(value_to_bool(lv) || value_to_bool(rv)); continue; }
            if (value_is_null(lv) || value_is_null(rv)) { out.push_back(std::monostate{}); continue; }
            if (b->op == "=") out.push_back(value_compare(lv, rv) == 0);
            else if (b->op == "!=") out.push_back(value_compare(lv, rv) != 0);
            else if (b->op == "<") out.push_back(value_compare(lv, rv) < 0);
            else if (b->op == "<=") out.push_back(value_compare(lv, rv) <= 0);
            else if (b->op == ">") out.push_back(value_compare(lv, rv) > 0);
            else if (b->op == ">=") out.push_back(value_compare(lv, rv) >= 0);
            else if (b->op == "+") out.push_back(value_to_double(lv) + value_to_double(rv));
            else if (b->op == "-") out.push_back(value_to_double(lv) - value_to_double(rv));
            else if (b->op == "*") out.push_back(value_to_double(lv) * value_to_double(rv));
            else if (b->op == "/") {
                double d = value_to_double(rv);
                if (d == 0.0) throw std::runtime_error("Division by zero");
                out.push_back(value_to_double(lv) / d);
            } else {
                throw std::runtime_error("Unsupported binary operator: " + b->op);
            }
        }
        return out;
    }
    throw std::runtime_error("Unsupported expression node in eval_expr_columnar");
}

} // namespace arrowfusion
