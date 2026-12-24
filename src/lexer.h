#pragma once
#include <cctype>
#include <stdexcept>
#include <string>
#include <vector>

// ===== Rename your language's keywords HERE (this is the only place) =====
inline constexpr const char* KW_PRINT     = "print";
inline constexpr const char* KW_WHEN      = "when";       // like "if"
inline constexpr const char* KW_OTHERWISE = "otherwise";  // like "else"
inline constexpr const char* KW_REPEAT    = "repeat";     // like "while"
inline constexpr const char* KW_FUNC      = "func";       // defines a function
inline constexpr const char* KW_RETURN    = "give";       // like "return"
inline constexpr const char* KW_ARRAY     = "array";      // declares an array
inline constexpr const char* KW_LET       = "let";        // declares a variable
inline constexpr const char* KW_BREAK     = "break";      // exits a loop
inline constexpr const char* KW_CONTINUE  = "continue";   // skips to next loop iteration
inline constexpr const char* KW_FOR       = "for";        // for loop
inline constexpr const char* KW_AND       = "and";
inline constexpr const char* KW_OR        = "or";
inline constexpr const char* KW_NOT       = "not";
// =========================================================================

inline bool isKeyword(const std::string& w) {
    return w == KW_PRINT || w == KW_WHEN || w == KW_OTHERWISE || w == KW_REPEAT ||
           w == KW_FOR || w == KW_FUNC || w == KW_RETURN || w == KW_ARRAY ||
           w == KW_LET || w == KW_BREAK || w == KW_CONTINUE ||
           w == KW_AND || w == KW_OR || w == KW_NOT;
}


enum class TokenType { Keyword, Word, Number, Symbol, String };

struct Token {
    TokenType type;
    std::string text;
    int col = 1;
};

inline std::vector<Token> tokenize(const std::string& line) {
    std::vector<Token> tokens;
    size_t i = 0;
    while (i < line.size()) {
        unsigned char c = line[i];
        size_t start = i;
        int col = (int)start + 1;
        if (std::isspace(c)) {
            i++;
        } else if (c == '#') {                       // comment: ignore rest of line
            break;
        } else if (c == '"') {
            i++;
            size_t textStart = i;
            while (i < line.size() && line[i] != '"') i++;
            if (i >= line.size()) throw std::runtime_error("Text is missing its closing quote");
            tokens.push_back({TokenType::String, line.substr(textStart, i - textStart), col});
            i++;
        } else if (std::isdigit(c)) {
            while (i < line.size() && (std::isdigit((unsigned char)line[i]) || line[i] == '.')) i++;
            tokens.push_back({TokenType::Number, line.substr(start, i - start), col});
        } else if (std::isalpha(c) || c == '_') {
            while (i < line.size() && (std::isalnum((unsigned char)line[i]) || line[i] == '_')) i++;
            std::string word = line.substr(start, i - start);
            tokens.push_back({isKeyword(word) ? TokenType::Keyword : TokenType::Word, word, col});
        } else {
            // two-character symbols: == != <= >=
            if (i + 1 < line.size() && line[i + 1] == '=' &&
                (c == '=' || c == '!' || c == '<' || c == '>')) {
                tokens.push_back({TokenType::Symbol, line.substr(i, 2), col});
                i += 2;
            } else {
                tokens.push_back({TokenType::Symbol, std::string(1, c), col});
                i++;
            }
        }
    }
    return tokens;
}
