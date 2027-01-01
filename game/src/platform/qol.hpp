#pragma once
#include <string>
#include <map>
#include <utility>
#include <vector>
class CUserDataManager;
namespace qol {
void Line(std::string text, int row);
void DrawGoals(CUserDataManager &user);
bool Locked(int item);
bool Favorite(int item);
bool ToggleMark(int item, bool lock);
void PinRecipe(int product, int count, const std::map<int, int> &materials);
void ResetRoutes();
bool Pinned(int product, int count);
void Label(std::string text, int x, int y, int width, bool highlight = false);
}
