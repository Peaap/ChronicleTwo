#pragma once

#include "ui/layout.hpp"
#include "userdata.hpp"
#include <array>
#include <cstdint>
#include <vector>

class CShop;
struct MenuMouseSample;

namespace bulk_sale {
using dc2::ui::Rect;

struct Line {
    int slot, available, quantity, price;
    std::array<unsigned char, sizeof(CGameDataUsed)> original;
};
struct Cart {
    std::vector<Line> lines;
    int selected = 0, top = 0;
    bool reviewing = false;
    bool confirming = false;
    bool yes = false;

    int Index(int slot) const;
    int64_t Total() const;
    bool Toggle(CUserDataManager &user, CShop &shop, int slot);
    bool Commit(CUserDataManager &user, CShop &shop);
    void Select(int index);
    void Adjust(int delta);
};
inline Cart cart;
inline Rect markButton{}, reviewButton{};
inline constexpr int visible = 8;
inline constexpr Rect action{85, 352, 164, 29}, back{263, 352, 164, 29};
inline constexpr Rect Row(int i) { return {85, 89 + 28 * i, 342, 27}; }
inline constexpr Rect Minus(int i) { return {266, Row(i).y, 25, 27}; }
inline constexpr Rect Plus(int i) { return {328, Row(i).y, 25, 27}; }

void DrawReview();
} // namespace bulk_sale
