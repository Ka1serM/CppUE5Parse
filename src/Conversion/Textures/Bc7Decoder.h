#pragma once

#include <cstddef>
#include <cstdint>

namespace ue5parse::conversion {

void decodeBc7(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);

}
