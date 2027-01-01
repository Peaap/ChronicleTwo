#pragma once
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <memory>
#include <stdexcept>
#include <string>
#include <vector>

namespace sequence {
// Tape operands are either branch targets, constant indices or lexical slots.
// Calls and returns carry a stack boundary so trailing results retain nil holes.
enum class Op : uint32_t {
    nil,
    yes,
    no,
    number,
    text,
    global,
    slot,
    field,
    table,
    append,
    duplicate,
    reference,
    address,
    member,
    write,
    mark,
    drop,
    parameter,
    rest,
    closure,
    invoke,
    finish,
    jump,
    branch,
    either,
    both,
    unary,
    binary,
    iterate,
    range,
    next
};

struct Instruction {
    Op       op;
    uint32_t a = 0, b = 0, line = 0;
};

static_assert(sizeof(Instruction) == 16);

struct Program {
    std::vector<Instruction>  code;
    std::vector<std::string>  names;
    std::vector<double>       numbers;
    static constexpr uint32_t version = 0x01514553; // SEQ 1, little endian

    void save(std::ostream &out) const {
        auto put = [&](auto n) {
            uint32_t x = static_cast<uint32_t>(n);
            out.write(reinterpret_cast<const char *>(&x), 4);
        };
        put(version);
        put(names.size());
        for (auto &s : names) {
            put(s.size());
            out.write(s.data(), s.size());
        }
        put(numbers.size());
        out.write(reinterpret_cast<const char *>(numbers.data()), numbers.size() * sizeof(double));
        put(code.size());
        out.write(reinterpret_cast<const char *>(code.data()), code.size() * sizeof(Instruction));
        if (!out) {
            throw std::runtime_error("sequence write failed");
        }
    }

    static std::shared_ptr<Program> read(std::istream &in) {
        auto p = std::make_shared<Program>();
        in.exceptions(std::ios::badbit | std::ios::failbit);
        auto get = [&]() {
            uint32_t n;
            in.read(reinterpret_cast<char *>(&n), 4);
            return n;
        };
        if (get() != version) {
            throw std::runtime_error("incompatible sequence");
        }
        auto count = [&](uint32_t bound) {
            auto n = get();
            if (n > bound) {
                throw std::runtime_error("oversized sequence");
            }
            return n;
        };
        p->names.resize(count(65536));
        size_t chars = 0;
        for (auto &s : p->names) {
            auto n = count(1 << 20);
            if ((chars += n) > 8 << 20) {
                throw std::runtime_error("sequence string limit");
            }
            s.resize(n);
            in.read(s.data(), n);
        }
        p->numbers.resize(count(1 << 20));
        in.read(reinterpret_cast<char *>(p->numbers.data()), p->numbers.size() * sizeof(double));
        p->code.resize(count(1 << 21));
        in.read(reinterpret_cast<char *>(p->code.data()), p->code.size() * sizeof(Instruction));
        if (p->code.size() < 3 || p->code.front().op != Op::closure || p->code.back().op != Op::finish || in.rdbuf()->sgetc() != std::char_traits<char>::eof()) {
            throw std::runtime_error("invalid sequence length");
        }
        for (const auto &i : p->code) {
            const bool name = i.op == Op::global || i.op == Op::text || i.op == Op::reference || i.op == Op::binary || i.op == Op::unary;
            const bool branch = i.op == Op::jump || i.op == Op::branch || i.op == Op::either || i.op == Op::both || i.op == Op::closure;
            if (i.op > Op::next || i.a > 1 << 21 || i.b > 65536 ||
                (name && i.a >= p->names.size()) || (branch && i.a >= p->code.size()) ||
                (i.op == Op::number && i.a >= p->numbers.size())) {
                throw std::runtime_error("invalid sequence instruction");
            }
        }
        return p;
    }
};

using Importer = std::shared_ptr<Program> (*)(std::string);
inline Importer fixture_import = nullptr;
} // namespace sequence
