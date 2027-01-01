#pragma once
// Build-time compiler for .flow command sequences. Only compiled programs enter the game.
#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <unordered_map>

#include "sequence/program.hpp"

namespace sequence {
class Compiler {
    struct Token {
        std::string s;
        uint32_t    line;
        char        kind;
    };

    std::vector<Token> tokens;
    size_t             pos = 0;
    Program            p;
    using Index = uint32_t;

    struct Scope {
        std::string name;
        Index       slot, depth;
    };

    std::vector<Scope> locals;

    struct Loop {
        std::vector<Index> exits, steps;
    };

    std::vector<Loop> loops;
    Index             depth = 0, slots = 0;

    void lex(const std::string &src) {
        uint32_t line = 1;
        for (size_t i = 0; i < src.size();) {
            char c = src[i];
            if (isspace((unsigned char) c)) {
                line += c == '\n';
                ++i;
                continue;
            }
            size_t b = i++;
            if (c == '/' && src[i] == '/') {
                while (i < src.size() && src[i] != '\n') {
                    ++i;
                }
                continue;
            }
            if (c == '/' && src[i] == '*') {
                auto end = src.find("*/", i + 1);
                if (end == src.npos) {
                    throw std::runtime_error("open comment on line " + std::to_string(line));
                }
                while (i < end + 2) {
                    line += src[i++] == '\n';
                }
                continue;
            }
            char kind = 'p';
            if (isalpha((unsigned char) c) || c == '_') {
                while (isalnum((unsigned char) src[i]) || src[i] == '_') {
                    ++i;
                }
                kind = 'i';
            } else if (isdigit((unsigned char) c) || (c == '.' && isdigit((unsigned char) src[i]))) {
                char *end = nullptr;
                std::strtod(src.c_str() + b, &end);
                i = end - src.c_str();
                kind = 'n';
            } else if (c == '"' || c == '\'' || c == '\x60') {
                std::string s;
                while (i < src.size() && src[i] != c) {
                    char a = src[i++];
                    if (a == '\\') {
                        if (i >= src.size()) {
                            throw std::runtime_error("bad escape");
                        }
                        a = src[i++];
                        if (a == 'n') {
                            a = '\n';
                        } else if (a == 'r') {
                            a = '\r';
                        } else if (a == 't') {
                            a = '\t';
                        } else if (a == 'x') {
                            auto hex = src.substr(i, 2);
                            if (hex.size() != 2) {
                                throw std::runtime_error("hex escape");
                            }
                            a = char(std::stoi(hex, nullptr, 16));
                            i += 2;
                        } else if (isdigit((unsigned char) a)) {
                            int d = a - '0';
                            for (int j = 0; j < 2 && isdigit((unsigned char) src[i]); j++) {
                                d = d * 10 + src[i++] - '0';
                            }
                            a = char(d);
                        } else if (a != '\\' && a != '"' && a != '\'') {
                            throw std::runtime_error("unknown escape at " + std::to_string(line));
                        }
                    }
                    s += a;
                }
                if (i == src.size()) {
                    throw std::runtime_error("open string");
                }
                ++i;
                tokens.push_back({s, line, 's'});
                continue;
            } else {
                for (auto op : {"...", "..=", "..", "&&", "||", "==", "!=", ">=", "<=", "+=", "-=", "*=", "/=", "%=", "@one"}) {
                    auto n = std::char_traits<char>::length(op);
                    if (src.compare(b, n, op) == 0) {
                        i = b + n;
                        break;
                    }
                }
            }
            tokens.push_back({src.substr(b, i - b), line, kind});
        }
        tokens.push_back({"<eof>", line, 'e'});
    }

    const Token &tok() const { return tokens.at(pos); }

    std::string_view peek() const { return tok().kind == 's' ? "<text>" : std::string_view(tok().s); }

    bool take(std::string_view s) {
        if (peek() != s) {
            return false;
        }
        ++pos;
        return true;
    }

    [[noreturn]] void fail(std::string s) { throw std::runtime_error(std::to_string(tok().line) + " expected " + s + " near " + tok().s); }

    void need(std::string_view s) {
        if (!take(s)) {
            fail(std::string(s));
        }
    }

    std::string name() {
        if (tok().kind != 'i') {
            fail("identifier");
        }
        return tokens[pos++].s;
    }

    std::unordered_map<std::string, Index> ids;

    Index key(const std::string &s) {
        auto [it, added] = ids.try_emplace(s, Index(p.names.size()));
        if (added) {
            p.names.push_back(s);
        }
        return it->second;
    }

    Index pc() { return Index(p.code.size()); }

    Index emit(Op op, Index a = 0, Index b = 0) {
        p.code.push_back({op, a, b, tok().line});
        return pc() - 1;
    }

    void patch(Index i) { p.code[i].a = pc(); }

    void number(double n) {
        emit(Op::number, Index(p.numbers.size()));
        p.numbers.push_back(n);
    }

    void text(const std::string &s) { emit(Op::text, key(s)); }

    Index local(std::string s) {
        locals.push_back({s, slots, depth});
        return slots++;
    }

    void read(const std::string &s) {
        for (auto it = locals.rbegin(); it != locals.rend(); ++it) {
            if (it->name == s) {
                emit(Op::slot, it->slot, depth - it->depth);
                return;
            }
        }
        emit(Op::global, key(s));
    }

    void lvalue() {
        auto &op = p.code.back().op;
        if (op == Op::slot) {
            op = Op::address;
        } else if (op == Op::field) {
            op = Op::member;
        } else if (op == Op::global) {
            op = Op::reference;
        } else {
            fail("assignable target");
        }
    }

    void function() {
        auto f = emit(Op::closure);
        auto prior = slots;
        slots = 0;
        ++depth;
        auto base = locals.size();
        need("(");
        Index i = 0;
        if (!take(")")) {
            do {
                if (take("...")) {
                    emit(Op::rest, i);
                    break;
                }
                auto id = name();
                emit(Op::parameter, local(id), i++);
            } while (take(","));
            need(")");
        }
        need("{");
        block();
        need("}");
        emit(Op::mark);
        emit(Op::finish);
        p.code[f].b = slots;
        patch(f);
        locals.resize(base);
        --depth;
        slots = prior;
    }

    void conditional(bool val) {
        std::vector<Index> ends;
        do {
            expr();
            need(val ? "?" : "{");
            auto j = emit(Op::branch);
            if (val) {
                expr();
            } else {
                block();
            }
            ends.push_back(emit(Op::jump));
            patch(j);
            if (!val) need("}");
        } while (!val && take("elif"));
        if (val) {
            need(":");
            expr();
        } else if (take("else")) {
            need("{");
            block();
            need("}");
        }
        for (auto e : ends) {
            patch(e);
        }
    }

    bool atom() {
        bool expandable = false;
        if (take("null")) {
            emit(Op::nil);
        } else if (take("true")) {
            emit(Op::yes);
        } else if (take("false")) {
            emit(Op::no);
        } else if (take("...")) {
            emit(Op::rest, 0, 1);
        } else if (take("fn")) {
            function();
        } else if (take("pick_if")) {
            conditional(true);
        } else if (take("(")) {
            expr();
            need(")");
        } else if (take("{")) {
            emit(Op::table);
            Index i = 1;
            while (!take("}")) {
                emit(Op::duplicate);
                if (take("[")) {
                    expr();
                    need("]");
                    need("=");
                } else if (tok().kind == 'i' && tokens.at(pos + 1).s == "=") {
                    text(name());
                    need("=");
                } else if (take("...")) {
                    emit(Op::append, i);
                    take(",");
                    need("}");
                    break;
                } else {
                    number(i++);
                }
                emit(Op::member);
                emit(Op::mark);
                expr();
                emit(Op::write, 1);
                if (!take(",") && !take(";")) {
                    need("}");
                    break;
                }
            }
        } else if (tok().kind == 'n') {
            number(std::stod(tokens[pos++].s));
        } else if (tok().kind == 's') {
            text(tokens[pos++].s);
        } else {
            auto id = name();
            read(id == "import" ? "require" : id);
        }
        while (true) {
            if (take(".")) {
                expandable = false;
                text(name());
                emit(Op::field);
            } else if (take("[")) {
                expandable = false;
                expr();
                need("]");
                emit(Op::field);
            } else if (take("(")) {
                emit(Op::mark);
                if (!take(")")) {
                    list();
                    need(")");
                }
                emit(Op::invoke);
                expandable = true;
            } else if (take("@one")) {
                // A final call normally expands into all its return values.
                expandable = false;
            } else {
                break;
            }
        }
        return expandable;
    }

    int precedence(std::string_view s) {
        if (s == "||") {
            return 1;
        }
        if (s == "&&") {
            return 2;
        }
        if (s == "==" || s == "!=" || s == "<" || s == "<=" || s == ">" || s == ">=") {
            return 3;
        }
        if (s == "..") {
            return 4;
        }
        if (s == "+" || s == "-") {
            return 5;
        }
        if (s == "*" || s == "/" || s == "div" || s == "%") {
            return 6;
        }
        if (s == "^") {
            return 8;
        }
        return 0;
    }

    bool expr(int min = 1) {
        bool expandable = false;
        if (peek() == "!" || peek() == "-" || peek() == "#") {
            auto op = tokens[pos++].s;
            expr(7);
            emit(Op::unary, key(op == "!" ? "not" : op));
        } else {
            expandable = atom();
        }
        while (precedence(peek()) >= min) {
            expandable = false;
            auto op = tokens[pos++].s;
            int  rank = precedence(op);
            if (rank <= 2) {
                auto j = emit(rank == 1 ? Op::either : Op::both);
                expr(rank + 1);
                patch(j);
            } else {
                expr(rank + (rank != 4 && rank != 8));
                // Keep the SEQ 1 operator identifiers stable across compiler versions.
                emit(Op::binary, key(op == "!=" ? "~=" : op == "div" ? "//" : op));
            }
        }
        return expandable;
    }

    void list() {
        // Only a direct final call expands into multiple return values. Parentheses,
        // casts, logical operators and conditional branches consume one result.
        do {
            bool expand = expr();
            if (peek() != "," && expand) {
                p.code.back().a = 1;
            }
        } while (take(","));
    }

    bool end() { return peek() == "<eof>" || peek() == "}"; }

    void loop() {
        auto base = locals.size();
        loops.emplace_back();
        auto start = pc();
        if (take("repeat")) {
            need("{");
            while (!end()) {
                statement();
            }
            need("}");
            need("until");
            for (auto j : loops.back().steps) {
                patch(j);
            }
            expr();
            emit(Op::branch, start);
        } else {
            bool  range = take("for");
            Index var = 0;
            if (range) {
                auto n = name();
                var = slots;
                slots += 3;
                if (take("=")) {
                    expr();
                    need(",");
                    expr();
                    if (take(",")) {
                        expr();
                    } else {
                        number(1);
                    }
                    locals.push_back({n, var, depth});
                    emit(Op::range, var);
                } else {
                    need(",");
                    auto value = name();
                    need("in");
                    expr();
                    locals.push_back({n, var, depth});
                    locals.push_back({value, var + 1, depth});
                    emit(Op::iterate, var);
                }
                start = pc();
                emit(Op::next, var);
            } else {
                need("while");
                start = pc();
                expr();
            }
            loops.back().exits.push_back(emit(Op::branch));
            need("{");
            block();
            need("}");
            for (auto j : loops.back().steps) {
                p.code[j].a = start;
            }
            emit(Op::jump, start);
        }
        for (auto j : loops.back().exits) {
            patch(j);
        }
        loops.pop_back();
        locals.resize(base);
    }

    void statement() {
        if (peek() == "local" || peek() == "function" || peek() == "end") {
            fail("a Flow statement");
        }
        if (take(";")) {
            return;
        }
        if (take("if")) {
            conditional(false);
            return;
        }
        if (take("scope")) {
            need("{");
            block();
            need("}");
            return;
        }
        if (peek() == "while" || peek() == "for" || peek() == "repeat") {
            loop();
            return;
        }
        if (peek() == "break" || peek() == "continue") {
            if (loops.empty()) {
                fail("loop");
            }
            (take("break") ? loops.back().exits : (need("continue"), loops.back().steps)).push_back(emit(Op::jump));
            return;
        }
        if (take("return")) {
            emit(Op::mark);
            if (!end() && peek() != ";") {
                list();
            }
            emit(Op::finish);
            return;
        }
        auto decl = take("let");
        if (take("fn")) {
            auto n = name();
            if (decl) {
                local(n);
            }
            read(n);
            while (take(".")) {
                text(name());
                emit(Op::field);
            }
            lvalue();
            emit(Op::mark);
            function();
            emit(Op::write, 1);
            return;
        }
        if (decl) {
            std::vector<Scope> pending;
            do {
                auto n = name();
                pending.push_back({n, slots, depth});
                emit(Op::address, slots++);
            } while (take(","));
            emit(Op::mark);
            if (take("=")) {
                list();
            }
            emit(Op::write, Index(pending.size()));
            locals.insert(locals.end(), pending.begin(), pending.end());
            return;
        }
        atom();
        if (p.code.back().op == Op::invoke) {
            emit(Op::drop);
            return;
        }
        lvalue();
        Index count = 1;
        while (take(",")) {
            atom();
            lvalue();
            ++count;
        }
        emit(Op::mark);
        if (take("=")) {
            list();
        } else {
            auto s = tok().s;
            if (s != "+=" && s != "-=" && s != "*=" && s != "/=" && s != "%=" && s != "..=") {
                fail("=");
            }
            s.pop_back();
            ++pos;
            emit(Op::duplicate, 1);
            expr();
            emit(Op::binary, key(s));
        }
        emit(Op::write, count);
    }

    void block() {
        auto base = locals.size();
        while (!end()) {
            statement();
        }
        locals.resize(base);
    }

public:
    static std::shared_ptr<Program> compile(std::string source) {
        Compiler r;
        if (source.starts_with("\xef\xbb\xbf")) {
            source.erase(0, 3);
        }
        r.lex(source);
        r.emit(Op::closure);
        r.block();
        r.need("<eof>");
        --r.pos;
        r.emit(Op::mark);
        r.emit(Op::finish);
        r.p.code.front().b = r.slots;
        return std::make_shared<Program>(std::move(r.p));
    }
};
} // namespace sequence
