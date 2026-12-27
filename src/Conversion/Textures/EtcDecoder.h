#pragma once

#include <cstddef>
#include <cstdint>

namespace ue5parse::conversion {

void decodeEtc2Rgb(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeEtc2Rgba(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeEacR11(const std::byte* source, float* rgba);
void decodeEacRg11(const std::byte* source, float* rgba);

}
