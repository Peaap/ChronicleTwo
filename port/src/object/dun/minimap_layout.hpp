#pragma once

class CMiniMapSymbol;

namespace dc2::ui {
enum class MiniMapView { Dungeon, Spheda, Expanded };
void PlaceMiniMap(CMiniMapSymbol &map, MiniMapView view);
} // namespace dc2::ui
