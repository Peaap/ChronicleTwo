// Offline differential check only. Link this tool (never the game) to a local
// checkout of the historical runtime. Compare every exported entry with a bounded,
// deterministic command host, including plain waits and half-frame waits.
#include "lua.h"
#include "luacode.h"
#include "lualib.h"

#include <iostream>
#include <set>

#include "sequence/runner.hpp"
using namespace sequence;
namespace fs = std::filesystem;
static fs::path                                         source, tapes;
static std::map<std::string, std::string>               old;
static std::map<std::string, std::shared_ptr<Program> > programs;
static std::vector<std::string>                         trace;
static int                                              fuel, tick, mode;
static bool                                             skipping;

static auto tape(const std::string &path) {
    if (!programs.contains(path)) {
        std::ifstream input(tapes / (path + ".seq"), std::ios::binary);
        programs[path] = Program::read(input);
    }
    return programs.at(path);
}

static const std::string &compile(const std::string &name) {
    if (!old.contains(name)) {
        std::ifstream in(source / (name + ".luau"), std::ios::binary);
        std::string   text(std::istreambuf_iterator<char>(in), {});
        size_t        n = 0;
        char         *bytes = luau_compile(text.data(), text.size(), nullptr, &n);
        old[name] = std::string(bytes, n);
        std::free(bytes);
    }
    return old.at(name);
}

static void script(lua_State *L, const std::string &name) {
    auto &bytes = compile(name);
    if (luau_load(L, name.c_str(), bytes.data(), bytes.size(), 0) != 0) {
        lua_error(L);
    }
    lua_call(L, 0, 1);
}

static int requireModule(lua_State *L) {
    std::string path = luaL_checkstring(L, 1);
    if (!path.starts_with("@lib/") || path.find("..") != std::string::npos) {
        luaL_error(L, "bad module");
    }
    lua_getglobal(L, path.c_str());
    if (lua_isnil(L, -1)) {
        lua_pop(L, 1);
        script(L, path.substr(1));
        lua_pushvalue(L, -1);
        lua_setglobal(L, path.c_str());
    }
    return 1;
}

static Value convert(lua_State *L, int i) {
    if (i > lua_gettop(L)) {
        return {};
    }
    switch (lua_type(L, i)) {
        case LUA_TNUMBER:
            return lua_tonumber(L, i);
        case LUA_TSTRING:
            return lua_tostring(L, i);
        case LUA_TBOOLEAN:
            return bool(lua_toboolean(L, i));
        default:
            return {};
    }
}

static int command(std::string name, Values &args) {
    if (trace.size() >= 256) {
        throw std::runtime_error("limit");
    }
    std::string line = name;
    for (auto &v : args) {
        if (v.kind == Kind::number) {
            char n[64];
            std::snprintf(n, sizeof n, "%.9g", v.n);
            line += " " + std::string(n);
        } else {
            line += " " + v.str();
        }
    }
    trace.push_back(line);
    if (name == "vmhost.step_fraction") {
        args.emplace_back(0.5);
    } else if (name == "vmhost.authored_tick") {
        args.emplace_back(tick % 2 == 0);
    } else if (name == "vmhost.skipping") {
        args.emplace_back(skipping);
    } else if (name == "vmhost.skip_end") {
        args.emplace_back(std::exchange(skipping, false));
    } else if (name == "cmath.sinf") {
        args.emplace_back(double(std::sin(float(args.at(0).n))));
    } else if (name == "cmath.cosf") {
        args.emplace_back(double(std::cos(float(args.at(0).n))));
    } else if (name == "print") {
        return 0;
    } else {
        for (int i = 0; i < 4; ++i) {
            args.emplace_back(mode == 1 ? 1 : 0);
        }
        return 4;
    }
    return 1;
}

static int native(lua_State *L) {
    Values v;
    for (int i = 1; i <= lua_gettop(L); ++i) {
        v.push_back(convert(L, i));
    }
    int n = 0;
    try {
        n = command(lua_tostring(L, lua_upvalueindex(1)), v);
    } catch (...) {
        luaL_error(L, "limit");
    }
    for (auto it = v.end() - n; it != v.end(); ++it) {
        if (it->kind == Kind::boolean) {
            lua_pushboolean(L, it->truth());
        } else {
            lua_pushnumber(L, it->n);
        }
    }
    return n;
}

static int field(lua_State *L) {
    std::string key = lua_tostring(L, lua_upvalueindex(1));
    key += ".";
    key += lua_tostring(L, 2);
    lua_pushstring(L, key.c_str());
    lua_pushcclosure(L, native, "command", 1);
    return 1;
}

static void reset() {
    tick = 0;
    skipping = false;
    fuel = 3000;
    trace.clear();
}

static void compare(const std::string &path, int &total, int &bad, int &partial, int &errors) {
    std::unique_ptr<lua_State, decltype(&lua_close)> owner(luaL_newstate(), lua_close);
    auto                                             L = owner.get();
    luaL_openlibs(L);
    lua_callbacks(L)->interrupt = [](lua_State *vm, int gc) {
        if (gc < 0 && --fuel < 0) {
            luaL_error(vm, "limit");
        }
    };
    reset();
    fuel = 300000;
    lua_pushcfunction(L, requireModule, "require");
    lua_setglobal(L, "require");
    lua_pushstring(L, "print");
    lua_pushcclosure(L, native, "print", 1);
    lua_setglobal(L, "print");
    Host h;
    h["print"] = [](Values *v) { return command("print", *v); };
    for (auto ns : {"action", "event", "monster", "effect", "event_arg", "vmhost", "cmath"}) {
        lua_newtable(L);
        lua_newtable(L);
        lua_pushstring(L, ns);
        lua_pushcclosure(L, field, "index", 1);
        lua_setfield(L, -2, "__index");
        lua_setmetatable(L, -2);
        lua_setglobal(L, ns);
    }
    auto &bytes = compile(path);
    if (luau_load(L, path.c_str(), bytes.data(), bytes.size(), 0) != 0 || lua_pcall(L, 0, 1, 0) != 0) {
        throw std::runtime_error(lua_tostring(L, -1));
    }
    if (!lua_istable(L, -1)) {
        throw std::runtime_error("expected table");
    }
    std::set<std::string> keys;
    lua_pushnil(L);
    while (lua_next(L, 1)) {
        if (lua_isfunction(L, -1)) {
            keys.insert(convert(L, -2).key());
        }
        lua_pop(L, 1);
    }
    auto loader = [&](const std::string &name) {
        auto p = tape(name);
        for (auto &op : p->code) {
            if (op.op == Op::global) {
                auto ns = p->names.at(op.a);
                if (ns == "action" || ns == "event" || ns == "monster" || ns == "effect" || ns == "event_arg" || ns == "vmhost" || ns == "cmath") {
                    auto i = &op - p->code.data() + 1;
                    if (size_t(i) < p->code.size() && p->code[i].op == Op::text) {
                        auto key = ns + "." + p->names.at(p->code[i].a);
                        h[key] = [key](Values *v) { return command(key, *v); };
                    }
                }
            }
        }
        return p;
    };
    Runner r(h, loader);
    r.init(loader(path), 200000);
    for (auto &[k, v] : r.exports.object().fields) {
        if (v.kind == Kind::handler && !keys.contains(k)) {
            throw std::runtime_error("extra export " + k);
        }
    }
    if (path.starts_with("lib/")) {
        return;
    }
    for (auto &k : keys) {
        ++total;
        reset();
        auto co = lua_newthread(L);
        if (k.starts_with(".")) {
            lua_getfield(L, 1, k.substr(1).c_str());
        } else {
            lua_rawgeti(L, 1, std::stoi(k));
        }
        lua_xmove(L, co, 1);
        for (; tick < 16 && trace.size() < 256; ++tick) {
            if (mode == 2 && tick == 1) {
                skipping = true;
            }
            auto state = lua_resume(co, nullptr, 0);
            if (state == LUA_OK) {
                trace.push_back("done " + convert(co, 1).str());
                break;
            }
            if (state != LUA_YIELD) {
                trace.push_back(lua_istable(co, -1) && skipping ? "skip" : "error");
                break;
            }
            trace.push_back("yield " + convert(co, 1).str());
            lua_settop(co, 0);
        }
        lua_pop(L, 1);
        auto reference = trace;
        reset();
        std::string err;
        try {
            r.start(r.exports.object().fields.at(k));
            for (; tick < 16 && trace.size() < 256; ++tick) {
                if (mode == 2 && tick == 1) {
                    skipping = true;
                }
                r.step(150000);
                if (!r.suspended) {
                    trace.push_back("done " + r.output.str());
                    break;
                }
                trace.push_back(std::string("yield ") + (r.field ? "dc2-next-simulation-field" : "nil"));
            }
        } catch (const std::exception &e) {
            err = e.what();
            trace.push_back(skipping && err == "sequence interrupted" ? "skip" : "error");
        }
        if (reference.size() >= 256 && trace.size() >= 256) {
            trace.resize(256);
            reference.resize(256);
        }
        if (reference != trace) {
            if (++bad <= 25) {
                auto [a, b] = std::mismatch(reference.begin(), reference.end(), trace.begin(), trace.end());
                std::cerr << path << " " << k << " #" << a - reference.begin() << " old " << (a == reference.end() ? "end" : *a) << " new " << (b == trace.end() ? "end" : *b) << " " << err << " at " << r.line << "\n";
            }
        } else if (trace.back() == "error") {
            if (++errors <= 5) {
                std::cerr << path << " " << k << " shared error " << err << "\n";
            }
        } else if (!trace.back().starts_with("done ") && trace.back() != "skip") {
            ++partial;
        }
    }
}

int main(int argc, char **argv) {
    if (argc != 4) {
        return 2;
    }
    source = argv[1];
    tapes = argv[2];
    mode = std::stoi(argv[3]);
    int total = 0, bad = 0, modules = 0, partial = 0, errors = 0;
    for (auto &entry : fs::recursive_directory_iterator(source)) {
        auto f = entry.path();
        if (f.extension() != ".luau" || f.stem().extension() == ".d") {
            continue;
        }
        auto path = f.lexically_relative(source).replace_extension().generic_string();
        try {
            compare(path, total, bad, partial, errors);
            ++modules;
        } catch (const std::exception &e) {
            if (++bad < 25) {
                std::cerr << path << ": " << e.what() << "\n";
            }
        }
    }
    std::cout << "mode " << mode << " modules " << modules << " handlers " << total << " mismatches " << bad << " bounded prefixes " << partial << " matching errors " << errors << "\n";
    return bad ? 1 : 0;
}
