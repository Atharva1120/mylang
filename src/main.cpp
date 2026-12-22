#include <iostream>
#include <string>
#include "lexer.h"
#include "parser.h"

int main() {
    Env env;   
    std::string line;
    while (std::cout << "> " && std::getline(std::cin, line)) {
        if (line == "exit") break;
        try {
            auto tokens = tokenize(line);
            if (tokens.empty()) continue;
            Parser parser(tokens);
            parser.statement()->exec(env);
        } catch (const std::exception& e) {
            std::cout << "Error: " << e.what() << '\n';
        }
    }
}