#pragma once
#include <cctype>
#include <string>
#include <vector>

enum class TokenType { Keyword, Word, Number, Symbol, String };

struct Token {
    TokenType type;
    std::string text;
};

inline std::vector<Token> tokenize(const std::string& line) {
    std::vector<Token> tokens;
    size_t i = 0;
    while (i < line.size()) {
        unsigned char c = line[i];
        size_t start = i;
        if (std::isspace(c)) {
            i++;                      
        } else if(c=='"'){
            i++;
            size_t textStart = i ;
            while (i<line.size()&&line[i]!='"') i++;
            tokens.push_back({TokenType::String,line.substr(textStart,i-textStart)});
            i++;
        } else if (std::isdigit(c)) {
            while (i < line.size() && std::isdigit((unsigned char)line[i])) i++;
            tokens.push_back({TokenType::Number, line.substr(start, i - start)});
        } else if (std::isalpha(c)) {
            while (i < line.size() && std::isalnum((unsigned char)line[i])) i++;
            std::string word = line.substr(start, i - start);
            TokenType type = (word == "print") ? TokenType::Keyword : TokenType::Word;
            tokens.push_back({type, word});
        } else {
            tokens.push_back({TokenType::Symbol, std::string(1, c)});
            i++;
        }
    }
    return tokens;
}