// clang-format off
#include "platform/native_config.hpp"
// clang-format on

#include "common.h"

#include <array>
#include <charconv>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <optional>
#include <string>
#include <string_view>

#include "actionchara.hpp"
#include "character.hpp"
#include "dataread.hpp"
#include "editdata.hpp"
#include "font.hpp"
#include "gamepad.hpp"
#include "mainloop.hpp"
#include "mapselect.hpp"
#include "mg_frame.hpp"
#include "mg_memory.hpp"
#include "savedata.hpp"
#include "scenesnd.hpp"
#include "scriptinterpreter.hpp"
#include "text/bounded.hpp"
#include "vlgr_info.hpp"

/**
 *
 * Pair of characters used for a line break.
 *
 */
struct LineBreakPair {
    char chars[2]; /**< Line break characters. */
};

/**
 *
 * Pair of labels used to mark selections or name boolean values.
 *
 */
struct SaveEditLabels {
    const char *text[2]; /**< Selection markers or boolean labels. */
};

/**
 *
 * Counts the map name records loaded for the current language.
 *
 */
int MapNameNum;
/**
 *
 * Points to map records in the map name storage arena.
 *
 */
MAP_NAME_INFO *map_name;
/**
 *
 * Tracks the next free quadword in the map name storage arena.
 *
 */
int pMapNameBuff;
/**
 *
 * Tracks the next free byte in the map name string buffer.
 *
 */
int pCharBuff;
/**
 *
 * Points to the map name string buffer following its records.
 *
 */
char *CharBuff;
/**
 *
 * Selects the map record filled by the next script command.
 *
 */
int now_no;
/**
 *
 * Selects the save data editor item.
 *
 */
static int SedSel;
/**
 *
 * Stores editable debug save-data values.
 *
 */
static int SedSelData[SED_ITEM_NUM] = {0};
/**
 *
 * Names the configuration value shown by the save data editor.
 *
 */
static char *config_str[1] = {"Caption off"};
/**
 *
 * Points to the memory stack used by the map selection menu.
 *
 */
static mgCMemory *MenuStack;
/**
 *
 * Selects the current map selection screen.
 *
 */
static int SelectMode;
/**
 *
 * Selects the map category shown by the map list.
 *
 */
static int SelectMapType;
/**
 *
 * Counts the loaded event viewer records.
 *
 */
static int EventInfoNum;

namespace {
dc2::memory::ArenaBuffer event_table_storage;
}

std::span<const EVENT_VIEW_INFO> dc2::debug::EventViewEntries() {
    const auto storage = event_table_storage.Bytes();
    if (EventInfoNum <= 0 || EventInfoNum > EVENT_VIEW_MAX ||
        storage.size() / sizeof(EVENT_VIEW_INFO) < static_cast<std::size_t>(EventInfoNum)) {
        return {};
    }
    return {reinterpret_cast<const EVENT_VIEW_INFO *>(storage.data()), static_cast<std::size_t>(EventInfoNum)};
}

/**
 *
 * Marks the first boss entry in the event viewer list.
 *
 */
static int BossEventTop;
/**
 *
 * Selects the visible event viewer row.
 *
 */
static int sel_event;
/**
 *
 * Selects the first event viewer row on screen.
 *
 */
static int top_event;
/**
 *
 * Stores map records and their variable-length strings in one arena.
 *
 */
char MapNameBuff[MAP_NAME_BUFF_SIZE * 16];
/**
 *
 * Stores the map name selected for the next edit loop.
 *
 */
static char SelectMapName[0x100] = "";
/**
 *
 * Points to the map name lists for each selection category.
 *
 */
static char **SelectMapList[MAP_SEL_TYPE_NUM];
/**
 *
 * Counts the map names in each selection category.
 *
 */
static int SelectMapNum[MAP_SEL_TYPE_NUM];
/**
 *
 * Stores the selected map row for each map category.
 *
 */
static int select__1049[16] = {0};
/**
 *
 * Stores the first visible map row for each map category.
 *
 */
static int            top__1050[16] = {0};
static MAP_NAME_INFO *GetMapNameInfo(int map_no);
int                   MapTypeSelect();
int                   MapSelect();

/**
 *
 * Names the map categories shown by the map selection menu.
 *
 */
static char *map_sel_type[MAP_SEL_TYPE_NUM] = {
    "New", "Georama", "Palm Brinks", "Submap", "Future", "Dungeon", "Event", "Special"};

/**
 *
 * Points to the loaded event viewer records.
 *
 */
EVENT_VIEW_INFO *EventInfo;
/**
 *
 * Selects the boss event list when opening the event viewer.
 *
 */
int BossBattleSelFlag;

void LoadMapName(int language, u_long128 *buffer);

/**
 *
 * Finds a loaded map name record by its map number.
 *
 */
static MAP_NAME_INFO *GetMapNameInfo(int map_no) {

    if (map_no < 0 || map_no >= MapNameNum) {
        return nullptr;
    }

    return &map_name[map_no];
}

std::string dc2::world::MapPath(std::string_view name) {
    std::string path = "map/";
    path.append(name.substr(0, 1));
    path += '/';
    if (name.size() >= 3) {
        path.append(name.substr(0, 3));
        path += '/';
    }
    if (name.size() >= 6) {
        path.append(name.substr(3, 3));
        path += '/';
    }
    path.append(name);
    return path;
}

int GetMapType(int map_no) {
    MAP_NAME_INFO *info = GetMapNameInfo(map_no);

    if (info != nullptr) {
        return info->type;
    }

    return -1;
}

int GetMapAreaNo(int map_no) {
    MAP_NAME_INFO *info = GetMapNameInfo(map_no);

    if (info != nullptr) {
        return info->area_no;
    }

    return -1;
}

int GetMapSelType(int map_no) {
    MAP_NAME_INFO *info = GetMapNameInfo(map_no);

    if (info != nullptr) {
        return info->sel_type;
    }

    return 0;
}

int GetMapSndDataID(int map_no) {
    MAP_NAME_INFO *info = GetMapNameInfo(map_no);

    if (info != nullptr) {
        return info->snd_data_id;
    }

    return -1;
}

char *GetMapName(int map_no, char **title) {
    if (title != nullptr) {
        *title = nullptr;
    }

    MAP_NAME_INFO *info = GetMapNameInfo(map_no);

    if (info == nullptr) {
        return SelectMapName;
    }

    if (title != nullptr) {
        *title = info->title;
    }

    return info->name;
}

int SearchMapNo(char *name) {
    struct {
        int   no;
        char *name;
    } search{};

    search.name = name;

    if (search.name == nullptr) {
        return -1;
    }

    search.no = 0;

    for (; search.no < MapNameNum; search.no++) {
        MAP_NAME_INFO *info = &map_name[search.no];

        if (info->name != nullptr && strcmp(info->name, search.name) == 0) {
            return search.no;
        }
    }

    return -1;
}

char *GetMapTitle(int map_no) {
    MAP_NAME_INFO *info = GetMapNameInfo(map_no);

    if (info != nullptr) {
        return info->title;
    }

    return nullptr;
}

char *GetAddMapPath(int map_no) {
    MAP_NAME_INFO *info = GetMapNameInfo(map_no);

    if (info != nullptr) {
        return info->add_path;
    }

    return nullptr;
}

void InitMapSelect(mgCMemory *stack) {
    MenuStack = stack;
    SetCurrentDir(nullptr);
    int list_size = {};
    LoadFile("map/map.lst", ReadBufferBytes(), &list_size);
    input_str lines;
    lines.buffer = reinterpret_cast<char *>(read_buffer);
    lines.size = list_size;

    for (int type = 0; type < MAP_SEL_TYPE_NUM; ++type) {
        SelectMapNum[type] = 0;
        SelectMapList[type] = new (MenuStack->Alloc(0x22)) char *[SELECT_MAP_MAX];

        for (int index = 0; index < SELECT_MAP_MAX; ++index) {
            SelectMapList[type][index] = nullptr;
        }
    }

    SelectMode = MAP_SELECT_MODE_TYPE;
    char line[0x100];

    if (!lines.GetLine(line, sizeof(line), nullptr)) {
        return;
    }

    int path_length = strlen(line) + 1;

    if (lines.GetLine(line, sizeof(line), nullptr)) {
        do {
            if (line[0] != 0) {
                char *letter = line;

                for (; *letter != 0; letter++) {
                    char c = *letter;

                    if (c == 0) {
                        break;
                    }

                    if (c == '\\') {
                        *letter = '/';
                    }

                    if (strncmp(letter, "cmn", 3) == 0) {
                        letter = nullptr;
                        break;
                    }
                }

                if (letter != nullptr) {
                    auto path = DivPathNameExt(line + path_length);
                    int  type = GetMapSelType(SearchMapNo(path.name.data()));
                    SelectMapList[type][SelectMapNum[type]++] = mgCopyString(path.name.data(), MenuStack);
                }
            }
        } while (lines.GetLine(line, sizeof(line), nullptr));
    }
}

/**
 *
 * Handles and draws the map category selection screen.
 *
 */
int MapTypeSelect() {
    std::string text;

    static int select = 0;

    if (GamePad__2.Down(PAD_UP)) {
        select--;
    }

    if (GamePad__2.Down(PAD_DOWN)) {
        select++;
    }

    if (select < 0) {
        select = 7;
    }

    if (select >= 8) {
        select = 0;
    }

    if (GamePad__2.Down(PAD_CIRCLE)) {
        if (SelectMapNum[select] > 0) {
            SelectMapType = select;
            SelectMode = MAP_SELECT_MODE_MAP;
        }
    }

    if (GamePad__2.Down(PAD_CROSS)) {
        SelectMode = MAP_SELECT_MODE_CANCEL;
    }

    dc2::text::AppendFormatted(text, "\n\n");

    for (int i = 0; i < 8; i++) {
        if (i == select) {
            dc2::text::AppendFormatted(text, ">>");
        } else {
            dc2::text::AppendFormatted(text, "  ");
        }

        dc2::text::AppendFormatted(text, "%s", map_sel_type[i]);

        if (i == select) {
            dc2::text::AppendFormatted(text, "<<");
        }

        dc2::text::AppendFormatted(text, "\n");
    }

    GetDebugFont()->DrawDirect(text.data(), 10, 10);
    return 0;
}

/**
 *
 * Handles and draws the map list for the selected category.
 *
 */
int MapSelect() {
    std::string text;
    char       *name = {};
    int        *selected = {};
    int         count = {};
    int        *top = {};
    int         paged = {};
    int         offset = {};
    selected = &select__1049[SelectMapType];
    top = &top__1050[SelectMapType];
    offset = *selected - *top;

    if (GamePad__2.Down(PAD_UP)) {
        (*selected)--;
    }

    if (GamePad__2.Down(PAD_DOWN)) {
        (*selected)++;
    }

    paged = 0;

    if (GamePad__2.Down(PAD_L1)) {
        paged = 1;
        *top -= 8;
    }

    if (GamePad__2.Down(PAD_R1)) {
        paged = 1;
        *top += 8;
    }

    count = SelectMapNum[SelectMapType];

    if (*selected < 0) {
        *selected = 0;
    }

    if (*selected >= count) {
        *selected = count - 1;
    }

    if (paged == 0) {
        if (*selected - *top >= 8) {
            (*top)++;
        }

        if (*selected < *top) {
            (*top)--;
        }
    }

    if (*top + 8 >= count) {
        *top = count - 8;
    }

    if (*top < 0) {
        *top = 0;
    }

    if (paged != 0) {
        *selected = *top + offset;
    }

    int selected_map_no = SearchMapNo(SelectMapList[SelectMapType][*selected]);
    dc2::text::AppendFormatted(text, "\n\nMapNo = %d\n", selected_map_no);
    int end = *top + 8;

    if (count < end) {
        end = count;
    }

    for (int i = *top; i < end; i++) {
        int map_no = SearchMapNo(SelectMapList[SelectMapType][i]);

        if (i == *selected) {
            dc2::text::AppendFormatted(text, ">>");
        } else {
            dc2::text::AppendFormatted(text, "  ");
        }

        dc2::text::AppendFormatted(text, "%s", SelectMapList[SelectMapType][i]);

        if (selected_map_no < 0) {
            dc2::text::AppendFormatted(text, "   *");
        } else {
            dc2::text::AppendFormatted(text, "    ");
        }

        name = nullptr;
        GetMapName(map_no, &name);

        if (name != nullptr) {
            dc2::text::AppendFormatted(text, "%s", name);
        }

        if (i == *selected) {
            dc2::text::AppendFormatted(text, "<<");
        }

        dc2::text::AppendFormatted(text, "\n");
    }

    GetDebugFont()->DrawDirect(text.data(), 10, 10);

    if (GamePad__2.Down(PAD_CROSS)) {
        SelectMode = MAP_SELECT_MODE_TYPE;
    }

    if (GamePad__2.Down(PAD_CIRCLE)) {
        dc2::text::Copy(SelectMapName, dc2::text::View(SelectMapList[SelectMapType][*selected]));
        SelectMode = MAP_SELECT_MODE_DECIDE;
    }

    return 0;
}

int MapSelectLoop() {
    switch (SelectMode) {
        case MAP_SELECT_MODE_CANCEL:
            return MAP_SELECT_CANCEL;
        case MAP_SELECT_MODE_TYPE:
            MapTypeSelect();
            break;
        case MAP_SELECT_MODE_MAP:
            MapSelect();
            break;
        case MAP_SELECT_MODE_DECIDE:
            return MAP_SELECT_DECIDE;
    }

    return MAP_SELECT_CONTINUE;
}

void InitSaveDataEdit(mgCMemory *stack) {
}

int SaveDataEditLoop() {
    CScene             *scene = GetMainScene();
    CSaveData          *save = GetSaveData();
    std::string         display;
    GAME_PROGRESS_INFO *progress = {};
    const char         *progress_name = {};
    SV_CONFIG_OPTION   *config = save->GetConfig();
    SaveEditLabels      marker = {
        {"  ", ">>"}
    };
    SaveEditLabels on_off = {
        {"OFF", "ON"}
    };
    progress = GetGameProgressInfo(SedSelData[SED_PROGRESS]);
    SedSelData[SED_PLAY_TIME] = GetPlayTimeCountFlag();
    s8 *caption[1] = {&config->caption_off};
    progress_name = marker.text[0];

    if (progress != nullptr) {
        progress_name = progress->name;
    }

    dc2::text::AppendFormatted(display, "Save Data Editor\n\n");
    dc2::text::AppendFormatted(display, "%sPROGRESS  %d(%s)\n", marker.text[SedSel == SED_PROGRESS], SedSelData[SED_PROGRESS], progress_name);
    dc2::text::AppendFormatted(display, "%sTIME      %5.1f\n", marker.text[SedSel == SED_TIME], save->now_time);
    dc2::text::AppendFormatted(display, "%sFLAG      %4d = %s\n", marker.text[SedSel == SED_FLAG], SedSelData[SED_FLAG], on_off.text[save->GetBitFlag(SedSelData[SED_FLAG]) != 0]);
    dc2::text::AppendFormatted(display, "%sGEO COMP  %d\n", marker.text[SedSel == SED_GEO_COMP], SedSelData[SED_GEO_COMP]);
    dc2::text::AppendFormatted(display, "%sPLAY TIME %d\n", marker.text[SedSel == SED_PLAY_TIME], SedSelData[SED_PLAY_TIME]);
    int        config_value = *caption[0];
    const int &config_reference = config_value;
    dc2::text::AppendFormatted(display, "%sCONFIG    %s = %d\n", marker.text[SedSel == SED_CONFIG], config_str[0], config_reference);
    SedSelData[SED_PROGRESS] = save->game_progress;

    if (SedSel == SED_PROGRESS) {
        if (GamePad__2.Down(PAD_RIGHT)) {
            ++SedSelData[SED_PROGRESS];
        }

        if (GamePad__2.Down(PAD_LEFT)) {
            --SedSelData[SED_PROGRESS];
        }

        if (SedSelData[SED_PROGRESS] <= 0) {
            SedSelData[SED_PROGRESS] = 1;
        }

        if (SedSelData[SED_PROGRESS] >= GetGameProgressNum()) {
            SedSelData[SED_PROGRESS] = GetGameProgressNum() - 1;
        }

        save->game_progress = SedSelData[SED_PROGRESS];
    }

    if (SedSel == SED_TIME) {
        int hour = static_cast<int>(save->now_time);

        if (GamePad__2.Down(PAD_RIGHT)) {
            ++hour;
        }

        if (GamePad__2.Down(PAD_LEFT)) {
            --hour;
        }

        hour %= 24;

        if (GamePad__2.Down(PAD_TRIANGLE)) {
            if (hour == 12) {
                hour = 0;
            } else {
                hour = 12;
            }
        }

        scene->SetTime(static_cast<float>(hour));
        save->now_time = static_cast<float>(hour);
    }

    if (SedSel == SED_FLAG) {
        if (GamePad__2.Down(PAD_RIGHT)) {
            ++SedSelData[SED_FLAG];
        }

        if (GamePad__2.Down(PAD_LEFT)) {
            --SedSelData[SED_FLAG];
        }

        if (GamePad__2.Down(PAD_R1)) {
            SedSelData[SED_FLAG] += 10;
        }

        if (GamePad__2.Down(PAD_L1)) {
            SedSelData[SED_FLAG] -= 10;
        }

        if (GamePad__2.Down(PAD_R2)) {
            SedSelData[SED_FLAG] += 100;
        }

        if (GamePad__2.Down(PAD_L2)) {
            SedSelData[SED_FLAG] -= 100;
        }

        if (SedSelData[SED_FLAG] < 0) {
            SedSelData[SED_FLAG] = 0;
        }

        if (GamePad__2.Down(PAD_CIRCLE)) {
            save->SetBitFlag(SedSelData[SED_FLAG], !save->GetBitFlag(SedSelData[SED_FLAG]));
        }
    }

    if (SedSel == SED_GEO_COMP) {
        if (GamePad__2.Down(PAD_RIGHT)) {
            ++SedSelData[SED_GEO_COMP];
        }

        if (GamePad__2.Down(PAD_LEFT)) {
            --SedSelData[SED_GEO_COMP];
        }

        if (SedSelData[SED_GEO_COMP] < 0) {
            SedSelData[SED_GEO_COMP] = 0;
        }

        if (GamePad__2.Down(PAD_CIRCLE) || GamePad__2.Down(PAD_TRIANGLE)) {
            DebugInfo.georama_debug = 1;
            CEditData *edit = save->GetEditData(SedSelData[SED_GEO_COMP]);

            if (edit != nullptr) {
                edit->dbgSetAllContintionFlag(SedSelData[SED_GEO_COMP], GamePad__2.Down(PAD_CIRCLE));
            }
        }
    }

    if (SedSel == SED_PLAY_TIME) {
        if (GamePad__2.Down(PAD_RIGHT)) {
            SedSelData[SED_PLAY_TIME] = 1;
        }

        if (GamePad__2.Down(PAD_LEFT)) {
            SedSelData[SED_PLAY_TIME] = 0;
        }

        PlayTimeCount(SedSelData[SED_PLAY_TIME]);
    }

    if (SedSel == SED_CONFIG) {
        if (GamePad__2.Down(PAD_RIGHT)) {
            ++SedSelData[SED_CONFIG];
        }

        if (GamePad__2.Down(PAD_LEFT)) {
            --SedSelData[SED_CONFIG];
        }

        SedSelData[SED_CONFIG] = 0;

        if (GamePad__2.Down(PAD_CIRCLE)) {
            if (*caption[0] != 0) {
                *caption[0] = 0;
            } else {
                *caption[0] = 1;
            }
        }
    }

    if (GamePad__2.Down(PAD_DOWN)) {
        ++SedSel;
    }

    if (GamePad__2.Down(PAD_UP)) {
        --SedSel;
    }

    if (SedSel < 0) {
        SedSel = SED_ITEM_NUM - 1;
    }

    if (SedSel >= SED_ITEM_NUM) {
        SedSel = 0;
    }

    GetDebugFont()->DrawDirect(display.data(), 10, 10);

    if (GamePad__2.Down(PAD_CROSS)) {
        return 1;
    }

    return 0;
}

namespace {
const char *EnglishEventCaption(const EVENT_VIEW_INFO &entry) {
    switch (entry.event_no) {
        case 10010: return "Opening 1";
        case 10020: return "Opening 1.5";
        case 10030: return "Opening 2";
        case 10040: return "Opening 3";
        case 10050: return "Opening 4";
        case 10060: return "Opening 5";
        case 10070: return "Opening 6";
        case 10500: return "Monica's prologue battle";
        case 11000: return "First call from the dungeon";
        case 11010: return "Memory: Max eats with Gerald";
        case 11020: return "Memory: Max's mother";
        case 11030: return "Linda appears";
        case 11040: return "Retreat from Linda";
        case 11051: return "The next morning";
        case 11052: return "Cedric's invention hint";
        case 11053: return "Invention complete";
        case 11060: return "Starting up Steve";
        case 11070: return "Rematch with Linda";
        case 11081: return "Linda falls and Flotsam retreats";
        case 11082: return "Defeat by Linda";
        case 11083: return "Challenging Linda again";
        case 11091: return "The mayor's secret";
        case 11092: return "The railway runs again";
        case 11100: return "Halloween appears";
        case 11110: return "Halloween is destroyed";
        case 12010: return "Leaving town";
        case 12020: return "Boarding the train";
        case 12030: return "Aboard the train";
        case 12040: return "Flotsam returns";
        case 12050: return "The train breaks down";
        case 12060: return "Monica drives off Flotsam";
        case 12070: return "Monica explains in the forest";
        case 12080: return "Meeting the Firbits";
        case 12090: return "The Firbits explain";
        case 12150: return "Finding the Firbits at the swamp";
        case 12200: return "Speaking with the gnome";
        case 12300: return "Master Utan falls ill";
        case 12350: return "At the edge of the swamp";
        case 12400: return "Catching the King Mardan";
        case 12450: return "The Mardan breaks the spell";
        case 12470: return "The three recover and return";
        case 12500: return "Carpenterion launches";
        case 12530: return "Master Utan moves the boulder";
        case 12541: return "Introduction to Georama";
        case 12542: return "Recruiting residents";
        case 12551: return "Growing the Rafflesia: seed";
        case 12552: return "Growing the Rafflesia: Sun Drop";
        case 12560: return "On top of the flower";
        case 12570: return "The Rainbow Butterfly appears";
        case 12600: return "Farewell to Holly";
        case 12700: return "Georama: Jurak returns";
        case 12720: return "Speaking with Jurak";
        case 12750: return "Georama: Jurak Mall opens";
        case 12770: return "Monster transformation";
        case 12800: return "Georama: Jurak tells his story";
        case 12830: return "Leaving for Balance Valley";
        case 12850: return "Georama completion reward";
        case 12900: return "Himarra gives a Sun Drop";
        case 13000: return "Arriving at Balance Valley";
        case 13020: return "Exploring Balance Valley";
        case 13040: return "Lin is in danger";
        case 13050: return "Fetching the doctor";
        case 13060: return "The doctor arrives";
        case 13070: return "Memory: Mother's care";
        case 13080: return "An empty Barga's Valley";
        case 13120: return "Trouble in Barga's Valley";
        case 13140: return "Learning Spheda";
        case 13150: return "Monica sinks the shot";
        case 13160: return "Max sinks the shot";
        case 13170: return "Saving the nest: Wind Flower";
        case 13200: return "Meeting Lao Chao";
        case 13240: return "Lao Chao cooks";
        case 13280: return "Returning to Lin's house";
        case 13300: return "Lin recovers";
        case 13320: return "Arriving at Yorda's Tree";
        case 13360: return "Lin and the Memo Eater";
        case 13400: return "Defeating the Memo Eater";
        case 13440: return "Mayor Need's fishing contest";
        case 13480: return "First visit to the lighthouse";
        case 13520: return "Using the Starlight Hourglass";
        case 13560: return "Gaspard retreats; farewell to Crest";
        case 13600: return "Leaving Balance Valley";
        case 13640: return "Georama: Lao Chao's Bistro";
        case 13680: return "Georama: Starlight Temple shop";
        case 13720: return "Georama: Sage Crest returns";
        case 13760: return "Georama completion reward";
        case 14000: return "Arriving at Veniccio";
        case 14020: return "Seeing the sea for the first time";
        case 14040: return "Meeting Pau and Shingala";
        case 14060: return "Memory: What is the sea like?";
        case 14080: return "Shingala under mind control";
        case 14100: return "Reaching Shingala without the item";
        case 14120: return "Meeting Osmond after event 408";
        case 14140: return "Finding Osmond asleep";
        case 14160: return "Challenging Shingala";
        case 14200: return "Shingala regains his senses";
        case 14240: return "Mayor Need opens Finny Frenzy";
        case 14280: return "Meeting Dr. Dell";
        case 14320: return "Arriving at Shigura Village";
        case 14340: return "Speaking with the elder";
        case 14360: return "Visiting without the translator";
        case 14380: return "Shingala returns; village attacked";
        case 14400: return "Dr. Jaming controls the dragons";
        case 14440: return "Farewell to Shingala";
        case 14480: return "Building a time-traveling train";
        case 14520: return "Leaving for Mount Gundor";
        case 14560: return "Georama: Osmond's lab returns";
        case 14600: return "Georama: The doctor returns";
        case 14640: return "Georama: Central Lab returns";
        case 14680: return "Georama completion reward";
        case 15000: return "Heim Rada under fire";
        case 15040: return "The warship overhead";
        case 15080: return "The foreman's time bomb";
        case 15120: return "First visit to the crater";
        case 15160: return "Setting the bomb; warship appears";
        case 15200: return "The warship falls; where is Monica?";
        case 15220: return "The red Atlamillia glows blue";
        case 15230: return "Traveling back with the red stone";
        case 15240: return "Meeting the rebel leader";
        case 15260: return "The lava river parts";
        case 15280: return "The final fight with Gaspard";
        case 15320: return "Gaspard's confession";
        case 15360: return "Gaspard's final memory";
        case 15400: return "The rebels counterattack";
        case 15480: return "Georama: The workshop returns";
        case 15520: return "Georama: Operations room";
        case 15560: return "Georama: Paznos is complete";
        case 15600: return "Georama reward: Father's sword";
        case 16000: return "Ixion departs for the future";
        case 16040: return "Arriving at Moon Flower Palace";
        case 16080: return "Meeting Griffon at the palace";
        case 16100: return "Griffon's explanation";
        case 16120: return "The stones are stolen; palace rises";
        case 16160: return "Returning for Elena's orders";
        case 16240: return "Finding the Earth Gem";
        case 16280: return "Finding the Wind Gem";
        case 16320: return "Finding the Water Gem";
        case 16360: return "Finding the Fire Gem";
        case 16400: return "The stones activate the Chrono Union";
        case 16480: return "Returning to the palace";
        case 17000: return "Alexandra's vision: Georama";
        case 17020: return "The painting in the hall";
        case 17040: return "Memories of the garden";
        case 17080: return "Memory: Picking flowers";
        case 17120: return "Sun Chamber: The master's name";
        case 17160: return "Griffon appears";
        case 17200: return "Battle memory 1";
        case 17240: return "Battle memory 2";
        case 17280: return "Sirus remembers; Dark Element appears";
        case 17320: return "Ending 1: Rebirth of the star";
        case 17360: return "Ending 2: Farewell";
        case 17440: return "Georama: The flower bed returns";
        case 17480: return "Georama: The garden is complete";
        case 18000: return "Mayor Need plans a railway expansion";
        case 18040: return "Monica returns";
        case 18080: return "Metal Flotsam appears";
        case 18120: return "Defeating Metal Flotsam";
        case 18160: return "The Dark Genie appears";
        case 18200: return "Defeating the Dark Genie";
        case 18240: return "Bonus ending: A new era";
        case 21010: return "Battle: Linda";
        case 21020: return "Battle: Halloween";
        case 22010: return "Battle: Flotsam (Minigame)";
        case 22020: return "Battle: King Mardan(Fishing)";
        case 22030: return "Battle: Butterfly";
        case 23010: return "Battle: Boss Spheda";
        case 23020: return "Battle: Memo Eater";
        case 23030: return "Battle: Gaspard and Fire";
        case 24010: return "Battle: Puppet Shigura";
        case 24020: return "Battle: Jaming and Shingala";
        case 25010: return "Battle: Death Ark";
        case 25020: return "Battle: Gaspard 2";
        case 25030: return "Battle: Monster Gaspard";
        case 26010: return "Battle: Trentos";
        case 26020: return "Battle: Lapis Garter";
        case 26030: return "Battle: Sea Dragon";
        case 26040: return "Battle: Inferno";
        case 26050: return "Battle: Sirus";
        case 27010: return "Battle: Emperor Griffon 1-3";
        case 27020: return "Battle: Dream Spiral 1";
        case 27030: return "Battle: Dream Spiral 2";
        case 27040: return "Battle: Dream Spiral 3";
        case 27050: return "Battle: Dream Spiral 4";
        case 27060: return "Battle: Dream Spiral 5";
        case 27070: return "Battle: Dark Element";
        case 28010: return "Battle: Metal Flotsam";
        case 28020: return "Battle: Dark Genie";
        default: return entry.detail;
    }
}
} // namespace

int EventViewLoop() {
    const auto entries = dc2::debug::EventViewEntries();
    if (entries.empty()) {
        return 0;
    }
    std::string text;
    dc2::text::AppendFormatted(text, "\nEvent \n");

    if (BossBattleSelFlag != 0) {
        if (top_event < BossEventTop) {
            top_event = BossEventTop;
        }

        BossBattleSelFlag = 0;
    }

    top_event = std::clamp(top_event, 0, EventInfoNum - 1);
    sel_event = std::clamp(sel_event, 0, std::min(9, EventInfoNum - top_event - 1));
    int            index = top_event;
    int            last = index + 10;
    SaveEditLabels marker = {
        {"  ", ">>"}
    };

    if (last >= EventInfoNum) {
        last = EventInfoNum;
    }

    for (; index < last; index++) {
        const EVENT_VIEW_INFO *info = &entries[static_cast<std::size_t>(index)];

        if (info->name != nullptr) {
            dc2::text::AppendFormatted(text, "%s%s   %s\n", marker.text[index == top_event + sel_event],
                                       info->name, EnglishEventCaption(*info));
        }
    }

    GetDebugFont()->DrawDirect(text.data(), 10, 10);

    if (GamePad__2.Down(PAD_UP)) {
        sel_event--;
    }

    if (GamePad__2.Down(PAD_DOWN)) {
        sel_event++;
    }

    if (GamePad__2.Down(PAD_LEFT | PAD_L1)) {
        top_event -= 10;
    }

    if (GamePad__2.Down(PAD_RIGHT | PAD_R1)) {
        top_event += 10;
    }

    if (top_event < 0) {
        top_event = 0;
    }

    if (top_event >= EventInfoNum - 1) {
        top_event -= 10;
    }

    if (sel_event < 0) {
        sel_event = 9;

        if (top_event + 9 >= EventInfoNum) {
            sel_event = EventInfoNum - top_event - 1;
        }
    }

    if (sel_event >= 10 || top_event + sel_event >= EventInfoNum) {
        sel_event = 0;
    }

    top_event = std::clamp(top_event, 0, EventInfoNum - 1);
    sel_event = std::clamp(sel_event, 0, std::min(9, EventInfoNum - top_event - 1));
    if (GamePad__2.Down(PAD_CIRCLE)) {
        INIT_LOOP_ARG          loop_arg;
        const EVENT_VIEW_INFO *chosen = &entries[static_cast<std::size_t>(top_event + sel_event)];

        if (chosen->map_no >= 0) {
            loop_arg.map_no = chosen->map_no;
            loop_arg.floor_no = chosen->floor_no;
            loop_arg.event_no = chosen->event_no;

            if (chosen->dungeon != 0) {
                NextLoop(LOOP_DUNGEON, loop_arg);
            } else {
                NextLoop(LOOP_EDIT, loop_arg);
            }

            return 1;
        }
    }

    if (GamePad__2.Down(PAD_CROSS)) {
        return 2;
    }

    return 0;
}

void LoadEventViewData(std::span<u8> buffer, mgCMemory *stack) {
    EventInfo = nullptr;
    event_table_storage = {};
    EventInfoNum = 0;
    BossEventTop = 0;
    int file_size = 0;
    if (stack == nullptr || !LoadFile2("event/view_pal.txt", buffer, &file_size, LOAD_FILE_READ) || file_size <= 0) {
        return;
    }
    auto *entries = dc2::memory::NewArray<EVENT_VIEW_INFO>(*stack, EVENT_VIEW_MAX);
    if (entries == nullptr) {
        return;
    }
    const auto parse_integer = [](std::string_view text) -> std::optional<int> {
        int        value = 0;
        const auto result = std::from_chars(text.data(), text.data() + text.size(), value);
        if (result.ec != std::errc{} || result.ptr != text.data() + text.size()) {
            return std::nullopt;
        }
        return value;
    };
    std::string_view input(reinterpret_cast<const char *>(buffer.data()), static_cast<std::size_t>(file_size));
    const auto       read_line = [&input]() {
        const auto end = input.find_first_of("\r\n");
        const auto line = input.substr(0, end);
        if (end == std::string_view::npos) {
            input = {};
        } else {
            const char delimiter = input[end];
            input.remove_prefix(end + 1);
            if (delimiter == '\r' && input.starts_with('\n')) {
                input.remove_prefix(1);
            }
        }
        return line;
    };
    read_line();
    while (!input.empty() && EventInfoNum < EVENT_VIEW_MAX) {
        std::array<std::string, 16> columns;
        std::size_t                 field = 0;
        bool                        valid = true;
        for (const char character : read_line()) {
            if (character == '\t') {
                if (++field == columns.size()) {
                    valid = false;
                    break;
                }
            } else if (character != ' ') {
                columns[field] += character;
            }
        }
        const auto event_no = parse_integer(columns[3]);
        if (!valid || !event_no) {
            continue;
        }
        EVENT_VIEW_INFO entry{};
        entry.event_no = *event_no;
        if (!columns[1].empty()) {
            const auto map = parse_integer(columns[1]);
            const auto floor = parse_integer(columns[2]);
            if (!map || !floor || *map == std::numeric_limits<int>::min()) {
                continue;
            }
            entry.map_no = *map - 1;
            entry.floor_no = *floor;
            entry.dungeon = 1;
        } else {
            entry.map_no = SearchMapNo(columns[0].data());
        }
        entry.name = mgCopyString(columns[6].data(), stack);
        entry.detail = mgCopyString(columns[7].data(), stack);
        if (entry.name == nullptr || entry.detail == nullptr) {
            break;
        }
        entries[EventInfoNum++] = entry;
        if (columns[8] != "B") {
            ++BossEventTop;
        }
    }
    event_table_storage = dc2::memory::ArenaBuffer::Bind(*stack,
                                                         std::span(reinterpret_cast<u8 *>(entries), static_cast<std::size_t>(EVENT_VIEW_MAX) * sizeof(EVENT_VIEW_INFO)));
    EventInfo = entries;
}

void AtraMiriaOnOff(int mode, CCharacter2 *chara, int enable) {
    mgCFrame *left = {};
    mgCFrame *right = {};
    mgCFrame *frame = {};

    if (chara == nullptr) {
        return;
    }

    frame = chara->CObjectFrame::frame;

    if (frame == nullptr) {
        return;
    }

    if (mode == 0) {
        left = frame->SearchFrame("atoramiria");
        right = frame->SearchFrame("himo");

        if (enable) {
            if (left != nullptr) {
                left->attr->draw = 5;
            }

            if (right != nullptr) {
                right->attr->draw = 1;
            }
        } else {
            if (left != nullptr) {
                left->attr->draw = 2;
            }

            if (right != nullptr) {
                right->attr->draw = 2;
            }
        }
    }

    if (mode == 1) {
        left = frame->SearchFrame("atoramiria");

        if (enable) {
            if (left != nullptr) {
                left->attr->draw = 1;
            }
        } else {
            if (left != nullptr) {
                left->attr->draw = 2;
            }
        }
    }

    if (mode == 2) {
        right = frame->SearchFrame("atora");

        if (enable) {
            if (right != nullptr) {
                right->attr->draw = 5;
            }
        } else {
            if (right != nullptr) {
                right->attr->draw = 2;
            }
        }
    }
}

// clang-format off
// nlohmann must precede the game headers, whose macros it would otherwise see.
// clang-format on

#include "common.h"

#include <cstddef>
#include <cstring>
#include <optional>
#include <stdexcept>
#include <string>
#include <vector>

#include "mapselect.hpp"
#include "stubs/mapselect.hpp"

namespace {

/**
 * Names, type and identifiers one MAP_NAME row gives a map.
 */
struct MapNameEntry {
    std::optional<std::string> name;        /**< CP932 file name of the map; empty or none stores null. */
    std::optional<std::string> title;       /**< CP932 name shown to the player; empty or none stores null. */
    std::optional<std::string> add_path;    /**< CP932 additional path; empty or none stores null. */
    int                        type;        /**< Kind of map. */
    int                        sel_type;    /**< Map selection category. */
    std::optional<int>         snd_data_id; /**< Sound data of the map, or none for -1. */
    std::optional<int>         area_no;     /**< Area of the map, or none to leave it 0. */
};

/**
 * Typed contents of a map_names document.
 */
struct MapNames {
    int                       count; /**< MAP_NAME_NUM count, which sizes the table. */
    std::vector<MapNameEntry> maps;  /**< Maps in table order. */
};

/**
 * Bytes a string of the table takes in the string storage: none for a missing or empty one.
 */
std::size_t StoredBytes(const std::optional<std::string> &text) {
    return text && !text->empty() ? text->size() + 1 : 0;
}

/**
 * Quadwords of MapNameBuff the table of a count takes before its strings.
 */
std::size_t TableQuadwords(int count) {
    return ((static_cast<std::size_t>(count) + 1) * sizeof(MAP_NAME_INFO) >> 4) + 1;
}

/**
 * Parses a map_names document, refusing one whose table or strings would not fit MapNameBuff.
 */
MapNames ParseMapNames(const native_config::Json &document) {
    using namespace native_config;
    MapNames names{.count = Int(document, "count"), .maps = {}};
    if (names.count < 0) {
        throw std::runtime_error("negative map name count");
    }
    std::size_t string_bytes = 0;
    for (const auto &map : Array(document, "maps")) {
        MapNameEntry entry{.name = OptionalText(map, "name"), .title = OptionalText(map, "title"), .add_path = OptionalText(map, "add_path"), .type = Int(map, "type"), .sel_type = Int(map, "sel_type"), .snd_data_id = OptionalInt(map, "snd_data_id"), .area_no = OptionalInt(map, "area_no")};
        string_bytes += StoredBytes(entry.name) + StoredBytes(entry.title) + StoredBytes(entry.add_path);
        names.maps.push_back(std::move(entry));
    }
    // Retail clears count + 1 entries; later rows would overwrite the strings.
    if (names.maps.size() > static_cast<std::size_t>(names.count) + 1) {
        throw std::runtime_error("more map names than the table holds");
    }
    if (TableQuadwords(names.count) + (string_bytes / 16) + 1 > MAP_NAME_BUFF_SIZE) {
        throw std::runtime_error("map names exceed the map name buffer");
    }
    return names;
}

/**
 * Copies one optional map name into the validated native table storage.
 */
char *StoreString(std::optional<std::string> &text) {
    if (!text || text->empty()) {
        return nullptr;
    }
    char *copy = CharBuff + pCharBuff;
    std::memcpy(copy, text->c_str(), text->size() + 1);
    pCharBuff += static_cast<int>(text->size()) + 1;
    return copy;
}

} // namespace

void LoadMapName(int language, u_long128 * /*buffer*/) {
    MapNameNum = 0;
    const auto path = "map/map" + std::to_string(language) + ".cfg.json";
    auto       names = native_config::ReadGame<MapNames>(path.c_str(), "map_names", ParseMapNames);
    if (!names) {
        return;
    }

    pMapNameBuff = 0;
    pCharBuff = 0;
    MapNameNum = names->count;
    map_name = reinterpret_cast<MAP_NAME_INFO *>(MapNameBuff + (pMapNameBuff * 16));
    pMapNameBuff += static_cast<int>(TableQuadwords(names->count));
    CharBuff = MapNameBuff + (pMapNameBuff * 16);
    std::memset(map_name, 0, (static_cast<std::size_t>(names->count) + 1) * sizeof(MAP_NAME_INFO));
    now_no = 0;

    for (auto &entry : names->maps) {
        MAP_NAME_INFO *info = &map_name[now_no++];
        info->name = StoreString(entry.name);
        info->title = StoreString(entry.title);
        info->add_path = StoreString(entry.add_path);
        info->type = entry.type;
        info->sel_type = entry.sel_type;
        info->snd_data_id = entry.snd_data_id.value_or(-1);
        if (entry.area_no) {
            info->area_no = *entry.area_no;
        }
    }
    pMapNameBuff += (pCharBuff / 16) + 1;
}
