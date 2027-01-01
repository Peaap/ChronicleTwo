#include "common.h"
#include "mainloop.hpp"
#include "render/renderer.hpp"
#include "text/lettering.hpp"
#include "georamod_loader.hpp"
#include "platform/native_plugins.hpp"
#include "platform/input.hpp"
#include "platform/config.hpp"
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
namespace {
constexpr int shown = 7, controls = 5;
enum Tab { Mods, Plugins, Assets, Settings, Browser, Count };
constexpr const char *titles[] = {"Mods","Plugins","Assets","Mod Settings","Mod Browser"};
constexpr const char *filters[] = {"All","On","Off","Issues"};
enum class Focus { List, Actions, Config, Search, Discard };
struct Item {
    Listing data;
    int order = -1, plugin = -1;
    std::string query;
    const balance::Package &Pkg() const { return data.package; }
    bool External() const { return !Pkg().bundled && plugin < 0; }
    bool Editable() const {
        return plugin >= 0 ? plugins::Report()[plugin].loaded && !plugins::Report()[plugin].settings.empty()
                           : !Pkg().rules.empty();
    }
};
struct Loader {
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
        if (auto item = Current(); item && item->Editable()) {
            if (item->plugin >= 0) settings = plugins::Report()[item->plugin].settings;
            else rules = balance::Controls(item->Pkg());
        }
        for (int i=0; i<Fields(); ++i) original_values.push_back(Value(i));
    }
    void Select(int n) {
        selected = std::clamp(n,0,std::max(0,int(visible.size())-1));
        first = std::clamp(first,std::max(0,selected-shown+1),selected);
        Inspect();
    }
};
Loader ui;
struct Scan {
    std::atomic_bool cancel = false;
    std::future<std::vector<Listing>> worker;
    ~Scan() { cancel = true; if (worker.valid()) worker.wait(); }
};
Scan scan;
bool Matches(const Item &it,int tab) {
    switch (tab) {
    case Plugins: return it.plugin >= 0;
    case Assets: return it.data.textures || it.data.recordings;
    case Settings: return it.Editable();
    case Browser: return true;
    default: return it.plugin < 0;
    }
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
    for (int n=0; n<int(ui.items.size()); ++n) {
        auto &it = ui.items[n];
        if (!Matches(it,ui.tab) || it.query.find(needle) == std::string::npos) continue;
        if ((ui.filter == 1 && !it.Pkg().enabled) || (ui.filter == 2 && it.Pkg().enabled) ||
            (ui.filter == 3 && Issue(it,review).empty())) continue;
        ui.visible.push_back(n);
    }
    if (ui.tab == Browser)
        std::ranges::sort(ui.visible,{},[](int i){return vfs::FoldKey(ui.items[i].Pkg().title);});
    else std::ranges::stable_sort(ui.visible,{},[](int i){return ui.items[i].order;});
    auto pos = std::ranges::find(ui.visible,keep);
    ui.first = 0;
    ui.Select(pos == ui.visible.end() ? 0 : int(pos-ui.visible.begin()));
}
void Index(std::vector<Listing> rows, const Review &review) {
    ui.items.clear();
    int index = 0;
    auto add = [&](Listing row, int plugin=-1) {
        auto &pkg = row.package;
        std::string text = pkg.title+" "+pkg.source+" "+pkg.id+" "+pkg.author+" "+pkg.description;
        for (auto &tag : pkg.tags) text += " "+tag;
        ui.items.push_back({std::move(row),index++,plugin,vfs::FoldKey(text)});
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

Layout Arrange(Rect v) {
    // Menu coordinates have a 5:4 pixel aspect. Cap the width on ultrawide displays.
    Layout l{};
    l.window = v;
    int w = std::min(740, v.w - std::max(20,v.w/11));
    int x = v.x + (v.w-w)/2;
    int y = v.y + (v.h-468)/2;
    int gap = 7;
    l.banner = {x,y,w,66};
    int bar = y+71;
    l.apply = {x+w-std::max(76,w*13/100),bar,std::max(76,w*13/100),24};
    l.filter = {l.apply.x-40,bar,35,24};
    l.search = {l.filter.x-w/6-5,bar,w/6,24};
    int tabWidth = l.search.x-6-x;
    int cuts[] = {0,17,36,56,79,100};
    for (int i=0; i<5; ++i)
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
    scan.cancel = true;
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
        else if (!ui.search.empty() || ui.filter) { ui.search.clear(); ui.filter = 0; Filter(review); }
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
        ui.filter = tab == ui.tab ? (ui.filter+1)%4 : 0;
        ui.tab = tab;
        ui.dragging = -1;
        focus(Focus::List);
        Filter(review);
        return Action::None;
    }
    if (hit(l.search) || (down & PAD_L3)) {
        ui.original=ui.search;
        focus(Focus::Search);
        return Action::None;
    }
    if (hit(l.apply)) return SafeMode()?Action::Review:Action::Restart;
    if (down & PAD_START) return Action::Review;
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
        if (SafeMode() || !ui.Current()->External() || !ui.Current()->Pkg().enabled || ui.tab != Mods ||
            ui.filter || !ui.search.empty()) {
            ui.notice = "Reorder enabled folders and ZIPs in the unfiltered Mods list.";
            return;
        }
        auto id = ui.visible[ui.selected];
        auto from = ui.Current()->order;
        auto to = std::clamp(from+delta,0,int(draft.priority.size())-1);
        for (int j=from;j!=to;j+=(to>from?1:-1)) draft.Move(j,to>from?1:-1);
        if (from!=to) OrderChanged(draft,review,id);
    };
    if (click && l.list.Contains(mouse.x,mouse.y)) {
        focus(Focus::List);
        for (int i=0; i<shown && i+ui.first<int(ui.visible.size()); ++i)
            if (hit(l.entries[i])) {
                ui.Select(ui.first+i);
                toggle = mouse.x >= l.entries[i].Right()-26;
                if (mouse.x < l.entries[i].x+16 && ui.Current()->External() && ui.Current()->Pkg().enabled)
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

void Draw(const Draft &draft,const Review &review,bool importable,const std::string &status,gfx::TextureHandle logo) {
    const auto &l=Bounds();
    Fill(l.window,0x080501,54);
    Banner(l,logo);
    for (int i=0;i<Count;++i) {
        auto b=l.tabs[i];
        auto name=std::string(titles[i]);
        if (i<Settings) name+=std::format(" ({})",std::ranges::count_if(ui.items,[&](const auto &it){return Matches(it,i);}));
        if (ui.tab==i || ui.Hover(b)) Fill(b,0x54391c,97);
        Label(In(b,3),name,14,ui.tab==i?gold:ivory,true);
        Fill({b.x,b.Bottom()-1,b.w,1},ui.tab==i?gold:0x59432c);
    }
    Fill(l.search,0x121210,115); Edge(l.search,ui.focus==Focus::Search || ui.Hover(l.search)?gold:0x807055);
    Label(In(l.search,4),ui.focus==Focus::Search?ui.search+"|":ui.search.empty()?"Search mods...":ui.search,12,muted);
    Button(l.filter,filters[ui.filter],ui.filter!=0);
    Button(l.apply,SafeMode()?"Review":"Apply & Restart",true);
    Panel(l.list);Panel(l.info);Panel(l.config);
    for (int i=0;i<shown && i+ui.first<int(ui.visible.size());++i) {
        const auto &it=ui.items[ui.visible[i+ui.first]];
        const auto &pkg=it.Pkg();
        auto b=l.entries[i];
        bool selected=i+ui.first==ui.selected;
        if (selected) Edge(In(b,-1),0x986027);
        Fill(b,selected?0x44311c:0x272623);
        Edge(b,selected?gold:ui.Hover(b)?0xbb9050:0x4c473e);
        if (it.External() && pkg.enabled)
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
            else issue="Highest priority first. Drag the handle or use left and right.";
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
    std::string line=status.empty()?ui.notice:status;
    if (line.empty()) {
        line=std::format("{} shown    /    {} enabled",ui.visible.size(),
            std::ranges::count_if(ui.items,[](auto &e){return e.Pkg().enabled;}));
        if (review.complete) line+=std::format("    /    Errors   {}    /    Conflicts   {}",review.errors.size(),review.conflicts.size());
        if (draft.priority!=draft.original || ui.Dirty()) line+="    /    Unsaved changes";
        if (ui.tab==Browser) line="Local catalog    /    "+line;
        if (SafeMode()) line="Safe mode    /    Changes disabled";
    }
    Label({l.utility.Right()+4,l.footer.y,l.back.x-l.utility.Right()-8,20},line,13,gold,true);
    auto key=[](std::string_view name){
        auto label=options::ButtonName(name,ConfigGet());
        if (label==name && name=="start") return std::string("Start");
        if (label==name && name=="l3") return std::string("L3");
        if (label==name && name=="r3") return std::string("R3");
        return label;
    };
    auto hint=ui.focus==Focus::Config?"Left / Right    Adjust        Up / Down    Choose setting":
        ui.focus==Focus::Search?"Type to filter     /     Enter to finish     /     Delete to clear":
        std::format("{} / {}   Tabs       {}   Toggle       {}   Config       {}   Review       {}   Search       {}   Filter",
            key("l1"),key("r1"),key("square"),key("triangle"),key("start"),key("l3"),key("r3"));
    Label({l.footer.x+8,l.footer.y+22,l.footer.w-16,21},hint,13,muted,true);
}
} // namespace desktop_ui::loader
