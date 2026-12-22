// Runs the soft95 loaders on synthetic files, and on the original 1995 assets
// when PREY_ASSET_ROOT points at them (they are never stored in Git).
#include <cstdlib>
#include <filesystem>

#include "../engine/render_soft95/formats.hpp"
#include "check.hpp"
namespace fs = std::filesystem;

static void put32(std::string& s, uint32_t v) { for (int i = 0; i < 4; ++i) s += char(v >> (8 * i)); }

int main() {
  fs::path dir = fs::temp_directory_path() / "prey_parser_tests";
  fs::create_directories(dir);

  std::string wad = "WAD2";
  put32(wad, 1);
  put32(wad, 12 + 4 + 6);
  wad += std::string("\x03\x00\x02\x00", 4) + "abcdef";
  put32(wad, 12);
  put32(wad, 10);
  put32(wad, 0);
  wad += std::string("PANEL\0\0\0", 8);
  std::ofstream(dir / "T.WAD", std::ios::binary) << wad;
  auto tex = loadWad((dir / "T.WAD").string());
  CHECK(tex.size() == 1 && tex.count("PANEL"));
  CHECK(tex["PANEL"].w == 3 && tex["PANEL"].h == 2 && tex["PANEL"].px[5] == 'f');

  std::ofstream(dir / "T.BSP") << "viewpoint 1 2 3\nviewangle 90\nxcomponents 3\n0\n-5\n5\nycomponents 3\n0\n0\n5\n"
                                  "zcomponents 3\n1\n1\n1\npolygon 0\nverts 0 1 2\ntname PANEL\npolygon 1\nverts 2 1 0\n";
  Bsp b = load((dir / "T.BSP").string());
  CHECK(b.x.size() == 3 && b.x[1] == -5 && b.camera.z == 3);
  CHECK(b.polys.size() == 2 && b.polys[0].tex == "PANEL" && b.polys[1].v[0] == 2);
  CHECK_THROWS(load((dir / "missing").string()), "cannot open");
  fs::remove_all(dir);

  if (const char* root = std::getenv("PREY_ASSET_ROOT")) {
    try {
      auto original = loadPrototype95(root);
      CHECK(original.bsp.polys.size() == 2352);
      CHECK(original.textures.size() == 98);
      CHECK(original.palette.size() == 768 && original.colormap.size() == 8192);
    } catch (const std::exception& e) {
      std::cerr << "[1995-verified] PREY_ASSET_ROOT is unavailable: " << e.what() << "\n";
      return 1;
    }
  } else {
    std::cout << "PREY_ASSET_ROOT not set: original 1995 assets NOT checked\n";
  }
  return finish("soft95 parsers");
}
