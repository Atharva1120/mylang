#include <fstream>
#include <iostream>
#include <string>
#include "lexer.h"
#include "parser.h"
 
void run(const std::vector<std::string>& source, Env& env) {
    std::vector<std::vector<Token>> lines;
    for (const auto& s : source) {
        auto t = tokenize(s);
        if (!t.empty()) lines.push_back(std::move(t));
    }
    ProgramParser parser(std::move(lines));
    Block program = parser.parseProgram();  
    execBlock(program, env);                
}

 
int blockChange(const std::string& line) {
    int change = 0;
    try {
        for (const auto& t : tokenize(line)) {
            if (t.type != TokenType::Symbol) continue;
            if (t.text == "{") change++;
            if (t.text == "}") change--;
        }
    } catch (...) {}
    return change;
}

int main(int argc, char* argv[]) {
    Env env;

    if (argc > 1) {                                 
        std::ifstream file(argv[1]);
        if (!file) { std::cout << "Cannot open " << argv[1] << '\n'; return 1; }
        std::vector<std::string> source;
        std::string line;
        while (std::getline(file, line)) source.push_back(line);
        try { run(source, env); }
        catch (const std::exception& e) { std::cout << "Error: " << e.what() << '\n'; return 1; }
        return 0;
    }

    std::string line;                                // interactive REPL
    while (std::cout << "> " && std::getline(std::cin, line)) {
        if (line == "exit") break;
        std::vector<std::string> source{line};
        int depth = blockChange(line);
        while (depth > 0 && std::cout << "... " && std::getline(std::cin, line)) {
            source.push_back(line);
            depth += blockChange(line);
        }
        try { run(source, env); }
        catch (const std::exception& e) { std::cout << "Error: " << e.what() << '\n'; }
    }
}