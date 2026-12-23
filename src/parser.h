#pragma once
#include <cmath>
#include <iomanip>
#include <iostream>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
#include "lexer.h"

 
using Value = std::variant<double, std::string, bool>;
using Env = std::map<std::string, Value>;  

inline std::string toString(const Value& v) {
    if (std::holds_alternative<std::string>(v)) return std::get<std::string>(v);
    if (std::holds_alternative<bool>(v)) return std::get<bool>(v) ? "true" : "false";
    std::ostringstream out;
    out << std::setprecision(15) << std::get<double>(v);
    return out.str();
}

inline bool truthy(const Value& v) {
    if (std::holds_alternative<bool>(v)) return std::get<bool>(v);
    if (std::holds_alternative<double>(v)) return std::get<double>(v) != 0;
    return !std::get<std::string>(v).empty();
}

 
struct Expr {
    virtual ~Expr() = default;
    virtual Value eval(Env& env) const = 0;
};

struct LiteralExpr : Expr {
    Value value;
    LiteralExpr(Value v) : value(std::move(v)) {}
    Value eval(Env&) const override { return value; }
};

struct VarExpr : Expr {
    std::string name;
    VarExpr(std::string n) : name(std::move(n)) {}
    Value eval(Env& env) const override {
        auto it = env.find(name);
        if (it == env.end()) throw std::runtime_error("Undefined variable: " + name);
        return it->second;
    }
};

struct BinaryExpr : Expr {
    std::string op;
    std::unique_ptr<Expr> left, right;
    BinaryExpr(std::string o, std::unique_ptr<Expr> l, std::unique_ptr<Expr> r)
        : op(std::move(o)), left(std::move(l)), right(std::move(r)) {}

    Value eval(Env& env) const override {
        Value a = left->eval(env), b = right->eval(env);

        if (op == "==") return a == b;
        if (op == "!=") return !(a == b);

        bool aNum = std::holds_alternative<double>(a), bNum = std::holds_alternative<double>(b);
        bool aStr = std::holds_alternative<std::string>(a), bStr = std::holds_alternative<std::string>(b);

        if (op == "<" || op == ">" || op == "<=" || op == ">=") {
            if (aNum && bNum) return compare(std::get<double>(a), std::get<double>(b));
            if (aStr && bStr) return compare(std::get<std::string>(a), std::get<std::string>(b));
            throw std::runtime_error("Cannot compare these two values with '" + op + "'");
        }

        if (op == "+" && (aStr || bStr)) return toString(a) + toString(b);   // join text
        if (!aNum || !bNum) throw std::runtime_error("Cannot use '" + op + "' on text or true/false");

        double x = std::get<double>(a), y = std::get<double>(b);
        if (op == "+") return x + y;
        if (op == "-") return x - y;
        if (op == "*") return x * y;
        if (op == "/" || op == "%") {
            if (y == 0) throw std::runtime_error("Division by zero");
            return op == "/" ? x / y : std::fmod(x, y);
        }
        throw std::runtime_error("Unknown operator " + op);
    }

private:
    template <typename T> bool compare(const T& x, const T& y) const {
        if (op == "<") return x < y;
        if (op == ">") return x > y;
        if (op == "<=") return x <= y;
        return x >= y;
    }
};

 
struct Stmt {
    virtual ~Stmt() = default;
    virtual void exec(Env& env) const = 0;
};
using Block = std::vector<std::unique_ptr<Stmt>>;

inline void execBlock(const Block& b, Env& env) {
    for (const auto& s : b) s->exec(env);
}

struct PrintStmt : Stmt {
    std::unique_ptr<Expr> expr;
    PrintStmt(std::unique_ptr<Expr> e) : expr(std::move(e)) {}
    void exec(Env& env) const override { std::cout << toString(expr->eval(env)) << '\n'; }
};

struct AssignStmt : Stmt {
    std::string name;
    std::unique_ptr<Expr> expr;
    AssignStmt(std::string n, std::unique_ptr<Expr> e) : name(std::move(n)), expr(std::move(e)) {}
    void exec(Env& env) const override { env[name] = expr->eval(env); }
};

 
struct IfStmt : Stmt {
    struct Branch { std::unique_ptr<Expr> cond; Block body; };
    std::vector<Branch> branches;
    Block elseBody;
    void exec(Env& env) const override {
        for (const auto& br : branches) {
            if (truthy(br.cond->eval(env))) { execBlock(br.body, env); return; }
        }
        execBlock(elseBody, env);
    }
};

 
class Parser {
    std::vector<Token> tokens;
    size_t pos;

    bool matchSymbol(const std::string& s) {
        if (pos < tokens.size() && tokens[pos].type == TokenType::Symbol && tokens[pos].text == s) {
            pos++;
            return true;
        }
        return false;
    }

    
    std::unique_ptr<Expr> comparison() {
        auto left = expression();
        for (const char* op : {"==", "!=", "<=", ">=", "<", ">"}) {
            if (matchSymbol(op)) return std::make_unique<BinaryExpr>(op, std::move(left), expression());
        }
        return left;
    }

    std::unique_ptr<Expr> expression() {
        auto left = term();
        while (true) {
            if (matchSymbol("+")) left = std::make_unique<BinaryExpr>("+", std::move(left), term());
            else if (matchSymbol("-")) left = std::make_unique<BinaryExpr>("-", std::move(left), term());
            else break;
        }
        return left;
    }

    std::unique_ptr<Expr> term() {
        auto left = factor();
        while (true) {
            if (matchSymbol("*")) left = std::make_unique<BinaryExpr>("*", std::move(left), factor());
            else if (matchSymbol("/")) left = std::make_unique<BinaryExpr>("/", std::move(left), factor());
            else if (matchSymbol("%")) left = std::make_unique<BinaryExpr>("%", std::move(left), factor());
            else break;
        }
        return left;
    }

    std::unique_ptr<Expr> factor() {
        if (pos >= tokens.size()) throw std::runtime_error("Line ended too early");
        const Token& t = tokens[pos];
        if (t.type == TokenType::Number) { pos++; return std::make_unique<LiteralExpr>(std::stod(t.text)); }
        if (t.type == TokenType::String) { pos++; return std::make_unique<LiteralExpr>(t.text); }
        if (t.type == TokenType::Word) {
            pos++;
            if (t.text == "true") return std::make_unique<LiteralExpr>(true);
            if (t.text == "false") return std::make_unique<LiteralExpr>(false);
            return std::make_unique<VarExpr>(t.text);
        }
        if (matchSymbol("(")) {
            auto inner = comparison();
            if (!matchSymbol(")")) throw std::runtime_error("Missing closing )");
            return inner;
        }
        if (matchSymbol("-")) {
            return std::make_unique<BinaryExpr>("-", std::make_unique<LiteralExpr>(0.0), factor());
        }
        throw std::runtime_error("Unexpected '" + t.text + "'");
    }

    void expectEnd() {
        if (pos != tokens.size()) throw std::runtime_error("Unexpected '" + tokens[pos].text + "'");
    }

public:
    
    Parser(std::vector<Token> t, size_t startPos = 0) : tokens(std::move(t)), pos(startPos) {}

     
    std::unique_ptr<Expr> conditionAndOpenBrace() {
        if (!matchSymbol("(")) throw std::runtime_error("Expected ( after the keyword");
        auto c = comparison();
        if (!matchSymbol(")")) throw std::runtime_error("Missing closing ) in condition");
        if (!matchSymbol("{")) throw std::runtime_error("Expected { after the condition");
        expectEnd();
        return c;
    }

     
    void openBraceOnly() {
        if (!matchSymbol("{")) throw std::runtime_error("Expected {");
        expectEnd();
    }

    std::unique_ptr<Stmt> statement() {
        std::unique_ptr<Stmt> s;
        if (tokens[pos].type == TokenType::Keyword) {
            if (tokens[pos].text != KW_PRINT)
                throw std::runtime_error(std::string("'") + tokens[pos].text + "' has no matching '" + KW_WHEN + "'");
            pos++;
            s = std::make_unique<PrintStmt>(comparison());
        } else if (tokens[pos].type == TokenType::Word && pos + 1 < tokens.size() &&
                   tokens[pos + 1].type == TokenType::Symbol && tokens[pos + 1].text == "=") {
            std::string name = tokens[pos].text;
            pos += 2;
            s = std::make_unique<AssignStmt>(name, comparison());
        } else {
            s = std::make_unique<PrintStmt>(comparison());   
        }
        expectEnd();
        return s;
    }
};

 
class ProgramParser {
    std::vector<std::vector<Token>> lines;
    size_t idx = 0;

    static bool isSymbol(const Token& t, const char* s) {
        return t.type == TokenType::Symbol && t.text == s;
    }
    static bool isKeyword(const Token& t, const char* kw) {
        return t.type == TokenType::Keyword && t.text == kw;
    }

    Block parseBlock() {
        Block b;
        while (idx < lines.size()) {
            const auto& l = lines[idx];
            if (isSymbol(l[0], "}")) break;                      
            if (isKeyword(l[0], KW_WHEN)) b.push_back(parseIf());
            else { b.push_back(Parser(l).statement()); idx++; }
        }
        return b;
    }

    std::unique_ptr<Stmt> parseIf() {
        auto node = std::make_unique<IfStmt>();

        IfStmt::Branch first;                                      
        first.cond = Parser(lines[idx], 1).conditionAndOpenBrace();
        idx++;
        first.body = parseBlock();
        node->branches.push_back(std::move(first));

        while (true) {
            if (idx >= lines.size()) throw std::runtime_error("Missing '}' to close '" + std::string(KW_WHEN) + "'");
            const auto& l = lines[idx];                            
            if (!isSymbol(l[0], "}")) throw std::runtime_error("Missing '}'");

            if (l.size() == 1) { idx++; return node; }             

            if (!isKeyword(l[1], KW_OTHERWISE))
                throw std::runtime_error("Unexpected '" + l[1].text + "' after '}'");

            if (l.size() > 2 && isKeyword(l[2], KW_WHEN)) {        
                IfStmt::Branch br;
                br.cond = Parser(l, 3).conditionAndOpenBrace();
                idx++;
                br.body = parseBlock();
                node->branches.push_back(std::move(br));
            } else {                                               // } otherwise {
                Parser(l, 2).openBraceOnly();
                idx++;
                node->elseBody = parseBlock();
                if (idx >= lines.size() || lines[idx].size() != 1 || !isSymbol(lines[idx][0], "}"))
                    throw std::runtime_error("Missing '}' to close '" + std::string(KW_OTHERWISE) + "'");
                idx++;
                return node;
            }
        }
    }

public:
    ProgramParser(std::vector<std::vector<Token>> l) : lines(std::move(l)) {}

    Block parseProgram() {
        Block b = parseBlock();
        if (idx < lines.size()) throw std::runtime_error("Stray '}' with no matching '" + std::string(KW_WHEN) + "'");
        return b;
    }
};