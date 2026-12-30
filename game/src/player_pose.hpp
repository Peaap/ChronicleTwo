#pragma once

#include <algorithm>
#include <array>
#include <cmath>
#include <string_view>

class CCharacter2;
class mgCFrame;
struct CCPoly;

namespace dc2::pose {
struct Vec {
    float x, y, z;
    Vec operator+(Vec b) const { return {x+b.x,y+b.y,z+b.z}; }
    Vec operator-(Vec b) const { return {x-b.x,y-b.y,z-b.z}; }
    Vec operator*(float k) const { return {x*k,y*k,z*k}; }
    float dot(Vec b) const { return x*b.x+y*b.y+z*b.z; }
    Vec cross(Vec b) const { return {y*b.z-z*b.y,z*b.x-x*b.z,x*b.y-y*b.x}; }
    float length() const { return std::sqrt(dot(*this)); }
    Vec unit() const { const float n=length(); return n>1e-5f ? *this*(1/n) : Vec{}; }
};

// Solve in the plane of the authored knee. Do not stretch a short chain or
// choose a new bend direction when the limb is straight.
inline bool Solve(Vec hip, Vec knee, Vec foot, Vec target, Vec &joint, Vec &end) {
    const float a=(knee-hip).length(), b=(foot-knee).length(), d=(target-hip).length();
    if (!(a>0.01f && b>0.01f && d>0.01f)) return false;
    const Vec forward=(target-hip)*(1/d);
    const Vec bend=(knee-hip)-forward*forward.dot(knee-hip);
    if (!(bend.length()>0.001f)) return false;
    const float reach=std::clamp(d,std::abs(a-b)+0.001f,a+b-0.001f);
    const float along=(a*a-b*b+reach*reach)/(2*reach);
    joint=hip+forward*along+bend.unit()*std::sqrt(std::max(0.f,a*a-along*along));
    end=hip+forward*reach;
    return true;
}

inline float Smooth(float x) {
    x=std::clamp(x,0.f,1.f);
    return x*x*(3-2*x);
}
inline float RunWeight(float speed,float threshold) {
    return Smooth(0.5f+(speed-threshold)/0.3f);
}
inline bool Gait(std::string_view name) { return name=="walk" || name=="run"; }
inline float Ratio(float frame,float start,float end) {
    return end>start ? std::clamp((frame-start)/(end-start),0.f,1.f) : 0.f;
}
inline bool Crossed(float before,float now,float marker) {
    return now<before ? marker>before || marker<=now : marker>before && marker<=now;
}

struct State {
    mgCFrame *root{};
    unsigned tick{};
    float run{}, yaw{}, pitch{};
    float lift[2]{};
    float contact[2]{};
    bool grounded{};
    // Texture animation can run in the deferred draw, after the bones are restored.
    int faceBlock = -1;
    int faceField = -1;
};
inline thread_local State player;
inline bool Focused(int block, int field) {
    return block >= 0 && field >= 0 && block == player.faceBlock && field == player.faceField;
}
inline bool FocusGroup(const char *name) {
    if (!name) return false;
    const std::string_view group(name);
    // Authored angry eyes and mouth. Never guess texture atlas coordinates.
    return group == "\x93\x7b\x82\xe8\x96\xda" || group == "\x93\x7b\x82\xe8\x8c\xfb";
}
void Contacts(CCharacter2 &actor, float before);
void Observe(CCharacter2 &actor, float strength, float threshold, bool grounded,
             CCPoly *polys, int count, int mask, const float *focus);
bool Live(mgCFrame *root);
void Forget(mgCFrame *root);

// Preserve gameplay poses. Draw-time changes never feed an attachment,
// collision query or the next simulation step.
class DrawPose {
    struct Saved {
        mgCFrame *bone;
        int srt;
        alignas(16) float local[4][4];
    };
    std::array<Saved, 11> saved{};
    unsigned used{};
    void Turn(mgCFrame *bone, Vec worldAxis, float radians);
    void Leg(mgCFrame &root, int side, float offset);
public:
    explicit DrawPose(CCharacter2 &actor);
    ~DrawPose();
    DrawPose(const DrawPose &)=delete;
    DrawPose &operator=(const DrawPose &)=delete;
};
} // namespace dc2::pose
