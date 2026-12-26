#pragma once
#include <complex>
#include <memory>
#include <string>

enum class ParseErrorCode {
    None,
    EmptyExpression,
    UnexpectedToken,
    UnmatchedParenthesis,
    InvalidNumber,
    NumberOutOfRange,
    UnknownIdentifier,
    MissingFunctionArgument,
    ExpressionTooLong,
    ExpressionTooDeep
};

struct ParseResult {
    bool ok = false;
    ParseErrorCode errorCode = ParseErrorCode::None;
    size_t errorPos = 0;
    std::string token;
};

class ASTNode {
public:
    virtual ~ASTNode() = default;
    virtual std::complex<double> evaluate(std::complex<double> z) const = 0;
    virtual std::string toGLSL() const = 0;
};

// 递归下降复数表达式解析器，负责构建AST并生成CPU求值与GPU GLSL代码
class ComplexParser {
public:
    static constexpr size_t kMaxBytes = 255;
    ComplexParser();
    ~ComplexParser() = default;

    ParseResult parse(const std::string& expression);
    std::complex<double> evaluate(std::complex<double> z) const;
    std::string generateGLSL() const;
    bool hasValidExpression() const;

private:
    std::shared_ptr<ASTNode> m_root;
    std::string m_expr;
    size_t m_pos;
    int m_depth;

    static constexpr int kMaxDepth = 128;

    char peek() const;
    char peekAt(size_t offset) const;
    char get();
    void skipWhitespace();
    void closeParenthesis();
    std::string currentToken() const;
    bool startsImplicitMultiplication() const;

    std::shared_ptr<ASTNode> parseExpression();
    std::shared_ptr<ASTNode> parseTerm();
    std::shared_ptr<ASTNode> parseUnary();
    std::shared_ptr<ASTNode> parsePower();
    std::shared_ptr<ASTNode> parseFactor();
};
