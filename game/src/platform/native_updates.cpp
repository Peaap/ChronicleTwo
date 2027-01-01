#include "platform/native_updates.hpp"
#include "platform/paths.hpp"
#include "platform/player_profile.hpp"
#include "platform/profile_document.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <atomic>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <format>
#include <mutex>
#include <thread>

namespace dc2::updates {
namespace fs = std::filesystem;
namespace {
constexpr auto launcher = L"DarkChronicle.Launcher.exe";
struct Session {
    fs::path root, work;
    std::string id;
    HANDLE lock = INVALID_HANDLE_VALUE;
    Status view;
    std::mutex mutex;
    Status pending;
    std::atomic<bool> changed = false;
    bool requested = false;
    std::jthread worker;
};
Session &App() { static Session session; return session; }

HANDLE Spawn(const fs::path &exe, const std::string &arguments) {
    // Only fixed operation names, numeric IDs, release versions and hex digests are passed.
    if (arguments.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789 .-") !=
        std::string::npos) return nullptr;
    auto cmd = L"\"" + exe.wstring() + L"\" " + PathsFromUtf8(arguments).wstring();
    STARTUPINFOW si{};
    si.cb = sizeof(si);
    PROCESS_INFORMATION child{};
    if (!CreateProcessW(exe.c_str(), cmd.data(), nullptr, nullptr, FALSE, CREATE_NO_WINDOW,
                        nullptr, exe.parent_path().c_str(), &si, &child)) return nullptr;
    CloseHandle(child.hThread);
    return child.hProcess;
}

void Discard() {
    auto &s = App();
    // Only directories exclusively created by this session can be discarded.
    if (!s.work.empty() && s.work.parent_path()==s.root && s.work.filename()==".ct-update-"+s.id) {
        std::error_code ec;
        fs::remove_all(s.work,ec);
        s.work.clear();
    }
}

void Run(const std::string &operation, std::string argument) {
    auto &s = App();
    if (s.view.Busy() || s.requested) return;
    if (s.worker.joinable()) s.worker.join();
    if (operation!="--download") {
        Discard();
        s.id = std::format("{:016x}{:016x}", GetTickCount64(), (std::uint64_t(GetCurrentProcessId())<<32) + GetTickCount());
        auto path = s.root / (".ct-update-"+s.id);
        std::error_code ec;
        if (!fs::create_directory(path,ec)) {
            s.view.phase="error";
            s.view.message="Cannot write to this installation. Move it to a writable folder.";
            return;
        }
        s.work = path;
    }
    s.view.phase = operation=="--check" ? "checking" : "transfer";
    s.view.message = operation=="--check" ? "Checking for updates..." : "Preparing files...";
    s.view.notes.clear();
    s.changed = false;
    s.worker = std::jthread([&s, initial=s.view, args=operation+" "+s.id+" "+argument](std::stop_token stop) {
        const auto publish = [&](const Status &result) {
            std::lock_guard guard(s.mutex);
            s.pending = result;
            s.changed = true;
        };
        HANDLE process = Spawn(s.root / launcher,args);
        bool cancelled = false;
        while (process) {
            bool done = WaitForSingleObject(process,200) != WAIT_TIMEOUT;
            if (stop.stop_requested() && !cancelled) {
                std::ofstream(s.work / "cancel").close();
                cancelled = true;
            }
            auto status = profile::ReadObject(s.work / "status.json");
            if (status && status->contains("phase")) {
                try {
                    Status result = initial;
                    result.phase = status->at("phase");
                    result.message = status->at("message");
                    result.current = status->at("current");
                    result.previous = status->at("previous");
                    result.version = status->at("version");
                    result.installed = status->at("installed");
                    result.digest = status->at("digest");
                    result.mib = status->at("size").get<double>() / 1048576.;
                    result.notes = status->at("notes").get<std::vector<std::string>>();
                    if (!done && result.Busy()) publish(result);
                    if (done && !result.Busy()) {
                        DWORD code = 1;
                        if (GetExitCodeProcess(process,&code) && code==0) {
                            CloseHandle(process);
                            if (stop.stop_requested()) {
                                result.phase = "error";
                                result.message = "Cancelled. No files changed.";
                            }
                            publish(result);
                            return;
                        }
                    }
                } catch (const nlohmann::json::exception &) {}
            }
            if (done) { CloseHandle(process); break; }
        }
        Status failed = initial;
        failed.phase = "error";
        failed.message = "Update service unavailable. Offline play is still available.";
        publish(failed);
    });
}
} // namespace

const Status &Get() { return App().view; }
bool Packaged() { return !App().root.empty(); }

bool Configure(int argc, const char **argv) {
    auto &s = App();
    auto game = PathsExecutable().parent_path();
    std::error_code ec;
    if (!fs::is_regular_file(game/"unified.json",ec) || game.filename()!=L"Game") return true;
    s.root = game.parent_path();
    // A direct game launch and old shortcuts both use the existing WPF profile.
    bool custom = false;
    for (int i=1; i<argc; ++i) {
        std::string_view arg(argv[i]);
        if (arg.starts_with("--save") || arg.starts_with("--run-dir")) custom = true;
    }
    if (!custom && !std::getenv("DC2_SAVE")) {
        const auto *base = _wgetenv(L"LOCALAPPDATA");
        if (!base || !fs::path(base).is_absolute()) {
            MessageBoxW(nullptr, L"Cannot locate the local playtest profile.", L"Dark Chronicle", MB_ICONERROR);
            return false;
        }
        const auto profile = fs::path(base) / "chronicletwo" / "playtest";
        PathsSetSaveRoot(profile / "saves");
        fs::create_directories(profile / "GeoraMod", ec);
        if (!ec) fs::create_directories(profile / "TexturePacks", ec);
        if (ec) {
            MessageBoxW(nullptr, L"Cannot open the playtest content folders.", L"Dark Chronicle", MB_ICONERROR);
            return false;
        }
    }
    _putenv_s("DC2_NATIVE_HOME","1");
    s.lock = CreateFileW((s.root/".ct-install.lock").c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr,
                         OPEN_ALWAYS, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (s.lock==INVALID_HANDLE_VALUE || fs::exists(s.root/".ct-installing",ec)) {
        MessageBoxW(nullptr,L"Close other copies and open DarkChronicle.Launcher.exe to finish recovery.",
                    L"Dark Chronicle", MB_ICONWARNING);
        return false;
    }
    return true;
}

void Start() {
    auto &s = App();
    if (s.root.empty() || std::getenv("DC2_UPDATE_SESSION")) return;
    auto doc = profile::ReadObject(profile::Root() / "launcher.json");
    s.view.channel = "Playtest";
    if (doc && doc->contains("channel")) {
        const auto &value = doc->at("channel");
        if (value=="Stable" || value=="Experimental") s.view.channel = value.get<std::string>();
    }
    Check();
}

void Pump() {
    auto &s = App();
    if (!s.changed) return;
    std::lock_guard guard(s.mutex);
    if (s.view.phase!=s.pending.phase)
        std::fprintf(stderr,"updates: %s %s\n",s.pending.phase.c_str(),s.pending.version.c_str());
    s.view = std::move(s.pending);
    s.changed = false;
}

void Check() { Run("--check", Get().channel); }
void NextChannel() {
    auto &v = App().view;
    const auto path = profile::Root() / "launcher.json";
    auto doc = profile::ReadObject(path);
    std::string next = v.channel=="Stable" ? "Playtest" : v.channel=="Playtest" ? "Experimental" : "Stable";
    if (doc) (*doc)["channel"] = next;
    if (!doc || !profile::WriteObject(path,*doc)) {
        v.message = "Cannot save this channel. Your settings are unchanged.";
        return;
    }
    v.channel = next;
    Check();
}
void Download() { if (Get().phase=="offer") Run("--download",Get().digest); }
void Restore() { if (!Get().previous.empty()) Run("--restore",Get().previous); }
void Cancel() { App().worker.request_stop(); }
bool Request() { return App().requested = Get().Ready(); }
void Undo() { App().requested = false; }

void Finish(bool cleanQuit) {
    auto &s = App();
    if (s.worker.joinable()) {
        s.worker.request_stop();
        s.worker.join();
    }
    if (!cleanQuit || !s.requested || !s.view.Ready()) { Discard(); return; }
    // Run from the private work directory, so Windows can replace the original executable.
    auto helper = s.work / "apply.exe";
    std::error_code ec;
    if (fs::copy_file(s.root / launcher, helper, ec)) {
        HANDLE proc = Spawn(helper,"--install "+std::to_string(GetCurrentProcessId())+" "+s.view.digest+" "+s.view.installed);
        if (proc) {
            // The helper must have a handle to this process before it exits. It checks the exit status
            // and acquires the exclusive install lock only after the OS closes this client's handles.
            auto deadline = GetTickCount64()+15000;
            while (GetTickCount64()<deadline && WaitForSingleObject(proc,25)==WAIT_TIMEOUT) {
                if (fs::exists(s.work/"waiting",ec)) { CloseHandle(proc); return; }
            }
            CloseHandle(proc);
        }
    }
    MessageBoxW(nullptr,L"Could not start the installer. Reopen the game to retry.",L"Dark Chronicle",MB_ICONWARNING);
}
} // namespace dc2::updates
