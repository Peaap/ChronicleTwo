#include "common.h"
#include "platform/world_packs.hpp"
#include "mainloop.hpp"
#include "render/renderer.hpp"
#include "text/lettering.hpp"
#include "georamod_loader.hpp"
#include "gfx/texture_init.hpp"
#include "platform/native_plugins.hpp"
#include "platform/input.hpp"
#include "platform/config.hpp"
#include "platform/player_profile.hpp"
#include "platform/profile_document.hpp"
#include "platform/gameplay_balance.hpp"
#include "platform/mod_catalog.hpp"
#include <random>
#include "chronicle_plugin.h"
#include "menu_mouse.hpp"
#include "gamepad.hpp"
#include "mglib.hpp"
#include "menudraw.hpp"
#include "menucommon.hpp"
#include "font.hpp"
#include "options/rows.hpp"
#include "snd_mngr.hpp"
#include "gamedata.hpp"
#include <yoga/Yoga.h>
#include <future>
#include <chrono>
#include <format>
#include <cmath>
#include <utility>

namespace desktop_ui::loader {
using dc2::ui::Rect;
namespace plugins = dc2::plugins;
namespace catalog = dc2::catalog;
namespace {
constexpr int shown = 7, controls = 5;
constexpr const char *titles[] = {"Mods","Plugins","Assets","Mod Browser"};
static_assert(std::size(titles) == Count);
constexpr const char *filters[] = {"All","On","Off","Issues"};
enum class Focus { List, Actions, Config, Search, Discard, Preset };
constexpr const char *sortNames[] = {"New","Trending","Popular","Surprise"};
constexpr const char *periodNames[] = {"All time","Last 7 days","Last 30 days"};
constexpr int days[] = {0,7,30};
int64_t Now() {
    using namespace std::chrono;
    return duration_cast<seconds>(system_clock::now().time_since_epoch()).count();
}
struct Item {
    Listing data;
    int order = -1, plugin = -1;
    std::string query;
    int64_t opens = 0, recent = 0;
    int offer = -1;
    Tab Category() const { return plugin >= 0 ? Plugins : data.asset_pack ? Assets : Mods; }
    std::string Key() const {
        return (plugin>=0 ? "plugin/" : Pkg().bundled ? "builtin/" : "pack/") + Pkg().source;
    }
    const balance::Package &Pkg() const { return data.package; }
    bool External() const { return !Pkg().bundled && plugin < 0 && offer<0; }
    bool Editable() const {
        return plugin >= 0 ? plugins::Report()[plugin].loaded && !plugins::Report()[plugin].settings.empty()
                           : !Pkg().rules.empty();
    }
};
struct Loader {
    int sort = 0, period = 0, galleryFirst = 0;
    int fromBrowser = -1;
    catalog::Source source;
    std::vector<catalog::Offer> offers;
    bool availableOnly=false, fetched=false, prompt=false, cancelSelected=false;
    std::string catalogStatus;
    std::optional<nlohmann::json> history;
    int tab = Mods, filter = 0, selected = 0, first = 0, action = 0, field = 0, top = 0;
    int held = 0, ticks = 0, dragging = -1;
    std::string search, original, notice;
    int slider = -1;
    bool scrolling = false;
    MenuMouseSample pointer;
    bool Hover(Rect r) const {
        return pointer.pointing && r.Contains(pointer.x, pointer.y);
    }
    std::vector<Item> items;
    std::vector<int> visible;
    std::vector<balance::Control> rules;
    std::vector<plugins::Setting> settings;
    std::vector<int> original_values;
    Focus focus = Focus::List;
    bool discard = false;
    bool loading = false;
    Action pending = Action::None;
    auto Current() const -> const Item * {
        return visible.empty() ? nullptr : &items.at(visible.at(selected));
    }
    int Fields() const { return int(rules.size()+settings.size()); }
    int Value(int i) const { return rules.empty() ? settings[i].value : rules[i].value; }
    bool Dirty() const {
        for (int i=0; i<Fields(); ++i) if (Value(i) != original_values.at(i)) return true;
        return false;
    }
    void Inspect() {
        field = top = action = 0;
        original_values.clear();
        settings.clear();
        rules.clear();
        if (auto item = Current(); tab != Browser && item && item->Editable()) {
            if (item->plugin >= 0) settings = plugins::Report()[item->plugin].settings;
            else rules = balance::Controls(item->Pkg());
        }
        for (int i=0; i<Fields(); ++i) original_values.push_back(Value(i));
    }
    void Select(int n) {
        selected = std::clamp(n,0,std::max(0,int(visible.size())-1));
        first = std::clamp(first,std::max(0,selected-shown+1),selected);
        if (tab == Browser) {
            int row = selected/Layout::columns;
            galleryFirst = std::clamp(galleryFirst/Layout::columns,std::max(0,row-1),row)*Layout::columns;
        }
        Inspect();
    }
};
Loader ui;
struct CatalogJob {
    catalog::Transfer transfer;
    std::future<std::vector<catalog::Offer>> feed;
    std::future<Listing> install;
    ~CatalogJob() { transfer.cancel=true; }
    bool Busy() const { return feed.valid() || install.valid(); }
};
CatalogJob job;
struct Scan {
    std::atomic_bool cancel = false;
    std::future<std::vector<Listing>> worker;
    ~Scan() { cancel = true; if (worker.valid()) worker.wait(); }
};
Scan scan;
bool Matches(const Item &it,int tab) {
    if (it.offer>=0) return tab==Browser;
    return tab == it.Category() || tab == Browser;
}
// Local catalog activity is profile-specific. Store totals and only seven daily buckets.
void Activity(Item &item, bool opened) {
    if (!ui.history) return;
    auto &doc = *ui.history;
    const auto key = item.Key();
    auto existing = doc.find(key);
    if (existing == doc.end() && !opened) return;
    auto entry = existing == doc.end() ? nlohmann::json::object() : *existing;
    if (!entry.is_object()) return;
    auto count = [&](const std::string &field) -> int64_t {
        auto it = entry.find(field);
        return it!=entry.end() && it->is_number_integer() ? std::clamp<int64_t>(it->get<int64_t>(),0,INT32_MAX) : 0;
    };
    int64_t day = Now()/86400;
    item.opens = count("opens") + opened;
    item.recent = 0;
    nlohmann::json next = {{"opens",item.opens}};
    for (int i=0;i<7;++i) {
        auto date = std::to_string(day-i);
        auto n = count(date) + (opened && i==0);
        if (n) next[date] = n;
        item.recent += n;
    }
    if (opened) {
        doc[key] = std::move(next);
        if (!dc2::profile::WriteObject(dc2::profile::Root()/"browser.json",doc))
            ui.notice = "Could not save local browser history.";
    }
}
bool CanReorder() {
    return !SafeMode() && (ui.tab == Mods || ui.tab == Assets) && !ui.filter && ui.search.empty();
}
bool Same(const std::string &file,const std::string &name) {
    return file == name || file == name + ".zip";
}
std::string Issue(const Item &it,const Review &review) {
    if (!it.data.issue.empty()) return it.data.issue;
    if (!it.External()) return {};
    auto &key = it.Pkg().source;
    for (const auto *lines : {&review.errors,&review.warnings})
        for (const auto &line : *lines)
            if (line.starts_with(key + " - ") || line.starts_with(key + " / ") ||
                line.starts_with(key + ".zip / ")) return line.substr(key.size()+3);
    for (const auto &c : review.conflicts) {
        if (Same(c.overridden,key)) return "Overridden by " + c.winner + " / " + c.path;
        if (Same(c.winner,key)) return "Takes priority over " + c.overridden + " / " + c.path;
    }
    return {};
}
void Filter(const Review &review,int keep=-1) {
    ui.visible.clear();
    auto needle = vfs::FoldKey(ui.search);
    const auto since = Now()-days[ui.period]*86400LL;
    for (int n=0; n<int(ui.items.size()); ++n) {
        auto &it = ui.items[n];
        if (!Matches(it,ui.tab) || it.query.find(needle) == std::string::npos) continue;
        if (ui.tab==Browser && ui.period && it.data.modified<since) continue;
        if (ui.tab==Browser && ui.availableOnly && it.offer<0) continue;
        if (it.offer>=0 && ui.filter) continue;
        if ((ui.filter == 1 && !it.Pkg().enabled) || (ui.filter == 2 && it.Pkg().enabled) ||
            (ui.filter == 3 && Issue(it,review).empty())) continue;
        ui.visible.push_back(n);
    }
    if (ui.tab == Browser) {
        ui.galleryFirst=0;
        if (ui.sort==3) {
            static std::mt19937 rng{std::random_device{}()};
            std::ranges::shuffle(ui.visible,rng);
        } else {
            std::ranges::stable_sort(ui.visible,std::greater{},[](int i) {
                const auto &it=ui.items[i];
                return std::pair{ui.sort==1 ? it.recent : ui.sort==2 ? it.opens : int64_t(it.offer>=0),it.data.modified};
            });
        }
    } else std::ranges::stable_sort(ui.visible,{},[](int i){return ui.items[i].order;});
    auto pos = std::ranges::find(ui.visible,keep);
    ui.first = 0;
    ui.Select(pos == ui.visible.end() ? 0 : int(pos-ui.visible.begin()));
}
std::string SearchText(const balance::Package &pkg) {
    std::string text=pkg.title+" "+pkg.source+" "+pkg.id+" "+pkg.author+" "+pkg.description;
    for (auto &tag:pkg.tags) text+=" "+tag;
    return vfs::FoldKey(text);
}
void AppendOffers() {
    for (int i=0;i<int(ui.offers.size());++i) {
        const auto &offer=ui.offers[i];
        if (std::ranges::any_of(ui.items,[&](const Item &it) {
            auto name=vfs::FoldKey(it.Pkg().source);
            return it.Pkg().id==offer.package.id || name==offer.package.source || name==offer.package.source+".zip";
        })) continue;
        Item entry;
        entry.data.package=offer.package;
        entry.data.modified=offer.published;
        entry.query=SearchText(offer.package);
        entry.offer=i;
        Activity(entry,false);
        ui.items.push_back(std::move(entry));
    }
}
void FetchCatalog() {
    if (job.Busy()) return;
    ui.fetched=true;
    ui.catalogStatus.clear();
    job.transfer.cancel=false;
    job.transfer.received=0;
    try {
        ui.source=catalog::Configured();
        job.feed=std::async(std::launch::async,catalog::Fetch,ui.source,std::ref(job.transfer));
    } catch (const std::exception &) { ui.catalogStatus="Check catalog-source.json."; }
}
void Index(std::vector<Listing> rows, const Review &review) {
    ui.items.clear();
    ui.history = dc2::profile::ReadObject(dc2::profile::Root()/"browser.json");
    int index = 0;
    auto add = [&](Listing row, int plugin=-1) {
        auto text=SearchText(row.package);
        ui.items.push_back({std::move(row),index++,plugin,std::move(text)});
        Activity(ui.items.back(),false);
    };
    for (auto &row : rows) add(std::move(row));
    for (int i=0; i<int(plugins::Report().size()); ++i) {
        const auto &p = plugins::Report()[i];
        Listing row;
        auto &pkg = row.package;
        pkg.title = pkg.id = pkg.source = p.id;
        pkg.version = std::to_string(p.version);
        pkg.description = p.detail;
        pkg.tags = {p.wasm ? "WebAssembly" : "Native DLL"};
        pkg.enabled = p.loaded;
        if (!p.loaded && p.detail!="Disabled") row.issue = p.detail;
        add(std::move(row),i);
    }
    for (auto &pkg : balance::Defaults()) {
        Listing row;
        row.package = std::move(pkg);
        add(std::move(row));
    }
    AppendOffers();
    ui.loading = false;
    Filter(review);
}
void OrderChanged(Draft &draft, Review &review, int id) {
    review = {};
    for (auto &it : ui.items) {
        if (!it.External()) continue;
        auto &pkg = it.data.package;
        auto pos = std::ranges::find(draft.priority,pkg.source);
        pkg.enabled = pos != draft.priority.end();
        it.order = int(pos-draft.priority.begin());
        if (!pkg.enabled) it.order += int(std::ranges::find(draft.disabled,pkg.source)-draft.disabled.begin());
    }
    Filter(review,id);
    ui.notice = "Order changed. Review before saving.";
}
bool PollCatalog(Draft &draft,Review &review,bool back) {
    using namespace std::chrono_literals;
    if (!job.Busy()) return false;
    // Allow normal navigation while waiting for a listing. Never replace the
    // item list under another tab's editor or an open installation prompt.
    if (job.feed.valid() && ui.tab!=Browser) return false;
    if (back && (job.install.valid() || ui.focus==Focus::List)) job.transfer.cancel=true;
    try {
        if (job.feed.valid()) {
            if (job.feed.wait_for(0s)!=std::future_status::ready) return false;
            auto offers=job.feed.get();
            if (job.transfer.cancel) { ui.catalogStatus="Refresh cancelled."; return true; }
            std::erase_if(ui.items,[](const Item &it){return it.offer>=0;});
            ui.offers=std::move(offers);
            AppendOffers();
            Filter(review);
            ui.catalogStatus=ui.source.url.empty()?"Offline starter catalog":"";
            std::fprintf(stderr,"catalog: %zu listings (%s)\n",ui.offers.size(),ui.source.url.empty()?"offline":"network");
        } else {
            if (job.install.wait_for(0s)!=std::future_status::ready) return true;
            auto listing=job.install.get();
            const auto id=ui.visible.at(ui.selected);
            auto &item=ui.items.at(id);
            draft.disabled.push_back(listing.package.source);
            std::fprintf(stderr,"catalog: installed disabled %s\n",listing.package.source.c_str());
            item.data=std::move(listing);
            item.offer=-1;
            item.query=SearchText(item.Pkg());
            ReleaseCovers();
            ui.prompt=false;
            ui.availableOnly=false;
            ui.tab=Mods;
            ui.filter=0;
            ui.search.clear();
            ui.fromBrowser=id;
            OrderChanged(draft,review,id);
            ui.notice="Installed. Enable the mod, then Apply & Restart.";
        }
    } catch (const std::exception &err) {
        std::fprintf(stderr,"catalog: %s\n",err.what());
        if (ui.prompt) {
            ui.prompt=false;
            ui.notice=job.transfer.cancel?"Install cancelled.":std::string("Install failed. ")+err.what();
        } else if (!job.transfer.cancel && ui.offers.empty() && !ui.source.local.empty() &&
                   !ui.source.url.empty() && std::filesystem::is_regular_file(ui.source.local/"index.json")) {
            ui.source.url.clear();
            job.feed=std::async(std::launch::async,catalog::Fetch,ui.source,std::ref(job.transfer));
        } else ui.catalogStatus=job.transfer.cancel?"Refresh cancelled.":"Catalog unavailable. Select Refresh to retry.";
    }
    return true;
}
const Layout &Bounds() {
    const gfx::UiAnchorScope scope({.layer = gfx::UiLayer::Menu});
    const auto e = mgPortVisibleUiExtent(gfx::kMainTarget);
    Rect v{int(std::round(e.left)), int(std::round(e.top)), int(std::round(e.right-e.left)), int(std::round(e.bottom-e.top))};
    static Layout layout;
    static Rect last{};
    if (last.x!=v.x || last.y!=v.y || last.w!=v.w || last.h!=v.h) {
        last = v;
        layout = Arrange(v);
    }
    return layout;
}
} // namespace

Rect CreditBounds() { return Bounds().credit; }

Layout Arrange(Rect v) {
    // Menu coordinates have a 5:4 pixel aspect. Cap the width on ultrawide displays.
    Layout l{};
    l.window = v;
    int w = std::min(740, v.w - std::max(20,v.w/11));
    int x = v.x + (v.w-w)/2;
    int y = v.y + (v.h-468)/2;
    int gap = 7;
    l.banner = {x,y,w,66};
    int creditWidth = std::min(180,w/2-120);
    l.credit = {x+w-creditWidth,y+15,creditWidth,40};
    int bar = y+71;
    l.apply = {x+w-std::max(76,w*13/100),bar,std::max(76,w*13/100),24};
    l.filter = {l.apply.x-40,bar,35,24};
    l.search = {l.filter.x-w/6-5,bar,w/6,24};
    int tabWidth = l.search.x-6-x;
    constexpr int cuts[Count+1] = {0,23,48,72,100};
    for (int i=0; i<Count; ++i)
        l.tabs[i]={x+tabWidth*cuts[i]/100,bar,tabWidth*cuts[i+1]/100-tabWidth*cuts[i]/100,24};
    auto root = YGNodeNew();
    YGNodeStyleSetFlexDirection(root,YGFlexDirectionRow);
    YGNodeStyleSetGap(root,YGGutterColumn,gap);
    YGNodeRef panels[3];
    int weights[] = {34,39,27};
    for (unsigned i=0; i<3; ++i) {
        panels[i] = YGNodeNew();
        YGNodeInsertChild(root,panels[i],i);
        YGNodeStyleSetFlexGrow(panels[i],weights[i]);
        YGNodeStyleSetFlexBasis(panels[i],0);
    }
    YGNodeCalculateLayout(root,w,307,YGDirectionLTR);
    auto rect = [&](YGNodeRef n) -> Rect {
        return {x+int(YGNodeLayoutGetLeft(n)),y+106,int(YGNodeLayoutGetWidth(n)),int(YGNodeLayoutGetHeight(n))};
    };
    l.list=rect(panels[0]); l.info=rect(panels[1]); l.config=rect(panels[2]);
    YGNodeFreeRecursive(root);
    for (int i=0; i<shown; ++i) l.entries[i]={l.list.x+6,l.list.y+7+i*42,l.list.w-17,38};
    l.scroll={l.list.Right()-7,l.list.y+8,3,l.list.h-16};
    for (int i=0; i<controls; ++i) l.fields[i]={l.config.x+8,l.config.y+34+i*43,l.config.w-16,42};
    l.reset={l.config.x+8,l.config.Bottom()-49,l.config.w-16,19};
    l.save={l.config.x+8,l.config.Bottom()-27,l.config.w-16,21};
    int ww=(l.info.w-22)/3;
    for (int i=0;i<3;++i) l.actions[i]={l.info.x+7+(ww+4)*i,l.info.Bottom()-32,ww,23};
    l.footer={x,y+420,w,46};
    l.back={x+w-75,l.footer.y,75,20};
    l.utility={x,l.footer.y,95,20};
    l.preset={l.utility.Right()+5,l.footer.y,110,20};
    for (int i=0;i<4;++i) l.sorts[i]={x+5+i*67,y+109,62,19};
    l.period={x+w-96,y+109,90,19};
    for (int i=0;i<Layout::pageSize;++i) {
        int col=i%Layout::columns, pitch=(w-4)/Layout::columns;
        l.cards[i]={x+6+col*pitch,y+134+(i/Layout::columns)*140,pitch-8,133};
    }
    l.prev={x,l.footer.y,35,20};
    l.next={x+40,l.footer.y,35,20};
    int free=l.period.x-l.sorts[3].Right()-12;
    int bw=std::min(74,free/2);
    l.available={l.sorts[3].Right()+6,y+109,bw,19};
    l.refresh={l.available.Right()+3,y+109,bw,19};
    l.dialog={x+w/2-188,y+141,376,238};
    l.install={l.dialog.x+13,l.dialog.Bottom()-40,169,27};
    l.cancel={l.dialog.Right()-182,l.install.y,169,27};
    return l;
}

std::string Details() {
    auto item=ui.Current();
    if (!item) return {};
    const auto &p=item->Pkg();
    std::string out=p.title+"\n"+p.id+"\n"+p.description;
    if (item->plugin>=0) {
        const auto &row=plugins::Report().at(item->plugin);
        if (row.events) out+=std::format("\n{} events / {:.2f} us average",row.events,row.total_ns/(1000.0*row.events));
        for (auto &dep:row.dependencies) out+="\n"+dep;
    } else {
        out+="\n"+p.source+"\n"+item->data.issue;
    }
    return out;
}
void Reviewed(const Review &review) {
    Filter(review,ui.Current()?ui.visible[ui.selected]:-1);
}
void Close() {
    job.transfer.cancel=true;
    scan.cancel = true;
    ReleaseCovers();
    InputSetTextEntry(false);
    ui = {};
}
void Open(const Draft &draft) {
    Close();
    scan.cancel = false;
    if (draft.priority.empty() && draft.disabled.empty()) Index({},{});
    else {
        ui.loading = true;
        scan.worker = std::async(std::launch::async,Browse,draft,std::cref(scan.cancel));
    }
}

bool ReadSearch(std::string &text) {
    bool done = false;
    for (char ch : InputTakeText()) {
        if (ch == '\r') done = true;
        else if (ch == '\b' && !text.empty()) text.pop_back();
        else if (ch == 127) text.clear();
        else if (ch >= 32 && text.size()<48) text += ch;
    }
    return done;
}

Action Run(Draft &draft, Review &review, bool importable, std::string &status) {
    const auto &l = Bounds();
    if (ui.focus != Focus::Config) ui.slider = -1;
    const auto &mouse = MenuMouseTake();
    ui.pointer = mouse;
    if (!mouse.pointing || !(mouse.held & 1)) ui.scrolling = false;
    const int down = GamePad__2.GetPadDown();
    const bool click = mouse.pointing && (mouse.clicked & 1);
    auto hit = [&](Rect box) { return click && box.Contains(mouse.x,mouse.y); };
    const bool back = (down & (LanguageCode ? PAD_CIRCLE : PAD_CROSS)) || (mouse.clicked & 2) || hit(l.back);
    const bool confirm = down & (LanguageCode ? PAD_CROSS : PAD_CIRCLE);
    if (down || click || mouse.wheel) {
        status.clear();
        ui.notice.clear();
    }
    if (ui.loading) {
        if (back) { scan.cancel = true; ui.notice = "Closing..."; }
        else if (down & PAD_START) ui.pending = Action::Review;
        else if (hit(l.apply) && !SafeMode()) ui.pending = Action::Restart;
        if (ui.pending != Action::None && !scan.cancel) ui.notice = "Review will start after indexing.";
        if (scan.worker.wait_for(std::chrono::seconds(0)) != std::future_status::ready) return Action::None;
        ui.loading = false;
        auto rows = scan.worker.get();
        if (scan.cancel) return Action::Close;
        Index(std::move(rows),review);
        ui.notice.clear();
        if (ui.pending != Action::None) return std::exchange(ui.pending,Action::None);
    }
    if (ui.tab==Browser && !ui.fetched && !SafeMode() && !std::getenv("DC2_CATALOG_OFFLINE")) FetchCatalog();
    if (PollCatalog(draft,review,back)) return Action::None;
    auto repeat = [&](int n) {
        if (n != ui.held) { ui.held=n; ui.ticks=0; }
        return !ui.ticks++ || (ui.ticks > 20 && ui.ticks % 6 == 0);
    };
    float x = GamePad__2.GetLXf(), y = GamePad__2.GetLYf();
    int held = GamePad__2.GetPadOn() & (PAD_UP|PAD_DOWN|PAD_LEFT|PAD_RIGHT);
    if (!held && std::max(std::abs(x),std::abs(y)) > 0.55f)
        held = std::abs(x)>std::abs(y) ? (x<0 ? PAD_LEFT:PAD_RIGHT) : (y<0 ? PAD_UP:PAD_DOWN);
    int nav = repeat(held) ? held : 0;
    int dx = !!(nav & PAD_RIGHT)-!!(nav & PAD_LEFT);
    int dy = !!(nav & PAD_DOWN)-!!(nav & PAD_UP);
    int page = !!(down & PAD_R2)-!!(down & PAD_L2);
    if (ui.focus==Focus::List && std::abs(GamePad__2.GetRYf())>0.6f && !held)
        dy = ui.ticks%6 ? 0 : (GamePad__2.GetRYf()<0 ? -1:1);
    int wheel = (mouse.wheel < 0)-(mouse.wheel > 0);
    auto focus = [&](Focus next) {
        ui.focus = next;
        InputSetTextEntry(next == Focus::Search);
    };
    if (back) MenuSePlay(SYSTEM_SE_CANCEL);
    else if (confirm || click || (down & (PAD_SQUARE|PAD_TRIANGLE))) MenuSePlay(SYSTEM_SE_DECIDE);
    else if (dx || dy || page || wheel || (down & (PAD_L1|PAD_R1))) MenuMouseCursorSound();

    if (ui.prompt) {
        if (dx || dy) ui.cancelSelected=!ui.cancelSelected;
        if (back || hit(l.cancel) || (confirm && ui.cancelSelected)) ui.prompt=false;
        else if ((hit(l.install) || confirm) && !SafeMode()) {
            job.transfer.cancel=false;
            job.transfer.received=0;
            job.install=std::async(std::launch::async,catalog::Install,ui.source,
                ui.offers.at(ui.Current()->offer),draft,std::ref(job.transfer));
        }
        return Action::None;
    }
    if (ui.focus == Focus::Search) {
        InputSetTextEntry(true);
        bool done = confirm || click;
        done = ReadSearch(ui.search) || done;
        if (back) ui.search = ui.original;
        Filter(review);
        if (back || done) focus(Focus::List);
        if (!click || back || hit(l.search)) return Action::None;
    }
    if (ui.focus == Focus::Discard) {
        if (dx || dy) ui.discard = !ui.discard;
        if (back || hit(l.reset) || (confirm && !ui.discard)) focus(Focus::Config);
        else if (hit(l.save) || confirm) { ui.Inspect(); focus(Focus::List); }
        return Action::None;
    }
    auto leave = [&] {
        if (ui.Dirty()) { ui.discard = false; focus(Focus::Discard); }
        else focus(Focus::List);
    };
    if (back) {
        if (ui.focus != Focus::List) leave();
        else if (ui.fromBrowser>=0) {
            ui.tab = Browser;
            Filter(review,std::exchange(ui.fromBrowser,-1));
        }
        else if (!ui.search.empty() || ui.filter || (ui.tab==Browser && (ui.availableOnly || ui.period))) {
            ui.search.clear(); ui.filter=ui.period=0; ui.availableOnly=false; Filter(review);
        }
        else return Action::Close;
        return Action::None;
    }
    auto item = ui.Current();
    // Route wheel input to the panel under the desktop cursor without
    // silently discarding an edit when the pointer crosses the divider.
    if (wheel && ui.Hover(l.list)) {
        if (ui.Dirty()) { ui.notice = "Save or discard your changes first."; return Action::None; }
        focus(Focus::List);
    }
    if (wheel && ui.Hover(l.config) && ui.Fields()) {
        focus(Focus::Config);
        ui.top = std::clamp(ui.top+wheel,0,std::max(0,ui.Fields()-controls));
        ui.field = std::clamp(ui.field,ui.top,std::min(ui.top+controls,ui.Fields())-1);
        return Action::None;
    }
    bool config = ui.focus == Focus::Config;
    if (item && ui.Fields() && (config || hit(l.config) || (down & PAD_TRIANGLE))) {
        if (config && click && !hit(l.config)) {
            leave();
            if (ui.focus == Focus::Discard) return Action::None;
        } else {
            focus(Focus::Config);
            if (config) ui.field = std::clamp(ui.field+dy+wheel+page*controls,0,ui.Fields()+1);
            int direction = config ? (dx ? dx : int(confirm)) : 0;
            for (int i=0; i<controls && i+ui.top<ui.Fields(); ++i) {
                if (!hit(l.fields[i])) continue;
                ui.field = ui.top+i;
                direction = mouse.x < l.fields[i].x + l.fields[i].w/2 ? -1 : 1;
            }
            ui.top = std::clamp(ui.top,std::max(0,std::min(ui.field+1,ui.Fields())-controls),ui.field);
            if (!(mouse.held&1) && !click) ui.slider=-1;
            if (ui.field<ui.Fields() && !SafeMode()) {
                const auto box=l.fields[ui.field-ui.top];
                auto *rule=ui.rules.empty()?nullptr:&ui.rules[ui.field];
                const bool drag=rule ? (!rule->toggle && rule->locked.empty()) : ui.settings[ui.field].type==CT_INTEGER;
                if (drag && hit(box) && mouse.y>=box.y+19 && mouse.x<=box.Right()-38)
                    ui.slider=ui.field;
                if (drag && ui.slider==ui.field && mouse.pointing) {
                    float t=std::clamp((mouse.x-box.x-5)/(box.w-49),0.f,1.f);
                    auto snap=[t](auto &c) {
                        int steps=(c.maximum-c.minimum)/c.step;
                        c.value=c.minimum+int(std::round(t*steps))*c.step;
                    };
                    if (!rule) snap(ui.settings[ui.field]);
                    else if (rule->choices.empty()) snap(*rule);
                    else rule->value=rule->choices[std::lround(t*(rule->choices.size()-1))];
                    direction=0;
                }
            }
            if (hit(l.reset) || (config && confirm && ui.field == ui.Fields())) {
                for (auto &f : ui.settings) f.value = f.initial;
                for (auto &f : ui.rules) if (f.locked.empty()) f.value = f.initial;
                ui.notice = "Defaults selected. Save to keep them.";
            } else if (hit(l.save) || (config && confirm && ui.field == ui.Fields()+1)) {
                if (SafeMode()) ui.notice = "Safe mode is read-only.";
                else if (!ui.Dirty()) {
                    ui.notice = "No settings changed.";
                    focus(Focus::List);
                } else {
                    if (item->plugin >= 0) plugins::SaveSettings(item->plugin,ui.settings);
                    else if (!balance::SaveControls(item->Pkg(),ui.rules))
                        throw std::runtime_error("Could not save settings. Check profile and reopen.");
                    ui.notice = item->Pkg().bundled ? "Configuration saved." : "Saved for next launch.";
                    ui.Inspect();
                    focus(Focus::List);
                }
            } else if (direction && ui.field<ui.Fields()) {
                if (SafeMode()) ui.notice = "Safe mode is read-only.";
                else if (!ui.rules.empty()) ui.rules[ui.field].Change(direction);
                else ui.settings[ui.field].Change(direction);
            }
            return Action::None;
        }
    }
    int tab = (ui.tab+Count+!!(down&PAD_R1)-!!(down&PAD_L1))%Count;
    for (int i=0;i<Count;++i) if (hit(l.tabs[i])) tab=i;
    if (tab != ui.tab || hit(l.filter) || (down & PAD_R3)) {
        ui.fromBrowser=-1;
        ui.availableOnly=false;
        ui.filter = tab == ui.tab ? (ui.filter+1)%4 : 0;
        ui.tab = tab;
        ui.dragging = -1;
        focus(Focus::List);
        Filter(review);
        return Action::None;
    }
    if (hit(l.search) || (down & PAD_L3)) {
        ui.fromBrowser=-1;
        ui.original=ui.search;
        focus(Focus::Search);
        return Action::None;
    }
    if (hit(l.apply)) return SafeMode()?Action::Review:Action::Restart;
    if (ui.tab!=Browser && (down & PAD_START)) return Action::Review;
    if (ui.tab == Browser) {
        if (hit(l.refresh) || (down & PAD_START)) { if (!SafeMode()) FetchCatalog(); return Action::None; }
        if (hit(l.available) || (down & PAD_SELECT)) {
            ui.availableOnly=!ui.availableOnly;
            ui.filter=0;
            Filter(review);
            return Action::None;
        }
        int sort = down & PAD_SQUARE ? (ui.sort+1)%4 : -1;
        for (int i=0;i<4;++i) if (hit(l.sorts[i])) sort=i;
        if (sort>=0 || hit(l.period) || (down & PAD_TRIANGLE)) {
            if (sort>=0) ui.sort=sort;
            else ui.period=(ui.period+1)%3;
            Filter(review);
            return Action::None;
        }
        if (ui.visible.empty()) return Action::None;
        if (hit(l.prev)) page=-1;
        if (hit(l.next)) page=1;
        if (page || wheel) {
            int lastRow=(int(ui.visible.size())-1)/Layout::columns;
            int row=std::clamp(ui.galleryFirst/Layout::columns+page*2+wheel,0,std::max(0,lastRow-1));
            int offset=ui.selected-ui.galleryFirst;
            ui.galleryFirst=row*Layout::columns;
            ui.Select(ui.galleryFirst+offset);
        } else if (dx || dy) {
            int dest=ui.selected+(dy ? dy*Layout::columns : dx);
            if (dy && (dest<0 || dest/Layout::columns>(int(ui.visible.size())-1)/Layout::columns)) return Action::None;
            ui.Select(dest);
        }
        int open=confirm ? ui.selected : -1;
        for (int i=0;i<Layout::pageSize;++i) if (hit(l.cards[i])) open=ui.galleryFirst+i;
        if (open>=0 && open<int(ui.visible.size())) {
            int id=ui.visible[open];
            auto &target=ui.items[id];
            if (!SafeMode()) Activity(target,true);
            if (target.offer>=0) {
                if (job.feed.valid()) return Action::None;
                ui.Select(open);
                ui.cancelSelected=false;
                ui.prompt=true;
                return Action::None;
            }
            ui.fromBrowser=id;
            ui.tab=target.Category();
            Filter(review,id);
        }
        return Action::None;
    }
    // Presets select a set of bundled packages. Keep the user's external draft intact.
    if (ui.tab==Mods && (hit(l.preset) || ui.focus==Focus::Preset ||
                         (ui.focus==Focus::List && dy<0 && ui.selected==0))) {
        if (hit(l.preset) || (ui.focus==Focus::Preset && (dx || confirm))) {
            if (SafeMode()) ui.notice="Safe mode is read-only.";
            else if (!dc2::profile::StepBalance(dc2::profile::BalanceField::Preset,dx<0?-1:1))
                ui.notice="Unable to save preset.";
            else {
                std::vector<Listing> rows;
                for (auto &entry:ui.items) if (entry.External()) rows.push_back(std::move(entry.data));
                ui.fromBrowser=-1;
                Index(std::move(rows),review);
                OrderChanged(draft,review,-1);
                ui.notice="Preset saved.";
            }
        }
        if (ui.focus!=Focus::Preset || hit(l.preset)) focus(Focus::Preset);
        else if (dy || click || wheel) focus(Focus::List);
        if (!click || hit(l.preset)) return Action::None;
    }
    if (hit(l.utility) || (down & PAD_SELECT)) {
        if (importable) return Action::Import;
        if (ui.tab == Assets) return Action::Uploads;
        return Action::DisableAll;
    }
    if (ui.visible.empty()) return Action::None;
    if (ui.visible.size()>shown && hit({l.scroll.x-3,l.scroll.y,l.scroll.w+6,l.scroll.h}))
        ui.scrolling=true;
    if (ui.scrolling) {
        ui.Select(int(std::clamp((mouse.y-l.scroll.y)/l.scroll.h,0.f,1.f)*ui.visible.size()));
        focus(Focus::List);
        return Action::None;
    }
    bool toggle = down & PAD_SQUARE;
    int activate = -1;
    for (int i=0; i<3; ++i) if (hit(l.actions[i])) activate=i;
    auto move = [&](int delta) {
        if (!CanReorder() || !ui.Current()->External() || !ui.Current()->Pkg().enabled) {
            ui.notice = "Reorder enabled packs in Mods or Assets without filters.";
            return;
        }
        auto id = ui.visible[ui.selected];
        auto from = ui.Current()->order;
        // Drag to the visible target's global priority. Left/right moves a
        // single global step so cross-category priority is still editable.
        int to = std::clamp(from+delta,0,int(draft.priority.size())-1);
        if (ui.dragging >= 0) {
            int target = ui.selected + delta;
            if (target < 0 || target >= int(ui.visible.size())) return;
            const auto &row = ui.items[ui.visible[target]];
            if (!row.External() || !row.Pkg().enabled) return;
            to = row.order;
        }
        for (int j=from;j!=to;j+=(to>from?1:-1)) draft.Move(j,to>from?1:-1);
        if (from!=to) OrderChanged(draft,review,id);
    };
    if (click && l.list.Contains(mouse.x,mouse.y)) {
        focus(Focus::List);
        for (int i=0; i<shown && i+ui.first<int(ui.visible.size()); ++i)
            if (hit(l.entries[i])) {
                ui.Select(ui.first+i);
                toggle = mouse.x >= l.entries[i].Right()-26;
                if (CanReorder() && mouse.x < l.entries[i].x+16 && ui.Current()->External() && ui.Current()->Pkg().enabled)
                    ui.dragging=ui.selected;
                break;
            }
    }
    if (ui.dragging>=0) {
        if (mouse.pointing && (mouse.held & 1)) {
            for (int i=0;i<shown;++i)
                if (l.entries[i].Contains(mouse.x,mouse.y)) move(ui.first+i-ui.selected);
        } else ui.dragging=-1;
        return Action::None;
    }
    if (ui.focus == Focus::List) {
        if (dy || wheel || page) ui.Select(ui.selected+dy+wheel+page*shown);
        if (dx) move(dx);
        if (confirm) focus(Focus::Actions);
    } else {
        if (dx || dy) ui.action=(ui.action+dx+dy+3)%3;
        if (confirm) activate=ui.action;
    }
    item = ui.Current();
    if (activate == 0) return Action::Review;
    if (activate == 2) {
        if (ui.Fields()) focus(Focus::Config);
        else return Action::Details;
    }
    if (toggle || activate == 1) {
        auto id = ui.visible[ui.selected];
        if (SafeMode()) ui.notice = "Safe mode is read-only.";
        else if (item->plugin >= 0) ui.notice = "Approve code in native-plugins.json, then restart.";
        else if (item->External()) {
            draft.Toggle(item->order);
            OrderChanged(draft,review,id);
        } else {
            auto pkg = item->Pkg();
            pkg.enabled = !pkg.enabled;
            if (!balance::SaveControls(pkg,balance::Controls(pkg))) throw std::runtime_error("Unable to save. Reopen the loader.");
            ui.items[id].data.package.enabled = pkg.enabled;
            Filter(review,id);
            ui.notice = "Saved to your profile.";
        }
        focus(Focus::List);
    }
    return Action::None;
}

namespace {
constexpr int gold=0xffcf77, ivory=0xfff3da, muted=0xc9c0ae, green=0x88dfa7, amber=0xffae56;
void Fill(Rect b,int rgb,int alpha=128) {
    if (b.w>0 && b.h>0)
        DrawMenuFillBox(b.x,b.y,b.w,b.h,alpha,rgb>>16,(rgb>>8)&255,rgb&255);
}
Rect In(Rect b,int p) {return {b.x+p,b.y+p,b.w-2*p,b.h-2*p};}
void Edge(Rect r,int color) {
    Fill({r.x+1,r.y,r.w-2,1},color);
    Fill({r.x+1,r.Bottom()-1,r.w-2,1},color);
    Fill({r.x,r.y+1,1,r.h-2},color);
    Fill({r.Right()-1,r.y+1,1,r.h-2},color);
}
void Panel(Rect b) {
    Fill({b.x+2,b.y+3,b.w,b.h},0x000000,52);
    Fill(b,0x131311,119);
    Edge(b,0x91754c);
    Edge(In(b,2),0x48392b);
    for (auto x : {b.x+2,b.Right()-4}) for (auto y : {b.y+2,b.Bottom()-4}) {
        Fill({x-1,y,4,2},0xd0a970);
        Fill({x,y-1,2,4},0xd0a970);
    }
    int cx=b.x+b.w/2;
    for (int dy=0;dy<4;++dy)
        Fill({cx-4+dy,b.Bottom()-1+dy,9-2*dy,1},dy==0 ? gold:0x98704a);
}
void Label(Rect b,std::string s,int size=13,int color=ivory,bool center=false,bool title=false) {
    if (s.empty() || b.w<1) return;
    if (s.size()>160) {
        size_t n=156;
        while(n && (s[n]&0xc0)==0x80) --n;
        s.resize(n); s+="...";
    }
    for (auto &c:s) if ((unsigned char)c<32) c=' ';
    dc2::text::LetteringStyle style{.typeface=title?dc2::font::Typeface::Menu:dc2::font::Typeface::Message,
        .rim=0.1f,.shadow_x=.6f,.shadow_y=.8f,.shadow_floor=.8f,.fill=255,.dark={10,7,4}};
    float width=dc2::text::LetteringAdvance(style.typeface,s);
    float em=width>0 ? std::min(size*(title?1.f:.88f), (b.w-1)/width) : size;
    mgCDrawPrim ink;
    ink.Initialize(nullptr,nullptr);
    ink.AlphaBlendEnable(true);
    ink.DepthTestEnable(false);
    ink.ZMask(MG_Z_MASK_MASKED);
    ink.Begin(MG_PRIM_SPRITE);
    int r=((color>>16)+1)/2,g=(((color>>8)&255)+1)/2,bl=((color&255)+1)/2;
    ink.Color(r,g,bl,128);
    const float left=b.x+(center?(b.w-em*width)*.5f:0.f);
    bool drawn=dc2::text::DrawLettering(ink,style,s,left,b.y+b.h*.5f+size*.38f,em,size*(title?1.f:1.1f),1,1);
    ink.End();
    if (!drawn) {
        CFont font;
        font.SetDrawSize(std::max(1,int(em)),size);
        font.SetClearance(std::max(1,int(em)),size);
        font.SetFuchi(FUCHI_SHADOW_BLACK);
        font.SetColor(r,g,bl,128);
        font.DrawDirect(s.data(),int(left),b.y+(b.h-size)/2);
    }
}
void Wrap(Rect b,std::string text,int count,int size,int color) {
    for (int i=0;i<count&&!text.empty();++i) {
        size_t cut=0;
        for (size_t end=0;end<text.size();) {
            auto pos=text.find(' ',end);
            if (pos==text.npos) pos=text.size();
            if (cut && (pos>90 || dc2::text::LetteringAdvance(dc2::font::Typeface::Message,text.substr(0,pos))*size > b.w)) break;
            cut=pos;
            end=pos+1;
        }
        if (!cut) cut=text.size();
        auto line=text.substr(0,cut);
        text.erase(0,std::min(cut+1,text.size()));
        if (i==count-1&&!text.empty()) line+="...";
        Label({b.x,b.y+i*(size+3),b.w,size+3},line,size,color);
    }
}
void Button(Rect b,const std::string &text,bool on=false) {
    on = on || ui.Hover(b);
    if (on) Edge(In(b,-1),0x805020);
    Fill(b,on?0x62401e:0x302d28);
    Edge(b,on?gold:0x78664e);
    Fill({b.x+2,b.y+1,b.w-4,2},on?0x9b6633:0x413d36);
    Label(In(b,4),text,12,on?gold:ivory,true);
}
void Switch(int x,int y,bool on) {
    Fill({x,y+1,21,10},on?0x388653:0x544e46);
    Fill({x+2,y,17,12},on?0x388653:0x544e46);
    x+=on?12:1;
    Fill({x-1,y+3,10,6},on?ivory:muted);
    Fill({x,y+1,8,10},on?ivory:muted);
}
void Banner(const Layout &l,gfx::TextureHandle logo) {
    auto b=l.banner;
    int mid=b.x+b.w/2, y=b.y+11;
    Fill({mid-92,y+5,202,36},0x170f0a,103);
    for(int row : {y+4,y+41}) {
        Fill({mid-92,row,202,1},0xd79c55);
        Fill({mid-63,row+(row==y+4?-2:2),140,1},0x93603a);
        for (int i=-4;i<=4;++i) Fill({mid+10-4+std::abs(i),row+i,9-2*std::abs(i),1},std::abs(i)>2?gold:0xb86527);
    }
    if (logo!=gfx::kNullTexture) {
        gfx::Vertex2D verts[4]{};
        for(int i=0;i<4;++i) {
            verts[i].x=mid-123+((i&1)?49:0); verts[i].y=b.y+3+((i&2)?61:0);
            verts[i].u=(i&1)?128:0; verts[i].v=(i&2)?128:0;
            std::fill_n(verts[i].color,4,128);
        }
        gfx::Draw2D(gfx::Primitive::TriangleStrip,verts,{.texture=logo},{.blend=true});
    }
    for (int side : {-1,1}) {
        for (int step=0;step<=4;++step) {
            for (int row : {y+4,y+41}) {
                int d = row==y+4?-1:1;
                Fill({mid+10+side*(5+step*3)-1,row+d*(5-step),4,1},0xe1a35b);
                Fill({mid+10+side*(23+step*4)-1,row+d*(step<2?step:4-step),5,1},0xb8753a);
            }
        }
    }
    Label({mid-77,y+6,181,34},"GEORAMOD LOADER",21,gold,true,true);
}
struct Cover {
    gfx::TextureHandle texture=gfx::kNullTexture;
    uint32_t width=0,height=0;
};
std::map<std::string,Cover> covers;
std::future<Thumbnail> decoding;
std::string pendingKey;
const char *Illustration(int index) {
    const auto &it=ui.items[index];
    // Resolve fallback art from the player's data. No game art ships with the loader.
    static constexpr const char *art[] = {
        "title/hdd0_0","title/hdd0_1","title/hdd0_2","title/hdd0_3","title/hdd0_4",
        "title/hdd1_0","title/hdd1_1","title/hdd1_2","title/hdd1_3","title/hdd1_4",
        "title/hddb_0","event/e200/e260/e260_3","event/e200/e260/e260_4",
        "event/opening/p6/op06_0","menu/0/map_0"
    };
    static const std::map<std::string,int> themes{
        {"town-sprint",1},{"fishing",7},{"photography",2},{"spheda",3},{"train",0},{"aquarium",4},
        {"back-rooms",13},{"expeditions",14},{"training",12},{"combat",9},{"weapons",10},
        {"new-game-plus",8},{"enhanced",6},{"hardcore",8},{"original",5},{"macho-sword",11},{"aga-sword",5}
    };
    if (it.Pkg().id=="peaap.double-catch") return art[4];
    if (it.Pkg().id=="peaap.longer-abs") return art[8];
    if (it.Pkg().id=="peaap.quick-reel") return art[0];
    if (it.Pkg().id=="peaap.quiet-streets") return art[6];
    auto theme=themes.find(it.Pkg().source);
    if (it.Pkg().bundled && theme!=themes.end()) return art[theme->second];
    // Keep a pack's illustration stable when the player changes load order.
    static constexpr int external[] = {0,8,2,3,4,5,6,9,10,11,12,13,14,7};
    return art[external[index%std::size(external)]];
}
void DrawCover(int index,Rect b) {
    const auto &it=ui.items[index];
    auto key=it.Key();
    auto found=covers.find(key);
    Fill(b,0x211f20);
    if (found==covers.end()) {
        if (!decoding.valid()) {
            pendingKey=key;
            auto path=std::format("textures/{}.png",Illustration(index));
            decoding=std::async(std::launch::async,[cover=it.data.cover,base=datapacks::Base(),path] {
                try {
                    if (cover) {
                        auto image=Preview(cover,true);
                        if (!image.rgba.empty()) return image;
                    }
                    if (base) return Preview(vfs::Find(base,path),true);
                } catch (const std::exception &) {}
                return Thumbnail{};
            });
        }
        return;
    }
    const auto &art=found->second;
    if (art.texture==gfx::kNullTexture) {
        Label(b,titles[it.Category()],16,muted,true);
        return;
    }
    float aspect=b.w*1.25f/b.h;
    float w=std::min(float(art.width),art.height*aspect);
    float h=std::min(float(art.height),art.width/aspect);
    gfx::Vertex2D vertices[4]{};
    for (int i=0;i<4;++i) {
        auto &v=vertices[i];
        v.x=(i&1)?b.Right():b.x; v.y=(i&2)?b.Bottom():b.y;
        v.u=(art.width-w)/2+((i&1)?w:0); v.v=(art.height-h)/2+((i&2)?h:0);
        std::fill_n(v.color,4,128);
    }
    gfx::Draw2D(gfx::Primitive::TriangleStrip,vertices,{.texture=art.texture},{.blend=true});
}
void Gallery(const Layout &l,const std::string &status) {
    if (decoding.valid() && decoding.wait_for(std::chrono::seconds(0))==std::future_status::ready) {
        auto image=decoding.get();
        auto &art=covers[pendingKey];
        if (!image.rgba.empty()) {
            const gfx::InitialMip base{image.width,image.height,image.rgba.data()};
            art={gfx::CreateInitializedTexture({base.width,base.height},{&base,1},gfx::UploadTiming::Immediate),
                 image.width,image.height};
        }
    }
    const int end=std::min(int(ui.visible.size()),ui.galleryFirst+Layout::pageSize);
    // Keep visible GPU textures only, with one cover decoding off-thread.
    for (auto it=covers.begin();it!=covers.end();) {
        bool used=false;
        for (int i=ui.galleryFirst;i<end;++i) if (ui.items[ui.visible[i]].Key()==it->first) used=true;
        if (used) { ++it; continue; }
        if (it->second.texture!=gfx::kNullTexture) gfx::DestroyTexture(it->second.texture);
        it=covers.erase(it);
    }
    Fill({l.list.x,l.list.y-2,l.banner.w,l.footer.Bottom()-l.list.y+2},0x0e0e10,123);
    auto pill=[](Rect b,const std::string &label,bool active) {
        int color=active?0x825121:ui.Hover(b)?0x574329:0x29292c;
        Fill({b.x+3,b.y,b.w-6,b.h},color);
        Fill({b.x+1,b.y+2,b.w-2,b.h-4},color);
        Fill({b.x,b.y+4,b.w,b.h-8},color);
        Label(b,label,12,active?0xffe7b8:ivory,true);
    };
    for (int i=0;i<4;++i) pill(l.sorts[i],sortNames[i],i==ui.sort);
    pill(l.available,"Available",ui.availableOnly);
    pill(l.refresh,job.feed.valid()?"Loading...":"Refresh",false);
    pill(l.period,std::string(periodNames[ui.period])+"   >",ui.period!=0);
    for (int i=ui.galleryFirst;i<end;++i) {
        auto &item=ui.items[ui.visible[i]];
        auto &p=item.Pkg();
        auto b=l.cards[i-ui.galleryFirst];
        bool selected=i==ui.selected;
        Rect art{b.x,b.y,b.w,b.h-35};
        DrawCover(ui.visible[i],art);
        if (selected || ui.Hover(b)) Edge(In(art,-2),selected?gold:muted);
        int y=art.Bottom()+2;
        Label({b.x,y,b.w,17},p.title,14,selected?gold:ivory);
        std::string byline=p.author.empty()?titles[item.Category()]:"by "+p.author;
        const auto count=ui.sort==1 ? item.recent : item.opens;
        if (count) byline+=std::format("    /    {} open{}",count,count==1?"":"s");
        Label({b.x,y+17,b.w-49,15},byline,11,muted);
        Label({b.Right()-45,y+17,45,15},item.offer>=0?"Available":p.enabled?"Enabled":"Disabled",
              11,item.offer>=0?gold:p.enabled?green:muted,true);
    }
    if (!end) Label({l.list.x,l.list.y+100,l.banner.w,40},job.feed.valid()?"Checking the catalog...":
        ui.availableOnly?"No available mods match. Clear filters or refresh.":"No matches. Try All time or clear the search.",15,muted,true);
    Button(l.prev,"<"); Button(l.next,">");
    Button(l.back,"Back    "+options::ButtonName(LanguageCode?"circle":"cross",ConfigGet()));
    auto line=status.empty()?ui.notice:status;
    if (line.empty()) line=ui.catalogStatus;
    if (job.feed.valid()) line=job.transfer.cancel?"Cancelling...":"Checking the mod catalog...   Back to cancel";
    if (SafeMode()) line="Safe mode    /    Downloads disabled";
    if (line.empty()) {
        constexpr const char *summary[]={"Last modified","Opens in 7 days","All opens","Shuffled"};
        line=std::format("{} available     /     {}     /     {} - {} of {}",
            std::ranges::count_if(ui.items,[](const Item &it){return it.offer>=0;}),summary[ui.sort],
            end?ui.galleryFirst+1:0,end,ui.visible.size());
    }
    Label({l.next.Right()+5,l.footer.y,l.back.x-l.next.Right()-10,20},line,12,gold,true);
    auto key=[](const char *name){
        auto highlight=options::ButtonName(name,ConfigGet());
        if (highlight=="start") highlight="Start";
        return highlight;
    };
    auto hint=ui.focus==Focus::Search?"Type to filter     /     Enter to finish     /     Delete to clear":
        std::format("{} / {}   Tabs     {}   Open     {}   Sort     {}   Date     {} / {}   Page     {}   Available     {}   Refresh",
            key("l1"),key("r1"),key(LanguageCode?"cross":"circle"),key("square"),key("triangle"),key("l2"),key("r2"),key("select"),key("start"));
    Label({l.footer.x+8,l.footer.y+22,l.footer.w-16,21},hint,13,muted,true);
    if (!ui.prompt) return;
    const auto &offer=ui.offers.at(ui.Current()->offer);
    auto &pkg=offer.package;
    auto b=l.dialog;
    Fill(l.window,0x000000,86);
    Panel(b);
    int x=b.x+15,w=b.w-30;
    Label({x,b.y+9,w,26},pkg.title,19,gold);
    Label({x,b.y+37,w,18},std::format("by {}    /    v{}    /    {} KB",pkg.author,pkg.version,(offer.bytes+1023)/1024),13,muted);
    Wrap({x,b.y+65,w,72},pkg.description,4,14,ivory);
    const auto origin=ui.source.url=="https://raw.githubusercontent.com/Peaap/GeoraModDB/main/public/"
        ? "GeoraModDB    /    GitHub" : ui.source.url.empty()?"Offline starter catalog":ui.source.url;
    Label({x,b.y+142,w,20},origin,12,muted);
    if (job.install.valid()) {
        int percent=int(uint64_t(job.transfer.received.load())*100/offer.bytes);
        Fill({x,b.y+168,w,7},0x392f22);
        Fill({x,b.y+168,w*percent/100,7},gold);
        Label(l.install,job.transfer.cancel?"Cancelling...":percent==100?"Verifying...":std::format("Downloading {}%",percent),13,gold,true);
    } else {
        Label({x,b.y+164,w,20},"Enable in Mods when you're ready to play.",13,ivory);
        Button(l.install,ui.source.url.empty()?"Install":"Download & Install",!ui.cancelSelected);
    }
    Button(l.cancel,"Cancel",ui.cancelSelected);
}
void Config(Rect b,const Layout &l, const Item *it) {
    const bool active=ui.focus==Focus::Config, discard=ui.focus==Focus::Discard;
    Fill({b.x+4,b.y+4,b.w-8,25},0x322a1f);
    Label({b.x+10,b.y+4,b.w-20,25},discard?"Discard unsaved changes?":
          ui.Fields()?"Config   /   "+it->Pkg().title:"Configuration",13,gold,true);
    if (!ui.Fields()) {
        Wrap({b.x+12,b.y+46,b.w-24,80},it && it->plugin>=0 ?
            "Code permissions are managed in native-plugins.json. Restart after reviewing the file." :
            it && it->data.recordings ? "Enable this pack, then choose Validate & Review to listen to audio samples." :
            it && it->data.textures ? "Validate and review to compare original and replacement textures." :
            "Select a configurable mod or plugin to see its settings here.",5,14,muted);
        return;
    }
    for (int i=0;i<controls && i+ui.top<ui.Fields();++i) {
        auto box=l.fields[i];
        int j=i+ui.top;
        bool selected=active && ui.field==j;
        auto *r=ui.rules.empty()?nullptr:&ui.rules[j];
        auto *s=r?nullptr:&ui.settings[j];
        bool toggle=r?r->toggle:s->type==CT_BOOL;
        if (selected) {Fill(box,0x4f371e);Edge(box,gold);}
        else if (ui.Hover(box) && !discard) Edge(box,0xbb9050);
        else Fill({box.x,box.Bottom()-1,box.w,1},0x494236);
        auto value=r?r->Text():s->Text();
        std::string label=r?r->label:s->label;
        if(ui.Value(j)!=ui.original_values[j]) label+=" *";
        bool locked=r && !r->locked.empty();
        Label({box.x+4,box.y+2,box.w-(toggle?32:8),locked||!toggle?18:36},label,14,selected?gold:ivory);
        if (locked) Label({box.x+4,box.y+20,box.w-8,18},"From "+r->locked,12,amber);
        else if (toggle) Switch(box.Right()-24,box.y+14,ui.Value(j)!=0);
        else if (s && s->type==CT_CHOICE) {
            Label({box.x+4,box.y+20,box.w-8,18},"<   "+value+"   >",13,gold,true);
        } else {
            int lo=r?r->minimum:s->minimum,hi=r?r->maximum:s->maximum;
            int length=box.w-49, fill=int(length*((double(ui.Value(j))-lo)/std::max(1,hi-lo)));
            if (r && r->choices.size()>1)
                fill=int(length*(std::ranges::find(r->choices,r->value)-r->choices.begin())/(r->choices.size()-1));
            Fill({box.x+5,box.y+28,length,2},0x62584a);
            Fill({box.x+5,box.y+28,fill,2},0xdfa456);
            Fill({box.x+2+fill,box.y+25,6,8},gold);
            Label({box.Right()-39,box.y+19,37,20},value,13,ivory,true);
        }
    }
    if (ui.Fields()>controls) {
        int h=controls*210/ui.Fields();
        Fill({b.Right()-6,b.y+36+ui.top*210/ui.Fields(),2,h},gold);
    }
    Button(l.reset,discard?"Keep editing":"Restore defaults",discard?!ui.discard:active&&ui.field==ui.Fields());
    Button(l.save,discard?"Discard":"Save config",discard?ui.discard:active&&ui.field==ui.Fields()+1);
}
} // namespace

void ReleaseCovers() {
    if (decoding.valid()) (void)decoding.get();
    for (const auto &[key,art]:covers) if (art.texture!=gfx::kNullTexture) gfx::DestroyTexture(art.texture);
    covers.clear();
}

void Draw(const Draft &draft,const Review &review,bool importable,const std::string &status,gfx::TextureHandle logo) {
    const auto &l=Bounds();
    Fill(l.window,0x080501,54);
    Banner(l,logo);
    for (int i=0;i<Count;++i) {
        auto b=l.tabs[i];
        auto name=std::string(titles[i]);
        if (i<Browser) name+=std::format(" ({})",std::ranges::count_if(ui.items,[&](const auto &it){return Matches(it,i);}));
        if (ui.tab==i) Fill(b,0x54391c,97);
        else if (ui.Hover(b)) Fill(b,0x392f22,70);
        Label(In(b,3),name,14,ui.tab==i?gold:ivory,true);
        Fill({b.x,b.Bottom()-1,b.w,1},ui.tab==i?gold:0x59432c);
    }
    Fill(l.search,0x121210,115); Edge(l.search,ui.focus==Focus::Search || ui.Hover(l.search)?gold:0x807055);
    Label(In(l.search,4),ui.focus==Focus::Search?ui.search+"|":ui.search.empty()?"Search mods...":ui.search,12,muted);
    Button(l.filter,filters[ui.filter],ui.filter!=0);
    Button(l.apply,SafeMode()?"Review":"Apply & Restart",true);
    if (ui.tab==Browser) { Gallery(l,status); return; }
    Panel(l.list);Panel(l.info);Panel(l.config);
    for (int i=0;i<shown && i+ui.first<int(ui.visible.size());++i) {
        const auto &it=ui.items[ui.visible[i+ui.first]];
        const auto &pkg=it.Pkg();
        auto b=l.entries[i];
        bool selected=i+ui.first==ui.selected;
        if (selected) Edge(In(b,-1),0x986027);
        Fill(b,selected?0x44311c:0x272623);
        Edge(b,selected?gold:ui.Hover(b)?0xbb9050:0x4c473e);
        if (CanReorder() && it.External() && pkg.enabled)
            for(int u:{5,8}) for(int v:{14,18,22}) Fill({b.x+u,b.y+v,2,2},0xa39887);
        auto name=pkg.title;
        if (it.External()&&pkg.enabled) name=std::format("#{:02}   {}",it.order+1,name);
        Label({b.x+14,b.y+2,b.w-44,18},name,15,selected?gold:ivory);
        bool issue=!Issue(it,review).empty();
        auto state=SafeMode()?"Safe mode":issue?"Review needed":pkg.enabled?"Enabled":"Disabled";
        int color=SafeMode()?muted:issue?amber:pkg.enabled?green:muted;
        Fill({b.x+15,b.y+25,4,5},color);
        Label({b.x+22,b.y+19,b.w-53,16},state,11,color);
        if (it.plugin<0) Switch(b.Right()-26,b.y+13,pkg.enabled&&!SafeMode());
    }
    if (ui.visible.size()>shown) {
        auto bar=l.scroll;
        Fill(bar,0x3e392e);
        int n=int(ui.visible.size());
        Fill({bar.x,bar.y+bar.h*ui.first/n,bar.w,bar.h*shown/n},0xd1ac70);
    }
    auto it=ui.Current();
    auto b=In(l.info,11);
    if (it) {
        const auto &p=it->Pkg();
        auto box=[&](int y,int h){return Rect{b.x,b.y+y,b.w,h};};
        Label(box(0,23),p.title,20,ivory);
        std::string author=p.author.empty()?p.source:"by "+p.author;
        if (!p.version.empty()) author+="    /    v"+p.version;
        Label(box(24,18),author,13,muted);
        std::string tags;
        for(auto &tag:p.tags) tags+=(tags.empty()?"":"    /    ")+tag;
        if (tags.empty()) tags=it->data.recordings?(it->data.textures?"Textures + Audio":"Audio"):
                               it->data.textures?"Textures":p.rules.empty()?"Content":"Gameplay";
        Label(box(46,18),tags,12,gold);
        Wrap(box(70,59),p.description.empty()?"Local content package. Validate to inspect files and replacements.":p.description,3,14,ivory);
        auto issue=Issue(*it,review);
        bool warn=!issue.empty();
        auto card=box(131,62);
        Fill(card,warn?0x382716:0x24251f);
        Edge(card,warn?0x9e6e34:0x4b493b);
        Label({card.x+6,card.y+2,card.w-12,19},warn?"Needs attention":ui.tab==Browser?"Local catalog":
            it->plugin>=0?"Runtime":review.complete?"Review complete":"Load order",14,warn?amber:gold);
        if (!warn) {
            if (it->plugin>=0) {
                const auto &plugin=plugins::Report().at(it->plugin);
                issue=std::format("Events   {}    /    Dependencies   {}",plugin.events,plugin.dependencies.size());
            } else if (p.bundled) {
                issue="Installed packs take priority over these defaults.";
                for (auto &f:ui.rules) if (!f.locked.empty()) {issue="Overridden by "+f.locked;break;}
            } else if (review.complete) issue=p.enabled?"No reported issues.":"Disabled. Enable to validate.";
            else if (!CanReorder()) issue="Reorder enabled packs in Mods or Assets without filters.";
            else issue="Priority is shared across tabs. Drag or use left and right.";
        }
        Wrap({card.x+6,card.y+22,card.w-12,38},issue,2,13,warn?amber:muted);
        Label(box(201,17),p.id.empty()?p.source:p.id,13,muted);
        Label(box(219,17),it->External()?std::format("{} files   /   {} PNG   /   {} WAV   /   {} KB",it->data.files,it->data.textures,it->data.recordings,(it->data.bytes+1023)/1024):
            std::format("{} setting{}",ui.Fields(),ui.Fields()==1?"":"s"),13,muted);
        Label(box(237,17),it->plugin>=0?"Permissions require manual approval":p.bundled?"Profile settings apply immediately":"Changes apply after restart",12,gold);
        const char *names[]={"Validate & Review",it->plugin>=0?"Permissions":p.enabled?"Disable Mod":"Enable Mod",
                             ui.Fields()?"Open Config":"Details"};
        for (int i=0;i<3;++i) Button(l.actions[i],names[i],ui.focus==Focus::Actions&&ui.action==i);
    } else {
        Label(In(l.entries[0],6),ui.loading?"Reading packages...":"No matches",15,muted,true);
        Wrap(b,ui.tab==Plugins?"No matching code modules. Native DLLs and WebAssembly require explicit approval.":ui.tab==Assets?"No matching texture or audio packs.":"Try another tab or clear the search and filter.",4,15,muted);
    }
    Config(l.config,l,it);
    Fill(l.footer,0x0c0a07,86);
    Button(l.back,"Back    "+options::ButtonName(LanguageCode?"circle":"cross",ConfigGet()));
    Button(l.utility,importable?"Import legacy":ui.tab==Assets?"Uploaded textures":"Disable packs");
    if (ui.tab==Mods) Button(l.preset,"Balance    "+balance::Get().preset,ui.focus==Focus::Preset);
    std::string line=status.empty()?ui.notice:status;
    if (line.empty()) {
        line=std::format("{} shown    /    {} enabled",ui.visible.size(),
            std::ranges::count_if(ui.visible,[](int i){return ui.items[i].Pkg().enabled;}));
        if (review.complete) line+=std::format("    /    Errors   {}    /    Conflicts   {}",review.errors.size(),review.conflicts.size());
        if (draft.priority!=draft.original || ui.Dirty()) line+="    /    Unsaved changes";
        if (SafeMode()) line="Safe mode    /    Changes disabled";
    }
    int start=ui.tab==Mods?l.preset.Right():l.utility.Right();
    Label({start+4,l.footer.y,l.back.x-start-8,20},line,13,gold,true);
    auto key=[](std::string_view name){
        auto label=options::ButtonName(name,ConfigGet());
        if (label==name && name=="start") return std::string("Start");
        if (label==name && name=="l3") return std::string("L3");
        if (label==name && name=="r3") return std::string("R3");
        return label;
    };
    auto hint=ui.focus==Focus::Preset?"Left / Right    Change preset        Down    Return to mods":
        ui.focus==Focus::Config?"Left / Right    Adjust        Up / Down    Choose setting":
        ui.focus==Focus::Search?"Type to filter     /     Enter to finish     /     Delete to clear":
        std::format("{} / {}   Tabs       {}   Toggle       {}   Config       {}   Review       {}   Search       {}   Filter",
            key("l1"),key("r1"),key("square"),key("triangle"),key("start"),key("l3"),key("r3"));
    Label({l.footer.x+8,l.footer.y+22,l.footer.w-16,21},hint,13,muted,true);
}
void WorldDialog(Rect box, const std::string &name, const std::string &body, const std::vector<Rect> &rows,
                 const dc2::packs::Page *page, int selected) {
    const gfx::UiAnchorScope scope({.layer = gfx::UiLayer::Menu});
    Panel(box);
    Label({box.x + 12, box.y + 5, box.w - 24, 22}, name, 17, gold, !page);
    if (!page)
        return;
    Wrap({box.x + 12, box.y + 28, box.w - 24, 56}, body, 3, 15, ivory);
    for (int j = 0; j < int(rows.size()); ++j) {
        Fill(rows[j], j == selected ? 0x69411e : 0x312419);
        Edge(rows[j], j == selected ? gold : 0x765838);
        Label(In(rows[j], 3), page->choices[j].label, 15, j == selected ? gold : ivory, true);
    }
}
} // namespace desktop_ui::loader
