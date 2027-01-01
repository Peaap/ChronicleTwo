#include "luau_runtime.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <format>
#include <fstream>
#include <functional>
#include <iterator>
#include <limits>
#include <memory>
#include <mutex>
#include <optional>
#include <span>
#include <stop_token>
#include <string>
#include <string_view>
#include <system_error>
#include <thread>
#include <unordered_map>
#include <unordered_set>
#include <utility>
#include <vector>

#include "campaign_save.hpp"
#include "event.hpp"
#include "event_sprite_label.hpp"
#include "gamedata.hpp"
#include "log/game_output.hpp"
#include "log/log.hpp"
#include "luau_bindings.hpp"
#include "mainloop.hpp"
#include "nd_meswin.hpp"
#include "object/dun/monster_ai.hpp"
#include "object/dun/spheda_attempt.hpp"
#include "platform/aquarium_balance.hpp"
#include "platform/asset_catalog.hpp"
#include "platform/config.hpp"
#include "platform/datapacks.hpp"
#include "platform/event_clock.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/gameplay_events.hpp"
#include "platform/gameplay_services.hpp"
#include "platform/legacy_encoding.hpp"
#include "platform/native_60.hpp"
#include "platform/party_affinity.hpp"
#include "platform/paths.hpp"
#include "platform/replay_timing.hpp"
#include "platform/script_gameplay.hpp"
#include "platform/vfs.hpp"
#include "savedata.hpp"
#include "sequence/runner.hpp"

namespace {

constexpr std::string_view kHandleMagic = "LUAU";
constexpr std::size_t      kHandleLengthOffset = kHandleMagic.size();
constexpr std::size_t      kHandleTextOffset = kHandleLengthOffset + sizeof(std::uint32_t);
constexpr std::size_t      kHandleAlignment = 16;
constexpr std::int32_t     kUnwritten = 0x7FC0DEAD;
constexpr std::int64_t     kDefaultBudget = 10000000;
constexpr std::size_t      kMaxArguments = 32;

thread_local std::optional<bool> authored_tick_override;

// The slot a deferred output's handler keeps: the use item menu writes the chosen item there when it exits, after the
// call has returned, and vmhost.used_item reads it.
RS_STACKDATA deferred_output{RS_INT, {.i = kUnwritten}};
// Counts deferred calls and forgotten callers, so a menu that exits after its slot was replaced writes nothing.
std::uint64_t     deferred_generation = 0;
const CRunScript *deferred_owner = nullptr;

/**
 *
 * Gives the use item menu a writer for the deferred slot of the call that opened it.
 *
 */
dc2::script::DeferredIntegerWriter CaptureDeferredOutput(void *, RS_STACKDATA &value) {
    if (&value != &deferred_output) {
        return {};
    }
    return [generation = deferred_generation](int result) {
        if (generation == deferred_generation) {
            deferred_output.val.i = result;
        }
    };
}

/**
 *
 * Maps the path prefix of a script module to the native kind whose programs the module runs.
 *
 */
struct ScriptPrefix {
    std::string_view prefix;         /**< Module path prefix, ending in a slash. */
    std::string_view kind;           /**< Name of the kind in the command catalog. */
    bool             nested = false; /**< Whether only modules in a directory below the prefix match, as pack members do. */
};

constexpr std::array<ScriptPrefix, 10> kScriptPrefixes = {
    {
     {.prefix = "mainchr/", .kind = "action"},
     {.prefix = "dungeon/act_script/", .kind = "action"},
     {.prefix = "dungeon/eff_script/", .kind = "effect"},
     {.prefix = "dungeon/articles/", .kind = "effect"},
     {.prefix = "dungeon/sphida/", .kind = "effect"},
     {.prefix = "event/tbox/", .kind = "effect", .nested = true},
     {.prefix = "dungeon/monster/", .kind = "monster"},
     // Event scripts follow the effect pack members under event/tbox/, which the nested rule claims first.
        {.prefix = "map/", .kind = "event"},
     {.prefix = "dungeon/sys_script/", .kind = "event"},
     {.prefix = "event/", .kind = "event"},
     }
};

/**
 *
 * Reports whether a module is an event argument script: a file under event/ whose name holds "_arg", as in e209_arg_1.
 *
 */
bool IsEventArgumentModule(std::string_view module) {
    if (!module.starts_with("event/")) {
        return false;
    }
    return module.substr(module.rfind('/') + 1).contains("_arg");
}

/**
 *
 * Finds the registered kind for a module from the first script prefix it matches; null when none matches or the kind is not registered.
 *
 */
const luau_bindings::Kind *KindForModule(std::string_view module) {
    const std::string_view argument_kind = "event_arg";
    if (IsEventArgumentModule(module)) {
        const auto kinds = luau_bindings::Kinds();
        const auto found = std::ranges::find(kinds, argument_kind, &luau_bindings::Kind::name);
        return found == kinds.end() ? nullptr : &*found;
    }
    const auto *const prefix = std::ranges::find_if(kScriptPrefixes, [module](const ScriptPrefix &script_prefix) {
        return module.starts_with(script_prefix.prefix) && (!script_prefix.nested || module.substr(script_prefix.prefix.size()).contains('/'));
    });
    if (prefix == kScriptPrefixes.end()) {
        return nullptr;
    }
    for (const luau_bindings::Kind &kind : luau_bindings::Kinds()) {
        if (kind.name == prefix->kind) {
            return &kind;
        }
    }
    return nullptr;
}

std::optional<std::filesystem::path>                   root_override;
std::unordered_map<std::string, std::filesystem::path> modules;
bool                                                   modules_indexed = false;
std::int64_t                                           budget = kDefaultBudget;
CRunScript                                            *current = nullptr;

std::unordered_set<std::string> ambiguous_commands;
std::unordered_set<std::string> missing_programs;
bool                            conversion_warned = false;

using sequence::Host;
using sequence::Kind;
using sequence::Runner;
using sequence::Value;
using sequence::Values;
const Host                                                         &Bindings();
std::shared_ptr<sequence::Program>                                  ReadProgram(const std::string &name);
std::unordered_map<std::string, std::shared_ptr<sequence::Program>> programs;

const char *ReadText(Values *args, int i, size_t &length) {
    const auto &s = args->at(i - 1).s;
    length = s.size();
    return s.c_str();
}

std::string Utf8(const std::filesystem::path &path) {
    const std::u8string generic = path.generic_u8string();
    return std::string(reinterpret_cast<const char *>(generic.data()), generic.size());
}

/**
 *
 * Names a module by the script data path it was compiled from, for diagnostics.
 *
 */
std::string ScriptLabel(std::string_view module) {
    return std::format("{}.stb", module);
}

int Print(Values *args) {
    std::string text;
    const int   count = int(args->size());
    for (int arg = 1; arg <= count; ++arg) {
        switch (args->at(arg - 1).kind) {
            case Kind::text: {
                std::size_t length = 0;
                const char *value = ReadText(args, arg, length);
                text.append(value, length);
                break;
            }
            case Kind::number: {
                const double value = args->at(arg - 1).number();
                if (std::trunc(value) == value && value >= -2147483648.0 && value < 2147483648.0) {
                    text += std::format("{}", static_cast<int>(value));
                } else {
                    text += std::format("{:f}", value);
                }
                break;
            }
            default:
                break;
        }
    }
    dc2::log::PrintGame("%s", text.c_str());
    return 0;
}

struct Instance {
    std::optional<dc2::memory::ArenaBuffer> storage_anchor;    /**< Exact arena allocation that keeps this instance live. */
    std::optional<dc2::memory::ArenaBuffer> controller_anchor; /**< Exact arena controller allocation, when the controller shares the stack owner. */
    std::string                             module;            /**< Folded key of the module the instance runs. */
    const void                             *program = nullptr; /**< Program data the instance was loaded for. */
    const luau_bindings::Kind              *kind = nullptr;    /**< Kind whose program names the instance's handlers use, if any. */

    Runner runner{Bindings(), ReadProgram};
    int    running_no = 0; /**< Program number the coroutine of the running program was started for. */
    bool   broken = false; /**< Whether the module failed to load and has no handlers. */
    bool   waiting_for_field = false;
    float  wait_elapsed = 0.0f; /**< Elapsed authored-frame units since the current suspension. */
};

/**
 *
 * Owns loaded modules without depending on translation-unit constructor order.
 *
 */
std::unordered_map<const CRunScript *, std::shared_ptr<Instance>> &Instances() {
    static std::unordered_map<const CRunScript *, std::shared_ptr<Instance>> values;
    std::erase_if(values, [](const auto &entry) {
        return (entry.second->storage_anchor && entry.second->storage_anchor->Bytes().empty()) ||
               (entry.second->controller_anchor && entry.second->controller_anchor->Bytes().empty());
    });
    return values;
}

/**
 *
 * Finds the directory sequence modules load from: the override when set, else a scripts directory beside the data or the executable.
 *
 */
std::optional<std::filesystem::path> ScriptsRoot() {
    if (root_override.has_value() && !root_override->empty()) {
        return root_override;
    }
    std::error_code       ec;
    std::filesystem::path data_candidate = PathsDataRoot().parent_path() / "scripts";
    if (std::filesystem::is_regular_file(data_candidate / "mainchr/max.seq", ec)) {
        return data_candidate;
    }
    const std::filesystem::path executable = PathsExecutable();
    if (!executable.empty()) {
        std::filesystem::path executable_candidate = executable.parent_path() / "scripts";
        if (std::filesystem::is_directory(executable_candidate, ec)) {
            return executable_candidate;
        }
    }
    return std::nullopt;
}

/**
 *
 * Rebuilds the index of sequence modules under the scripts directory, keyed by folded path without extension.
 *
 */
void BuildIndex() {
    modules.clear();
    modules_indexed = true;
    const std::optional<std::filesystem::path> root = ScriptsRoot();
    if (!root) {
        return;
    }
    std::error_code                                     ec;
    std::filesystem::recursive_directory_iterator       it(*root, std::filesystem::directory_options::skip_permission_denied, ec);
    const std::filesystem::recursive_directory_iterator end;
    for (; !ec && it != end; it.increment(ec)) {
        const std::filesystem::path file = it->path();
        if (file.extension() != ".seq" && !(sequence::fixture_import && file.extension() == ".flow")) {
            continue;
        }
        std::error_code file_ec;
        if (!it->is_regular_file(file_ec)) {
            continue;
        }
        std::filesystem::path relative = file.lexically_relative(*root);
        relative.replace_extension();
        auto key = vfs::FoldKey(Utf8(relative));
        if (file.extension() == ".seq" || !modules.contains(key)) {
            modules[key] = file;
        }
    }
}

/**
 *
 * Builds the module index when it is first needed after the scripts directory changes.
 *
 */
void EnsureIndex() {
    if (!modules_indexed) {
        BuildIndex();
    }
}

std::shared_ptr<sequence::Program> ReadProgram(const std::string &name) {
    EnsureIndex();
    auto path = modules.at(vfs::FoldKey(name));
    if (auto it = programs.find(name); it != programs.end()) {
        return it->second;
    }
    std::ifstream f(path, std::ios::binary);
    if (!f) {
        throw std::runtime_error("cannot open " + name);
    }
    if (sequence::fixture_import && path.extension() == ".flow") {
        return sequence::fixture_import(std::string(std::istreambuf_iterator<char>(f), {}));
    }
    auto program = sequence::Program::read(f);
    CT_LOG_INFO(Script, "sequence: loaded {}.seq", name);
    return programs[name] = std::move(program);
}

struct CurrentGuard {
    static inline const CurrentGuard *active = nullptr; /**< Innermost active invocation on the shared sequence runtime. */
    CRunScript                       *controller;       /**< Controller whose invocation this guard protects. */
    CRunScript                       *previous;         /**< Script that was current before this guard. */
    const CurrentGuard               *previous_guard;   /**< Enclosing invocation retained across nested controllers. */

    explicit CurrentGuard(CRunScript *script) : controller(script), previous(current), previous_guard(active) {
        active = this;
        current = script;
    }

    ~CurrentGuard() {
        active = previous_guard;
        current = previous;
    }

    /**
     * Detects a controller anywhere in the active nested invocation chain.
     */
    static bool Contains(const CRunScript *script) {
        for (auto *guard = active; guard != nullptr; guard = guard->previous_guard) {
            if (guard->controller == script) {
                return true;
            }
        }
        return false;
    }

    CurrentGuard(const CurrentGuard &) = delete;
    CurrentGuard &operator=(const CurrentGuard &) = delete;
};

/**
 *
 * Converts one native call's UTF-8 argument to its owned CP932 bytes.
 *
 */
std::string NativeText(std::string_view utf8) {
    try {
        return legacy_encoding::GameText(utf8);
    } catch (const std::exception &error) {
        if (!conversion_warned) {
            conversion_warned = true;
            CT_LOG_WARN(Script, "sequence: text is not representable in CP932, passing its UTF-8 bytes: {}", error.what());
        }
        return std::string(utf8);
    }
}

/**
 *
 * Reports whether a parameter type is held in an integer slot.
 *
 */
bool IsIntegerType(luau_bindings::Type type) {
    switch (type) {
        case luau_bindings::Type::S8:
        case luau_bindings::Type::U8:
        case luau_bindings::Type::S16:
        case luau_bindings::Type::U16:
        case luau_bindings::Type::S32:
        case luau_bindings::Type::U32:
        case luau_bindings::Type::Unknown:
            return true;
        default:
            return false;
    }
}

/**
 *
 * Reports whether a number is an integer the 32-bit integer slots can hold, signed or unsigned.
 *
 */
bool FitsInteger(double value) {
    return std::trunc(value) == value && value >= -2147483648.0 && value < 4294967296.0;
}

/**
 *
 * Stores a number in an integer slot, wrapping it into 32 bits.
 *
 */
void SetInteger(RS_STACKDATA &slot, double value) {
    slot.type = RS_INT;
    slot.val.i = static_cast<int>(static_cast<std::uint32_t>(static_cast<std::int64_t>(value)));
}

/**
 *
 * Stores a number in a float slot.
 *
 */
void SetFloat(RS_STACKDATA &slot, double value) {
    slot.type = RS_FLOAT;
    slot.val.f = static_cast<float>(value);
}

/**
 *
 * Names a command as its namespace and name, for diagnostics.
 *
 */
std::string CommandLabel(const luau_bindings::Command &command) {
    for (const luau_bindings::Kind &kind : luau_bindings::Kinds()) {
        const auto       *first = kind.commands.data();
        const auto       *last = first + kind.commands.size();
        const std::less<> before;
        if (!before(&command, first) && before(&command, last)) {
            return std::format("{}.{}", kind.space, command.name);
        }
    }
    return std::string(command.name);
}

/**
 *
 * Converts the sequence value at an argument index into a native stack slot of the parameter's type.
 *
 */
void MarshalValue(Values *args, int arg, luau_bindings::Type type, RS_STACKDATA &slot,
                  const luau_bindings::Command    *command,
                  std::span<std::span<const char>> text_sources, std::span<std::string> text_storage, std::size_t &text_count) {
    switch (args->at(arg - 1).kind) {
        case Kind::number: {
            const double value = args->at(arg - 1).number();
            if (IsIntegerType(type) && FitsInteger(value)) {
                SetInteger(slot, value);
            } else {
                SetFloat(slot, value);
            }
            return;
        }
        case Kind::text: {
            std::size_t length = 0;
            const char *text = ReadText(args, arg, length);
            slot.type = RS_STR;
            auto &owned_text = text_storage[text_count];
            owned_text = NativeText(std::string_view(text, length));
            slot.val.s = owned_text.data();
            text_sources[text_count++] = std::span(owned_text.data(), owned_text.size() + 1);
            return;
        }
        case Kind::boolean:
            SetInteger(slot, args->at(arg - 1).truth() != 0 ? 1.0 : 0.0);
            return;
        case Kind::empty:

            if (type == luau_bindings::Type::String) {
                // No string, as retail reads the address 0.
                slot.type = RS_STR;
                slot.val.s = nullptr;
                return;
            }
            SetInteger(slot, 0.0);
            return;
        default: {
            const std::string label = command != nullptr ? CommandLabel(*command) : std::string("native command");
            const std::string message = std::format("argument {} of {} must be a number, string or boolean", arg, label);
            throw std::runtime_error(message);
        }
    }
}

/**
 *
 * Pushes a handler output onto the sequence stack as the value the script expects for its type.
 *
 */
void PushOutput(Values *args, const RS_STACKDATA &output, luau_bindings::Type type) {
    if (output.val.i == kUnwritten) {
        args->emplace_back();
        return;
    }
    switch (type) {
        case luau_bindings::Type::F32:
            args->emplace_back(static_cast<double>(output.val.f));
            return;
        case luau_bindings::Type::Unknown: {
            // Unknown outputs are told apart by their bits: a plausible float reads as a float, anything else as an integer.
            const float as_float = output.val.f;
            const float magnitude = std::fabs(as_float);
            const bool  plausible = std::isnormal(as_float) && magnitude >= 1e-6F && magnitude <= 1e7F;
            if (plausible || output.val.i == 0) {
                args->emplace_back(static_cast<double>(as_float));
            } else {
                args->emplace_back(static_cast<double>(output.val.i));
            }
            return;
        }
        case luau_bindings::Type::U32:
            args->emplace_back(static_cast<double>(static_cast<std::uint32_t>(output.val.i)));
            return;
        default:
            args->emplace_back(static_cast<double>(output.val.i));
            return;
    }
}

/**
 *
 * Returns the script running native calls, raising a sequence error when none is running.
 *
 */
CRunScript *ActiveScript() {
    if (current == nullptr) {
        throw std::runtime_error("native command called outside a script");
    }
    if (!dc2::script::ExecutionValid(current)) {
        throw std::runtime_error("script execution lifetime expired");
    }
    return current;
}

/**
 *
 * Clamps a sequence number into the int range a script result holds, mapping NaN to zero.
 *
 */
int ClampToInt(double value) {
    if (std::isnan(value)) {
        return 0;
    }
    return static_cast<int>(std::clamp(value, -2147483648.0, 2147483647.0));
}

/**
 *
 * Counts the parameters of a signature that take an input (In) or return an output (Out); an in-out parameter does both.
 *
 */
std::size_t CountParams(const luau_bindings::Signature &signature, luau_bindings::Direction direction) {
    return static_cast<std::size_t>(std::count_if(signature.params.begin(), signature.params.end(), [direction](const luau_bindings::Param &param) {
        return param.direction == direction || param.direction == luau_bindings::Direction::InOut;
    }));
}

/**
 *
 * Integer or float type a command variant gives its tagged parameters, or none for the catalogued types.
 *
 */
enum class Variant : unsigned char {
    Catalogued, /**< Every parameter keeps its catalogued type. */
    Int,        /**< Tagged parameters are integers. */
    Float,      /**< Tagged parameters are floats. */
};

/**
 *
 * Name suffix of a command variant, after the command's name and before any arity suffix.
 *
 */
std::string_view VariantSuffix(Variant variant) {
    switch (variant) {
        case Variant::Int:
            return "_int";
        case Variant::Float:
            return "_float";
        default:
            return "";
    }
}

/**
 *
 * Type a parameter takes in a variant: its catalogued type, or the variant's type for a tagged parameter.
 *
 */
luau_bindings::Type ParamType(const luau_bindings::Param &param, Variant variant) {
    if (!param.tagged || variant == Variant::Catalogued) {
        return param.type;
    }
    return variant == Variant::Float ? luau_bindings::Type::F32 : luau_bindings::Type::S32;
}

/**
 *
 * Reports whether a signature has a parameter whose integer or float type the call chooses.
 *
 */
bool HasTagged(const luau_bindings::Signature &signature) {
    return std::ranges::any_of(signature.params, &luau_bindings::Param::tagged);
}

// Optional replay evidence. Keep native slots and pointers out of the trace.
static void TraceCall(CRunScript *script, Values *args, std::string_view name, int number, int first) {
    auto      &instances = Instances();
    const auto it = instances.find(script);
    if (it == instances.end()) {
        return;
    }
    const auto &instance = *it->second;
    std::string line = std::format("timing call {} {} {} {} {}", replay_timing::TraceField(),
                                   instance.module, instance.running_no, number, name);
    for (int i = first; i <= int(args->size()); ++i) {
        if (args->at(i - 1).kind == Kind::number) {
            line += std::format(" {:.9g}", args->at(i - 1).number());
        } else {
            line += " _";
        }
    }
    std::fprintf(stderr, "%s\n", line.c_str());
}

/**
 *
 * Calls a native command with a signature's parameters, typed for a variant, returning its outputs to the script.
 *
 */
int CallTyped(Values *args, const luau_bindings::Command &command, const luau_bindings::Signature &signature, Variant variant) {
    const std::size_t param_count = signature.params.size();
    if (param_count > kMaxArguments) {
        const std::string message = std::format("{} takes more than {} arguments", CommandLabel(command), kMaxArguments);
        throw std::runtime_error(message);
    }
    std::array<RS_STACKDATA, kMaxArguments + 1>      slots{};
    std::array<RS_STACKDATA, kMaxArguments>          outputs{};
    std::array<luau_bindings::Type, kMaxArguments>   output_types{};
    std::array<std::span<const char>, kMaxArguments> text_sources{};
    std::array<std::string, kMaxArguments>           text_storage;
    std::size_t                                      text_count = 0;
    std::size_t                                      output_count = 0;
    bool                                             deferred = false;
    slots[0].type = RS_INT;
    slots[0].val.i = command.no;

    int next_arg = 1;
    for (std::size_t index = 0; index < param_count; ++index) {
        const luau_bindings::Param &param = signature.params[index];
        const luau_bindings::Type   type = ParamType(param, variant);
        RS_STACKDATA               &slot = slots[index + 1];
        if (param.direction == luau_bindings::Direction::In) {
            MarshalValue(args, next_arg++, type, slot, &command, text_sources, text_storage, text_count);
            continue;
        }
        if (param.deferred) {
            deferred = true;
            deferred_output.type = RS_INT;
            deferred_output.val.i = kUnwritten;
            slot.type = RS_PTR;
            slot.val.p = &deferred_output;
            continue;
        }
        // The output's tag is the variable's, which a tagged handler reads to choose what it writes. An in-out output
        // holds the variable's value, which the handler reads through the reference.
        RS_STACKDATA &output = outputs[output_count];
        if (param.direction == luau_bindings::Direction::InOut) {
            MarshalValue(args, next_arg++, type, output, &command, text_sources, text_storage, text_count);
        } else {
            output.type = type == luau_bindings::Type::F32 ? RS_FLOAT : RS_INT;
            output.val.i = kUnwritten;
        }
        output_types[output_count] = type;
        ++output_count;
        slot.type = RS_PTR;
        slot.val.p = &output;
    }

    CRunScript *script = ActiveScript();
    if (script->skip_wait != 0) {
        // Skip mode drops the call, so every output stays as the script left it.
        for (std::size_t index = 0; index < output_count; ++index) {
            args->emplace_back();
        }
        return static_cast<int>(output_count);
    }
    std::span<RS_STACKDATA>             writable = std::span(outputs).first(output_count);
    dc2::script::DeferredIntegerFactory factory = nullptr;
    if (deferred) {
        // The handler keeps the deferred slot, so it is the call's only writable output.
        if (output_count != 0) {
            const std::string message = std::format("{} mixes a deferred output with other outputs", CommandLabel(command));
            throw std::runtime_error(message);
        }
        ++deferred_generation;
        deferred_owner = script;
        writable = std::span(&deferred_output, 1);
        factory = CaptureDeferredOutput;
    }
    if (replay_timing::TracesScripts()) {
        TraceCall(script, args, command.name, command.no, 1);
    }
    script->ext(std::span(slots).first(param_count + 1), std::span(text_sources).first(text_count), writable, factory,
                nullptr);
    ActiveScript();

    for (std::size_t index = 0; index < output_count; ++index) {
        PushOutput(args, outputs[index], output_types[index]);
    }
    return static_cast<int>(output_count);
}

/**
 *
 * Calls a native command with every argument from a sequence index on, marshalled by its sequence type.
 *
 */
int CallGeneric(Values *args, int no, int first, const luau_bindings::Command *command) {
    const int count = std::max(0, int(args->size()) - first + 1);
    if (std::cmp_greater(count, kMaxArguments)) {
        const std::string message = std::format("native command called with more than {} arguments", kMaxArguments);
        throw std::runtime_error(message);
    }
    std::array<RS_STACKDATA, kMaxArguments + 1>      slots{};
    std::array<std::span<const char>, kMaxArguments> text_sources{};
    std::array<std::string, kMaxArguments>           text_storage;
    std::size_t                                      text_count = 0;
    slots[0].type = RS_INT;
    slots[0].val.i = no;
    for (int offset = 0; offset < count; ++offset) {
        MarshalValue(args, first + offset, luau_bindings::Type::Unknown,
                     slots[static_cast<std::size_t>(offset) + 1], command, text_sources, text_storage, text_count);
    }
    CRunScript *script = ActiveScript();
    if (script->skip_wait == 0) {
        if (replay_timing::TracesScripts()) {
            TraceCall(script, args, "generic", no, first);
        }
        script->ext(std::span(slots).first(static_cast<std::size_t>(count + 1)),
                    std::span(text_sources).first(text_count));
        ActiveScript();
    }
    return 0;
}

int CallCommand(Values *args, const luau_bindings::Command &command, Variant variant) {
    const auto                      count = static_cast<std::size_t>(int(args->size()));
    const luau_bindings::Signature *chosen = nullptr;
    std::size_t                     matches = 0;
    for (const luau_bindings::Signature &signature : command.signatures) {
        if (signature.values || CountParams(signature, luau_bindings::Direction::In) != count ||
            (variant != Variant::Catalogued && !HasTagged(signature))) {
            continue;
        }
        ++matches;
        if (chosen == nullptr || CountParams(signature, luau_bindings::Direction::Out) > CountParams(*chosen, luau_bindings::Direction::Out)) {
            chosen = &signature;
        }
    }
    // A value form answers only an input count that no catalogued signature takes, and only when it alone takes it.
    if (chosen == nullptr && variant == Variant::Catalogued) {
        const auto forms = std::ranges::count_if(command.signatures, [&](const luau_bindings::Signature &signature) {
            return signature.values && CountParams(signature, luau_bindings::Direction::In) == count;
        });
        if (forms == 1) {
            chosen = &*std::ranges::find_if(command.signatures, [&](const luau_bindings::Signature &signature) {
                return signature.values && CountParams(signature, luau_bindings::Direction::In) == count;
            });
        }
    }
    if (chosen == nullptr) {
        return CallGeneric(args, command.no, 1, &command);
    }
    if (matches > 1) {
        const std::string label = std::format("{}{}", CommandLabel(command), VariantSuffix(variant));
        if (ambiguous_commands.insert(label).second) {
            CT_LOG_WARN(Script, "sequence: {}: {} arguments match {} signatures; using the one with the most outputs", label, count, matches);
        }
    }
    return CallTyped(args, command, *chosen, variant);
}

int CallExt(Values *args) {
    const double number = args->at(0).number();
    if (!std::isfinite(number) || number < std::numeric_limits<int>::min() || number > std::numeric_limits<int>::max() || std::trunc(number) != number) {
        throw std::runtime_error("native command number is outside its integer range");
    }
    const int no = static_cast<int>(number);
    return CallGeneric(args, no, 2, nullptr);
}

int Sinf(Values *args) {
    args->emplace_back(static_cast<double>(std::sin(static_cast<float>(args->at(0).number()))));
    return 1;
}

/**
 *
 * cmath.cosf: the C library's single-precision cosine, which the interpreter's COS calls.
 *
 */
int Cosf(Values *args) {
    args->emplace_back(static_cast<double>(std::cos(static_cast<float>(args->at(0).number()))));
    return 1;
}

/**
 *
 * vmhost.skipping: whether the running script is in skip mode, running through its waits to the next skip end.
 *
 */
int VmHostSkipping(Values *args) {
    args->emplace_back(bool(ActiveScript()->skip_wait != 0 ? 1 : 0));
    return 1;
}

/**
 *
 * vmhost.skip_end: counts a skip end; when the script was skipping it leaves skip mode and returns true, telling the module to suspend.
 *
 */
int VmHostSkipEnd(Values *args) {
    CRunScript *script = ActiveScript();
    ++script->skip_end_count;
    const bool was_skipping = script->skip_wait != 0;
    script->skip_wait = 0;
    args->emplace_back(bool(was_skipping ? 1 : 0));
    return 1;
}

/**
 *
 * vmhost.used_item: the item the use item menu wrote when it exited, once, or nil when it wrote none.
 *
 */
int VmHostUsedItem(Values *args) {
    if (deferred_output.val.i == kUnwritten) {
        args->emplace_back();
    } else {
        args->emplace_back(deferred_output.val.i);
        deferred_output.val.i = kUnwritten;
    }
    return 1;
}

void RegisterCommand(Host &host, std::string prefix, const luau_bindings::Command &command, Variant variant) {
    const std::string name = std::format("{}{}", command.name, VariantSuffix(variant));
    for (const luau_bindings::Signature &signature : command.signatures) {
        if (variant != Variant::Catalogued && (signature.values || !HasTagged(signature))) {
            continue;
        }
        const std::string field = std::format("{}_{}{}", name, signature.argc, signature.values ? "v" : "");

        host[prefix + field] = [&command, &signature, variant](Values *args) { return CallTyped(args, command, signature, variant); };
    }
    host[prefix + name] = [&command, variant](Values *args) { return CallCommand(args, command, variant); };
}

const Host &Bindings() {
    static const Host installed = []() {
        Host host;
        host["print"] = Print;
        host["cmath.sinf"] = Sinf;
        host["cmath.cosf"] = Cosf;
        for (const luau_bindings::Kind &kind : luau_bindings::Kinds()) {

            auto prefix = std::string(kind.space) + ".";
            for (const luau_bindings::Command &command : kind.commands) {
                RegisterCommand(host, prefix, command, Variant::Catalogued);
                if (std::ranges::any_of(command.signatures, HasTagged)) {
                    RegisterCommand(host, prefix, command, Variant::Int);
                    RegisterCommand(host, prefix, command, Variant::Float);
                }
            }

            host[prefix + "call_command"] = CallExt;
            if (kind.space == "event") {
                // Command 567 uses a value for loading an interior NPC, but a
                // reference for querying burned parts. Keep the two ABIs distinct.
                host["event.georama_burn_state"] = [](Values *vm) {
                    using namespace luau_bindings;
                    static constexpr Param params[] = {{Direction::In, Type::S32}, {Direction::Out, Type::S32}};
                    static constexpr Signature query{2, false, params, false};
                    static constexpr Command command{"georama_burn_state", 567, {}};
                    vm->emplace_back(3);
                    return CallTyped(vm, command, query, Variant::Catalogued);
                };
                host["event.record_sphida_result"] = [](Values *vm) {
                    const int result = ClampToInt(vm->at(0).number());
                    switch (result) {
                        case 0:
                            dc2::events::Publish({.kind = dc2::events::Kind::SphedaLoss});
                            break;
                        case 1:
                            dc2::events::Publish({.kind = dc2::events::Kind::SphedaWin});
                            break;
                        case 2:
                            dc2::events::Publish({.kind = dc2::events::Kind::SphedaMedal});
                            break;
                        // The player can return to the ball for another stroke.
                        case 3:
                            dc2::events::Publish({.kind = dc2::events::Kind::SphedaUnfinished});
                            break;
                    }
                    return 0;
                };
                host["event.finny_crystal_count"] = [](Values *vm) {
                    vm->emplace_back(FinnyCrystalCount());
                    return 1;
                };
                host["event.expedition"] = [](Values *vm) {
                    const std::string_view op = vm->at(0).s.c_str();
                    const int              id = ClampToInt(vm->at(1).number());
                    const int              job = ClampToInt(vm->at(2).number());
                    auto                  *user = GetUserDataMan();
                    std::string            result;
                    if (user && party::Expeditions()) {
                        if (op == "offer" || op == "send") {
                            if (const auto *save = GetSaveData()) {
                                party::RefreshBoard(*user, save->day, save->now_time);
                            }
                        }
                        if (op.starts_with("text.") || op.starts_with("pose.")) {
                            result = party::Dialogue(op.substr(5), op.starts_with("pose."));
                        } else if (op == "coordinate") {
                            result = std::to_string(party::Coordinate(id));
                        } else if (op == "train" || op == "mine") {
                            const bool mine = op == "mine";
                            if (party::Query(GM_SPAWN, {id, mine ? 0 : job, mine ? job : 0, mine})[0] == 1) {
                                result = "yes";
                            }
                        } else if (op == "capacity") {
                            result = party::CanDispatch(*user) ? "open" : "full";
                        } else if (op == "model") {
                            if (auto path = dc2::assets::Resolve(dc2::assets::Coordinator, "npc")) {
                                result = *path;
                            } else {
                                result = datapacks::Asset("chara/expedition.gltf") ? "chara/expedition.gltf" : "chara/p00_07a.gltf";
                            }
                        } else if (op == "greeting") {
                            result = std::to_string(party::CoordinatorState(*user).Next());
                        } else if (op == "heard") {
                            party::CoordinatorState(*user).Acknowledge(id);
                        } else if (op == "bonus") {
                            result = std::to_string(party::AbsPercent(user));
                        } else if (op == "offer" && job >= 0 && job < 5) {
                            const auto offer = party::Offers(*user)[job];
                            if (offer != party::End) {
                                result = std::to_string(offer);
                            }
                        } else if (op == "option") {
                            if (const auto *reward = party::RewardAt(id, job)) {
                                result = reward->label;
                            }
                        } else if (op == "duration" && job >= party::Gather && job < party::End) {
                            result = std::to_string(party::jobs[job].floors);
                        } else if (op == "job" && job >= party::Gather && job < party::End) {
                            result = std::format("{} ({} floors)", party::jobs[job].name, party::jobs[job].floors);
                        } else if (id > 0 && id < party::count) {
                            auto      &member = user->party_chara[id - 1];
                            const auto role = party::Role(member);
                            if (member.status && !party::Active(member)) {
                                if ((op == "name" || (op == "idle" && role == party::Free)) && GetNPCName(id)) {
                                    result = GetNPCName(id);
                                } else if (op == "send" && job >= party::Gather && job < party::End) {
                                    if (party::Dispatch(*user, id, static_cast<party::Job>(job))) {
                                        dc2::events::Publish({.kind = dc2::events::Kind::ExpeditionSent, .companion = id, .job = job});
                                        result = "sent";
                                    }
                                } else if (role >= party::Gather) {
                                    const int left = member.unk_6[4];
                                    if (op == "away") {
                                        result = std::to_string(left);
                                    }
                                    if (op == "route") {
                                        result = std::to_string(role);
                                    }
                                    if (op == "status" && GetNPCName(id)) {
                                        result = std::format("{} - {}", GetNPCName(id), left ? std::to_string(left) + " left" : "Ready");
                                    }
                                    if (op == "collect" && !left) {
                                        const auto *reward = party::RewardAt(role, job);
                                        if (reward) {
                                            if (dc2::gameplay::CollectExpedition(*user, id, job)) {
                                                result = reward->label;
                                            } else {
                                                result = "full";
                                            }
                                        }
                                    }
                                }
                            }
                        }
                    }
                    vm->emplace_back(result.c_str());
                    return 1;
                };
                host["event.retry_sphida"] = [](Values *vm) {
                    auto *hole = GetSphidaPtr();
                    bool  ok = hole && dc2::sphida::current_tee.Retry(*hole);
                    if (ok) {
                        dc2::events::Publish({.kind = dc2::events::Kind::SphedaRetry});
                    }
                    vm->emplace_back(bool(ok));
                    return 1;
                };
                host["event.can_revisit_sphida"] = [](Values *vm) {
                    vm->emplace_back(bool(dc2::sphida::CanRevisit()));
                    return 1;
                };
                host["event.begin_sphida_revisit"] = [](Values *vm) {
                    vm->emplace_back(bool(dc2::sphida::BeginRevisit()));
                    return 1;
                };
                host["event.guaranteed_sphida_shot"] = [](Values *vm) {
                    const auto *hole = GetSphidaPtr();
                    vm->emplace_back(bool(hole && !hole->omake_mode && balance::Get().guaranteed_spheda));
                    return 1;
                };
                host["event.sphida_best"] = [](Values *vm) {
                    auto *hole = GetSphidaPtr();
                    int   shots = 0;
                    int   best = 0;
                    if (hole && !hole->omake_mode && dc2::sphida::current_tee.par > 0) {
                        if (vm->at(2).truth()) {
                            shots = dc2::sphida::current_tee.par - hole->par_count;
                        }
                        best = dc2::sphida::Best(PathsSaveRoot(), ClampToInt(vm->at(0).number()),
                                                 ClampToInt(vm->at(1).number()), balance::Get().guaranteed_spheda ? 0 : shots);
                    }
                    vm->emplace_back(shots);
                    vm->emplace_back(best);
                    return 2;
                };
                host["event.set_event_sprite_label"] = [](Values *vm) {
                    vm->emplace_back(bool(SetEventSpriteLabel(ClampToInt(vm->at(0).number()), vm->at(1).s.c_str(),
                                                              vm->size() < 3 ? -1 : ClampToInt(vm->at(2).number()))));
                    return 1;
                };
            }
        }
        host["vmhost.swing_window"] = [](Values *vm) {
            const auto swing = (dc2::script::gameplay::Swing{vm->at(0).number(), vm->at(1).number(),
                                                             vm->at(2).number(), vm->at(3).number(), native60::StepFraction()});
            if (int(vm->size()) == 4) {
                vm->emplace_back(bool(swing.CanChain()));
            } else {
                const auto impulse = swing.Impulse(vm->at(4).number());
                if (!impulse) {
                    return 0;
                }
                vm->emplace_back(*impulse);
            }
            return 1;
        };
        host["vmhost.delivery"] = [](Values *vm) {
            using namespace dc2::script::gameplay;
            const auto status = CheckDelivery(ClampToInt(vm->at(0).number()), ClampToInt(vm->at(1).number()));
            vm->emplace_back(status == Delivery::Cancelled ? "cancel" : status == Delivery::Accepted ? "accept"
                                                                                                     : "wrong");
            return 1;
        };
        host["vmhost.camera_behind"] = [](Values *vm) {
            const auto point = dc2::script::gameplay::Behind(float(vm->at(0).number()),
                                                             float(vm->at(1).number()), float(vm->at(2).number()));
            vm->emplace_back(point.x);
            vm->emplace_back(point.z);
            return 2;
        };
        host["vmhost.monster_chase"] = [](Values *vm) {
            vm->emplace_back(bool(dc2::ai::Chase(float(vm->at(0).number()), float(vm->at(1).number()),
                                                 float(vm->at(2).number()))));
            return 1;
        };
        host["vmhost.armor_intent"] = [](Values *vm) {
            const auto intent = dc2::ai::ArmorIntent(ClampToInt(vm->at(0).number()), float(vm->at(1).number()));
            vm->emplace_back(intent == dc2::ai::Intent::Enraged ? "enraged" : intent == dc2::ai::Intent::Engage ? "engage"
                                                                          : intent == dc2::ai::Intent::Roam     ? "roam"
                                                                                                                : "hold");
            return 1;
        };
        host["vmhost.flight_clearance"] = [](Values *vm) {
            vm->emplace_back(int(dc2::ai::CheckFlight(float(vm->at(0).number()), float(vm->at(1).number()),
                                                      float(vm->at(2).number()), float(vm->at(3).number()))));
            return 1;
        };
        host["vmhost.skipping"] = VmHostSkipping;
        host["vmhost.skip_end"] = VmHostSkipEnd;
        host["vmhost.used_item"] = VmHostUsedItem;
        host["vmhost.can_offer_plus"] = [](Values *vm) {
            vm->emplace_back(bool(campaign::CanOfferPlus()));
            return 1;
        };
        host["vmhost.create_plus"] = [](Values *vm) {
            vm->emplace_back(campaign::CreatePlusAfterCredits());
            return 1;
        };
        host["vmhost.step_fraction"] = [](Values *vm) {
            vm->emplace_back(native60::StepFraction());
            return 1;
        };
        host["vmhost.gun_timing"] = [](Values *vm) {
            const auto gun = balance::GunFor(ClampToInt(vm->at(0).number()));
            vm->emplace_back(gun.interval);
            vm->emplace_back(gun.recovery);
            return 2;
        };
        host["vmhost.instant_spells"] = [](Values *vm) {
            vm->emplace_back(bool(balance::Get().instant_cast));
            return 1;
        };
        host["vmhost.dialogue_auto_delay"] = [](Values *vm) {
            const int window = ClampToInt(vm->at(0).number());
            if (window < 0 || !ConfigGet().dialogue_auto_advance) {
                return 0;
            }
            auto *message = GetEventMessage(window);
            if (message == nullptr) {
                return 0;
            }
            const int state = message->State();
            if (state != CLSMES_SHOWN && state != CLSMES_PAGE_WAIT) {
                return 0;
            }
            const int  characters = std::max(0, message->reveal_num - message->page_top);
            const bool finished_voice = vm->at(1).truth() != 0 && state == CLSMES_SHOWN;
            const auto seconds = dc2::script::gameplay::DialogueSeconds(ConfigGet().dialogue_auto_advance,
                                                                        message->select >= 0, characters, finished_voice);
            if (!seconds) {
                return 0;
            }
            vm->emplace_back(*seconds / native60::AuthoredStepSeconds());
            return 1;
        };
        host["vmhost.authored_tick"] = [](Values *vm) {
            vm->emplace_back(bool(authored_tick_override ? *authored_tick_override : event_clock::IntegerStepDue()));
            return 1;
        };

        return host;
    }();
    return installed;
}

std::shared_ptr<Instance> OwnedInstance(const CRunScript *script) {
    if (script == nullptr) {
        return nullptr;
    }
    auto      &instances = Instances();
    const auto found = instances.find(script);
    if (found == instances.end() || found->second->program != static_cast<const void *>(script->prog)) {
        return nullptr;
    }
    return found->second;
}

/**
 *
 * Names the script field that holds a program's handler: setup for negative numbers, else the kind's name for the number.
 *
 */
std::optional<std::string_view> ProgramName(const Instance &instance, int no) {
    if (no < 0) {
        return "setup";
    }
    if (instance.kind == nullptr) {
        return std::nullopt;
    }
    const auto found = std::ranges::find(instance.kind->programs, no, &luau_bindings::Program::no);
    if (found == instance.kind->programs.end()) {
        return std::nullopt;
    }
    return found->name;
}

/**
 *
 * Labels a program's handler for diagnostics, by its name when it has one.
 *
 */
std::string HandlerLabel(const Instance &instance, int no) {
    const std::optional<std::string_view> name = ProgramName(instance, no);
    if (!name) {
        return std::format("program {}", no);
    }
    return std::format("{} ({})", *name, no);
}

Value FindHandler(const Instance &instance, int no) {
    auto &table = instance.runner.exports.object();
    if (auto name = ProgramName(instance, no)) {
        auto value = table.get(std::string(*name));
        if (value.kind == Kind::handler) {
            return value;
        }
    }
    return table.get(no);
}

void Step(CRunScript *script, Instance &instance) {
    CurrentGuard guard(script);
    auto        &runner = instance.runner;
    instance.wait_elapsed = 0;
    bool failed = false;
    try {
        runner.step(budget);
    } catch (const std::exception &e) {
        failed = true;
        runner.suspended = false;
        if (dc2::script::ExecutionValid(script) && !(script->skip_wait && std::string_view(e.what()) == "sequence interrupted")) {
            CT_LOG_ERROR(Script, "sequence: {}:{} {}: {}", instance.module, runner.line, instance.running_no, e.what());
        }
    }
    if (!dc2::script::ExecutionValid(script)) {
        instance.broken = true;
        return;
    }
    instance.waiting_for_field = runner.suspended && runner.field;
    if (replay_timing::TracesScripts()) {
        std::fprintf(stderr, "timing resume %d %s %d %s\n", replay_timing::TraceField(),
                     instance.module.c_str(), instance.running_no, runner.suspended ? (runner.field ? "field" : "plain") : failed ? "interrupt"
                                                                                                                                  : "complete");
    }
    if (!runner.suspended) {
        script->end = 1;
        if (!failed) {
            script->result = runner.output.kind == Kind::number ? ClampToInt(runner.output.n) : 0;
        }
    }
}

std::optional<int32_t> Integer(const Value &v) {
    if (v.kind != Kind::number || v.n != std::trunc(v.n) || v.n < INT32_MIN || v.n > INT32_MAX) {
        return {};
    }
    return int32_t(v.n);
}

int Dense(const Value &v) {
    int n = v.object().length();
    if (size_t(n) != v.object().fields.size()) {
        throw std::runtime_error("sparse argument array");
    }
    return n;
}
} // namespace

namespace luau_runtime {

std::string MakeHandle(std::string_view module) {
    const std::size_t unpadded = kHandleTextOffset + module.size() + 1;
    const std::size_t padded = (unpadded + kHandleAlignment - 1) / kHandleAlignment * kHandleAlignment;
    std::string       handle(padded, '\0');
    const auto        length = static_cast<std::uint32_t>(module.size());
    std::memcpy(handle.data(), kHandleMagic.data(), kHandleMagic.size());
    std::memcpy(handle.data() + kHandleLengthOffset, &length, sizeof length);
    std::memcpy(handle.data() + kHandleTextOffset, module.data(), module.size());
    return handle;
}

std::optional<std::string> HandleModule(std::span<const char> program) {
    if (program.size() < kHandleTextOffset + 1 ||
        std::memcmp(program.data(), kHandleMagic.data(), kHandleMagic.size()) != 0) {
        return std::nullopt;
    }
    std::uint32_t length = 0;
    std::memcpy(&length, program.data() + kHandleLengthOffset, sizeof length);
    if (length >= program.size() - kHandleTextOffset || program[kHandleTextOffset + length] != '\0') {
        return std::nullopt;
    }
    return std::string(program.data() + kHandleTextOffset, length);
}

std::optional<std::string> ModuleForScript(std::string_view key) {
    if (!key.ends_with(".stb")) {
        return std::nullopt;
    }
    std::string module(key.substr(0, key.size() - std::string_view(".stb").size()));
    if (KindForModule(module) == nullptr) {
        return std::nullopt;
    }
    EnsureIndex();
    if (!modules.contains(module)) {
        return std::nullopt;
    }
    return module;
}

std::optional<std::vector<EventArgAction>> ReadEventArgData(std::string_view module) {

    try {
        Host   none;
        Runner reader(none, ReadProgram);
        reader.init(ReadProgram(std::string(module)), budget);
        std::vector<EventArgAction> actions;
        int                         count = Dense(reader.exports);
        for (int i = 1; i <= count; ++i) {
            auto &entry = reader.exports.object().get(i).object();
            auto  command = Integer(entry.get("command"));
            if (!command) {
                return {};
            }
            auto                       args = entry.get("args");
            int                        argc = Dense(args);
            std::vector<EventArgValue> values;
            for (int j = 1; j <= argc; ++j) {
                auto &arg = args.object().get(j).object();
                auto  type = arg.get("type").s;
                auto  v = arg.get("value");
                if (type == "int" && Integer(v)) {
                    values.emplace_back(*Integer(v));
                } else if (type == "float" && v.kind == Kind::number) {
                    values.emplace_back(float(v.n));
                } else if (type == "string" && v.kind == Kind::text) {
                    values.emplace_back(v.s);
                } else {
                    return {};
                }
            }
            actions.push_back({*command, std::move(values)});
        }
        return actions;
    } catch (const std::exception &e) {
        CT_LOG_ERROR(Script, "sequence: {}: {}", module, e.what());
        return {};
    }
}

void Load(CRunScript *script, std::string_view module) {
    Instances().erase(script);
    auto instance = std::make_shared<Instance>();
    instance->module = std::string(module);
    instance->program = script->prog;
    instance->kind = KindForModule(instance->module);
    Instances()[script] = instance;

    CurrentGuard guard(script);
    try {
        instance->runner.init(ReadProgram(instance->module), budget);
    } catch (const std::exception &e) {
        instance->broken = true;
        CT_LOG_ERROR(Script, "sequence: {}:{}: {}", module, instance->runner.line, e.what());
    }
    // As retail's load, this keeps the end and skip flags: a script that loads another and ends, leaving no program to
    // start, ends the event.
    script->pc = nullptr;
}

bool Owns(const CRunScript *script) {
    return OwnedInstance(script) != nullptr;
}

void BindStorage(CRunScript *script, dc2::memory::ArenaBuffer anchor,
                 std::optional<dc2::memory::ArenaBuffer> controller) {
    auto      &instances = Instances();
    const auto found = instances.find(script);
    if (found != instances.end()) {
        found->second->storage_anchor = anchor;
        found->second->controller_anchor = controller;
    }
}

void Forget(CRunScript *script) {
    if (script == deferred_owner) {
        ++deferred_generation;
        deferred_output.val.i = kUnwritten;
        deferred_owner = nullptr;
    }
    Instances().erase(script);
}

int Run(CRunScript *script, int no) {
    if (CurrentGuard::Contains(script) || !dc2::script::ExecutionValid(script)) {
        return -1;
    }
    const std::shared_ptr<Instance> instance = OwnedInstance(script);
    if (!instance || instance->broken) {
        CT_LOG_TRACE(Script, "sequence: program {} has no loaded module", no);
        return -1;
    }

    auto handler = FindHandler(*instance, no);
    bool exists = handler.kind == Kind::handler;
    if (!exists) {
        if (missing_programs.insert(std::format("{}#{}", instance->module, no)).second) {
            CT_LOG_WARN(Script, "sequence: {}: no handler {}", ScriptLabel(instance->module), HandlerLabel(*instance, no));
        }
        return -1;
    }

    instance->runner.start(handler);
    instance->running_no = no;

    script->end = 0;
    script->result = 0;
    script->skip_wait = 0;
    script->skip_end_count = 0;
    Step(script, *instance);
    if (!dc2::script::ExecutionValid(script)) {
        return -1;
    }
    return script->end != 0 ? 0 : 1;
}

void Resume(CRunScript *script) {
    if (CurrentGuard::Contains(script) || !dc2::script::ExecutionValid(script)) {
        return;
    }
    const std::shared_ptr<Instance> instance = OwnedInstance(script);
    if (!instance || instance->broken || !instance->runner.suspended) {
        return;
    }
    Step(script, *instance);
}

bool ResumeField(CRunScript *script) {
    const auto instance = OwnedInstance(script);
    if (!instance || !instance->waiting_for_field) {
        return false;
    }

    Resume(script);
    return true;
}

bool ResumeOnField(CRunScript *script, float elapsed, bool authored_tick) {
    const auto instance = OwnedInstance(script);
    if (!instance) {
        return false;
    }
    if (CurrentGuard::Contains(script) || !dc2::script::ExecutionValid(script) || script->end != 0 ||
        instance->broken || !instance->runner.suspended) {
        return true;
    }
    if (!instance->waiting_for_field) {
        instance->wait_elapsed += elapsed;
        if (instance->wait_elapsed < 1.0f) {
            return true;
        }
    }

    struct RestoreTick {
        std::optional<bool> previous;

        ~RestoreTick() { authored_tick_override = previous; }
    } restore{std::exchange(authored_tick_override, authored_tick)};

    Resume(script);
    return true;
}

void Skip(CRunScript *script) {
    script->skip_wait = 1;
    Resume(script);
}

bool HasProgram(const CRunScript *script, int no) {
    const std::shared_ptr<Instance> instance = OwnedInstance(script);
    if (!instance || instance->broken || no < 0) {
        return false;
    }

    return FindHandler(*instance, no).kind == Kind::handler;
}

void SetScriptsRoot(const std::filesystem::path &root) {
    if (root.empty()) {
        root_override.reset();
    } else {
        root_override = root;
    }
    modules.clear();
    programs.clear();
    modules_indexed = false;
}

void SetInterruptBudget(std::int64_t interrupts) {
    budget = std::max<std::int64_t>(interrupts, 1);
}

void Shutdown() {
    Instances().clear();

    programs.clear();
    modules.clear();
    modules_indexed = false;
}
} // namespace luau_runtime
