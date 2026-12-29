#pragma once

#include "sphida.hpp"
#include <algorithm>
#include <array>
#include <filesystem>
#include <fstream>
#include <string>

namespace dc2::sphida {
// Visit-only state, never written to the floor save.
inline bool revisiting = false;
bool CanRevisit();
bool BeginRevisit();

// Keep only value data, never pointers into the event arena.
struct Tee {
    std::array<float, 4> ball{}, pin{};
    int color{}, pin_color{}, par{};

    void Capture(const CSphida &hole) {
        std::copy_n(hole.ball_pos, 4, ball.begin());
        std::copy_n(hole.pin_pos, 4, pin.begin());
        color = hole.ball_col;
        pin_color = hole.pin_col;
        par = hole.omake_mode ? 0 : hole.par_count;
    }

    bool Retry(CSphida &hole) const {
        if (par <= 0 || hole.omake_mode || hole.par_count > 0 || hole.play_flag) return false;
        std::copy_n(ball.begin(), 4, hole.ball_pos);
        std::copy_n(pin.begin(), 4, hole.pin_pos);
        hole.ball_col = color;
        hole.pin_col = pin_color;
        hole.par_count = par;
        hole.last_challenge = hole.mm_line_flag = hole.minimap_flag = 0;
        hole.spin_mark_pos_x = hole.spin_mark_pos_y = 0;
        hole.play_flag = 1;
        return true;
    }
};

inline Tee current_tee;

// A score of zero reads the existing best. A failed write never replaces a good record.
inline int Best(const std::filesystem::path &root, int stage, int floor, int score) {
    if (root.empty() || stage < 0 || floor < 0 || score < 0 || score > 99) return 0;
    auto dir = root / "spheda";
    auto file = dir / (std::to_string(stage) + "-" + std::to_string(floor) + ".txt");
    int best = 0;
    if (std::ifstream in(file); !(in >> best) || best < 1 || best > 99) best = 0;
    if (!score || (best && score >= best)) return best;
    std::error_code ec;
    std::filesystem::create_directories(dir, ec);
    if (ec) return best;
    auto temp = file;
    temp += ".tmp";
    std::ofstream out(temp);
    out << score << '\n';
    out.close();
    if (!out) return best;
    std::filesystem::rename(temp, file, ec);
    return ec ? best : score;
}
} // namespace dc2::sphida
