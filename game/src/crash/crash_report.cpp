// The report writer: runs on its own thread once a crash has been captured.

#include <cpptrace/basic.hpp>
#include <platform/paths.hpp>

#include <algorithm>
#include <array>
#include <atomic>
#include <cctype>
#include <chrono>
#include <cstdlib>
#include <cstring>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>
#include <span>
#include <sstream>
#include <string>
#include <system_error>
#include <vector>

#include "crash/crash_capture.hpp"
#include "crash/crash_detail.hpp"
#include "crash/mod_snapshot.hpp"
#include "log/log.hpp"



#ifndef CT_CRASH_BUILD_TYPE
#define CT_CRASH_BUILD_TYPE ""
#endif

namespace {

using crash_detail::Capture;
using crash_detail::Text;

// Where this file sits in the source tree tells the tree's root, which symbolised paths are shown relative to.
constexpr std::string_view SourceRoot() {
    constexpr std::string_view file = __FILE__;
    constexpr std::string_view tail = "game/src/crash/crash_report.cpp";
    if (file.size() < tail.size()) {
        return {};
    }
    return file.substr(0, file.size() - tail.size());
}

/**
 * Stores the paths and privacy roots for one crash report bundle.
 */
struct Bundle {
    bool                      ready = false;   /**< Indicates configured bundle paths. */
    std::string               crashes_dir;     /**< UTF-8 path to the crash directory. */
    std::string               dir;             /**< UTF-8 path to the current bundle. */
    std::string               report;          /**< UTF-8 path to the report file. */
    std::filesystem::path     crashes_path;    /**< Filesystem path to the crash directory. */
    std::filesystem::path     dir_path;        /**< Filesystem path to the current bundle. */
    std::filesystem::path     report_path;     /**< Filesystem path to the report file. */
    std::filesystem::path     last_crash_path; /**< Filesystem path to the previous crash notice. */
    std::filesystem::path     config_path;     /**< Filesystem path to the game configuration. */
    crash_detail::RedactRoots roots;           /**< Private paths replaced in report content. */
};

Bundle            g_bundle;                    /**< Destination and paths for a crash bundle. */
std::string       g_build_id;                  /**< Identifier of the running executable. */
std::atomic<bool> g_exiting{false};            /**< Indicates that static destruction has begun. */
char              g_session_fallback[24] = {}; /**< Session identifier used before logging starts. */

HANDLE g_report = INVALID_HANDLE_VALUE; /**< Handle of the active report file. */

char g_scratch[16 * 1024]; /**< Scratch buffer used while writing report sections. */

void WriteTo(std::string_view text, bool to_stderr) {
    HANDLE handle = to_stderr ? GetStdHandle(STD_ERROR_HANDLE) : g_report;
    if (handle == INVALID_HANDLE_VALUE || handle == nullptr) {
        return;
    }
    while (!text.empty()) {
        DWORD written = 0;
        if (!WriteFile(handle, text.data(), static_cast<DWORD>(std::min<std::size_t>(text.size(), 1 << 20)), &written, nullptr) ||
            written == 0) {
            return;
        }
        text.remove_prefix(written);
    }
}

bool ReportOpen() {
    return g_report != INVALID_HANDLE_VALUE;
}

// Without a bundle the report goes to stderr whole.
void Emit(std::string_view text) {
    WriteTo(text, !ReportOpen());
}

void Emit(const Text &text) {
    Emit(text.View());
}

bool MakeDirectory(const std::filesystem::path &path) {
    return CreateDirectoryW(path.c_str(), nullptr) != 0 || GetLastError() == ERROR_ALREADY_EXISTS;
}

void OpenReport() {
    if (!g_bundle.ready || !MakeDirectory(g_bundle.crashes_path) || !MakeDirectory(g_bundle.dir_path)) {
        return;
    }
    g_report = CreateFileW(g_bundle.report_path.c_str(), GENERIC_WRITE, FILE_SHARE_READ, nullptr, CREATE_ALWAYS,
                           FILE_ATTRIBUTE_NORMAL, nullptr);
}

void CloseReport() {
    if (g_report != INVALID_HANDLE_VALUE) {
        FlushFileBuffers(g_report);
        CloseHandle(g_report);
        g_report = INVALID_HANDLE_VALUE;
    }
}

std::string_view Session() {
    const std::string_view session = LogSessionId();
    return session.empty() ? std::string_view(g_session_fallback) : session;
}

void FormatTimeUtc(Text &out) {
    int year = 0;
    int month = 0;
    int day = 0;
    int hour = 0;
    int minute = 0;
    int second = 0;
    SYSTEMTIME now;
    GetSystemTime(&now);
    year = now.wYear;
    month = now.wMonth;
    day = now.wDay;
    hour = now.wHour;
    minute = now.wMinute;
    second = now.wSecond;
    auto two = [&](int value) {
        out.Put(static_cast<char>('0' + value / 10 % 10)).Put(static_cast<char>('0' + value % 10));
    };
    out.Dec(year).Put('-');
    two(month);
    out.Put('-');
    two(day);
    out.Put('T');
    two(hour);
    out.Put(':');
    two(minute);
    out.Put(':');
    two(second);
    out.Put('Z');
}

std::string_view ExceptionName(const Capture &capture) {
    switch (capture.exception_code) {
        case EXCEPTION_ACCESS_VIOLATION:
            return "EXCEPTION_ACCESS_VIOLATION";
        case EXCEPTION_ARRAY_BOUNDS_EXCEEDED:
            return "EXCEPTION_ARRAY_BOUNDS_EXCEEDED";
        case EXCEPTION_BREAKPOINT:
            return "EXCEPTION_BREAKPOINT";
        case EXCEPTION_DATATYPE_MISALIGNMENT:
            return "EXCEPTION_DATATYPE_MISALIGNMENT";
        case EXCEPTION_FLT_DIVIDE_BY_ZERO:
            return "EXCEPTION_FLT_DIVIDE_BY_ZERO";
        case EXCEPTION_FLT_INVALID_OPERATION:
            return "EXCEPTION_FLT_INVALID_OPERATION";
        case EXCEPTION_ILLEGAL_INSTRUCTION:
            return "EXCEPTION_ILLEGAL_INSTRUCTION";
        case EXCEPTION_IN_PAGE_ERROR:
            return "EXCEPTION_IN_PAGE_ERROR";
        case EXCEPTION_INT_DIVIDE_BY_ZERO:
            return "EXCEPTION_INT_DIVIDE_BY_ZERO";
        case EXCEPTION_INT_OVERFLOW:
            return "EXCEPTION_INT_OVERFLOW";
        case EXCEPTION_PRIV_INSTRUCTION:
            return "EXCEPTION_PRIV_INSTRUCTION";
        case EXCEPTION_STACK_OVERFLOW:
            return "EXCEPTION_STACK_OVERFLOW";
        case 0xC0000374:
            return "STATUS_HEAP_CORRUPTION";
        case 0xC0000409:
            return "STATUS_STACK_BUFFER_OVERRUN";
        default:
            return "exception";
    }
}


std::string_view AccessVerb(int access) {
    switch (access) {
        case 1:
            return " writing ";
        case 8:
            return " executing ";
        default:
            return " reading ";
    }
}

// One line saying what happened, for the report, stderr and the dialog.
void FormatSummary(Text &out, const Capture &capture) {
    if (capture.is_fault) {
        out.Put(ExceptionName(capture));
        if (capture.exception_code == EXCEPTION_ACCESS_VIOLATION) {
            out.Put(AccessVerb(capture.access)).Pointer(capture.fault_address);
        } else {
            out.Put(" (0x").Hex(capture.exception_code, 8).Put(") at ").Pointer(capture.fault_address);
        }
        return;
    }
    out.Put(crash_detail::CrashKindName(capture.kind)).Put(": ").Put(std::string_view(capture.message, capture.message_length));
}

// --- Raw frames ----------------------------------------------------------------------------------

bool Readable(std::uint64_t address) {
    MEMORY_BASIC_INFORMATION info;
    // NOLINTNEXTLINE(performance-no-int-to-ptr): a code or stack address from the unwinder
    if (VirtualQuery(reinterpret_cast<const void *>(address), &info, sizeof(info)) == 0) {
        return false;
    }
    constexpr DWORD readable = PAGE_READONLY | PAGE_READWRITE | PAGE_WRITECOPY | PAGE_EXECUTE_READ | PAGE_EXECUTE_READWRITE | PAGE_EXECUTE_WRITECOPY;
    return info.State == MEM_COMMIT && (info.Protect & readable) != 0 && (info.Protect & PAGE_GUARD) == 0;
}

// Walks the crashed thread's stack from its saved context with the images' unwind tables.
void UnwindContext(Capture &capture) {
    CONTEXT     context = capture.context;
    int         skip = capture.context_skip;
    std::size_t n = 0;
    for (int depth = 0; depth < 512 && n < crash_detail::kMaxFrames; depth++) {
#if defined(_M_ARM64) || defined(__aarch64__)
        DWORD64 &pc = context.Pc;
        DWORD64 &sp = context.Sp;
#else
        DWORD64 &pc = context.Rip;
        DWORD64 &sp = context.Rsp;
#endif
        if (pc == 0 || !Readable(sp)) {
            break;
        }
        const bool exact = depth == 0 && capture.context_exact;
        if (skip > 0) {
            skip--;
        } else {
            capture.frames[n++] = exact ? pc : pc - 1;
        }
        const DWORD64 previous_pc = pc;
        const DWORD64 previous_sp = sp;
        DWORD64       image_base = 0;
        if (PRUNTIME_FUNCTION function = RtlLookupFunctionEntry(pc, &image_base, nullptr); function != nullptr) {
            void   *handler_data = nullptr;
            DWORD64 establisher = 0;
            RtlVirtualUnwind(UNW_FLAG_NHANDLER, image_base, pc, function, &context, &handler_data, &establisher, nullptr);
        } else {
#if defined(_M_ARM64) || defined(__aarch64__)
            pc = context.Lr;
#else
            // NOLINTNEXTLINE(performance-no-int-to-ptr): a code or stack address from the unwinder
            pc = *reinterpret_cast<const DWORD64 *>(sp);
            sp += 8;
#endif
        }
        if (pc == previous_pc && sp == previous_sp) {
            break;
        }
    }
    capture.frame_count = n;
}

// The module holding address: its file name (not its path) and load base.
std::string_view ModuleFor(std::uint64_t address, std::span<char, 260> name, std::uint64_t &base) {
    base = 0;
    HMODULE module = nullptr;
    if (!GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                            // NOLINTNEXTLINE(performance-no-int-to-ptr): a code address from the unwinder
                            reinterpret_cast<LPCWSTR>(address), &module)) {
        return {};
    }
    wchar_t     path[MAX_PATH];
    const DWORD length = GetModuleFileNameW(module, path, MAX_PATH);
    if (length == 0) {
        return {};
    }
    const wchar_t *file = path;
    for (DWORD i = 0; i < length; i++) {
        if (path[i] == L'\\' || path[i] == L'/') {
            file = path + i + 1;
        }
    }
    const int written = WideCharToMultiByte(CP_UTF8, 0, file, static_cast<int>(path + length - file), name.data(),
                                            static_cast<int>(name.size()), nullptr, nullptr);
    base = reinterpret_cast<std::uintptr_t>(module);
    return {name.data(), static_cast<std::size_t>(std::max(written, 0))};
}

// --- Sections ------------------------------------------------------------------------------------

void WriteHeader(const Capture &capture) {
    char              frame_text[crash_detail::kSlotSize + 1] = {};
    const std::size_t frame_length = crash_detail::ContextRead(CrashKey::Frame, std::span<char, crash_detail::kSlotSize>(frame_text, crash_detail::kSlotSize));
    long long         frame = -1;
    if (frame_length > 0) {
        frame = std::strtoll(frame_text, nullptr, 10);
    }
    char time_buffer[32];
    Text time(time_buffer, sizeof(time_buffer));
    FormatTimeUtc(time);
    const crash_detail::HeaderInfo info{
        .kind = crash_detail::CrashKindName(capture.kind),
        .session = Session(),
        .build_id = g_build_id,
        .build_type = CT_CRASH_BUILD_TYPE,
        .platform = crash_detail::PlatformName(),
        .time_utc = time.View(),
        .frame = frame,
    };
    Text out(g_scratch, sizeof(g_scratch));
    crash_detail::FormatHeader(out, info);
    Emit(out);
}

void WriteException(const Capture &capture) {
    Text out(g_scratch, sizeof(g_scratch));
    out.Put("\n== exception ==\n");
    FormatSummary(out, capture);
    out.Put('\n');
    if (capture.is_fault && capture.message_length > 0) {
        out.Put("message: ").Put(std::string_view(capture.message, capture.message_length)).Put('\n');
    }
    out.Put("thread: ").Dec(static_cast<long long>(capture.thread_id));
    if (capture.main_thread) {
        out.Put(" (main)");
    } else if (capture.log_backend_thread) {
        out.Put(" (log backend)");
    }
    out.Put('\n');
    if (capture.register_count > 0) {
        out.Put("\n== registers ==\n");
        for (std::size_t i = 0; i < capture.register_count; i++) {
            const std::string_view name = capture.register_names[i];
            out.Put(name);
            for (std::size_t pad = name.size(); pad < 7; pad++) {
                out.Put(' ');
            }
            out.Pointer(capture.register_values[i]).Put((i % 4 == 3 || i + 1 == capture.register_count) ? '\n' : ' ');
        }
    }
    Emit(out);
}

void WriteContext() {
    Text out(g_scratch, sizeof(g_scratch));
    out.Put("\n== game state ==\n");
    for (std::size_t i = 0; i < static_cast<std::size_t>(CrashKey::Count); i++) {
        const auto        key = static_cast<CrashKey>(i);
        char              value[crash_detail::kSlotSize];
        const std::size_t length = crash_detail::ContextRead(key, value);
        out.Put(crash_detail::CrashKeyName(key)).Put(": ").Put(length > 0 ? std::string_view(value, length) : "-").Put('\n');
    }
    const auto list = [&](std::string_view label, const crash_detail::ModSnapshot &snapshot) {
        out.Put(label);
        snapshot.Read([&](std::string_view text) noexcept { out.Put(text); });
        out.Put('\n');
    };
    list("packs (load order): ", crash_detail::active_packs);
    list("plugins (load order): ", crash_detail::active_plugins);
    list("starting plugin: ", crash_detail::starting_plugin);
    Emit(out);
}

void WriteRawFrames(const Capture &capture) {
    Text out(g_scratch, sizeof(g_scratch));
    out.Put("\n== raw frames ==\n");
    for (std::size_t i = 0; i < capture.frame_count; i++) {
        char                   name_buffer[260];
        std::uint64_t          base = 0;
        const std::string_view name = ModuleFor(capture.frames[i], name_buffer, base);
        out.Put('#').Dec(static_cast<long long>(i));
        if (i < 10) {
            out.Put(' ');
        }
        out.Put(' ');
        if (name.empty()) {
            out.Put("??+0x").Hex(capture.frames[i]);
        } else {
            out.Put(name).Put("+0x").Hex(capture.frames[i] - base);
        }
        out.Put('\n');
        if (out.View().size() > sizeof(g_scratch) - 512) {
            Emit(out);
            out.Clear();
        }
    }
    Emit(out);
}

void PutJsonString(Text &out, std::string_view text) {
    out.Put('"');
    for (const char c : text) {
        if (c == '"' || c == '\\') {
            out.Put('\\').Put(c);
        } else if (static_cast<unsigned char>(c) < 0x20) {
            out.Put("\\u00").Hex(static_cast<unsigned char>(c), 2);
        } else {
            out.Put(c);
        }
    }
    out.Put('"');
}

// crashes/last_crash.json names the newest bundle for the next launch's notice.
void WriteLastCrash(const Capture &capture, bool notified) {
    if (!g_bundle.ready) {
        return;
    }
    static char buffer[4096];
    Text        out(buffer, sizeof(buffer));
    char        summary_buffer[1200];
    Text        summary(summary_buffer, sizeof(summary_buffer));
    FormatSummary(summary, capture);
    out.Put("{\n  \"session\": ");
    PutJsonString(out, Session());
    out.Put(",\n  \"kind\": ");
    PutJsonString(out, crash_detail::CrashKindName(capture.kind));
    out.Put(",\n  \"summary\": ");
    PutJsonString(out, summary.View());
    out.Put(",\n  \"bundle\": ");
    PutJsonString(out, g_bundle.dir);
    out.Put(",\n  \"report\": ");
    PutJsonString(out, g_bundle.report);
    out.Put(",\n  \"notified\": ").Put(notified ? "true" : "false").Put("\n}\n");
    HANDLE file = CreateFileW(g_bundle.last_crash_path.c_str(), GENERIC_WRITE, 0, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (file != INVALID_HANDLE_VALUE) {
        DWORD written = 0;
        WriteFile(file, out.View().data(), static_cast<DWORD>(out.View().size()), &written, nullptr);
        CloseHandle(file);
    }
}

std::string DisplaySourcePath(std::string_view file) {
    std::string path(file);
    std::ranges::replace(path, '\\', '/');
    std::string root(SourceRoot());
    std::ranges::replace(root, '\\', '/');
    if (!root.empty() && path.size() > root.size()) {
        const bool match = std::equal(root.begin(), root.end(), path.begin(), [](char a, char b) {
            return std::tolower(static_cast<unsigned char>(a)) == std::tolower(static_cast<unsigned char>(b));
        });
        if (match) {
            return path.substr(root.size());
        }
    }
    return crash_detail::RedactPath(path, g_bundle.roots);
}

void WriteSymbolised(const Capture &capture) {
    std::string out = "\n== stack trace ==\n";
    if (g_exiting.load(std::memory_order_acquire)) {
        Emit(out + "skipped: the process was exiting; tools/crash/symbolize.py resolves the raw frames\n");
        return;
    }
    try {
        cpptrace::raw_trace raw;
        const auto          frames = std::span(capture.frames).first(capture.frame_count);
        raw.frames.assign(frames.begin(), frames.end());
        const cpptrace::stacktrace trace = crash_detail::ResolveFrames(raw, [](const cpptrace::raw_trace &unique) { return unique.resolve(); });
        std::size_t                index = 0;
        for (const cpptrace::stacktrace_frame &frame : trace.frames) {
            out += frame.is_inline ? "    " : std::format("#{:<3}", index);
            out += frame.symbol.empty() ? std::string("??") : frame.symbol;
            if (!frame.filename.empty()) {
                out += " at ";
                out += DisplaySourcePath(frame.filename);
                if (frame.line.has_value()) {
                    out += std::format(":{}", frame.line.value());
                }
            }
            out += frame.is_inline ? " (inlined)\n" : "\n";
            if (!frame.is_inline) {
                index++;
            }
        }
    } catch (const std::exception &error) {
        out += std::format("symbolisation failed: {}\n", error.what());
    }
    Emit(out);
}

void WriteEnvironment() {
    std::string out = "\n== environment ==\n";
    if (wchar_t *block = GetEnvironmentStringsW(); block != nullptr) {
        for (const wchar_t *entry = block; *entry != L'\0'; entry += std::wcslen(entry) + 1) {
            if (std::wcsncmp(entry, L"DC2_", 4) == 0) {
                out += crash_detail::RedactPath(PathsDisplay(std::filesystem::path(entry)), g_bundle.roots) + "\n";
            }
        }
        FreeEnvironmentStringsW(block);
    }
    Emit(out);
}

void CopyLog(const Capture &capture) {
    std::string out = "\n== log ==\n";
    if (capture.log_backend_thread) {
        out += "not flushed: the log backend thread crashed\n";
    } else if (!LogFlushForCrash(std::chrono::milliseconds(2000))) {
        out += "flush incomplete\n";
    }
    const std::filesystem::path &log = LogFilePath();
    if (log.empty()) {
        out += "no session log file\n";
    } else if (!g_bundle.ready) {
        out += crash_detail::RedactPath(PathsDisplay(log), g_bundle.roots) + "\n";
    } else {
        // A copy, not a move: the backend still holds the file open.
        std::error_code error;
        std::filesystem::copy_file(log, g_bundle.dir_path / "darkchronicle.log", std::filesystem::copy_options::overwrite_existing, error);
        out += error ? std::format("copy failed: {}\n", error.message()) : std::string("darkchronicle.log\n");
    }
    Emit(out);
}

void CopyConfig() {
    if (!g_bundle.ready) {
        return;
    }
    std::ifstream input(g_bundle.config_path, std::ios::binary);
    if (!input) {
        return;
    }
    std::ostringstream contents;
    contents << input.rdbuf();
    std::ofstream output(g_bundle.dir_path / "config.json", std::ios::binary | std::ios::trunc);
    output << crash_detail::RedactPath(contents.str(), g_bundle.roots);
}

std::string ReadBuildId() {
    const auto                 *base = reinterpret_cast<const std::uint8_t *>(GetModuleHandleW(nullptr));
    const auto                 *dos = reinterpret_cast<const IMAGE_DOS_HEADER *>(base);
    const auto                 *nt = reinterpret_cast<const IMAGE_NT_HEADERS *>(base + dos->e_lfanew);
    const IMAGE_DATA_DIRECTORY &directory = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_DEBUG];
    const auto                 *entries = reinterpret_cast<const IMAGE_DEBUG_DIRECTORY *>(base + directory.VirtualAddress);
    for (std::size_t i = 0; directory.VirtualAddress != 0 && i < directory.Size / sizeof(IMAGE_DEBUG_DIRECTORY); i++) {
        if (entries[i].Type != IMAGE_DEBUG_TYPE_CODEVIEW || entries[i].AddressOfRawData == 0) {
            continue;
        }
        const std::uint8_t *record = base + entries[i].AddressOfRawData;
        if (std::memcmp(record, "RSDS", 4) != 0) {
            continue;
        }
        // The symbol-server key: GUID fields in their printed order, then the age.
        GUID          guid;
        std::uint32_t age = 0;
        std::memcpy(&guid, record + 4, sizeof(guid));
        std::memcpy(&age, record + 20, sizeof(age));
        return std::format("{:08X}{:04X}{:04X}{:02X}{:02X}{:02X}{:02X}{:02X}{:02X}{:02X}{:02X}{:X}", guid.Data1, guid.Data2,
                           guid.Data3, guid.Data4[0], guid.Data4[1], guid.Data4[2], guid.Data4[3], guid.Data4[4],
                           guid.Data4[5], guid.Data4[6], guid.Data4[7], age);
    }
    return std::format("{:08X}{:X}", nt->FileHeader.TimeDateStamp, nt->OptionalHeader.SizeOfImage);
}

} // namespace

namespace crash_detail {

void WriterWarmUp() {
    g_build_id = ReadBuildId();
    // Loads the unwinder's back end (dbghelp on Windows) now rather than in a crash. Symbol tables are read
    // only when a report needs them: a reader still busy when the process exits would race its teardown.
    static_cast<void>(cpptrace::generate_raw_trace(0, 4));
    // Runs before the static destructors of everything built so far, cpptrace's caches among them.
    std::atexit([] { g_exiting.store(true, std::memory_order_release); });
}

void WriterSetBundleRoot(const std::string &save_root_utf8, const std::string &data_root_utf8) {
    Bundle bundle;
    bundle.roots.save_root = save_root_utf8;
    bundle.roots.data_root = data_root_utf8;
    const char *home = std::getenv("USERPROFILE");
    bundle.roots.home = home != nullptr ? home : "";
    if (LogSessionId().empty() && g_session_fallback[0] == '\0') {
        const auto now = std::chrono::system_clock::to_time_t(std::chrono::system_clock::now());
        std::tm    parts{};
        gmtime_s(&parts, &now);
        std::strftime(g_session_fallback, sizeof(g_session_fallback), "%Y%m%d-%H%M%S-0000", &parts);
    }
    const std::filesystem::path save_root = PathsFromUtf8(save_root_utf8);
    bundle.crashes_path = save_root / "crashes";
    bundle.dir_path = bundle.crashes_path / PathsFromUtf8(Session());
    bundle.report_path = bundle.dir_path / "report.txt";
    bundle.last_crash_path = bundle.crashes_path / "last_crash.json";
    bundle.config_path = (save_root / ".." / "config.json").lexically_normal();
    bundle.crashes_dir = PathsDisplay(bundle.crashes_path);
    bundle.dir = PathsDisplay(bundle.dir_path);
    bundle.report = PathsDisplay(bundle.report_path);
    bundle.ready = true;
    g_bundle = std::move(bundle);
}

bool WriterHasBundle() {
    return g_bundle.ready;
}

std::string_view WriterBundleDir() {
    return g_bundle.dir;
}

std::string_view WriterReportPath() {
    return g_bundle.report;
}

void AppendRaw(std::string_view text) {
    Emit(text);
}

void WriteBundle(Capture &capture, bool show_dialog) {
    if (capture.has_context) {
        UnwindContext(capture);
    }
    OpenReport();
    // Steps 1-4 allocate nothing: a corrupt heap still leaves these.
    WriteHeader(capture);
    WriteException(capture);
    WriteContext();
    WriteRawFrames(capture);
    WriteLastCrash(capture, false);
    {
        Text out(g_scratch, sizeof(g_scratch));
        out.Put("crash: ");
        FormatSummary(out, capture);
        out.Put('\n');
        if (ReportOpen()) {
            out.Put("crash: report written to ").Put(g_bundle.report).Put('\n');
        }
        WriteTo(out.View(), true);
    }
    WriteSymbolised(capture);
    WriteEnvironment();
    CopyLog(capture);
    CopyConfig();
    Emit("\n== end ==\n");
    CloseReport();
    if (show_dialog && g_bundle.ready) {
        Text summary(g_scratch, sizeof(g_scratch));
        FormatSummary(summary, capture);
        ShowCrashDialog(summary.View(), g_bundle.dir, g_bundle.report);
        WriteLastCrash(capture, true);
    }
}

std::string_view CrashKindName(CrashKind kind) {
    switch (kind) {
        case CrashKind::Assert:
            return "assert";
        case CrashKind::Unimplemented:
            return "unimplemented";
        case CrashKind::Fatal:
            return "fatal";
        case CrashKind::Abort:
            return "abort";
        case CrashKind::Terminate:
            return "terminate";
        case CrashKind::Signal:
            return "crash";
    }
    return "?";
}

void FormatHeader(Text &out, const HeaderInfo &info) {
    out.Put("Dark Chronicle crash report\n");
    out.Put("kind:       ").Put(info.kind).Put('\n');
    out.Put("session:    ").Put(info.session.empty() ? "-" : info.session).Put('\n');
    out.Put("build id:   ").Put(info.build_id.empty() ? "-" : info.build_id).Put('\n');
    out.Put("build type: ").Put(info.build_type.empty() ? "-" : info.build_type).Put('\n');
    out.Put("platform:   ").Put(info.platform).Put('\n');
    out.Put("time:       ").Put(info.time_utc).Put('\n');
    out.Put("frame:      ");
    if (info.frame >= 0) {
        out.Dec(info.frame);
    } else {
        out.Put('-');
    }
    out.Put('\n');
}

std::string_view PlatformName() {
#if defined(_M_ARM64) || defined(__aarch64__)
#define CT_CRASH_ARCH "arm64"
#else
#define CT_CRASH_ARCH "x86_64"
#endif
    return CT_CRASH_ARCH "-windows";
#undef CT_CRASH_ARCH
}

std::string_view BuildId() {
    return g_build_id;
}

std::string RedactPath(std::string_view text, const RedactRoots &roots) {
    struct Replacement {
        std::string      from;
        std::string_view to;
    };

    std::vector<Replacement> replacements;
    auto                     add = [&](const std::string &root, std::string_view placeholder) {
        std::string trimmed = root;
        while (trimmed.size() > 1 && (trimmed.back() == '/' || trimmed.back() == '\\')) {
            trimmed.pop_back();
        }
        if (trimmed.empty()) {
            return;
        }
        std::string forward = trimmed;
        std::ranges::replace(forward, '\\', '/');
        std::string back = trimmed;
        std::ranges::replace(back, '/', '\\');
        std::string escaped;
        for (const char c : back) {
            escaped += c;
            if (c == '\\') {
                escaped += '\\';
            }
        }
        std::array<std::string, 3> spellings{std::move(escaped), std::move(back), std::move(forward)};
        for (std::string &spelling : spellings) {
            if (std::ranges::none_of(replacements, [&](const Replacement &r) { return r.from == spelling; })) {
                replacements.push_back({.from = std::move(spelling), .to = placeholder});
            }
        }
    };
    add(roots.save_root, "<save>");
    add(roots.data_root, "<data>");
    add(roots.home, "<home>");
    std::ranges::stable_sort(replacements, [](const Replacement &a, const Replacement &b) { return a.from.size() > b.from.size(); });

    constexpr bool fold_case = true;
    auto matches = [&](std::string_view at, std::string_view root) {
        if (at.size() < root.size()) {
            return false;
        }
        for (std::size_t i = 0; i < root.size(); i++) {
            const char a = at[i];
            const char b = root[i];
            if (a != b && (!fold_case || std::tolower(static_cast<unsigned char>(a)) != std::tolower(static_cast<unsigned char>(b)))) {
                return false;
            }
        }
        // A root matches whole path components only.
        if (at.size() == root.size()) {
            return true;
        }
        const char next = at[root.size()];
        return next == '/' || next == '\\' || next == '"' || !std::isalnum(static_cast<unsigned char>(next));
    };
    std::string out;
    out.reserve(text.size());
    std::size_t i = 0;
    while (i < text.size()) {
        bool replaced = false;
        for (const Replacement &replacement : replacements) {
            if (matches(text.substr(i), replacement.from)) {
                out += replacement.to;
                i += replacement.from.size();
                replaced = true;
                break;
            }
        }
        if (!replaced) {
            out += text[i++];
        }
    }
    return out;
}

} // namespace crash_detail
