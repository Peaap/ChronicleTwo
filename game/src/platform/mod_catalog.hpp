#pragma once
#include "platform/pack_manager.hpp"

namespace dc2::catalog {
struct Offer {
    balance::Package package;
    std::string digest;
    int64_t published;
    uint32_t bytes;
};
struct Source {
    std::filesystem::path local;
    std::string url;
};
struct Transfer {
    std::atomic_bool cancel{false};
    std::atomic_uint32_t received{0};
};
Source Configured();
std::vector<Offer> Parse(const nlohmann::json &doc);
std::vector<Offer> Fetch(const Source &source, Transfer &transfer);
datapacks::manager::Listing Install(const Source &source, const Offer &offer,
    const datapacks::manager::Draft &draft, Transfer &transfer);
}
