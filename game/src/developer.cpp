#include "developer.hpp"
#include "audio/output_metrics.hpp"
#include "audio/mixer.hpp"
#include "audio/openal.hpp"
#include "audio/acoustics.hpp"
#include "audio_init.hpp"
#include "controller_speaker.hpp"
#include "platform/audio.hpp"
#include "dungeon_lab.hpp"
#include "dungeon_lab_record.hpp"
#include "platform/paths.hpp"
#include "platform/player_profile.hpp"
#include "platform/profile_document.hpp"
#include "platform/native_plugins.hpp"
#include "platform/session_events.hpp"
#include "test_hooks.hpp"
#include <SDL3/SDL.h>
#include <algorithm>
#include <chrono>
#include <ctime>
#include <format>
#include <stdexcept>

namespace dc2::dev {
namespace fs = std::filesystem;
namespace tape = dungeon_lab::tape;
using Json = nlohmann::json;
namespace {
Run request;
fs::path work, previous_save;
bool previous_invincible, aborted;
std::optional<uint32_t> previous_seed;
PlaybackControls controls;
uint64_t expected_ticks{};
void TransportInput(const SDL_Event &event) {
    if (!running) return;
    if (event.type==SDL_EVENT_KEY_DOWN && !event.key.repeat) {
        if (event.key.scancode==SDL_SCANCODE_F8) controls.stop=true;
        if (tape::playing && event.key.scancode==SDL_SCANCODE_F6) controls.Toggle();
        if (tape::playing && controls.paused && event.key.scancode==SDL_SCANCODE_F7) controls.step=true;
    }
    if (event.type!=SDL_EVENT_GAMEPAD_BUTTON_DOWN) return;
    auto *pad=SDL_GetGamepadFromID(event.gbutton.which);
    if (!pad || !SDL_GetGamepadButton(pad,SDL_GAMEPAD_BUTTON_BACK)) return;
    if (event.gbutton.button==SDL_GAMEPAD_BUTTON_START) controls.stop=true;
    if (tape::playing && event.gbutton.button==SDL_GAMEPAD_BUTTON_SOUTH) controls.Toggle();
    if (tape::playing && controls.paused && event.gbutton.button==SDL_GAMEPAD_BUTTON_WEST) controls.step=true;
}
std::uint64_t start{}, last{}, frames{}, total{};
struct Sample { double cpu, interval; };
struct Entry { uint64_t frame; events::Event event; };
std::array<Sample,1800> samples;
std::array<Entry,512> entries;
uint64_t sequence{};
constexpr std::array kinds{
    "Floor enter","Floor exit","Floor clear","Monster hit","Lethal hit","Monster defeated",
    "Character hit","Knockout","Death","Item acquired","Item removed","Equipment changed",
    "Reward","Expedition sent","Expedition collected","Back room claimed","Fusion gained",
    "Fusion spent","Specialist fusion","Weapon level","Build up","Weapon ABS","Wear","Repair",
    "Fishing points","Spheda loss","Spheda win","Spheda medal","Spheda unfinished","Spheda retry",
    "Spheda revisit","Course ready","Play stopped","Strokes consumed","Autosave","Autosave failed",
    "Actor spawned","Actor retired"};
static_assert(kinds.size() == size_t(events::Kind::ActorRetired)+1);

std::string Stamp() {
    const auto now=std::chrono::system_clock::now();
    const auto stamp=std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_s(&local,&stamp);
    const auto ms=std::chrono::duration_cast<std::chrono::milliseconds>(now.time_since_epoch()).count()%1000;
    return std::format("{:04}-{:02}-{:02}  {:02}-{:02}-{:02}-{:03}",local.tm_year+1900,
        local.tm_mon+1,local.tm_mday,local.tm_hour,local.tm_min,local.tm_sec,ms);
}

void Leave() {
    tape::finished = true;
    session::active.Stop(session::Outcome::ReturnHome);
}
} // namespace

fs::path Root() { return profile::Root() / "Developer"; }

void Request(Run run) {
    if (!enabled || pending || running || session::active.stopping || !session::active.home ||
        run.stage < 0 || run.stage >= int(names.size())) throw std::runtime_error("Lab unavailable");
    if (!run.replay.empty()) {
        const auto meta = profile::ReadObject(run.replay.parent_path() / "session.json");
        if (!meta || meta->at("seed") != 1234 || meta->at("floor") != run.stage+1)
            throw std::runtime_error("Invalid session metadata");
        run.loadout = meta->value("loadout","legacy");
        if (run.loadout != "legacy" && run.loadout != "progressive-v1" && run.loadout != "progressive-v2")
            throw std::runtime_error("Unsupported recording loadout");
        run.invincible = meta->at("invincible").get<bool>();
        expected_ticks = meta->value("ticks",uint64_t(0));
        if (meta->contains("ticks") && !expected_ticks)
            throw std::runtime_error("Incomplete recording");
        std::ifstream stream(run.replay);
        char tag;
        int version, seed, stage;
        if (!(stream >> tag >> version >> seed >> stage) || tag!='D' || version!=1 || seed!=1234 ||
            stage != run.stage) throw std::runtime_error("Invalid recording header");
    }
    previous_save = PathsSaveRoot();
    const auto dir = Root() / (run.replay.empty() ? "Recordings" : "Playback");
    fs::create_directories(dir);
    work = dir / Stamp();
    if (!fs::create_directory(work) || !fs::create_directory(work / "saves"))
        throw std::runtime_error("Cannot create isolated lab folder");
    if (run.replay.empty() && !profile::WriteObject(work / "session.json",
        {{"ticks",0},{"floor",run.stage+1},{"loadout",run.loadout},{"seed",1234},{"invincible",run.invincible}}))
        throw std::runtime_error("Could not save lab metadata");
    request = std::move(run);
    pending = true;
    session::active.Stop(session::Outcome::ReturnHome);
}

void Begin(INIT_LOOP_ARG &arg) {
    pending = false;
    running = true;
    static const bool hooked = [] { WindowAddEventHook(TransportInput); return true; }();
    (void)hooked;
    controls = {};
    aborted = false;
    result.clear();
    previous_invincible = GameInvincible();
    previous_seed = GameSeed();
    PathsSetSaveRoot(work / "saves");
    GameSetInvincible(request.invincible);
    tape::Reset();
    tape::managed = true;
    if (request.replay.empty()) tape::capture = work / "actions.dcl";
    else tape::playback = request.replay;
    dungeon_lab::active = true;
    dungeon_lab::advance = dungeon_lab::sweep = false;
    dungeon_lab::stage = arg.map_no = request.stage;
    dungeon_lab::progressive = request.loadout != "legacy";
    dungeon_lab::armory = request.loadout == "progressive-v2";
    std::fprintf(stderr,"developer: lab=%d mode=%s isolated=%s\n", request.stage+1,
        request.replay.empty() ? "record" : "play", PathsDisplay(PathsSaveRoot()).c_str());
}

// Pause only between complete ticks. Keep pumping close events without reading
// another sample or advancing any gameplay clocks.
void Poll() {
    if (session::active.stopping) return;
    if (tape::finished || (tape::recording && request.limit && tape::tick >= unsigned(request.limit)))
        return Leave();
    while (controls.Wait() && !session::active.stopping) {
        BreakInterval();
        SDL_Delay(8);
        session::PollWindowEvents();
    }
    if (controls.stop) {
        aborted = !request.replay.empty();
        Leave();
    }
}

void Finish() {
    if (!running) return;
    const auto ticks = tape::tick;
    if (tape::recording) {
        tape::output.close();
        if (tape::output.fail()) tape::failed = true;
    }
    const bool play = !request.replay.empty();
    if (play && tape::finished && !aborted && expected_ticks && ticks!=expected_ticks)
        tape::failed=true;
    if (tape::recording && !tape::failed && ticks) {
        auto doc = profile::ReadObject(work/"session.json");
        if (doc) (*doc)["ticks"] = ticks;
        if (!doc || !profile::WriteObject(work/"session.json",*doc)) tape::failed=true;
    }
    const char *status = tape::failed ? (play ? "Replay diverged" : "Recording failed") :
        !ticks ? "No input captured" : !play ? "Recorded" :
        aborted || !tape::finished ? "Playback stopped" : "Replay complete";
    result = std::format("{}   /   {} ticks", status, ticks);
    std::fprintf(stderr,"developer: %s\n", result.c_str());
    tape::Reset();
    GameSetInvincible(previous_invincible);
    GameSetSeed(previous_seed);
    PathsSetSaveRoot(previous_save);
    dungeon_lab::active = dungeon_lab::advance = dungeon_lab::progressive = dungeon_lab::armory = false;
    dungeon_lab::healingFallback = false;
    dungeon_lab::roster.clear();
    running = false;
    returning = true;
}

std::string Banner() {
    if (running)
        return std::format("Lab {:02}   {} {}   {}F8 Stop",dungeon_lab::stage+1,
            request.replay.empty() ? "REC" : "PLAY",tape::tick,
            request.replay.empty() ? "" : "F6 Pause   F7 Step   ");
    return {};
}

void Observe(const events::Event &event) noexcept {
    if (!trace || events::LoadoutSetup::Active() || size_t(event.kind)>=kinds.size()) return;
    entries[total++ % entries.size()] = {sequence,event};
}

void ClearTrace() { total = 0; }
void BreakInterval() { last = 0; }
void ResetTiming() {
    frames = last = start = 0;
    plugins::ResetTiming();
}
void StartFrame() {
    ++sequence;
    if (profile_ticks) start = SDL_GetTicksNS();
}
void EndFrame() {
    if (!profile_ticks || !start) return;
    const auto end = SDL_GetTicksNS();
    samples[frames++ % samples.size()] = {(end-start)*1e-6, last ? (start-last)*1e-6 : 0.0};
    last = start;
}

std::vector<std::string> Stats() {
    const auto count = std::min<uint64_t>(frames,samples.size());
    std::vector<std::string> rows{std::format("{} gameplay ticks",count)};
    for (const auto &plugin : plugins::Report()) {
        if (plugin.events) rows.push_back(std::format("{}  {} events  {:.2f} us avg",
            plugin.id, plugin.events, plugin.total_ns / (1000.0 * plugin.events)));
    }
    if (!count) return rows;
    for (int i=0;i<2;++i) {
        std::vector<double> values;
        for (size_t j=0;j<count;++j) {
            double value = i ? samples[j].interval : samples[j].cpu;
            if (value>0) values.push_back(value);
        }
        if (values.empty()) continue;
        std::ranges::sort(values);
        rows.push_back(i ? "Tick interval (ms)" : "Frame work (ms)");
        rows.push_back(std::format("Median {:.2f}   p95 {:.2f}   Peak {:.2f}", values[values.size()/2],
            values[(values.size()*95-1)/100],values.back()));
    }
    return rows;
}

std::vector<std::string> Events(bool actors) {
    std::vector<std::string> lines;
    for (uint64_t n=0; n<std::min<uint64_t>(total,entries.size()); ++n) {
        const auto &[at,e] = entries[(total-1-n)%entries.size()];
        if ((e.kind==events::Kind::ActorSpawned || e.kind==events::Kind::ActorRetired)!=actors) continue;
        std::string text = std::format("{}  {}",at,kinds[size_t(e.kind)]);
        if (e.item>=0) text += std::format("  #{}",e.item);
        if (e.monster>=0) text += std::format("  M{}",e.monster);
        if (e.floor>=0) text += std::format("  {}/{}",e.stage,e.floor);
        if (e.slot>=0) text += std::format("  S{}",e.slot);
        if (e.amount!=1) text += std::format("  {:.2f}",e.amount);
        lines.push_back(std::move(text));
    }
    return lines;
}

namespace {
const char *AudioMode() {
    if (AudioOutputPaused()) return "Paused";
    if (AudioUsesTickClock()) return "Silent clock";
    return AudioOutputRunning() ? "Running" : "Off";
}

Json EndpointReport(const ::audio::OutputStats &s) {
    return {{"callbacks",s.callbacks},{"requested_frames",s.frames},{"last_frames",s.last_frames},
            {"over_budget",s.late},{"starts",s.starts},{"stalls",s.stalls},{"open_failures",s.open_failures},
            {"resume_failures",s.resume_failures},{"pause_failures",s.pause_failures},{"removals",s.removals},
            {"submission_failures",s.submissions_failed},{"lock_misses",s.lock_misses},
            {"max_lock_attempt_ns",s.max_lock_ns},{"max_ns",s.max_ns},
            {"p50_ns",s.p50_ns},{"p95_ns",s.p95_ns},{"p99_ns",s.p99_ns}};
}
} // namespace

std::vector<std::string> AudioStats() {
    std::vector<std::string> rows;
    auto append = [&](const char *label, const ::audio::OutputStats &s) {
        rows.push_back(std::format("{}    {} callbacks    {} frames last",label,s.callbacks,s.last_frames));
        rows.push_back(std::format("ms   p50 {:.2f}   p95 {:.2f}   p99 {:.2f}",s.p50_ns*1e-6,s.p95_ns*1e-6,s.p99_ns*1e-6));
        rows.push_back(std::format("Over budget {}    Busy locks {}    Stalls {}",s.late,s.lock_misses,s.stalls));
        rows.push_back(std::format("Starts {}    Removed {}    Errors {}",s.starts,s.removals,
            s.open_failures+s.pause_failures+s.resume_failures+s.submissions_failed));
    };
    const auto spatial = game_audio::SpatialAudioStats();
    const auto label = std::format("{}  {}", AudioMode(), spatial.active == 2 ? "HRTF" :
        spatial.active == 1 ? "OpenAL" : spatial.requested ? "Stereo fallback" : "Stereo");
    append(label.c_str(),AudioOutputStats());
    append("Controller",ControllerSpeakerStats());
    uint64_t dropped = 0;
    for (const auto &count : ::audio::voice_drops) dropped += count.load();
    rows.push_back(std::format("Synth {}/{}   Stolen {} / {}   Dropped {}", ::audio::DefaultMixer().ActiveVoices(),
        ::audio::kVoices, ::audio::voice_steals[0].load(), ::audio::voice_steals[1].load(), dropped));
    return rows;
}

void Export() {
    Json timings=Json::array(), history=Json::array();
    for (uint64_t i=frames-std::min<uint64_t>(frames,samples.size());i<frames;++i) {
        const auto &s=samples[i%samples.size()];
        timings.push_back({s.cpu,s.interval});
    }
    for (uint64_t i=total-std::min<uint64_t>(total,entries.size());i<total;++i) {
        const auto &[at,e]=entries[i%entries.size()];
        history.push_back({{"tick",at},{"kind",kinds[size_t(e.kind)]},{"item",e.item},{"companion",e.companion},
            {"monster",e.monster},{"level",e.level},{"target",e.target},{"stage",e.stage},{"floor",e.floor},
            {"character",e.character},{"job",e.job},{"slot",e.slot},{"generation",e.generation},
            {"amount",e.amount},{"credited",e.credited}});
    }
    Json plugins_report = Json::array();
    for (const auto &plugin : plugins::Report()) {
        plugins_report.push_back({{"id",plugin.id},{"runtime",plugin.wasm ? "wasm" : "native"},
            {"status",plugin.detail},{"events",plugin.events},{"total_ns",plugin.total_ns},{"peak_ns",plugin.peak_ns}});
    }
    const auto spatial = game_audio::SpatialAudioStats();
    Json audio_report = {{"state",AudioMode()},{"main",EndpointReport(AudioOutputStats())},
        {"spatial",{{"requested",spatial.requested},{"active",spatial.active},{"frames",spatial.frames},{"faults",spatial.faults}}},
        {"acoustics",{{"walls",game_audio::Acoustics().walls},{"doors",game_audio::Acoustics().doors},
                      {"traces",game_audio::Acoustics().traces},{"blocked",game_audio::Acoustics().blocked},
                      {"limited",game_audio::Acoustics().limited}}},
        {"controller",EndpointReport(ControllerSpeakerStats())},
        {"voice_steals_by_core",Json::array({::audio::voice_steals[0].load(),::audio::voice_steals[1].load()})}};
    constexpr std::array names{"music", "dialogue", "effects", "ambience", "menu", "movie"};
    const auto voices = ::audio::DefaultMixer().VoiceCounts();
    static_assert(names.size() == static_cast<size_t>(::audio::Bus::Count));
    for (size_t i = 0; i < names.size(); ++i) {
        audio_report["synth"][names[i]] = {{"active_main", voices[i]},
            {"stolen", ::audio::voice_victims[i].load()}, {"dropped", ::audio::voice_drops[i].load()}};
    }
    if (!profile::WriteObject(Root() / "Reports" / (Stamp()+".json"),
        {{"events",history},{"work_and_interval_ms",timings},{"summary",Stats()},{"plugins",plugins_report},{"audio",audio_report}}))
        throw std::runtime_error("Could not write the report");
    std::fprintf(stderr,"developer: exported events=%zu samples=%zu\n",history.size(),timings.size());
}
} // namespace dc2::dev
