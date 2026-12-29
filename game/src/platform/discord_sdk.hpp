#pragma once
#include <bit>
#include <filesystem>
#include <string>
#include <windows.h>
#define DISCORD_API
#include "../../local-discord/cdiscord.h"
#undef DISCORD_API

namespace discord_presence {
struct Status {
    std::string details, state, location;
    int actor = -1;
    bool operator==(const Status &) const = default;
};

struct SocialSdk {
    HMODULE module = nullptr;
    decltype(&Discord_RunCallbacks) RunCallbacks = nullptr;
    decltype(&Discord_ResetCallbacks) ResetCallbacks = nullptr;
    decltype(&Discord_Client_Init) Client_Init = nullptr;
    decltype(&Discord_Client_Drop) Client_Drop = nullptr;
    decltype(&Discord_Client_SetApplicationId) Client_SetApplicationId = nullptr;
    decltype(&Discord_Client_ClearRichPresence) Client_ClearRichPresence = nullptr;
    decltype(&Discord_Client_UpdateRichPresence) Client_UpdateRichPresence = nullptr;
    decltype(&Discord_ClientResult_Successful) ClientResult_Successful = nullptr;
    decltype(&Discord_ClientResult_ErrorCode) ClientResult_ErrorCode = nullptr;
    decltype(&Discord_ClientResult_Drop) ClientResult_Drop = nullptr;
    decltype(&Discord_Activity_Init) Activity_Init = nullptr;
    decltype(&Discord_Activity_Drop) Activity_Drop = nullptr;
    decltype(&Discord_Activity_SetType) Activity_SetType = nullptr;
    decltype(&Discord_Activity_SetDetails) Activity_SetDetails = nullptr;
    decltype(&Discord_Activity_SetState) Activity_SetState = nullptr;
    decltype(&Discord_Activity_SetAssets) Activity_SetAssets = nullptr;
    decltype(&Discord_Activity_SetTimestamps) Activity_SetTimestamps = nullptr;
    decltype(&Discord_ActivityAssets_Init) ActivityAssets_Init = nullptr;
    decltype(&Discord_ActivityAssets_Drop) ActivityAssets_Drop = nullptr;
    decltype(&Discord_ActivityAssets_SetLargeImage) ActivityAssets_SetLargeImage = nullptr;
    decltype(&Discord_ActivityAssets_SetLargeText) ActivityAssets_SetLargeText = nullptr;
    decltype(&Discord_ActivityAssets_SetSmallImage) ActivityAssets_SetSmallImage = nullptr;
    decltype(&Discord_ActivityAssets_SetSmallText) ActivityAssets_SetSmallText = nullptr;
    decltype(&Discord_ActivityTimestamps_Init) ActivityTimestamps_Init = nullptr;
    decltype(&Discord_ActivityTimestamps_Drop) ActivityTimestamps_Drop = nullptr;
    decltype(&Discord_ActivityTimestamps_SetStart) ActivityTimestamps_SetStart = nullptr;

    bool Load() {
        wchar_t path[32768];
        auto n = GetModuleFileNameW(nullptr, path, std::size(path));
        if (!n || n == std::size(path)) return false;
        auto dll = std::filesystem::path(path).parent_path() / L"discord_partner_sdk.dll";
        module = LoadLibraryExW(dll.c_str(), nullptr, LOAD_LIBRARY_SEARCH_DLL_LOAD_DIR | LOAD_LIBRARY_SEARCH_SYSTEM32);
        if (!module) return false;
        auto resolve = [this]<typename T>(T &fn, const char *name) {
            fn = std::bit_cast<T>(GetProcAddress(module, name));
            if (fn) return true;
            FreeLibrary(module);
            module = nullptr;
            return false;
        };
#define RESOLVE(fn) if (!resolve(fn, "Discord_" #fn)) return false
        RESOLVE(RunCallbacks);
        RESOLVE(ResetCallbacks);
        RESOLVE(Client_Init);
        RESOLVE(Client_Drop);
        RESOLVE(Client_SetApplicationId);
        RESOLVE(Client_ClearRichPresence);
        RESOLVE(Client_UpdateRichPresence);
        RESOLVE(ClientResult_Successful);
        RESOLVE(ClientResult_ErrorCode);
        RESOLVE(ClientResult_Drop);
        RESOLVE(Activity_Init);
        RESOLVE(Activity_Drop);
        RESOLVE(Activity_SetType);
        RESOLVE(Activity_SetDetails);
        RESOLVE(Activity_SetState);
        RESOLVE(Activity_SetAssets);
        RESOLVE(Activity_SetTimestamps);
        RESOLVE(ActivityAssets_Init);
        RESOLVE(ActivityAssets_Drop);
        RESOLVE(ActivityAssets_SetLargeImage);
        RESOLVE(ActivityAssets_SetLargeText);
        RESOLVE(ActivityAssets_SetSmallImage);
        RESOLVE(ActivityAssets_SetSmallText);
        RESOLVE(ActivityTimestamps_Init);
        RESOLVE(ActivityTimestamps_Drop);
        RESOLVE(ActivityTimestamps_SetStart);
#undef RESOLVE
        return true;
    }

    void Fill(Discord_Activity &activity, Status &status, uint64_t start) const {
        auto set = [](auto fn, auto *object, std::string &value) {
            Discord_String text{reinterpret_cast<uint8_t *>(value.data()), value.size()};
            fn(object, &text);
        };
        Activity_SetType(&activity, Discord_ActivityTypes_Playing);
        set(Activity_SetDetails, &activity, status.details);
        set(Activity_SetState, &activity, status.state);
        Discord_ActivityTimestamps time{};
        ActivityTimestamps_Init(&time);
        ActivityTimestamps_SetStart(&time, start);
        Activity_SetTimestamps(&activity, &time);
        ActivityTimestamps_Drop(&time);
        if (status.location.empty()) return;
        Discord_ActivityAssets assets{};
        ActivityAssets_Init(&assets);
        set(ActivityAssets_SetLargeImage, &assets, status.location);
        set(ActivityAssets_SetLargeText, &assets, status.details);
        if (status.actor >= 0 && status.actor < 3) {
            constexpr const char *keys[] = {"max", "monica", "ridepod"};
            constexpr const char *names[] = {"Max", "Monica", "Ridepod"};
            std::string key = keys[status.actor], name = names[status.actor];
            set(ActivityAssets_SetSmallImage, &assets, key);
            set(ActivityAssets_SetSmallText, &assets, name);
        }
        Activity_SetAssets(&activity, &assets);
        ActivityAssets_Drop(&assets);
    }
};
}
