#include "common.h"
#include "platform/native_60.hpp"
#include "platform/replay_timing.hpp"
#include "luau_runtime.hpp"
#include "sphida.hpp"
#include <array>

#include <libvu0.h>
#include <sifdev.h>

#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <span>
#include <string_view>

#include "character.hpp"
#include "dataread.hpp"
#include "dbg_font.hpp"
#include "dng_main.hpp"
#include "editloop.hpp"
#include "effectlist.hpp"
#include "event.hpp"
#include "event_func.hpp"
#include "gamepad.hpp"
#include "mainloop.hpp"
#include "mapselect.hpp"
#include "menucommon.hpp"
#include "mg_camera.hpp"
#include "mg_drawprim.hpp"
#include "mg_math.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "nd_meswin.hpp"
#include "padcontrol.hpp"
#include "runscript.hpp"
#include "savedata.hpp"
#include "sceneseq.hpp"
#include "scenesnd.hpp"
#include "snd_mngr.hpp"
#include "sound.hpp"
#include "test_hooks.hpp"
#include "text/bounded.hpp"

/**
 *
 * Interpreter running the active scene event script.
 *
 */
CRunScript EventScript;

namespace {
/**
 *
 * Identifies the current use of the permanent native event stack.
 *
 */
std::uint64_t event_script_generation = 0;

constexpr int kDoorSoundFrame = 25;
constexpr int kDoorFadeFrame = 30;
constexpr int kDoorFinishedFrame = 61;
float door_elapsed = -1.0f;
bool submode_midpoint = false;

// A coroutine can be waiting for part of an authored frame. A press or release
// it did not read can still be observed on the next simulation field.
int carried_down{};
int carried_up{};
int observed_down{};
int observed_up{};
std::array<bool, PAD_CTRL_BTN_MAX> observed_mapped{};
bool reading_event_input{};

} // namespace

/**
 *
 * Scene receiving the active event script's commands.
 *
 */
CScene *EventScene;

int LoadNpcTalkMes(mgCMemory *memory) {
    char path[0x4C];
    int  size = {};
    if (memory == nullptr || memory->lock != 0) {
        return 0;
    }
    const auto available = dc2::memory::RemainingBytes(*memory);
    if (available.size() <= 2 * sizeof(u_long128)) {
        return 0;
    }
    const auto destination = available.first(available.size() - 2 * sizeof(u_long128));
    auto      *buffer = destination.data();

    const int primary_length = std::snprintf(path, sizeof path, "event/talk/npc_talk_c%d_%d.txt", GetNowChapter(GetSaveData()), LanguageCode);
    if (primary_length < 0 || static_cast<std::size_t>(primary_length) >= sizeof path) {
        return 0;
    }

    if (LoadFile2(path, destination, &size, 0) == 0) {
        const int fallback_length = std::snprintf(path, sizeof path, "event/talk/npc_talk_c2_%d.txt", LanguageCode);
        if (fallback_length < 0 || static_cast<std::size_t>(fallback_length) >= sizeof path) {
            return 0;
        }

        if (LoadFile2(path, destination, &size, 0) == 0) {
            return 0;
        }
    }

    if (size <= 0 || memory->Alloc(size / 16 + 1) == nullptr) {
        return 0;
    }
    const auto lease = dc2::memory::ArenaBuffer::Bind(*memory, {buffer, static_cast<std::size_t>(size)});
    if (lease.Bytes().empty()) {
        return 0;
    }
    EdEventInfo.npc_talk_text = reinterpret_cast<char *>(buffer);
    EdEventInfo.npc_talk_size = size;
    EdEventInfo.npc_talk_storage = lease;
    return 1;
}

void ResetNpcTalkMes() {
    EdEventInfo.npc_talk_text = nullptr;
    EdEventInfo.npc_talk_size = 0;
    EdEventInfo.npc_talk_storage = {};
}

int GetSquareEvent() {
    CSaveData *save_data = {};

    save_data = GetSaveData();

    if (save_data == nullptr) {
        return 0;
    }

    if (save_data->CheckNowTourEvent() == 0) {
        return 0;
    }

    return save_data->CheckNowTourType();
}

void InitEvent(CScene *scene) {
    EventSeqInit();
    EventScene = scene;
    EdEventInfo.projection = mgGetProjection();
}

int RunEvent(int event_no, CScene *scene) {
    EventScene = scene;
    door_elapsed = -1.0f;
    submode_midpoint = false;
    const auto generation = ++event_script_generation;
    if (replay_timing::TracesEventCamera() && replay_timing::Elapsed() >= 0) {
        std::fprintf(stderr, "timing cue %d event %d\n", replay_timing::Elapsed(), event_no);
    }
    dc2::debug::ObserveHalloweenPreambleEvent(event_no, scene, nullptr, 0);
    const int result = EventScript.run(event_no);
    if (event_script_generation == generation && EventScript.prog != nullptr && !EventScript.end) {
        dc2::debug::ObserveHalloweenPreambleEvent(event_no, scene, &EventScript, result);
    }
    return result;
}

int EventDoorLoop(int frame, int use_scene_se) {
    /**
     *
     * Camera offsets used by the door-opening sequence.
     *
     */
    static float vv[3][4] __attribute__((aligned(16))) = {
        {-94.0f, 35.5f, -106.5f, 1.0f},
        {105.0f, 32.5f, -28.5f,  1.0f},
        {113.0f, 34.5f, 82.5f,   1.0f}
    };

    float         character_pos[4];
    float         character_rot[4];
    float         camera_pos[4];
    float         camera_ref[4];
    sceVu0FMATRIX rotation;
    float         rotated_offset[4];

    character_pos[0] = EdEventInfo.func_fparam[0];
    character_pos[1] = EdEventInfo.func_fparam[1];
    character_pos[2] = EdEventInfo.func_fparam[2];
    character_rot[0] = 0.0f;
    character_rot[1] = EdEventInfo.func_fparam[3];
    character_rot[2] = 0.0f;
    camera_pos[0] = EdEventInfo.func_fparam[4];
    camera_pos[1] = EdEventInfo.func_fparam[5];
    camera_pos[2] = EdEventInfo.func_fparam[6];
    CCharacter2     *character = GetCharacter(EdEventInfo.func_iparam[0]);
    mgCCamera       *camera = GetActiveCamera();
    mgCCameraFollow *follow = (mgCCameraFollow *) GetActiveCamera();

    if (frame <= 0) {
        character->SetPosition(character_pos);
        character->SetRotation(character_rot);

        if (use_scene_se != 0) {
            character->SetMotion("\x83\x68\x83\x41\x8A\x4A\x82\xAF", 2);
        } else {
            character->SetMotion("\x83\x68\x83\x41\x8A\x4A\x82\xAF", 2);
        }
    } else if (frame == kDoorSoundFrame) {
        u32 bank = EventScene->se_base_id;

        if (use_scene_se != 0) {
            sndSePlay(bank, EdEventInfo.func_iparam[2], 0);
        } else {
            int effect = {};

            switch (EdEventInfo.door_type) {
                case 1:
                    effect = 2;
                    break;
                case 2:
                    effect = 4;
                    break;
                case 3:
                    effect = 6;
                    break;
                case 4:
                    effect = 8;
                    break;
                case 5:
                    effect = 13;
                    break;
                default:
                    effect = 0;
                    break;
            }

            sndSePlay(bank, effect, 0);
            EdEventInfo.door_type = 0;
        }
    } else if (frame == kDoorFadeFrame) {
        EventScene->fade.FadeOut(30, 0.0f, 0.0f, 0.0f);
    }

    if (frame >= kDoorFinishedFrame) {
        return 1;
    }

    camera_ref[0] = character_pos[0] + EdEventInfo.func_fparam[7];
    camera_ref[1] = character_pos[1] + EdEventInfo.func_fparam[8];
    camera_ref[2] = character_pos[2] + EdEventInfo.func_fparam[9];

    if (camera != nullptr) {
        follow->FollowOff();
        camera->SetRef(camera_ref);
    }

    if (camera_pos[0] == 0.0f && camera_pos[1] == 0.0f && camera_pos[2] == 0.0f) {
        sceVu0UnitMatrix(rotation);
        sceVu0RotMatrixY(rotation, rotation, character_rot[1]);
        sceVu0ApplyMatrix(rotated_offset, rotation, vv[1]);
        sceVu0AddVector(rotated_offset, camera_ref, rotated_offset);

        if (camera != nullptr) {
            camera->SetPos(rotated_offset);
        }
    } else if (camera != nullptr) {
        camera->SetPos(camera_pos);
    }

    return 0;
}

int StartEventSyori() {
    int started = -1;

    if (EdEventInfo.event_no != -1) {
        if (EventScene != nullptr) {
            started = EdEventInfo.event_no;
            EventScene->RunEvent(EdEventInfo.event_no, nullptr);
            EdEventInfo.event_no = -1;
        }
    }

    return started;
}

void SkipEventStart() {
    (&EventScene->fade)->FadeOut(30, EdEventInfo.skip_fade_color[0], EdEventInfo.skip_fade_color[1], EdEventInfo.skip_fade_color[2]);
    EdEventInfo.skip_state = 2;
}

void SkipEvent() {
    ClsMes *message = GetEventMessage(0);

    if (message != nullptr) {
        message->draw_speed = message->GetDrawSpeedDef();
        message->mes_no = -1;
        message->text_ptr = nullptr;
        message->open = 0;
        message->fade = 0;
        message->fukidashi_centre_x = -1;
        message->fukidashi_centre_y = -1;
    }

    message = GetEventMessage(1);

    if (message != nullptr) {
        message->draw_speed = message->GetDrawSpeedDef();
        message->mes_no = -1;
        message->text_ptr = nullptr;
        message->open = 0;
        message->fade = 0;
        message->fukidashi_centre_x = -1;
        message->fukidashi_centre_y = -1;
    }

    CSnd.StreamClose(1);
    EdEventInfo.stream_reading = 0;
    EventScript.skip();
}

bool CheckEventSkip() {
    return EdEventInfo.skip_state != 0;
}

static void AdvanceEventDoor() {
    const int previous_frame = door_elapsed < 0.0f ? -1 : static_cast<int>(door_elapsed);
    door_elapsed = door_elapsed < 0.0f ? 0.0f : door_elapsed + native60::StepFraction();
    const int frame = static_cast<int>(door_elapsed);
    if (frame != previous_frame && EventDoorLoop(frame, 1)) {
        door_elapsed = -1.0f;
        EdEventInfo.command_mode = EVENT_COMMAND_RUN;
        EdEventInfo.request = EVENT_REQUEST_NONE;
    }
}

static int StepEventTimeline(bool authored_tick) {
    int        request = {};
    int        index = {};
    mgCMemory *buffer = {};
    char      *program = {};
    int        file_size = {};

    switch (EdEventInfo.skip_state) {
        case EVENT_SKIP_NONE:
            break;
        case EVENT_SKIP_ENABLED:
            if (EdEventInfo.skip_button == PAD_BTN_EVENT_SKIP_2 && EventPadButtonState(EdEventInfo.skip_button)) {
                SkipEventStart();
            }

            break;
        case EVENT_SKIP_FADE_OUT:
            if (EventScene->fade.FadeCheck()) {
                EventScene->fade.FadeOut(0, EdEventInfo.skip_fade_color[0], EdEventInfo.skip_fade_color[1], EdEventInfo.skip_fade_color[2]);
                EdEventInfo.skip_state = EVENT_SKIP_WAIT_SOUND;
            }

            break;
        case EVENT_SKIP_WAIT_SOUND:
            if (CSnd.StreamOpenState() == 0) {
                BreakReadBG();
                SkipEvent();
                EdEventInfo.skip_state = EVENT_SKIP_NONE;
                EdEventInfo.request = EVENT_REQUEST_NONE;
            }

            return EdEventInfo.request;
    }

    SetCamWorldCoordGyaku(EventScene->GetCamera(EventScene->active_camera));

    if (EdEventInfo.command_mode != EVENT_COMMAND_DOOR) {
        door_elapsed = -1.0f;
    }
    switch (EdEventInfo.command_mode) {
        case EVENT_COMMAND_DOOR:
            AdvanceEventDoor();
            break;
        case EVENT_COMMAND_SUB_MODE:
            // A script requests a menu on one update and hands off on the
            // next authored boundary. Continue live scene tracks in between.
            if (submode_midpoint) {
                submode_midpoint = false;
                break;
            }
            EdEventInfo.command_mode = EVENT_COMMAND_RUN;
            EdEventInfo.request = EVENT_REQUEST_NONE;
            SetCamWorldCoord(EventScene->GetCamera(EventScene->active_camera));
            return EVENT_REQUEST_SUB_MODE;
        case EVENT_COMMAND_UNK_1:
        case EVENT_COMMAND_UNK_2:
            break;
        default:
            if (!luau_runtime::ResumeOnField(&EventScript, native60::StepFraction(), authored_tick) && authored_tick) {
                EventScript.resume();
            }
            submode_midpoint = EdEventInfo.command_mode == EVENT_COMMAND_SUB_MODE &&
                               native60::StepFraction() == 0.5f;
            break;
    }

    if (!EventScript.end) {
        EdEventStep();
    }

    SetCamWorldCoord(EventScene->GetCamera(EventScene->active_camera));
    request = EdEventInfo.request;

    switch (request) {
        case EVENT_REQUEST_GOTO:
            EdEventInfo.command_mode = EVENT_COMMAND_RUN;
            EdEventInfo.request = EVENT_REQUEST_NONE;
            return EVENT_REQUEST_GOTO;
        case EVENT_REQUEST_LOAD_SCRIPT: {
            const std::string_view script_name = dc2::text::View(EdEventInfo.script_name);
            const std::size_t      separator = script_name.find('/');
            if (separator == 0 || separator == std::string_view::npos || separator >= 0x20) {
                EdEventEnd();
                return EVENT_REQUEST_END;
            }
            const std::string map_path = dc2::world::MapPath(script_name.substr(0, separator));
            std::string       directory = DivPathName(map_path).first;
            directory.append(script_name.substr(separator + 1));

            switch (GetNowLoopNo()) {
                case LOOP_EDIT:
                    buffer = &ScriptBuffer__2;
                    break;
                case LOOP_DUNGEON:
                    buffer = &BuffScriptData;
                    break;
                default:
                    EdEventEnd();
                    return EVENT_REQUEST_END;
            }

            std::string file_path = directory;
            buffer->stReset();
            if (buffer->stack == nullptr) {
                break;
            }
            buffer->Align64();
            const auto available = dc2::memory::RemainingBytes(*buffer);
            if (available.size() <= sizeof(u_long128) || buffer->lock != 0) {
                break;
            }
            const auto destination = available.first(available.size() - sizeof(u_long128));
            program = reinterpret_cast<char *>(destination.data());

            if (LoadFile2(file_path.data(), destination, &file_size, 0)) {
                buffer->Alloc(((unsigned int) file_size & 0xF) ? ((unsigned int) file_size >> 4) + 1 : (unsigned int) file_size >> 4);
                SetEventScript(destination.first(static_cast<std::size_t>(file_size)), buffer);
                index = StartEventSyori();

                if (GetNowLoopNo() == LOOP_DUNGEON && index >= 0) {
                    EventScene->event_run = 0;
                    RunEvent(index, DngMainScene);
                }
            } else if (LoadFile2(directory.data(), destination, &file_size, 0)) {
                buffer->Alloc(((unsigned int) file_size & 0xF) ? ((unsigned int) file_size >> 4) + 1 : (unsigned int) file_size >> 4);
                SetEventScript(destination.first(static_cast<std::size_t>(file_size)), buffer);
                index = StartEventSyori();

                if (GetNowLoopNo() == LOOP_DUNGEON && index >= 0) {
                    EventScene->event_run = 0;
                    RunEvent(index, DngMainScene);
                }
            }

            break;
        }
        case EVENT_REQUEST_MAP_JUMP:
            EdEventInfo.request = EVENT_REQUEST_NONE;
            return EVENT_REQUEST_MAP_JUMP;
        case EVENT_REQUEST_INTERIOR:
            EdEventInfo.request = EVENT_REQUEST_NONE;
            return EVENT_REQUEST_INTERIOR;
        case EVENT_REQUEST_OUTSIDE:
            EdEventInfo.request = EVENT_REQUEST_NONE;
            return EVENT_REQUEST_OUTSIDE;
        case EVENT_REQUEST_EDIT_MODE:
            EdEventInfo.request = EVENT_REQUEST_NONE;
            return EVENT_REQUEST_EDIT_MODE;
        case EVENT_REQUEST_RESET_EDIT:
            EdEventInfo.request = EVENT_REQUEST_NONE;
            return EVENT_REQUEST_RESET_EDIT;
        case EVENT_REQUEST_RESTART_EDIT:
            EdEventInfo.request = EVENT_REQUEST_NONE;
            return EVENT_REQUEST_RESTART_EDIT;
        default:
            if (EventScript.end) {
                EdEventEnd();
                return EVENT_REQUEST_END;
            }

            return EVENT_REQUEST_NONE;
    }

    EdEventInfo.request = EVENT_REQUEST_NONE;
    return request;
}

static void TraceReplayCamera(int result) {
    if (!replay_timing::TracesEventCamera() && !replay_timing::TracesScripts()) return;
    auto *camera = GetActiveCamera();
    if (camera == nullptr) return;
    float eye[4]{}, target[4]{};
    camera->GetPos(eye);
    camera->GetRef(target);
    std::fprintf(stderr, "timing camera %d %llu %d %.6f %.6f %.6f %.6f %.6f %.6f\n",
                 replay_timing::TraceField(), static_cast<unsigned long long>(event_script_generation), result,
                 eye[0], eye[1], eye[2], target[0], target[1], target[2]);
    std::fprintf(stderr, "timing projection %d %.6f\n", replay_timing::TraceField(), mgGetProjection());
}

int EventButtonsDown(int mask) {
    int down = GamePad__2.GetPadDown();
    if (reading_event_input) {
        down |= carried_down;
        observed_down |= down & mask;
    }
    return down & mask;
}

int EventButtonsUp() {
    int up = GamePad__2.GetPadUp();
    if (reading_event_input) {
        up |= carried_up;
        observed_up |= up;
    }
    return up;
}

int EventPadButtonState(int button) {
    const int value = PadCtrl.Btn(button);
    if (value != 0 && reading_event_input && button >= 0 && button < PAD_CTRL_BTN_MAX) {
        const int config = PadCtrl.btn[button].config;
        const int mask = config & 0xffff;
        switch (config & PAD_CTRL_TRIGGER_MASK) {
            case PAD_CTRL_TRIGGER_DOWN:
                observed_down |= GamePad__2.GetPadDown() & mask;
                observed_mapped[button] = true;
                break;
            case PAD_CTRL_TRIGGER_UP:
                observed_up |= GamePad__2.GetPadUp() & mask;
                observed_mapped[button] = true;
                break;
        }
    }
    return value;
}

int EventLoop() {
    if (EventScene == nullptr) {
        return EVENT_REQUEST_END;
    }
    if (!EventScript.end && EdEventInfo.skip_state != EVENT_SKIP_WAIT_SOUND) {
        if (auto *sphida = GetSphidaPtr(); sphida && sphida->play_flag) {
            sphida->pow_gage.Step();
        }
    }
    if (replay_timing::TracesEventCamera()) replay_timing::Ready();
    static const bool trace = std::getenv("DC2_EVENT_CLOCK_TRACE") != nullptr;
    auto step = [](bool authored_tick) {
        const int result = StepEventTimeline(authored_tick);
        TraceReplayCamera(result);
        if (trace) {
            float eye[4]{};
            if (auto *camera = GetActiveCamera()) {
                camera->GetPos(eye);
            }
            std::fprintf(stderr, "event-clock %d %llu %d %d %.2f %.2f %.2f\n", mgGetVSyncCount(),
                         static_cast<unsigned long long>(event_script_generation), EdEventInfo.command_mode,
                         result, eye[0], eye[1], eye[2]);
        }
        return result;
    };
    if (native60::StepFraction() == 1.0f) {
        return step(true);
    }

    // Preserve the cadence of fallback bytecode and intentionally aligned cues.
    // The event state machine and all active sequence tracks run on either field.
    static std::uint64_t generation{};
    static bool authored_tick = true;
    static std::array<int, PAD_CTRL_BTN_MAX> pending{};
    if (generation != event_script_generation) {
        generation = event_script_generation;
        pending.fill(0);
        carried_down = carried_up = 0;
        // A replacement script inherits the current phase of the scene clock.
    }
    std::array<int, PAD_CTRL_BTN_MAX> original{};
    for (int i = 0; i < PAD_CTRL_BTN_MAX; ++i) {
        original[i] = PadCtrl.btn[i].value;
        PadCtrl.btn[i].value |= pending[i];
    }

    const int down = GamePad__2.GetPadDown();
    const int up = GamePad__2.GetPadUp();
    observed_down = observed_up = 0;
    observed_mapped.fill(false);
    reading_event_input = true;
    const int result = step(authored_tick);
    reading_event_input = false;
    authored_tick = !authored_tick;

    carried_down = down & ~observed_down;
    carried_up = up & ~observed_up;
    for (int i = 0; i < PAD_CTRL_BTN_MAX; ++i) {
        PadCtrl.btn[i].value = original[i];
        const int config = PadCtrl.btn[i].config;
        const int mask = config & 0xffff;
        const int trigger = config & PAD_CTRL_TRIGGER_MASK;
        const int physical = (trigger == PAD_CTRL_TRIGGER_UP ? up : down) & mask;
        const int unread = (trigger == PAD_CTRL_TRIGGER_UP ? carried_up : carried_down) & mask;
        const bool consumed = observed_mapped[i] || (physical != 0 && unread == 0);
        pending[i] = (trigger == PAD_CTRL_TRIGGER_DOWN || trigger == PAD_CTRL_TRIGGER_UP) && !consumed
                         ? original[i]
                         : 0;
    }
    return result;
}

ClsMes *GetEventMessage(int index) {
    ClsMes *message = {};

    message = nullptr;

    if (EventScene != nullptr) {
        message = EventScene->GetMessage(index);
    }

    return message;
}

mgCCamera *GetActiveCamera() {
    mgCCamera *camera = {};

    camera = nullptr;

    if (EventScene != nullptr) {
        camera = (mgCCamera *) EventScene->GetCamera(EventScene->active_camera);
    }

    return camera;
}

CCharacter2 *GetCharacter(int index) {
    CCharacter2 *character = {};

    character = nullptr;

    if (EventScene != nullptr) {
        character = EventScene->GetCharacter(index);
    }

    return character;
}

#include "common.h"
#include "mw_runtime.h"

#include <algorithm>
#include <array>

#include "dng_main.hpp"
#include "event.hpp"
#include "event_func.hpp"
#include "event_text.hpp"
#include "mainloop.hpp"
#include "mglib.hpp"
#include "platform/game_loop_state.hpp"
#include "runscript.hpp"
#include "script_guards.hpp"
#include "stubs/event.hpp"
#include "swordeffect.hpp"

namespace {
int ClearDungeonEffects(dc2::script::RunArguments /*unused*/, int /*unused*/) {
    RocketLauncher.Clear();
    for (int i = 0; i < 16; ++i) {
        MachineGun.active[i] = 0;
        MachineGun.col_prim_id[i] = -1;
    }
    MachineGun.index = 0;
    LaserGun.Clear();
    // Town events share this external, but only the dungeon owns FxScriptMan, which can be null on
    // first entry or point into a retired dungeon arena.
    if (PortLoopNo == LOOP_DUNGEON && FxScriptMan != nullptr) {
        FxScriptMan->AllClearEffSpt();
    }
    return true;
}
} // namespace

namespace {
// The interpreter's runtime arrays outlive each event; the file arena only keeps the program bytes.
std::array<RS_STACKDATA, 128> event_script_values;
std::array<RS_CALLDATA, 512>  event_script_calls;

/**
 *
 * Retains a result only in the permanent event stack and current program generation.
 *
 */
dc2::script::DeferredIntegerWriter CaptureEventInteger(void *, RS_STACKDATA &value) {
    for (std::size_t index = 0; index < event_script_values.size(); ++index) {
        if (&value == &event_script_values[index]) {
            const auto  generation = event_script_generation;
            const auto *program = EventScript.prog;
            return [index, generation, program](int result) {
                if (EventScript.prog != nullptr && EventScript.prog == program && event_script_generation == generation) {
                    event_script_values[index].val.i = result;
                }
            };
        }
    }
    return {};
}

void ConfigureEventScriptFunctions() {
    dc2::debug::ObserveHalloweenPreambleEvent(-1, nullptr, nullptr, 0);
    SetEventFunc(&EventScript);
    ++event_script_generation;
    EventScript.deferred_integer_factory = CaptureEventInteger;
    static std::array<dc2::script::RunFunction, EVENT_EXT_FUNC_NUM> functions;
    std::copy_n(EventScript.ext_func_table, EVENT_EXT_FUNC_NUM, functions.begin());
    functions[EVENT_EXT_DNG_EFFECT_ALL_CLEAR] = ClearDungeonEffects;
    ReplaceEventTextExternals(functions);
    script_guards::GuardEventExternals(functions);
    EventScript.ext_func(functions.data(), functions.size());
}
} // namespace

void SetEventScript(std::span<u8> program, mgCMemory *memory) {
    dc2::debug::ObserveHalloweenPreambleEvent(-1, nullptr, nullptr, 0);
    if (memory == nullptr || !EventScript.load(program, event_script_values, event_script_calls)) {
        EventScript.DeleteProgram();
        return;
    }
    ConfigureEventScriptFunctions();
}
