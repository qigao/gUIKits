/*
 * Flex Engine - AST-backed numeric expression program implementation.
 */

#include <expression/ast_program.h>

#include <algorithm>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <map>
#include <stdexcept>
#include <unordered_map>
#include <utility>
#include <vector>


namespace gUIkits::expression {
namespace {

double ast_builtin_sin(double v) { return std::sin(v); }
double ast_builtin_cos(double v) { return std::cos(v); }
double ast_builtin_tan(double v) { return std::tan(v); }
double ast_builtin_sqrt(double v) { return std::sqrt(v); }
double ast_builtin_abs(double v) { return std::fabs(v); }
double ast_builtin_floor(double v) { return std::floor(v); }
double ast_builtin_ceil(double v) { return std::ceil(v); }
double ast_builtin_round(double v) { return std::round(v); }
double ast_builtin_exp(double v) { return std::exp(v); }
double ast_builtin_log(double v) { return std::log(v); }
double ast_builtin_pow(double a, double b) { return std::pow(a, b); }
double ast_builtin_fmod(double a, double b) { return std::fmod(a, b); }
double ast_builtin_min(double a, double b) { return a < b ? a : b; }
double ast_builtin_max(double a, double b) { return a > b ? a : b; }
double ast_builtin_lerp(double a, double b, double t) { return a + (b - a) * t; }
double ast_builtin_clamp(double v, double lo, double hi) {
    return v < lo ? lo : (v > hi ? hi : v);
}
double ast_builtin_saturate(double v) {
    return ast_builtin_clamp(v, 0.0, 1.0);
}
double ast_builtin_step(double edge, double v) {
    return v < edge ? 0.0 : 1.0;
}
double ast_builtin_smoothstep(double edge0, double edge1, double v) {
    if (edge0 == edge1) {
        return ast_builtin_step(edge0, v);
    }
    const double t = ast_builtin_saturate((v - edge0) / (edge1 - edge0));
    return t * t * (3.0 - 2.0 * t);
}
double ast_builtin_select(double condition, double when_true, double when_false) {
    return condition != 0.0 ? when_true : when_false;
}

enum class NodeKind {
    Number,
    Variable,
    Function,
    Neg,
    Not,
    Add,
    Sub,
    Mul,
    Div,
    Mod,
    Pow,
    Less,
    LessEqual,
    Greater,
    GreaterEqual,
    Equal,
    NotEqual,
    And,
    Or,
};

struct AstNode {
    NodeKind kind = NodeKind::Number;
    double number = 0.0;
    size_t variable = 0;
    std::string function_name;
    std::vector<std::unique_ptr<AstNode>> args;
    std::unique_ptr<AstNode> lhs;
    std::unique_ptr<AstNode> rhs;
};

struct FunctionInfo {
    using Unary = double (*)(double);
    using Binary = double (*)(double, double);
    using Ternary = double (*)(double, double, double);

    const char* name;
    size_t arity;
    Unary unary = nullptr;
    Binary binary = nullptr;
    Ternary ternary = nullptr;
};

const std::vector<FunctionInfo>& all_functions();

const FunctionInfo* find_function(const std::string& name) {
    for (const auto& function : all_functions()) {
        if (name == function.name) {
            return &function;
        }
    }
    return nullptr;
}

const std::vector<FunctionInfo>& all_functions() {
    static const std::vector<FunctionInfo> functions = {
        {"sin", 1, ast_builtin_sin},
        {"cos", 1, ast_builtin_cos},
        {"tan", 1, ast_builtin_tan},
        {"sqrt", 1, ast_builtin_sqrt},
        {"abs", 1, ast_builtin_abs},
        {"floor", 1, ast_builtin_floor},
        {"ceil", 1, ast_builtin_ceil},
        {"round", 1, ast_builtin_round},
        {"exp", 1, ast_builtin_exp},
        {"log", 1, ast_builtin_log},
        {"pow", 2, nullptr, ast_builtin_pow},
        {"fmod", 2, nullptr, ast_builtin_fmod},
        {"min", 2, nullptr, ast_builtin_min},
        {"max", 2, nullptr, ast_builtin_max},
        {"lerp", 3, nullptr, nullptr, ast_builtin_lerp},
        {"clamp", 3, nullptr, nullptr, ast_builtin_clamp},
        {"saturate", 1, ast_builtin_saturate},
        {"step", 2, nullptr, ast_builtin_step},
        {"smoothstep", 3, nullptr, nullptr, ast_builtin_smoothstep},
        {"select", 3, nullptr, nullptr, ast_builtin_select},
    };
    return functions;
}

bool is_identifier_start(char ch) {
    const unsigned char uch = static_cast<unsigned char>(ch);
    return std::isalpha(uch) || ch == '_';
}

bool is_identifier_continue(char ch) {
    const unsigned char uch = static_cast<unsigned char>(ch);
    return std::isalnum(uch) || ch == '_';
}

bool is_reserved_identifier(const std::string& name) {
    return name == "and" ||
           name == "or" ||
           name == "not" ||
           name == "derivative" ||
           name == "pi" ||
           name == "epsilon" ||
           find_function(name) != nullptr;
}

// Symbolic differentiation can duplicate subtrees. Keep compilation resource use
// bounded because expressions originate in user-authored Flex documents.
constexpr size_t kMaximumDerivativeAstNodes = 4096;

class Differentiator {
public:
    explicit Differentiator(size_t variable) : variable_(variable) {}

    std::unique_ptr<AstNode> run(const AstNode& node) {
        auto result = differentiate(node);
        if (exceeded_) {
            return nullptr;
        }
        return result;
    }

private:
    std::unique_ptr<AstNode> make(NodeKind kind) {
        if (++node_count_ > kMaximumDerivativeAstNodes) {
            exceeded_ = true;
            return nullptr;
        }
        auto node = std::make_unique<AstNode>();
        node->kind = kind;
        return node;
    }

    std::unique_ptr<AstNode> number(double value) {
        auto node = make(NodeKind::Number);
        if (node) node->number = value;
        return node;
    }

    std::unique_ptr<AstNode> unary(NodeKind kind, std::unique_ptr<AstNode> value) {
        if (!value) return nullptr;
        auto node = make(kind);
        if (node) node->lhs = std::move(value);
        return node;
    }

    std::unique_ptr<AstNode> binary(NodeKind kind,
                                    std::unique_ptr<AstNode> lhs,
                                    std::unique_ptr<AstNode> rhs) {
        if (!lhs || !rhs) return nullptr;
        auto node = make(kind);
        if (node) {
            node->lhs = std::move(lhs);
            node->rhs = std::move(rhs);
        }
        return node;
    }

    std::unique_ptr<AstNode> function(
        const char* name, std::vector<std::unique_ptr<AstNode>> args) {
        if (std::any_of(args.begin(), args.end(),
                        [](const auto& arg) { return arg == nullptr; })) {
            return nullptr;
        }
        auto node = make(NodeKind::Function);
        if (node) {
            node->function_name = name;
            node->args = std::move(args);
        }
        return node;
    }

    std::unique_ptr<AstNode> clone(const AstNode& source) {
        auto node = make(source.kind);
        if (!node) return nullptr;
        node->number = source.number;
        node->variable = source.variable;
        node->function_name = source.function_name;
        if (source.lhs) node->lhs = clone(*source.lhs);
        if (source.rhs) node->rhs = clone(*source.rhs);
        node->args.reserve(source.args.size());
        for (const auto& arg : source.args) {
            node->args.push_back(clone(*arg));
        }
        if (exceeded_) return nullptr;
        return node;
    }

    std::unique_ptr<AstNode> select(std::unique_ptr<AstNode> condition,
                                    std::unique_ptr<AstNode> when_true,
                                    std::unique_ptr<AstNode> when_false) {
        std::vector<std::unique_ptr<AstNode>> args;
        args.push_back(std::move(condition));
        args.push_back(std::move(when_true));
        args.push_back(std::move(when_false));
        return function("select", std::move(args));
    }

    std::unique_ptr<AstNode> differentiate(const AstNode& node) {
        switch (node.kind) {
        case NodeKind::Number:
            return number(0.0);
        case NodeKind::Variable:
            return number(node.variable == variable_ ? 1.0 : 0.0);
        case NodeKind::Function:
            return differentiate_function(node);
        case NodeKind::Neg:
            return unary(NodeKind::Neg, differentiate(*node.lhs));
        case NodeKind::Add:
        case NodeKind::Sub:
            return binary(node.kind, differentiate(*node.lhs), differentiate(*node.rhs));
        case NodeKind::Mul:
            return binary(
                NodeKind::Add,
                binary(NodeKind::Mul, differentiate(*node.lhs), clone(*node.rhs)),
                binary(NodeKind::Mul, clone(*node.lhs), differentiate(*node.rhs)));
        case NodeKind::Div:
            return binary(
                NodeKind::Div,
                binary(NodeKind::Sub,
                       binary(NodeKind::Mul, differentiate(*node.lhs), clone(*node.rhs)),
                       binary(NodeKind::Mul, clone(*node.lhs), differentiate(*node.rhs))),
                binary(NodeKind::Mul, clone(*node.rhs), clone(*node.rhs)));
        case NodeKind::Pow:
            return differentiate_power(*node.lhs, *node.rhs);
        case NodeKind::Mod:
            return nullptr;
        case NodeKind::Not:
        case NodeKind::Less:
        case NodeKind::LessEqual:
        case NodeKind::Greater:
        case NodeKind::GreaterEqual:
        case NodeKind::Equal:
        case NodeKind::NotEqual:
        case NodeKind::And:
        case NodeKind::Or:
            return number(0.0);
        }
        return nullptr;
    }

    std::unique_ptr<AstNode> differentiate_power(const AstNode& base,
                                                  const AstNode& exponent) {
        if (exponent.kind == NodeKind::Number) {
            if (exponent.number == 0.0) return number(0.0);
            if (exponent.number == 1.0) return differentiate(base);
            return binary(
                NodeKind::Mul,
                binary(NodeKind::Mul,
                       number(exponent.number),
                       binary(NodeKind::Pow, clone(base), number(exponent.number - 1.0))),
                differentiate(base));
        }

        std::vector<std::unique_ptr<AstNode>> log_args;
        log_args.push_back(clone(base));
        auto logarithm = function("log", std::move(log_args));
        auto logarithmic_derivative = binary(
            NodeKind::Add,
            binary(NodeKind::Mul, differentiate(exponent), std::move(logarithm)),
            binary(NodeKind::Mul,
                   clone(exponent),
                   binary(NodeKind::Div, differentiate(base), clone(base))));
        return binary(NodeKind::Mul,
                      binary(NodeKind::Pow, clone(base), clone(exponent)),
                      std::move(logarithmic_derivative));
    }

    std::unique_ptr<AstNode> differentiate_function(const AstNode& node) {
        const std::string& name = node.function_name;
        const AstNode& x = *node.args[0];
        if (name == "fmod") return nullptr;
        if (name == "sin") {
            return binary(NodeKind::Mul,
                          function("cos", one(clone(x))), differentiate(x));
        }
        if (name == "cos") {
            return binary(NodeKind::Mul,
                          unary(NodeKind::Neg, function("sin", one(clone(x)))),
                          differentiate(x));
        }
        if (name == "tan") {
            auto cosine = function("cos", one(clone(x)));
            if (!cosine) return nullptr;
            auto cosine_copy = clone(*cosine);
            return binary(NodeKind::Div, differentiate(x),
                          binary(NodeKind::Mul, std::move(cosine_copy),
                                 std::move(cosine)));
        }
        if (name == "sqrt") {
            return binary(NodeKind::Div, differentiate(x),
                          binary(NodeKind::Mul, number(2.0),
                                 function("sqrt", one(clone(x)))));
        }
        if (name == "exp") {
            return binary(NodeKind::Mul, function("exp", one(clone(x))), differentiate(x));
        }
        if (name == "log") {
            return binary(NodeKind::Div, differentiate(x), clone(x));
        }
        if (name == "pow") {
            return differentiate_power(*node.args[0], *node.args[1]);
        }
        if (name == "abs") {
            auto at_zero = binary(NodeKind::Equal, clone(x), number(0.0));
            auto positive = binary(NodeKind::Greater, clone(x), number(0.0));
            return select(std::move(at_zero), number(0.0),
                          select(std::move(positive), differentiate(x),
                                 unary(NodeKind::Neg, differentiate(x))));
        }
        if (name == "floor" || name == "ceil" || name == "round" || name == "step") {
            return number(0.0);
        }
        if (name == "min" || name == "max") {
            const NodeKind comparison = name == "min" ? NodeKind::Less : NodeKind::Greater;
            return select(binary(comparison, clone(*node.args[0]), clone(*node.args[1])),
                          differentiate(*node.args[0]), differentiate(*node.args[1]));
        }
        if (name == "lerp") {
            auto expanded = binary(
                NodeKind::Add, clone(*node.args[0]),
                binary(NodeKind::Mul,
                       binary(NodeKind::Sub, clone(*node.args[1]), clone(*node.args[0])),
                       clone(*node.args[2])));
            return expanded ? differentiate(*expanded) : nullptr;
        }
        if (name == "clamp") {
            auto below = binary(NodeKind::Less, clone(*node.args[0]), clone(*node.args[1]));
            auto above = binary(NodeKind::Greater, clone(*node.args[0]), clone(*node.args[2]));
            return select(std::move(below), differentiate(*node.args[1]),
                          select(std::move(above), differentiate(*node.args[2]),
                                 differentiate(*node.args[0])));
        }
        if (name == "saturate") {
            auto below = binary(NodeKind::Less, clone(x), number(0.0));
            auto above = binary(NodeKind::Greater, clone(x), number(1.0));
            return select(std::move(below), number(0.0),
                          select(std::move(above), number(0.0), differentiate(x)));
        }
        if (name == "smoothstep") {
            auto normalized = binary(
                NodeKind::Div,
                binary(NodeKind::Sub, clone(*node.args[2]), clone(*node.args[0])),
                binary(NodeKind::Sub, clone(*node.args[1]), clone(*node.args[0])));
            auto t = function("saturate", one(std::move(normalized)));
            if (!t) return nullptr;
            auto dt = differentiate(*t);
            auto t_copy = clone(*t);
            auto scaled_t = binary(NodeKind::Mul, number(6.0), std::move(t_copy));
            auto one_minus_t = binary(NodeKind::Sub, number(1.0), std::move(t));
            auto derivative = binary(
                NodeKind::Mul,
                binary(NodeKind::Mul, std::move(scaled_t), std::move(one_minus_t)),
                std::move(dt));
            auto equal_edges = binary(NodeKind::Equal,
                                      clone(*node.args[0]), clone(*node.args[1]));
            return select(std::move(equal_edges), number(0.0), std::move(derivative));
        }
        if (name == "select") {
            return select(clone(*node.args[0]), differentiate(*node.args[1]),
                          differentiate(*node.args[2]));
        }
        return nullptr;
    }

    static std::vector<std::unique_ptr<AstNode>> one(std::unique_ptr<AstNode> arg) {
        std::vector<std::unique_ptr<AstNode>> args;
        args.push_back(std::move(arg));
        return args;
    }

    size_t variable_;
    size_t node_count_ = 0;
    bool exceeded_ = false;
};

class Parser {
public:
    Parser(const std::string& source, const std::map<std::string, size_t>& variables)
        : source_(source), variables_(variables) {}

    std::unique_ptr<AstNode> parse() {
        auto node = parse_or();
        skip_ws();
        if (!node || pos_ != source_.size()) {
            return nullptr;
        }
        return node;
    }

private:
    std::unique_ptr<AstNode> parse_or() {
        auto lhs = parse_and();
        while (match("||") || match_word("or")) {
            auto rhs = parse_and();
            if (!lhs || !rhs) return nullptr;
            lhs = binary(NodeKind::Or, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<AstNode> parse_and() {
        auto lhs = parse_compare();
        while (match("&&") || match_word("and")) {
            auto rhs = parse_compare();
            if (!lhs || !rhs) return nullptr;
            lhs = binary(NodeKind::And, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<AstNode> parse_compare() {
        auto lhs = parse_add();
        for (;;) {
            NodeKind kind;
            if (match("<=")) kind = NodeKind::LessEqual;
            else if (match(">=")) kind = NodeKind::GreaterEqual;
            else if (match("==")) kind = NodeKind::Equal;
            else if (match("!=")) kind = NodeKind::NotEqual;
            else if (match("<")) kind = NodeKind::Less;
            else if (match(">")) kind = NodeKind::Greater;
            else break;

            auto rhs = parse_add();
            if (!lhs || !rhs) return nullptr;
            lhs = binary(kind, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<AstNode> parse_add() {
        auto lhs = parse_mul();
        for (;;) {
            NodeKind kind;
            if (match("+")) kind = NodeKind::Add;
            else if (match("-")) kind = NodeKind::Sub;
            else break;

            auto rhs = parse_mul();
            if (!lhs || !rhs) return nullptr;
            lhs = binary(kind, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<AstNode> parse_mul() {
        auto lhs = parse_power();
        for (;;) {
            NodeKind kind;
            if (match("*")) kind = NodeKind::Mul;
            else if (match("/")) kind = NodeKind::Div;
            else if (match("%")) kind = NodeKind::Mod;
            else break;

            auto rhs = parse_power();
            if (!lhs || !rhs) return nullptr;
            lhs = binary(kind, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<AstNode> parse_power() {
        auto lhs = parse_unary();
        if (match("^")) {
            auto rhs = parse_power();
            if (!lhs || !rhs) return nullptr;
            lhs = binary(NodeKind::Pow, std::move(lhs), std::move(rhs));
        }
        return lhs;
    }

    std::unique_ptr<AstNode> parse_unary() {
        if (match("-")) {
            auto node = parse_unary();
            if (!node) return nullptr;
            auto out = std::make_unique<AstNode>();
            out->kind = NodeKind::Neg;
            out->lhs = std::move(node);
            return out;
        }
        if (match("!") || match_word("not")) {
            auto node = parse_unary();
            if (!node) return nullptr;
            auto out = std::make_unique<AstNode>();
            out->kind = NodeKind::Not;
            out->lhs = std::move(node);
            return out;
        }
        return parse_primary();
    }

    std::unique_ptr<AstNode> parse_primary() {
        skip_ws();
        if (match("(")) {
            auto node = parse_or();
            if (!match(")")) return nullptr;
            return node;
        }
        if (pos_ < source_.size() &&
            (std::isdigit(static_cast<unsigned char>(source_[pos_])) || source_[pos_] == '.')) {
            return parse_number();
        }
        if (pos_ < source_.size() &&
            (std::isalpha(static_cast<unsigned char>(source_[pos_])) || source_[pos_] == '_')) {
            return parse_identifier();
        }
        return nullptr;
    }

    std::unique_ptr<AstNode> parse_number() {
        const char* begin = source_.c_str() + pos_;
        char* end = nullptr;
        double value = std::strtod(begin, &end);
        if (end == begin) return nullptr;
        pos_ += static_cast<size_t>(end - begin);
        auto node = std::make_unique<AstNode>();
        node->kind = NodeKind::Number;
        node->number = value;
        return node;
    }

    std::unique_ptr<AstNode> parse_identifier() {
        size_t start = pos_++;
        while (pos_ < source_.size()) {
            unsigned char ch = static_cast<unsigned char>(source_[pos_]);
            if (!std::isalnum(ch) && source_[pos_] != '_') break;
            ++pos_;
        }
        std::string name = source_.substr(start, pos_ - start);

        skip_ws();
        if (match("(")) {
            std::vector<std::unique_ptr<AstNode>> args;
            skip_ws();
            if (!match(")")) {
                for (;;) {
                    auto arg = parse_or();
                    if (!arg) return nullptr;
                    args.push_back(std::move(arg));
                    if (match(")")) break;
                    if (!match(",")) return nullptr;
                }
            }

            if (name == "derivative") {
                if (args.size() != 2 || args[1]->kind != NodeKind::Variable) {
                    return nullptr;
                }
                Differentiator differentiator(args[1]->variable);
                return differentiator.run(*args[0]);
            }

            const FunctionInfo* function = find_function(name);
            if (!function || function->arity != args.size()) {
                return nullptr;
            }
            auto node = std::make_unique<AstNode>();
            node->kind = NodeKind::Function;
            node->function_name = std::move(name);
            node->args = std::move(args);
            return node;
        }

        if (name == "pi") {
            auto node = std::make_unique<AstNode>();
            node->kind = NodeKind::Number;
            node->number = 3.14159265358979323846;
            return node;
        }
        if (name == "epsilon") {
            auto node = std::make_unique<AstNode>();
            node->kind = NodeKind::Number;
            node->number = std::numeric_limits<double>::epsilon();
            return node;
        }

        auto it = variables_.find(name);
        if (it == variables_.end()) {
            return nullptr;
        }
        auto node = std::make_unique<AstNode>();
        node->kind = NodeKind::Variable;
        node->variable = it->second;
        return node;
    }

    bool match(const char* token) {
        skip_ws();
        size_t len = std::strlen(token);
        if (source_.compare(pos_, len, token) != 0) {
            return false;
        }
        pos_ += len;
        return true;
    }

    bool match_word(const char* word) {
        skip_ws();
        size_t len = std::strlen(word);
        if (source_.compare(pos_, len, word) != 0) {
            return false;
        }
        size_t end = pos_ + len;
        const bool before_ok = pos_ == 0 ||
            !(std::isalnum(static_cast<unsigned char>(source_[pos_ - 1])) || source_[pos_ - 1] == '_');
        const bool after_ok = end >= source_.size() ||
            !(std::isalnum(static_cast<unsigned char>(source_[end])) || source_[end] == '_');
        if (!before_ok || !after_ok) {
            return false;
        }
        pos_ = end;
        return true;
    }

    void skip_ws() {
        while (pos_ < source_.size() &&
               std::isspace(static_cast<unsigned char>(source_[pos_]))) {
            ++pos_;
        }
    }

    static std::unique_ptr<AstNode> binary(NodeKind kind,
                                           std::unique_ptr<AstNode> lhs,
                                           std::unique_ptr<AstNode> rhs) {
        auto node = std::make_unique<AstNode>();
        node->kind = kind;
        node->lhs = std::move(lhs);
        node->rhs = std::move(rhs);
        return node;
    }

    const std::string& source_;
    const std::map<std::string, size_t>& variables_;
    size_t pos_ = 0;
};

double evaluate_ast(const AstNode& node, const double* values) {
    const auto left = [&] { return evaluate_ast(*node.lhs, values); };
    const auto right = [&] { return evaluate_ast(*node.rhs, values); };
    switch (node.kind) {
    case NodeKind::Number: return node.number;
    case NodeKind::Variable: return values[node.variable];
    case NodeKind::Neg: return -left();
    case NodeKind::Not: return left() == 0;
    case NodeKind::Add: return left() + right();
    case NodeKind::Sub: return left() - right();
    case NodeKind::Mul: return left() * right();
    case NodeKind::Div: return left() / right();
    case NodeKind::Mod: return std::fmod(left(), right());
    case NodeKind::Pow: return std::pow(left(), right());
    case NodeKind::Less: return left() < right();
    case NodeKind::LessEqual: return left() <= right();
    case NodeKind::Greater: return left() > right();
    case NodeKind::GreaterEqual: return left() >= right();
    case NodeKind::Equal: return left() == right();
    case NodeKind::NotEqual: return left() != right();
    case NodeKind::And: return left() != 0 && right() != 0;
    case NodeKind::Or: return left() != 0 || right() != 0;
    case NodeKind::Function: {
        const auto* function = find_function(node.function_name);
        const auto arg = [&](size_t index) { return evaluate_ast(*node.args[index], values); };
        if (function->arity == 1)
            return function->unary(arg(0));
        if (function->arity == 2)
            return function->binary(arg(0), arg(1));
        return function->ternary(arg(0), arg(1), arg(2));
    }
    }
    throw std::logic_error("Unknown expression node");
}

} // namespace

struct AstExpressionProgram::Impl {
    std::unique_ptr<AstNode> ast;
    std::vector<std::string> names;
    std::vector<Symbol> symbols;
    std::vector<double> values;
};

AstExpressionProgram::AstExpressionProgram() : impl_(std::make_unique<Impl>()) {}
AstExpressionProgram::~AstExpressionProgram() = default;
AstExpressionProgram::AstExpressionProgram(AstExpressionProgram&&) noexcept = default;
AstExpressionProgram& AstExpressionProgram::operator=(AstExpressionProgram&&) noexcept = default;

std::unique_ptr<AstExpressionProgram> AstExpressionProgram::compile(
    const std::string& expression,
    const std::vector<std::string>& names) {
    std::map<std::string, size_t> variable_map;
    for (size_t i = 0; i < names.size(); ++i) {
        variable_map.emplace(names[i], i);
    }

    Parser parser(expression, variable_map);
    auto ast = parser.parse();
    if (!ast) {
        return nullptr;
    }

    auto program = std::make_unique<AstExpressionProgram>();
    program->impl_->names = names;
    program->impl_->symbols.reserve(names.size());
    program->impl_->values.assign(names.size(), 0.0);
    for (const auto& name : names) {
        program->impl_->symbols.emplace_back(name);
    }

    program->impl_->ast = std::move(ast);
    return program;
}

std::vector<std::string> AstExpressionProgram::collect_variables(const std::string& expression) {
    std::vector<std::string> variables;
    for (size_t i = 0; i < expression.size();) {
        if (!is_identifier_start(expression[i])) {
            ++i;
            continue;
        }

        const size_t start = i++;
        while (i < expression.size() && is_identifier_continue(expression[i])) {
            ++i;
        }

        std::string name = expression.substr(start, i - start);
        size_t next = i;
        while (next < expression.size() &&
               std::isspace(static_cast<unsigned char>(expression[next]))) {
            ++next;
        }
        if (next < expression.size() && expression[next] == '(') {
            continue;
        }
        if (!is_reserved_identifier(name)) {
            variables.push_back(std::move(name));
        }
    }

    std::sort(variables.begin(), variables.end());
    variables.erase(std::unique(variables.begin(), variables.end()), variables.end());
    return variables;
}

float AstExpressionProgram::evaluate(
    const std::unordered_map<Symbol, float, SymbolHash>& float_inputs) {
    for (size_t i = 0; i < impl_->symbols.size(); ++i) {
        auto it = float_inputs.find(impl_->symbols[i]);
        impl_->values[i] = it != float_inputs.end() ? static_cast<double>(it->second) : 0.0;
    }

    return static_cast<float>(evaluate_slots(impl_->values));
}

double AstExpressionProgram::evaluate_double(
    const std::unordered_map<Symbol, double, SymbolHash>& double_inputs) {
    for (size_t i = 0; i < impl_->symbols.size(); ++i) {
        auto it = double_inputs.find(impl_->symbols[i]);
        impl_->values[i] = it != double_inputs.end() ? it->second : 0.0;
    }

    return evaluate_slots(impl_->values);
}

float AstExpressionProgram::evaluate_slots(const float* values, size_t count) {
    if (count != impl_->names.size()) {
        throw std::invalid_argument("AST expression slot count does not match names()");
    }
    if (values == nullptr && count != 0) {
        throw std::invalid_argument("AST expression slots must not be null");
    }
    for (size_t i = 0; i < count; ++i) {
        impl_->values[i] = static_cast<double>(values[i]);
    }
    return static_cast<float>(evaluate_slots(impl_->values));
}

double AstExpressionProgram::evaluate_slots(const double* values, size_t count) {
    return static_cast<const AstExpressionProgram&>(*this).evaluate_slots(values, count);
}

double AstExpressionProgram::evaluate_slots(const double* values, size_t count) const {
    if (count != impl_->names.size()) {
        throw std::invalid_argument("AST expression slot count does not match names()");
    }
    if (values == nullptr && count != 0) {
        throw std::invalid_argument("AST expression slots must not be null");
    }

    return evaluate_ast(*impl_->ast, values);
}

float AstExpressionProgram::evaluate_slots(const std::vector<float>& values) {
    return evaluate_slots(values.data(), values.size());
}

double AstExpressionProgram::evaluate_slots(const std::vector<double>& values) {
    return static_cast<const AstExpressionProgram&>(*this).evaluate_slots(values);
}

double AstExpressionProgram::evaluate_slots(const std::vector<double>& values) const {
    return evaluate_slots(values.data(), values.size());
}

const std::vector<std::string>& AstExpressionProgram::names() const {
    return impl_->names;
}


} // namespace gUIkits::expression
