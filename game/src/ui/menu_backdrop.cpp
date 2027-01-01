#include "ui/menu_backdrop.hpp"

#ifdef KZ_PORT_RASTER_ONLY
#include <nlohmann/json.hpp>

#include <array>
#include <cstdio>
#include <fstream>
#include <stdexcept>
#include <utility>
#include <vector>

#include "platform/imagefile.hpp"
#include "platform/paths.hpp"

namespace dc2::ui {
namespace {
gfx::TextureHandle          texture = gfx::kNullTexture;
gfx::TextureHandle          itemTexture = gfx::kNullTexture;
gfx::TextureHandle          invention = gfx::kNullTexture;
std::array<BackdropCrop, 5> crops{};

void Upload(gfx::TextureHandle &handle, const std::vector<uint8_t> &pixels) {
    handle = gfx::CreateTexture({.width = BackdropWidth, .height = BackdropHeight});
    if (handle == gfx::kNullTexture ||
        !gfx::UpdateTextureNow(handle, 0, 0, 0, BackdropWidth, BackdropHeight, pixels.data())) {
        throw std::runtime_error("menu backdrop upload failed");
    }
}
} // namespace

void LoadMenuBackdrop() {
    if (texture != gfx::kNullTexture) {
        return;
    }
    try {
        const auto           dir = PathsExecutable().parent_path() / "ui";
        std::ifstream        file(dir / "menu-backdrop.json");
        const auto           document = nlohmann::json::parse(file);
        constexpr std::array names{"main", "character", "invention", "options", "help"};
        for (size_t i = 0; i < names.size(); ++i) {
            const auto rect = document.at(names[i]).get<std::array<float, 4>>();
            const auto [x, y, w, h] = rect;
            if (!(x >= 0 && y >= 0 && w > 0 && h > 0 && x + w <= BackdropWidth && y + h <= BackdropHeight)) {
                throw std::runtime_error("invalid menu backdrop crop");
            }
            crops[i] = {x, y, w, h};
        }
        int                  width{}, height{};
        std::vector<uint8_t> pixels;
        if (!imagefile::LoadPng(dir / "menu-backdrop.png", width, height, pixels) ||
            width != BackdropWidth || height != BackdropHeight) {
            throw std::runtime_error("expected a 1512 x 1500 RGBA menu-backdrop.png");
        }
        Upload(texture, pixels);
        // The ultrawide Main/Item view also reveals the neighbouring Character
        // artwork. Give its unused portrait sockets the Item lens backing colour.
        // Preserve the alpha of the active scene/character lens to their right.
        const auto                        portraits = MenuBackdropCrop(BackdropPage::Character);
        constexpr std::array<unsigned, 3> backing{40, 29, 42};
        for (int y = static_cast<int>(portraits.y); y < portraits.y + portraits.h; ++y) {
            for (int x = static_cast<int>(portraits.x); x < portraits.x + portraits.w; ++x) {
                auto          *rgba = pixels.data() + 4 * (y * width + x);
                const unsigned alpha = rgba[3];
                if (alpha == 255) {
                    continue;
                }
                for (size_t c = 0; c < backing.size(); ++c) {
                    rgba[c] = (rgba[c] * alpha + backing[c] * (255 - alpha) + 127) / 255;
                }
                rgba[3] = 255;
            }
        }
        Upload(itemTexture, pixels);
        // Optional interface atlas. Keep the original forms available on an incomplete install.
        if (imagefile::LoadPng(dir / "invention.png", width, height, pixels) && width == 1344 && height == 1512) {
            invention = gfx::CreateTexture({.width = 1344, .height = 1512});
            if (invention != gfx::kNullTexture &&
                !gfx::UpdateTextureNow(invention, 0, 0, 0, width, height, pixels.data()))
                gfx::DestroyTexture(std::exchange(invention, gfx::kNullTexture));
        }
    } catch (const std::exception &e) {
        ReleaseMenuBackdrop();
        std::fprintf(stderr, "menu backdrop: %s\n", e.what());
    }
}

gfx::TextureHandle InventionTexture() { return invention; }

void ReleaseMenuBackdrop() {
    if (invention != gfx::kNullTexture)
        gfx::DestroyTexture(std::exchange(invention, gfx::kNullTexture));
    if (itemTexture != gfx::kNullTexture) {
        gfx::DestroyTexture(std::exchange(itemTexture, gfx::kNullTexture));
    }
    if (texture != gfx::kNullTexture) {
        gfx::DestroyTexture(std::exchange(texture, gfx::kNullTexture));
    }
}

gfx::TextureHandle MenuBackdropTexture(BackdropPage page) { return page == BackdropPage::Main ? itemTexture : texture; }

BackdropCrop MenuBackdropCrop(BackdropPage page) { return crops[static_cast<size_t>(page)]; }
} // namespace dc2::ui
#endif
