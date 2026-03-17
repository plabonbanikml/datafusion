#include "querycore/lexer.hpp"

#include <algorithm>
#include <cctype>
#include <unordered_set>

namespace arrowfusion {

namespace {
const std::unordered_set<std::string> KEYWORDS = {
    "SELECT", "FROM", "WHERE", "AND", "OR", "NOT", "AS", "ON", "JOIN",
    "INNER", "LEFT", "GROUP", "BY", "ORDER", "ASC", "DESC", "LIMIT",
    "EXPLAIN", "TRUE", "FALSE", "NULL", "IS", "LIKE", "DISTINCT"
};

std::string to_upper(std::string s) {
    std::transform(s.begin(), s.end(), s.begin(),
                   [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return s;
}
} // namespace

std::vector<Token> tokenize(const std::string& sql) {
    if (sql.size() > MAX_SQL_LENGTH) {
        throw SQLSyntaxError("SQL query exceeds maximum length");
    }
    std::vector<Token> tokens;
    size_t i = 0;
    size_t n = sql.size();

    while (i < n) {
        char ch = sql[i];
        if (std::isspace(static_cast<unsigned char>(ch))) {
            ++i;
            continue;
        }
        if (ch == '-' && i + 1 < n && sql[i + 1] == '-') {
            while (i < n && sql[i] != '\n') ++i;
            continue;
        }
        if (ch == ',') { tokens.push_back({TokenType::COMMA, ",", i++}); continue; }
        if (ch == '.') { tokens.push_back({TokenType::DOT, ".", i++}); continue; }
        if (ch == '(') { tokens.push_back({TokenType::LPAREN, "(", i++}); continue; }
        if (ch == ')') { tokens.push_back({TokenType::RPAREN, ")", i++}); continue; }
        if (ch == '*') { tokens.push_back({TokenType::STAR, "*", i++}); continue; }
        if (ch == ';') { tokens.push_back({TokenType::SEMICOLON, ";", i++}); continue; }

        if (ch == '=' || ch == '!' || ch == '<' || ch == '>' || ch == '+' || ch == '-' || ch == '/') {
            if (i + 1 < n) {
                std::string two = sql.substr(i, 2);
                if (two == "!=" || two == "<>" || two == "<=" || two == ">=") {
                    tokens.push_back({TokenType::OP, two, i});
                    i += 2;
                    continue;
                }
            }
            tokens.push_back({TokenType::OP, std::string(1, ch), i++});
            continue;
        }

        if (ch == '\'' || ch == '"') {
            char quote = ch;
            size_t start = i++;
            std::string buf;
            bool closed = false;
            while (i < n) {
                if (sql[i] == quote) {
                    if (i + 1 < n && sql[i + 1] == quote) {
                        buf.push_back(quote);
                        i += 2;
                        continue;
                    }
                    closed = true;
                    ++i;
                    break;
                }
                buf.push_back(sql[i++]);
            }
            if (!closed) {
                throw SQLSyntaxError("Unterminated string literal at pos " + std::to_string(start));
            }
            tokens.push_back({quote == '\'' ? TokenType::STRING : TokenType::IDENT, buf, start});
            continue;
        }

        if (std::isdigit(static_cast<unsigned char>(ch))) {
            size_t start = i;
            bool has_dot = false;
            while (i < n && (std::isdigit(static_cast<unsigned char>(sql[i])) || (sql[i] == '.' && !has_dot))) {
                if (sql[i] == '.') has_dot = true;
                ++i;
            }
            tokens.push_back({TokenType::NUMBER, sql.substr(start, i - start), start});
            continue;
        }

        if (std::isalpha(static_cast<unsigned char>(ch)) || ch == '_') {
            size_t start = i;
            while (i < n && (std::isalnum(static_cast<unsigned char>(sql[i])) || sql[i] == '_')) {
                ++i;
            }
            std::string word = sql.substr(start, i - start);
            std::string upper = to_upper(word);
            if (KEYWORDS.find(upper) != KEYWORDS.end()) {
                tokens.push_back({TokenType::KEYWORD, upper, start});
            } else {
                tokens.push_back({TokenType::IDENT, word, start});
            }
            continue;
        }

        throw SQLSyntaxError("Unexpected character '" + std::string(1, ch) + "' at pos " + std::to_string(i));
    }

    tokens.push_back({TokenType::END_OF_FILE, "", n});
    return tokens;
}

} // namespace arrowfusion
