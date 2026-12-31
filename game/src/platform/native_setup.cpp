#include "platform/native_setup.hpp"

#include "kazarov/log.hpp"
#include "platform/archive_mount.hpp"
#include "platform/config.hpp"
#include "platform/firstrun.hpp"
#include "platform/paths.hpp"
#include "platform/profile_document.hpp"

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <charconv>
#include <fstream>

namespace dc2::setup {
namespace fs = std::filesystem;
namespace {
constexpr auto file = "game-data.json";

Installation Error(std::string message) {
    return {{}, {}, std::move(message)};
}

kz::FatalHook previous = nullptr;

// Redirect just the worker's standard handles. Inheriting every handle can lock unrelated
// files in the parent for the whole conversion, including open game logs.
HANDLE StartWorker(const fs::path &helper, const fs::path &dir, std::wstring &args) {
    SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, TRUE};
    HANDLE output = CreateFileW((dir / "import.log").c_str(), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                                &security, CREATE_NEW, FILE_ATTRIBUTE_NORMAL, nullptr);
    if (output == INVALID_HANDLE_VALUE) return nullptr;
    HANDLE input = CreateFileW(L"NUL", GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE,
                               &security, OPEN_EXISTING, FILE_ATTRIBUTE_NORMAL, nullptr);
    HANDLE handles[]{input, output};
    STARTUPINFOEXW startup{};
    startup.StartupInfo.cb = sizeof(startup);
    startup.StartupInfo.dwFlags = STARTF_USESTDHANDLES;
    startup.StartupInfo.hStdInput = input;
    startup.StartupInfo.hStdOutput = startup.StartupInfo.hStdError = output;
    SIZE_T size = 0;
    InitializeProcThreadAttributeList(nullptr, 1, 0, &size);
    std::vector<std::byte> storage(size);
    startup.lpAttributeList = reinterpret_cast<LPPROC_THREAD_ATTRIBUTE_LIST>(storage.data());
    PROCESS_INFORMATION child{};
    if (input != INVALID_HANDLE_VALUE && InitializeProcThreadAttributeList(startup.lpAttributeList, 1, 0, &size)) {
        if (UpdateProcThreadAttribute(startup.lpAttributeList, 0, PROC_THREAD_ATTRIBUTE_HANDLE_LIST,
                                      handles, sizeof(handles), nullptr, nullptr) &&
            CreateProcessW(helper.c_str(), args.data(), nullptr, nullptr, TRUE,
                           CREATE_NO_WINDOW | EXTENDED_STARTUPINFO_PRESENT, nullptr,
                           dir.c_str(), &startup.StartupInfo, &child)) {
            CloseHandle(child.hThread);
        }
        DeleteProcThreadAttributeList(startup.lpAttributeList);
    }
    CloseHandle(output);
    if (input != INVALID_HANDLE_VALUE) CloseHandle(input);
    return child.hProcess;
}
void GraphicsFailure(std::string_view subsystem, std::string_view message, bool unimplemented) {
    if (subsystem == "gfx" || subsystem == "window") {
        const auto text = L"Dark Chronicle could not start the display.\n\n" + PathsFromUtf8(message).wstring() +
            L"\n\nReset graphics to 1280 x 720 windowed for the next launch? Input, audio and saves will stay as they are.";
        if (MessageBoxW(nullptr, text.c_str(), L"Dark Chronicle", MB_ICONERROR | MB_YESNO | MB_DEFBUTTON2) == IDYES &&
            !ConfigChange(SafeDisplay(ConfigGet()))) {
            MessageBoxW(nullptr, L"Could not save the display settings.", L"Dark Chronicle", MB_ICONERROR);
        }
    }
    if (previous) previous(subsystem, message, unimplemented);
}
} // namespace

void WatchGraphicsStartup(bool enable) {
    if (enable) previous = kz::SetFatalHook(GraphicsFailure);
    else kz::SetFatalHook(previous);
}

Config SafeDisplay(Config value) {
    value.fullscreen = false;
    value.window_width = 1280;
    value.window_height = 720;
    value.render_height = 0;
    value.supersampling = false;
    value.dlss = gfx::DlssMode::Off;
    value.ray_traced_shadows = false;
    value.ray_traced_gi = {};
    value.render_thread = ConfigRenderThread::Off;
    value.present_mode = ConfigPresentMode::Fifo;
    return value;
}

Installation Inspect(fs::path root) {
    if (!root.has_filename()) root = root.parent_path();
    const auto dir = root.parent_path();
    const auto zip = dir / "data.zip";
    std::error_code ec;
    const bool packed = fs::is_regular_file(zip, ec);
    if (!packed && !fs::is_directory(root, ec)) return Error("Choose a PAL disc image or an existing installation.");
    const auto info = profile::ReadObject(dir / "data.json");
    if (!info) return Error("Could not read data.json. Check the installation.");
    if (FirstRunDataMissing(root)) return Error("Missing or outdated data.json. Import again or choose another copy.");
    try {
        if (packed && info->contains("archive_size") && info->at("archive_size") != fs::file_size(zip))
            return Error("Incomplete data.zip. Import again or choose another copy.");
        auto mount = packed ? ArchiveMountOpen(zip) : vfs::OpenDirectory(root);
        if (!mount || (packed && info->contains("archive_entries") && info->at("archive_entries") != mount->Count()))
            return Error("Incomplete game data. Choose another copy.");
        for (const auto *name : {"chara/__c01_base.game.json", "textures/map/s/s19/s19.json",
                                 "gameplay/dungeon/monster/e54a.character.json"}) {
            const auto entry = mount->Find(name);
            std::vector<std::uint8_t> bytes;
            if (!entry || !mount->Read(*entry, bytes, 16 * 1024 * 1024) ||
                nlohmann::json::parse(bytes, nullptr, false).is_discarded())
                return Error("Missing or damaged game files. Please import again.");
        }
        return {std::move(root), std::move(mount), {}};
    } catch (const std::exception &) {
        return Error("Cannot open the game data. Check the files and try again.");
    }
}

Installation Resolve(const fs::path &requested, const fs::path &profileRoot) {
    auto data = Inspect(requested);
    if (data) return data;
    const auto saved = profile::ReadObject(profileRoot / file);
    if (saved && saved->contains("root") && saved->at("root").is_string() &&
        saved->contains("requested") && saved->at("requested") == PathsDisplay(requested)) {
        const auto path = PathsFromUtf8(saved->at("root").get<std::string>());
        if (path.is_absolute()) return Inspect(path);
    }
    return data;
}

bool Remember(const fs::path &profileRoot, const fs::path &requested, const Installation &data) {
    return data && data.root.is_absolute() && profile::WriteObject(profileRoot / file,
        {{"requested", PathsDisplay(requested)}, {"root", PathsDisplay(data.root)}});
}

// Every attempt owns a fresh directory. Only a successful validation publishes its location.
Import::~Import() { Cancel(); }

bool Import::Start(const fs::path &profileRoot, const fs::path &source) {
    if (process || !source.is_absolute() || source.native().find(L'"') != std::wstring::npos) return false;
    const auto helper = PathsExecutable().parent_path() / "dc2data.exe";
    std::error_code ec;
    const auto parent = profileRoot / "imports";
    fs::create_directories(parent, ec);
    if (ec) return false;
    const auto next = parent / (std::to_string(GetCurrentProcessId()) + "-" + std::to_string(GetTickCount64()));
    if (!fs::create_directory(next, ec)) return false;
    staging = next;
    auto args = L"\"" + helper.wstring() + L"\" extract \"" + source.wstring() +
                L"\" \"" + (staging / "data").wstring() + L"\" --jobs 4";
    process = StartWorker(helper, staging, args);
    if (!process) {
        Cancel();
        return false;
    }
    return true;
}

int Import::Percent() const {
    if (!process) return -1;
    // dc2data plain output uses "dc2data: [ 42%] ...". Ignore partial lines and per-stage figures.
    std::ifstream log(staging / "import.log", std::ios::binary | std::ios::ate);
    if (!log) return -1;
    log.seekg(std::max<std::streamoff>(0, std::streamoff(log.tellg()) - 16384));
    constexpr std::string_view prefix = "dc2data: [";
    int latest = -1;
    for (std::string line; std::getline(log, line); ) {
        if (!line.starts_with(prefix)) continue;
        auto start = line.find_first_not_of(' ', prefix.size());
        if (start == std::string::npos) continue;
        int value = 0;
        const auto [end, ec] = std::from_chars(line.data() + start, line.data() + line.size(), value);
        if (ec == std::errc{} && std::string_view(end, line.data() + line.size()).starts_with("%]") &&
            value >= 0 && value <= 99) latest = std::max(latest, value);
    }
    return latest;
}

bool Import::Running() const {
    return process && WaitForSingleObject(process, 0) == WAIT_TIMEOUT;
}

std::uintmax_t Import::BytesWritten() const {
    if (!process) return 0;
    std::error_code ec;
    for (fs::directory_iterator it(staging, ec), end; !ec && it != end; it.increment(ec)) {
        if (!it->path().filename().native().starts_with(L".dc2data-stage-")) continue;
        const auto output = it->path() / "published";
        for (const auto *name : {"data.zip.partial", "data.zip"}) {
            const auto size = fs::file_size(output / name, ec);
            if (!ec) return size;
        }
        return 0;
    }
    return 0;
}

void Import::Cancel() {
    if (process) {
        if (Running()) TerminateProcess(process, ERROR_CANCELLED);
        const bool finished = WaitForSingleObject(process, 5000) == WAIT_OBJECT_0;
        CloseHandle(process);
        process = nullptr;
        if (!finished) staging.clear();
    }
    if (!staging.empty()) {
        std::error_code ec;
        fs::remove_all(staging, ec);
        staging.clear();
    }
}

Installation Import::Finish() {
    DWORD status = 1;
    if (!process || Running()) return Error("Import has not finished.");
    const bool success = GetExitCodeProcess(process, &status) && status == 0;
    CloseHandle(process);
    process = nullptr;
    auto result = success ? Inspect(staging / "data") :
        Error("Import failed. Check the PAL disc and available storage, then retry.");
    if (result) staging.clear();
    else Cancel();
    return result;
}
} // namespace dc2::setup
