// [1995-verified] DEMO4 and MACT.WAD for the shared GPU renderer.
#pragma once
#include <string>
#include <vector>

#include "../core/map.hpp"

namespace prey {
Map loadPrototypeMap(const std::string& root);
std::vector<CameraPose> loadPrototypeDemo(const std::string& path);  // one pose per recorded frame
}  // namespace prey
