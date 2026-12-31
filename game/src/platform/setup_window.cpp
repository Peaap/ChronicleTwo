#include "platform/native_setup.hpp"
#include "platform/paths.hpp"
#include <SDL3/SDL.h>

#define WIN32_LEAN_AND_MEAN
#include <windows.h>
#include <commdlg.h>
#include <algorithm>
#include <array>
#include <cmath>

namespace dc2::setup {
namespace {
namespace fs = std::filesystem;

// Before Vulkan owns the window, use a buffered Win32 drawing surface on the same SDL HWND.
struct Layout {
    int width, height;
    double scale;
    int left, top;
    explicit Layout(HWND window) {
        RECT r{};
        GetClientRect(window, &r);
        width = std::max(1L, r.right);
        height = std::max(1L, r.bottom);
        scale = std::min(width / 960., height / 540.);
        left = (width - px(960)) / 2;
        top = (height - px(540)) / 2;
    }
    int px(int n) const { return int(std::round(n * scale)); }
    RECT rect(int x, int y, int w, int h) const {
        return {left + px(x), top + px(y), left + px(x+w), top + px(y+h)};
    }
    RECT button(int i) const { return rect(291, 213 + 57*i, 378, 46); }
    int hit(float x, float y, bool busy) const {
        POINT pt{LONG(x), LONG(y)};
        for (int i = busy ? 3 : 0; i < 4; ++i) {
            auto bounds = button(i);
            if (PtInRect(&bounds, pt)) return i;
        }
        return -1;
    }
};

constexpr COLORREF gold = RGB(255,214,133);
constexpr COLORREF ivory = RGB(255,245,220);
constexpr std::array labels{L"Import PAL disc image", L"Use existing game data", L"Check again", L"Quit to Desktop"};

void Paint(HWND window, const Layout &l, int focus, const std::wstring &status, bool busy, Uint64 elapsed,
           int percent = -1) {
    auto screen = GetDC(window);
    auto dc = CreateCompatibleDC(screen);
    auto bitmap = CreateCompatibleBitmap(screen, l.width, l.height);
    auto old = SelectObject(dc, bitmap);
    SelectObject(dc, GetStockObject(DC_BRUSH));
    SelectObject(dc, GetStockObject(DC_PEN));
    SetBkMode(dc, TRANSPARENT);
    auto box = [&](RECT r, COLORREF fill, COLORREF line, int radius) {
        SetDCPenColor(dc, line);
        SetDCBrushColor(dc, fill);
        RoundRect(dc, r.left, r.top, r.right, r.bottom, l.px(radius), l.px(radius));
    };
    auto text = [&](RECT r, const wchar_t *value, int size, COLORREF color) {
        auto font = CreateFontW(-l.px(size), 0, 0, 0, FW_NORMAL, FALSE, FALSE, FALSE, DEFAULT_CHARSET,
            OUT_DEFAULT_PRECIS, CLIP_DEFAULT_PRECIS, ANTIALIASED_QUALITY, DEFAULT_PITCH, L"ChronicleTwoMessage");
        auto previous = SelectObject(dc, font);
        SetTextColor(dc, color);
        DrawTextW(dc, value, -1, &r, DT_CENTER | DT_VCENTER | DT_SINGLELINE | DT_NOPREFIX | DT_END_ELLIPSIS);
        SelectObject(dc, previous);
        DeleteObject(font);
    };
    box({0,0,l.width,l.height}, RGB(13,26,29), RGB(13,26,29), 0);
    SelectObject(dc, GetStockObject(NULL_BRUSH));
    SetDCPenColor(dc, RGB(48,63,58));
    for (int r : {191, 206, 355, 358, 428}) {
        auto ring = l.rect(260-r, 140-r, r*2, r*2);
        Ellipse(dc, ring.left, ring.top, ring.right, ring.bottom);
    }
    SelectObject(dc, GetStockObject(DC_BRUSH));
    box(l.rect(122,52,716,448), RGB(8,15,16), RGB(8,15,16), 28);
    box(l.rect(118,46,716,448), RGB(126,80,36), gold, 24);
    box(l.rect(122,50,708,440), RGB(32,24,21), RGB(219,162,83), 20);
    text(l.rect(145,73,662,52), L"Dark Chronicle", 44, gold);
    text(l.rect(145,131,662,30), busy ? L"Preparing game data" : L"Game data setup", 25, ivory);
    text(l.rect(137,165,678,32), status.c_str(), 21, ivory);
    if (busy) {
        auto time = std::to_wstring(elapsed / 1000) + L" seconds elapsed";
        if (percent >= 0) time = std::to_wstring(percent) + L"%    /    " + time;
        text(l.rect(160,239,640,40), time.c_str(), 23, gold);
        box(l.rect(290,292,380,8), RGB(65,46,34), RGB(125,89,53), 8);
        if (percent < 0)
            box(l.rect(292 + std::abs(int(elapsed / 6 % 600) - 300),294,76,4), gold, gold, 4);
        else if (percent > 0)
            box(l.rect(292,294,376 * percent / 100,4), gold, gold, 4);
    }
    for (int i = busy ? 3 : 0; i < 4; ++i) {
        const bool active = i == focus;
        auto bounds = l.button(i);
        box(bounds, active ? RGB(117,69,36) : RGB(56,44,39), active ? gold : RGB(168,119,64), 14);
        if (active) text(l.rect(247,213+57*i,40,46), L">", 32, gold);
        text(bounds, busy ? L"Cancel import" : labels[i], 25, active ? gold : ivory);
    }
    text(l.rect(157,447,646,29), L"Use your own disc. Your saves and settings stay in place.", 18, RGB(211,192,162));
    BitBlt(screen, 0, 0, l.width, l.height, dc, 0, 0, SRCCOPY);
    SelectObject(dc, old);
    DeleteObject(bitmap);
    DeleteDC(dc);
    ReleaseDC(window, screen);
}

fs::path Choose(HWND hwnd, bool disc) {
    std::array<wchar_t, 32768> path{};
    OPENFILENAMEW dialog{};
    dialog.lStructSize = sizeof(dialog);
    dialog.hwndOwner = hwnd;
    dialog.lpstrFile = path.data();
    dialog.nMaxFile = DWORD(path.size());
    dialog.lpstrTitle = disc ? L"Choose a PAL disc image or DATA.HD4 in a disc folder" : L"Choose data.zip or data.json";
    dialog.lpstrFilter = disc ? L"Dark Chronicle disc\0*.iso;DATA.HD4\0" : L"Converted game data\0data.zip;data.json\0";
    dialog.Flags = OFN_FILEMUSTEXIST | OFN_PATHMUSTEXIST | OFN_NOCHANGEDIR;
    return GetOpenFileNameW(&dialog) ? fs::path(path.data()) : fs::path{};
}

struct Resources {
    fs::path font = PathsExecutable().parent_path() / "fonts" / "ChronicleTwoMessage-Regular.ttf";
    bool loaded = AddFontResourceExW(font.c_str(), FR_PRIVATE, nullptr) != 0;
    bool gamepads = SDL_InitSubSystem(SDL_INIT_GAMEPAD);
    SDL_Gamepad *pad = nullptr;
    bool cursor = SDL_CursorVisible();
    ~Resources() {
        if (pad) SDL_CloseGamepad(pad);
        if (gamepads) SDL_QuitSubSystem(SDL_INIT_GAMEPAD);
        if (loaded) RemoveFontResourceExW(font.c_str(), FR_PRIVATE, nullptr);
        if (!cursor) SDL_HideCursor();
    }
};
} // namespace

Installation Run(SDL_Window *window, const fs::path &requested, const fs::path &profileRoot, std::string error) {
    auto hwnd = static_cast<HWND>(SDL_GetPointerProperty(SDL_GetWindowProperties(window),
                                  SDL_PROP_WINDOW_WIN32_HWND_POINTER, nullptr));
    if (!hwnd) return {};
    Resources resources;
    SDL_ShowCursor();
    Import job;
    int focus = 0;
    Uint64 started = 0;
    Uint64 nextProgress = 0;
    int percent = -1;
    bool busy = false;
    std::wstring status = PathsFromUtf8(error).wstring();
    for (;;) {
        Layout layout(hwnd);
        const auto ticks = SDL_GetTicks();
        if (busy && ticks >= nextProgress) {
            nextProgress = ticks + 1000;
            percent = std::max(percent, job.Percent());
            const auto mib = job.BytesWritten() / (1024 * 1024);
            if (mib) status = L"Building the archive.  " + std::to_wstring(mib) + L" MiB written";
        }
        Paint(hwnd, layout, focus, status, busy, ticks - started, percent);
        SDL_Event e{};
        SDL_WaitEventTimeout(&e, busy ? 40 : 250);
        if (e.type == SDL_EVENT_QUIT || e.type == SDL_EVENT_WINDOW_CLOSE_REQUESTED) return {};
        if (e.type == SDL_EVENT_GAMEPAD_ADDED && !resources.pad) resources.pad = SDL_OpenGamepad(e.gdevice.which);
        if (e.type == SDL_EVENT_GAMEPAD_REMOVED && resources.pad && e.gdevice.which == SDL_GetGamepadID(resources.pad)) {
            SDL_CloseGamepad(resources.pad);
            resources.pad = nullptr;
        }
        const auto key = e.type == SDL_EVENT_KEY_DOWN && !e.key.repeat ? e.key.key : SDLK_UNKNOWN;
        const int pad = e.type == SDL_EVENT_GAMEPAD_BUTTON_DOWN ? e.gbutton.button : -1;
        bool cancel = key == SDLK_ESCAPE || pad == SDL_GAMEPAD_BUTTON_EAST;
        bool accept = key == SDLK_RETURN || key == SDLK_KP_ENTER || pad == SDL_GAMEPAD_BUTTON_SOUTH;
        if (!busy) {
            if (key == SDLK_DOWN || pad == SDL_GAMEPAD_BUTTON_DPAD_DOWN) focus = (focus+1)%4;
            if (key == SDLK_UP || pad == SDL_GAMEPAD_BUTTON_DPAD_UP) focus = (focus+3)%4;
            if (e.type == SDL_EVENT_MOUSE_MOTION) {
                int hit = layout.hit(e.motion.x, e.motion.y, false);
                if (hit >= 0) focus = hit;
            }
        }
        if (e.type == SDL_EVENT_MOUSE_BUTTON_DOWN && e.button.button == SDL_BUTTON_LEFT) {
            int hit = layout.hit(e.button.x, e.button.y, busy);
            if (hit >= 0) { focus = hit; accept = true; }
        }
        if (cancel || (accept && focus == 3)) {
            if (!busy) return {};
            job.Cancel();
            busy = false;
            focus = 0;
            status = L"Import cancelled. Choose another disc or retry.";
            continue;
        }
        Installation result;
        if (busy) {
            if (job.Running()) continue;
            Paint(hwnd, layout, focus, L"Checking the imported files...", true, SDL_GetTicks() - started);
            result = job.Finish();
            busy = false;
            focus = 0;
        } else if (!accept) {
            continue;
        } else if (focus == 2) {
            result = Resolve(requested, profileRoot);
            if (result) return result;
        } else {
            auto selected = Choose(hwnd, focus == 0);
            if (selected.empty()) continue;
            if (focus == 0) {
                if (_wcsicmp(selected.filename().c_str(), L"DATA.HD4") == 0) selected = selected.parent_path();
                if (!job.Start(profileRoot, selected)) {
                    status = L"Cannot start dc2data.exe. Check the installation and folder permissions.";
                    continue;
                }
                status = L"Converting files from your disc. This may take several minutes.";
                started = SDL_GetTicks();
                nextProgress = started;
                percent = -1;
                busy = true;
                focus = 3;
                continue;
            }
            Paint(hwnd, layout, focus, L"Checking the selected files...", false, 0);
            result = Inspect(selected.parent_path() / "data");
        }
        if (!result) {
            status = PathsFromUtf8(result.error).wstring();
            continue;
        }
        if (!Remember(profileRoot, requested, result)) {
            MessageBoxW(hwnd, L"Your data is ready, but its location could not be saved for next time.",
                        L"Dark Chronicle", MB_ICONWARNING);
        }
        return result;
    }
}
} // namespace dc2::setup
