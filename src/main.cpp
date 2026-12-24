#include <fstream>
#include <iostream>
#include <string>
#include "lexer.h"
#include "parser.h"

// Turn lines of source text into a program and run it.
void run(const std::vector<std::string>& source, Env& env) {
    std::vector<std::vector<Token>> lines;
    std::vector<int> numbers;
    for (size_t i = 0; i < source.size(); i++) {
        std::vector<Token> t;
        try { t = tokenize(source[i]); }
        catch (const std::runtime_error& e) { throw LangError(e.what(), (int)i + 1); }
        if (!t.empty()) {
            lines.push_back(std::move(t));
            numbers.push_back((int)i + 1);
        }
    }
    ProgramParser parser(std::move(lines), std::move(numbers));
    Block program = parser.parseProgram();   // parse everything first...
    execBlock(program, env);                 // ...then run it
}

// How many blocks a line opens ({) minus closes (}). Used by the REPL.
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

void report(const LangError& e, bool showLine) {
    if (showLine) {
        std::cout << "Error on line " << e.line;
        if (e.col > 0) std::cout << ", col " << e.col;
        std::cout << ": " << e.what() << '\n';
    } else {
        std::cout << "Error: " << e.what() << '\n';
    }
}


int main(int argc, char* argv[]) {
    auto env = std::make_shared<Env>();

    if (argc > 1) {                                  // ./mylang file.my
        std::ifstream file(argv[1]);
        if (!file) { std::cout << "Cannot open " << argv[1] << '\n'; return 1; }
        std::vector<std::string> source;
        std::string line;
        while (std::getline(file, line)) source.push_back(line);
        try { run(source, *env); }
        catch (const LangError& e) { report(e, true); return 1; }
        catch (const std::exception& e) { std::cout << "Error: " << e.what() << '\n'; return 1; }
        return 0;
    }

    g_repl = true;                                   // show results of bare expressions
    std::string line;                                // interactive REPL
    while (std::cout << "> " && std::getline(std::cin, line)) {
        if (line == "exit") break;
        std::vector<std::string> source{line};
        int depth = blockChange(line);
        while (depth > 0 && std::cout << "... " && std::getline(std::cin, line)) {
            source.push_back(line);
            depth += blockChange(line);
        }
        try { run(source, *env); }
        catch (const LangError& e) { report(e, source.size() > 1); }
        catch (const std::exception& e) { std::cout << "Error: " << e.what() << '\n'; }
    }
}