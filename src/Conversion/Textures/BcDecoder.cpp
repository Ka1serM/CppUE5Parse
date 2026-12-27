#include "Conversion/Textures/BcDecoder.h"

#include <algorithm>
#include <array>
#include <cstring>

#include "Conversion/Textures/Rgba8Blocks.h"

namespace ue5parse::conversion {

namespace {

using Rgb = std::array<int, 3>;
using Palette = std::array<std::uint32_t, 4>;

template <class T>
T load(const std::byte* source) {
    T value;
    std::memcpy(&value, source, sizeof(T));
    return value;
}

std::uint32_t packOpaque(const Rgb& color) {
    return 0xff000000u | static_cast<std::uint32_t>(color[2]) << 16 | static_cast<std::uint32_t>(color[1]) << 8 | static_cast<std::uint32_t>(color[0]);
}

simde__m256i selectColors(simde__m256 palette, std::uint32_t indices) {
    const simde__m256i shifts = simde_mm256_setr_epi32(0, 2, 4, 6, 8, 10, 12, 14);
    const simde__m256i selectors = simde_mm256_srlv_epi32(simde_mm256_set1_epi32(static_cast<int>(indices)), shifts);
    return simde_mm256_castps_si256(simde_mm256_permutevar_ps(palette, selectors));
}

Rgba8Block selectColorBlock(const Palette& colors, std::uint32_t indices) {
    const simde__m128i row = simde_mm_loadu_si128(colors.data());
    const simde__m256 palette = simde_mm256_castsi256_ps(simde_mm256_broadcastsi128_si256(row));
    return {selectColors(palette, indices), selectColors(palette, indices >> 16)};
}

Rgb unpack565(std::uint16_t color) {
    return {color >> 11, (color >> 5) & 63, color & 31};
}

std::uint32_t expand565(const Rgb& color) {
    return packOpaque({(color[0] * 527 + 23) >> 6, (color[1] * 259 + 33) >> 6, (color[2] * 527 + 23) >> 6});
}

std::uint32_t mixThird(const Rgb& near, const Rgb& far) {
    return packOpaque({((2 * near[0] + far[0]) * 351 + 61) >> 7, ((2 * near[1] + far[1]) * 2763 + 1039) >> 11, ((2 * near[2] + far[2]) * 351 + 61) >> 7});
}

std::uint32_t mixHalf(const Rgb& first, const Rgb& second) {
    return packOpaque({((first[0] + second[0]) * 1053 + 125) >> 8, ((first[1] + second[1]) * 4145 + 1019) >> 11, ((first[2] + second[2]) * 1053 + 125) >> 8});
}

//! Only a BC1 block whose first color is not above the second has a transparent fourth color; BC2 and BC3 ignore the order.
template <bool HasTransparentColor>
Rgba8Block decodeColors(const std::byte* source) {
    const auto first = load<std::uint16_t>(source);
    const auto second = load<std::uint16_t>(source + 2);
    const Rgb color0 = unpack565(first);
    const Rgb color1 = unpack565(second);
    Palette palette{expand565(color0), expand565(color1), 0, 0};
    if (HasTransparentColor && first <= second) {
        palette[2] = mixHalf(color0, color1);
    } else {
        palette[2] = mixThird(color0, color1);
        palette[3] = mixThird(color1, color0);
    }
    return selectColorBlock(palette, load<std::uint32_t>(source + 4));
}

int expand5(int value) {
    return value << 3 | value >> 2;
}

int expand6(int value) {
    return value << 2 | value >> 4;
}

Rgb mixAtcColors(const Rgb& first, const Rgb& second, int firstWeight) {
    Rgb mixed;
    for (int c = 0; c < 3; c++)
        mixed[c] = (first[c] * firstWeight + second[c] * (8 - firstWeight)) / 8;
    return mixed;
}

//! An ATC block whose first color sets bit 15 holds black, the first color minus a quarter of the second, the first color and the second color.
Rgba8Block decodeAtcColors(const std::byte* source) {
    const auto first = load<std::uint16_t>(source);
    const auto second = load<std::uint16_t>(source + 2);
    const Rgb color0{expand5((first >> 10) & 31), expand5((first >> 5) & 31), expand5(first & 31)};
    const Rgb color3{expand5((second >> 11) & 31), expand6((second >> 5) & 63), expand5(second & 31)};
    std::array<Rgb, 4> colors{color0, mixAtcColors(color0, color3, 5), mixAtcColors(color0, color3, 3), color3};
    if ((first & 0x8000) != 0) {
        colors = {Rgb{}, color0, color0, color3};
        for (int c = 0; c < 3; c++)
            colors[1][c] = std::max(color0[c] - color3[c] / 4, 0);
    }
    return selectColorBlock({packOpaque(colors[0]), packOpaque(colors[1]), packOpaque(colors[2]), packOpaque(colors[3])}, load<std::uint32_t>(source + 4));
}

struct RampWeights {
    std::array<std::int16_t, 8> first;
    std::array<std::int16_t, 8> second;
    std::array<std::int16_t, 8> constant;
    std::int16_t reciprocal;
};

constexpr RampWeights sevenSteps{{7, 0, 6, 5, 4, 3, 2, 1}, {0, 7, 1, 2, 3, 4, 5, 6}, {}, 9363};
constexpr RampWeights fiveSteps{{5, 0, 4, 3, 2, 1, 0, 0}, {0, 5, 1, 2, 3, 4, 0, 0}, {0, 0, 0, 0, 0, 0, 0, 255}, 13108};

simde__m256i buildRamp(int first, int second) {
    const RampWeights& weights = first > second ? sevenSteps : fiveSteps;
    const simde__m128i firstPart = simde_mm_mullo_epi16(simde_mm_set1_epi16(static_cast<std::int16_t>(first)), simde_mm_loadu_si128(weights.first.data()));
    const simde__m128i secondPart = simde_mm_mullo_epi16(simde_mm_set1_epi16(static_cast<std::int16_t>(second)), simde_mm_loadu_si128(weights.second.data()));
    const simde__m128i steps = simde_mm_mulhi_epu16(simde_mm_add_epi16(firstPart, secondPart), simde_mm_set1_epi16(weights.reciprocal));
    const simde__m128i values = simde_mm_or_si128(steps, simde_mm_loadu_si128(weights.constant.data()));
    return simde_mm256_broadcastsi128_si256(simde_mm_packus_epi16(values, values));
}

simde__m256i selectRampValues(simde__m256i ramp, std::uint32_t indices) {
    const simde__m256i shifts = simde_mm256_setr_epi32(0, 3, 6, 9, 12, 15, 18, 21);
    const simde__m256i shifted = simde_mm256_srlv_epi32(simde_mm256_set1_epi32(static_cast<int>(indices)), shifts);
    const simde__m256i selectors = simde_mm256_and_si256(shifted, simde_mm256_set1_epi32(7));
    return simde_mm256_shuffle_epi8(ramp, simde_mm256_or_si256(selectors, simde_mm256_set1_epi32(static_cast<int>(0x80808000u))));
}

Rgba8Block decodeRampChannel(const std::byte* source) {
    const auto bits = load<std::uint64_t>(source);
    const simde__m256i ramp = buildRamp(static_cast<int>(bits & 0xff), static_cast<int>((bits >> 8) & 0xff));
    return {selectRampValues(ramp, static_cast<std::uint32_t>(bits >> 16)), selectRampValues(ramp, static_cast<std::uint32_t>(bits >> 40))};
}

simde__m256i expandExplicitAlpha(std::uint32_t alphas) {
    const simde__m256i shifts = simde_mm256_setr_epi32(28, 24, 20, 16, 12, 8, 4, 0);
    const simde__m256i shifted = simde_mm256_sllv_epi32(simde_mm256_set1_epi32(static_cast<int>(alphas)), shifts);
    const simde__m256i high = simde_mm256_and_si256(shifted, simde_mm256_set1_epi32(static_cast<int>(0xf0000000u)));
    return simde_mm256_or_si256(high, simde_mm256_srli_epi32(high, 4));
}

simde__m256i replaceAlpha(simde__m256i colors, simde__m256i alphas) {
    return simde_mm256_or_si256(simde_mm256_and_si256(colors, simde_mm256_set1_epi32(0x00ffffff)), alphas);
}

Rgba8Block addExplicitAlpha(const Rgba8Block& colors, const std::byte* source) {
    return {replaceAlpha(colors.topRows, expandExplicitAlpha(load<std::uint32_t>(source))),
            replaceAlpha(colors.bottomRows, expandExplicitAlpha(load<std::uint32_t>(source + 4)))};
}

Rgba8Block addRampAlpha(const Rgba8Block& colors, const std::byte* source) {
    const Rgba8Block alphas = decodeRampChannel(source);
    return {replaceAlpha(colors.topRows, simde_mm256_slli_epi32(alphas.topRows, 24)),
            replaceAlpha(colors.bottomRows, simde_mm256_slli_epi32(alphas.bottomRows, 24))};
}

simde__m256i spreadGray(simde__m256i values) {
    const simde__m256i spread = simde_mm256_broadcastsi128_si256(simde_mm_setr_epi8(0, 0, 0, -1, 4, 4, 4, -1, 8, 8, 8, -1, 12, 12, 12, -1));
    return simde_mm256_or_si256(simde_mm256_shuffle_epi8(values, spread), simde_mm256_set1_epi32(static_cast<int>(0xff000000u)));
}

simde__m256i joinRedGreen(simde__m256i red, simde__m256i green) {
    return simde_mm256_or_si256(simde_mm256_or_si256(red, simde_mm256_slli_epi32(green, 8)), simde_mm256_set1_epi32(static_cast<int>(0xff000000u)));
}

Rgba8Block decodeBc2Block(const std::byte* source) {
    return addExplicitAlpha(decodeColors<false>(source + 8), source);
}

Rgba8Block decodeBc3Block(const std::byte* source) {
    return addRampAlpha(decodeColors<false>(source + 8), source);
}

Rgba8Block decodeBc4Block(const std::byte* source) {
    const Rgba8Block red = decodeRampChannel(source);
    return {spreadGray(red.topRows), spreadGray(red.bottomRows)};
}

Rgba8Block decodeBc5Block(const std::byte* source) {
    const Rgba8Block red = decodeRampChannel(source);
    const Rgba8Block green = decodeRampChannel(source + 8);
    return {joinRedGreen(red.topRows, green.topRows), joinRedGreen(red.bottomRows, green.bottomRows)};
}

Rgba8Block decodeAtcExplicitBlock(const std::byte* source) {
    return addExplicitAlpha(decodeAtcColors(source + 8), source);
}

Rgba8Block decodeAtcInterpolatedBlock(const std::byte* source) {
    return addRampAlpha(decodeAtcColors(source + 8), source);
}

}

void decodeBc1(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<8, decodeColors<true>>(source, sizeX, sizeY, rgba);
}

void decodeBc2(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<16, decodeBc2Block>(source, sizeX, sizeY, rgba);
}

void decodeBc3(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<16, decodeBc3Block>(source, sizeX, sizeY, rgba);
}

void decodeBc4(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<8, decodeBc4Block>(source, sizeX, sizeY, rgba);
}

void decodeBc5(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<16, decodeBc5Block>(source, sizeX, sizeY, rgba);
}

void decodeAtcRgb(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<8, decodeAtcColors>(source, sizeX, sizeY, rgba);
}

void decodeAtcRgbaExplicit(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<16, decodeAtcExplicitBlock>(source, sizeX, sizeY, rgba);
}

void decodeAtcRgbaInterpolated(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<16, decodeAtcInterpolatedBlock>(source, sizeX, sizeY, rgba);
}

}
