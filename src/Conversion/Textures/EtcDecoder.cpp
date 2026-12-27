#include "Conversion/Textures/EtcDecoder.h"

#include <algorithm>
#include <array>
#include <cstdint>

#include "Conversion/Textures/Rgba8Blocks.h"

namespace ue5parse::conversion {

namespace {

using Color = std::array<int, 3>;
using EacValues = std::array<int, 16>;

constexpr int modifierTables[8][2] = {{2, 8}, {5, 17}, {9, 29}, {13, 42}, {18, 60}, {24, 80}, {33, 106}, {47, 183}};
constexpr int paintDistances[8] = {3, 6, 11, 16, 23, 32, 41, 64};
constexpr std::int16_t eacModifiers[16][8] = {
    {-3, -6, -9, -15, 2, 5, 8, 14}, {-3, -7, -10, -13, 2, 6, 9, 12}, {-2, -5, -8, -13, 1, 4, 7, 12}, {-2, -4, -6, -13, 1, 3, 5, 12},
    {-3, -6, -8, -12, 2, 5, 7, 11}, {-3, -7, -9, -11, 2, 6, 8, 10},  {-4, -7, -8, -11, 3, 6, 7, 10}, {-3, -5, -8, -11, 2, 4, 7, 10},
    {-2, -6, -8, -10, 1, 5, 7, 9},  {-2, -5, -8, -10, 1, 4, 7, 9},   {-2, -4, -8, -10, 1, 3, 7, 9},  {-2, -5, -7, -10, 1, 4, 6, 9},
    {-3, -4, -7, -10, 2, 3, 6, 9},  {-1, -2, -3, -10, 0, 1, 2, 9},   {-4, -6, -8, -9, 3, 5, 7, 8},   {-3, -5, -7, -9, 2, 4, 6, 8},
};

std::uint64_t loadBigEndian(const std::byte* source) {
    std::uint64_t value = 0;
    for (int i = 0; i < 8; i++)
        value = value << 8 | std::to_integer<std::uint64_t>(source[i]);
    return value;
}

int bits(std::uint64_t block, int high, int low) {
    return static_cast<int>((block >> low) & ((1ull << (high - low + 1)) - 1));
}

int extend4(int value) {
    return value * 17;
}

int extend5(int value) {
    return value << 3 | value >> 2;
}

int extend6(int value) {
    return value << 2 | value >> 4;
}

int extend7(int value) {
    return value << 1 | value >> 6;
}

int signExtend3(int value) {
    return value >= 4 ? value - 8 : value;
}

int clampByte(int value) {
    return std::clamp(value, 0, 255);
}

Color offset(const Color& color, int distance) {
    return {clampByte(color[0] + distance), clampByte(color[1] + distance), clampByte(color[2] + distance)};
}

std::uint32_t packOpaque(const Color& color) {
    return 0xff000000u | static_cast<std::uint32_t>(color[2]) << 16 | static_cast<std::uint32_t>(color[1]) << 8 | static_cast<std::uint32_t>(color[0]);
}

using Palette = std::array<std::uint32_t, 4>;

simde__m256i selectColors(const Palette& palette, simde__m256i indices) {
    const simde__m256i colors = simde_mm256_broadcastsi128_si256(simde_mm_loadu_si128(palette.data()));
    return simde_mm256_castps_si256(simde_mm256_permutevar_ps(simde_mm256_castsi256_ps(colors), indices));
}

//! The pixel indices run down the columns: the high bits of all pixels are in bits 31 to 16, the low bits in bits 15 to 0.
Rgba8Block getPixelIndices(std::uint64_t block) {
    const simde__m256i bits = simde_mm256_set1_epi32(static_cast<int>(static_cast<std::uint32_t>(block)));
    const auto gather = [&](simde__m256i positions) {
        const simde__m256i low = simde_mm256_and_si256(simde_mm256_srlv_epi32(bits, positions), simde_mm256_set1_epi32(1));
        const simde__m256i high = simde_mm256_srlv_epi32(bits, simde_mm256_add_epi32(positions, simde_mm256_set1_epi32(15)));
        return simde_mm256_or_si256(low, simde_mm256_and_si256(high, simde_mm256_set1_epi32(2)));
    };
    return {gather(simde_mm256_setr_epi32(0, 4, 8, 12, 1, 5, 9, 13)), gather(simde_mm256_setr_epi32(2, 6, 10, 14, 3, 7, 11, 15))};
}

Palette buildSubblockPalette(const Color& base, int table) {
    const int small = modifierTables[table][0];
    const int large = modifierTables[table][1];
    return {packOpaque(offset(base, small)), packOpaque(offset(base, large)), packOpaque(offset(base, -small)), packOpaque(offset(base, -large))};
}

Rgba8Block decodeSubblocks(std::uint64_t block, const Color& first, const Color& second) {
    const Palette firstPalette = buildSubblockPalette(first, bits(block, 39, 37));
    const Palette secondPalette = buildSubblockPalette(second, bits(block, 36, 34));
    const Rgba8Block indices = getPixelIndices(block);
    const bool flip = bits(block, 32, 32) != 0;
    if (flip)
        return {selectColors(firstPalette, indices.topRows), selectColors(secondPalette, indices.bottomRows)};
    constexpr int rightColumns = 0b11001100;
    return {simde_mm256_blend_epi32(selectColors(firstPalette, indices.topRows), selectColors(secondPalette, indices.topRows), rightColumns),
            simde_mm256_blend_epi32(selectColors(firstPalette, indices.bottomRows), selectColors(secondPalette, indices.bottomRows), rightColumns)};
}

Rgba8Block decodePaintColors(std::uint64_t block, const std::array<Color, 4>& paint) {
    const Palette palette{packOpaque(paint[0]), packOpaque(paint[1]), packOpaque(paint[2]), packOpaque(paint[3])};
    const Rgba8Block indices = getPixelIndices(block);
    return {selectColors(palette, indices.topRows), selectColors(palette, indices.bottomRows)};
}

Rgba8Block decodeT(std::uint64_t block) {
    const Color first{extend4(bits(block, 60, 59) << 2 | bits(block, 57, 56)), extend4(bits(block, 55, 52)), extend4(bits(block, 51, 48))};
    const Color second{extend4(bits(block, 47, 44)), extend4(bits(block, 43, 40)), extend4(bits(block, 39, 36))};
    const int distance = paintDistances[bits(block, 35, 34) << 1 | bits(block, 32, 32)];
    return decodePaintColors(block, {first, offset(second, distance), second, offset(second, -distance)});
}

Rgba8Block decodeH(std::uint64_t block) {
    const int red1 = bits(block, 62, 59);
    const int green1 = bits(block, 58, 56) << 1 | bits(block, 52, 52);
    const int blue1 = bits(block, 51, 51) << 3 | bits(block, 49, 47);
    const int red2 = bits(block, 46, 43);
    const int green2 = bits(block, 42, 39);
    const int blue2 = bits(block, 38, 35);
    const int order = (red1 << 8 | green1 << 4 | blue1) >= (red2 << 8 | green2 << 4 | blue2) ? 1 : 0;
    const int distance = paintDistances[bits(block, 34, 34) << 2 | bits(block, 32, 32) << 1 | order];
    const Color first{extend4(red1), extend4(green1), extend4(blue1)};
    const Color second{extend4(red2), extend4(green2), extend4(blue2)};
    return decodePaintColors(block, {offset(first, distance), offset(first, -distance), offset(second, distance), offset(second, -distance)});
}

Rgba8Block decodePlanar(std::uint64_t block) {
    const Color origin{extend6(bits(block, 62, 57)), extend7(bits(block, 56, 56) << 6 | bits(block, 54, 49)),
                       extend6(bits(block, 48, 48) << 5 | bits(block, 44, 43) << 3 | bits(block, 41, 39))};
    const Color horizontal{extend6(bits(block, 38, 34) << 1 | bits(block, 32, 32)), extend7(bits(block, 31, 25)), extend6(bits(block, 24, 19))};
    const Color vertical{extend6(bits(block, 18, 13)), extend7(bits(block, 12, 6)), extend6(bits(block, 5, 0))};
    const simde__m256i x = simde_mm256_setr_epi32(0, 1, 2, 3, 0, 1, 2, 3);
    const auto decodeRows = [&](simde__m256i y) {
        simde__m256i pixels = simde_mm256_set1_epi32(static_cast<int>(0xff000000u));
        for (int c = 0; c < 3; c++) {
            const simde__m256i alongX = simde_mm256_mullo_epi32(x, simde_mm256_set1_epi32(horizontal[c] - origin[c]));
            const simde__m256i alongY = simde_mm256_mullo_epi32(y, simde_mm256_set1_epi32(vertical[c] - origin[c]));
            const simde__m256i sum = simde_mm256_add_epi32(simde_mm256_add_epi32(alongX, alongY), simde_mm256_set1_epi32(4 * origin[c] + 2));
            const simde__m256i positive = simde_mm256_max_epi32(simde_mm256_srai_epi32(sum, 2), simde_mm256_setzero_si256());
            const simde__m256i value = simde_mm256_min_epi32(positive, simde_mm256_set1_epi32(255));
            pixels = simde_mm256_or_si256(pixels, simde_mm256_sllv_epi32(value, simde_mm256_set1_epi32(c * 8)));
        }
        return pixels;
    };
    return {decodeRows(simde_mm256_setr_epi32(0, 0, 0, 0, 1, 1, 1, 1)), decodeRows(simde_mm256_setr_epi32(2, 2, 2, 2, 3, 3, 3, 3))};
}

//! A differential block whose second red, green or blue base leaves 0 to 31 is a T, H or planar block.
Rgba8Block decodeColorBlock(const std::byte* source) {
    const std::uint64_t block = loadBigEndian(source);
    if (bits(block, 33, 33) == 0) {
        const Color first{extend4(bits(block, 63, 60)), extend4(bits(block, 55, 52)), extend4(bits(block, 47, 44))};
        const Color second{extend4(bits(block, 59, 56)), extend4(bits(block, 51, 48)), extend4(bits(block, 43, 40))};
        return decodeSubblocks(block, first, second);
    }
    const int red = bits(block, 63, 59);
    const int green = bits(block, 55, 51);
    const int blue = bits(block, 47, 43);
    const int red2 = red + signExtend3(bits(block, 58, 56));
    const int green2 = green + signExtend3(bits(block, 50, 48));
    const int blue2 = blue + signExtend3(bits(block, 42, 40));
    if (red2 < 0 || red2 > 31)
        return decodeT(block);
    if (green2 < 0 || green2 > 31)
        return decodeH(block);
    if (blue2 < 0 || blue2 > 31)
        return decodePlanar(block);
    return decodeSubblocks(block, {extend5(red), extend5(green), extend5(blue)}, {extend5(red2), extend5(green2), extend5(blue2)});
}

//! An 11-bit block with multiplier 0 applies the modifiers unscaled.
EacValues decodeEacValues(const std::byte* source) {
    const std::uint64_t block = loadBigEndian(source);
    const int base = bits(block, 63, 56);
    const int multiplier = bits(block, 55, 52);
    const std::int16_t* table = eacModifiers[bits(block, 51, 48)];
    EacValues values;
    for (int x = 0; x < 4; x++)
        for (int y = 0; y < 4; y++) {
            const int low = 45 - (x * 4 + y) * 3;
            const int modifier = table[bits(block, low + 2, low)];
            values[y * 4 + x] = std::clamp(base * 8 + 4 + (multiplier != 0 ? modifier * multiplier * 8 : modifier), 0, 2047);
        }
    return values;
}

Rgba8Block addEacAlpha(const Rgba8Block& colors, const std::byte* source) {
    const std::uint64_t block = loadBigEndian(source);
    const simde__m128i modifiers = simde_mm_loadu_si128(eacModifiers[bits(block, 51, 48)]);
    const simde__m128i scaled = simde_mm_mullo_epi16(modifiers, simde_mm_set1_epi16(static_cast<std::int16_t>(bits(block, 55, 52))));
    const simde__m128i alphas = simde_mm_add_epi16(scaled, simde_mm_set1_epi16(static_cast<std::int16_t>(bits(block, 63, 56))));
    const simde__m256i palette = simde_mm256_broadcastsi128_si256(simde_mm_packus_epi16(alphas, alphas));
    const int left = bits(block, 47, 24);
    const int right = bits(block, 23, 0);
    const simde__m256i columns = simde_mm256_setr_epi32(left, left, right, right, left, left, right, right);
    const auto replaceAlpha = [&](simde__m256i pixels, simde__m256i shifts) {
        const simde__m256i indices = simde_mm256_and_si256(simde_mm256_srlv_epi32(columns, shifts), simde_mm256_set1_epi32(7));
        const simde__m256i alpha = simde_mm256_slli_epi32(simde_mm256_shuffle_epi8(palette, indices), 24);
        return simde_mm256_or_si256(simde_mm256_and_si256(pixels, simde_mm256_set1_epi32(0x00ffffff)), alpha);
    };
    return {replaceAlpha(colors.topRows, simde_mm256_setr_epi32(21, 9, 21, 9, 18, 6, 18, 6)),
            replaceAlpha(colors.bottomRows, simde_mm256_setr_epi32(15, 3, 15, 3, 12, 0, 12, 0))};
}

Rgba8Block decodeColorAlphaBlock(const std::byte* source) {
    return addEacAlpha(decodeColorBlock(source + 8), source);
}

float unorm11(int value) {
    return static_cast<float>(value) / 2047.0f;
}

}

void decodeEtc2Rgb(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<8, decodeColorBlock>(source, sizeX, sizeY, rgba);
}

void decodeEtc2Rgba(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<16, decodeColorAlphaBlock>(source, sizeX, sizeY, rgba);
}

void decodeEacR11(const std::byte* source, float* rgba) {
    const EacValues red = decodeEacValues(source);
    for (int i = 0; i < 16; i++) {
        const float value = unorm11(red[i]);
        rgba[i * 4] = value;
        rgba[i * 4 + 1] = value;
        rgba[i * 4 + 2] = value;
        rgba[i * 4 + 3] = 1.0f;
    }
}

void decodeEacRg11(const std::byte* source, float* rgba) {
    const EacValues red = decodeEacValues(source);
    const EacValues green = decodeEacValues(source + 8);
    for (int i = 0; i < 16; i++) {
        rgba[i * 4] = unorm11(red[i]);
        rgba[i * 4 + 1] = unorm11(green[i]);
        rgba[i * 4 + 2] = 0.0f;
        rgba[i * 4 + 3] = 1.0f;
    }
}

}
