#include "crash/crash.hpp"

#include <cxxabi.h>
#include <kazarov/log.hpp>
#include <platform/paths.hpp>

#include <algorithm>
#include <atomic>
#include <csignal>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <exception>
#include <typeinfo>

#include "crash/crash_capture.hpp"
#include "crash/crash_detail.hpp"
#include "log/log.hpp"


namespace crash_detail {

void Capture::SetMessage(std::string_view text) {
    message_length = std::min(text.size(), sizeof(message) - 1);
    std::memcpy(message, text.data(), message_length);
    message[message_length] = '\0';
}

std::uint64_t CurrentThreadId() {
    return GetCurrentThreadId();
}

} // namespace crash_detail

namespace {

using crash_detail::Capture;
using crash_detail::CurrentThreadId;

/**
 * Tracks whether a crash report is being captured or has finished.
 */
enum class Phase : std::uint8_t {
    Idle,
    Capturing,
    Reported,
};

/**
 * Selects the action for a thread entering a crash handler.
 */
enum class Entry : std::uint8_t {
    Report,      // first crasher: capture and report
    PassThrough, // a report is complete: end the process the default way
    Nested,      // the crashing thread faulted again before handing off
    WriterFault, // the report writer itself faulted
    Park,        // another thread is reporting
};

constexpr std::uint32_t kWatchdogMs = 10'000; /**< Maximum report wait in milliseconds. */
constexpr UINT kAbortStatus = 0xC0000409; /**< Windows process status used for aborts. */

std::atomic<Phase>         g_phase{Phase::Idle};  /**< Current crash handling phase. */
std::atomic<std::uint64_t> g_crash_thread{0};     /**< Identifier of the first crashing thread. */
std::atomic<std::uint64_t> g_writer_thread{0};    /**< Identifier of the report writer thread. */
std::uint64_t              g_main_thread = 0;     /**< Identifier of the main thread. */
bool                       g_initialised = false; /**< Indicates installed crash handlers. */
bool                       g_dialog = false;      /**< Enables interactive crash dialogs. */
Capture                    g_capture;             /**< State handed to the report writer. */

Entry Enter() {
    const std::uint64_t self = CurrentThreadId();
    Phase               expected = Phase::Idle;
    if (g_phase.compare_exchange_strong(expected, Phase::Capturing, std::memory_order_acq_rel)) {
        g_crash_thread.store(self, std::memory_order_release);
        return Entry::Report;
    }
    if (self == g_writer_thread.load(std::memory_order_acquire)) {
        return Entry::WriterFault;
    }
    if (expected == Phase::Reported) {
        return Entry::PassThrough;
    }
    if (self == g_crash_thread.load(std::memory_order_acquire)) {
        return Entry::Nested;
    }
    return Entry::Park;
}

void WriteStderr(std::string_view text) {
    DWORD written = 0;
    WriteFile(GetStdHandle(STD_ERROR_HANDLE), text.data(), static_cast<DWORD>(text.size()), &written, nullptr);
}

[[noreturn]] void Park() {
    for (;;) {
        Sleep(INFINITE);
    }
}

void FillThread(Capture &capture) {
    capture.thread_id = CurrentThreadId();
    capture.main_thread = capture.thread_id == g_main_thread;
    capture.log_backend_thread = LogIsBackendThread();
}

// --- The writer thread ---------------------------------------------------------------------------

HANDLE g_request = nullptr;  /**< Wakes the report writer. */
HANDLE g_written = nullptr;  /**< Signals completion of the report. */
HANDLE g_finished = nullptr; /**< Signals completion of the writer's work. */

void Signal(HANDLE event) {
    SetEvent(event);
}

bool Wait(HANDLE event, std::uint32_t ms) {
    return WaitForSingleObject(event, ms) == WAIT_OBJECT_0;
}

[[noreturn]] void WriterMain() {
    g_writer_thread.store(CurrentThreadId(), std::memory_order_release);
    Wait(g_request, INFINITE);
    crash_detail::WriteBundle(g_capture, g_dialog);
    Signal(g_written);
    Signal(g_finished);
    Park();
}

bool StartWriter() {
    g_request = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_written = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    g_finished = CreateEventW(nullptr, TRUE, FALSE, nullptr);
    if (g_request == nullptr || g_written == nullptr || g_finished == nullptr) {
        return false;
    }
    HANDLE thread = CreateThread(
        nullptr, 4 << 20,
        [](void *) -> DWORD {
            WriterMain();
        },
        nullptr, STACK_SIZE_PARAM_IS_A_RESERVATION, nullptr);
    if (thread == nullptr) {
        return false;
    }
    SetThreadDescription(thread, L"ct-crash");
    CloseHandle(thread);
    return true;
}

// Hands the capture to the writer and waits for it, bounded by the watchdog.
void Report() {
    Signal(g_request);
    if (!Wait(g_written, kWatchdogMs)) {
        crash_detail::AppendRaw("\n!! the report writer did not finish within 10 s; this report is incomplete\n");
        g_phase.store(Phase::Reported, std::memory_order_release);
        return;
    }
    g_phase.store(Phase::Reported, std::memory_order_release);
    Wait(g_finished, INFINITE);
}

// What a fault while reporting can still do: say so and let the crashing thread end the process.
[[noreturn]] void WriterFault() {
    crash_detail::AppendRaw("\n!! the report writer faulted; this report is incomplete\n");
    Signal(g_written);
    Signal(g_finished);
    Park();
}


// --- Controlled failures --------------------------------------------------------------------------

// Captures the calling thread's stack; skip drops the frames of the crash pipeline above the failure.
[[gnu::noinline]] void CaptureCurrent(Capture &capture, int skip) {
    RtlCaptureContext(&capture.context);
    capture.has_context = true;
    capture.context_exact = false;
    capture.context_skip = skip + 1;
}

// Records a failure the program detected itself and writes its bundle; returns once the report is complete
// (or another report already ended the process from this thread's point of view).
[[gnu::noinline]] void ReportControlled(CrashKind kind, std::string_view message, int skip) {
    switch (Enter()) {
        case Entry::Report:
            break;
        case Entry::WriterFault:
            WriterFault();
        case Entry::Park:
            Park();
        case Entry::PassThrough:
        case Entry::Nested:
            return;
    }
    g_capture.kind = kind;
    g_capture.SetMessage(message);
    FillThread(g_capture);
    CaptureCurrent(g_capture, skip + 1);
    Report();
}

// Ends the process as abort() did before the handlers: SIGABRT on POSIX; on Windows the status of the CRT's
// fast fail, 0xC0000409, without its Windows Error Reporting step. A debugger stops here first.
[[noreturn]] void EndAbort() {
    if (IsDebuggerPresent()) {
        __debugbreak();
    }
    TerminateProcess(GetCurrentProcess(), kAbortStatus);
    Park();
}

void FatalHook(std::string_view subsystem, std::string_view message, bool unimplemented) {
    char               buffer[sizeof(g_capture.message)];
    crash_detail::Text text(buffer, sizeof(buffer));
    text.Put(subsystem).Put(": ").Put(message);
    // Returning lets Kazarov end the process its own way: abort for PS2_UNIMPLEMENTED and kz::Abort, exit 1 for gfx.
    ReportControlled(unimplemented ? CrashKind::Unimplemented : CrashKind::Fatal, text.View(), 1);
}

void TerminateHandler() {
    char               buffer[sizeof(g_capture.message)];
    crash_detail::Text text(buffer, sizeof(buffer));
    if (std::exception_ptr current = std::current_exception()) {
        const std::type_info *type = abi::__cxa_current_exception_type();
        int                   status = 0;
        char                 *demangled = type != nullptr ? abi::__cxa_demangle(type->name(), nullptr, nullptr, &status) : nullptr;
        const char           *name = "?";
        if (demangled != nullptr) {
            name = demangled;
        } else if (type != nullptr) {
            name = type->name();
        }
        text.Put("uncaught exception ").Put(name);
        std::free(demangled);
        try {
            std::rethrow_exception(current);
        } catch (const std::exception &error) {
            text.Put(": ").Put(error.what());
        } catch (...) {
            text.Put(" (not a std::exception)");
        }
    } else {
        text.Put("std::terminate called without an active exception");
    }
    ReportControlled(CrashKind::Terminate, text.View(), 1);
    EndAbort();
}

// --- Platform handlers ----------------------------------------------------------------------------


LPTOP_LEVEL_EXCEPTION_FILTER g_previous_filter = nullptr; /**< Earlier Windows exception filter. */

void FillRegisters(Capture &capture, const CONTEXT &context) {
    std::size_t n = 0;
    auto        add = [&](const char *name, std::uint64_t value) {
        capture.register_names[n] = name;
        capture.register_values[n] = value;
        n++;
    };
#if defined(_M_ARM64) || defined(__aarch64__)
    static constexpr const char *kNames[29] = {"x0", "x1", "x2", "x3", "x4", "x5", "x6", "x7", "x8", "x9",
                                               "x10", "x11", "x12", "x13", "x14", "x15", "x16", "x17", "x18", "x19",
                                               "x20", "x21", "x22", "x23", "x24", "x25", "x26", "x27", "x28"};
    for (int i = 0; i < 29; i++) {
        add(kNames[i], context.X[i]);
    }
    add("fp", context.Fp);
    add("lr", context.Lr);
    add("sp", context.Sp);
    add("pc", context.Pc);
    add("cpsr", context.Cpsr);
#else
    add("rax", context.Rax);
    add("rbx", context.Rbx);
    add("rcx", context.Rcx);
    add("rdx", context.Rdx);
    add("rsi", context.Rsi);
    add("rdi", context.Rdi);
    add("rbp", context.Rbp);
    add("rsp", context.Rsp);
    add("r8", context.R8);
    add("r9", context.R9);
    add("r10", context.R10);
    add("r11", context.R11);
    add("r12", context.R12);
    add("r13", context.R13);
    add("r14", context.R14);
    add("r15", context.R15);
    add("rip", context.Rip);
    add("eflags", context.EFlags);
#endif
    capture.register_count = n;
}

// C++ exceptions travel as SEH exceptions; an uncaught one reaches std::terminate, which reports it.
bool IsCxxException(DWORD code) {
    return code == 0x20474343 || code == 0xE06D7363;
}

LONG WINAPI UnhandledException(EXCEPTION_POINTERS *pointers) {
    const EXCEPTION_RECORD &record = *pointers->ExceptionRecord;
    if (IsCxxException(record.ExceptionCode)) {
        return g_previous_filter != nullptr ? g_previous_filter(pointers) : EXCEPTION_CONTINUE_SEARCH;
    }
    switch (Enter()) {
        case Entry::Report:
            break;
        case Entry::WriterFault:
            WriterFault();
        case Entry::Park:
            Park();
        case Entry::Nested:
            WriteStderr("crash: fault while capturing a crash\n");
            return EXCEPTION_EXECUTE_HANDLER;
        case Entry::PassThrough:
            return EXCEPTION_EXECUTE_HANDLER;
    }
    Capture &capture = g_capture;
    capture.kind = CrashKind::Signal;
    capture.is_fault = true;
    capture.exception_code = record.ExceptionCode;
    if ((record.ExceptionCode == EXCEPTION_ACCESS_VIOLATION || record.ExceptionCode == EXCEPTION_IN_PAGE_ERROR) &&
        record.NumberParameters >= 2) {
        capture.access = static_cast<int>(record.ExceptionInformation[0]);
        capture.has_fault_address = true;
        capture.fault_address = record.ExceptionInformation[1];
    } else {
        capture.has_fault_address = true;
        capture.fault_address = reinterpret_cast<std::uintptr_t>(record.ExceptionAddress);
    }
    FillThread(capture);
    capture.context = *pointers->ContextRecord;
    capture.has_context = true;
    capture.context_exact = true;
    capture.context_skip = 0;
    FillRegisters(capture, capture.context);
    Report();
    if (g_previous_filter != nullptr && g_previous_filter(pointers) == EXCEPTION_CONTINUE_EXECUTION) {
        return EXCEPTION_CONTINUE_EXECUTION;
    }
    // The report stands in for Windows Error Reporting; the process ends with the exception code.
    return EXCEPTION_EXECUTE_HANDLER;
}

void AbortSignal([[maybe_unused]] int signal_number) {
    ReportControlled(CrashKind::Abort, "abort() called", 1);
    EndAbort();
}

void InvalidParameter([[maybe_unused]] const wchar_t *expression, [[maybe_unused]] const wchar_t *function,
                      [[maybe_unused]] const wchar_t *file, [[maybe_unused]] unsigned int line,
                      [[maybe_unused]] std::uintptr_t reserved) {
    ReportControlled(CrashKind::Abort, "invalid parameter passed to a C runtime function", 1);
    EndAbort();
}

void PureCall() {
    ReportControlled(CrashKind::Abort, "pure virtual function call", 1);
    EndAbort();
}

void InstallPlatform() {
    // No Windows Error Reporting dialog or critical-error box: the crash dialog (or nothing, headless) replaces it,
    // and abort() must raise SIGABRT rather than fast-fail past it.
    SetErrorMode(GetErrorMode() | SEM_FAILCRITICALERRORS | SEM_NOGPFAULTERRORBOX | SEM_NOOPENFILEERRORBOX);
    _set_abort_behavior(0, _WRITE_ABORT_MSG | _CALL_REPORTFAULT);
    ULONG guarantee = 64 * 1024;
    SetThreadStackGuarantee(&guarantee);
    g_previous_filter = SetUnhandledExceptionFilter(UnhandledException);
    std::signal(SIGABRT, AbortSignal);
    _set_invalid_parameter_handler(InvalidParameter);
    _set_purecall_handler(PureCall);
}


} // namespace

bool crash_detail::DialogsAllowed() {
    return g_dialog;
}

void CrashInit(const CrashInitOptions &options) {
    if (g_initialised) {
        return;
    }
    g_main_thread = CurrentThreadId();
    g_dialog = !options.headless;
    crash_detail::WriterWarmUp();
    if (!StartWriter()) {
        WriteStderr("crash: cannot start the crash report writer\n");
        return;
    }
    InstallPlatform();
    std::set_terminate(TerminateHandler);
    kz::SetFatalHook(FatalHook);
    g_initialised = true;
}

void CrashSetBundleRoot(const std::filesystem::path &save_root) {
    crash_detail::WriterSetBundleRoot(PathsDisplay(save_root), PathsDisplay(PathsDataRoot()));
}

void CrashReportAndExit(CrashKind kind, std::string_view message, int exit_status) {
    WriteStderr(message);
    WriteStderr("\n");
    if (g_initialised) {
        ReportControlled(kind, message, 1);
    }
    std::fflush(nullptr);
    if (kind == CrashKind::Abort || kind == CrashKind::Unimplemented || kind == CrashKind::Terminate) {
        EndAbort();
    }
    std::_Exit(exit_status);
}
