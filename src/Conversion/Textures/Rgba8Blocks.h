#pragma once

#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>

#include <simde/x86/avx2.h>

namespace ue5parse::conversion {

struct Rgba8Block {
    simde__m256i topRows;
    simde__m256i bottomRows;
};

inline void storeRgba8Block(const Rgba8Block& block, std::uint8_t* rgba, std::size_t pitch) {
    simde_mm_storeu_si128(rgba, simde_mm256_castsi256_si128(block.topRows));
    simde_mm_storeu_si128(rgba + pitch, simde_mm256_extracti128_si256(block.topRows, 1));
    simde_mm_storeu_si128(rgba + pitch * 2, simde_mm256_castsi256_si128(block.bottomRows));
    simde_mm_storeu_si128(rgba + pitch * 3, simde_mm256_extracti128_si256(block.bottomRows, 1));
}

template <int BlockBytes, Rgba8Block (*Decode)(const std::byte* source)>
void decodeRgba8Blocks(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    constexpr std::size_t blockPitch = 16;
    const std::size_t pitch = static_cast<std::size_t>(sizeX) * 4;
    for (int y = 0; y < sizeY; y += 4)
        for (int x = 0; x < sizeX; x += 4, source += BlockBytes) {
            const Rgba8Block block = Decode(source);
            std::uint8_t* target = rgba + y * pitch + static_cast<std::size_t>(x) * 4;
            if (x + 4 <= sizeX && y + 4 <= sizeY) {
                storeRgba8Block(block, target, pitch);
                continue;
            }
            std::array<std::uint8_t, blockPitch * 4> pixels;
            storeRgba8Block(block, pixels.data(), blockPitch);
            const int rows = std::min(4, sizeY - y);
            const int columns = std::min(4, sizeX - x);
            for (int row = 0; row < rows; row++)
                std::copy_n(pixels.data() + row * blockPitch, columns * 4, target + row * pitch);
        }
}

}
