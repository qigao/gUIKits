/*
 * Immutable AST-backed numeric expression program.
 *
 * This is the runtime backend for hot binding/state-machine expressions.
 * Unsupported syntax is reported at compile time.
 */

#pragma once

#include <graphics/types.h>
#include <cstddef>
#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace gUIkits::expression {

using graphics::Symbol;
using graphics::SymbolHash;

class AstExpressionProgram {
public:
    AstExpressionProgram();
    ~AstExpressionProgram();

    AstExpressionProgram(const AstExpressionProgram&) = delete;
    AstExpressionProgram& operator=(const AstExpressionProgram&) = delete;
    AstExpressionProgram(AstExpressionProgram&&) noexcept;
    AstExpressionProgram& operator=(AstExpressionProgram&&) noexcept;

    static std::unique_ptr<AstExpressionProgram> compile(const std::string& expression,
                                                         const std::vector<std::string>& names);

    static std::vector<std::string> collect_variables(const std::string& expression);

    float evaluate(const std::unordered_map<Symbol, float, SymbolHash>& float_inputs);
    double evaluate_double(const std::unordered_map<Symbol, double, SymbolHash>& double_inputs);

    // Values are positional and must follow names() exactly.
    float evaluate_slots(const float* values, size_t count);
    double evaluate_slots(const double* values, size_t count);
    // The const overload evaluates the immutable AST without scratch storage.
    double evaluate_slots(const double* values, size_t count) const;
    float evaluate_slots(const std::vector<float>& values);
    double evaluate_slots(const std::vector<double>& values);
    double evaluate_slots(const std::vector<double>& values) const;

    const std::vector<std::string>& names() const;

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace gUIkits::expression
