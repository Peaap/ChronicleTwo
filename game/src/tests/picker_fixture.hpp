#pragma once
#include "ui/item_picker.hpp"
#include "menudraw.hpp"
#include "userdata.hpp"

namespace dc::test {
// Install actual occupied entries. A null pointer is an unavailable item.
struct PickerItems {
    picker::Model old = picker::board;
    picker::Page page = picker::page;
    decltype(std::to_array(MenuDrawItemInfo)) previous = std::to_array(MenuDrawItemInfo);
    CGameDataUsed item{};
    explicit PickerItems(int count = 60) {
        item.item_no = 1;
        std::fill_n(MenuDrawItemInfo, std::size(MenuDrawItemInfo), nullptr);
        std::fill_n(MenuDrawItemInfo, count, &item);
        picker::board = {};
    }
    ~PickerItems() {
        std::copy(previous.begin(), previous.end(), MenuDrawItemInfo);
        picker::board = old;
        picker::page = page;
    }
};
}
