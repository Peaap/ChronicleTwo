#include "platform/wasm_guest.hpp"
#define CT_HOST_BUILD
#include "georamod_state.h"
#include <wasm_export.h>
#include <algorithm>
#include <array>
#include <cstring>
#include <span>
#include <stdexcept>
#include <string_view>
#include <utility>

extern "C" int ct_remaining_fuel(wasm_exec_env_t);

namespace dc2::plugins {
namespace {
static_assert(sizeof(gm_exchange) == 288 && offsetof(gm_exchange, event) == 184);
using Bytes = std::span<const unsigned char>;

Bytes Take(Bytes &src, size_t n) {
    if (n > src.size()) throw std::runtime_error("Truncated Wasm");
    auto bytes = src.first(n);
    src = src.subspan(n);
    return bytes;
}

uint32_t Number(Bytes &src) {
    uint32_t n = 0;
    for (int shift = 0; shift <= 28; shift += 7) {
        const auto b = Take(src, 1)[0];
        if (shift == 28 && b > 15) break;
        n |= uint32_t(b & 127) << shift;
        if (!(b & 128)) return n;
    }
    throw std::runtime_error("Bad Wasm integer");
}

// WAMR may invoke a start function or a named initializer during instantiation,
// before an execution environment with a budget exists. Admit neither.
// WAMR's full validator still checks the types, indices and code afterwards.
void CheckEnvelope(Bytes src) {
    if (src.size() > 65536 || std::memcmp(Take(src, 8).data(), "\0asm\1\0\0\0", 8))
        throw std::runtime_error("Expected Wasm v1, max 64 KiB");
    bool memory = false, exports = false;
    while (!src.empty()) {
        const auto id = Take(src, 1)[0];
        const auto length = Number(src);
        auto part = Take(src, length);
        if (id == 2) throw std::runtime_error("Wasm imports prohibited");
        if (id == 8) throw std::runtime_error("Wasm start prohibited");
        // wasm-ld reserves a single null function slot even for plain C.
        if (id == 4 && (Number(part)!=1 || Number(part)!=0x70 || Number(part)!=1 ||
                       Number(part)!=1 || Number(part)!=1 || !part.empty()))
            throw std::runtime_error("Unsupported Wasm table");
        if (id == 9 || id > 11)
            throw std::runtime_error("Unsupported Wasm section");
        if (id == 5) {
            // One non-shared min=max=1 memory. No memory growth.
            if (memory || Number(part)!=1 || Number(part)!=1 || Number(part)!=1 ||
                Number(part)!=1 || !part.empty())
                throw std::runtime_error("Require one fixed 64 KiB page");
            memory = true;
        }
        if (id != 7) continue;
        if (exports || Number(part) != 3) throw std::runtime_error("Unexpected Wasm exports");
        unsigned mask = 0;
        for (int i = 0; i < 3; ++i) {
            const auto size = Number(part);
            const auto bytes = Take(part, size);
            const std::string_view name(reinterpret_cast<const char *>(bytes.data()), bytes.size());
            const auto kind = Take(part, 1)[0];
            Number(part);
            if (kind == 2 && name == "memory") mask |= 1;
            if (kind == 0 && name == "ct_exchange") mask |= 2;
            if (kind == 0 && name == "ct_dispatch") mask |= 4;
        }
        if (mask != 7 || !part.empty()) throw std::runtime_error("Wrong Wasm interface");
        exports = true;
    }
    if (!memory || !exports) throw std::runtime_error("Missing Wasm memory or exports");
}

struct Pool {
    alignas(16) std::array<unsigned char, 8 * 1024 * 1024> heap;
    Pool() {
        RuntimeInitArgs args{};
        args.mem_alloc_type = Alloc_With_Pool;
        args.mem_alloc_option.pool = {heap.data(), uint32_t(heap.size())};
        if (!wasm_runtime_full_init(&args)) throw std::runtime_error("WAMR init failed");
    }
    ~Pool() { wasm_runtime_destroy(); }
};

struct Interpreter final : Guest {
    std::shared_ptr<Pool> pool;
    std::vector<unsigned char> code;
    wasm_module_t module{};
    wasm_module_inst_t instance{};
    wasm_exec_env_t env{};
    wasm_function_inst_t dispatch{};
    uint32_t offset{};
    uint32_t state_offset{};

    ~Interpreter() override {
        if (env) wasm_runtime_destroy_exec_env(env);
        if (instance) wasm_runtime_deinstantiate(instance);
        if (module) wasm_runtime_unload(module);
    }

    uint32_t Call(wasm_function_inst_t fn, unsigned &fuel) {
        if (!fuel) throw std::runtime_error("Wasm tick limit");
        uint32_t value = 0;
        const int limit = int(std::min(fuel, 10000u));
        wasm_runtime_set_instruction_count_limit(env, limit);
        if (!wasm_runtime_call_wasm(env, fn, 0, &value)) {
            auto error = wasm_runtime_get_exception(instance);
            throw std::runtime_error(error && std::strstr(error, "instruction limit")
                ? (limit < 10000 ? "Wasm tick limit" : "Wasm instruction limit") : "Wasm trap");
        }
        const int left = ct_remaining_fuel(env);
        if (left < 0 || left >= limit) throw std::runtime_error("Wasm metering error");
        fuel -= unsigned(limit - left);
        return value;
    }

    wasm_function_inst_t Lookup(const char *name) {
        auto fn = wasm_runtime_lookup_function(instance, name);
        if (!fn || wasm_func_get_param_count(fn, instance) || wasm_func_get_result_count(fn, instance)!=1)
            throw std::runtime_error("Wasm export must be () -> i32");
        wasm_valkind_t type{};
        wasm_func_get_result_types(fn, instance, &type);
        if (type != WASM_I32) throw std::runtime_error("Wasm return must be i32");
        return fn;
    }

    void Init() {
        // Single game thread. Destroy the runtime after the last plugin unloads.
        static std::weak_ptr<Pool> shared;
        pool = shared.lock();
        if (!pool) shared = pool = std::make_shared<Pool>();
        char err[192]{};
        module = wasm_runtime_load(code.data(), uint32_t(code.size()), err, sizeof(err));
        if (!module) throw std::runtime_error("Wasm validation failed");
        instance = wasm_runtime_instantiate(module, 16384, 0, err, sizeof(err));
        if (!instance) throw std::runtime_error("Wasm instance failed");
        env = wasm_runtime_create_exec_env(instance, 16384);
        if (!env) throw std::runtime_error("Wasm stack allocation failed");
        dispatch = Lookup("ct_dispatch");
        unsigned startup = 10000;
        offset = Call(Lookup("ct_exchange"), startup);
        if (offset % 8 || offset > 65536 - sizeof(gm_exchange) ||
            !wasm_runtime_validate_app_addr(instance, offset, sizeof(gm_exchange)))
            throw std::runtime_error("Invalid Wasm exchange range");
    }

    void BindState(uint32_t address) override {
        // The guest has a fixed 64 KiB memory. Never let a page alias the ABI 1 exchange.
        constexpr auto bytes = sizeof(ct_state_page_v1);
        if (!address || address % alignof(ct_state_page_v1) || address > 65536 - bytes ||
            (address < offset + sizeof(gm_exchange) && offset < address + bytes) ||
            !wasm_runtime_validate_app_addr(instance, address, bytes))
            throw std::runtime_error("Invalid Wasm state page range");
        state_offset = address;
    }

    void WriteState(const ct_state_page_v1 &page) override {
        auto *ptr = wasm_runtime_addr_app_to_native(instance, state_offset);
        if (!state_offset || !ptr) throw std::runtime_error("Unbound Wasm state page");
        std::memcpy(ptr, &page, sizeof(page));
    }

    void Invoke(gm_exchange &box, unsigned &fuel) override {
        auto *ptr = wasm_runtime_addr_app_to_native(instance, offset);
        if (!ptr) throw std::runtime_error("Invalid Wasm memory");
        std::memcpy(ptr, &box, sizeof(box));
        if (Call(dispatch, fuel) != 1) throw std::runtime_error("Wasm callback declined");
        gm_exchange output;
        std::memcpy(&output, ptr, sizeof(output));
        std::memcpy(box.state, output.state, sizeof(box.state));
        box.command = output.command;
    }
};
} // namespace

std::unique_ptr<Guest> OpenGuest(std::vector<unsigned char> bytes) {
    CheckEnvelope(bytes);
    auto guest = std::make_unique<Interpreter>();
    guest->code = std::move(bytes);
    guest->Init();
    return guest;
}
} // namespace dc2::plugins
