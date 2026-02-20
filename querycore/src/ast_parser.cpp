#include "querycore/ast_parser.hpp"
#include "querycore/lexer.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace arrowfusion {

namespace {

const std::unordered_set<std::string> AGGREGATE_FUNCS = {
    "COUNT", "SUM", "AVG", "MIN", "MAX"
};

std::string to_upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}

class Parser {
public:
    explicit Parser(const std::vector<Token>& tokens) : tokens_(tokens) {}

    LogicalPlanPtr parse() {
        if (match_keyword("EXPLAIN")) {
            auto inner = parse_select();
            if (peek().type == TokenType::SEMICOLON) advance();
            if (peek().type != TokenType::END_OF_FILE) {
                throw SQLSyntaxError("Unexpected trailing token: " + peek().value);
            }
            return std::make_shared<ExplainPlan>(inner);
        }
        auto plan = parse_select();
        if (peek().type == TokenType::SEMICOLON) advance();
        if (peek().type != TokenType::END_OF_FILE) {
            throw SQLSyntaxError("Unexpected trailing token: " + peek().value);
        }
        return plan;
    }

private:
    const std::vector<Token>& tokens_;
    size_t pos_ = 0;
    int depth_ = 0;

    const Token& peek() const { return tokens_[pos_]; }
    const Token& advance() { return tokens_[pos_++]; }

    bool match_keyword(const std::string& kw) {
        if (peek().type == TokenType::KEYWORD && peek().value == kw) {
            advance();
            return true;
        }
        return false;
    }

    Token expect_keyword(const std::string& kw) {
        if (peek().type == TokenType::KEYWORD && peek().value == kw) {
            return advance();
        }
        throw SQLSyntaxError("Expected keyword " + kw + ", got '" + peek().value + "'");
    }

    Token expect(TokenType t) {
        if (peek().type == t) {
            return advance();
        }
        throw SQLSyntaxError("Unexpected token '" + peek().value + "' at pos " + std::to_string(peek().pos));
    }

    static bool contains_aggregate(const ExprPtr& expr) {
        if (std::dynamic_pointer_cast<const AggregateExpr>(expr)) return true;
        if (auto a = std::dynamic_pointer_cast<const AliasExpr>(expr)) return contains_aggregate(a->expr);
        if (auto b = std::dynamic_pointer_cast<const BinaryExpr>(expr)) {
            return contains_aggregate(b->left) || contains_aggregate(b->right);
        }
        if (auto u = std::dynamic_pointer_cast<const UnaryExpr>(expr)) return contains_aggregate(u->expr);
        return false;
    }

    LogicalPlanPtr parse_select() {
        expect_keyword("SELECT");
        bool distinct = match_keyword("DISTINCT");
        auto select_exprs = parse_select_list();

        expect_keyword("FROM");
        LogicalPlanPtr plan = parse_table_ref();

        while (peek().type == TokenType::KEYWORD &&
               (peek().value == "JOIN" || peek().value == "INNER" || peek().value == "LEFT")) {
            std::string join_type = "INNER";
            if (match_keyword("LEFT")) {
                join_type = "LEFT";
            } else {
                match_keyword("INNER");
            }
            expect_keyword("JOIN");
            auto right_scan = parse_table_ref();
            expect_keyword("ON");
            auto left_col = parse_column_ref();
            auto op = expect(TokenType::OP);
            if (op.value != "=") {
                throw SQLSyntaxError("Only '=' is supported in JOIN ON");
            }
            auto right_col = parse_column_ref();
            plan = std::make_shared<JoinPlan>(
                plan, right_scan, join_type,
                std::vector<std::pair<std::string, std::string>>{{left_col->name, right_col->name}});
        }

        if (match_keyword("WHERE")) {
            auto pred = parse_expr();
            plan = std::make_shared<FilterPlan>(pred, plan);
        }

        std::vector<ExprPtr> group_exprs;
        if (match_keyword("GROUP")) {
            expect_keyword("BY");
            group_exprs.push_back(parse_expr());
            while (peek().type == TokenType::COMMA) {
                advance();
                group_exprs.push_back(parse_expr());
            }
        }

        bool has_aggr = false;
        for (const auto& e : select_exprs) {
            if (contains_aggregate(e)) {
                has_aggr = true;
                break;
            }
        }

        if (!group_exprs.empty() || has_aggr) {
            std::vector<ExprPtr> aggr_exprs;
            std::vector<ExprPtr> non_aggr;
            for (const auto& e : select_exprs) {
                if (contains_aggregate(e)) aggr_exprs.push_back(e);
                else non_aggr.push_back(e);
            }
            plan = std::make_shared<AggregatePlan>(
                group_exprs, aggr_exprs.empty() ? non_aggr : aggr_exprs, plan);
            if (!non_aggr.empty() && !aggr_exprs.empty()) {
                plan = std::make_shared<ProjectionPlan>(select_exprs, plan, distinct);
            }
        } else {
            bool is_all_star = select_exprs.size() == 1 &&
                               std::dynamic_pointer_cast<const WildcardExpr>(select_exprs[0]) != nullptr;
            if (!is_all_star || distinct) {
                plan = std::make_shared<ProjectionPlan>(select_exprs, plan, distinct);
            }
        }

        if (match_keyword("ORDER")) {
            expect_keyword("BY");
            std::vector<SortExpr> sorts;
            while (true) {
                auto expr = parse_expr();
                bool asc = true;
                if (match_keyword("DESC")) asc = false;
                else match_keyword("ASC");
                sorts.push_back(SortExpr{expr, asc});
                if (peek().type == TokenType::COMMA) advance();
                else break;
            }
            plan = std::make_shared<SortPlan>(std::move(sorts), plan);
        }

        if (match_keyword("LIMIT")) {
            auto num_tok = expect(TokenType::NUMBER);
            if (num_tok.value.find('.') != std::string::npos) {
                throw SQLSyntaxError("LIMIT must be a non-negative integer");
            }
            size_t n = std::stoull(num_tok.value);
            plan = std::make_shared<LimitPlan>(n, plan);
        }

        return plan;
    }

    std::vector<ExprPtr> parse_select_list() {
        std::vector<ExprPtr> exprs;
        while (true) {
            if (peek().type == TokenType::STAR) {
                advance();
                exprs.push_back(std::make_shared<WildcardExpr>());
            } else {
                auto e = parse_expr();
                if (match_keyword("AS")) {
                    auto alias_tok = expect(TokenType::IDENT);
                    e = std::make_shared<AliasExpr>(e, alias_tok.value);
                }
                exprs.push_back(e);
            }
            if (peek().type == TokenType::COMMA) advance();
            else break;
        }
        return exprs;
    }

    std::shared_ptr<const TableScanPlan> parse_table_ref() {
        auto ident = expect(TokenType::IDENT);
        if (match_keyword("AS")) {
            expect(TokenType::IDENT);
        } else if (peek().type == TokenType::IDENT) {
            advance();
        }
        return std::make_shared<TableScanPlan>(ident.value);
    }

    std::shared_ptr<const ColumnExpr> parse_column_ref() {
        auto ident = expect(TokenType::IDENT);
        if (peek().type == TokenType::DOT) {
            advance();
            auto col_tok = expect(TokenType::IDENT);
            return std::make_shared<ColumnExpr>(col_tok.value, ident.value);
        }
        return std::make_shared<ColumnExpr>(ident.value);
    }

    ExprPtr parse_expr() {
        if (++depth_ > MAX_RECURSION_DEPTH) {
            throw SQLSyntaxError("Expression nesting exceeds max depth");
        }
        struct DepthGuard {
            int& d;
            ~DepthGuard() { --d; }
        } guard{depth_};
        return parse_or();
    }

    ExprPtr parse_or() {
        auto left = parse_and();
        while (match_keyword("OR")) {
            left = std::make_shared<BinaryExpr>(left, "OR", parse_and());
        }
        return left;
    }

    ExprPtr parse_and() {
        auto left = parse_not();
        while (match_keyword("AND")) {
            left = std::make_shared<BinaryExpr>(left, "AND", parse_not());
        }
        return left;
    }

    ExprPtr parse_not() {
        if (match_keyword("NOT")) {
            return std::make_shared<UnaryExpr>("NOT", parse_not());
        }
        return parse_comparison();
    }

    ExprPtr parse_comparison() {
        auto left = parse_additive();
        if (peek().type == TokenType::OP &&
            (peek().value == "=" || peek().value == "!=" || peek().value == "<>" ||
             peek().value == "<" || peek().value == "<=" || peek().value == ">" || peek().value == ">=")) {
            std::string op = advance().value;
            if (op == "<>") op = "!=";
            return std::make_shared<BinaryExpr>(left, op, parse_additive());
        }
        if (match_keyword("IS")) {
            bool is_not = match_keyword("NOT");
            expect_keyword("NULL");
            return std::make_shared<UnaryExpr>(is_not ? "IS NOT NULL" : "IS NULL", left);
        }
        if (match_keyword("LIKE")) {
            return std::make_shared<BinaryExpr>(left, "LIKE", parse_additive());
        }
        return left;
    }

    ExprPtr parse_additive() {
        auto left = parse_multiplicative();
        while (peek().type == TokenType::OP && (peek().value == "+" || peek().value == "-")) {
            std::string op = advance().value;
            left = std::make_shared<BinaryExpr>(left, op, parse_multiplicative());
        }
        return left;
    }

    ExprPtr parse_multiplicative() {
        auto left = parse_primary();
        while ((peek().type == TokenType::OP && peek().value == "/") || peek().type == TokenType::STAR) {
            auto tok = advance();
            std::string op = (tok.type == TokenType::STAR) ? "*" : tok.value;
            left = std::make_shared<BinaryExpr>(left, op, parse_primary());
        }
        return left;
    }

    ExprPtr parse_primary() {
        const auto& tok = peek();
        if (tok.type == TokenType::LPAREN) {
            advance();
            auto e = parse_expr();
            expect(TokenType::RPAREN);
            return e;
        }
        if (tok.type == TokenType::NUMBER) {
            advance();
            if (tok.value.find('.') != std::string::npos) {
                return std::make_shared<LiteralExpr>(std::stod(tok.value));
            }
            return std::make_shared<LiteralExpr>(static_cast<int64_t>(std::stoll(tok.value)));
        }
        if (tok.type == TokenType::STRING) {
            advance();
            return std::make_shared<LiteralExpr>(tok.value);
        }
        if (tok.type == TokenType::KEYWORD &&
            (tok.value == "TRUE" || tok.value == "FALSE" || tok.value == "NULL")) {
            advance();
            if (tok.value == "NULL") return std::make_shared<LiteralExpr>(std::monostate{});
            return std::make_shared<LiteralExpr>(tok.value == "TRUE");
        }
        if (tok.type == TokenType::OP && tok.value == "-") {
            advance();
            auto inner = parse_primary();
            if (auto l = std::dynamic_pointer_cast<const LiteralExpr>(inner)) {
                if (std::holds_alternative<int64_t>(l->value)) {
                    return std::make_shared<LiteralExpr>(-std::get<int64_t>(l->value));
                }
                if (std::holds_alternative<double>(l->value)) {
                    return std::make_shared<LiteralExpr>(-std::get<double>(l->value));
                }
            }
            return std::make_shared<UnaryExpr>("-", inner);
        }
        if (tok.type == TokenType::IDENT) {
            auto ident = advance();
            if (peek().type == TokenType::LPAREN) {
                std::string fname = to_upper(ident.value);
                if (AGGREGATE_FUNCS.find(fname) == AGGREGATE_FUNCS.end()) {
                    throw SQLSyntaxError("Unsupported function: " + ident.value);
                }
                advance();
                bool distinct = match_keyword("DISTINCT");
                ExprPtr arg;
                if (peek().type == TokenType::STAR) {
                    advance();
                    arg = std::make_shared<WildcardExpr>();
                } else {
                    arg = parse_expr();
                }
                expect(TokenType::RPAREN);
                return std::make_shared<AggregateExpr>(fname, arg, distinct);
            }
            if (peek().type == TokenType::DOT) {
                advance();
                if (peek().type == TokenType::STAR) {
                    advance();
                    return std::make_shared<WildcardExpr>(ident.value);
                }
                auto col_tok = expect(TokenType::IDENT);
                return std::make_shared<ColumnExpr>(col_tok.value, ident.value);
            }
            return std::make_shared<ColumnExpr>(ident.value);
        }
        throw SQLSyntaxError("Unexpected token '" + tok.value + "' at pos " + std::to_string(tok.pos));
    }
};

} // namespace

LogicalPlanPtr parse_sql(const std::string& sql) {
    auto tokens = tokenize(sql);
    return Parser(tokens).parse();
}

} // namespace arrowfusion
