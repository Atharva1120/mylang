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
#include "ai.h"

// An error that knows which line of the program it happened on
struct LangError : std::runtime_error {
    int line;
    int col;
    LangError(const std::string& msg, int l, int c = 0)
        : std::runtime_error(msg), line(l), col(c) {}
};

// ---------------- Values ----------------
// A value is: nothing, a number, text, true/false, or an array
struct ArrayData;
using ArrayPtr = std::shared_ptr<ArrayData>;
using Value = std::variant<std::monostate, double, std::string, bool, ArrayPtr>;
struct ArrayData { std::vector<Value> items; };

inline bool g_repl = false;   // true in the interactive prompt: bare expressions show their result

inline std::string format(const Value& v, bool quoteText, int depth = 0) {
    if (std::holds_alternative<std::monostate>(v)) return "nothing";
    if (auto* s = std::get_if<std::string>(&v)) return quoteText ? "\"" + *s + "\"" : *s;
    if (auto* b = std::get_if<bool>(&v)) return *b ? "true" : "false";
    if (auto* d = std::get_if<double>(&v)) {
        std::ostringstream out;
        out << std::setprecision(15) << *d;
        return out.str();
    }
    const ArrayPtr& arr = std::get<ArrayPtr>(v);
    if (depth > 8) return "[...]";
    std::string out = "[";
    for (size_t i = 0; i < arr->items.size(); i++) {
        if (i) out += ", ";
        out += format(arr->items[i], true, depth + 1);
    }
    return out + "]";
}
inline std::string toString(const Value& v) { return format(v, false); }

inline bool truthy(const Value& v) {
    if (std::holds_alternative<std::monostate>(v)) return false;
    if (auto* b = std::get_if<bool>(&v)) return *b;
    if (auto* d = std::get_if<double>(&v)) return *d != 0;
    if (auto* s = std::get_if<std::string>(&v)) return !s->empty();
    return !std::get<ArrayPtr>(v)->items.empty();
}

// ---------------- Scopes (variable memory) ----------------
struct FuncDef;

struct Scope : std::enable_shared_from_this<Scope> {
    std::map<std::string, Value> vars;
    std::shared_ptr<Scope> parent;
    bool isFunction = false;      // true for the scope of a function call
    Value returnValue;            // what 'give' stored (function scopes only)
    // only used on the outermost (global) scope:
    std::map<std::string, std::shared_ptr<FuncDef>> functions;
    int callDepth = 0;

    explicit Scope(std::shared_ptr<Scope> p = nullptr) : parent(std::move(p)) {}

    std::shared_ptr<Scope> root() {
        auto s = shared_from_this();
        while (s->parent) s = s->parent;
        return s;
    }

    // Reading: look in this scope, then outward (all the way to globals)
    Value* find(const std::string& name) {
        for (Scope* s = this; s; s = s->parent.get()) {
            auto it = s->vars.find(name);
            if (it != s->vars.end()) return &it->second;
        }
        return nullptr;
    }

    // Writing: update the variable if it already exists, otherwise create it in THIS scope.
    void assign(const std::string& name, Value v) {
        for (Scope* s = this; s; s = s->parent.get()) {
            auto it = s->vars.find(name);
            if (it != s->vars.end()) { it->second = std::move(v); return; }
            if (s->isFunction) break;
        }
        vars[name] = std::move(v);
    }
};
using Env = Scope;


// ---------------- Expressions (produce a value) ----------------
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
        Value* v = env.find(name);
        if (!v) throw std::runtime_error("Undefined variable: " + name);
        return *v;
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
        if (!aNum || !bNum) throw std::runtime_error("Cannot use '" + op + "' on these values");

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

// and / or  (stops early when the answer is already known)
struct LogicalExpr : Expr {
    bool isAnd;
    std::unique_ptr<Expr> left, right;
    LogicalExpr(bool a, std::unique_ptr<Expr> l, std::unique_ptr<Expr> r)
        : isAnd(a), left(std::move(l)), right(std::move(r)) {}
    Value eval(Env& env) const override {
        bool l = truthy(left->eval(env));
        if (isAnd && !l) return false;
        if (!isAnd && l) return true;
        return truthy(right->eval(env));
    }
};

struct NotExpr : Expr {
    std::unique_ptr<Expr> inner;
    NotExpr(std::unique_ptr<Expr> e) : inner(std::move(e)) {}
    Value eval(Env& env) const override { return !truthy(inner->eval(env)); }
};

inline void checkIndex(double d, size_t size) {
    if (d != std::floor(d) || d < 0 || d >= (double)size)
        throw std::runtime_error("Index " + toString(Value(d)) + " is out of range (size " + std::to_string(size) + ")");
}

// [1, 2, 3]
struct ArrayExpr : Expr {
    std::vector<std::unique_ptr<Expr>> items;
    Value eval(Env& env) const override {
        auto arr = std::make_shared<ArrayData>();
        for (const auto& e : items) arr->items.push_back(e->eval(env));
        return arr;
    }
};

// thing[index]
struct IndexExpr : Expr {
    std::unique_ptr<Expr> target, index;
    IndexExpr(std::unique_ptr<Expr> t, std::unique_ptr<Expr> i) : target(std::move(t)), index(std::move(i)) {}
    Value eval(Env& env) const override {
        Value t = target->eval(env), i = index->eval(env);
        auto* d = std::get_if<double>(&i);
        if (!d) throw std::runtime_error("An index must be a number");
        if (auto* arr = std::get_if<ArrayPtr>(&t)) {
            checkIndex(*d, (*arr)->items.size());
            return (*arr)->items[(size_t)*d];
        }
        if (auto* s = std::get_if<std::string>(&t)) {
            checkIndex(*d, s->size());
            return std::string(1, (*s)[(size_t)*d]);
        }
        throw std::runtime_error("Only arrays and text can be indexed with [ ]");
    }
};

// name(arg, arg)  -- built-in or user-defined function (defined below)
struct CallExpr : Expr {
    std::string name;
    std::vector<std::unique_ptr<Expr>> arguments;
    Value eval(Env& env) const override;
};

// ---------------- Statements (do something) ----------------
enum class Flow { Normal, Return ,Break,Continue};   // Return = a 'give' was executed, stop the function

struct Stmt {
    int line = 0;    // which line of the program this came from
    virtual ~Stmt() = default;
    virtual Flow exec(Env& env) const = 0;
};
using Block = std::vector<std::unique_ptr<Stmt>>;

struct FuncDef {
    std::string name;
    std::vector<std::string> params;
    Block body;
    std::shared_ptr<Scope> closure;   // captured scope where func was defined
};

// Runs statements; if one fails, attaches its line number to the error
inline Flow execBlock(const Block& b, Env& env) {
    for (const auto& s : b) {
        try {
            Flow f = s->exec(env);
            if (f != Flow::Normal) return f;
        } catch (const LangError&) {
            throw;                                   // already has a line number
        } catch (const std::runtime_error& e) {
            throw LangError(e.what(), s->line);
        }
    }
    return Flow::Normal;
}


// Runs a block in its own fresh scope (variables made inside vanish afterwards)
inline Flow execScoped(const Block& b, Env& env) {
    auto inner = std::make_shared<Scope>(env.shared_from_this());
    return execBlock(b, *inner);
}

inline void needArgs(const std::string& fn, const std::vector<Value>& a, size_t n) {
    if (a.size() != n)
        throw std::runtime_error(fn + "() expects " + std::to_string(n) + " value(s) but got " + std::to_string(a.size()));
}

inline Value CallExpr::eval(Env& env) const {
    std::vector<Value> args;
    for (const auto& a : arguments) args.push_back(a->eval(env));

    // ----- built-in functions -----
    if (name == "len") {
        needArgs(name, args, 1);
        if (auto* a = std::get_if<ArrayPtr>(&args[0])) return (double)(*a)->items.size();
        if (auto* s = std::get_if<std::string>(&args[0])) return (double)s->size();
        throw std::runtime_error("len() needs an array or text");
    }
    if (name == "push") {
        needArgs(name, args, 2);
        auto* a = std::get_if<ArrayPtr>(&args[0]);
        if (!a) throw std::runtime_error("push() needs an array as its first value");
        (*a)->items.push_back(args[1]);
        return Value{};
    }
    if (name == "pop") {
        needArgs(name, args, 1);
        auto* a = std::get_if<ArrayPtr>(&args[0]);
        if (!a) throw std::runtime_error("pop() needs an array");
        if ((*a)->items.empty()) throw std::runtime_error("pop() on an empty array");
        Value v = (*a)->items.back();
        (*a)->items.pop_back();
        return v;
    }
        if (name == "input") {
        if (args.size() > 1) throw std::runtime_error("input() expects 0 or 1 prompt value");
        if (args.size() == 1) std::cout << toString(args[0]);
        std::string line;
        std::getline(std::cin, line);
        return line;
    }
    if (name == "type") {
        needArgs(name, args, 1);
        if (std::holds_alternative<std::monostate>(args[0])) return std::string("nothing");
        if (std::holds_alternative<double>(args[0])) return std::string("number");
        if (std::holds_alternative<std::string>(args[0])) return std::string("string");
        if (std::holds_alternative<bool>(args[0])) return std::string("bool");
        return std::string("array");
    }
    if (name == "to_num") {
        needArgs(name, args, 1);
        if (auto* d = std::get_if<double>(&args[0])) return *d;
        if (auto* s = std::get_if<std::string>(&args[0])) {
            try { return std::stod(*s); }
            catch (...) { throw std::runtime_error("to_num(): cannot convert '" + *s + "' to a number"); }
        }
        throw std::runtime_error("to_num() needs a string or number");
    }
    if (name == "to_str") {
        needArgs(name, args, 1);
        return toString(args[0]);
    }
    if (name == "abs") {
        needArgs(name, args, 1);
        auto* d = std::get_if<double>(&args[0]);
        if (!d) throw std::runtime_error("abs() needs a number");
        return std::fabs(*d);
    }
    if (name == "floor") {
        needArgs(name, args, 1);
        auto* d = std::get_if<double>(&args[0]);
        if (!d) throw std::runtime_error("floor() needs a number");
        return std::floor(*d);
    }
    if (name == "ceil") {
        needArgs(name, args, 1);
        auto* d = std::get_if<double>(&args[0]);
        if (!d) throw std::runtime_error("ceil() needs a number");
        return std::ceil(*d);
    }
    if (name == "sqrt") {
        needArgs(name, args, 1);
        auto* d = std::get_if<double>(&args[0]);
        if (!d || *d < 0) throw std::runtime_error("sqrt() needs a non-negative number");
        return std::sqrt(*d);
    }
     if (name == "ask") {
     needArgs(name, args, 1);
     return askAI(toString(args[0]));
 }
     if (name == "ask_all") {
        needArgs(name, args, 1);
        auto* a = std::get_if<ArrayPtr>(&args[0]);
        if (!a) throw std::runtime_error("ask_all() needs an array of prompts");
        std::vector<std::string> prompts;
        for (const auto& item : (*a)->items) prompts.push_back(toString(item));
        auto replies = askAllAI(prompts);
        auto out = std::make_shared<ArrayData>();
        for (auto& r : replies) out->items.push_back(Value(std::move(r)));
        return out;
    }




    // ----- user-defined functions -----
    auto root = env.root();
    auto it = root->functions.find(name);
    if (it == root->functions.end()) throw std::runtime_error("Undefined function: " + name);
    std::shared_ptr<FuncDef> def = it->second;
    needArgs(name, args, def->params.size());

    if (root->callDepth >= 400)
        throw std::runtime_error("Too many nested calls (is '" + name + "' calling itself forever?)");

    struct DepthGuard {
        Scope* r;
        explicit DepthGuard(Scope* s) : r(s) { r->callDepth++; }
        ~DepthGuard() { r->callDepth--; }
    } guard(root.get());

       auto local = std::make_shared<Scope>(def->closure ? def->closure : root);
    local->isFunction = true;
    for (size_t i = 0; i < args.size(); i++) local->vars[def->params[i]] = args[i];
    execBlock(def->body, *local);
    return local->returnValue;
}

struct PrintStmt : Stmt {
    std::unique_ptr<Expr> expr;
    PrintStmt(std::unique_ptr<Expr> e) : expr(std::move(e)) {}
    Flow exec(Env& env) const override { std::cout << toString(expr->eval(env)) << '\n'; return Flow::Normal; }
};

// a bare expression on its own line, e.g.  push(list, 4)
struct ExprStmt : Stmt {
    std::unique_ptr<Expr> expr;
    ExprStmt(std::unique_ptr<Expr> e) : expr(std::move(e)) {}
    Flow exec(Env& env) const override {
        Value v = expr->eval(env);
        if (g_repl && !std::holds_alternative<std::monostate>(v)) std::cout << toString(v) << '\n';
        return Flow::Normal;
    }
};

struct AssignStmt : Stmt {
    std::string name;
    std::unique_ptr<Expr> expr;
    AssignStmt(std::string n, std::unique_ptr<Expr> e) : name(std::move(n)), expr(std::move(e)) {}
    Flow exec(Env& env) const override { env.assign(name, expr->eval(env)); return Flow::Normal; }
};
// let x = 10   (always creates in the current scope, shadowing outer variables)
struct LetStmt : Stmt {
    std::string name;
    std::unique_ptr<Expr> expr;
    LetStmt(std::string n, std::unique_ptr<Expr> e) : name(std::move(n)), expr(std::move(e)) {}
    Flow exec(Env& env) const override {
        env.vars[name] = expr->eval(env);
        return Flow::Normal;
    }
};

struct BreakStmt : Stmt {
    Flow exec(Env&) const override { return Flow::Break; }
};

struct ContinueStmt : Stmt {
    Flow exec(Env&) const override { return Flow::Continue; }
};


// list[index] = value
struct IndexAssignStmt : Stmt {
    std::unique_ptr<Expr> target, index, value;
    Flow exec(Env& env) const override {
        Value t = target->eval(env), i = index->eval(env), v = value->eval(env);
        auto* arr = std::get_if<ArrayPtr>(&t);
        if (!arr) throw std::runtime_error("Only arrays can be changed with [ ] =");
        auto* d = std::get_if<double>(&i);
        if (!d) throw std::runtime_error("An index must be a number");
        checkIndex(*d, (*arr)->items.size());
        (*arr)->items[(size_t)*d] = v;
        return Flow::Normal;
    }
};

// give value
struct ReturnStmt : Stmt {
    std::unique_ptr<Expr> expr;   // may be empty
    Flow exec(Env& env) const override {
        Scope* s = &env;
        while (s && !s->isFunction) s = s->parent.get();
        if (!s) throw std::runtime_error(std::string("'") + KW_RETURN + "' can only be used inside a function");
        s->returnValue = expr ? expr->eval(env) : Value{};
        return Flow::Return;
    }
};
// array nums[10]   or   array nums = [1, 2, 3]
struct ArrayDeclStmt : Stmt {
    std::string name;
    std::unique_ptr<Expr> size;   // used by:  array nums[10]
    std::unique_ptr<Expr> init;   // used by:  array nums = [ ... ]
    Flow exec(Env& env) const override {
        if (size) {
            Value n = size->eval(env);
            auto* d = std::get_if<double>(&n);
            if (!d || *d != std::floor(*d) || *d < 0)
                throw std::runtime_error("The size of an array must be a whole number, 0 or more");
            if (*d > 1000000) throw std::runtime_error("Array is too large (the limit is 1000000)");
            auto arr = std::make_shared<ArrayData>();
            arr->items.assign((size_t)*d, Value(0.0));
            env.vars[name] = arr;
        } else {
            Value v = init->eval(env);
            if (!std::holds_alternative<ArrayPtr>(v))
                throw std::runtime_error(std::string("After '=' an ") + KW_ARRAY + " needs [ ... ] or another array");
            env.vars[name] = v;
        }
        return Flow::Normal;
    }
};
// func name(a, b) { }
struct FuncStmt : Stmt {
    std::shared_ptr<FuncDef> def;
    Flow exec(Env& env) const override {
        def->closure = env.shared_from_this();
        env.root()->functions[def->name] = def;
        return Flow::Normal;
    }
};


// when (...) { } otherwise when (...) { } otherwise { }
struct IfStmt : Stmt {
    struct Branch { std::unique_ptr<Expr> cond; Block body; };
    std::vector<Branch> branches;
    Block elseBody;
    Flow exec(Env& env) const override {
        for (const auto& br : branches) {
            if (truthy(br.cond->eval(env))) return execScoped(br.body, env);
        }
        return execScoped(elseBody, env);
    }
};

// repeat (...) { }
struct WhileStmt : Stmt {
    std::unique_ptr<Expr> cond;
    Block body;
    Flow exec(Env& env) const override {
        while (truthy(cond->eval(env))) {
            Flow f = execScoped(body, env);
            if (f == Flow::Return) return Flow::Return;
            if (f == Flow::Break) break;
            // Flow::Continue just moves on to the next while condition check
        }
        return Flow::Normal;
    }
};
// for (init; cond; step) { body }
struct ForStmt : Stmt {
    std::unique_ptr<Stmt> init;
    std::unique_ptr<Expr> cond;
    std::unique_ptr<Stmt> step;
    Block body;
    Flow exec(Env& env) const override {
        auto loopScope = std::make_shared<Scope>(env.shared_from_this());
        if (init) init->exec(*loopScope);
        while (!cond || truthy(cond->eval(*loopScope))) {
            Flow f = execScoped(body, *loopScope);
            if (f == Flow::Return) return Flow::Return;
            if (f == Flow::Break) break;
            if (step) step->exec(*loopScope);
        }
        return Flow::Normal;
    }
};



// ---------------- Parser for ONE line ----------------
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

    bool matchKeyword(const char* kw) {
        if (pos < tokens.size() && tokens[pos].type == TokenType::Keyword && tokens[pos].text == kw) {
            pos++;
            return true;
        }
        return false;
    }

    // orExpr  = andExpr ('or' andExpr)*
    std::unique_ptr<Expr> orExpr() {
        auto left = andExpr();
        while (matchKeyword(KW_OR)) left = std::make_unique<LogicalExpr>(false, std::move(left), andExpr());
        return left;
    }

    // andExpr = notExpr ('and' notExpr)*
    std::unique_ptr<Expr> andExpr() {
        auto left = notExpr();
        while (matchKeyword(KW_AND)) left = std::make_unique<LogicalExpr>(true, std::move(left), notExpr());
        return left;
    }

    // notExpr = 'not' notExpr | comparison
    std::unique_ptr<Expr> notExpr() {
        if (matchKeyword(KW_NOT)) return std::make_unique<NotExpr>(notExpr());
        return comparison();
    }

    // comparison = expression (('==' | '!=' | '<' | '>' | '<=' | '>=') expression)?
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

    // factor = primary ('[' orExpr ']')*
    std::unique_ptr<Expr> factor() {
        auto e = primary();
        while (matchSymbol("[")) {
            auto idx = orExpr();
            if (!matchSymbol("]")) throw std::runtime_error("Missing closing ]");
            e = std::make_unique<IndexExpr>(std::move(e), std::move(idx));
        }
        return e;
    }

    std::unique_ptr<Expr> primary() {
        if (pos >= tokens.size()) throw std::runtime_error("Line ended too early");
        const Token& t = tokens[pos];
        if (t.type == TokenType::Number) { pos++; return std::make_unique<LiteralExpr>(std::stod(t.text)); }
        if (t.type == TokenType::String) { pos++; return std::make_unique<LiteralExpr>(t.text); }
        if (t.type == TokenType::Word) {
            pos++;
            if (t.text == "true") return std::make_unique<LiteralExpr>(true);
            if (t.text == "false") return std::make_unique<LiteralExpr>(false);
            if (t.text == "nothing") return std::make_unique<LiteralExpr>(Value{});
            if (matchSymbol("(")) {                                   // function call
                auto call = std::make_unique<CallExpr>();
                call->name = t.text;
                if (!matchSymbol(")")) {
                    do { call->arguments.push_back(orExpr()); } while (matchSymbol(","));
                    if (!matchSymbol(")")) throw std::runtime_error("Missing closing ) in call to " + call->name);
                }
                return call;
            }
            return std::make_unique<VarExpr>(t.text);
        }
        if (matchSymbol("[")) {                                        // array literal
            auto arr = std::make_unique<ArrayExpr>();
            if (!matchSymbol("]")) {
                do { arr->items.push_back(orExpr()); } while (matchSymbol(","));
                if (!matchSymbol("]")) throw std::runtime_error("Missing closing ]");
            }
            return arr;
        }
        if (matchSymbol("(")) {
            auto inner = orExpr();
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
    // startPos lets us skip leading keywords like 'when' or 'otherwise when'
    Parser(std::vector<Token> t, size_t startPos = 0) : tokens(std::move(t)), pos(startPos) {}

    // Reads:  ( condition ) {      (the keyword before it was already skipped)
    std::unique_ptr<Expr> conditionAndOpenBrace() {
        if (!matchSymbol("(")) throw std::runtime_error("Expected ( after the keyword");
        auto c = orExpr();
        if (!matchSymbol(")")) throw std::runtime_error("Missing closing ) in condition");
        if (!matchSymbol("{")) throw std::runtime_error("Expected { after the condition");
        expectEnd();
        return c;
    }

    // Reads just:  {
    void openBraceOnly() {
        if (!matchSymbol("{")) throw std::runtime_error("Expected {");
        expectEnd();
    }

    // Reads:  name(a, b) {      (after the 'func' keyword)
    void functionHeader(std::string& name, std::vector<std::string>& params) {
        if (pos >= tokens.size() || tokens[pos].type != TokenType::Word)
            throw std::runtime_error(std::string("Expected a function name after '") + KW_FUNC + "'");
        name = tokens[pos++].text;
        if (!matchSymbol("(")) throw std::runtime_error("Expected ( after the function name");
        if (!matchSymbol(")")) {
            do {
                if (pos >= tokens.size() || tokens[pos].type != TokenType::Word)
                    throw std::runtime_error("Expected a parameter name");
                params.push_back(tokens[pos++].text);
            } while (matchSymbol(","));
            if (!matchSymbol(")")) throw std::runtime_error("Missing closing ) in function header");
        }
        if (!matchSymbol("{")) throw std::runtime_error("Expected { after the function header");
        expectEnd();
    }
        // Parses: ( init ; cond ; step ) {   (after 'for' keyword)
    void forHeader(std::unique_ptr<Stmt>& init, std::unique_ptr<Expr>& cond, std::unique_ptr<Stmt>& step) {
        if (!matchSymbol("(")) throw std::runtime_error("Expected ( after 'for'");
        // Split tokens inside (...) by ';'
        std::vector<Token> parts[3];
        int part = 0, depth = 0;
        while (pos < tokens.size()) {
            const Token& t = tokens[pos++];
            if (t.type == TokenType::Symbol && t.text == "(") depth++;
            if (t.type == TokenType::Symbol && t.text == ")") {
                if (depth == 0) break;
                depth--;
            }
            if (t.type == TokenType::Symbol && t.text == ";" && depth == 0) {
                part++;
                if (part > 2) throw std::runtime_error("Too many ';' in 'for' header");
                continue;
            }
            parts[part].push_back(t);
        }
        if (part != 2) throw std::runtime_error("'for' expects (init; cond; step)");
        if (!matchSymbol("{")) throw std::runtime_error("Expected { after 'for' header");
        expectEnd();
        if (!parts[0].empty()) init = Parser(parts[0]).statement();
        if (!parts[1].empty()) cond = Parser(parts[1]).orExpr();
        if (!parts[2].empty()) step = Parser(parts[2]).statement();
    }
    std::unique_ptr<Expr> parseExpr() { auto e = orExpr(); expectEnd(); return e; }
    std::unique_ptr<Stmt> statement() {
        std::unique_ptr<Stmt> s;
        const Token& first = tokens[pos];
        if (first.type == TokenType::Keyword && first.text == KW_PRINT) {
            pos++;
            s = std::make_unique<PrintStmt>(orExpr());
        
                    } else if (first.type == TokenType::Keyword && first.text == KW_ARRAY) {
            pos++;
            if (pos >= tokens.size() || tokens[pos].type != TokenType::Word)
                throw std::runtime_error(std::string("Expected a name after '") + KW_ARRAY + "'");
            auto decl = std::make_unique<ArrayDeclStmt>();
            decl->name = tokens[pos++].text;
            if (matchSymbol("[")) {
                decl->size = orExpr();
                if (!matchSymbol("]")) throw std::runtime_error("Missing closing ]");
            } else if (matchSymbol("=")) {
                decl->init = orExpr();
            } else {
                throw std::runtime_error(std::string("After the name, write [size] or = [ ... ], for example: ") +
                                         KW_ARRAY + " " + decl->name + "[10]");
            }
            s = std::move(decl);
                    } else if (first.type == TokenType::Keyword && first.text == KW_LET) {
            pos++;
            if (pos >= tokens.size() || tokens[pos].type != TokenType::Word)
                throw std::runtime_error(std::string("Expected a variable name after '") + KW_LET + "'");
            std::string varName = tokens[pos++].text;
            if (!matchSymbol("="))
                throw std::runtime_error("Expected '=' after variable name '" + varName + "'");
            auto rhs = orExpr();
            if (dynamic_cast<ArrayExpr*>(rhs.get()))
                throw std::runtime_error("Create arrays with '" + std::string(KW_ARRAY) + " " + varName + " = [ ... ]'");
            s = std::make_unique<LetStmt>(varName, std::move(rhs));
        } else if (first.type == TokenType::Keyword && first.text == KW_BREAK) {
            pos++;
            s = std::make_unique<BreakStmt>();
        } else if (first.type == TokenType::Keyword && first.text == KW_CONTINUE) {
            pos++;
            s = std::make_unique<ContinueStmt>();

        } else if (first.type == TokenType::Keyword && first.text == KW_RETURN) {
            pos++;
            auto r = std::make_unique<ReturnStmt>();
            if (pos < tokens.size()) r->expr = orExpr();
            s = std::move(r);
        } else if (first.type == TokenType::Keyword && first.text != KW_NOT) {
            if (first.text == KW_OTHERWISE)
                throw std::runtime_error(std::string("'") + KW_OTHERWISE + "' must come right after a '}' on the same line");
            throw std::runtime_error("Unexpected '" + first.text + "'");
        } else {
            auto lhs = orExpr();
            if (matchSymbol("=")) {                                    // assignment
                auto rhs = orExpr();
                 if (auto* v = dynamic_cast<VarExpr*>(lhs.get())) {
                    if (dynamic_cast<ArrayExpr*>(rhs.get()))
                        throw std::runtime_error("Create arrays with '" + std::string(KW_ARRAY) + " " + v->name + " = [ ... ]'");
                    s = std::make_unique<AssignStmt>(v->name, std::move(rhs));
                } else if (auto* ix = dynamic_cast<IndexExpr*>(lhs.get())) {
                    auto st = std::make_unique<IndexAssignStmt>();
                    st->target = std::move(ix->target);
                    st->index = std::move(ix->index);
                    st->value = std::move(rhs);
                    s = std::move(st);
                } else {
                    throw std::runtime_error("The left side of '=' must be a variable or list[index]");
                }
            } else {
                s = std::make_unique<ExprStmt>(std::move(lhs));
            }
        }
        expectEnd();
        return s;
    }
};

// ---------------- Parser for a whole program (many lines) ----------------
class ProgramParser {
    std::vector<std::vector<Token>> lines;
    std::vector<int> numbers;      // original line number of each entry in 'lines'
    size_t idx = 0;

    static bool isSymbol(const Token& t, const char* s) {
        return t.type == TokenType::Symbol && t.text == s;
    }
    static bool isKeyword(const Token& t, const char* kw) {
        return t.type == TokenType::Keyword && t.text == kw;
    }

    bool atCloseBrace() const {
        return idx < lines.size() && lines[idx].size() == 1 && isSymbol(lines[idx][0], "}");
    }

    Block parseBlock() {
        Block b;
        while (idx < lines.size()) {
            const auto& l = lines[idx];
            if (isSymbol(l[0], "}")) break;                       // end of this block
            if (isKeyword(l[0], KW_WHEN)) b.push_back(parseIf());
            else if (isKeyword(l[0], KW_REPEAT)) b.push_back(parseLoop());
            else if (isKeyword(l[0], KW_FUNC)) b.push_back(parseFunc());
            else if (isKeyword(l[0], KW_FOR)) b.push_back(parseFor());

            else {
                auto s = Parser(l).statement();
                s->line = numbers[idx];
                b.push_back(std::move(s));
                idx++;
            }
        }
        return b;
    }
        std::unique_ptr<Stmt> parseFor() {
        auto node = std::make_unique<ForStmt>();
        node->line = numbers[idx];
        Parser(lines[idx], 1).forHeader(node->init, node->cond, node->step);
        idx++;
        node->body = parseBlock();
        if (!atCloseBrace()) throw std::runtime_error("Missing '}' to close '" + std::string(KW_FOR) + "'");
        idx++;
        return node;
    }

    std::unique_ptr<Stmt> parseFunc() {
        auto node = std::make_unique<FuncStmt>();
        node->line = numbers[idx];
        node->def = std::make_shared<FuncDef>();
        Parser(lines[idx], 1).functionHeader(node->def->name, node->def->params);
        idx++;
        node->def->body = parseBlock();
        if (!atCloseBrace()) throw std::runtime_error("Missing '}' to close '" + std::string(KW_FUNC) + "'");
        idx++;
        return node;
    }

    std::unique_ptr<Stmt> parseLoop() {
        auto node = std::make_unique<WhileStmt>();
        node->line = numbers[idx];
        node->cond = Parser(lines[idx], 1).conditionAndOpenBrace();   // repeat (cond) {
        idx++;
        node->body = parseBlock();
        if (!atCloseBrace()) throw std::runtime_error("Missing '}' to close '" + std::string(KW_REPEAT) + "'");
        idx++;
        return node;
    }

    std::unique_ptr<Stmt> parseIf() {
        auto node = std::make_unique<IfStmt>();
        node->line = numbers[idx];

        IfStmt::Branch first;                                      // when (cond) {
        first.cond = Parser(lines[idx], 1).conditionAndOpenBrace();
        idx++;
        first.body = parseBlock();
        node->branches.push_back(std::move(first));

        while (true) {
            if (idx >= lines.size()) throw std::runtime_error("Missing '}' to close '" + std::string(KW_WHEN) + "'");
            const auto& l = lines[idx];                            // must start with }
            if (!isSymbol(l[0], "}")) throw std::runtime_error("Missing '}'");

            if (l.size() == 1) { idx++; return node; }             // plain }

            if (!isKeyword(l[1], KW_OTHERWISE))
                throw std::runtime_error("Unexpected '" + l[1].text + "' after '}'");

            if (l.size() > 2 && isKeyword(l[2], KW_WHEN)) {        // } otherwise when (cond) {
                IfStmt::Branch br;
                br.cond = Parser(l, 3).conditionAndOpenBrace();
                idx++;
                br.body = parseBlock();
                node->branches.push_back(std::move(br));
            } else {                                               // } otherwise {
                Parser(l, 2).openBraceOnly();
                idx++;
                node->elseBody = parseBlock();
                if (!atCloseBrace()) throw std::runtime_error("Missing '}' to close '" + std::string(KW_OTHERWISE) + "'");
                idx++;
                return node;
            }
        }
    }

public:
    ProgramParser(std::vector<std::vector<Token>> l, std::vector<int> n)
        : lines(std::move(l)), numbers(std::move(n)) {}

         Block parseProgram() {
        try {
            Block b = parseBlock();
            if (idx < lines.size()) throw std::runtime_error("Stray '}' with no matching block");
            return b;
        } catch (const std::runtime_error& e) {
            int n = 0, c = 0;
            if (!numbers.empty()) {
                size_t i = idx < numbers.size() ? idx : numbers.size() - 1;
                n = numbers[i];
                if (!lines[i].empty()) c = lines[i][0].col;
            }
            throw LangError(e.what(), n, c);
        }
    }

};