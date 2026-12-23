#include "sqn/formula.h"

#include <algorithm>
#include <bit>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <cstdio>
#include <string>

#include "sqn/ops.h"
#include "sqn/index.h"
#include "sqn/waves.h"

namespace sqn {
namespace {

// ---------------------------------------------------------------- lexer

enum class Tok { Number, Ident, LParen, RParen, Comma, Plus, Minus, Star, Slash, Percent, Caret, Lt, Le, Gt, Ge, Eq, Ne, End };

struct Token {
    Tok kind = Tok::End;
    int pos = 0;
    int len = 0;
    float number = 0.0f;
    std::string_view text;
};

struct CompileError {
    Diagnostic diag;
};

Diagnostic makeDiag(int pos, int len, ErrorId id, std::vector<std::string> args = {}) {
    return makeDiagnostic(id, pos, len, std::move(args));
}

bool isIdentStart(char c) { return std::isalpha(static_cast<unsigned char>(c)) || c == '_'; }
bool isIdentChar(char c) { return std::isalnum(static_cast<unsigned char>(c)) || c == '_'; }
bool isDigit(char c) { return c >= '0' && c <= '9'; }

std::vector<Token> lex(std::string_view s) {
    std::vector<Token> out;
    size_t i = 0;
    while (i < s.size()) {
        const char c = s[i];
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            ++i;
            continue;
        }
        Token t;
        t.pos = static_cast<int>(i);
        if (isDigit(c)) {
            size_t j = i;
            while (j < s.size() && isDigit(s[j])) ++j;
            if (j < s.size() && s[j] == '.') {
                ++j;
                if (j >= s.size() || !isDigit(s[j]))
                    throw CompileError{makeDiag(t.pos, static_cast<int>(j - i), ErrorId::NumberMissingDigits)};
                while (j < s.size() && isDigit(s[j])) ++j;
            }
            if (j < s.size() && (s[j] == 'e' || s[j] == 'E')) {
                size_t k = j + 1;
                if (k < s.size() && (s[k] == '+' || s[k] == '-')) ++k;
                if (k < s.size() && isDigit(s[k])) {
                    while (k < s.size() && isDigit(s[k])) ++k;
                    j = k;
                }
            }
            const std::string text(s.substr(i, j - i));
            const double v = std::strtod(text.c_str(), nullptr);
            if (!std::isfinite(v) || std::fabs(v) > 3.0e38)
                throw CompileError{makeDiag(t.pos, static_cast<int>(j - i), ErrorId::NumberTooLarge)};
            t.kind = Tok::Number;
            t.number = static_cast<float>(v);
            t.len = static_cast<int>(j - i);
            t.text = s.substr(i, j - i);
            i = j;
        } else if (isIdentStart(c)) {
            size_t j = i;
            while (j < s.size() && isIdentChar(s[j])) ++j;
            t.kind = Tok::Ident;
            t.len = static_cast<int>(j - i);
            t.text = s.substr(i, j - i);
            i = j;
        } else {
            t.len = 1;
            switch (c) {
                case '(': t.kind = Tok::LParen; break;
                case ')': t.kind = Tok::RParen; break;
                case ',': t.kind = Tok::Comma; break;
                case '+': t.kind = Tok::Plus; break;
                case '-': t.kind = Tok::Minus; break;
                case '*': t.kind = Tok::Star; break;
                case '/': t.kind = Tok::Slash; break;
                case '%': t.kind = Tok::Percent; break;
                case '^': t.kind = Tok::Caret; break;
                case '<': case '>':
                    t.kind = c == '<' ? Tok::Lt : Tok::Gt;
                    if (i + 1 < s.size() && s[i + 1] == '=') {
                        t.kind = c == '<' ? Tok::Le : Tok::Ge;
                        t.len = 2;
                    }
                    break;
                case '=': case '!':
                    if (i + 1 >= s.size() || s[i + 1] != '=')
                        throw CompileError{makeDiag(t.pos, 1, ErrorId::SingleEqualsOrBang, {std::string(1, c)})};
                    t.kind = c == '=' ? Tok::Eq : Tok::Ne;
                    t.len = 2;
                    break;
                case '[': case ']': case '{': case '}':
                    throw CompileError{makeDiag(t.pos, 1, ErrorId::WrongBracketKind, {std::string(1, c)})};
                case '.':
                    throw CompileError{makeDiag(t.pos, 1, ErrorId::NumberNoLeadingDigit)};
                default: {
                    // Printable ASCII is shown as is, everything else (NUL, control, UTF-8 bytes) as a hex value.
                    char buf[8];
                    if (c >= 0x20 && c < 0x7f) std::snprintf(buf, sizeof buf, "%c", c);
                    else std::snprintf(buf, sizeof buf, "0x%02X", static_cast<unsigned>(static_cast<unsigned char>(c)));
                    throw CompileError{makeDiag(t.pos, 1, ErrorId::UnknownCharacter, {buf})};
                }
            }
            i += static_cast<size_t>(t.len);
        }
        out.push_back(t);
    }
    Token end;
    end.kind = Tok::End;
    end.pos = static_cast<int>(s.size());
    out.push_back(end);
    return out;
}

// ---------------------------------------------------------------- syntax tree

enum class NodeKind { Num, Var, Apply };

struct Node {
    NodeKind kind = NodeKind::Num;
    int pos = 0;
    int len = 1;
    float value = 0.0f;  // Num
    int input = 0;       // Var
    int call = 0;        // Apply of a random operator: number of the call, left to right
    Op op = Op::Copy;    // Apply
    int kids[3] = {-1, -1, -1};
    int numKids = 0;
};

struct FunctionInfo {
    const char* name;
    Op op;
    int arity;
    int version = 1;  // first language version that knows the name
};

constexpr FunctionInfo kFunctions[] = {
    {"sin", Op::Sin, 1},   {"cos", Op::Cos, 1},     {"tanh", Op::Tanh, 1}, {"exp", Op::Exp, 1},
    {"log", Op::Log, 1},   {"sqrt", Op::Sqrt, 1},   {"abs", Op::Abs, 1},   {"floor", Op::Floor, 1},
    {"pow", Op::Pow, 2},   {"min", Op::Min, 2},     {"max", Op::Max, 2},   {"mod", Op::Mod, 2},
    {"clamp", Op::Clamp, 3}, {"select", Op::Select, 3},
    {"sign", Op::Sign, 1},   {"ceil", Op::Ceil, 1},   {"round", Op::Round, 1}, {"frac", Op::Frac, 1},
    {"exp2", Op::Exp2, 1},   {"log2", Op::Log2, 1},   {"sin1", Op::Sin1, 1},   {"cos1", Op::Cos1, 1},
    {"tan", Op::Tan, 1},     {"arcsin", Op::Arcsin, 1}, {"arccos", Op::Arccos, 1}, {"arctan", Op::Arctan, 1},
    {"tri", Op::Tri, 1},     {"saw", Op::Saw, 1},     {"sqr", Op::Sqr, 2},     {"wrapdist", Op::Wrapdist, 2},
    {"smoothstep", Op::Smoothstep, 3}, {"gauss", Op::Gauss, 2},
    {"mtof", Op::Mtof, 1},   {"ftom", Op::Ftom, 1},   {"db", Op::Db, 1},
    // Operators with state (SPEC "Mit Zustand"): never constant-folded, at most kMaxStateful per formula.
    {"integ", Op::Integ, 1}, {"delay", Op::Delay, 2}, {"smooth", Op::Smooth, 2}, {"hold", Op::Hold, 2},
    {"noise", Op::Noise, 0, 2}, {"pink", Op::Pink, 0, 2}, {"randstep", Op::Randstep, 1, 2}, {"logistic", Op::Logistic, 2, 2},
    {"lorenz", Op::Lorenz, 1, 2}, {"phasor", Op::Phasor, 1, 2},
    {"blsaw", Op::BlSaw, 1, 2},  {"blsqr", Op::BlSqr, 2, 2},    {"bltri", Op::BlTri, 1, 2},
    // `ramp` was removed from the language (SPEC 1.0.1); the name stays unknown (SQN-P015 / SQN-P014).
};

const FunctionInfo* findFunction(std::string_view name) {
    for (const auto& f : kFunctions)
        if (name == f.name) return &f;
    return nullptr;
}

// Parses "k12" style names. Returns the number or 0 if the name does not match.
int indexedName(std::string_view name, char prefix, int maxIndex) {
    if (name.size() < 2 || name[0] != prefix) return 0;
    int v = 0;
    const auto [ptr, ec] = std::from_chars(name.data() + 1, name.data() + name.size(), v);
    if (ec != std::errc() || ptr != name.data() + name.size()) return 0;
    if (name[1] == '0') return 0;  // no leading zeros
    return (v >= 1 && v <= maxIndex) ? v : 0;
}

class Parser {
public:
    Parser(const std::vector<Token>& toks, const CompileOptions& opt, std::vector<Node>& nodes)
        : toks_(toks), opt_(opt), nodes_(nodes) {}

    int parse() {
        const int root = parseExpr();
        if (peek().kind != Tok::End) {
            const Token& t = peek();
            if (t.kind == Tok::Comma) fail(t, ErrorId::UnexpectedComma);
            if (t.kind == Tok::RParen) fail(t, ErrorId::UnexpectedClosingBracket);
            fail(t, ErrorId::ExpectedOperator);
        }
        return root;
    }

private:
    const Token& peek() const { return toks_[pos_]; }
    const Token& next() { return toks_[pos_++]; }

    [[noreturn]] void fail(const Token& t, ErrorId id, std::vector<std::string> args = {}) {
        throw CompileError{makeDiag(t.pos, t.len, id, std::move(args))};
    }

    struct NestGuard {
        Parser& p;
        explicit NestGuard(Parser& parser, const Token& at) : p(parser) {
            if (++p.nesting_ > kMaxDepth)
                p.fail(at, ErrorId::NestedTooDeep, {std::to_string(kMaxDepth)});
        }
        ~NestGuard() { --p.nesting_; }
    };

    int add(Node n) {
        if (static_cast<int>(nodes_.size()) >= kMaxNodes)
            throw CompileError{makeDiag(n.pos, n.len, ErrorId::FormulaTooManyParts, {std::to_string(kMaxNodes)})};
        nodes_.push_back(n);
        return static_cast<int>(nodes_.size()) - 1;
    }

    int apply(Op op, int pos, int len, std::initializer_list<int> kids) {
        Node n;
        n.kind = NodeKind::Apply;
        n.op = op;
        n.pos = pos;
        n.len = len;
        for (int k : kids) n.kids[n.numKids++] = k;
        return add(n);
    }

    // expr := additive (comparison additive)?    (one comparison, no chaining)
    int parseExpr() {
        const int left = parseAdditive();
        const Token& op = peek();
        const Op cmp = compareOp(op.kind);
        if (cmp == Op::Copy) return left;
        next();
        const int right = parseAdditive();
        if (compareOp(peek().kind) != Op::Copy)
            fail(peek(), ErrorId::ChainedComparison);
        return apply(cmp, op.pos, op.len, {left, right});
    }

    static Op compareOp(Tok k) {
        switch (k) {
            case Tok::Lt: return Op::Lt;
            case Tok::Le: return Op::Le;
            case Tok::Gt: return Op::Gt;
            case Tok::Ge: return Op::Ge;
            case Tok::Eq: return Op::Eq;
            case Tok::Ne: return Op::Ne;
            default: return Op::Copy;  // not a comparison
        }
    }

    // additive := term (('+' | '-') term)*
    int parseAdditive() {
        int left = parseTerm();
        while (peek().kind == Tok::Plus || peek().kind == Tok::Minus) {
            const Token& op = next();
            const int right = parseTerm();
            left = apply(op.kind == Tok::Plus ? Op::Add : Op::Sub, op.pos, 1, {left, right});
        }
        return left;
    }

    // term := unary (('*' | '/' | '%') unary)*
    int parseTerm() {
        int left = parseUnary();
        while (peek().kind == Tok::Star || peek().kind == Tok::Slash || peek().kind == Tok::Percent) {
            const Token& op = next();
            const int right = parseUnary();
            left = apply(op.kind == Tok::Star ? Op::Mul : (op.kind == Tok::Slash ? Op::Div : Op::Mod), op.pos, 1,
                         {left, right});
        }
        return left;
    }

    // unary := '-' unary | '+' unary | power      (so -x^2 = -(x^2))
    int parseUnary() {
        const Token& t = peek();
        if (t.kind == Tok::Minus || t.kind == Tok::Plus) {
            NestGuard g(*this, t);
            next();
            const int operand = parseUnary();
            return t.kind == Tok::Minus ? apply(Op::Neg, t.pos, 1, {operand}) : operand;
        }
        return parsePower();
    }

    // power := primary ('^' unary)?    (right associative: 2^3^2 = 2^(3^2))
    int parsePower() {
        const int base = parsePrimary();
        if (peek().kind == Tok::Caret) {
            const Token& op = next();
            NestGuard g(*this, op);
            const int exponent = parseUnary();
            return apply(Op::Pow, op.pos, 1, {base, exponent});
        }
        return base;
    }

    int parsePrimary() {
        const Token& t = next();
        switch (t.kind) {
            case Tok::Number: {
                Node n;
                n.kind = NodeKind::Num;
                n.value = t.number;
                n.pos = t.pos;
                n.len = t.len;
                return add(n);
            }
            case Tok::LParen: {
                NestGuard g(*this, t);
                const int inner = parseExpr();
                if (peek().kind != Tok::RParen) fail(peek(), ErrorId::MissingClosingBracket);
                next();
                return inner;
            }
            case Tok::Ident: return parseName(t);
            case Tok::End: fail(t, ErrorId::FormulaEndsTooEarly);
            case Tok::RParen: fail(t, ErrorId::UnexpectedClosingBracket);
            case Tok::Comma: fail(t, ErrorId::UnexpectedComma);
            default: fail(t, ErrorId::ExpectedValue);
        }
    }

    int parseName(const Token& t) {
        const std::string_view name = t.text;
        if (const FunctionInfo* f = findFunction(name); f && f->version <= opt_.languageVersion) {
            if (!opt_.audioRate && (f->op == Op::Noise || f->op == Op::Pink)) fail(t, ErrorId::FastRateOnly, {f->name, "randstep"});
            if (!opt_.audioRate && isBandLimited(f->op))  // the naive wave of the same shape
                fail(t, ErrorId::FastRateOnly, {f->name, f->op == Op::BlSaw ? "saw" : (f->op == Op::BlSqr ? "sqr" : "tri")});
            const int call = isRandom(f->op) ? numRandom_++ : 0;  // before the arguments: left to right in the text
            if (peek().kind != Tok::LParen) fail(t, ErrorId::FunctionNeedsBrackets, {f->name});
            NestGuard g(*this, t);
            next();
            int args[3];
            int count = 0;
            if (peek().kind != Tok::RParen) {
                for (;;) {
                    if (count == f->arity) fail(peek(), ErrorId::WrongArgumentCount, {f->name, std::to_string(f->arity)});
                    args[count++] = parseExpr();
                    if (peek().kind == Tok::Comma) {
                        next();
                        continue;
                    }
                    break;
                }
            }
            if (peek().kind != Tok::RParen) fail(peek(), ErrorId::MissingClosingBracket);
            next();
            if (count != f->arity) fail(t, ErrorId::WrongArgumentCount, {f->name, std::to_string(f->arity)});
            if (isStateful(f->op) && ++numStateful_ > kMaxStateful)
                fail(t, ErrorId::TooManyStateful, {std::to_string(kMaxStateful)});
            Node n;
            n.kind = NodeKind::Apply;
            n.op = f->op;
            n.call = call;
            n.pos = t.pos;
            n.len = t.len;
            for (int i = 0; i < count; ++i) n.kids[n.numKids++] = args[i];
            return add(n);
        }
        if (peek().kind == Tok::LParen) fail(t, ErrorId::UnknownFunction, {std::string(name)});

        Node n;
        n.pos = t.pos;
        n.len = t.len;
        if (name == "pi" || name == "tau" || name == "phi" || name == "e") {
            n.kind = NodeKind::Num;
            n.value = name == "pi" ? math::kPi : (name == "tau" ? math::kTau : (name == "phi" ? 1.61803398874989484820f : 2.71828182845904523536f));
            return add(n);
        }
        n.input = resolveInput(t);
        if (n.input < 0) {  // `x` without a source slot
            n.kind = NodeKind::Num;
            n.value = 0.0f;
        } else {
            n.kind = NodeKind::Var;
        }
        return add(n);
    }

    int resolveInput(const Token& t) {
        const std::string_view name = t.text;
        if (name == "t") return kInT;
        if (name == "t_off") return kInTOff;
        if (name == "gate") return kInGate;
        if (name == "beat") return kInBeat;
        if (name == "beat_frac") return kInBeatFrac;
        if (name == "bar") return kInBar;
        if (name == "modwheel") return kInModwheel;  // every role may read it (SPEC 1.1.1)
        if (name == "x") {
            if (!opt_.allowX) fail(t, ErrorId::InputNotAllowed, {"x", "Shaper"});
            // The signal that enters a Shaper is the output of the nearest Osc or Shaper slot below it.
            // With no audio-rate slot below, x is 0 (SPEC 1.0.1).
            if (opt_.xSource < 0) return -1;
            return kInSlot0 + opt_.xSource;
        }
        if (name == "ph") {
            if (!opt_.allowPhase) fail(t, ErrorId::InputNotAllowed, {"ph", "Osc"});
            return kInPhase;
        }
        if (name == "note") return kInNote;
        if (name == "vel") return kInVel;
        if (name == "freq") {
            if (opt_.noteIndex) fail(t, ErrorId::NoteIndexInput, {"freq"});
            return kInFreq;
        }
        if (name == "sr") return kInSampleRate;
        if (name == "xy_x") return kInXyX;
        if (name == "xy_y") return kInXyY;
        if (name == "xy" || (name.size() == 6 && name.substr(0, 5) == "morph" && name[5] >= '1' && name[5] <= '4')) {
            if (opt_.noteIndex) fail(t, ErrorId::NoteIndexInput, {std::string(name)});  // runs before everything, like s1..s8
            const bool pad = name == "xy";
            const int lage = pad ? opt_.xyLage : opt_.morphLage[static_cast<size_t>(name[5] - '1')];
            if (lage < 0 || lage >= opt_.slotIndex) fail(t, ErrorId::NodeNotReadable, {std::string(name)});
            return pad ? kInXy : kInMorph0 + (name[5] - '1');
        }
        if (int k = indexedName(name, 'k', kNumKnobs)) return kInKnob0 + k - 1;
        if (int m = indexedName(name, 'm', kNumMacros)) return kInMacro0 + m - 1;
        if (int s = indexedName(name, 's', kNumSlots)) {
            if (opt_.noteIndex) fail(t, ErrorId::NoteIndexInput, {std::string(name)});
            if (s - 1 >= opt_.slotIndex)
                fail(t, ErrorId::SlotReadsForward, {std::to_string(opt_.slotIndex + 1), std::to_string(s)});
            return kInSlot0 + s - 1;
        }
        fail(t, ErrorId::UnknownName, {std::string(name)});
    }


    const std::vector<Token>& toks_;
    const CompileOptions& opt_;
    std::vector<Node>& nodes_;
    size_t pos_ = 0;
    int nesting_ = 0;
    int numStateful_ = 0;
    int numRandom_ = 0;
};

// ---------------------------------------------------------------- checks and folding

int treeDepth(const std::vector<Node>& nodes, int i) {
    const Node& n = nodes[uz(i)];
    int d = 0;
    for (int k = 0; k < n.numKids; ++k) {
        const int kd = treeDepth(nodes, n.kids[k]);
        d = kd > d ? kd : d;
    }
    return d + 1;
}

int countReachable(const std::vector<Node>& nodes, int i) {
    const Node& n = nodes[uz(i)];
    int c = 1;
    for (int k = 0; k < n.numKids; ++k) c += countReachable(nodes, n.kids[k]);
    return c;
}

// Folds constant parts with the deterministic own math, so the result does
// not depend on the platform. Also simplifies x^0 and x^1.
void fold(std::vector<Node>& nodes, int i) {
    Node& n = nodes[uz(i)];
    if (n.kind != NodeKind::Apply) return;
    bool allConst = true;
    for (int k = 0; k < n.numKids; ++k) {
        fold(nodes, n.kids[k]);
        allConst = allConst && nodes[uz(n.kids[k])].kind == NodeKind::Num;
    }
    Node& m = nodes[uz(i)];  // vector does not grow during folding
    // A stateful operator has memory: integ(1) is not a constant, so it is never folded. mtof and ftom depend on the
    // A4 setting at runtime, so they are never folded either.
    if (allConst && !isStateful(m.op) && m.op != Op::Mtof && m.op != Op::Ftom) {
        const float a = nodes[uz(m.kids[0])].value;
        const float b = m.numKids > 1 ? nodes[uz(m.kids[1])].value : 0.0f;
        const float c = m.numKids > 2 ? nodes[uz(m.kids[2])].value : 0.0f;
        const float v = Ops<SqnMath>::apply(m.op, a, b, c);
        m.kind = NodeKind::Num;
        m.value = std::isfinite(v) ? v : 0.0f;
        m.numKids = 0;
        return;
    }
    if (m.op == Op::Pow && nodes[uz(m.kids[1])].kind == NodeKind::Num) {
        const float e = nodes[uz(m.kids[1])].value;
        if (e == 0.0f) {
            m.kind = NodeKind::Num;
            m.value = 1.0f;
            m.numKids = 0;
        } else if (e == 1.0f) {
            const Node base = nodes[uz(m.kids[0])];
            nodes[uz(i)] = base;
        }
    }
}

// ---------------------------------------------------------------- code generation

class CodeGen {
public:
    CodeGen(const std::vector<Node>& nodes, Program& p, bool adaa) : nodes_(nodes), p_(p), adaa_(adaa) {}

    void run(int root) {
        collect(root);
        if (p_.firstTemp() + 1 > kMaxOperands)
            throw CompileError{makeDiag(0, 1, ErrorId::TooManyValues)};
        int r = emit(root);
        if (!isTemp(r)) {  // plain input or constant: copy into a temporary
            const int d = alloc(0);
            push(Op::Copy, d, r, 0, 0);
            r = d;
        }
        p_.result = static_cast<uint8_t>(r);
        p_.numTemps = maxTemps_;
        p_.constBlocks.assign(p_.constants.size() * kMaxBlock, 0.0f);
        for (size_t j = 0; j < p_.constants.size(); ++j)
            for (int i = 0; i < kMaxBlock; ++i) p_.constBlocks[j * kMaxBlock + uz(i)] = p_.constants[j];
    }

private:
    static bool isSmallPower(const Node& exponent) {
        return exponent.kind == NodeKind::Num &&
               (exponent.value == 2.0f || exponent.value == 3.0f || exponent.value == 4.0f);
    }

    void collect(int i) {
        const Node& n = nodes_[uz(i)];
        if (n.kind == NodeKind::Num) {
            constOperandIndex(n.value, true);
        } else if (n.kind == NodeKind::Var) {
            addInput(n.input);
        } else if (n.numKids > 0) {
            const bool smallPow = n.op == Op::Pow && isSmallPower(nodes_[uz(n.kids[1])]);
            collect(n.kids[0]);
            for (int k = 1; k < n.numKids; ++k)
                if (!(smallPow && k == 1)) collect(n.kids[k]);
        }
        // The band-limited waves read `freq` besides their arguments (frequency of the first sample).
        if (n.kind == NodeKind::Apply && isBandLimited(n.op)) addInput(kInFreq);
    }

    void addInput(int input) {
        for (uint8_t id : p_.inputIds)
            if (id == input) return;
        p_.inputIds.push_back(static_cast<uint8_t>(input));
    }

    int constOperandIndex(float v, bool create) {
        const uint32_t bits = std::bit_cast<uint32_t>(v);
        for (size_t j = 0; j < p_.constants.size(); ++j)
            if (std::bit_cast<uint32_t>(p_.constants[j]) == bits) return p_.firstConst() + static_cast<int>(j);
        if (!create) return -1;
        p_.constants.push_back(v);
        return p_.firstConst() + static_cast<int>(p_.constants.size()) - 1;
    }

    int inputOperandIndex(int input) const {
        for (size_t j = 0; j < p_.inputIds.size(); ++j)
            if (p_.inputIds[j] == input) return static_cast<int>(j);
        return 0;  // unreachable: collect() added every input
    }

    bool isTemp(int operand) const { return operand >= p_.firstTemp(); }

    // Does the value change from sample to sample? Constants and uniform inputs never do,
    // and neither does anything computed only from them (no ADAA needed there).
    bool varying(int operand) const {
        if (isTemp(operand)) return tempVarying_[operand - p_.firstTemp()];
        return operand < p_.firstConst() && isVarying(p_.inputIds[uz(operand)]);
    }
    void setVarying(int temp, bool v) { tempVarying_[temp - p_.firstTemp()] = v; }

    int alloc(int pos) {
        int t;
        if (!free_.empty()) {
            t = free_.back();
            free_.pop_back();
        } else {
            t = maxTemps_++;
            if (maxTemps_ > kMaxTemps || p_.firstTemp() + maxTemps_ > kMaxOperands)
                throw CompileError{makeDiag(pos, 1, ErrorId::TooManyIntermediateValues)};
        }
        return p_.firstTemp() + t;
    }

    void release(int operand) {
        if (isTemp(operand)) free_.push_back(operand - p_.firstTemp());
    }

    void push(Op op, int d, int a, int b, int c) {
        p_.code.push_back(Instr{op, static_cast<uint8_t>(d), static_cast<uint8_t>(a), static_cast<uint8_t>(b),
                                static_cast<uint8_t>(c)});
    }

    int emit(int i) {
        const Node& n = nodes_[uz(i)];
        if (n.kind == NodeKind::Num) return constOperandIndex(n.value, false);
        if (n.kind == NodeKind::Var) return inputOperandIndex(n.input);

        if (n.op == Op::Pow && isSmallPower(nodes_[uz(n.kids[1])])) {
            const int e = static_cast<int>(nodes_[uz(n.kids[1])].value);
            const int x = emit(n.kids[0]);
            const bool vx = varying(x);
            if (e == 2) {
                release(x);
                const int d = alloc(n.pos);
                setVarying(d, vx);
                push(Op::Mul, d, x, x, 0);
                return d;
            }
            const int sq = alloc(n.pos);
            setVarying(sq, vx);
            push(Op::Mul, sq, x, x, 0);
            if (e == 3) {
                const int d = alloc(n.pos);
                setVarying(d, vx);
                push(Op::Mul, d, sq, x, 0);
                release(x);
                release(sq);
                return d;
            }
            release(x);
            release(sq);
            const int d = alloc(n.pos);
            setVarying(d, vx);
            push(Op::Mul, d, sq, sq, 0);
            return d;
        }

        int ops[3] = {0, 0, 0};
        bool vary = false;
        for (int k = 0; k < n.numKids; ++k) {
            ops[k] = emit(n.kids[k]);
            vary = vary || varying(ops[k]);
        }
        const bool argVaries = varying(ops[0]);
        if (isStateful(n.op)) {
            vary = true;  // the output changes over time even for constant arguments
            p_.stateful.push_back(n.op);
            p_.randomCall.push_back(static_cast<uint8_t>(n.call));
        }
        if (isBandLimited(n.op)) ops[n.numKids] = inputOperandIndex(kInFreq);
        for (int k = 0; k < n.numKids; ++k) release(ops[k]);
        const int d = alloc(n.pos);
        setVarying(d, vary);
        Op op = n.op;
        // shortcut: ADAA instructions beyond kMaxAdaa silently stay plain; raise the limit when a real formula needs more.
        if (adaa_ && argVaries && (op == Op::Tanh || op == Op::Clamp) && p_.numAdaa < kMaxAdaa) {
            op = op == Op::Tanh ? Op::TanhAdaa : Op::ClampAdaa;
            ++p_.numAdaa;
        }
        push(op, d, ops[0], ops[1], ops[2]);
        return d;
    }

    const std::vector<Node>& nodes_;
    Program& p_;
    bool adaa_;
    std::vector<int> free_;
    bool tempVarying_[kMaxTemps] = {};
    int maxTemps_ = 0;
};

}  // namespace

bool usesLanguage2(std::string_view s) {
    size_t i = 0;
    while (i < s.size()) {
        if (!isIdentStart(s[i])) {
            // A number swallows its letters ("2e5"), so a name never starts inside one.
            if (isDigit(s[i])) while (i < s.size() && (isIdentChar(s[i]) || s[i] == '.')) ++i;
            else ++i;
            continue;
        }
        size_t j = i;
        while (j < s.size() && isIdentChar(s[j])) ++j;
        const FunctionInfo* f = findFunction(s.substr(i, j - i));
        while (j < s.size() && (s[j] == ' ' || s[j] == '\t' || s[j] == '\n' || s[j] == '\r')) ++j;
        if (f && f->version > 1 && j < s.size() && s[j] == '(') return true;
        i = j;
    }
    return false;
}

int functionCount() { return static_cast<int>(sizeof(kFunctions) / sizeof(kFunctions[0])); }
FunctionSig functionAt(int index) { return {kFunctions[index].name, kFunctions[index].arity}; }

CompileResult compileFormula(std::string_view source, const CompileOptions& options) {
    CompileResult result;
    try {
        if (static_cast<int>(source.size()) > kMaxSourceLength)
            throw CompileError{makeDiag(kMaxSourceLength, 1, ErrorId::SourceTooLong, {std::to_string(kMaxSourceLength)})};
        const std::vector<Token> toks = lex(source);
        if (toks.size() == 1) throw CompileError{makeDiag(0, 1, ErrorId::FormulaEmpty)};
        std::vector<Node> nodes;
        nodes.reserve(64);
        Parser parser(toks, options, nodes);
        const int root = parser.parse();
        result.program.slow = !options.audioRate;
        result.nodeCount = countReachable(nodes, root);
        result.depth = treeDepth(nodes, root);
        if (result.depth > kMaxDepth)
            throw CompileError{makeDiag(0, static_cast<int>(source.size()), ErrorId::NestedTooDeep, {std::to_string(kMaxDepth)})};
        fold(nodes, root);
        CodeGen gen(nodes, result.program, options.adaa);
        gen.run(root);
        // Built here, on the thread that compiles, so the audio thread only ever reads them.
        if (std::any_of(result.program.stateful.begin(), result.program.stateful.end(), isBandLimited))
            result.program.waves = &waves::tables();
        result.ok = true;
    } catch (const CompileError& e) {
        result.ok = false;
        result.program = Program{};
        result.errors.push_back(e.diag);
    }
    return result;
}

// ---------------------------------------------------------------- debugging helpers

const char* opName(Op op) {
    switch (op) {
        case Op::Copy: return "copy";
        case Op::Neg: return "neg";
        case Op::Add: return "add";
        case Op::Sub: return "sub";
        case Op::Mul: return "mul";
        case Op::Div: return "div";
        case Op::Pow: return "pow";
        case Op::Mod: return "mod";
        case Op::Lt: return "lt";
        case Op::Le: return "le";
        case Op::Gt: return "gt";
        case Op::Ge: return "ge";
        case Op::Eq: return "eq";
        case Op::Ne: return "ne";
        case Op::Min: return "min";
        case Op::Max: return "max";
        case Op::Clamp: return "clamp";
        case Op::Select: return "select";
        case Op::Sin: return "sin";
        case Op::Cos: return "cos";
        case Op::Tanh: return "tanh";
        case Op::Exp: return "exp";
        case Op::Log: return "log";
        case Op::Sqrt: return "sqrt";
        case Op::Abs: return "abs";
        case Op::Floor: return "floor";
        case Op::Sign: return "sign";
        case Op::Ceil: return "ceil";
        case Op::Round: return "round";
        case Op::Frac: return "frac";
        case Op::Exp2: return "exp2";
        case Op::Log2: return "log2";
        case Op::Sin1: return "sin1";
        case Op::Cos1: return "cos1";
        case Op::Tan: return "tan";
        case Op::Arcsin: return "arcsin";
        case Op::Arccos: return "arccos";
        case Op::Arctan: return "arctan";
        case Op::Tri: return "tri";
        case Op::Saw: return "saw";
        case Op::Sqr: return "sqr";
        case Op::Wrapdist: return "wrapdist";
        case Op::Smoothstep: return "smoothstep";
        case Op::Gauss: return "gauss";
        case Op::Mtof: return "mtof";
        case Op::Ftom: return "ftom";
        case Op::Db: return "db";
        case Op::TanhAdaa: return "tanh_adaa";
        case Op::ClampAdaa: return "clamp_adaa";
        case Op::Integ: return "integ";
        case Op::Delay: return "delay";
        case Op::Smooth: return "smooth";
        case Op::Hold: return "hold";
        case Op::Noise: return "noise";
        case Op::Pink: return "pink";
        case Op::Randstep: return "randstep";
        case Op::Logistic: return "logistic";
        case Op::Lorenz: return "lorenz";
        case Op::Phasor: return "phasor";
        case Op::BlSaw: return "blsaw";
        case Op::BlSqr: return "blsqr";
        case Op::BlTri: return "bltri";
    }
    return "?";
}

int opArity(Op op) {
    switch (op) {
        case Op::Clamp: case Op::Select: case Op::ClampAdaa: case Op::Smoothstep: case Op::BlSqr: return 3;
        case Op::Add: case Op::Sub: case Op::Mul: case Op::Div: case Op::Pow: case Op::Mod: case Op::Lt:
        case Op::Le: case Op::Gt: case Op::Ge: case Op::Eq: case Op::Ne: case Op::Min: case Op::Max:
        case Op::Sqr: case Op::Wrapdist: case Op::Gauss: case Op::Delay: case Op::Smooth: case Op::Hold: case Op::Logistic: case Op::BlSaw: case Op::BlTri: return 2;
        case Op::Noise: case Op::Pink: return 0;
        default: return 1;
    }
}

std::string disassemble(const Program& p) {
    auto name = [&](int o) {
        if (o < p.firstConst()) return "in" + std::to_string(p.inputIds[uz(o)]);
        if (o < p.firstTemp()) return std::to_string(p.constants[uz(o - p.firstConst())]);
        return "r" + std::to_string(o - p.firstTemp());
    };
    std::string s;
    for (const Instr& in : p.code) {
        s += name(in.dst) + " = " + opName(in.op) + (opArity(in.op) >= 1 ? " " + name(in.a) : std::string());
        if (opArity(in.op) >= 2) s += ", " + name(in.b);
        if (opArity(in.op) >= 3) s += ", " + name(in.c);
        s += "\n";
    }
    s += "result " + name(p.result) + "\n";
    return s;
}

}  // namespace sqn
