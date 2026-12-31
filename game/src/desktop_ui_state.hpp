#pragma once
#include <algorithm>
#include <string>

namespace desktop_ui {

// The native title runs at 60 fields/s. The tour and its music never count
// as user activity. A wake press must be released before it can select a row.
struct HomeIdle {
    static constexpr int wait = 6 * 60;
    static constexpr int fade = 45;
    int ticks = 0;
    bool draining = false;

    bool Step(bool eligible, bool held, bool motion) {
        if (!eligible) {
            *this = {};
            return false;
        }
        const bool waking = ticks > wait && (held || motion);
        ticks = held || motion ? 0 : std::min(ticks + 1, wait + fade);
        draining = held && (draining || waking);
        return waking || draining;
    }

    float Visibility() const {
        return std::min(1.f, float(wait + fade - ticks) / fade);
    }
};

// Follow the playlist's credit handoff, independently of player inactivity.
struct HomeMusicCredit {
    static constexpr int fade_in = 30, hold = 3 * 60, fade_out = 60;
    static constexpr int duration = fade_in + hold + fade_out;
    std::string recording;
    int age = duration;

    void Step(const std::string &playing) {
        if (recording != playing) {
            recording = playing;
            age = playing.empty() ? duration : 0;
        } else if (age < duration) {
            ++age;
        }
    }

    float Visibility() const {
        if (age < fade_in) return float(age) / fade_in;
        return std::min(1.f, float(duration - age) / fade_out);
    }
};

struct HomeFocus {
    bool ready = false;
    int row = 0;
    int first = 0;
    static constexpr int visible = 6;

    bool Released(bool neutral) {
        if (ready) return true;
        ready = neutral;
        return false;
    }

    void Move(int target, int count) {
        row = std::clamp(target, 0, count - 1);
        first = std::clamp(first, std::max(0, row - visible + 1), row);
    }
};

enum class QuitResult { Pass, Consumed, Quit };

struct QuitDialog {
    bool visible = false;
    bool open = false;
    bool quit_selected = false;
    bool draining = false;

    QuitResult Step(bool enabled, bool released, bool request, bool confirm, bool cancel,
                    int direction = 0, int clicked_choice = -1) {
        visible = enabled;
        if (!enabled) {
            open = quit_selected = draining = false;
            return QuitResult::Pass;
        }
        if (draining) {
            draining = !released;
            return QuitResult::Consumed;
        }
        if (!open) {
            if (!request) {
                return QuitResult::Pass;
            }
            open = true;
            quit_selected = false;
            return QuitResult::Consumed;
        }
        if (cancel) {
            open = false;
            draining = true;
            return QuitResult::Consumed;
        }
        if (direction != 0) {
            quit_selected = direction > 0;
        }
        if (clicked_choice >= 0) {
            quit_selected = clicked_choice == 1;
            confirm = true;
        }
        if (confirm) {
            if (quit_selected) {
                return QuitResult::Quit;
            }
            open = false;
            draining = true;
        }
        return QuitResult::Consumed;
    }
};

// Count visible time only. Floor loads and dungeon play can span hours.
struct UpdateNotice {
    double elapsed = 0;
    double previous = -1;

    float Step(bool visible, double now) {
        if (!visible) {
            previous = -1;
            return 0;
        }
        if (previous >= 0) elapsed += std::max(0.0, now - previous);
        previous = now;
        const auto t = std::clamp(std::min(elapsed / 0.25, (7.0 - elapsed) / 0.30), 0.0, 1.0);
        return static_cast<float>(t * t * (3 - 2 * t));
    }
};

enum class SaveResult { None, Saved, Failed };

struct SaveNotice {
    SaveResult result = SaveResult::None;
    double start = 0;
    double until = 0;

    void Complete(bool success, double now) {
        start = now;
        result = success ? SaveResult::Saved : SaveResult::Failed;
        until = now + (success ? 3.0 : 8.0);
    }

    SaveResult At(double now) const { return now < until ? result : SaveResult::None; }
    float VisibleFraction(double now) const {
        if (At(now) == SaveResult::None) return 0;
        const double t = std::clamp(std::min((now - start) / 0.25, (until - now) / 0.30), 0.0, 1.0);
        return static_cast<float>(t * t * (3 - 2 * t));
    }
};

} // namespace desktop_ui
