// [1995-verified] DEMO4 and MACT.WAD for the shared GPU renderer.
#pragma once
#include <string>
#include <vector>

#include "../core/map.hpp"

namespace prey {
// `exact`: the 1995 game itself. Otherwise the ground for the 1997-98 game: the same map in
// metres, with its solids as brushes.
Map loadPrototypeMap(const std::string& root, bool exact = true);
std::vector<CameraPose> loadPrototypeDemo(const std::string& path);  // one pose per recorded frame
}  // namespace prey
