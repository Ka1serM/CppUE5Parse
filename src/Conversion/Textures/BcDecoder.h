#pragma once

#include <cstddef>
#include <cstdint>

namespace ue5parse::conversion {

void decodeBc1(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeBc2(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeBc3(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeBc4(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeBc5(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeAtcRgb(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeAtcRgbaExplicit(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);
void decodeAtcRgbaInterpolated(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba);

}
