#include "platform/content_registry.hpp"
#include "platform/runtime_ownership.hpp"
#include "dungeon_lab.hpp"
#include "developer.hpp"
#include "platform/native_60.hpp"
#include "platform/replay_timing.hpp"
#include "platform/world_packs.hpp"
#include "common.h"
#include "desktop_ui.hpp"
#include "audio/manager.hpp"

#include <libgraph.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <format>
#include <memory>
#include <span>
#include <stdexcept>
#include <string>
#include <type_traits>
#include <vector>

#include "charaviewlp.hpp"
#include "convviewlp.hpp"
#include "dataread.hpp"
#include "dng_main.hpp"
#include "editdata.hpp"
#include "editloop.hpp"
#include "font.hpp"
#include "gaiji.hpp"
#include "gamedata.hpp"
#include "gamepad.hpp"
#include "helpmes.hpp"
#include "inventmn.hpp"
#include "main.hpp"
#include "mainloop.hpp"
#include "platform/session.hpp"
#include "menudraw.hpp"
#include "platform/session_events.hpp"
#include <SDL3/SDL_events.h>
#include <map>
#include "mainloop3.hpp"
#include "mapselect.hpp"
#include "mapviewlp.hpp"
#include "memory/tracked_copy.hpp"
#include "menuchr.hpp"
#include "mg_drawprim.hpp"
#include "mg_memory.hpp"
#include "mg_texture.hpp"
#include "mglib.hpp"
#include "monster.hpp"
#include "movieviewlp.hpp"
#include "nd_meswin.hpp"
#include "nowload.hpp"
#include "npccfg.hpp"
#include "padcontrol.hpp"
#include "savedata.hpp"
#include "scene.hpp"
#include "platform/mod_api.hpp"
#include "platform/native_plugins.hpp"
#include "platform/player_profile.hpp"
#include "scenesnd.hpp"
#include "scriptinterpreter.hpp"
#include "snd_mngr.hpp"
#include "sndviewlp.hpp"
#include "subgame.hpp"
#include "sysmes.hpp"
#include "texviewlp.hpp"
#include "title.hpp"
#include "userdata.hpp"
#include "visualmotion.hpp"
#include "vlgr_info.hpp"
#include "water.hpp"

/**
 * Mode entered after the current main loop finishes.
 */
int NextLoopNo;
/**
 * Mode active before the current main loop.
 */
int PrevLoopNo;
/**
 * Whether input replay also captures screen images.
 */
int CaptureScreen;
/**
 * Selected pause-menu command.
 */
static int PauseSel;
/**
 * Stage of the pause menu.
 */
static int PauseMenuMode;
/**
 * Whether leaving the pause menu has started.
 */
static int exit_start;
/**
 * Opacity of the pause-menu screen fade.
 */
static float BlackFade;
/**
 * Opacity of the pause-menu message fade.
 */
static float BlackFade2;
/**
 * Main memory arena for game resources.
 */
u_long128 main_buffer[0x1A0000];
/**
 * Memory backing the system sound-effect loader.
 */
u_long128 SystemSeBuff[400];
/**
 * Memory backing configuration and villager data.
 */
u_long128      InfoBuff[5000];
static void    MenuInit(INIT_LOOP_ARG arg);
static void    MenuExit();
static int     MenuLoop();
static int     EventSelect();
LOOP_INIT_FUNC LoopInit[LOOP_MODE_NUM] = {
    MenuInit,
    EditInit,
    InitDungeonMain,
    TitleInit,
    InitCharaViewerMain,
    InitTextuerViewerMain,
    MapViewInit,
    InitSoundViewerMain,
    MovieViewInit,
    SVConvViewInit,
};
LOOP_MAIN_FUNC LoopMain[LOOP_MODE_NUM] = {
    MenuLoop,
    EditLoop,
    LoopDungeonMain,
    TitleLoop,
    LoopCharaViewerMain,
    LoopTextuerViewerMain,
    MapViewLoop,
    LoopSoundViewerMain,
    MovieViewLoop,
    SVConvViewLoop,
};
LOOP_EXIT_FUNC LoopExit[LOOP_MODE_NUM] = {
    MenuExit,
    EditExit,
    FinishDungeonMain,
    TitleExit,
    FinishCharaVieweMain,
    FinishTextuerVieweMain,
    MapViewExit,
    FinishSoundVieweMain,
    MovieViewExit,
    SVConvViewExit,
};
/**
 * Language-adjusted mappings from logical controls to pad buttons.
 */
static PAD_TABLE_ENTRY pad_table[] = {
    {PAD_BTN_CONFIRM,            PAD_CTRL_TRIGGER_DOWN, PAD_CIRCLE  },
    {PAD_BTN_CANCEL,             PAD_CTRL_TRIGGER_DOWN, PAD_CROSS   },
    {PAD_BTN_R1_HELD,            PAD_CTRL_TRIGGER_ON,   PAD_R1      },
    {PAD_BTN_L1_HELD,            PAD_CTRL_TRIGGER_ON,   PAD_L1      },
    {PAD_BTN_L2,                 PAD_CTRL_TRIGGER_DOWN, PAD_L2      },
    {PAD_BTN_MENU,               PAD_CTRL_TRIGGER_DOWN, PAD_TRIANGLE},
    {PAD_BTN_R2,                 PAD_CTRL_TRIGGER_DOWN, PAD_R2      },
    {PAD_BTN_UP,                 PAD_CTRL_TRIGGER_DOWN, PAD_UP      },
    {PAD_BTN_DOWN,               PAD_CTRL_TRIGGER_DOWN, PAD_DOWN    },
    {PAD_BTN_RIGHT,              PAD_CTRL_TRIGGER_DOWN, PAD_RIGHT   },
    {PAD_BTN_LEFT,               PAD_CTRL_TRIGGER_DOWN, PAD_LEFT    },
    {11,                         PAD_CTRL_TRIGGER_ON,   PAD_UP      },
    {12,                         PAD_CTRL_TRIGGER_ON,   PAD_DOWN    },
    {13,                         PAD_CTRL_TRIGGER_ON,   PAD_RIGHT   },
    {14,                         PAD_CTRL_TRIGGER_ON,   PAD_LEFT    },
    {PAD_BTN_START,              PAD_CTRL_TRIGGER_DOWN, PAD_START   },
    {PAD_BTN_CONFIRM_2,          PAD_CTRL_TRIGGER_DOWN, PAD_CIRCLE  },
    {PAD_BTN_CANCEL_2,           PAD_CTRL_TRIGGER_DOWN, PAD_CROSS   },
    {19,                         PAD_CTRL_TRIGGER_ON,   PAD_CIRCLE  },
    {PAD_BTN_EVENT_SKIP_2,       PAD_CTRL_TRIGGER_DOWN, PAD_CIRCLE  },
    {PAD_BTN_PAUSE,              PAD_CTRL_TRIGGER_DOWN, PAD_START   },
    {PAD_BTN_EVENT_SKIP,         PAD_CTRL_TRIGGER_DOWN, PAD_TRIANGLE},
    {PAD_BTN_QUICK_CHANGE,       PAD_CTRL_TRIGGER_DOWN, PAD_L3      },
    {24,                         PAD_CTRL_TRIGGER_DOWN, PAD_R3      },
    {PAD_BTN_ACTION_CONFIRM,     PAD_CTRL_TRIGGER_DOWN, PAD_CIRCLE  },
    {PAD_BTN_ACTION_SQUARE,      PAD_CTRL_TRIGGER_DOWN, PAD_SQUARE  },
    {PAD_BTN_ACTION_CANCEL,      PAD_CTRL_TRIGGER_DOWN, PAD_CROSS   },
    {PAD_BTN_L1_HELD_2,          PAD_CTRL_TRIGGER_ON,   PAD_L1      },
    {PAD_BTN_R1_HELD_2,          PAD_CTRL_TRIGGER_ON,   PAD_R1      },
    {55,                         PAD_CTRL_TRIGGER_DOWN, PAD_SELECT  },
    {PAD_BTN_ACTION_HELD,        PAD_CTRL_TRIGGER_ON,   PAD_CIRCLE  },
    {PAD_BTN_EDIT_TURN_DECREASE, PAD_CTRL_TRIGGER_DOWN, PAD_R2      },
    {PAD_BTN_EDIT_TURN_INCREASE, PAD_CTRL_TRIGGER_DOWN, PAD_L2      },
    {PAD_BTN_EDIT_PLACE,         PAD_CTRL_TRIGGER_DOWN, PAD_CIRCLE  },
    {PAD_BTN_EDIT_REMOVE,        PAD_CTRL_TRIGGER_DOWN, PAD_CIRCLE  },
    {PAD_BTN_EDIT_PAINT,         PAD_CTRL_TRIGGER_DOWN, PAD_CIRCLE  },
    {PAD_BTN_EDIT_PAINT_ALL,     PAD_CTRL_TRIGGER_DOWN, PAD_SQUARE  },
    {PAD_BTN_EDIT_WALL_NEXT,     PAD_CTRL_TRIGGER_DOWN, PAD_R2      },
    {PAD_BTN_EDIT_WALL_PREVIOUS, PAD_CTRL_TRIGGER_DOWN, PAD_L2      },
    {18,                         PAD_CTRL_TRIGGER_DOWN, PAD_R1      },
    {PAD_BTN_EDIT_SWITCH,        PAD_CTRL_TRIGGER_DOWN, PAD_SELECT  },
    {PAD_BTN_EDIT_MAGNET,        PAD_CTRL_TRIGGER_DOWN, PAD_SQUARE  },
    {PAD_BTN_FISH_ACTION,        PAD_CTRL_TRIGGER_DOWN, PAD_CIRCLE  },
    {PAD_BTN_FISH_REEL,          PAD_CTRL_TRIGGER_ON,   PAD_CIRCLE  },
    {PAD_BTN_FISH_REEL_FAST,     PAD_CTRL_TRIGGER_ON,   PAD_SQUARE  },
    {-1,                         -1,                    -1          },
};
/**
 * Mappings from logical analog controls to pad stick axes.
 */
static ANALOG_TABLE_ENTRY analog_table[] = {
    {PAD_ANALOG_LEFT_X,    PAD_CTRL_AXIS_LX},
    {PAD_ANALOG_LEFT_Y,    PAD_CTRL_AXIS_LY},
    {PAD_ANALOG_RIGHT_X,   PAD_CTRL_AXIS_RX},
    {PAD_ANALOG_RIGHT_Y,   PAD_CTRL_AXIS_RY},
    {PAD_ANALOG_LEFT_Y_2,  PAD_CTRL_AXIS_LY},
    {PAD_ANALOG_LEFT_X_2,  PAD_CTRL_AXIS_LX},
    {PAD_ANALOG_RIGHT_X_2, PAD_CTRL_AXIS_RX},
    {PAD_ANALOG_RIGHT_Y_2, PAD_CTRL_AXIS_RY},
    {-1,                   -1              },
};

extern CFont     Font;
extern mgCMemory MainBuffer;
/**
 * Active page of the debug menu.
 */
static int  menu_mode;
static void InitEventSelect();

/**
 * Values selected by the debug menu and game configuration tags.
 */
int SelectArg[32] = {0};

/**
 * Save data used by the current game mode.
 */
CSaveData *ActiveSaveData;
/**
 * Selected input capture or replay mode.
 */
int CaptureMode;
/**
 * Currently active main-loop mode.
 */
int LoopNo;
/**
 * Whether vertical blank advances the saved play time.
 */
int PlayTimeCountFlag;
/**
 * Save-data arena for the active extra game.
 */
CSubGameData *SubGameSaveData;
/**
 * Whether the event-selection sub-menu is open.
 */
static int event_view;
/**
 * Whether the future-map sub-menu is open.
 */
static int future_sel;
/**
 * Whether the hard-disk debug menu is open.
 */
static int    hdd_sel;
extern CScene MainScene;

/**
 * Font texture pages loaded for the current language.
 */
static mgCTexture *FontTex[1];
/**
 * Texture image data for each font page.
 */
static TM2_head *FontDataAdr[1];
/**
 * Image storage used when loading font texture pages.
 */
alignas(TM2_head) static u8 font_buff[0xD000];

CFont *GetDebugFont() {
    return &Font;
}

int GetCaptureMode() {
    return CaptureMode;
}

int GetSystemSndID() {
    return SystemSND_ID;
}

CScene *GetMainScene() {
    return &MainScene;
}

CSaveData *GetSaveData() {
    return ActiveSaveData;
}

CSubGameData *GetSubGameSaveData() {
    return SubGameSaveData;
}

void InitSaveData();

int GetVramTopAddress() {
    return mgGetTopVRAMAddress() + 0x20;
}

mgCMemory *GetMainStack() {
    return &MainBuffer;
}

void NextLoop(int loop_no, INIT_LOOP_ARG arg) {
    NextLoopNo = loop_no;
    NextInitArg = arg;
}

int GetNowLoopNo() {
    return LoopNo;
}

INIT_LOOP_ARG *GetNowInitArg() {
    return &InitArg;
}

void cat_start() {}

void cat_end() {}

void SetTextureTable(int table_size, int table_count, mgCMemory *memory) {
    mgTexManager.SetTableBuffer(table_count, table_size, memory);
    mgTexManager.Initialize(GetVramTopAddress(), -1);
}

/**
 *
 * Registers the logical controller bindings for the selected language.
 *
 */
static void InitPadTable(int language) {
    int confirm[2] = {PAD_CIRCLE, PAD_CROSS};
    int cancel[2] = {PAD_CROSS, PAD_CIRCLE};
    int language_index = {};
    int i = {};

    language_index = 0;

    if (language != LANG_JAPANESE) {
        language_index = 1;
    }

    PadCtrl.Initialize();

    for (i = 0; pad_table[i].no >= 0; i++) {
        switch (pad_table[i].no) {
            case PAD_BTN_CONFIRM:
            case PAD_BTN_CONFIRM_2:
            case PAD_BTN_EVENT_SKIP_2:
            case PAD_BTN_ACTION_CONFIRM:
            case PAD_BTN_ACTION_HELD:
            case PAD_BTN_EDIT_PLACE:
            case PAD_BTN_EDIT_REMOVE:
            case PAD_BTN_EDIT_PAINT:
            case PAD_BTN_FISH_ACTION:
            case PAD_BTN_FISH_REEL:
                pad_table[i].button = confirm[language_index];
                break;
            case PAD_BTN_CANCEL:
            case PAD_BTN_CANCEL_2:
            case PAD_BTN_ACTION_CANCEL:
                pad_table[i].button = cancel[language_index];
                break;
        }

        PadCtrl.RegisterBtn(pad_table[i].no, pad_table[i].button, pad_table[i].trigger);
    }

    for (i = 0; analog_table[i].no >= 0; i++) {
        PadCtrl.RegisterAnalog(analog_table[i].no, analog_table[i].axis);
    }
}

/**
 *
 * Advances saved play time once per video synchronization when counting is enabled.
 *
 */
static void VSyncCallBack(int unused) {
    if (PlayTimeCountFlag != 0) {
        s64        ticks = GetSaveData()->play_time;
        CSaveData *save = GetSaveData();
        save->play_time = ticks + 1;
    }
}

void PlayTimeCount(int enable) {
    PlayTimeCountFlag = enable;
}

int GetPlayTimeCountFlag() {
    return PlayTimeCountFlag;
}

void LanguageChange(int language, u_long128 *buffer) {
    LanguageCode = language;
    GameItemDataManage.LoadItemSystemMes(language);
    LoadHelpMes();
    LoadMapName(LanguageCode, read_buffer);
    LanguageEquipChange();
    LoadNPCCfg();
    LoadSystemMes();
    LoadGaijiImg();
    LoadFontTexture();
    LoadFontTblBin();
    LoadEditAnalyzeData(LanguageCode, read_buffer);
    LoadFilePictureName();
    LoadMonsterLanguage(LanguageCode);
    InfoStack.stReset();
    LoadGameInfo(&InfoStack);
    InitPauseData();
    InitPadTable(LanguageCode);
}

/**
 *
 * Prepares rendering and resource buffers for the main debug menu.
 *
 */
void MenuInit(INIT_LOOP_ARG arg) {
    mgCMemory *main_stack = {};
    u_long128 *packet_a = {};
    u_long128 *packet_b = {};

    sndSeAllStop(-1);
    sndDeletePort(SND_PORT_BGM);
    MainScene.InitBGM();
    MainScene.InitSeEnv();
    MainScene.InitSeSrc();
    menu_mode = DEBUG_MENU_TOP;
    mgInitFont();
    main_stack = GetMainStack();
    if (main_stack == nullptr) {
        throw std::length_error("debug menu arena is unavailable");
    }
    main_stack->stReset();
    const auto reserve = [main_stack](int quadwords) {
        auto *storage = main_stack->stAlloc64(quadwords);
        if (storage == nullptr) {
            throw std::length_error("debug menu arena exhausted");
        }
        return storage;
    };

    /**
     *
     * Packet buffer for the first debug-menu draw buffer.
     *
     */
    static mgCMemory buf0;

    /**
     *
     * Packet buffer for the second debug-menu draw buffer.
     *
     */
    static mgCMemory buf1;

    /**
     *
     * Data buffer for the first debug-menu draw buffer.
     *
     */
    static mgCMemory dbuf0;

    /**
     *
     * Data buffer for the second debug-menu draw buffer.
     *
     */
    static mgCMemory dbuf1;

    packet_a = reserve(0x2710);
    packet_b = reserve(0x2710);
    mgInitVif1Packet(packet_a, packet_b, 0x27100);
    buf0.stSetChildBuffer(*main_stack, reserve(0x2710), 0x2710);
    buf1.stSetChildBuffer(*main_stack, reserve(0x2710), 0x2710);
    dbuf0.stSetChildBuffer(*main_stack, reserve(0xC350), 0xC350);
    dbuf1.stSetChildBuffer(*main_stack, reserve(0xC350), 0xC350);
    MenuBuffer.stSetChildBuffer(*main_stack, reserve(0x7A120), 0x7A120);
    BindReadBuffer(std::span<u8>(reinterpret_cast<u8 *>(reserve(0x186A0)),
                                 static_cast<std::size_t>(0x186A0) * sizeof(u_long128)),
                   *main_stack);
    mgSetPacketBuffer(&buf0, &buf1);
    mgSetDataBuffer(&dbuf0, &dbuf1, 1);
    GamePad__2.SetAutoRepeat(PAD_UP | PAD_RIGHT | PAD_DOWN | PAD_LEFT, 0xF, 4);
    mgSetBackGround(0.0f, 0.0f, 0.0f, 0.0f);
    SetTextureTable(0x64, 0x14, &MenuBuffer);

    if (DebugFlag == 0) {
        InitEventSelect();
    }

    mgTexManager.DeleteBlock(1);
    mgTexManager.EnterIMGFile(GetGaijiImgPtr(), 1, nullptr, nullptr);
    ReLoadFontTexture(1);
    LoadEventViewData(ReadBufferBytes(), &MenuBuffer);
}

/**
 *
 * Runs the debug mode selection menu and its configuration screens.
 *
 */
static int MenuLoop() {
    /**
     *
     * Rows displayed by the main debug menu.
     *
     */
    static char *menu[] = {
        "Start Scenario     ", "Map                ", "Dungeon            ", "Title Screen       ",
        "Character Viewer   ", "Texture Viewer     ", "Map Viewer         ", "Sound Player       ",
        "Movie Player       ", "Language           ", "Grant Item Set     ", "Edit Save Data     ",
        "Load Game Preset   ", "Convert Save Data  ", ""};

    mgCTextureManager *textures = &mgTexManager;
    int                map_result = {};

    textures->ReloadTexture(1, (sceVif1Packet *) nullptr);

    if (DebugFlag == 0) {
        menu_mode = DEBUG_MENU_EVENT_SELECT;
    }

    if (menu_mode == DEBUG_MENU_MAP_SELECT) {
        map_result = MapSelectLoop();

        if (map_result == MAP_SELECT_DECIDE) {
            INIT_LOOP_ARG arg;

            arg.map_no = -1;
            arg.event_no = DefStartEventNo;
            NextLoop(LOOP_EDIT, arg);
            return true;
        }

        if (map_result == MAP_SELECT_CANCEL) {
            menu_mode = DEBUG_MENU_TOP;
            return false;
        }

        return false;
    }

    if (menu_mode == DEBUG_MENU_EVENT_SELECT) {
        textures->ReloadTexture(1, (sceVif1Packet *) nullptr);
        return EventSelect() != 0;
    }

    if (menu_mode == DEBUG_MENU_SAVE_DATA_EDIT) {
        if (SaveDataEditLoop()) {
            menu_mode = DEBUG_MENU_TOP;
        }

        return false;
    }

    char *language[] = {
        "Japanese", "English", "French", "German",
        "Italian", "Spanish", "Chinese", "Korean"};
    char       *item_set[] = {"Presentation", "Starting Gear", "Debug Gear", "Weapons Only"};
    int         item_set_no[] = {0, 1, 2, 6};
    std::string text;
    std::string config_name;
    int         row = 0;
    static int  select = 0;
    char       *cursor[] = {" ", ">"};
    int        *menu_arguments = SelectArg;

    if (GamePad__2.Down(PAD_DOWN)) {
        select++;
    }

    if (GamePad__2.Down(PAD_UP)) {
        select--;
    }

    if (select < 0) {
        select = DEBUG_ROW_CONVERT_SAVE;
    }

    if (select >= DEBUG_ROW_NUM) {
        select = 0;
    }

    if (GamePad__2.Down(PAD_RIGHT)) {
        menu_arguments[select]++;
    }

    if (GamePad__2.Down(PAD_LEFT)) {
        menu_arguments[select]--;
    }

    if (GamePad__2.Down(PAD_R1)) {
        menu_arguments[select] += 10;
    }

    if (GamePad__2.Down(PAD_L1)) {
        menu_arguments[select] -= 10;
    }

    int step = 100;

    if (select == LOOP_EDIT) {
        step = 100;
    }

    if (GamePad__2.Down(PAD_R2)) {
        menu_arguments[select] += step;
    }

    if (GamePad__2.Down(PAD_L2)) {
        menu_arguments[select] -= step;
    }

    if (menu_arguments[select] < -1) {
        menu_arguments[select] = -1;
    }

    if (select == DEBUG_ROW_LANGUAGE) {
        if (menu_arguments[select] > LANG_SPANISH) {
            menu_arguments[select] = LANG_SPANISH;
        }

        if (menu_arguments[select] < 0) {
            menu_arguments[select] = 0;
        }
    }

    menu_arguments[DEBUG_ROW_ITEM_SET] = std::clamp(menu_arguments[DEBUG_ROW_ITEM_SET], 0, 3);

    text = "\nDark Chronicle Ver0.334\n";

    switch (CaptureMode) {
        case CAPTURE_RECORD:
            text += "Record Input\n";
            break;
        case CAPTURE_PLAY:
            text += "Replay Input\n";
            break;
        case CAPTURE_PLAY_SCREEN:
            text += "Replay Input and Capture Screen\n";
            break;
        default:
            text += '\n';
            break;
    }

    if (GamePad__2.Down(PAD_SELECT)) {
        CaptureMode++;
    }

    if (CaptureMode > CAPTURE_PLAY_SCREEN) {
        CaptureMode = CAPTURE_OFF;
    }

    while (menu[row][0] != '\0') {
        if (row == DEBUG_ROW_ITEM_SET) {
            text += std::format("{}{}{}\n", cursor[row == select], menu[row], item_set[menu_arguments[row]]);
        } else if (row == DEBUG_ROW_LANGUAGE) {
            text += std::format("{}{}{} (now {})\n", cursor[row == select], menu[row], language[menu_arguments[row]], language[std::clamp(LanguageCode, 0, 7)]);
        } else if (row <= 0) {
            text += std::format("{}{}\n", cursor[row == select], menu[row]);
        } else {
            text += std::format("{}{}{}\n", cursor[row == select], menu[row], menu_arguments[row]);
        }

        if (++row >= DEBUG_ROW_NUM) {
            break;
        }
    }

    Font.DrawDirect(text.data(), 10, 10);

    if (GamePad__2.Down(PAD_CIRCLE)) {
        if (select == DEBUG_ROW_EVENT_SELECT) {
            InitEventSelect();
            return false;
        } else if (select == DEBUG_ROW_LANGUAGE) {
            LanguageChange(menu_arguments[select], read_buffer);
            return false;
        } else if (select == DEBUG_ROW_ITEM_SET) {
            CUserDataManager *user = &GetSaveData()->user_data;
            DebugGetItem(user, item_set_no[menu_arguments[select]]);
            return false;
        } else if (select == DEBUG_ROW_SAVE_DATA) {
            InitSaveDataEdit(&MenuBuffer);
            menu_mode = DEBUG_MENU_SAVE_DATA_EDIT;
            return false;
        } else if (select == DEBUG_ROW_LOAD_CFG) {
            config_name = std::format("dbg/game{}.cfg.json", menu_arguments[select]);
            InitSaveData();
            LoadGameConfig(config_name.data());
            return false;
        } else {
            if (menu_arguments[select] < 0 && select == LOOP_EDIT) {
                InitMapSelect(&MenuBuffer);
                menu_mode = DEBUG_MENU_MAP_SELECT;
                return false;
            }

            if (select == DEBUG_ROW_CONVERT_SAVE) {
                INIT_LOOP_ARG arg;

                NextLoop(LOOP_SV_CONV_VIEW, arg);
            } else {
                INIT_LOOP_ARG arg;

                arg.map_no = menu_arguments[select];
                arg.event_no = DefStartEventNo;
                NextLoop(select, arg);
            }

            return true;
        }
    }

    return false;
}

/**
 *
 * Releases debug-menu input repeat and font state.
 *
 */
void MenuExit() {
    GamePad__2.AutoRepeatOff();
    mgCloseFont();
}

/**
 *
 * Opens the debug event selection screen with none of its sub-screens open.
 *
 */
void InitEventSelect() {
    event_view = false;
    future_sel = false;
    menu_mode = DEBUG_MENU_EVENT_SELECT;
    hdd_sel = false;
}

/**
 *
 * Runs the debug chapter, event, map and extra-mode selection screen.
 *
 */
static int EventSelect() {
    /**
     *
     * Persistent row values selected by the chapter and event debug menu.
     *
     */
    static int menu_sel[DEBUG_EVENT_ROW_NUM] = {0};

    /**
     *
     * Rows displayed by the chapter and event debug menu.
     *
     */
    static char *menu[DEBUG_EVENT_ROW_NUM + 1] = {
        "Start from the Beginning",
        "Chapter Start           ",
        "Chapter Start (Debug)   ",
        "Minigame                ",
        "Palm Brinks             ",
        "Event Viewer            ",
        "Boss Battles            ",
        "Future Maps             ",
        "Georama Map             ",
        "Hard Drive              ",
        "Extras                  ",
        ""};

    int result = {};

    if (event_view != 0) {
        result = EventViewLoop();

        if (result == EVENT_VIEW_CONTINUE) {
            return false;
        } else if (result == EVENT_VIEW_START) {
            return true;
        } else if (result == EVENT_VIEW_CANCEL) {
            event_view = false;
        }

        return false;
    }

    if (future_sel != 0) {
        result = FutureMapSelect();

        if (result == FUTURE_MAP_SELECT_CONTINUE) {
            return false;
        } else if (result == FUTURE_MAP_SELECT_CHOSEN) {
            return true;
        } else if (result == FUTURE_MAP_SELECT_CLOSED) {
            future_sel = false;
        }

        return false;
    }

    if (hdd_sel != 0) {
        result = HDDMenuLoop();

        if (result == 0) {
            return false;
        } else if (result > 0) {
            return true;
        } else {
            return false;
        }
    }

    std::string display;
    char       *subgame_name[DEBUG_SUB_GAME_NUM] = {"Spheda", "Finny Frenzy", "Fishing"};
    int         row = 0;
    char       *map_name = {};
    static int  select = 0;
    int         loop_no = {};
    int         monica = {};
    char       *cursor[2] = {"  ", ">>"};

    if (GamePad__2.Down(PAD_DOWN)) {
        select++;
    }

    if (GamePad__2.Down(PAD_UP)) {
        select--;
    }

    if (select < 0) {
        select = DEBUG_EVENT_ROW_EXTRA;
    }

    if (select >= DEBUG_EVENT_ROW_NUM) {
        select = 0;
    }

    if (GamePad__2.Down(PAD_RIGHT)) {
        menu_sel[select]++;
    }

    if (GamePad__2.Down(PAD_LEFT)) {
        menu_sel[select]--;
    }

    switch (select) {
        case DEBUG_EVENT_ROW_CHAPTER:
        case DEBUG_EVENT_ROW_CHAPTER_DEBUG:
            if (menu_sel[select] < 0) {
                menu_sel[select] = 0;
            }

            if (menu_sel[select] > 6) {
                menu_sel[select] = 6;
            }

            break;
        case DEBUG_EVENT_ROW_SUB_GAME:
            if (menu_sel[select] < 0) {
                menu_sel[select] = 0;
            }

            if (menu_sel[select] > DEBUG_SUB_GAME_FISHING) {
                menu_sel[select] = DEBUG_SUB_GAME_FISHING;
            }

            break;
        case DEBUG_EVENT_ROW_DIORAMA_MAP:
            if (menu_sel[select] < 0) {
                menu_sel[select] = 0;
            }

            if (menu_sel[select] > 4) {
                menu_sel[select] = 4;
            }

            break;
        case DEBUG_EVENT_ROW_EXTRA:
            if (menu_sel[select] < 0) {
                menu_sel[select] = 0;
            }

            if (menu_sel[select] > 1) {
                menu_sel[select] = 1;
            }

            break;
    }

    display = "\nDark Chronicle - Scenario Select\nBuild 2003/07/29 Ver0.334\n";

    for (; menu[row][0] != '\0'; row++) {
        display += std::format("{}{}", cursor[row == select], menu[row]);

        switch (row) {
            case DEBUG_EVENT_ROW_CHAPTER:
            case DEBUG_EVENT_ROW_CHAPTER_DEBUG:
                display += std::format("Chapter {}", menu_sel[row] + 1);
                break;
            case DEBUG_EVENT_ROW_SUB_GAME:
            case DEBUG_EVENT_ROW_EXTRA:
                display += subgame_name[menu_sel[row]];
                break;
            case DEBUG_EVENT_ROW_DIORAMA_MAP:
                if (GetMapName(menu_sel[row], &map_name)) {
                    display += map_name != nullptr ? map_name : "";
                }

                break;
        }

        display += '\n';
    }

    display += '\n';

    switch (select) {
        case DEBUG_EVENT_ROW_CHAPTER_DEBUG:
        case DEBUG_EVENT_ROW_CHAPTER:
            display += "Left/Right: choose a chapter\n";
            break;
        case DEBUG_EVENT_ROW_SUB_GAME:
            display += "Left/Right: choose a minigame\n";
            break;
    }

    Font.DrawDirect(display.data(), 10, 10);

    if (GamePad__2.Down(PAD_CROSS)) {
        menu_mode = DEBUG_MENU_TOP;
        return false;
    }

    if (GamePad__2.Down(PAD_CIRCLE)) {
        INIT_LOOP_ARG arg;
        std::string   config_name;

        loop_no = LOOP_EDIT;
        monica = false;

        switch (select) {
            case DEBUG_EVENT_ROW_BEGINNING:
                arg.map_no = 0;
                loop_no = LOOP_TITLE;
                config_name.clear();
                break;
            case DEBUG_EVENT_ROW_CHAPTER:
            case DEBUG_EVENT_ROW_CHAPTER_DEBUG: {
                switch (menu_sel[select]) {
                    case 0:
                        arg.floor_no = 1;
                        loop_no = LOOP_DUNGEON;
                        arg.map_no = 0;
                        break;
                    case 1:
                        arg.map_no = 15;
                        arg.event_no = 502;
                        break;
                    case 2:
                        arg.map_no = 54;
                        arg.event_no = 502;
                        break;
                    case 3:
                        arg.map_no = 83;
                        arg.event_no = 100;
                        break;
                    case 4:
                        arg.map_no = 87;
                        arg.event_no = 100;
                        break;
                    case 5:
                        arg.map_no = 110;
                        arg.event_no = 100;
                        break;
                    case 6:
                        arg.map_no = 109;
                        arg.event_no = 502;
                        break;
                }

                if (menu_sel[select] >= 2) {
                    monica = true;
                }

                if (select == DEBUG_EVENT_ROW_CHAPTER) {
                    config_name = std::format("cap{}.cfg.json", menu_sel[select] + 1);
                } else {
                    config_name = std::format("db_cap{}.cfg.json", menu_sel[select] + 1);
                }

                break;
            }
            case DEBUG_EVENT_ROW_SUB_GAME: {
                int subgame = menu_sel[select];

                switch (subgame) {
                    case DEBUG_SUB_GAME_SPHEDA:
                        arg.floor_no = 1;
                        arg.event_no = 4000;
                        arg.map_no = 2;
                        loop_no = LOOP_DUNGEON;
                        break;
                    case DEBUG_SUB_GAME_GYORACE:
                        arg.map_no = 95;
                        break;
                    case DEBUG_SUB_GAME_FISHING:
                        arg.map_no = 65;
                        break;
                }

                config_name = std::format("sg{}.cfg.json", subgame);
                break;
            }
            case DEBUG_EVENT_ROW_PALM_BRINKS:
                config_name = "pb.cfg.json";
                arg.map_no = 10;
                break;
            case DEBUG_EVENT_ROW_BOSS_BATTLE:
                BossBattleSelFlag = true;
            case DEBUG_EVENT_ROW_EVENT:
                event_view = true;
                return false;
            case DEBUG_EVENT_ROW_FUTURE_MAP:
                future_sel = true;
                return false;
            case DEBUG_EVENT_ROW_DIORAMA_MAP:
                arg.map_no = menu_sel[select];
                config_name = "geo.cfg.json";
                break;
            case DEBUG_EVENT_ROW_HDD:
                hdd_sel = true;
                InitHDDMenu(MenuBuffer.stack + MenuBuffer.stack_used);
                return false;
            case DEBUG_EVENT_ROW_EXTRA:
                InitSaveData();
                InitOmakeEnv(menu_sel[select], &arg, &loop_no);
                NextLoop(loop_no, arg);
                return true;
        }

        std::string config_path = "dbg/" + config_name;
        InitSaveData();
        LoadGameConfig(config_path.data());

        if (monica != 0) {
            GetSaveData()->user_data.JoinPartyMember(USER_CHARA_MONICA);
            GetSaveData()->user_data.EnableCharaChange(USER_CHARA_MONICA);
        }

        NextLoop(loop_no, arg);
        return true;
    }

    return false;
}

mgCTexture *GetFontTexture(int page) {
    if (page < 0 || page > 0) {
        return nullptr;
    }

    return FontTex[page];
}

void LoadFontTexture() {
    int page = {};
    FontTex[0] = nullptr;
    FontDataAdr[0] = nullptr;

    page = 0;

    do {
        std::string file_name;
        if (LanguageCode == LANG_JAPANESE) {
            file_name = std::format("FontTex_{}.json", page);
        } else if (LanguageCode == LANG_ENGLISH) {
            if (page == 0) {
                file_name = "FontTex_1_0.json";
            }
        } else if (page == 0) {
            file_name = "FontTex_2_0.json";
        }

        std::string path = "textures/meswin/" + file_name;
        int         size = 0;
        if (LoadFile2(path.data(), std::span<u8>{}, &size, LOAD_FILE_SIZE) != 0 &&
            size >= 0 && static_cast<std::size_t>(size) <= sizeof(font_buff)) {
            const auto      sector = static_cast<std::size_t>(DATAREAD_SECTOR_SIZE);
            const auto      capacity = std::max(sector, (static_cast<std::size_t>(size) + sector - 1) / sector * sector);
            std::vector<u8> buffer(capacity);
            if (LoadFile2(path.data(), std::span<u8>(buffer), &size, LOAD_FILE_READ) != 0 &&
                size >= 0 && static_cast<std::size_t>(size) <= sizeof(font_buff)) {
                FontDataAdr[page] = reinterpret_cast<TM2_head *>(font_buff);
                dc2::memory::CopyTrackedBytes(FontDataAdr[page], buffer.data(), static_cast<std::size_t>(size));
            }
        }

        page += 1;
    } while (page <= 0);
}

void ReLoadFontTexture(int texture_no) {
    int page = {};

    for (page = 0; page <= 0; page++) {
        if (FontDataAdr[page] != nullptr) {
            std::string file_name;
            if (LanguageCode == LANG_JAPANESE) {
                file_name = std::format("FontTex_{}.json", page);
            } else if (LanguageCode == LANG_ENGLISH) {
                if (page == 0) {
                    file_name = "FontTex_1_0.json";
                }
            } else if (page == 0) {
                file_name = "FontTex_2_0.json";
            }

            if (&mgTexManager == nullptr) {
                return;
            }

            FontTex[page] = mgTexManager.EnterTexture(texture_no, file_name.data(), FontDataAdr[page], 0, 0);
        }
    }
}

void demQuit() {}

void demoQuitTimeOut() {}

void demoAttractInterrupted() {}

void demoAttractComplete() {}

void FadeOutForE3() {}

int TimeLimitCheck() { return 0; }

void InitPauseMenu(int texture_block) {
    PauseMes.Init();
    PauseMes.Preset(MES_PRESET_SMALL_FUKIDASHI);
    PauseMes.texture_block = texture_block;
    PauseMes.SetWindowMode(MES_WIN_YESNO);
    BlackFade = 0.0f;
    PauseSel = PAUSE_CHOICE_CONTINUE;
    BlackFade2 = 0.0f;
    PauseMenuMode = PAUSE_MENU_OPEN;
    exit_start = false;
}

int PauseMenu() {
    int result = {};
    int previous_select = {};
    int selected = {};

    result = PAUSE_MENU_STAY;

    switch (PauseMenuMode) {
        case PAUSE_MENU_OPEN:
            PauseMenuMode = PAUSE_MENU_SELECT;
            break;
        case PAUSE_MENU_SELECT:
            previous_select = PauseSel;

            if (PadCtrl.Btn(PAD_BTN_RIGHT)) {
                PauseSel = PAUSE_CHOICE_CONTINUE;
            }

            if (PadCtrl.Btn(PAD_BTN_LEFT)) {
                PauseSel = PAUSE_CHOICE_QUIT;
            }

            if (PadCtrl.Analog(PAD_ANALOG_LEFT_X) > 0.8f) {
                PauseSel = PAUSE_CHOICE_CONTINUE;
            }

            if (PadCtrl.Analog(PAD_ANALOG_LEFT_X) < -0.8f) {
                PauseSel = PAUSE_CHOICE_QUIT;
            }

            selected = PauseSel;

            if (PauseMes.select < 0) {
                PauseMes.cursor_time = 0;
            }

            PauseMes.select = selected;

            if (previous_select != PauseSel) {
                sndSePlay(GetSystemSndID(), SYSTEM_SE_CURSOR, 0);
            }

            if (PadCtrl.Btn(PAD_BTN_CONFIRM)) {
                if (PauseSel == PAUSE_CHOICE_QUIT) {
                    BlackFade = 0.0f;
                    PauseMenuMode = PAUSE_MENU_FADE_OUT;
                    sndSePlay(GetSystemSndID(), SYSTEM_SE_DECIDE, 0);
                } else {
                    result = PAUSE_MENU_RESUME;
                }
            }

            if (GamePad__2.Down(PAD_START)) {
                result = PAUSE_MENU_RESUME;
            }

            break;
        case PAUSE_MENU_FADE_OUT:
            BlackFade += 0.03f;

            if (BlackFade >= 1.0f) {
                BlackFade = 1.0f;
                PauseMenuMode = PAUSE_MENU_END;
            }

            break;
        case PAUSE_MENU_END:
            result = PAUSE_MENU_QUIT;
            break;
    }

    mgCDrawPrim prim;

    prim.Initialize(nullptr, nullptr);
    prim.DepthTestEnable(false);
    prim.AlphaBlendEnable(true);
    prim.ZMask(MG_Z_MASK_WRITE);
    prim.TextureMapEnable(false);
    prim.Begin(MG_PRIM_SPRITE);
    prim.Color(0, 0, 0, 0x40);
    prim.Vertex(0, 0, 0);
    prim.Vertex(mgScreenWidth, mgScreenHeight, 0);
    prim.End();
    PauseMes.fukidashi_pos = 5;
    PauseMes.Step();
    PauseMes.DrawMesWin();
    return result;
}

void LoadGameConfig(char *path);

CUserDataManager::CUserDataManager() {}

CEditData::CEditData() {
    Initialize();
}

int MainThreadPriority = 1;

u_long128 *read_buffer;

namespace {
/** Current read buffer's logical owner and exact backing allocation. */
dc2::memory::ArenaBuffer active_read_buffer;
} // namespace

void BindReadBuffer(std::span<u8> storage, mgCMemory &owner, mgCMemory *backing) {
    if (!storage.empty() && reinterpret_cast<std::uintptr_t>(storage.data()) % alignof(u_long128) != 0) {
        storage = {};
    }
    active_read_buffer = dc2::memory::ArenaBuffer::Bind(owner, storage, backing);
    read_buffer = reinterpret_cast<u_long128 *>(active_read_buffer.Bytes().data());
}

std::span<u8> ReadBufferBytes() {
    const auto storage = active_read_buffer.Bytes();
    return reinterpret_cast<u8 *>(read_buffer) == storage.data() ? storage : std::span<u8>{};
}

dc2::memory::ArenaBuffer ReadBufferLease() {
    return ReadBufferBytes().empty() ? dc2::memory::ArenaBuffer{} : active_read_buffer;
}

u32    SystemSND_ID;
int    DebugFlag;
int    DefStartEventNo;
int    LanguageCode;
int    OmakeFlag;
int    MasterDebugCode;
CSound CSnd;

CGamePad    GamePad__2;
CPadControl PadCtrl;
DEBUG_INFO  DebugInfo;
/**
 * Font used by debug screens.
 */
CFont Font;
/**
 * Initialization arguments for the current game mode.
 */
INIT_LOOP_ARG InitArg;
/**
 * Initialization arguments for the next game mode.
 */
INIT_LOOP_ARG NextInitArg;
/**
 * Initialization arguments for the previous game mode.
 */
INIT_LOOP_ARG PrevInitArg;
/**
 * Main allocator over the game resource arena.
 */
mgCMemory MainBuffer;
/**
 * Scene used by the main game modes.
 */
CScene MainScene;
/**
 * Allocator for system sound-effect resources.
 */
mgCMemory SystemSeStack;
/**
 * Allocator for configuration and villager records.
 */
mgCMemory InfoStack;
/**
 * Main save-data object owned by the game loop.
 */
CSaveData SaveData;
/**
 * Allocator for the debug menu resources.
 */
mgCMemory MenuBuffer;
/**
 * Message window used by the pause menu.
 */
ClsMes PauseMes;

#include "common.h"

#include <libgraph.h>

#include <algorithm>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <print>
#include <utility>

#include "arena_root.hpp"
#include "crash/crash.hpp"
#include "dataread.hpp"
#include "debug_mode.hpp"
#include "dng_main.hpp"
#include "editdata.hpp"
#include "editloop.hpp"
#include "font.hpp"
#include "gaiji.hpp"
#include "gamedata.hpp"
#include "gamepad.hpp"
#include "helpmes.hpp"
#include "inventmn.hpp"
#include "item_icon3d.hpp"
#include "log/log.hpp"
#include "main.hpp"
#include "mainloop.hpp"
#include "mainloop3.hpp"
#include "mapjump.hpp"
#include "mapselect.hpp"
#include "mg_drawprim.hpp"
#include "mg_memory.hpp"
#include "mglib.hpp"
#include "monster.hpp"
#include "nowload.hpp"
#include "npccfg.hpp"
#include "object/character/quick_change_presentation.hpp"
#include "object/menu/loading_screen.hpp"
#include "object/dun/chest_selection.hpp"
#include "object/world/town_control.hpp"
#include "padcontrol.hpp"
#include "platform/arena.hpp"
#include "platform/arena_usage.hpp"
#include "memory/scene_memory.hpp"
#include "platform/config.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/first_floor_trial.hpp"
#include "platform/input.hpp"
#include "platform/paths.hpp"
#include "play_time.hpp"
#include "quick_loadout.hpp"
#include "render/renderer.hpp"
#include "save_slots.hpp"
#include "campaign_save.hpp"
#include "object/dun/floor_snapshot.hpp"
#include "object/world/world_session.hpp"
#include "input/travel_heading.hpp"
#include "platform/gameplay_events.hpp"
#include "present.hpp"
#include "sound.hpp"
#include "platform/discord_presence.hpp"
#include "platform/legacy_encoding.hpp"
#include "savedata.hpp"
#include "scene.hpp"
#include "scenesnd.hpp"
#include "snd_mngr.hpp"
#include "subgame.hpp"
#include "sysmes.hpp"
#include "test_hooks.hpp"
#include "userdata.hpp"
#include "vlgr_info.hpp"

int PortVSyncCallBack(int unused) asm("MainLoop_VSyncCallBack");

bool PortAutosave = false;
bool PortFirstFloorHalfStep = false;

namespace {

dc2::world::Arrivals &Arrivals() {
    return dc2::world::Session().arrivals;
}

void UpdatePresence(int loop) {
    if (!discord_presence::Due()) return;
    auto *save = GetSaveData();
    if (!save || (loop != LOOP_EDIT && loop != LOOP_DUNGEON)) {
        discord_presence::Update(loop == LOOP_TITLE ? "Title screen" : "In the menus", "Dark Chronicle");
        return;
    }
    const int actor = save->user_data.active_chr_no;
    std::string state = actor == USER_CHARA_MONICA ? "Playing as Monica" :
                        actor == USER_CHARA_ROBO ? "Piloting the Ridepod" : "Playing as Max";
    static_assert(USER_CHARA_MAX == 0 && USER_CHARA_MONICA == 1 && USER_CHARA_ROBO == 2);
    std::string location;
    std::string details = "Exploring town";
    if (loop == LOOP_DUNGEON) {
        const auto &d = save->save_dungeon;
        const int id = d.stage_id;
        location = discord_presence::DungeonArt(id);
        details = discord_presence::Dungeon(id, id >= 0 && id < SAVE_DUNGEON_NUM ? d.floor_id[id] : 0,
                                            dc2::floor::BackFloor());
    } else if (auto *scene = GetMainScene()) {
        // Match the pause menu's submap selection, including Palm Brinks interiors.
        int map = scene->GetNowMapNo();
        if (map == 10 && scene->now_sub_map_no >= 0) map = scene->now_sub_map_no;
        location = discord_presence::MapArt(map, GetMapAreaNo(map));
        if (auto *title = GetMapTitle(map); title && *title) {
            auto name = legacy_encoding::ReadableText(title);
            if (name && name->size() >= 2 && name->size() <= 128) details = *name;
        }
        if (IsEditMode()) state = "Building in Georama";
    }
    if (SubGameRunning()) {
        if (GetSubGameNo() == SUBGAME_FISHING) state = "Fishing";
        if (GetSubGameNo() == SUBGAME_GYORACE) state = "Finny Frenzy";
    }
    discord_presence::Update(details, state, location, actor);
}

bool AutosaveEnabled() {
    return !dc2::dev::running && PortAutosave && ConfigGet().autosave && PortCaptureMode == CAPTURE_OFF;
}

void ExitTrackedFloor() {
    const auto previous = Arrivals().Leave();
    if (!previous) return;
    const auto [stage, floor] = *previous;
    dc2::events::Publish({.kind = dc2::events::Kind::FloorExit, .stage = stage, .floor = floor});
}

bool WriteAutosave(int program_loop_no, AutosaveSpawn *spawn = nullptr) {
    const bool success = SaveSlotWriteAutosave(program_loop_no, spawn);
    desktop_ui::AutosaveCompleted(success);
    dc2::events::Publish({.kind = success ? dc2::events::Kind::AutosaveSucceeded : dc2::events::Kind::AutosaveFailed});
    if (!success) {
        CT_LOG_ERROR(Save, "autosave: could not write {}", PathsDisplay(SaveSlotAutosavePath()));
    }
    return success;
}

/**
 * Writes or discards the floor-entry save on the floor's first controllable frame.
 */
void AutosaveFloor() {
    if (dc2::floor::InTrial() || dc2::floor::BackFloor()) return;
    auto *save = GetSaveData();
    if (!save || !PortDungeonFieldControl() || save->save_dungeon.stage_id < 0 || save->save_dungeon.stage_id >= SAVE_DUNGEON_NUM) {
        return;
    }
    const auto &dungeon = save->save_dungeon;
    const auto  floor = std::pair{dungeon.stage_id, static_cast<int>(dungeon.floor_id[dungeon.stage_id])};
    auto &visit = Arrivals();
    if (floor != visit.floor) {
        ExitTrackedFloor();
        visit.Begin(floor, AutosaveEnabled() && (SaveSlotHasFloorEntry() || dc2::floor::Tracking()));
        dc2::events::Publish({.kind = dc2::events::Kind::FloorEnter, .companion = save->user_data.NowPartyCharaID(),
                              .stage = floor.first, .floor = floor.second});
        if (!visit.Pending()) SaveSlotForgetFloorEntry();
    }
    if (!visit.Pending()) return;
    if (!AutosaveEnabled()) {
        visit.Saved();
        SaveSlotForgetFloorEntry();
        return;
    }
    if (!visit.Due()) return;
    if (!WriteAutosave(LOOP_DUNGEON)) {
        // Keep the original entry document through transient write failures.
        visit.Retry();
        return;
    }
    visit.Saved();
    SaveSlotForgetFloorEntry();
}

// Save on the first controllable exterior frame of each town map.
void AutosaveTown() {
    if (!GetSaveData() || !PortTownFieldControl() || InInterior()) {
        return;
    }
    CScene      *scene = GetMainScene();
    CCharacter2 *chara = scene->GetCharacter(scene->player_chara);
    mgCCamera   *camera = scene->GetCamera(scene->active_camera);
    const int    map = scene->GetNowMapNo();
    if (!chara || !camera || map < 0) {
        return;
    }
    if (auto spawn = SaveSlotTakePendingSpawn(GetSaveData()->map_no)) {
        chara->SetPosition(spawn->position);
        chara->SetRotation(spawn->rotation);
        chara->ResetDAPosition();
        chara->Step();
        chara->StepDA(10);
        camera->SetPos(spawn->camera_pos);
        camera->SetRef(spawn->camera_ref);
        Arrivals().town = map;
        return;
    }
    if (AutosaveEnabled() && map != Arrivals().town) {
        Arrivals().town = map;
        AutosaveSpawn spawn;
        spawn.map_no = GetSaveData()->map_no;
        chara->GetPosition(spawn.position);
        chara->GetRotation(spawn.rotation);
        camera->GetPos(spawn.camera_pos);
        camera->GetRef(spawn.camera_ref);
        WriteAutosave(LOOP_EDIT, &spawn);
    }
}

// Names the mode being entered and its entry arguments in a crash report.
void RecordCrashContext(int mode, const INIT_LOOP_ARG &arg) {
    static constexpr std::string_view kModeNames[LOOP_MODE_NUM] = {
        "menu",
        "edit",
        "dungeon",
        "title",
        "chara viewer",
        "texture viewer",
        "map viewer",
        "sound viewer",
        "movie viewer",
        "save conversion",
    };
    CT_LOG_DEBUG(Main, "mainloop: mode {} (map {}, floor {}, event {})", kModeNames[mode], arg.map_no, arg.floor_no,
                 arg.event_no);
    CrashContextSet(CrashKey::Loop, kModeNames[mode]);
    CrashContextSetInt(CrashKey::Map, arg.map_no);
    CrashContextSetInt(CrashKey::Floor, arg.floor_no);
    CrashContextSetInt(CrashKey::Event, arg.event_no);
}

} // namespace

bool PortDungeonFieldControl() {
    const auto *scene = GetMainScene();
    return DngStatus.mode == DNG_STATUS_FIELD && scene && !scene->event_run && !GamePad__2.key_lock && BattleAreaScene &&
           !(BattleAreaScene->pause_flag & (DNG_PAUSE_PLAYER_STEP | DNG_PAUSE_FIELD_STEP));
}

bool PortTownFieldControl() {
    const CScene *scene = GetMainScene();
    return scene && !IsEditMode() && PortTownLoopMode == EDIT_LOOP_WALK && PortTownControlMode == EDIT_CONTROL_PLAYER &&
           !PortTownLockChara && !PortTownPause && !scene->event_run && !GamePad__2.key_lock && !SubGameRunning();
}

void PortAutosaveResetArrival() {
    ExitTrackedFloor();
    SaveSlotForgetFloorEntry();
}

void PortAutosaveStep(int program_loop_no) {
    if (program_loop_no == LOOP_DUNGEON) {
        AutosaveFloor();
    } else if (program_loop_no == LOOP_EDIT) {
        AutosaveTown();
    }
}

extern u_long128 main_buffer[0x1A0000];
extern CScene    MainScene;
extern CFont     Font;

namespace {
constexpr int kSubGameQuads = std::max(5000, static_cast<int>((sizeof(CSubGameData) + 15) / 16));
} // namespace

int PortPlayTimeVSyncCallback(int /*unused*/) {
    if (PortPlayTimeCountFlag != 0) {
        GetSaveData()->play_time += PlayTimeTick(true);
    }
    return 0;
}

void InitSaveData() {
    campaign::ResetProgress();
    GetSaveData()->Initialize();
    auto *battle = GetBattleCharaInfo();
    std::memset(battle->status_fraction, 0, sizeof(battle->status_fraction));
    std::memset(battle->monster_power_fraction, 0, sizeof(battle->monster_power_fraction));
    battle->poison_count = 0.0f;
    battle->regen_count = 0.0f;
    SaveSlotSetPendingSpawn(std::nullopt);
    PlayTimeReset();
}

void PortDrawFrameBorder() {
    const gfx::UiAnchorScope viewport({.layer = gfx::UiLayer::Backdrop});
    const auto  edge = mgPortVisibleExtent();
    mgCDrawPrim frame_border;
    frame_border.Initialize(nullptr, nullptr);
    frame_border.DepthTestEnable(false);
    frame_border.AlphaTestEnable(false);
    frame_border.AlphaBlendEnable(false);
    frame_border.TextureMapEnable(false);
    frame_border.ZMask(MG_Z_MASK_MASKED);
    frame_border.Begin(MG_PRIM_LINE_STRIP);
    frame_border.Color(0, 0, 0, 0x80);
    frame_border.Vertex(edge.left, edge.top, 0.0f);
    frame_border.Vertex(edge.right - 1, edge.top, 0.0f);
    frame_border.Vertex(edge.right - 1, edge.bottom - 1, 0.0f);
    frame_border.Vertex(edge.left, edge.bottom - 1, 0.0f);
    frame_border.Vertex(edge.left, edge.top, 0.0f);
    frame_border.End();
}

namespace {
// Only the cold baseline driver creates the marker. Never generate fixtures
// from the launcher's load path or overwrite an existing catalog.
struct ColdBaseline {
    using Clock = std::chrono::steady_clock;
    Clock::time_point start = Clock::now();
    Clock::time_point previous{};
    PresentStats initial{};
    std::vector<long long> frames;
    bool done = false;

    void Step(int loop) {
        if (done) return;
        const bool dungeon = loop == LOOP_DUNGEON;
        if (!(dungeon ? PortDungeonFieldControl() : loop == LOOP_EDIT && PortTownFieldControl())) {
            frames.clear();
            previous = {};
            return;
        }
        const auto now = Clock::now();
        if (previous == Clock::time_point{}) initial = PresentGetStats();
        if (previous != Clock::time_point{})
            frames.push_back(std::chrono::duration_cast<std::chrono::microseconds>(now - previous).count());
        previous = now;
        if (frames.size() < 30) return;
        done = true;
        std::sort(frames.begin(), frames.end());
        auto &save = *GetSaveData();
        auto &user = save.user_data;
        if (replay_timing::Scenario() == "cold-create") {
            SaveSlots = SaveSlotScan(true);
            if (SaveSlots.read_failed || !SaveSlots.saves.empty()) {
                std::fprintf(stderr, "cold-fixture error=%s\n",
                             SaveSlots.read_failed ? "catalog-read-failed" : "catalog-not-empty");
                return;
            }
            user.money = dungeon ? 1234 : 5678;
            user.GetItem(ITEM_ID_GUN_REPAIR, dungeon ? 2 : 4);
            int row = 0;
            if (!campaign::Save(row, true, loop)) {
                std::fprintf(stderr, "cold-fixture error=save-failed\n");
                return;
            }
        }
        const auto &max = *user.GetCharaDataPtr(USER_CHARA_MAX);
        std::fprintf(stderr, "cold-play loop=%d map=%d floor=%d character=%d melee=%d ranged=%d repairs=%d "
                     "money=%d frame=%d loop_ms=%lld median_us=%lld p95_us=%lld\n",
                     loop, dungeon ? int(save.save_dungeon.stage_id) : int(save.map_no),
                     dungeon ? int(InitArg.floor_no) : -1, int(user.GetActiveChrNo()),
                     int(max.equip[CHARA_EQUIP_MELEE].item_no), int(max.equip[CHARA_EQUIP_SUB].item_no),
                     user.GetNumSameItem(ITEM_ID_GUN_REPAIR), int(user.money), int(mgPortFrameCount()),
                     static_cast<long long>(std::chrono::duration_cast<std::chrono::milliseconds>(now - start).count()),
                     (frames[14] + frames[15]) / 2, frames[28]);
        dc2::memory::LogSceneMemory(1, loop, InitArg.map_no, InitArg.floor_no, "cold");
        const auto stats = PresentGetStats();
        const auto &actors = dc2::world::Session().actors.previous;
        const auto live = std::count_if(actors.begin(),actors.end(),[](auto id){return bool(id);});
        std::fprintf(stderr,"campaign-state actors=%d listeners=%u title_audio=%d ticks=%llu presents=%llu "
                     "display=%llu native=%d interpolation=%d\n",int(live),dc2::events::Subscription::ListenerCount(),
                     int(SoundHomeActive()),stats.ticks-initial.ticks,stats.presented-initial.presented,
                     stats.display_frames-initial.display_frames,int(native60::Enabled()),int(PresentGetSettings().interpolation));
        game_audio::LogPlayback();
        dc2::session::LogProcessMemory();
    }
};
} // namespace

dc2::session::Outcome MainLoop() {
    using dc2::session::Outcome;
    auto &control = dc2::session::active;
    auto trackDefeat = [](const dc2::events::Event &event) noexcept {
        if (event.kind == dc2::events::Kind::MonsterDefeated && event.credited)
            dc2::floor::MonsterDefeated();
    };
    dc2::events::Subscription floorTracking(trackDefeat);
    auto observe_mod_event = [](const dc2::events::Event &event) noexcept {
        if (dc2::dev::trace) dc2::dev::Observe(event);
        dc2::mods::Observe(event);
        dc2::packs::Observe(event);
        dc2::plugins::Observe(event);
    };
    dc2::events::Subscription mod_events(observe_mod_event);
    static u_long128 *vu_prog[16];

    const char *trial = std::getenv("DC2_FIRST_FLOOR_60");
    const bool first_floor_trial = trial && std::string_view(trial) == "1";
    const char *trace = std::getenv("DC2_FIRST_FLOOR_TRACE");
    const bool trace_first_floor = trace && std::string_view(trace) == "1";

    mgCMemory        *memory = nullptr;
    mgCMemory        *read_memory = nullptr;
    CUserDataManager *user_data = nullptr;
    u_long128        *file_buffer = nullptr;
    int               file_size = 0;
    int               mode_finished = 0;
    std::uintptr_t    buffer_address = 0;
    std::uintptr_t    alignment = 0;
    u_long128        *main_arena = ArenaRoot(&main_buffer, 0x1A0000, "MainBuffer");

    memory = GetMainStack();
    memory->stSetBuffer(main_arena, 0x1A0000 * kArenaHeadroom);
    memory->stReset();
    SaveData.Initialize();
    PlayTimeReset();
    PortActiveSaveData = &SaveData;
    PortSubGameSaveData = nullptr;
    DebugFlag = false;
    GamePad__2.Init();
    InitFileCache({}, FILE_CACHE_NONE);
    mgInit(MG_SCREEN_MODE_512X480, 3);
    PortPlayTimeCountFlag = false;
    mgInitVSyncCallBack(PortPlayTimeVSyncCallback);
    LanguageCode = GameHasJump() ? LANG_ENGLISH : LANG_FRENCH;
    CrashContextSet(CrashKey::Loop, "boot");
    const int language = std::exchange(dc2::session::active.initial_language, 0);
    const bool preset_language = !GameHasJump() && language != 0;
    if (preset_language) {
        LanguageCode = language;
    } else if (!GameHasJump()) {
        SCElogoFade(0, memory);
        if (control.stopping) {
            GamePad__2.Close();
            return *control.outcome;
        }
    }
    PortLoopNo = LOOP_TITLE;
    DebugFlag = false;
    DebugInfo.chara_move = 0;

    static int pmeter_flag = false;

    pmeter_flag = false;
    GamePad__2.WaitEnable();
    sceGsSyncV(0);
    GamePad__2.UpDate();
    MasterDebugCode = 0;
    DebugFlag = false;

    if (GamePad__2.On2(PAD_R1) && GamePad__2.On2(PAD_R2) && GamePad__2.On2(PAD_L1) && GamePad__2.On2(PAD_L2)) {
        MasterDebugCode = MASTER_DEBUG_CODE;
    }
    DebugModeBoot(GameDebugEnabled());

    GamePad__2.DebugKeyLock(1);
    sceGsSyncV(0);
    GamePad__2.UpDate();
    sceGsSyncV(0);
    GamePad__2.UpDate();
    sceGsSyncV(0);
    GamePad__2.UpDate();
    mgSetUserVuProg(vu_prog, 16);
    mgSetUserVuProgAdr(0, Vu_prog_wtr);
    PortInitPadTable(LanguageCode);
    CT_LOG_INFO(Main, "[Dark Chronicle] Loading campaign data, fonts and sound...");
    if (!dc2::catalog::LoadCampaign()) {
        std::fprintf(stderr, "Invalid game data registry. Check cfg7 and enabled datapacks.\n");
        GamePad__2.Close();
        return Outcome::StartupFailed;
    }
    GameItemDataManage.LoadItemSystemMes(LanguageCode);
    LoadSystemMes();
    CreateSystemMes();
    LoadFontTexture();
    LoadGaijiImg();
    LoadFontTblBin();
    LoadNPCCfg();
    InfoStack.stSetBuffer(ArenaRoot(PortInfoBuff, 5000, "InfoStack"), 5000 * kArenaHeadroom);
    LoadGameInfo(&InfoStack);
    InitPauseData();
    InitSaveData();
    user_data = nullptr;

    if (PortActiveSaveData != nullptr) {
        user_data = &PortActiveSaveData->user_data;
    }

    LoadMonsterLanguage(LanguageCode);
    PortInitPadTable(LanguageCode);
    LanguageEquipChange();
    DebugGetItem(user_data, 0);
    PortCaptureMode = CAPTURE_OFF;
    sndInitMngr();
    MainScene.InitSnd();
    SetCurrentDir(nullptr);
    SystemSeStack.stSetBuffer(ArenaRoot(PortSystemSeBuff, 400, "SystemSeStack"), 400 * kArenaHeadroom);
    SystemSeStack.stReset();
    read_memory = GetMainStack();
    buffer_address = reinterpret_cast<std::uintptr_t>(read_memory->stack + read_memory->stack_used);
    alignment = buffer_address % 64;

    if (alignment != 0) {
        buffer_address += ((64 - alignment) / 16) * 16;
    }

    file_buffer = reinterpret_cast<u_long128 *>(buffer_address);
    const auto arena_end = reinterpret_cast<std::uintptr_t>(read_memory->stack + read_memory->stack_size);
    const auto available = buffer_address < arena_end ? arena_end - buffer_address : 0;
    const auto file_destination = std::span<u8>(reinterpret_cast<u8 *>(file_buffer), available);
    SystemSND_ID = -1;

    char sy_path[] = "snd2/sy_000.sound.json";
    char rev_path[] = "snd2/rev.json";
    char map_index_path[] = "snd2/map_index.json";

    if (LoadFile2(sy_path, file_destination, nullptr, LOAD_FILE_READ)) {
        SystemSND_ID = sndLoadSound(SND_PORT_SYSTEM, reinterpret_cast<u_int *>(file_buffer), &SystemSeStack);
    }

    if (LoadFile2(rev_path, file_destination, &file_size, LOAD_FILE_READ)) {
        MainScene.LoadSndRevInfo(reinterpret_cast<char *>(file_buffer), file_size);
    }

    if (LoadFile2(map_index_path, file_destination, &file_size, LOAD_FILE_READ)) {
        MainScene.LoadSndFileInfo(reinterpret_cast<char *>(file_buffer), file_size);
    }

    LoadHelpMes();
    LoadMapName(LanguageCode, file_buffer);
    LoadEditAnalyzeData(LanguageCode, file_buffer);
    LoadFilePictureName();
    Font.Init();
    Font.Preset(FONT_PRESET_SHADOWED);
    Font.SetFuchi(0);
    Font.SetClearance(15, 18);
    CreateGamePadThread(&GamePad__2);
    LoadGameConfig(nullptr);
    SetIoErrCallBack(EmergencyMessage);
    if (!GameHasJump() && !preset_language && !PortSkipIntro()) {
        SCElogoFade(1, memory);
    }
    GamePrepareJump(PortLoopNo, InitArg);
    CT_LOG_INFO(Main, "[Dark Chronicle] Starting gameplay plugins...");
    dc2::plugins::Start(dc2::profile::Root());
    campaign::BindPlugins();
    CT_LOG_INFO(Main, "[Dark Chronicle] Client startup complete.");
    int memory_visit = 0, controlled_fields = 0;
    ColdBaseline baseline;
    const bool cold = (replay_timing::Scenario() == "cold-create" || replay_timing::Scenario() == "cold-load") &&
                      GameHasJump() && std::filesystem::is_regular_file(PathsSaveRoot() / "cold.fixture");
    const bool home_replay = control.home && cold;
    bool scripted_exit = home_replay && std::filesystem::is_regular_file(PathsSaveRoot() / "exit-flag.fixture");
    // --jump title enables the developer menu. Reproduce an ordinary campaign
    // launch for the scripted exit without changing other debug jumps.
    if (scripted_exit) DebugFlag = 0;
    const bool close_on_return = home_replay && std::filesystem::is_regular_file(PathsSaveRoot() / "close-return.fixture");
    const bool close_on_play = cold && std::filesystem::is_regular_file(PathsSaveRoot() / "close.fixture");
    if (cold) dc2::memory::BeginSceneTracking();
    // Observe lifecycle events only in the isolated campaign replay. Track
    // generations as well as counts so a leaked actor cannot cancel a missing one.
    std::map<int, std::uint64_t> observed_actors;
    unsigned actor_errors=0, enters=0, exits=0;
    auto observe_campaign = [&](const dc2::events::Event &event) noexcept {
        using enum dc2::events::Kind;
        if (event.kind==ActorSpawned) {
            if (!observed_actors.emplace(event.slot,event.generation).second) ++actor_errors;
        } else if (event.kind==ActorRetired) {
            auto it=observed_actors.find(event.slot);
            if (it==observed_actors.end() || it->second!=event.generation) ++actor_errors;
            else observed_actors.erase(it);
        } else if (event.kind==FloorEnter) ++enters;
        else if (event.kind==FloorExit) ++exits;
    };
    std::optional<dc2::events::Subscription> probe;
    if (cold) probe.emplace(observe_campaign);
    int memory_rounds = 8;
    if (dc2::memory::cycle_test) {
        dc2::memory::BeginSceneTracking();
        if (const char *value = std::getenv("DC2_MEMORY_ROUNDS"))
            memory_rounds = std::clamp(std::atoi(value), 2, 100);
    }

    std::optional<decltype(GetSaveData()->config)> lab_config;
    while (!control.stopping) {
        if (PortLoopNo == LOOP_TITLE || OmakeFlag != 0) {
            if (PortSubGameSaveData == nullptr) {
                static_assert(std::is_trivially_destructible_v<CSubGameData>);
                static_assert(alignof(CSubGameData) <= alignof(u_long128));
                PortSubGameSaveData = std::construct_at(reinterpret_cast<CSubGameData *>(main_arena));
            }
            memory->stSetBuffer(&main_arena[kSubGameQuads], 0x1A0000 * kArenaHeadroom - kSubGameQuads);
            memory->stReset();
        }

        std::println("main_data remain = {}kb", ((memory->stack_size - memory->stack_used) * 16) / 1024);

        if (PortLoopNo < 0 || PortLoopNo >= LOOP_MODE_NUM) {
            break;
        }

        if (DebugFlag == 0 && PortLoopNo == LOOP_MENU) {
            PortLoopNo = LOOP_TITLE;
        }

        if (PortCaptureMode == CAPTURE_RECORD) {
            GamePad__2.CaptureStart();
            srand(9999);
        }

        if (PortCaptureMode == CAPTURE_PLAY || PortCaptureMode == CAPTURE_PLAY_SCREEN) {
            if (PortCaptureMode != CAPTURE_OFF) {
                GamePad__2.LoadCapture();
            }

            GamePad__2.CapturePlay();
            srand(9999);
        }

        mgFrameRate = native60::FieldsPerFrame(2);
        PortCaptureScreen = false;
        GetMainScene()->save_data = GetSaveData();
        float now_time = GetSaveData()->now_time;
        GetMainScene()->SetTime(now_time);
        GetMainScene()->day = GetSaveData()->day;

        if (GetSaveData()->game_progress == 2) {
            CSaveData *save = GetSaveData();
            save->now_time = 22.0f;
            GetMainScene()->SetTime(22.0f);
            GetMainScene()->time_step = 0;
        }

        if (PortLoopNo == LOOP_TITLE) {
            sndSeAllStop(-1);
            sndDeletePort(SND_PORT_BGM);
            MainScene.InitSnd();
        }

        std::println("##### {}", mgGetVSyncCount());
        // Every mode change passes here, including the LOOP_MENU->LOOP_TITLE redirect above and the PortNextLoopNo hand-off below.
        mgPortCutInterpolation();
        PortCancelQuickChangeBanner();
        PortQuickLoadoutReset();
        ItemIcons3DReset();
        RecordCrashContext(PortLoopNo, InitArg);
        dc2::input::ResetTravelHeading();
        dc2::world::Session().actors.Sync(nullptr);
        dc2::dev::BreakInterval();
        LoopInit[PortLoopNo](InitArg);
        // An incomplete initialization cannot run a gameplay tick.
        const bool failed_init = control.failed_init;
        if (!failed_init) GameGiveOnArrival(PortLoopNo);
        PortAutosaveResetArrival();
        // The previous mode can retire actors and its tracked floor during
        // the next initialization. Close that stream before exposing a new one.
        dc2::plugins::Leave();
        if (!failed_init && !control.stopping && (PortLoopNo == LOOP_EDIT || PortLoopNo == LOOP_DUNGEON))
            dc2::plugins::Enter(PortLoopNo == LOOP_DUNGEON);
        // Presses made while the last mode ended and this one loaded belong to neither.
        DebugModeDiscardMenuKey();
        INIT_LOOP_ARG next_arg;

        NextLoop(LOOP_MENU, next_arg);

        bool developer_menu_requested = false;
        auto request_developer_menu = [&] {
            if (!GameDeveloperMenuRequested(PortLoopNo)) {
                return false;
            }
            developer_menu_requested = true;
            PauseEnd();
            PauseCancel();
            return true;
        };

        while (!failed_init) {
            dc2::plugins::BeginTick();
            if (dc2::dev::running) dc2::dev::Poll();
            if (control.stopping) {
                PauseEnd();
                PauseCancel();
            } else {
                request_developer_menu();
            }
            if (control.stopping || developer_menu_requested) {
                if (close_on_return && control.ReturningHome()) {
                    SDL_Event close{};
                    close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
                    if (SDL_PushEvent(&close)) std::fprintf(stderr, "session: close during return\n");
                    dc2::session::PollWindowEvents();
                }
                DebugFlag = 1;
                GamePad__2.KeyLock(0);
                if (PortLoopNo == LOOP_EDIT) {
                    PreExitLoop(GetMainScene());
                } else if (PortLoopNo == LOOP_DUNGEON || PortLoopNo == LOOP_TITLE) {
                    // These loops own cleanup that their LoopExit callbacks do not perform.
                    const int buttons = GamePad__2.pad[0].button;
                    GamePad__2.pad[0].button = PAD_START | PAD_SELECT;
                    if (PortLoopNo == LOOP_DUNGEON) {
                        DngStatus.mode = DNG_STATUS_EXIT;
                    }
                    mgBeginFrame(nullptr);
                    LoopMain[PortLoopNo]();
                    mgEndFrame(nullptr);
                    GamePad__2.pad[0].button = buttons;
                }
                PauseCancel();
                INIT_LOOP_ARG menu_arg;
                NextLoop(LOOP_MENU, menu_arg);
                break;
            }
            if (GamePad__2.On(PAD_CIRCLE)) {
                cat_start();
            }

            if (PortLoopNo != LOOP_MENU) {
                GetMainScene()->save_data = GetSaveData();
                float now_time = GetSaveData()->now_time;
                GetMainScene()->SetTime(now_time);
                GetMainScene()->day = GetSaveData()->day;

                if (GetSaveData()->game_progress == 2) {
                    CSaveData *save = GetSaveData();
                    save->now_time = 22.0f;
                    GetMainScene()->SetTime(22.0f);
                    GetMainScene()->time_step = 0;
                }
            }

            SV_CONFIG_OPTION *config = &GetSaveData()->config;
            GamePad__2.VibrationEnable(!config->vibration);

            if (GamePad__2.Down2(PAD_L1)) {
                pmeter_flag = !pmeter_flag;
            }

            mgPerformanceMeter(pmeter_flag);

            if (GamePad__2.Down2(PAD_CIRCLE) ||
                (GameDebugEnabled() && DebugModeToggleChord(GamePad__2.GetPadOn(), GamePad__2.GetPadDown()))) {
                DebugFlag = !DebugFlag;
            }

            // Taken every tick, so a press made where the key does nothing is dropped rather than kept for later.
            if (DebugModeTakeMenuKey(mgPortFrameCount()) && GameDebugEnabled()) {
                DebugModeMenuKey(PortLoopNo);
            }

            if (PortLoopNo == LOOP_EDIT || PortLoopNo == LOOP_DUNGEON)
                dc2::world::Session().actors.Sync(GetMainScene());
            GameDebugFrame(PortLoopNo);
            const int tick_frame = mgPortFrameCount();
            const bool first_floor = (first_floor_trial || trace_first_floor) && PortLoopNo == LOOP_DUNGEON &&
                PortDungeonFieldControl() && GetSaveData()->save_dungeon.stage_id == 0 &&
                GetSaveData()->save_dungeon.floor_id[0] == 1;
            PortFirstFloorHalfStep = first_floor_trial && !native60::Enabled() && first_floor && !ConfigGet().interpolation && mgFrameRate == 2;
            if (PortFirstFloorHalfStep) {
                mgFrameRate = 1;
            }
            const bool attack_edge = trace_first_floor && first_floor && GamePad__2.Down(PAD_CROSS);
            const bool combat_replay = replay_timing::Scenario() == "combat" && PortLoopNo == LOOP_DUNGEON;
            const bool weapon_replay = replay_timing::Scenario() == "weapon-combat" && PortLoopNo == LOOP_DUNGEON;
            const bool charge_replay = (replay_timing::Scenario() == "charge" ||
                                        replay_timing::Scenario() == "charge-monica" || weapon_replay) &&
                                       PortLoopNo == LOOP_DUNGEON;
            const bool ridepod_replay = replay_timing::Scenario() == "ridepod" && PortLoopNo == LOOP_DUNGEON;
            if ((charge_replay || ridepod_replay) && PortDungeonFieldControl()) {
                replay_timing::Ready();
            }
            const bool mimic_replay = replay_timing::Scenario() == "mimic" && PortLoopNo == LOOP_DUNGEON;
            if (mimic_replay && replay_timing::Elapsed() < 0 && PortDungeonFieldControl() && TreasureBoxMan) {
                replay_timing::Ready();
                for (int i = 0; i < TREASURE_BOX_MAX; ++i) {
                    auto &box = TreasureBoxMan->box[i];
                    if (box.state != TREASURE_BOX_STATE_UNOPENED || !(box.flags & TREASURE_BOX_FLAG_MIMIC)) continue;
                    float p[4]{};
                    box.GetPosition(p);
                    std::fprintf(stderr, "timing mimic_box %d %.4f %.4f %.4f\n", int(box.item[0]), p[0], p[1], p[2]);
                    dc2::dungeon::SelectChest(*TreasureBoxMan, i);
                    BattleAreaScene->script.event_no = DNG_EVENT_TREASURE_BOX;
                    EventScriptSetup(&BattleAreaScene->script);
                    break;
                }
            }
            const bool chest_key_replay = replay_timing::Scenario() == "chest-key";
            const bool chest_replay = (chest_key_replay || replay_timing::Scenario() == "chest") && PortLoopNo == LOOP_DUNGEON;
            const bool town_replay = replay_timing::Scenario() == "georama" && PortLoopNo == LOOP_EDIT;
            const bool town_walk_replay = replay_timing::Scenario() == "town-walk" && PortLoopNo == LOOP_EDIT;
            constexpr int chest_replay_slot = TREASURE_BOX_MAX - 1;
            if (chest_replay && replay_timing::Elapsed() < 0 && PortDungeonFieldControl()) {
                auto *player = GetMainScene()->GetCharacter(GetMainScene()->player_chara);
                float position[4]{}, rotation[4]{};
                player->GetPosition(position);
                player->GetRotation(rotation);
                position[0] += 22.0f * sinf(rotation[1]);
                position[2] += 22.0f * cosf(rotation[1]);
                const int item = chest_key_replay ? GetKeyDoorIndex(0, 1) : ITEM_ID_POTATO_PIE;
                TreasureBoxMan->PutTreasureBox(chest_replay_slot, position, rotation[1], 1, item, 1, -1, 0);
                dc2::dungeon::SelectChest(*TreasureBoxMan, chest_replay_slot);
                BattleAreaScene->script.event_no = DNG_EVENT_TREASURE_BOX;
                replay_timing::Ready();
                EventScriptSetup(&BattleAreaScene->script);
            }
            if (combat_replay && replay_timing::Elapsed() < 0 && PortDungeonFieldControl()) {
                auto *player = GetMainScene()->GetCharacter(GetMainScene()->player_chara);
                auto *target = ActiveMonster->GetActiveMonster(18);
                if (player != nullptr && target != nullptr && target->state == ACTIVE_MONSTER_LIVE) {
                    if (auto *b = GetBattleCharaInfo(); std::getenv("DC2_TEST_WEAPON") && b && b->equip) {
                        b->RefreshParamater();
                        for (int slot = 0; slot < 2; ++slot)
                            std::fprintf(stderr, "weapon-test id=%d raw=%d attack=%d\n", b->equip[slot].item_no,
                                b->equip[slot].data.weapon.status[0], b->weapon_param[slot].status[0]);
                    }
                    if (auto *battle = GetBattleCharaInfo(); std::getenv("DC2_TEST_MELEE") && battle &&
                        battle->chr_no == USER_CHARA_MAX && battle->equip &&
                        (battle->equip[CHARA_EQUIP_MELEE].item_no == 4 || battle->equip[CHARA_EQUIP_MELEE].item_no == 6)) {
                        // The chapter setup caches combat parameters before the debug inventory swap.
                        auto &item = battle->equip[CHARA_EQUIP_MELEE];
                        item.data.weapon.status[0] = 60;
                        item.data.weapon.status[1] = 40;
                        item.data.weapon.special = 0;
                        std::ranges::fill(item.data.weapon.attribute, 0);
                        battle->RefreshParamater();
                        std::fprintf(stderr, "melee-test id=%d attack=%d durability=%d\n", item.item_no,
                                     battle->weapon_param[0].status[0], battle->weapon_param[0].status[1]);
                    }
                    float position[4]{}, rotation[4]{};
                    player->GetPosition(position);
                    player->GetRotation(rotation);
                    position[0] += 16.0f * sinf(rotation[1]);
                    position[2] += 16.0f * cosf(rotation[1]);
                    target->SetPosition(position);
                    target->UpdatePosition();
                    std::fprintf(stderr, "timing target 0 18\n");
                    replay_timing::Ready();
                }
            }
            if ((town_replay || town_walk_replay || replay_timing::Scenario().starts_with("aquarium-")) && PortTownFieldControl()) {
                replay_timing::Ready();
            }
            if (combat_replay && replay_timing::Elapsed() >= 0 && GamePad__2.Down(PAD_CROSS)) {
                std::fprintf(stderr, "timing attack %d\n", replay_timing::Elapsed());
            }
            const bool measure = dc2::dev::enabled && (PortLoopNo == LOOP_DUNGEON || PortLoopNo == LOOP_EDIT);
            if (measure) dc2::dev::StartFrame();
            mgBeginFrame(nullptr);
            mode_finished = LoopMain[PortLoopNo]();
            if (replay_timing::TracesCampaign() && PortLoopNo == LOOP_DUNGEON &&
                replay_timing::Elapsed() >= 0 && ActiveMonster != nullptr) {
                for (int slot = 0; slot < MONSTER_ACTIVE_MAX; ++slot) {
                    auto *enemy = ActiveMonster->GetActiveMonster(slot);
                    if (enemy != nullptr && enemy->state == ACTIVE_MONSTER_LIVE && enemy->tbl != nullptr && enemy->tbl->boss) {
                        std::fprintf(stderr, "timing boss %d %d %d %d %d %.6f %.6f %.6f %.6f\n", replay_timing::Elapsed(),
                                     slot, int(enemy->monster_id), int(enemy->now_prog), int(enemy->life),
                                     enemy->position[0], enemy->position[1], enemy->position[2], enemy->CCharacter2::GetNowFrame());
                        if (replay_timing::Scenario() == "campaign-griffon" && PortDungeonFieldControl()) {
                            // Cross each health threshold once so the retail AI requests its own transition event.
                            static int first_visible_field[2]{-1, -1};
                            const int phase = enemy->monster_id - 615;
                            const int field = replay_timing::Elapsed();
                            if (phase >= 0 && phase < 2) {
                                int &first = first_visible_field[phase];
                                if (first == -1) first = field;
                                if (first >= 0 && field - first >= 180) {
                                    const int threshold = enemy->max_life * (phase == 0 ? 65 : 32) / 100;
                                    enemy->life = std::min<int>(enemy->life, threshold);
                                    std::fprintf(stderr, "timing boss-threshold %d %d %d\n", field, int(enemy->monster_id), int(enemy->life));
                                    first = -2;
                                }
                            }
                        }
                    }
                }
            }
            if (ridepod_replay && replay_timing::Elapsed() >= 0 && PortDungeonFieldControl()) {
                if (auto *player = dynamic_cast<CActionChara *>(GetMainScene()->GetCharacter(GetMainScene()->player_chara))) {
                    const char *motion = player->GetNowMotionName();
                    const bool is_run = motion && std::strcmp(motion, "\x91\x96\x82\xE8-\x91\xAB") == 0;
                    float position[4]{};
                    player->GetPosition(position);
                    std::fprintf(stderr, "timing ridepod %d %d %d %.6f %.6f %.6f\n", replay_timing::Elapsed(),
                                 int(player->move_type), int(is_run), player->CCharacter2::GetNowFrame(), position[0], position[2]);
                }
            }
            if (charge_replay && replay_timing::Elapsed() >= 0 && PortDungeonFieldControl()) {
                if (auto *player = dynamic_cast<CActionChara *>(GetMainScene()->GetCharacter(GetMainScene()->player_chara))) {
                    std::fprintf(stderr, "timing charge %d %d %d %.1f\n", replay_timing::Elapsed(),
                                 int(player->prog), int(PadCtrl.Btn(PAD_BTN_ACTION_HELD) != 0), player->acumu_pad);
                    if (weapon_replay) {
                        const auto &max = *GetSaveData()->user_data.GetCharaDataPtr(USER_CHARA_MAX);
                        std::fprintf(stderr, "timing equipment %d %d %d %.0f\n", replay_timing::Elapsed(),
                                     max.equip[CHARA_EQUIP_MELEE].item_no, max.equip[CHARA_EQUIP_SUB].item_no,
                                     static_cast<double>(max.hp.now));
                    }
                }
            }
            if (mimic_replay && replay_timing::Elapsed() >= 0 && ActiveMonster) {
                if (auto *model = GetMainScene()->GetCharacter(12); model && model->CObjectFrame::frame && BattleAreaScene->script.running) {
                    float p[4]{};
                    model->GetPosition(p);
                    std::fprintf(stderr, "timing mimic_reveal %d %.4f %.4f %.4f\n", replay_timing::Elapsed(), p[0], p[1], p[2]);
                }
                for (int i = 0; i < MONSTER_ACTIVE_MAX; ++i) {
                    auto *m = ActiveMonster->GetActiveMonster(i);
                    if (!m || m->monster_id < MONSTER_ID_MIMIC_FIRST || m->monster_id > MONSTER_ID_MIMIC_LAST) continue;
                    float p[4]{};
                    m->GetPosition(p);
                    std::fprintf(stderr, "timing mimic_actor %d %d %.4f %.4f %.4f %.4f %.4f %.4f\n",
                                 replay_timing::Elapsed(), int(m->monster_id), m->place_pos[0], m->place_pos[1],
                                 m->place_pos[2], p[0], p[1], p[2]);
                }
            }
            if (chest_replay && replay_timing::Elapsed() >= 0) {
                const auto &box = TreasureBoxMan->box[chest_replay_slot];
                std::fprintf(stderr, "timing chest %d %d %.6f\n", replay_timing::Elapsed(), int(box.state), box.lid_open);
                if (auto *item = GetMainScene()->GetCharacter(13); item && item->CObjectFrame::frame) {
                    float position[4]{};
                    item->GetPosition(position);
                    std::fprintf(stderr, "timing chest_item %d %.6f\n", replay_timing::Elapsed(), position[1]);
                }
            }
            static const bool quiet_benchmark = std::getenv("DC2_PERF_QUIET_REPLAY") != nullptr;
            if (combat_replay && !quiet_benchmark && replay_timing::Elapsed() >= 0 && PortDungeonFieldControl()) {
                if (auto *player = GetMainScene()->GetCharacter(GetMainScene()->player_chara)) {
                    const char *motion = player->GetNowMotionName();
                    unsigned motion_id = 2166136261u;
                    if (motion) {
                        for (const unsigned char *p = reinterpret_cast<const unsigned char *>(motion); *p; ++p) {
                            motion_id = (motion_id ^ *p) * 16777619u;
                        }
                    }
                    float position[4]{}, rotation[4]{};
                    player->GetPosition(position);
                    player->GetRotation(rotation);
                    std::fprintf(stderr, "timing player %d %u %.6f %.6f %.6f %.6f\n",
                                 replay_timing::Elapsed(), motion_id, player->GetNowFrame(),
                                 position[0], position[2], rotation[1]);
                }
                for (int slot = 0; slot < MONSTER_ACTIVE_MAX; ++slot) {
                    auto *enemy = ActiveMonster->GetActiveMonster(slot);
                    if (enemy && enemy->state == ACTIVE_MONSTER_LIVE) {
                        std::fprintf(stderr, "timing enemy %d %d %d %d %.6f %.6f\n",
                                     replay_timing::Elapsed(), slot, int(enemy->now_prog), int(enemy->life),
                                     enemy->position[0], enemy->position[2]);
                    }
                }
            }
            if (town_replay && replay_timing::Elapsed() >= 0) {
                auto *scene = GetMainScene();
                float eye[4]{};
                if (auto *camera = scene->GetCamera(scene->active_camera)) {
                    camera->GetPos(eye);
                }
                std::fprintf(stderr, "timing town %d %d %.7f %d %.6f %.6f %.6f\n",
                             replay_timing::Elapsed(), PortTownLoopMode, scene->time,
                             scene->active_camera, eye[0], eye[1], eye[2]);
            }
            if (town_walk_replay && replay_timing::Elapsed() >= 0 && PortTownFieldControl()) {
                auto *scene = GetMainScene();
                if (auto *player = scene->GetCharacter(scene->player_chara)) {
                    const char *motion = player->GetNowMotionName();
                    const bool is_walk = motion && std::strcmp(motion, "\x95\xE0\x82\xAB") == 0;
                    std::fprintf(stderr, "timing town_walk %d %d %.6f %.6f %.6f\n", replay_timing::Elapsed(),
                                 int(is_walk), player->GetNowFrame(), player->position[0], player->position[2]);
                }
            }
            if (trace_first_floor && first_floor && !mode_finished && PortDungeonFieldControl()) {
                auto *player = GetMainScene()->GetCharacter(GetMainScene()->player_chara);
                if (player) {
                    float position[4]{};
                    player->GetPosition(position);
                    const char *motion = player->GetNowMotionName();
                    std::fprintf(stderr, "floor-trace %d %d %d %d %.3f %.2f %.2f %s\n",
                                 tick_frame, mgGetVSyncCount(), mgFrameRate, static_cast<int>(attack_edge),
                                 player->GetNowFrame(), position[0], position[2], motion ? motion : "-");
                    auto *floor_map = GetMainScene()->GetMap(GetMainScene()->active_map);
                    std::fprintf(stderr, "world-trace %d %d %d\n", tick_frame, static_cast<int>(BattleAreaScene->timer),
                                 floor_map ? static_cast<int>(floor_map->anime_frame) : -1);
                    for (int slot = 0; slot < MONSTER_ACTIVE_MAX; ++slot) {
                        auto *enemy = ActiveMonster->GetActiveMonster(slot);
                        if (enemy && enemy->state == ACTIVE_MONSTER_LIVE) {
                            std::fprintf(stderr, "enemy-trace %d %d %d %.4f %.3f %.3f\n", tick_frame, slot,
                                         int(enemy->now_prog), enemy->GetNowFrame(nullptr),
                                         enemy->position[0], enemy->position[2]);
                        }
                    }
                }
            }
            PortFinishQuickChange();
            sndStep(mgGetNowFrameRate());
            MainScene.StepSnd(PortFirstFloorHalfStep ? 0.5f : native60::StepFraction());
            GamePad__2.UpDate();
            PortQuickLoadoutPad();
            PadCtrl.Update(&GamePad__2);
            PortStepQuickChangeEffect();
            PortDrawQuickChangeBanner();
            PortDrawFrameBorder();
            desktop_ui::DrawAutosave();
            auto &arrival = dc2::session::active.arrival_seconds;
            if (arrival > 0 && PortLoopNo != LOOP_TITLE) {
                const float t = arrival / dc2::session::arrival_duration;
                DrawMenuFillBox(int(128 * t * t * (3 - 2 * t)), 0, 0, 0);
                arrival = std::max(0.0f, arrival - native60::SimulationStepSeconds());
            }
            desktop_ui::StepUpgradeNotice(PortLoopNo == LOOP_EDIT || PortLoopNo == LOOP_DUNGEON);
            if (dc2::dev::running) desktop_ui::DrawLabStatus();
            mgEndFrame(nullptr);
            if (measure) dc2::dev::EndFrame();
            if (PortFirstFloorHalfStep) {
                // The native menu takes ownership of its own one-field cadence when opened.
                if (DngStatus.mode != DNG_STATUS_MENU && DngStatus.mode != DNG_STATUS_EVENT_MENU) {
                    mgFrameRate = 2;
                }
                PortFirstFloorHalfStep = false;
            }
            DebugModeEndMenuKeyTick(tick_frame, mgPortFrameCount());

            if (mode_finished != 0) {
                PauseCancel();
                break;
            }
            if (PortLoopNo == LOOP_DUNGEON) dc2::floor::ResumeStep();
            if ((dc2::plugins::PendingRewards() || campaign::PendingStarterItems()) &&
                !control.stopping && !dc2::floor::InTrial() && GetSaveData() &&
                ((PortLoopNo == LOOP_DUNGEON && PortDungeonFieldControl()) ||
                 (PortLoopNo == LOOP_EDIT && PortTownFieldControl()))) {
                campaign::GrantStarterItems(GetSaveData()->user_data);
                if (dc2::plugins::PendingRewards()) dc2::plugins::Flush(GetSaveData()->user_data);
            }
            if (!control.stopping && dc2::plugins::StateRequested()) {
                auto *scene = GetMainScene();
                auto *save = GetSaveData();
                if (scene && save && scene->save_data == save)
                    dc2::plugins::PublishState(*save, *scene, dc2::floor::BackFloor(), dc2::floor::InTrial());
            }
            if (!control.stopping) PortAutosaveStep(PortLoopNo);
            GamePerfStep(PortLoopNo);
            UpdatePresence(PortLoopNo);
            if (cold && !baseline.done) {
                baseline.Step(PortLoopNo);
                if (baseline.done)
                    std::fprintf(stderr,"campaign-events actors=%zu errors=%u enters=%u exits=%u\n",
                                 observed_actors.size(),actor_errors,enters,exits);
                if (baseline.done && scripted_exit && PortLoopNo == LOOP_DUNGEON) {
                    scripted_exit = false;
                    GetMainScene()->exit_flag = true;
                    std::fprintf(stderr, "home: set dungeon exit_flag\n");
                }
                if (baseline.done && close_on_play) {
                    SDL_Event close{};
                    close.type = SDL_EVENT_WINDOW_CLOSE_REQUESTED;
                    if (SDL_PushEvent(&close)) std::fprintf(stderr, "session: close during gameplay\n");
                }
            }

            if (dc2::memory::cycle_test) {
                const bool dungeon = PortLoopNo == LOOP_DUNGEON;
                const bool playable = dungeon ? PortDungeonFieldControl() :
                                      PortLoopNo == LOOP_EDIT && PortTownFieldControl();
                controlled_fields = playable ? controlled_fields + 1 : 0;
                if (controlled_fields == 30) {
                    dc2::memory::LogSceneMemory(++memory_visit, PortLoopNo, InitArg.map_no, InitArg.floor_no, "play");
                    controlled_fields = 0;
                    if (dungeon) {
                        DngStatus.mode = DNG_STATUS_EXIT;
                        mgBeginFrame(nullptr);
                        LoopMain[PortLoopNo]();
                        mgEndFrame(nullptr);
                    }
                    PauseCancel();
                    INIT_LOOP_ARG destination{};
                    destination.map_no = dungeon ? 0 : 1;
                    destination.floor_no = dungeon ? -1 : 4;
                    destination.event_no = dungeon ? -1 : 1010;
                    NextLoop(memory_visit == memory_rounds * 2 ? -1 : (dungeon ? LOOP_EDIT : LOOP_DUNGEON), destination);
                    break;
                }
            }
            if (replay_timing::Scenario() == "party-loop") {
                INIT_LOOP_ARG town;
                if (dc2::floor::PartyReplay(PortLoopNo, town)) {
                    DngStatus.mode = DNG_STATUS_EXIT;
                    mgBeginFrame(nullptr);
                    LoopMain[PortLoopNo]();
                    mgEndFrame(nullptr);
                    PauseCancel();
                    NextLoop(LOOP_EDIT, town);
                    break;
                }
            }
            if (PortLoopNo == LOOP_DUNGEON) {
                INIT_LOOP_ARG destination{};
                bool tour = false;
                if (dungeon_lab::active) {
                    if (PortDungeonFieldControl()) {
                        dungeon_lab::Report();
                        if (GamePad__2.On(PAD_L1) && GamePad__2.On(PAD_R1) && GamePad__2.Down(PAD_SELECT))
                            dungeon_lab::advance = true;
                    }
                    if (dungeon_lab::advance) {
                        dungeon_lab::advance = false;
                        dungeon_lab::stage = (dungeon_lab::stage + 1) % int(dungeon_lab::floors.size());
                        destination.map_no = dungeon_lab::stage;
                        destination.floor_no = dungeon_lab::floors[dungeon_lab::stage];
                        destination.event_no = 1010;
                        tour = true;
                    }
                }
                if (tour || dc2::floor::BackStep(destination) ||
                    (replay_timing::Scenario() == "floor-roundtrip" && (GameHasJump() || dc2::floor::Tracking()) &&
                     dc2::floor::ReplayStep(destination))) {
                    // Run normal exit cleanup, then let LoopExit release the map and its actors.
                    DngStatus.mode = DNG_STATUS_EXIT;
                    mgBeginFrame(nullptr);
                    LoopMain[PortLoopNo]();
                    mgEndFrame(nullptr);
                    PauseCancel();
                    NextLoop(LOOP_DUNGEON, destination);
                    break;
                }
            }

            if (GamePad__2.On(PAD_CIRCLE)) {
                cat_end();
            }

            switch (PortLoopNo) {
                case LOOP_EDIT:
                case LOOP_DUNGEON:
                case LOOP_TITLE: {
                    static int pause = false;

                    if (GameDebugPauseRequested(GamePad__2)) {
                        pause = true;
                    }
                    // The frame pause waits on sceGsSyncV, which ends no frame, so its presses are dropped here.
                    const bool frame_paused = pause != 0;

                    while (!control.stopping && pause != 0) {
                        sceGsSyncV(0);
                        GamePad__2.UpDate();

                        // Modified Start is reserved for frame capture while paused.
                        if (!GamePad__2.On2(PAD_START) && request_developer_menu()) {
                            pause = false;
                            break;
                        }

                        if (GameDebugPauseResumeRequested(GamePad__2)) {
                            pause = false;
                            break;
                        }

                        if (GamePad__2.Down2(PAD_START)) {
                            mgStoreFrameImage();
                        }

                        if (GamePad__2.Down(PAD_RIGHT | PAD_CIRCLE) || GamePad__2.Down2(PAD_RIGHT)) {
                            break;
                        }
                    }
                    if (frame_paused) {
                        DebugModeDiscardMenuKey();
                    }

                    break;
                }
            }

            bool paused = false;
            while (!control.stopping && !developer_menu_requested && PauseLoop() != 0) {
                paused = true;
                request_developer_menu();
            }
            if (paused) {
                DebugModeDiscardMenuKey();
            }

            PauseCount();
        }

        dc2::plugins::Retire();
        if (PortLoopNo == LOOP_DUNGEON) {
            if (PortNextLoopNo != LOOP_DUNGEON) dungeon_lab::active = false;
            INIT_LOOP_ARG rollback{};
            if (dc2::floor::RedirectTrialExit(rollback)) NextLoop(LOOP_DUNGEON, rollback);
            // Fixed maps and boss floors can skip procedural room setup entirely.
            // Drop the previous floor's tracking before their arrival autosave.
            dc2::floor::LeaveDungeon(PortNextLoopNo == LOOP_DUNGEON);
        }
        LoopExit[PortLoopNo]();
        dc2::runtime::RetireModeResources();
        dc2::floor::FinishTrialExit();
        if (dc2::dev::running && (control.stopping || failed_init || PortNextLoopNo != LOOP_DUNGEON)) {
            PortAutosaveResetArrival();
            dc2::dev::Finish();
            if (lab_config) GetSaveData()->config = *lab_config;
            lab_config.reset();
            if (!control.stopping) control.Stop(Outcome::ReturnHome);
        }
        if (dc2::memory::cycle_test)
            dc2::memory::LogSceneMemory(memory_visit, PortLoopNo, InitArg.map_no, InitArg.floor_no, "exit");
        MemoryLogPeaks();

        // Manual and arrival saves finish synchronously on this thread. Only
        // transfer ownership after the menu, mode and background reads retire.
        // A script can leave the default menu destination, which redirects
        // to title on the next iteration unless the developer menu is active.
        const bool to_title = PortNextLoopNo == LOOP_TITLE || (PortNextLoopNo == LOOP_MENU && !DebugFlag);
        if (control.ReturningHome() ||
            (control.home && !control.stopping && PortLoopNo != LOOP_TITLE && to_title)) {
            const bool failed = control.failed_init;
            control = {};
            control.home = true;
            control.resume_menu = true;
            if (failed) control.outcome = Outcome::LoadFailed;
            if (home_replay) baseline = ColdBaseline{};
            DebugFlag = 0;
            PlayTimeCount(0);
            sndSeAllStop(-1);
            game_audio::EndSession();
            sndStopVoice(0);
            sndStopVoice(1);
            dc2::world::Session().actors.Sync(nullptr);
            PortAutosaveResetArrival();
            dc2::plugins::Leave();
            if (home_replay) {
                std::fprintf(stderr,"campaign-retired actors=%zu errors=%u enters=%u exits=%u\n",
                             observed_actors.size(),actor_errors,enters,exits);
                enters=exits=0;
            }
            const auto config = GetSaveData()->config;
            InitSaveData();
            GetSaveData()->config = config;
            GamePad__2.MenuModeOff();
            GamePad__2.KeyLock(0);
            if (dc2::dev::pending) {
                lab_config = config;
                INIT_LOOP_ARG lab{};
                dc2::dev::Begin(lab);
                char preset[] = "dbg/cap1.cfg.json";
                LoadGameConfig(preset);
                PrepareLabFloor(lab);
                NextLoop(LOOP_DUNGEON, lab);
            } else {
                INIT_LOOP_ARG title{};
                title.event_no = 0;
                NextLoop(LOOP_TITLE, title);
            }
            std::fprintf(stderr, "home: retired loop=%d frame=%d\n", PortLoopNo, int(mgPortFrameCount()));
        }

        if (PortLoopNo != LOOP_MENU) {
            if (PortCaptureMode != CAPTURE_OFF) {
                GamePad__2.SaveCapture();
            }

            PortCaptureMode = CAPTURE_OFF;
        }

        PortPrevLoopNo = PortLoopNo;
        PrevInitArg = InitArg;
        PortLoopNo = PortNextLoopNo;
        InitArg = NextInitArg;
        GamePad__2.CaptureEnd();
        sceGsSyncV(0);
        GamePad__2.UpDate();
        sceGsSyncV(0);
        GamePad__2.UpDate();

        while (sceGsSyncV(0) != 0) {
        }
    }

    dc2::plugins::Shutdown();
    sndSeAllStop(-1);
    sndStopVoice(0);
    sndStopVoice(1);
    sceGsSyncV(0);
    sndStep(2.0f);
    sceGsSyncV(0);
    sndStep(2.0f);
    CreateGamePadThread(nullptr);
    GamePad__2.Close();
    return control.outcome.value_or(Outcome::ReturnHome);
}
