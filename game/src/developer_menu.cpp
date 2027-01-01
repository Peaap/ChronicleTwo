#include "developer_menu.hpp"
#include "developer.hpp"
#include "platform/profile_document.hpp"
#include "platform/paths.hpp"
#include <format>
#include <future>
#include <chrono>
#include <cstdio>

namespace desktop_ui::developer {
namespace {
using namespace dc2::dev;
namespace fs = std::filesystem;
using Labels = std::vector<std::string>;
using Pair = std::array<datapacks::manager::Thumbnail,2>;
enum class Page { Main, Lab, Replays, Play, Browser, File, Loading, Preview, Trace, History, Timing, Statistics, Audio };
Page page;
std::string heading, detail, hint, path, file, source;
std::vector<vfs::Member> members;
std::vector<int> parents;
std::vector<Run> recordings;
std::future<Pair> worker;
Pair images;
Labels panel, history;
int offset{};
constexpr int per_page=10;
int stage{}, duration{}, selected{}, asset_row{};
bool invincible{}, actors{}, cancelled{};
constexpr std::array limits{0,300,1800,3600,18000};
constexpr std::array durations{"Manual stop","300 ticks","1,800 ticks","3,600 ticks","18,000 ticks"};
const char *On(bool flag) { return flag ? "On" : "Off"; }

std::string Short(const std::string &name) {
    if (name.size()<=37) return name;
    size_t offset = name.size()-34;
    while (offset<name.size() && (name[offset]&0xc0)==0x80) ++offset;
    return "..." + name.substr(offset);
}

void Show(Page next, HomeFocus &focus, Labels &labels, int row=0) {
    Labels choices, body;
    detail.clear();
    hint.clear();
    switch (next) {
    case Page::Main:
        heading="Developer Mode";
        choices={std::format("Developer Mode     {}",On(enabled))};
        if (enabled) choices.insert(choices.end(),{"Dungeon Lab","Replays","Asset browser",
            std::format("Event tracing     {}",On(trace)),std::format("Profiler     {}",On(profile_ticks)),
            "Export report"});
        detail=enabled ? result : "Enable tools for this session";
        hint=enabled ? "Diagnostics stay local to this profile" : "Off by default at launch";
        break;
    case Page::Lab:
        heading="Dungeon Lab";
        choices={std::format("{:02}   {}",stage+1,names[stage]),std::format("Invincible     {}",On(invincible)),
            std::format("Record     {}",durations[duration]),"Start and record"};
        detail="Progressive equipment   /   Seed 1234";
        hint="Stop with F8 or hold Select and press Start";
        break;
    case Page::Replays: {
        heading="Replays";
        recordings.clear();
        const auto dir=Root()/"Recordings";
        std::vector<fs::path> dirs;
        if (fs::is_directory(dir)) {
            for (const auto &child : fs::directory_iterator(dir))
                if (child.is_directory() && fs::is_regular_file(child.path()/"actions.dcl")) dirs.push_back(child.path());
        }
        std::ranges::sort(dirs,std::greater{});
        int skipped=0;
        for (const auto &folder : dirs) {
            auto meta=dc2::profile::ReadObject(folder/"session.json");
            if (!meta || !meta->contains("floor") || !meta->at("floor").is_number_integer() ||
                meta->at("floor")<1 || meta->at("floor")>names.size()) { ++skipped; continue; }
            const int index=meta->at("floor").get<int>()-1;
            recordings.push_back({.stage=index,.replay=folder/"actions.dcl"});
            choices.push_back(std::format("{:02}   {}",index+1,names[index]));
        }
        if (choices.empty()) detail="Record a run in Dungeon Lab first";
        hint=skipped ? std::format("{} invalid sessions skipped",skipped) : "Newest recordings first";
        break;
    }
    case Page::Play:
        heading=names[recordings.at(selected).stage];
        choices={"Play recording"};
        body={"Playback controls","F6    Pause or resume","F7    Advance one tick","F8    Stop and return",
              "Controller   /   Hold Select","Bottom button    Pause or resume","Left button    Advance one tick","Start    Stop and return",
              Short(PathsDisplay(recordings[selected].replay.parent_path().filename()))};
        detail=Short(PathsDisplay(recordings[selected].replay.parent_path().filename()));
        hint="F6 Pause   F7 Step   F8 Stop";
        break;
    case Page::Browser:
        heading=path.empty() ? "Asset browser" : Short(path);
        members=datapacks::Browse(path);
        for (const auto &entry : members) choices.push_back(Short(entry.name)+(entry.directory ? "  /" : ""));
        hint="Left or right to page   /   Back goes up";
        break;
    case Page::File: {
        heading=Short(file);
        const auto active=datapacks::Asset(PathsFromUtf8(file)).value_or(vfs::Ref{});
        if (!active) throw std::runtime_error("Missing file");
        const auto original=vfs::Find(datapacks::Base(),file);
        source=datapacks::IsReplacement(active) ? "GeoraMod" : "Base game";
        const auto size=vfs::Size(active).value_or(0);
        body={"Mounted file", Short(file), source, std::format("{} bytes",size), "Source", Short(active.Display())};
        if (original && original!=active)
            body.push_back(std::format("Original    {} bytes",vfs::Size(original).value_or(0)));
        if (vfs::FoldKey(file).ends_with(".png")) choices.push_back("Preview texture");
        detail=Short(active.Display());
        hint=Short(file);
        break;
    }
    case Page::Loading:
        heading="Reading texture";
        choices={"Cancel"};
        break;
    case Page::Preview:
        heading=Short(file);
        break;
    case Page::Trace:
        heading="Event tracing";
        choices={std::format("Capture     {}",On(trace)),"Gameplay events","Actor events","Clear history"};
        hint="Last 512 events   /   Newest first";
        break;
    case Page::History:
        heading=actors ? "Actor events" : "Gameplay events";
        if (history.empty()) body={"No events captured"};
        else {
            heading+=std::format("    {} / {}", offset/per_page+1, (history.size()+per_page-1)/per_page);
            body.assign(history.begin()+offset,history.begin()+std::min<int>(int(history.size()),offset+per_page));
            if (history.size()>per_page) choices={"Previous","Next"};
        }
        break;
    case Page::Timing:
        heading="Profiler";
        choices={std::format("Capture     {}",On(profile_ticks)),"Frame timings","Reset timings","Audio timings"};
        detail=Stats().front();
        hint="Rolling window of 1,800 gameplay ticks";
        break;
    case Page::Audio:
        heading="Audio timings";
        choices={"Refresh"};
        body=AudioStats();
        hint="Last 512 callbacks per device. Counts since launch.";
        break;
    case Page::Statistics:
        heading="Frame timings";
        body=Stats();
        body.push_back("Includes loading work within a tick");
        break;
    }
    if (next!=Page::Loading) choices.push_back("Back");
    labels=std::move(choices);
    panel=std::move(body);
    page=next;
    focus={};
    focus.Move(row,int(labels.size()));
    std::fprintf(stderr,"developer: page=%d rows=%zu\n",int(page),labels.size());
}

void Parent(HomeFocus &focus, Labels &labels) {
    switch (page) {
    case Page::Lab: return Show(Page::Main,focus,labels,1);
    case Page::Replays: return Show(Page::Main,focus,labels,2);
    case Page::Play: return Show(Page::Replays,focus,labels,selected);
    case Page::Browser:
        if (parents.empty()) {
            members.clear();
            return Show(Page::Main,focus,labels,3);
        } else {
            path=path.substr(0,path.rfind('/')==path.npos ? 0 : path.rfind('/'));
            const int row=parents.back();
            parents.pop_back();
            return Show(Page::Browser,focus,labels,row);
        }
    case Page::File: return Show(Page::Browser,focus,labels,asset_row);
    case Page::Preview: images={}; return Show(Page::File,focus,labels);
    case Page::Trace: return Show(Page::Main,focus,labels,4);
    case Page::History: return Show(Page::Trace,focus,labels,actors ? 2 : 1);
    case Page::Timing: return Show(Page::Main,focus,labels,5);
    case Page::Statistics: return Show(Page::Timing,focus,labels,1);
    case Page::Audio: return Show(Page::Timing,focus,labels,3);
    default: return;
    }
}
} // namespace

void Open(HomeFocus &focus, Labels &labels) {
    Show(Page::Main,focus,labels,returning ? 1 : 0);
    returning=false;
}
bool Step(HomeFocus &focus, Labels &labels, bool back, bool confirm, int horizontal) {
    const int row=focus.row;
    try {
        if (page==Page::Loading) {
            cancelled |= back || confirm;
            if (worker.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
                images=worker.get();
                if (cancelled) images={};
                Show(cancelled ? Page::File : Page::Preview,focus,labels);
            }
            return true;
        }
        if (back || (confirm && row==int(labels.size())-1)) {
            if (page==Page::Main) return false;
            Parent(focus,labels);
            return true;
        }
        if (horizontal && page==Page::History && labels.size()>1) {
            focus.Move(row+horizontal,int(labels.size()));
            return true;
        }
        if (horizontal && (page==Page::Browser || page==Page::History || page==Page::Replays))
            focus.Move(row+horizontal*HomeFocus::visible,int(labels.size()));
        if (!confirm && !(horizontal && page==Page::Lab && row<3)) return true;
        switch (page) {
        case Page::Main:
            if (!row) {
                enabled=!enabled;
                if (!enabled) { trace=profile_ticks=false; ClearTrace(); ResetTiming(); history.clear(); result.clear(); }
                Show(Page::Main,focus,labels);
            } else if (row==1) Show(Page::Lab,focus,labels);
            else if (row==2) Show(Page::Replays,focus,labels);
            else if (row==3) { path.clear(); parents.clear(); Show(Page::Browser,focus,labels); }
            else if (row==4) Show(Page::Trace,focus,labels);
            else if (row==5) Show(Page::Timing,focus,labels);
            else { Export(); detail="Saved in Developer / Reports"; }
            break;
        case Page::Lab: {
            const int dir=horizontal<0 ? -1 : 1;
            if (!row) stage=(stage+dir+int(names.size()))%int(names.size());
            if (row==1) invincible=!invincible;
            if (row==2) duration=(duration+dir+int(limits.size()))%int(limits.size());
            if (row==3) Request({.stage=stage,.invincible=invincible,.limit=limits[duration]});
            else Show(Page::Lab,focus,labels,row);
            break;
        }
        case Page::Replays: selected=row; Show(Page::Play,focus,labels); break;
        case Page::Play: Request(recordings.at(selected)); break;
        case Page::Browser: {
            const auto &entry=members.at(row);
            const auto next=path.empty() ? entry.name : path+"/"+entry.name;
            if (entry.directory) {
                parents.push_back(row);
                path=next;
                Show(Page::Browser,focus,labels);
            } else {
                file=next;
                asset_row=row;
                Show(Page::File,focus,labels);
            }
            break;
        }
        case Page::File:
            if (labels[row]=="Preview texture") {
                const auto active=datapacks::Asset(PathsFromUtf8(file)).value_or(vfs::Ref{}), base=vfs::Find(datapacks::Base(),file);
                cancelled=false;
                worker=std::async(std::launch::async,[active,base] {
                    Pair pair;
                    if (base && base!=active) pair[0]=datapacks::manager::Preview(base);
                    pair[1]=datapacks::manager::Preview(active);
                    return pair;
                });
                Show(Page::Loading,focus,labels);
            }
            break;
        case Page::Trace:
            if (!row) { trace=!trace; Show(Page::Trace,focus,labels); }
            else if (row==3) { ClearTrace(); detail="History cleared"; }
            else {
                actors=row==2;
                history=Events(actors);
                offset=0;
                Show(Page::History,focus,labels,history.size()>per_page ? 1 : 0);
            }
            break;
        case Page::History:
            if (row && offset+per_page<int(history.size())) offset+=per_page;
            else if (!row && offset>=per_page) offset-=per_page;
            Show(Page::History,focus,labels,row);
            break;
        case Page::Audio:
            Show(Page::Audio,focus,labels);
            break;
        case Page::Timing:
            if (row==3) { Show(Page::Audio,focus,labels); break; }
            if (!row) { profile_ticks=!profile_ticks; BreakInterval(); }
            if (row==2) ResetTiming();
            Show(row==1 ? Page::Statistics : Page::Timing,focus,labels,row==2 ? 2 : 0);
            break;
        default: break;
        }
    } catch (const std::exception &error) {
        if (page==Page::Loading) Show(Page::Browser,focus,labels,asset_row);
        detail=Short(error.what());
        std::fprintf(stderr,"developer: error %s\n",error.what());
    }
    return true;
}
const std::vector<std::string> &Panel() { return panel; }
std::string Heading() { return heading; }
std::string Detail(int row) {
    if (page==Page::Preview) return source;
    if (page==Page::Replays && row<int(recordings.size()))
        return Short(PathsDisplay(recordings[row].replay.parent_path().filename()));
    return detail;
}
std::string Hint() { return hint; }
bool ViewingPreview() { return page==Page::Preview; }
const datapacks::manager::Thumbnail &Image(int side) { return images.at(side); }
} // namespace desktop_ui::developer
