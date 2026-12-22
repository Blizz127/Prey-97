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

  // A 4x2 texture with all three sizes. Pixels start where the offsets say.
  std::string tex4 = std::string("\x04\x02\x03\x00", 4) + std::string("\x0a\x00\x12\x00\x14\x00", 6) + "abcdefgh" + "ij" + "k";
  auto writeWad = [&](const std::string& lump) {
    std::string wad = "IWAD";
    put32(wad, 2);
    put32(wad, uint32_t(12 + lump.size()));
    wad += lump;
    for (auto [type, name] : {std::pair<uint32_t, const char*>{0x0b, "PANEL\0\0\0"}, {0x08, "NOTATEX\0"}}) {
      put32(wad, 12);
      put32(wad, uint32_t(lump.size()));
      put32(wad, type);
      wad += std::string(name, 8);
    }
    std::ofstream(dir / "T.WAD", std::ios::binary) << wad;
  };
  writeWad(tex4);
  auto tex = loadWad((dir / "T.WAD").string());
  CHECK(tex.size() == 1 && tex.count("PANEL"));
  CHECK(tex["PANEL"].w == 4 && tex["PANEL"].h == 2 && tex["PANEL"].px[0] == 'a' && tex["PANEL"].px[7] == 'h');
  CHECK(tex["PANEL"].mips.size() == 2 && tex["PANEL"].mips[0][1] == 'j' && tex["PANEL"].mips[1][0] == 'k');
  writeWad(tex4.substr(0, tex4.size() - 1));
  CHECK_THROWS(loadWad((dir / "T.WAD").string()), "cut short");

  // One cell with one corner and one two-cornered face, one list, one light map.
  std::string bin;
  auto putDouble = [&](double v) { bin.append(reinterpret_cast<const char*>(&v), 8); };
  for (uint32_t v : {1u, 1u, 0u, 1u}) put32(bin, v);
  bin += std::string(24, '\1');
  for (uint32_t v : {1u, 2u, 0u, 0u}) put32(bin, v);
  put32(bin, 3); bin += "abc";
  put32(bin, 0);
  put32(bin, 1); put32(bin, 9);
  put32(bin, 1); put32(bin, 7);
  for (double v : {-16.0, 16.0, 0.0, 16.0}) putDouble(v);
  put32(bin, 3); put32(bin, 2); bin += "uvwxyz";
  std::ofstream(dir / "T.BIN", std::ios::binary) << bin;
  auto binary = loadBinary((dir / "T.BIN").string());
  auto shades = binary.shades;
  CHECK(binary.blocks.size() == 1 && binary.blocks[0].size() == 1 && binary.blocks[0][0] == 9);
  CHECK(shades.size() == 1 && shades.count(7) && shades[7].u0 == -16 && shades[7].v1 == 16);
  CHECK(shades[7].w == 3 && shades[7].h == 2 && shades[7].light[5] == 'z');
  std::ofstream(dir / "T.BIN", std::ios::binary) << bin + "!";
  CHECK_THROWS(loadBinary((dir / "T.BIN").string()), "unread");
  std::ofstream(dir / "T.BIN", std::ios::binary) << bin.substr(0, bin.size() - 1);
  CHECK_THROWS(loadBinary((dir / "T.BIN").string()), "cut short");

  Shade corners{0, 0, 0, 0, 3, 2, {8, 16, 255, 24, 48, 255}};
  CHECK(blockLight(corners, 0, 0) == 3 && blockLight(corners, 1, 0) == (16 + 255 + 48 + 255) / 32);
  CHECK(levelEnd(0) > 20454 && levelEnd(0) < 20455 && levelEnd(3) == 8 * levelEnd(0));

  std::vector<float> frame(38);
  frame[24] = 5; frame[25] = 6; frame[26] = 7;  // position
  frame[7] = -1;                                // down
  std::ofstream(dir / "T.DMO", std::ios::binary).write(reinterpret_cast<const char*>(frame.data()), 152);
  auto demo = loadDemo((dir / "T.DMO").string());
  CHECK(demo.size() == 1 && demo[0].eye.x == 5 && demo[0].eye.y == -7 && demo[0].eye.z == 6 && demo[0].down.z == -1);

  // Component tables of different lengths, then a vertex list indexing them, as DEMO4 does.
  const std::string head = "viewpoint 1 2 3\nviewangle 90\nxcomponents 3\n0\n-5\n5\nycomponents 2\n0\n7\n"
                           "zcomponents 1\n4\n";
  std::ofstream(dir / "T.BSP") << head << "numverts 3\n0 0 0\n1 1 0\n2 0 0\nnumpolys 2\n"
                                  "polygon 0\nverts 0 1 2\ntname PANEL\ntu 64 0 0\ntv 0 0 64\nto 1 2 3\npolygon 5\nverts 2 1 0\n";
  Bsp b = load((dir / "T.BSP").string());
  // Loaded Z-up: file (x, y, z) becomes (x, -z, y).
  CHECK(b.x.size() == 3 && b.x[1] == -5 && b.y[1] == -4 && b.z[1] == 7);
  CHECK(b.camera.x == 1 && b.camera.y == -3 && b.camera.z == 2);
  CHECK(b.polys.size() == 2 && b.polys[0].tex == "PANEL" && b.polys[1].v[0] == 2);
  CHECK(b.polys[1].id == 5 && b.polys[0].tu.x == 64 && b.polys[0].tv.y == -64 && b.polys[0].to.z == 2);
  std::ofstream(dir / "BAD.BSP") << head << "numverts 1\n0 2 0\n";
  CHECK_THROWS(load((dir / "BAD.BSP").string()), "bad vertex");
  std::ofstream(dir / "BAD.BSP") << head << "numverts 2\n0 0 0\n";
  CHECK_THROWS(load((dir / "BAD.BSP").string()), "short");
  std::ofstream(dir / "BAD.BSP") << head << "numverts 1\n0 0 0\npolygon 0\nverts 0 0 1\n";
  CHECK_THROWS(load((dir / "BAD.BSP").string()), "out of range");
  CHECK_THROWS(load((dir / "missing").string()), "cannot open");
  fs::remove_all(dir);

  if (const char* root = std::getenv("PREY_ASSET_ROOT")) {
    try {
      auto original = loadPrototype95(root);
      CHECK(original.bsp.polys.size() == 2352);
      CHECK(original.bsp.x.size() == 3285);
      CHECK(original.textures.size() == 98);
      CHECK(original.shades.size() == 2352);
      CHECK(original.bsp.nodes.size() == 2471 && original.blocks.size() == 676);
      // Brightness row 16 leaves nearly every colour alone, which a misplaced table would not.
      int same = 0;
      for (int i = 0; i < 256; ++i) same += original.colormap[size_t(16 * 256 + i)] == i;
      CHECK(same > 240);
      // Every polygon must lie inside its light map.
      int outside = 0;
      for (const Poly& p : original.bsp.polys)
        for (int id : p.v) {
          double u, v;
          original.uv(p, {original.bsp.x[size_t(id)], original.bsp.y[size_t(id)], original.bsp.z[size_t(id)]}, u, v);
          const Shade& s = original.shades.at(p.id);
          outside += u < -0.1 || v < -0.1 || u > (s.w - 1) * 16 + 0.1 || v > (s.h - 1) * 16 + 0.1;
        }
      CHECK(outside == 0);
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
