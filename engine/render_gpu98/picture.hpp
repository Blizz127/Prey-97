// Pictures from files: BMP (8 or 24 bits) and TGA (24 or 32 bits), with or without run lengths.
#pragma once
#include <cstdint>
#include <string>
#include <vector>

namespace prey {

struct Picture {
  int w{}, h{};
  std::vector<uint8_t> rgba;  // from the top left
};

// Throws std::runtime_error if the file is missing, damaged or of another kind.
Picture loadPicture(const std::string& path);
Picture decodePicture(const std::vector<uint8_t>& file, const std::string& name);
// To size x size. Both pictures are taken to repeat.
std::vector<uint8_t> resizeTile(const Picture& p, int size, float gain = 1);

}  // namespace prey
