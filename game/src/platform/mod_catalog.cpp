#define WIN32_LEAN_AND_MEAN
#define NOMINMAX
#include <windows.h>
#include <winhttp.h>
#include <bcrypt.h>
#include "platform/mod_catalog.hpp"
#include "platform/archive_mount.hpp"
#include "platform/paths.hpp"
#include "platform/player_profile.hpp"
#include "platform/profile_document.hpp"
#include <algorithm>
#include <chrono>
#include <cstdlib>
#include <format>
#include <fstream>
#include <set>

namespace dc2::catalog {
namespace fs = std::filesystem;
using namespace datapacks::manager;
namespace {
constexpr uint32_t maxIndex=1<<20, maxZip=32<<20;
void Check(bool ok,const char *message) {
    if (!ok) throw std::runtime_error(message);
}
struct Http {
    HINTERNET value;
    explicit Http(HINTERNET h) : value(h) { Check(h!=nullptr,"Catalog connection failed."); }
    ~Http() { WinHttpCloseHandle(value); }
    Http(const Http &)=delete;
    Http &operator=(const Http &)=delete;
};

std::vector<uint8_t> Read(const Source &source,const std::string &name,uint32_t limit,Transfer &job) {
    Check(!job.cancel,"Cancelled.");
    std::vector<uint8_t> data;
    job.received=0;
    if (source.url.empty()) {
        Check(!source.local.empty() && datapacks::ReadFileBytes(source.local/name,data,limit),
              "Cannot read the local catalog file.");
        job.received=uint32_t(data.size());
        return data;
    }
    // A feed is a single operator-selected origin. Entries only provide a digest.
    const auto &base=source.url;
    Check(base.size()<1024 && base.ends_with('/') &&
          base.find_first_not_of("abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789-._/:")==base.npos &&
          base.find("..")==base.npos,"Invalid catalog address.");
    const bool secure=base.starts_with("https://");
    Check(secure || base.starts_with("http://127.0.0.1:"),"Catalog requires HTTPS.");
    const std::wstring url=PathsFromUtf8(base+name).wstring();
    URL_COMPONENTS parts{};
    parts.dwStructSize=sizeof(parts);
    parts.dwHostNameLength=parts.dwUrlPathLength=DWORD(-1);
    Check(WinHttpCrackUrl(url.c_str(),0,0,&parts) && parts.dwHostNameLength,"Invalid catalog URL.");
    std::wstring host(parts.lpszHostName,parts.dwHostNameLength);
    Check(secure || host==L"127.0.0.1","Insecure catalog host.");
    Http session(WinHttpOpen(L"GeoraMod/1",secure ? WINHTTP_ACCESS_TYPE_DEFAULT_PROXY : WINHTTP_ACCESS_TYPE_NO_PROXY,
        WINHTTP_NO_PROXY_NAME,WINHTTP_NO_PROXY_BYPASS,0));
    Check(WinHttpSetTimeouts(session.value,4000,5000,5000,8000),"Could not configure timeouts.");
    Http connection(WinHttpConnect(session.value,host.c_str(),parts.nPort,0));
    Http request(WinHttpOpenRequest(connection.value,L"GET",parts.lpszUrlPath,nullptr,WINHTTP_NO_REFERER,
        WINHTTP_DEFAULT_ACCEPT_TYPES,secure?WINHTTP_FLAG_SECURE:0));
    DWORD disabled=WINHTTP_DISABLE_REDIRECTS|WINHTTP_DISABLE_COOKIES|WINHTTP_DISABLE_AUTHENTICATION;
    Check(WinHttpSetOption(request.value,WINHTTP_OPTION_DISABLE_FEATURE,&disabled,sizeof(disabled)),
          "Could not configure download.");
    Check(WinHttpSendRequest(request.value,WINHTTP_NO_ADDITIONAL_HEADERS,0,WINHTTP_NO_REQUEST_DATA,0,0,0) &&
          WinHttpReceiveResponse(request.value,nullptr),"Catalog unavailable. Check your connection.");
    DWORD status=0,bytes=sizeof(status);
    Check(WinHttpQueryHeaders(request.value,WINHTTP_QUERY_STATUS_CODE|WINHTTP_QUERY_FLAG_NUMBER,
        WINHTTP_HEADER_NAME_BY_INDEX,&status,&bytes,WINHTTP_NO_HEADER_INDEX) && status==200,
        "Server did not return the requested file.");
    const auto start=std::chrono::steady_clock::now();
    std::array<uint8_t,32768> block;
    for (;;) {
        Check(!job.cancel,"Cancelled.");
        Check(std::chrono::steady_clock::now()-start<std::chrono::seconds(120),"Transfer timed out.");
        DWORD n=0;
        Check(WinHttpReadData(request.value,block.data(),DWORD(block.size()),&n),"Download interrupted.");
        if (!n) break;
        Check(data.size()+n<=limit,"Download exceeds the declared size.");
        data.insert(data.end(),block.begin(),block.begin()+n);
        job.received=uint32_t(data.size());
    }
    return data;
}

std::string Digest(std::vector<uint8_t> &data) {
    BCRYPT_ALG_HANDLE algorithm=nullptr;
    Check(BCryptOpenAlgorithmProvider(&algorithm,BCRYPT_SHA256_ALGORITHM,nullptr,0)==0,"SHA-256 unavailable.");
    uint8_t digest[32];
    auto status=BCryptHash(algorithm,nullptr,0,data.data(),ULONG(data.size()),digest,sizeof(digest));
    BCryptCloseAlgorithmProvider(algorithm,0);
    Check(status==0,"Could not verify package.");
    std::string hash;
    for (auto b:digest) hash+=std::format("{:02x}",b);
    return hash;
}
void Inspect(const fs::path &path,const Offer &offer,Transfer &job) {
    auto mount=ArchiveMountOpen(path);
    Check(mount && mount->Count()<=512,"Invalid or oversized ZIP.");
    uint64_t total=0;
    for (size_t i=0;i<mount->Count();++i) {
        Check(!job.cancel,"Cancelled.");
        auto key=vfs::FoldKey(mount->Name(i));
        const bool image=key=="preview.png" || (key.starts_with("textures/") && key.ends_with(".png"));
        Check(vfs::SafeRelative(mount->Name(i)) && (key=="chronicle.gameplay.json" || image ||
            (key.starts_with("audio/") && key.ends_with(".wav"))),"Unsupported file in mod package.");
        vfs::Ref file(mount,i);
        auto size=vfs::Size(file).value_or(UINT64_MAX);
        Check(size<=maxZip && (total+=size)<=64*1024*1024,"Expanded package is too large.");
        if (image) Check(!Preview(file,true).rgba.empty(),"Invalid or oversized picture.");
    }
    auto manifest=vfs::Find(mount,"chronicle.gameplay.json");
    std::vector<uint8_t> bytes;
    Check(manifest && datapacks::ReadFileBytes(manifest,bytes,maxIndex),"Missing gameplay manifest.");
    const auto doc=nlohmann::json::parse(bytes);
    Check(!doc.contains("party"),"Executable policies require manual installation.");
    auto pkg=balance::ParsePackage(doc,offer.package.source,{});
    const auto &listed=offer.package;
    Check(pkg.id==listed.id && pkg.version==listed.version && pkg.title==listed.title &&
        pkg.author==listed.author && pkg.description==listed.description && pkg.tags==listed.tags,
        "Package does not match its listing.");
}

void CheckTarget(const Draft &draft,const Offer &offer) {
    auto name=offer.package.source;
    auto matches=[&](const std::string &file) {
        const auto key=vfs::FoldKey(file);
        return key==name || key==name+".zip";
    };
    for (const auto *order:{&draft.priority,&draft.disabled,&draft.original})
        Check(!std::ranges::any_of(*order,matches),"This package name is already in use.");
    for (const auto &dir:{draft.directory,TextureDirectory(draft.directory)})
        Check(!fs::exists(dir/name) && !fs::exists(dir/(name+".zip")),"Package already exists. Reopen GeoraMod.");
}
} // namespace

Source Configured() {
    if (const char *url=std::getenv("DC2_MOD_CATALOG");url && *url) return {.url=url};
    const auto config=profile::Root()/"catalog-source.json";
    if (fs::exists(config)) {
        auto doc=profile::ReadObject(config);
        Check(doc && doc->contains("url") && doc->at("url").is_string(),"Check catalog-source.json.");
        return {.url=doc->at("url").get<std::string>()};
    }
    return {.local=PathsExecutable().parent_path()/"assets"/"mod-catalog",
            .url="https://raw.githubusercontent.com/Peaap/GeoraModDB/main/public/"};
}

std::vector<Offer> Parse(const nlohmann::json &doc) {
    const auto &rows=doc.at("packages");
    Check(doc.at("schema_version")==1 && rows.is_array() && rows.size()<=500,"Unsupported catalog.");
    std::set<std::string> seen;
    std::vector<Offer> out;
    for (const auto &row:rows) {
        auto pkg=balance::ParseMetadata(row.at("metadata"));
        const auto &id=pkg.id;
        Check(id.front()!='.' && id.back()!='.' && id.find("..")==id.npos && seen.insert(id).second,
              "Invalid or duplicate catalog ID.");
        pkg.source="gm-"+id;
        pkg.enabled=false;
        auto digest=row.at("sha256").get<std::string>();
        const auto &length=row.at("size"), &stamp=row.at("published");
        Check(digest.size()==64 && digest.find_first_not_of("0123456789abcdef")==digest.npos &&
              length.is_number_integer() && length>0 && length<=maxZip &&
              stamp.is_number_integer() && stamp>0 && stamp<=32503680000LL,"Invalid catalog entry.");
        out.push_back({std::move(pkg),std::move(digest),stamp.get<int64_t>(),length.get<uint32_t>()});
    }
    return out;
}

std::vector<Offer> Fetch(const Source &source,Transfer &job) {
    auto bytes=Read(source,"index.json",maxIndex,job);
    return Parse(nlohmann::json::parse(bytes));
}

Listing Install(const Source &source,const Offer &offer,const Draft &draft,Transfer &job) {
    Check(!SafeMode(),"Safe mode is read-only.");
    Check(!draft.directory.empty() && draft.directory.filename()=="GeoraMod","Invalid install location.");
    CheckTarget(draft,offer);
    auto bytes=Read(source,offer.digest+".zip",offer.bytes,job);
    Check(bytes.size()==offer.bytes && Digest(bytes)==offer.digest,"Download failed size or SHA-256 verification.");
    const auto name=offer.package.source+".zip";
    const auto parent=draft.directory.parent_path();
    fs::create_directories(parent);
    const auto temp=parent/std::format(".gm-stage-{}-{}",GetCurrentProcessId(),GetTickCount64());
    Check(fs::create_directory(temp),"Cannot create staging directory.");
    struct Cleanup {
        fs::path path;
        ~Cleanup() { std::error_code ec; fs::remove_all(path,ec); }
    } cleanup{temp};
    Draft staged;
    staged.directory=temp/"GeoraMod";
    staged.priority={name};
    fs::create_directory(staged.directory);
    const auto path=staged.directory/name;
    {
        std::ofstream file(path,std::ios::binary);
        file.write(reinterpret_cast<const char *>(bytes.data()),bytes.size());
        file.close();
        Check(bool(file),"Could not write mod ZIP. Check free space.");
    }
    Inspect(path,offer,job);
    {
        auto result=Validate(staged,datapacks::Base(),job.cancel);
        Check(!job.cancel,"Cancelled.");
        Check(result.complete && result.errors.empty(),"Package failed GeoraMod validation.");
    }
    auto current=Discover(draft.directory);
    CheckTarget(current,offer);
    for (const auto &entry:Browse(current,job.cancel))
        Check(entry.package.id!=offer.package.id,"A package with this ID is already installed.");
    for (const auto &entry:balance::Defaults())
        Check(entry.id!=offer.package.id,"This mod is already bundled.");
    Check(!job.cancel,"Cancelled.");
    fs::create_directories(draft.directory);
    const auto attrs=GetFileAttributesW(draft.directory.c_str());
    Check(attrs!=INVALID_FILE_ATTRIBUTES && !(attrs&FILE_ATTRIBUTE_REPARSE_POINT),"Check GeoraMod folder.");
    CheckTarget(draft,offer);
    const auto destination=draft.directory/name;
    Check(!job.cancel,"Cancelled.");
    Check(MoveFileW(path.c_str(),destination.c_str()),"Could not install ZIP. Check folder or existing files.");
    Draft installed;
    installed.directory=draft.directory;
    installed.disabled={offer.package.source};
    const std::atomic_bool done{false};
    return Browse(installed,done).at(0);
}
} // namespace dc2::catalog
