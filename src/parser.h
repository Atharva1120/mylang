#pragma once
#include <cmath>
#include <map>
#include <memory>
#include <sstream>
#include <stdexcept>
#include <string>
#include <variant>
#include <vector>
#include "lexer.h"

using Value = std::variant<double, std::string>;
using Env = std::map<std::string, Value>;   // variable memory

inline std::string toString(const Value& v) {
    if (std::holds_alternative<std::string>(v)) return std::get<std::string>(v);
    std::ostringstream out;
    out << std::get<double>(v);
    return out.str();
}


struct Expr {
    virtual ~Expr() = default;
    virtual Value eval(Env& env) const = 0;
};

struct NumberExpr : Expr {
    double value;
    NumberExpr(double v) : value(v) {}
    Value eval(Env&) const override { return value; }
};

struct StringExpr : Expr {
    std::string value;
    StringExpr(std::string v) : value(std::move(v)) {}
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
    char op;
    std::unique_ptr<Expr> left, right;
    BinaryExpr(char o, std::unique_ptr<Expr> l, std::unique_ptr<Expr> r)
        : op(o), left(std::move(l)), right(std::move(r)) {}

    Value eval(Env& env) const override {
        Value a = left->eval(env), b = right->eval(env);
        bool aText = std::holds_alternative<std::string>(a);
        bool bText = std::holds_alternative<std::string>(b);

        if (op == '+' && (aText || bText)) return toString(a) + toString(b);  // join
        if (aText || bText) throw std::runtime_error(std::string("Cannot use '") + op + "' on text");

        double x = std::get<double>(a), y = std::get<double>(b);
        switch (op) {
            case '+': return x + y;
            case '-': return x - y;
            case '*': return x * y;
            case '/':
                if (y == 0) throw std::runtime_error("Division by zero");
                return x / y;
            case '%':
                if (y == 0) throw std::runtime_error("Division by zero");
                return std::fmod(x, y);
        }
        throw std::runtime_error("Unknown operator");
    }
};

struct Stmt {
    virtual ~Stmt() = default;
    virtual void exec(Env& env) const = 0;
};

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


class Parser {
    std::vector<Token> tokens;
    size_t pos = 0;

    bool matchSymbol(char c) {
        if (pos < tokens.size() && tokens[pos].type == TokenType::Symbol &&
            tokens[pos].text[0] == c) {
            pos++;
            return true;
        }
        return false;
    }

    std::unique_ptr<Expr> expression() {
        auto left = term();
        while (true) {
            if (matchSymbol('+')) left = std::make_unique<BinaryExpr>('+', std::move(left), term());
            else if (matchSymbol('-')) left = std::make_unique<BinaryExpr>('-', std::move(left), term());
            else break;
        }
        return left;
    }

    std::unique_ptr<Expr> term() {
        auto left = factor();
        while (true) {
            if (matchSymbol('*')) left = std::make_unique<BinaryExpr>('*', std::move(left), factor());
            else if (matchSymbol('/')) left = std::make_unique<BinaryExpr>('/', std::move(left), factor());
            else if (matchSymbol('%')) left = std::make_unique<BinaryExpr>('%', std::move(left), factor());
            else break;
        }
        return left;
    }

    std::unique_ptr<Expr> factor() {
        if (pos >= tokens.size()) throw std::runtime_error("Unexpected end of input");
        const Token& t = tokens[pos];
        if (t.type == TokenType::Number) { pos++; return std::make_unique<NumberExpr>(std::stod(t.text)); }
        if (t.type == TokenType::String) { pos++; return std::make_unique<StringExpr>(t.text); }
        if (t.type == TokenType::Word)   { pos++; return std::make_unique<VarExpr>(t.text); }
        if (matchSymbol('(')) {
            auto inner = expression();
            if (!matchSymbol(')')) throw std::runtime_error("Missing closing )");
            return inner;
        }
        if (matchSymbol('-')) {
            return std::make_unique<BinaryExpr>('-', std::make_unique<NumberExpr>(0), factor());
        }
        throw std::runtime_error("Unexpected token: " + t.text);
    }

public:
    Parser(std::vector<Token> t) : tokens(std::move(t)) {}

    std::unique_ptr<Stmt> statement() {
        std::unique_ptr<Stmt> s;
        if (tokens[pos].type == TokenType::Keyword) {            // print ...
            pos++;
            s = std::make_unique<PrintStmt>(expression());
        } else if (tokens[pos].type == TokenType::Word && pos + 1 < tokens.size() &&
                   tokens[pos + 1].type == TokenType::Symbol && tokens[pos + 1].text == "=") {
            std::string name = tokens[pos].text;                 // x = ...
            pos += 2;
            s = std::make_unique<AssignStmt>(name, expression());
        } else {                                                  // bare expression: show result
            s = std::make_unique<PrintStmt>(expression());
        }
        if (pos != tokens.size()) throw std::runtime_error("Unexpected token: " + tokens[pos].text);
        return s;
    }
};