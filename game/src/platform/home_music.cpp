#include "platform/home_music.hpp"
#include "platform/paths.hpp"
#include "platform/player_profile.hpp"
#include "platform/window.hpp"
#include "audio/pcm.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <bit>
#include <cwctype>
#include <vector>
#include <format>
#include <fstream>
#include <future>
#include <mutex>
#define WIN32_LEAN_AND_MEAN
#define RECT WindowsRect
#include <windows.h>
#include <mfapi.h>
#include <mfidl.h>
#include <mfreadwrite.h>
#include <wrl/client.h>
#undef RECT

namespace dc2::home_music {
namespace fs = std::filesystem;
namespace {
using Microsoft::WRL::ComPtr;
// The supplied Fading Consciousness is AAC. Resolve Media Foundation only for
// that import so the rest of Home still works on Windows N without media features.
bool Convert(const fs::path &source, const fs::path &dest) {
    static auto mf = LoadLibraryExW(L"mfplat.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    static auto rw = LoadLibraryExW(L"mfreadwrite.dll", nullptr, LOAD_LIBRARY_SEARCH_SYSTEM32);
    if (!mf || !rw) return false;
    auto startup = std::bit_cast<decltype(&MFStartup)>(GetProcAddress(mf,"MFStartup"));
    auto shutdown = std::bit_cast<decltype(&MFShutdown)>(GetProcAddress(mf,"MFShutdown"));
    auto type = std::bit_cast<decltype(&MFCreateMediaType)>(GetProcAddress(mf,"MFCreateMediaType"));
    auto open = std::bit_cast<decltype(&MFCreateSourceReaderFromURL)>(GetProcAddress(rw,"MFCreateSourceReaderFromURL"));
    if (!startup || !shutdown || !type || !open || FAILED(CoInitializeEx(nullptr,COINIT_MULTITHREADED))) return false;
    struct Apartment { ~Apartment() { CoUninitialize(); } } apartment;
    if (FAILED(startup(MF_VERSION,MFSTARTUP_FULL))) return false;
    struct Lifetime { decltype(shutdown) stop; ~Lifetime() { stop(); } } lifetime{shutdown};
    ComPtr<IMFSourceReader> reader;
    ComPtr<IMFMediaType> format;
    constexpr DWORD stream = MF_SOURCE_READER_FIRST_AUDIO_STREAM;
    if (FAILED(open(source.c_str(),nullptr,&reader)) || FAILED(type(&format)) ||
        FAILED(format->SetGUID(MF_MT_MAJOR_TYPE,MFMediaType_Audio)) ||
        FAILED(format->SetGUID(MF_MT_SUBTYPE,MFAudioFormat_PCM)) ||
        FAILED(reader->SetCurrentMediaType(stream,nullptr,format.Get())) ||
        FAILED(reader->GetCurrentMediaType(stream,format.ReleaseAndGetAddressOf()))) return false;
    UINT32 rate=0, channels=0, bits=0;
    if (FAILED(format->GetUINT32(MF_MT_AUDIO_SAMPLES_PER_SECOND,&rate)) ||
        FAILED(format->GetUINT32(MF_MT_AUDIO_NUM_CHANNELS,&channels)) ||
        FAILED(format->GetUINT32(MF_MT_AUDIO_BITS_PER_SAMPLE,&bits)) ||
        bits!=16 || channels!=2 || rate<8000 || rate>192000) return false;
    std::ofstream file(dest,std::ios::binary);
    file.exceptions(std::ios::badbit | std::ios::failbit);
    const auto put = [&](uint32_t word) { file.write(reinterpret_cast<const char *>(&word),4); };
    file.write("RIFF",4);
    put(0);
    file.write("WAVEfmt ",8);
    put(16); put(1 | (channels<<16)); put(rate); put(rate*4); put(4 | (bits<<16));
    file.write("data",4);
    put(0);
    DWORD total=0;
    for (;;) {
        ComPtr<IMFSample> sample;
        DWORD flags=0;
        if (FAILED(reader->ReadSample(stream,0,nullptr,&flags,nullptr,&sample)) ||
            (flags & (MF_SOURCE_READERF_ERROR | MF_SOURCE_READERF_CURRENTMEDIATYPECHANGED))) return false;
        if (flags & MF_SOURCE_READERF_ENDOFSTREAM) break;
        if (!sample) continue;
        ComPtr<IMFMediaBuffer> buffer;
        BYTE *data=nullptr;
        DWORD bytes=0;
        if (FAILED(sample->ConvertToContiguousBuffer(&buffer)) || FAILED(buffer->Lock(&data,nullptr,&bytes))) return false;
        struct Unlock { IMFMediaBuffer *buffer; ~Unlock() { buffer->Unlock(); } } unlock{buffer.Get()};
        if (bytes>128*1024*1024-total) return false;
        file.write(reinterpret_cast<const char *>(data),bytes);
        total+=bytes;
    }
    file.seekp(4); put(36+total);
    file.seekp(40); put(total);
    file.close();
    return total>0;
}

const wchar_t *Title(const fs::path &path) {
    auto name=path.stem().wstring();
    constexpr std::wstring_view prefix=L"Duhemsounds - ";
    if (name.starts_with(prefix)) name.erase(0,prefix.size());
    if (name==L"01 Fading Consciousness (From _Dark Chronicle_)" || name==L"Fading Consciousness")
        return L"Fading Consciousness";
    if (name==L"Flower Garden (From Dark Chronicle)" || name==L"Flower Garden") return L"Flower Garden";
    if (name==L"Garden of Memories - Dark Chronicle  Cover by Duhemsounds" || name==L"Garden of Memories")
        return L"Garden of Memories";
    return nullptr;
}

struct Picker {
    std::mutex mutex;
    bool choosing=false;
    std::future<Result> job;
    fs::path profile;
    std::string status="Download and extract the Title folder first.";
};
// SDL can complete a native dialog on another thread, even after leaving Home.
Picker &State() { static Picker picker; return picker; }
void SDLCALL Selected(void *, const char *const *list, int) {
    auto &picker=State();
    std::lock_guard lock(picker.mutex);
    picker.choosing=false;
    if (!list || !list[0]) {
        picker.status=list ? "Import cancelled." : "Could not open the folder picker.";
        return;
    }
    try {
        picker.job=std::async(std::launch::async,Import,PathsFromUtf8(list[0]),picker.profile);
        picker.status="Importing title music...";
    } catch (...) { picker.status="Could not start import."; }
}
}

Result Import(const fs::path &source, const fs::path &profile) {
    auto dir=profile/"soundtrack"/"home";
    Result result;
    for (auto &entry : fs::directory_iterator(source)) {
        auto title=Title(entry.path());
        if (!title || !fs::is_regular_file(entry.symlink_status())) continue;
        auto ext=entry.path().extension().wstring();
        std::ranges::transform(ext,ext.begin(),[](wchar_t c){ return std::towlower(c); });
        if (ext!=L".wav" && ext!=L".m4a" && ext!=L".ogg" && ext!=L".flac") continue;
        auto base=std::wstring(L"Duhemsounds - ")+title;
        if (fs::exists(dir/(base+L".wav")) || fs::exists(dir/(base+L".flac")) || fs::exists(dir/(base+L".ogg"))) {
            ++result.existing;
            continue;
        }
        auto dest=dir/(base+(ext==L".m4a" ? L".wav" : ext));
        auto temp=dir/(base+L"."+std::to_wstring(GetCurrentProcessId())+L".part");
        try {
            fs::create_directories(dir);
            if (entry.file_size()>128*1024*1024 || fs::exists(temp)) { ++result.failed; continue; }
            bool ok=ext==L".m4a" ? Convert(entry.path(),temp) : fs::copy_file(entry.path(),temp);
            if (ok) {
                std::ifstream input(temp,std::ios::binary);
                std::vector<uint8_t> bytes(fs::file_size(temp));
                std::string error;
                ok=input.read(reinterpret_cast<char *>(bytes.data()),bytes.size()) &&
                   audio::LoadPcmTrack(bytes,dest.extension().string(),error);
            }
            if (ok && MoveFileW(temp.c_str(),dest.c_str())) { ++result.added; continue; }
        } catch (const std::exception &) {}
        std::error_code ec;
        fs::remove(temp,ec);
        ++result.failed;
    }
    return result;
}

void Choose() {
    auto &picker=State();
    {
        std::lock_guard lock(picker.mutex);
        if (picker.choosing || picker.job.valid()) return;
        picker.choosing=true;
        picker.profile=profile::Root();
    }
    SDL_ShowOpenFolderDialog(Selected,nullptr,WindowHandle(),nullptr,false);
}

std::string Status() {
    auto &picker=State();
    std::lock_guard lock(picker.mutex);
    if (picker.job.valid() && picker.job.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
        try {
            auto r=picker.job.get();
            if (r.failed) picker.status=std::format("{} added, {} failed. Check audio files.",r.added,r.failed);
            else if (r.added) picker.status=std::format("{} added. Reopen Home to hear them.",r.added);
            else picker.status=r.existing ? "Already in your playlist." : "No matching songs. Choose the Title folder.";
        } catch (...) { picker.status="Could not read the selected folder."; }
    }
    return picker.status;
}
}
