#pragma once
#include "platform/input.hpp"
#include "platform/paths.hpp"
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <locale>
#include <string>

namespace dungeon_lab::tape {
// Record game actions only after control is handed to the player. No raw
// keyboard events, text entry, controller identities or save data.
inline std::ofstream output;
inline std::ifstream input;
inline bool recording{}, playing{}, finished{}, failed{};
inline unsigned long long tick{};
inline InputMouseLook look{};
inline unsigned fields{};
// A Home session owns the stream and handles EOF without terminating the host.
inline bool managed{};
inline std::filesystem::path capture, playback;

inline void Reset() {
    input = std::ifstream{};
    output = std::ofstream{};
    if (playing) InputSetOverride(0, nullptr);
    recording = playing = finished = failed = managed = false;
    tick = fields = 0;
    look = {};
    capture.clear();
    playback.clear();
}

inline void Stop(bool error) {
    if (finished) return;
    failed = error;
    finished = true;
    if (managed && !error) return; // The host also verifies the recorded length.
    std::fprintf(stderr, "lab replay %s at input tick %llu\n", error ? "DIVERGED" : "complete", tick);
}

template<class... T> inline void Sample(char kind, T&... fields) {
    if (finished) return;
    if (recording) {
        output << kind;
        ((output << ' ' << fields), ...);
        output << '\n';
        if (!output) Stop(true);
    } else if (playing) {
        char tag{};
        if (!(input >> tag)) { Stop(!input.eof()); return; }
        if (tag != kind || !(input >> ... >> fields)) Stop(true);
    }
}

inline void Begin(int stage) {
    if (recording || playing || finished) return;
    const char *play = managed ? nullptr : std::getenv("DC2_LAB_PLAY");
    const char *record = managed ? nullptr : std::getenv("DC2_LAB_RECORD");
    if (!playback.empty() || (play && *play)) {
        input.imbue(std::locale::classic());
        input.open(managed ? playback : PathsFromUtf8(play));
        playing = input.is_open();
        if (!playing) return Stop(true);
    } else if (!capture.empty() || (record && *record)) {
        output.imbue(std::locale::classic());
        output.open(managed ? capture : PathsFromUtf8(record));
        recording = output.is_open();
        if (!recording) return Stop(true);
        output << std::setprecision(9);
    } else return;
    int version = 1, seed = 1234, start = stage;
    Sample('D', version, seed, start);
    if (version != 1 || seed != 1234 || start != stage || finished) {
        failed = true;
        finished = true;
    }
}

inline void Pad() {
    if ((!recording && !playing) || finished) return;
    auto p = InputGetPad(0);
    int lx=p.left_x, ly=p.left_y, rx=p.right_x, ry=p.right_y, x=p.look_left_x, y=p.look_left_y;
    bool precise = p.movement.has_value();
    auto v = p.movement.value_or(InputMovementStick{});
    Sample('P',p.connected,p.buttons,lx,ly,rx,ry,p.keyboard_left,x,y,precise,v.x,v.y);
    if (finished) return;
    ++tick;
    if (recording && tick % 60 == 0) output.flush();
    if (!playing) return;
    for (int axis : {lx,ly,rx,ry,x,y}) if (axis < 0 || axis > 255) return Stop(true);
    if (!(std::abs(v.x) <= 1.001f && std::abs(v.y) <= 1.001f)) return Stop(true);
    p.left_x=lx; p.left_y=ly; p.right_x=rx; p.right_y=ry;
    p.look_left_x=x; p.look_left_y=y; p.stick_dpad=0;
    p.movement.reset();
    if (precise) p.movement=v;
    InputSetOverride(0,&p);
}

inline void Latch() {
    if (!playing && !recording) return;
    look = InputGetMouseLook();
    Sample('L',look.yaw,look.pitch,look.zoom,look.zoom_reset);
}
inline InputMenuMouse Menu() {
    auto m=InputTakeMenuMouse();
    Sample('M',m.dx,m.dy,m.wheel,m.buttons);
    return m;
}
inline void Checkpoint(int stage, int wave, int live, const float *pos) {
    if ((!playing && !recording) || finished) return;
    if (fields++ % 60) return;
    int a=stage,b=wave,c=live;
    float x=pos[0],y=pos[1],z=pos[2];
    Sample('C',a,b,c,x,y,z);
    if (playing && !finished && (a!=stage || b!=wave || c!=live ||
        std::abs(x-pos[0])>1 || std::abs(y-pos[1])>1 || std::abs(z-pos[2])>1)) {
        std::fprintf(stderr,"lab expected stage=%d wave=%d live=%d pos=%.2f,%.2f,%.2f actual=%d,%d,%d %.2f,%.2f,%.2f\n",
            a,b,c,x,y,z,stage,wave,live,pos[0],pos[1],pos[2]);
        Stop(true);
    }
}
} // namespace dungeon_lab::tape
