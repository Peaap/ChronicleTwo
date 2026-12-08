// Corrosion runs this in place of Cargo on native Windows builds. It starts
// cargo-freshness.py with the real Cargo path and the arguments it was given.
//
// A batch-file wrapper cannot do this when the build folder has a space in it:
// cmd.exe strips the outer quotes from a command line that starts with a quoted
// batch path and has more quoted arguments, then splits the path at the space.
// This launcher passes its own command line on unchanged, without cmd.exe.
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

#include "cargo-freshness-paths.h"

namespace {

// Skips the program name using the rule CreateProcess applies to the first token:
// a quoted name runs to the next quote, otherwise to the first space or tab.
const wchar_t *SkipProgramName(const wchar_t *line) {
    if (*line == L'"') {
        ++line;
        while (*line != L'\0' && *line != L'"') {
            ++line;
        }
        if (*line == L'"') {
            ++line;
        }
    } else {
        while (*line != L'\0' && *line != L' ' && *line != L'\t') {
            ++line;
        }
    }
    return line; // The separator before the first argument is kept.
}

int Fail(const char *message) {
    DWORD written = 0;
    const HANDLE error = GetStdHandle(STD_ERROR_HANDLE);
    WriteFile(error, message, static_cast<DWORD>(lstrlenA(message)), &written, nullptr);
    return 1;
}

} // namespace

int main() {
    static const wchar_t kPrefix[] = L"\"" CT_FRESHNESS_PYTHON L"\" \"" CT_FRESHNESS_SCRIPT L"\" \"" CT_FRESHNESS_CARGO L"\"";
    const wchar_t *const arguments = SkipProgramName(GetCommandLineW());
    const int prefix_length = lstrlenW(kPrefix);
    const int argument_length = lstrlenW(arguments);

    const HANDLE heap = GetProcessHeap();
    auto *const line = static_cast<wchar_t *>(
        HeapAlloc(heap, 0, (static_cast<SIZE_T>(prefix_length) + argument_length + 1) * sizeof(wchar_t)));
    if (line == nullptr) {
        return Fail("cargo-freshness launcher: out of memory\n");
    }
    CopyMemory(line, kPrefix, prefix_length * sizeof(wchar_t));
    CopyMemory(line + prefix_length, arguments, (static_cast<SIZE_T>(argument_length) + 1) * sizeof(wchar_t));

    STARTUPINFOW startup{};
    startup.cb = sizeof(startup);
    startup.dwFlags = STARTF_USESTDHANDLES;
    startup.hStdInput = GetStdHandle(STD_INPUT_HANDLE);
    startup.hStdOutput = GetStdHandle(STD_OUTPUT_HANDLE);
    startup.hStdError = GetStdHandle(STD_ERROR_HANDLE);
    PROCESS_INFORMATION process{};
    if (!CreateProcessW(CT_FRESHNESS_PYTHON, line, nullptr, nullptr, TRUE, 0, nullptr, nullptr, &startup, &process)) {
        HeapFree(heap, 0, line);
        return Fail("cargo-freshness launcher: could not start Python\n");
    }
    HeapFree(heap, 0, line);
    CloseHandle(process.hThread);
    WaitForSingleObject(process.hProcess, INFINITE);
    DWORD code = 1;
    if (!GetExitCodeProcess(process.hProcess, &code)) {
        code = 1;
    }
    CloseHandle(process.hProcess);
    return static_cast<int>(code);
}
