#pragma once

#include <algorithm>
#include <cmath>

namespace dc2::physics {
struct Point {
    float x, y, z;
    explicit Point(const float *v) : x(v[0]), y(v[1]), z(v[2]) {}
    Point(float a, float b, float c) : x(a), y(b), z(c) {}
    Point operator+(Point v) const { return {x + v.x, y + v.y, z + v.z}; }
    Point operator-(Point v) const { return {x - v.x, y - v.y, z - v.z}; }
    Point operator*(float k) const { return {x * k, y * k, z * k}; }
    float dot(Point v) const { return x*v.x + y*v.y + z*v.z; }
    float squared() const { return dot(*this); }
    void store(float *out) const {
        out[0] = x;
        out[1] = y;
        out[2] = z;
        out[3] = 1;
    }
};

inline Point Closest(Point a, Point b, Point p) {
    const Point edge = b - a;
    const float length2 = edge.squared();
    return length2 > 0 ? a + edge * std::clamp((p - a).dot(edge) / length2, 0.f, 1.f) : a;
}

// A moving blade is a segment with two independently moving endpoints.
// At mid-time no point can travel farther than half the larger endpoint
// displacement to either end of the interval. Reject whole intervals using
// that bound, then refine only near contact. Never hit on a bound alone.
inline bool Blade(Point a, Point b, Point c, Point d, Point target, float radius,
                  float *contact, int depth = 0) {
    const Point left = (a + c) * .5f, right = (b + d) * .5f;
    const Point nearest = Closest(left, right, target);
    const float distance2 = (nearest - target).squared();
    if (distance2 <= radius * radius) {
        nearest.store(contact);
        return true;
    }
    const float travel2 = std::max((a - left).squared(), (b - right).squared());
    if (depth >= 10 || travel2 < 1.e-6f) return false;
    const float reach = radius + std::sqrt(travel2);
    if (!(distance2 <= reach * reach)) return false;
    return Blade(a, b, left, right, target, radius, contact, depth + 1) ||
           Blade(left, right, c, d, target, radius, contact, depth + 1);
}

inline bool Trail(const float *oldA, const float *oldB, const float *a, const float *b,
                  const float *p, float radius, float *contact) {
    if (!(radius >= 0)) return false;
    // Broad phase includes the entire trajectory, including the tip.
    for (int i = 0; i < 3; ++i) {
        if (p[i] < std::min({oldA[i], oldB[i], a[i], b[i]}) - radius ||
            p[i] > std::max({oldA[i], oldB[i], a[i], b[i]}) + radius) return false;
    }
    const Point target(p);
    for (Point nearest : {Closest(Point(oldA), Point(a), target),
                          Closest(Point(oldB), Point(b), target)}) {
        if ((nearest - target).squared() <= radius * radius) {
            nearest.store(contact);
            return true;
        }
    }
    return Blade(Point(oldA), Point(oldB), Point(a), Point(b), target, radius, contact);
}

template<class Box>
void FlightBounds(Box &box, const float *start, const float *end, float padding) {
    for (int i = 0; i < 3; ++i) {
        box.min[i] = std::min(start[i], end[i]) - padding;
        box.max[i] = std::max(start[i], end[i]) + padding;
    }
    box.min[3] = box.max[3] = 1;
}
} // namespace dc2::physics
