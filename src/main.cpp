#include <iostream>
#include <string>
#include "lexer.h"

int main() {
    std::string line;
    while (std::cout << "> " && std::getline(std::cin, line)) {
        if (line == "exit") break;
        for (const Token& t : tokenize(line))
    std::cout << static_cast<int>(t.type) << " : " << t.text << '\n';
    }
}