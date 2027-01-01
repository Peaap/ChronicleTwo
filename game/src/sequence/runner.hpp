#pragma once
#include <algorithm>
#include <bit>
#include <cctype>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <deque>
#include <functional>
#include <limits>
#include <map>
#include <unordered_map>
#include <utility>

#include "program.hpp"

namespace sequence {
struct Node;
enum class Kind {
    empty,
    number,
    boolean,
    text,
    object,
    handler,
    host,
    space,
    ref
};

struct Value {
    Kind        kind = Kind::empty;
    double      n = 0;
    Node       *ptr = nullptr;
    std::string s;
    Value() = default;

    Value(double x) : kind(Kind::number), n(x) {}

    Value(int x) : Value(double(x)) {}

    Value(bool x) : kind(Kind::boolean), n(x) {}

    Value(std::string x, Kind k = Kind::text) : kind(k), s(std::move(x)) {}

    Value(const char *x) : Value(std::string(x)) {}

    Value(Kind k, Node *v) : kind(k), ptr(v) {}

    bool empty() const { return kind == Kind::empty; }

    bool truth() const { return !empty() && (kind != Kind::boolean || n != 0); }

    bool operator==(const Value &) const = default;

    double number() const {
        if (kind != Kind::number) {
            throw std::runtime_error("expected number, got " + str());
        }
        return n;
    }

    std::string str() const {
        if (kind == Kind::boolean) {
            return n ? "true" : "false";
        }
        if (kind == Kind::number) {
            char buf[64];
            auto r = std::to_chars(buf, buf + 64, n);
            return std::string(buf, r.ptr);
        }
        if (empty()) {
            return "nil";
        }
        return s;
    }

    std::string key() const {
        if (kind == Kind::text) {
            return "." + s;
        }
        if (kind != Kind::number || !std::isfinite(n)) {
            throw std::runtime_error("invalid key");
        }
        return n == 0 ? "0" : str();
    }

    Node &object() const;
};

using Values = std::vector<Value>;
using Host = std::unordered_map<std::string, std::function<int(Values *)>>;
using Loader = std::function<std::shared_ptr<Program>(const std::string &)>;

// Numeric array slots must enumerate 1, 2, ... 10 rather than lexicographically.
// String fields have a leading dot and live after the array part.
struct FieldOrder {
    bool operator()(const std::string &a, const std::string &b) const {
        const bool left = a.starts_with("."), right = b.starts_with(".");
        if (left != right) {
            return !left;
        }
        if (!left && a.size() != b.size()) {
            return a.size() < b.size();
        }
        return a < b;
    }
};

struct Node {
    bool                                     marked = false;
    Node                                    *parent = nullptr;
    Value                                    meta;
    Values                                   slots;
    std::map<std::string, Value, FieldOrder> fields;
    std::shared_ptr<Program>                 program;
    size_t                                   entry = 0;

    Value get(const Value &key) const {
        auto i = fields.find(key.key());
        return i == fields.end() ? Value{} : i->second;
    }

    void set(const Value &key, const Value &v) {
        auto k = key.key();
        if (v.empty()) {
            fields.erase(k);
        } else {
            fields[k] = v;
        }
    }

    int length() const {
        int i = 0;
        while (fields.contains(std::to_string(i + 1))) {
            ++i;
        }
        return i;
    }
};

inline Node &Value::object() const {
    if (kind != Kind::object || !ptr) {
        throw std::runtime_error("expected table, got " + str());
    }
    return *ptr;
}

inline Value binary(const std::string &op, const Value &x, const Value &y) {
    if (op == "==") {
        return x == y;
    }
    if (op == "~=") {
        return !(x == y);
    }
    if (op == "..") {
        if (x.s.size() + y.s.size() > 1048576) {
            throw std::runtime_error("string limit");
        }
        return x.str() + y.str();
    }
    auto a = x.number(), b = y.number();
    if (op == "+") {
        return a + b;
    }
    if (op == "-") {
        return a - b;
    }
    if (op == "*") {
        return a * b;
    }
    if (op == "/") {
        return a / b;
    }
    if (op == "%") {
        return a - std::floor(a / b) * b;
    }
    if (op == "//") {
        return std::floor(a / b);
    }
    if (op == "^") {
        return std::pow(a, b);
    }
    if (op == "<") {
        return a < b;
    }
    if (op == ">") {
        return a > b;
    }
    if (op == "<=") {
        return a <= b;
    }
    if (op == ">=") {
        return a >= b;
    }
    throw std::runtime_error("unsupported operator " + op);
}

class Runner {
    struct Frame {
        Node               *scope;
        size_t              pc;
        Values              args, stack;
        std::vector<size_t> marks;
        size_t              rest = 0;
        bool                all = false, protect = false;
        std::string         library;

        Value pop() {
            if (stack.empty()) {
                throw std::runtime_error("empty sequence stack");
            }
            auto v = std::move(stack.back());
            stack.pop_back();
            return v;
        }

        Values list() {
            if (marks.empty() || marks.back() > stack.size()) {
                throw std::runtime_error("bad sequence boundary");
            }
            auto base = marks.back();
            marks.pop_back();
            Values out(std::make_move_iterator(stack.begin() + base), std::make_move_iterator(stack.end()));
            stack.resize(base);
            return out;
        }
    };

    // Instance-owned graph. A closure can capture its own table or frame. Collect cycles
    // only at instruction boundaries, never while the host holds an unrooted argument.
    std::vector<std::unique_ptr<Node>> nodes;
    std::deque<Frame>                  frames;
    std::map<std::string, Value>       libraries;
    Node                               globals;
    std::size_t                        threshold = 256;
    const Host                        &host;
    Loader                             load;
    int64_t                            left = 0;

    Node *node() { return nodes.emplace_back(std::make_unique<Node>()).get(); }

    Value table() { return Value(Kind::object, node()); }

    void collect() {
        std::vector<Node *> pending;
        auto                mark = [&](Node *p) {
            if (p && p != &globals && !p->marked) {
                p->marked = true;
                pending.push_back(p);
            }
        };
        auto scan = [&](const auto &fields) {
            for (auto &[k, v] : fields) {
                mark(v.ptr);
            }
        };
        mark(globals.meta.ptr);
        mark(exports.ptr);
        scan(globals.fields);
        scan(libraries);
        for (auto &f : frames) {
            mark(f.scope);
            for (auto &v : f.args) {
                mark(v.ptr);
            }
            for (auto &v : f.stack) {
                mark(v.ptr);
            }
        }
        while (!pending.empty()) {
            auto n = pending.back();
            pending.pop_back();
            mark(n->parent);
            mark(n->meta.ptr);
            for (auto &v : n->slots) {
                mark(v.ptr);
            }
            scan(n->fields);
        }
        std::erase_if(nodes, [](auto &p) { return !std::exchange(p->marked, false); });
        if (nodes.size() > 32768) {
            throw std::runtime_error("sequence object limit");
        }
        threshold = nodes.size() * 2 + 256;
    }

    Value global(const std::string &s) {
        auto v = globals.get(s);
        if (!v.empty()) {
            return v;
        }
        if (s == "_G") {
            return Value(Kind::object, &globals);
        }
        if (s == "require" || s == "print" || s == "error" || s == "pcall" || s == "setmetatable" || s == "getmetatable" ||
            s == "rawset" || s == "tonumber" || s == "tostring" || s == "assert" || s == "type") {
            return Value(s, Kind::host);
        }
        if (s == "math" || s == "table" || s == "vector" || s == "bit32" || s == "string" || s == "coroutine" || s == "cmath" ||
            s == "vmhost" || s == "event" || s == "monster" || s == "action" || s == "effect" || s == "event_arg") {
            return Value(s, Kind::space);
        }
        return {};
    }

    static int integer(double x) {
        if (!std::isfinite(x) || x < INT32_MIN || x > INT32_MAX) {
            throw std::runtime_error("integer range");
        }
        return int(x);
    }

    Values builtin(const std::string &s, Values a) {
        if (auto it = host.find(s); it != host.end()) {
            auto n = it->second(&a);
            if (n < 0 || size_t(n) > a.size()) {
                throw std::runtime_error("bad command result count");
            }
            a.erase(a.begin(), a.end() - n);
            return a;
        }
        auto arg = [&](size_t i) -> Value { return i < a.size() ? a[i] : Value{}; };
        auto x = arg(0), y = arg(1);
        if (s == "coroutine.yield") {
            suspended = true;
            field = x.s == "dc2-next-simulation-field";
            return {};
        }
        if (s == "error") {
            throw x;
        }
        if (s == "assert") {
            if (!x.truth()) {
                throw y;
            }
            return a;
        }
        if (s == "type") {
            static const char *types[] = {"nil", "number", "boolean", "string", "table", "function", "function", "table", "nil"};
            return {types[int(x.kind)]};
        }
        if (s == "tostring") {
            return {x.str()};
        }
        if (s == "tonumber") {
            if (x.kind == Kind::number) {
                return {x};
            }
            char  *end = nullptr;
            double n = std::strtod(x.s.c_str(), &end);
            if (end == x.s.c_str() || *end) {
                return {};
            }
            return {n};
        }
        if (s == "setmetatable") {
            x.object().meta = y;
            return {x};
        }
        if (s == "getmetatable") {
            return {x.kind == Kind::object ? x.object().meta : Value{}};
        }
        if (s == "rawset") {
            x.object().set(y, arg(2));
            return {x};
        }
        if (s == "table.create" || s == "table.pack") {
            auto t = table();
            int  n = s == "table.pack" ? int(a.size()) : integer(x.number());
            if (n < 0 || n > 65536) {
                throw std::runtime_error("table limit");
            }
            if (s == "table.pack") {
                t.object().set("n", n);
            }
            for (int i = 0; i < n; ++i) {
                t.object().set(i + 1, s == "table.pack" ? a[i] : y);
            }
            return {t};
        }
        if (s == "table.freeze") {
            return {x};
        }
        if (s == "table.insert") {
            x.object().set(x.object().length() + 1, y);
            return {};
        }
        if (s == "table.concat" || s == "table.unpack") {
            int start = s == "table.unpack" && !y.empty() ? integer(y.number()) : 1;
            int end = a.size() > 2 ? integer(a[2].number()) : x.object().length();
            if (end > 65536 || start < 0) {
                throw std::runtime_error("invalid table range");
            }
            Values      result;
            std::string str;
            for (int j = start; j <= end; ++j) {
                auto v = x.object().get(j);
                if (s == "table.concat") {
                    if (j > start) {
                        str += y.s;
                    }
                    str += v.str();
                    if (str.size() > 1048576) {
                        throw std::runtime_error("text limit");
                    }
                } else {
                    result.push_back(v);
                }
            }
            if (s == "table.concat") {
                return {str};
            }
            return result;
        }
        if (s == "string.pack") {
            uint32_t bits = x.s == "<f" ? std::bit_cast<uint32_t>(float(y.number())) : uint32_t(integer(y.number()));
            return {std::string(reinterpret_cast<char *>(&bits), 4)};
        }
        if (s == "string.unpack") {
            if (y.s.size() != 4) {
                throw std::runtime_error("bad float representation");
            }
            uint32_t bits;
            std::memcpy(&bits, y.s.data(), 4);
            return {x.s == "<f" ? double(std::bit_cast<float>(bits)) : double(int32_t(bits)), 5};
        }
        if (s == "string.format" && x.s == "%f") {
            char b[384];
            std::snprintf(b, sizeof b, "%f", y.number());
            return {b};
        }
        if (s == "string.gsub" && y.s == "{(%d)}") {
            std::string out;
            int         count = 0;
            for (size_t i = 0; i < x.s.size(); ++i) {
                if (x.s[i] == '{' && i + 2 < x.s.size() && std::isdigit((unsigned char) x.s[i + 1]) && x.s[i + 2] == '}') {
                    auto depth = frames.size();
                    if (depth > 100) {
                        throw std::runtime_error("callback depth");
                    }
                    open(a.at(2), {x.s.substr(i + 1, 1)}, false, false);
                    run(depth);
                    if (suspended) {
                        throw std::runtime_error("text callback suspended");
                    }
                    out += frames.back().pop().str();
                    i += 2;
                    ++count;
                } else {
                    out += x.s[i];
                }
                if (out.size() > 1048576) {
                    throw std::runtime_error("text limit");
                }
            }
            return {out, count};
        }
        if (s == "vector.create") {
            auto t = table();
            t.object().set("x", double(float(x.number())));
            return {t};
        }
        if (s == "math.ceil") {
            return {std::ceil(x.number())};
        }
        if (s == "math.floor") {
            return {std::floor(x.number())};
        }
        if (s == "math.abs") {
            return {std::abs(x.number())};
        }
        if (s == "math.sin") {
            return {std::sin(x.number())};
        }
        if (s == "math.fmod") {
            return {std::fmod(x.number(), y.number())};
        }
        if (s == "math.pow") {
            return {std::pow(x.number(), y.number())};
        }
        if (s == "math.clamp") {
            return {std::max(y.number(), std::min(x.number(), a.at(2).number()))};
        }
        if (s == "math.max" || s == "math.min") {
            double n = x.number();
            for (auto &v : a) {
                n = s == "math.max" ? std::max(n, v.number()) : std::min(n, v.number());
            }
            return {n};
        }
        if (s == "bit32.band" || s == "bit32.bor") {
            uint32_t bits = s == "bit32.band" ? ~0u : 0;
            for (auto &v : a) {
                auto n = std::fmod(v.number(), 4294967296.0);
                if (!std::isfinite(n)) {
                    throw std::runtime_error("invalid mask");
                }
                auto b = uint32_t(int64_t(n));
                bits = s == "bit32.band" ? bits & b : bits | b;
            }
            return {double(bits)};
        }
        throw std::runtime_error("unknown command " + s);
    }

    Value handler(std::shared_ptr<Program> p, size_t entry, Node *parent) {
        auto n = node();
        n->program = std::move(p);
        n->entry = entry;
        n->parent = parent;
        return Value(Kind::handler, n);
    }

    void open(Value fn, Values args, bool all, bool protect, std::string library = {}) {
        if (fn.kind != Kind::handler || !fn.ptr || !fn.ptr->program) {
            throw std::runtime_error("missing sequence handler");
        }
        if (frames.size() >= 512) {
            throw std::runtime_error("sequence depth");
        }
        auto n = node();
        n->program = fn.ptr->program;
        n->parent = fn.ptr->parent;
        n->slots.resize(n->program->code.at(fn.ptr->entry).b);
        frames.push_back({n, fn.ptr->entry + 1, std::move(args), {}, {}, 0, all, protect, std::move(library)});
    }

    void result(Values values, bool all, bool protect) {
        if (protect) {
            values.insert(values.begin(), true);
        }
        if (!all) {
            values.resize(1);
        }
        if (frames.empty()) {
            output = values.empty() ? Value{} : values[0];
            return;
        }
        auto &stack = frames.back().stack;
        stack.insert(stack.end(), std::make_move_iterator(values.begin()), std::make_move_iterator(values.end()));
    }

    void invoke(Value fn, Values args, bool all) {
        bool protect = fn.kind == Kind::host && fn.s == "pcall";
        if (protect) {
            fn = args.at(0);
            args.erase(args.begin());
        }
        if (fn.kind != Kind::host) {
            open(fn, std::move(args), all, protect);
            return;
        }
        if (fn.s == "require") {
            auto path = args.at(0).s;
            if (!path.starts_with("@lib/") || path.find("..") != std::string::npos) {
                throw std::runtime_error("invalid library");
            }
            if (auto it = libraries.find(path); it != libraries.end()) {
                result({it->second}, all, protect);
                return;
            }
            if (std::ranges::any_of(frames, [&](auto &f) { return f.library == path; })) {
                throw std::runtime_error("circular import " + path);
            }
            open(handler(load(path.substr(1)), 0, nullptr), {}, all, protect, path);
            return;
        }
        try {
            result(builtin(fn.s, std::move(args)), all, protect);
        } catch (const std::runtime_error &e) {
            if (!protect) {
                throw;
            }
            result({false, e.what()}, all, false);
        } catch (const Value &v) {
            if (!protect) {
                throw;
            }
            result({false, v}, all, false);
        }
    }

    static Value &target(const Value &ref) {
        if (ref.kind != Kind::ref || !ref.ptr) {
            throw std::runtime_error("bad target");
        }
        return ref.s.empty() ? ref.ptr->slots.at(size_t(ref.n)) : ref.ptr->fields[ref.s];
    }

    void execute() {
        Frame &f = frames.back();
        auto  &p = *f.scope->program;
        auto [op, a, b, source] = p.code.at(f.pc++);
        line = source;
        auto &st = f.stack;
        if (st.size() > 65536 || f.marks.size() > 4096) {
            throw std::runtime_error("stack limit");
        }
        auto  push = [&](Value v) { st.push_back(std::move(v)); };
        auto  pop = [&]() { return f.pop(); };
        auto &slots = f.scope->slots;
        switch (op) {
            case Op::yes:
                push(true);
                break;
            case Op::no:
                push(false);
                break;
            case Op::nil:
                push({});
                break;
            case Op::text:
                push(p.names.at(a));
                break;
            case Op::number:
                push(p.numbers.at(a));
                break;
            case Op::global:
                push(global(p.names.at(a)));
                break;
            case Op::reference: {
                Value ref(Kind::ref, &globals);
                ref.s = Value(p.names.at(a)).key();
                push(ref);
                break;
            }
            case Op::slot:
            case Op::address: {
                auto n = f.scope;
                while (b--) {
                    n = n->parent;
                    if (!n) {
                        throw std::runtime_error("bad parent");
                    }
                }
                if (op == Op::slot) {
                    push(n->slots.at(a));
                } else {
                    Value ref(Kind::ref, n);
                    ref.n = a;
                    push(ref);
                }
                break;
            }
            case Op::table:
                push(table());
                break;
            case Op::field:
            case Op::member: {
                auto k = pop();
                auto t = pop();
                if (t.kind == Kind::space && op == Op::field) {
                    auto key = t.s + "." + k.s;
                    if (key == "math.pi") {
                        push(3.141592653589793);
                    } else if (key == "math.huge") {
                        push(std::numeric_limits<double>::infinity());
                    } else {
                        push(Value(key, Kind::host));
                    }
                    break;
                }
                auto &obj = t.object();
                if (op == Op::member) {
                    Value ref(Kind::ref, t.ptr);
                    ref.s = k.key();
                    push(ref);
                    break;
                }
                auto v = obj.get(k);
                if (v.empty() && !obj.meta.empty()) {
                    auto index = obj.meta.object().get("__index");
                    if (!index.empty()) {
                        invoke(index, {t, k}, false);
                        break;
                    }
                }
                push(v);
                break;
            }
            case Op::append: {
                auto t = pop();
                for (size_t i = f.rest; i < f.args.size(); ++i) {
                    t.object().set(int(a++), f.args[i]);
                }
                break;
            }
            case Op::mark:
                f.marks.push_back(st.size());
                break;
            case Op::drop:
                pop();
                break;
            case Op::duplicate: {
                auto v = st.at(st.size() - 1);
                push(a ? target(v) : v);
                break;
            }
            case Op::write: {
                auto values = f.list();
                if (a > st.size()) {
                    throw std::runtime_error("bad assignment");
                }
                while (a--) {
                    auto  ref = pop();
                    auto &dest = target(ref);
                    dest = a < values.size() ? std::move(values[a]) : Value{};
                    if (dest.empty() && !ref.s.empty()) {
                        ref.ptr->fields.erase(ref.s);
                    }
                }
                break;
            }
            case Op::parameter:
                if (b < f.args.size()) {
                    slots.at(a) = f.args[b];
                }
                break;
            case Op::rest:
                if (!b) {
                    f.rest = a;
                } else {
                    for (size_t i = f.rest; i < f.args.size(); ++i) {
                        push(f.args[i]);
                    }
                }
                break;
            case Op::closure:
                push(handler(f.scope->program, f.pc - 1, f.scope));
                f.pc = a;
                break;
            case Op::invoke: {
                auto args = f.list();
                invoke(pop(), std::move(args), a != 0);
                break;
            }
            case Op::finish: {
                auto values = f.list();
                auto all = f.all, protect = f.protect;
                if (!f.library.empty()) {
                    libraries[f.library] = values.empty() ? Value{} : values[0];
                }
                frames.pop_back();
                result(std::move(values), all, protect);
                break;
            }
            case Op::jump:
                f.pc = a;
                break;
            case Op::branch:
                if (!pop().truth()) {
                    f.pc = a;
                }
                break;
            case Op::either:
            case Op::both:
                if (st.at(st.size() - 1).truth() == (op == Op::either)) {
                    f.pc = a;
                } else {
                    pop();
                }
                break;
            case Op::unary: {
                auto  v = pop();
                auto &s = p.names.at(a);
                if (s == "not") {
                    push(!v.truth());
                } else if (s == "#") {
                    push(v.kind == Kind::text ? int(v.s.size()) : v.object().length());
                } else {
                    push(-v.number());
                }
                break;
            }
            case Op::binary: {
                auto y = pop();
                auto x = pop();
                push(binary(p.names.at(a), x, y));
                break;
            }
            case Op::range: {
                auto step = pop();
                slots.at(a + 2) = step;
                slots.at(a + 1) = pop();
                slots.at(a) = pop().number() - step.number();
                break;
            }
            case Op::iterate:
                slots.at(a) = {};
                slots.at(a + 2) = pop();
                break;
            case Op::next: {
                auto &state = slots.at(a + 2);
                auto &index = slots.at(a);
                auto &val = slots.at(a + 1);
                if (state.kind == Kind::object) {
                    auto &fields = state.object().fields;
                    auto  it = index.empty() ? fields.begin() : fields.upper_bound(index.key());
                    push(it != fields.end());
                    if (it != fields.end()) {
                        auto &k = it->first;
                        index = k.starts_with(".") ? Value(k.substr(1)) : Value(std::stod(k));
                        val = it->second;
                    }
                } else {
                    index.n += state.number();
                    push(state.n < 0 ? index.number() >= val.number() : index.number() <= val.number());
                }
                break;
            }
        }
    }

    void recover(Value error, size_t floor) {
        while (frames.size() > floor) {
            bool protect = frames.back().protect, all = frames.back().all;
            frames.pop_back();
            if (protect) {
                result({false, error}, all, false);
                return;
            }
        }
        throw std::runtime_error(error.str().empty() ? "sequence interrupted" : error.str());
    }

    void run(size_t floor) {
        while (frames.size() > floor && !suspended) {
            if (--left < 0) {
                throw std::runtime_error("sequence operation limit");
            }
            if (!floor && nodes.size() > threshold) {
                collect();
            }
            try {
                execute();
            } catch (Value &e) {
                recover(e, floor);
            } catch (const std::runtime_error &e) {
                recover(Value(e.what()), floor);
            }
        }
    }

public:
    Value    output, exports;
    bool     suspended = false, field = false;
    uint32_t line = 0;

    Runner(const Runner &) = delete;
    Runner &operator=(const Runner &) = delete;

    Runner(const Host &bindings, Loader loader) : host(bindings), load(std::move(loader)) {}

    void start(Value fn) {
        frames.clear();
        suspended = false;
        output = {};
        open(fn, {}, false, false);
    }

    void step(int64_t budget) {
        left = budget;
        suspended = false;
        field = false;
        run(0);
    }

    void init(std::shared_ptr<Program> p, int64_t budget) {
        start(handler(std::move(p), 0, nullptr));
        step(budget);
        if (suspended || output.kind != Kind::object) {
            throw std::runtime_error("module must return a table");
        }
        exports = output;
    }
};
} // namespace sequence
