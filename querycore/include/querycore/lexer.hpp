#pragma once

#include <stdexcept>
#include <string>
#include <vector>

namespace arrowfusion {

constexpr size_t MAX_SQL_LENGTH = 65536;

class SQLSyntaxError : public std::runtime_error {
public:
    using std::runtime_error::runtime_error;
};

enum class TokenType {
    KEYWORD,
    IDENT,
    NUMBER,
    STRING,
    OP,
    COMMA,
    DOT,
    LPAREN,
    RPAREN,
    STAR,
    SEMICOLON,
    END_OF_FILE
};

struct Token {
    TokenType type;
    std::string value;
    size_t pos;
};

std::vector<Token> tokenize(const std::string& sql);

} // namespace arrowfusion
