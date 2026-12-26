#include "ComplexParser.h"
#include <algorithm>
#include <cctype>
#include <cmath>
#include <iomanip>
#include <limits>
#include <sstream>

namespace {

constexpr double kPi = 3.14159265358979323846;
constexpr double kEulerE = 2.71828182845904523536;

struct ParserException {
    ParseErrorCode code;
    size_t pos;
    std::string token;
};

bool isAsciiDigit(char c) {
    return std::isdigit(static_cast<unsigned char>(c)) != 0;
}

bool isAsciiAlpha(char c) {
    return std::isalpha(static_cast<unsigned char>(c)) != 0;
}

bool isAsciiSpace(char c) {
    return std::isspace(static_cast<unsigned char>(c)) != 0;
}

std::string toLowerAscii(std::string s) {
    for (char& ch : s) {
        ch = static_cast<char>(std::tolower(static_cast<unsigned char>(ch)));
    }
    return s;
}

std::string formatGLSLFloat(double v) {
    if (v == 0.0) {
        return "0.0";
    }
    std::ostringstream ss;
    ss << std::setprecision(17) << v;
    std::string s = ss.str();
    if (s.find('.') == std::string::npos && s.find('e') == std::string::npos && s.find('E') == std::string::npos) {
        s += ".0";
    }
    return s;
}

std::complex<double> principalInput(std::complex<double> v) {
    return { v.real() == 0.0 ? 0.0 : v.real(), v.imag() == 0.0 ? 0.0 : v.imag() };
}

std::complex<double> undefinedValue() {
    double nan = std::numeric_limits<double>::quiet_NaN();
    return { nan, nan };
}

class ConstantNode : public ASTNode {
    std::complex<double> val;
public:
    ConstantNode(double r, double im = 0.0) : val(r, im) {}
    std::complex<double> evaluate(std::complex<double>) const override { return val; }
    std::string toGLSL() const override {
        return "Complex(NUM(" + formatGLSLFloat(val.real()) + "), NUM(" + formatGLSLFloat(val.imag()) + "))";
    }
};

class VariableNode : public ASTNode {
public:
    std::complex<double> evaluate(std::complex<double> z) const override { return z; }
    std::string toGLSL() const override { return "z"; }
};

class UnaryNegNode : public ASTNode {
    std::shared_ptr<ASTNode> child;
public:
    explicit UnaryNegNode(std::shared_ptr<ASTNode> c) : child(std::move(c)) {}
    std::complex<double> evaluate(std::complex<double> z) const override {
        return -child->evaluate(z);
    }
    std::string toGLSL() const override {
        return "(-(" + child->toGLSL() + "))";
    }
};

class BinaryOpNode : public ASTNode {
    char op;
    std::shared_ptr<ASTNode> left;
    std::shared_ptr<ASTNode> right;
public:
    BinaryOpNode(char o, std::shared_ptr<ASTNode> l, std::shared_ptr<ASTNode> r)
        : op(o), left(std::move(l)), right(std::move(r)) {}

    std::complex<double> evaluate(std::complex<double> z) const override {
        auto l = left->evaluate(z);
        auto r = right->evaluate(z);
        if (!std::isfinite(l.real()) || !std::isfinite(l.imag()) ||
            !std::isfinite(r.real()) || !std::isfinite(r.imag())) return undefinedValue();
        if (op == '+') return l + r;
        if (op == '-') return l - r;
        if (op == '*') return l * r;
        if (op == '/') return r == 0.0 ? undefinedValue() : l / r;
        if (op == '^') {
            if (l == 0.0) return r.real() > 0.0 ? std::complex<double>{} : undefinedValue();
            if (r == 2.0) return l * l;
            return std::pow(principalInput(l), principalInput(r));
        }
        return { 0.0, 0.0 };
    }

    std::string toGLSL() const override {
        if (op == '+') return "complex_add(" + left->toGLSL() + ", " + right->toGLSL() + ")";
        if (op == '-') return "complex_sub(" + left->toGLSL() + ", " + right->toGLSL() + ")";
        if (op == '*') return "complex_mul(" + left->toGLSL() + ", " + right->toGLSL() + ")";
        if (op == '/') return "complex_div(" + left->toGLSL() + ", " + right->toGLSL() + ")";
        if (op == '^') return "complex_pow(" + left->toGLSL() + ", " + right->toGLSL() + ")";
        return "Complex(0.0, 0.0)";
    }
};

class UnaryFuncNode : public ASTNode {
    std::string name;
    std::shared_ptr<ASTNode> child;
public:
    UnaryFuncNode(std::string n, std::shared_ptr<ASTNode> c)
        : name(std::move(n)), child(std::move(c)) {}

    std::complex<double> evaluate(std::complex<double> z) const override {
        auto v = principalInput(child->evaluate(z));
        if (!std::isfinite(v.real()) || !std::isfinite(v.imag())) return undefinedValue();
        if (v == 0.0 && (name == "log" || name == "ln" || name == "log10" || name == "arg")) return undefinedValue();
        if (name == "atan" && v.real() == 0.0 && std::abs(v.imag()) == 1.0) return undefinedValue();
        if (name == "tan" && v.imag() == 0.0 && std::abs(std::remainder(v.real(), kPi)) == kPi / 2) return undefinedValue();
        if (name == "tanh" && v.real() == 0.0 && std::abs(std::remainder(v.imag(), kPi)) == kPi / 2) return undefinedValue();
        if (name == "sin")   return std::sin(v);
        if (name == "cos")   return std::cos(v);
        if (name == "tan")   return std::tan(v);
        if (name == "sinh")  return std::sinh(v);
        if (name == "cosh")  return std::cosh(v);
        if (name == "tanh")  return std::tanh(v);
        if (name == "asin")  return std::asin(v);
        if (name == "acos")  return std::acos(v);
        if (name == "atan")  return std::atan(v);
        if (name == "exp")   return std::exp(v);
        if (name == "log" || name == "ln") return std::log(v);
        if (name == "log10") return std::log10(v);
        if (name == "sqrt")  return std::sqrt(v);
        if (name == "abs")   return { std::abs(v), 0.0 };
        if (name == "arg")   return { std::arg(v), 0.0 };
        if (name == "conj")  return std::conj(v);
        if (name == "re")    return { v.real(), 0.0 };
        if (name == "im")    return { v.imag(), 0.0 };
        return { 0.0, 0.0 };
    }

    std::string toGLSL() const override {
        if (name == "ln") return "complex_log(" + child->toGLSL() + ")";
        return "complex_" + name + "(" + child->toGLSL() + ")";
    }
};

bool isSupportedFunction(const std::string& name) {
    return name == "sin" || name == "cos" || name == "tan" ||
           name == "sinh" || name == "cosh" || name == "tanh" ||
           name == "asin" || name == "acos" || name == "atan" ||
           name == "exp" || name == "log" || name == "ln" ||
           name == "log10" || name == "sqrt" ||
           name == "abs" || name == "arg" || name == "conj" ||
           name == "re" || name == "im";
}

struct DepthGuard {
    int& depth;
    size_t pos;
    DepthGuard(int& d, size_t p, int maxDepth) : depth(d), pos(p) {
        if (++depth > maxDepth) {
            throw ParserException{ ParseErrorCode::ExpressionTooDeep, pos, "" };
        }
    }
    ~DepthGuard() { --depth; }
};

}

ComplexParser::ComplexParser() : m_root(nullptr), m_pos(0), m_depth(0) {}

char ComplexParser::peek() const {
    return m_pos < m_expr.length() ? m_expr[m_pos] : '\0';
}

char ComplexParser::peekAt(size_t offset) const {
    size_t idx = m_pos + offset;
    return idx < m_expr.length() ? m_expr[idx] : '\0';
}

char ComplexParser::get() {
    return m_pos < m_expr.length() ? m_expr[m_pos++] : '\0';
}

void ComplexParser::skipWhitespace() {
    while (isAsciiSpace(peek())) {
        m_pos++;
    }
}

std::string ComplexParser::currentToken() const {
    size_t end = m_pos + 1;
    while (end < m_expr.size() && (static_cast<unsigned char>(m_expr[end]) & 0xC0) == 0x80) ++end;
    return m_expr.substr(m_pos, end - m_pos);
}

void ComplexParser::closeParenthesis() {
    skipWhitespace();
    if (peek() != ')') {
        auto code = peek() == '\0' ? ParseErrorCode::UnmatchedParenthesis : ParseErrorCode::UnexpectedToken;
        throw ParserException{ code, m_pos, currentToken() };
    }
    get();
}

bool ComplexParser::startsImplicitMultiplication() const {
    char c = peek();
    return c == '(' || isAsciiAlpha(c);
}

ParseResult ComplexParser::parse(const std::string& expression) {
    if (expression.size() > kMaxBytes) {
        return { false, ParseErrorCode::ExpressionTooLong, kMaxBytes, "" };
    }
    m_expr = expression;
    m_pos = 0;
    m_depth = 0;

    skipWhitespace();
    if (peek() == '\0') {
        return { false, ParseErrorCode::EmptyExpression, 0, "" };
    }

    try {
        auto parsedRoot = parseExpression();
        skipWhitespace();
        if (m_pos != m_expr.size()) {
            return { false, ParseErrorCode::UnexpectedToken, m_pos, currentToken() };
        }
        if (!parsedRoot) {
            return { false, ParseErrorCode::UnexpectedToken, m_pos, "" };
        }
        m_root = std::move(parsedRoot);
        return { true, ParseErrorCode::None, 0, "" };
    }
    catch (const ParserException& e) {
        return { false, e.code, e.pos, e.token };
    }
    catch (...) {
        return { false, ParseErrorCode::UnexpectedToken, m_pos, "" };
    }
}

std::complex<double> ComplexParser::evaluate(std::complex<double> z) const {
    if (m_root) {
        return m_root->evaluate(z);
    }
    return { 0.0, 0.0 };
}

std::string ComplexParser::generateGLSL() const {
    if (m_root) {
        return m_root->toGLSL();
    }
    return "Complex(0.0, 0.0)";
}

bool ComplexParser::hasValidExpression() const {
    return m_root != nullptr;
}

std::shared_ptr<ASTNode> ComplexParser::parseExpression() {
    DepthGuard guard(m_depth, m_pos, kMaxDepth);
    auto node = parseTerm();
    while (true) {
        skipWhitespace();
        char op = peek();
        if (op == '+' || op == '-') {
            get();
            auto rhs = parseTerm();
            node = std::make_shared<BinaryOpNode>(op, std::move(node), std::move(rhs));
        }
        else {
            break;
        }
    }
    return node;
}

std::shared_ptr<ASTNode> ComplexParser::parseTerm() {
    DepthGuard guard(m_depth, m_pos, kMaxDepth);
    auto node = parseUnary();
    while (true) {
        skipWhitespace();
        char op = peek();
        if (op == '*' || op == '/') {
            get();
            auto rhs = parseUnary();
            node = std::make_shared<BinaryOpNode>(op, std::move(node), std::move(rhs));
        }
        else if (startsImplicitMultiplication()) {
            auto rhs = parsePower();
            node = std::make_shared<BinaryOpNode>('*', std::move(node), std::move(rhs));
        }
        else {
            break;
        }
    }
    return node;
}

std::shared_ptr<ASTNode> ComplexParser::parseUnary() {
    DepthGuard guard(m_depth, m_pos, kMaxDepth);
    skipWhitespace();
    char c = peek();
    if (c == '+') {
        get();
        return parseUnary();
    }
    if (c == '-') {
        get();
        return std::make_shared<UnaryNegNode>(parseUnary());
    }
    return parsePower();
}

std::shared_ptr<ASTNode> ComplexParser::parsePower() {
    DepthGuard guard(m_depth, m_pos, kMaxDepth);
    auto base = parseFactor();
    skipWhitespace();
    if (peek() == '^') {
        get();
        auto exponent = parseUnary();
        return std::make_shared<BinaryOpNode>('^', std::move(base), std::move(exponent));
    }
    return base;
}

std::shared_ptr<ASTNode> ComplexParser::parseFactor() {
    DepthGuard guard(m_depth, m_pos, kMaxDepth);
    skipWhitespace();
    size_t startPos = m_pos;
    char c = peek();

    if (c == '(') {
        get();
        auto node = parseExpression();
        closeParenthesis();
        return node;
    }

    if (isAsciiDigit(c) || c == '.') {
        std::string numStr;
        bool hasDigit = false;
        bool hasDot = false;

        while (isAsciiDigit(peek()) || peek() == '.') {
            if (peek() == '.') {
                if (hasDot) {
                    throw ParserException{ ParseErrorCode::InvalidNumber, m_pos, "." };
                }
                hasDot = true;
            }
            else {
                hasDigit = true;
            }
            numStr += get();
        }

        if (!hasDigit) {
            throw ParserException{ ParseErrorCode::InvalidNumber, startPos, numStr };
        }

        if (peek() == 'e' || peek() == 'E') {
            char next1 = peekAt(1);
            char next2 = peekAt(2);
            bool validExp = isAsciiDigit(next1) || ((next1 == '+' || next1 == '-') && isAsciiDigit(next2));
            if (validExp) {
                numStr += get();
                if (peek() == '+' || peek() == '-') {
                    numStr += get();
                }
                while (isAsciiDigit(peek())) {
                    numStr += get();
                }
            }
        }

        try {
            double val = std::stod(numStr);
            if (val > std::numeric_limits<float>::max() || (val != 0.0 && val < std::numeric_limits<float>::min())) {
                throw ParserException{ ParseErrorCode::NumberOutOfRange, startPos, numStr };
            }
            return std::make_shared<ConstantNode>(val, 0.0);
        }
        catch (const std::exception&) {
            throw ParserException{ ParseErrorCode::NumberOutOfRange, startPos, numStr };
        }
    }

    if (isAsciiAlpha(c)) {
        std::string rawIdent;
        while (isAsciiAlpha(peek()) || isAsciiDigit(peek())) {
            rawIdent += get();
        }
        std::string ident = toLowerAscii(rawIdent);

        if (ident == "z") {
            return std::make_shared<VariableNode>();
        }
        if (ident == "i") {
            return std::make_shared<ConstantNode>(0.0, 1.0);
        }
        if (ident == "pi") {
            return std::make_shared<ConstantNode>(kPi, 0.0);
        }
        if (ident == "e") {
            return std::make_shared<ConstantNode>(kEulerE, 0.0);
        }

        if (isSupportedFunction(ident)) {
            skipWhitespace();
            if (peek() != '(') {
                throw ParserException{ ParseErrorCode::MissingFunctionArgument, m_pos, rawIdent };
            }
            get();
            skipWhitespace();
            if (peek() == ')') {
                throw ParserException{ ParseErrorCode::MissingFunctionArgument, m_pos, rawIdent };
            }
            auto child = parseExpression();
            closeParenthesis();
            return std::make_shared<UnaryFuncNode>(ident, std::move(child));
        }

        throw ParserException{ ParseErrorCode::UnknownIdentifier, startPos, rawIdent };
    }

    throw ParserException{ ParseErrorCode::UnexpectedToken, startPos, currentToken() };
}
