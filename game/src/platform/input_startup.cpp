#include "dungeon_lab_record.hpp"
#include "input_startup.hpp"

#include <algorithm>
#include "field_bindings.hpp"
#include "options/screen.hpp"
#include "photo.hpp"
#include "platform/game_loop_state.hpp"
#include "platform/input.hpp"
#include "platform/settings.hpp"
#include "sphida.hpp"
#include "subgame.hpp"

namespace {
using namespace field_input;
Context active = Menu;
bool has_overrides = false;
int language = -1;
InputGlyphFamily family{};

Context CurrentContext() {
    if (options::g_screen.open) return Menu;
    if (PortLoopNo == LOOP_DUNGEON && PortDungeonFieldControl() && !SubGameRunning() &&
        !NowTakePhoto() && !GetSphidaPtr()) return Dungeon;
    if (PortLoopNo == LOOP_EDIT && PortTownFieldControl() && !NowTakePhoto()) return Town;
    return Menu;
}

HostSettings BaseSettings(const HostSettings &settings) {
    auto base = settings;
    base.stick_invert_x = !settings.stick_invert_x;
    base.stick_invert_y = !settings.stick_invert_y;
    auto field = [](const ConfigKeyBinding &b) { return field_input::find(b.action) != nullptr; };
    const auto keys = std::erase_if(base.key_bindings, field);
    const auto pads = std::erase_if(base.pad_bindings, field);
    has_overrides = keys || pads;
    active = Menu;
    return base;
}
} // namespace

void InputUpdateGameplayBindings() {
    if (!has_overrides) return;
    const auto next = CurrentContext();
    const auto device = InputGamepadGlyphFamily();
    if (next == active && language == LanguageCode && family == device) return;

    InputRestoreButtonBindings();
    active = next;
    language = LanguageCode;
    family = device;
    if (active == field_input::Menu) return;

    const auto &settings = SettingsGet();
    for (const auto &action : field_input::actions) {
        if (!(action.context & active)) continue;
        auto apply = [&](const auto &bindings, bool pad) {
            auto it = std::ranges::find(bindings, action.id, &ConfigKeyBinding::action);
            if (it == bindings.end()) return;
            std::vector<std::string_view> names(it->keys.begin(), it->keys.end());
            if (action.id == "field_charge") {
                InputOverrideHold(names, pad);
            } else {
                InputOverrideButton(action.target(), names, pad);
            }
        };
        apply(settings.key_bindings, false);
        apply(settings.pad_bindings, true);
    }
}

bool InputMeleeChargeHeld(bool attack_held) {
    if (active != field_input::Dungeon) return attack_held;
    bool held = InputSeparateHold(LanguageCode == LANG_JAPANESE ? kInputCircle : kInputCross).value_or(attack_held);
    dungeon_lab::tape::Sample('H',held);
    return held;
}

void InputApplyGameConfig(const HostSettings &settings) {
    InputApplyConfig(BaseSettings(settings));
}

void InputInitForRun(bool devices_closed) {
    const auto base = BaseSettings(SettingsGet());
    if (devices_closed) InputApplyConfig(base);
    else InputInit(&base);
}
