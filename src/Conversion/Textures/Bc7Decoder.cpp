#include "Conversion/Textures/Bc7Decoder.h"

#include <array>
#include <bit>
#include <cstring>

#include "Conversion/Textures/Rgba8Blocks.h"

namespace ue5parse::conversion {

namespace {

//! The two bits of each pixel hold its subset. The first index of each subset drops its top bit: always at pixel 0, and at the anchors.
struct Partition {
    std::uint32_t subsets = 0;
    std::array<std::uint8_t, 2> anchors{};
};

constexpr std::array<Partition, 64> twoSubsets{{
    {0x50505050, {15, 0}}, {0x40404040, {15, 0}}, {0x54545454, {15, 0}}, {0x54505040, {15, 0}}, {0x50404000, {15, 0}}, {0x55545450, {15, 0}},
    {0x55545040, {15, 0}}, {0x54504000, {15, 0}}, {0x50400000, {15, 0}}, {0x55555450, {15, 0}}, {0x55544000, {15, 0}}, {0x54400000, {15, 0}},
    {0x55555440, {15, 0}}, {0x55550000, {15, 0}}, {0x55555500, {15, 0}}, {0x55000000, {15, 0}}, {0x55150100, {15, 0}}, {0x00004054, {2, 0}},
    {0x15010000, {8, 0}},  {0x00405054, {2, 0}},  {0x00004050, {2, 0}},  {0x15050100, {8, 0}},  {0x05010000, {8, 0}},  {0x40505054, {15, 0}},
    {0x00404050, {2, 0}},  {0x05010100, {8, 0}},  {0x14141414, {2, 0}},  {0x05141450, {2, 0}},  {0x01155440, {8, 0}},  {0x00555500, {8, 0}},
    {0x15014054, {2, 0}},  {0x05414150, {2, 0}},  {0x44444444, {15, 0}}, {0x55005500, {15, 0}}, {0x11441144, {6, 0}},  {0x05055050, {8, 0}},
    {0x05500550, {2, 0}},  {0x11114444, {8, 0}},  {0x41144114, {15, 0}}, {0x44111144, {15, 0}}, {0x15055054, {2, 0}},  {0x01055040, {8, 0}},
    {0x05041050, {2, 0}},  {0x05455150, {2, 0}},  {0x14414114, {2, 0}},  {0x50050550, {15, 0}}, {0x41411414, {15, 0}}, {0x00141400, {6, 0}},
    {0x00041504, {6, 0}},  {0x00105410, {2, 0}},  {0x10541000, {6, 0}},  {0x04150400, {8, 0}},  {0x50410514, {15, 0}}, {0x41051450, {15, 0}},
    {0x05415014, {2, 0}},  {0x14054150, {2, 0}},  {0x41050514, {15, 0}}, {0x41505014, {15, 0}}, {0x40011554, {15, 0}}, {0x54150140, {15, 0}},
    {0x50505500, {15, 0}}, {0x00555050, {2, 0}},  {0x15151010, {2, 0}},  {0x54540404, {15, 0}},
}};

constexpr std::array<Partition, 64> threeSubsets{{
    {0xaa685050, {3, 15}},  {0x6a5a5040, {3, 8}},   {0x5a5a4200, {8, 15}}, {0x5450a0a8, {3, 15}},  {0xa5a50000, {8, 15}}, {0xa0a05050, {3, 15}},
    {0x5555a0a0, {3, 15}},  {0x5a5a5050, {8, 15}},  {0xaa550000, {8, 15}}, {0xaa555500, {8, 15}},  {0xaaaa5500, {6, 15}}, {0x90909090, {6, 15}},
    {0x94949494, {6, 15}},  {0xa4a4a4a4, {5, 15}},  {0xa9a59450, {3, 15}}, {0x2a0a4250, {3, 8}},   {0xa5945040, {3, 15}}, {0x0a425054, {3, 8}},
    {0xa5a5a500, {8, 15}},  {0x55a0a0a0, {3, 15}},  {0xa8a85454, {3, 15}}, {0x6a6a4040, {3, 8}},   {0xa4a45000, {6, 15}}, {0x1a1a0500, {8, 10}},
    {0x0050a4a4, {3, 5}},   {0xaaa59090, {8, 15}},  {0x14696914, {6, 8}},  {0x69691400, {6, 10}},  {0xa08585a0, {8, 15}}, {0xaa821414, {5, 15}},
    {0x50a4a450, {10, 15}}, {0x6a5a0200, {8, 15}},  {0xa9a58000, {8, 15}}, {0x5090a0a8, {3, 15}},  {0xa8a09050, {3, 15}}, {0x24242424, {5, 10}},
    {0x00aa5500, {6, 10}},  {0x24924924, {8, 10}},  {0x24499224, {8, 9}},  {0x50a50a50, {10, 15}}, {0x500aa550, {6, 15}}, {0xaaaa4444, {3, 15}},
    {0x66660000, {8, 15}},  {0xa5a0a5a0, {5, 15}},  {0x50a050a0, {3, 15}}, {0x69286928, {6, 15}},  {0x44aaaa44, {6, 15}}, {0x66666600, {8, 15}},
    {0xaa444444, {3, 15}},  {0x54a854a8, {3, 15}},  {0x95809580, {5, 15}}, {0x96969600, {5, 15}},  {0xa85454a8, {5, 15}}, {0x80959580, {8, 15}},
    {0xaa141414, {5, 15}},  {0x96960000, {10, 15}}, {0xaaaa1414, {5, 15}}, {0xa05050a0, {10, 15}}, {0xa0a5a5a0, {8, 15}}, {0x96000000, {13, 15}},
    {0x40804080, {3, 15}},  {0xa9a8a9a8, {12, 15}}, {0xaaaaaa44, {3, 15}}, {0x2a4a5254, {3, 8}},
}};

enum class ParityBits { None, PerSubset, PerEndpoint };

struct ModeInfo {
    int subsets;
    int partitionBits;
    int rotationBits;
    int selectionBits;
    int colorBits;
    int alphaBits;
    ParityBits parity;
    int indexBits;
    int secondIndexBits;
};

constexpr std::array<ModeInfo, 8> modes{{
    {3, 4, 0, 0, 4, 0, ParityBits::PerEndpoint, 3, 0},
    {2, 6, 0, 0, 6, 0, ParityBits::PerSubset, 3, 0},
    {3, 6, 0, 0, 5, 0, ParityBits::None, 2, 0},
    {2, 6, 0, 0, 7, 0, ParityBits::PerEndpoint, 2, 0},
    {1, 0, 2, 1, 5, 6, ParityBits::None, 2, 3},
    {1, 0, 2, 0, 7, 8, ParityBits::None, 2, 2},
    {1, 0, 0, 0, 7, 7, ParityBits::PerEndpoint, 4, 0},
    {2, 6, 0, 0, 5, 5, ParityBits::PerEndpoint, 2, 0},
}};

class BitReader {
public:
    BitReader(const std::byte* source, int position) : position(position) { std::memcpy(words.data(), source, sizeof(words)); }

    std::uint64_t read(int count) {
        const std::uint64_t mask = (1ull << count) - 1;
        const int start = position;
        position += count;
        if (start >= 64)
            return words[1] >> (start - 64) & mask;
        if (position <= 64)
            return words[0] >> start & mask;
        return (words[0] >> start | words[1] << (64 - start)) & mask;
    }

private:
    std::array<std::uint64_t, 2> words;
    int position;
};

struct Endpoints {
    std::array<std::uint32_t, 4> first{};
    std::array<std::uint32_t, 4> second{};
};

template <int Bits>
std::uint32_t expandToByte(std::uint32_t value) {
    const std::uint32_t high = value << (8 - Bits);
    return high | high >> Bits;
}

template <ModeInfo Mode>
Endpoints readEndpoints(BitReader& reader) {
    constexpr int count = Mode.subsets * 2;
    constexpr int parityBits = Mode.parity == ParityBits::None ? 0 : 1;
    std::array<std::array<std::uint32_t, count>, 4> channels{};
    for (int channel = 0; channel < 3; channel++)
        for (std::uint32_t& value : channels[channel])
            value = static_cast<std::uint32_t>(reader.read(Mode.colorBits));
    if constexpr (Mode.alphaBits > 0)
        for (std::uint32_t& value : channels[3])
            value = static_cast<std::uint32_t>(reader.read(Mode.alphaBits));
    std::array<std::uint32_t, count> parity{};
    if constexpr (Mode.parity == ParityBits::PerEndpoint)
        for (std::uint32_t& bit : parity)
            bit = static_cast<std::uint32_t>(reader.read(1));
    if constexpr (Mode.parity == ParityBits::PerSubset)
        for (int subset = 0; subset < Mode.subsets; subset++)
            parity[subset * 2] = parity[subset * 2 + 1] = static_cast<std::uint32_t>(reader.read(1));
    Endpoints endpoints;
    for (int index = 0; index < count; index++) {
        std::uint32_t color = 0xff000000u;
        if constexpr (Mode.alphaBits > 0)
            color = expandToByte<Mode.alphaBits + parityBits>(channels[3][index] << parityBits | parity[index]) << 24;
        for (int channel = 0; channel < 3; channel++)
            color |= expandToByte<Mode.colorBits + parityBits>(channels[channel][index] << parityBits | parity[index]) << (channel * 8);
        (index % 2 == 0 ? endpoints.first : endpoints.second)[index / 2] = color;
    }
    return endpoints;
}

std::uint64_t insertZeroBit(std::uint64_t bits, int position) {
    return bits + (bits & ~0ull << position);
}

template <int IndexBits, int Subsets>
std::uint64_t readIndices(BitReader& reader, const Partition& partition) {
    std::uint64_t indices = insertZeroBit(reader.read(16 * IndexBits - Subsets), IndexBits - 1);
    for (int anchor = 0; anchor < Subsets - 1; anchor++)
        indices = insertZeroBit(indices, partition.anchors[anchor] * IndexBits + IndexBits - 1);
    return indices;
}

template <int IndexBits>
simde__m256i getWeights(std::uint64_t indices, int half) {
    constexpr int b = IndexBits;
    const simde__m128i steps = b == 2   ? simde_mm_setr_epi8(0, 21, 43, 64, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0)
                               : b == 3 ? simde_mm_setr_epi8(0, 9, 18, 27, 37, 46, 55, 64, 0, 0, 0, 0, 0, 0, 0, 0)
                                        : simde_mm_setr_epi8(0, 4, 9, 13, 17, 21, 26, 30, 34, 38, 43, 47, 51, 55, 60, 64);
    const simde__m256i shifts = simde_mm256_setr_epi32(0, b, b * 2, b * 3, b * 4, b * 5, b * 6, b * 7);
    const simde__m256i shifted = simde_mm256_srlv_epi32(simde_mm256_set1_epi32(static_cast<int>(indices >> (half * 8 * b))), shifts);
    const simde__m256i selectors = simde_mm256_and_si256(shifted, simde_mm256_set1_epi32((1 << b) - 1));
    return simde_mm256_shuffle_epi8(simde_mm256_broadcastsi128_si256(steps), selectors);
}

simde__m256i spreadToColor(simde__m256i weights) {
    return simde_mm256_shuffle_epi8(weights, simde_mm256_broadcastsi128_si256(simde_mm_setr_epi8(0, 0, 0, -1, 4, 4, 4, -1, 8, 8, 8, -1, 12, 12, 12, -1)));
}

simde__m256i spreadToAll(simde__m256i weights) {
    return simde_mm256_shuffle_epi8(weights, simde_mm256_broadcastsi128_si256(simde_mm_setr_epi8(0, 0, 0, 0, 4, 4, 4, 4, 8, 8, 8, 8, 12, 12, 12, 12)));
}

simde__m256i blend(simde__m256i ends, simde__m256i weights) {
    return simde_mm256_srli_epi16(simde_mm256_add_epi16(simde_mm256_maddubs_epi16(ends, weights), simde_mm256_set1_epi16(32)), 6);
}

simde__m256i interpolate(simde__m256i first, simde__m256i second, simde__m256i weights) {
    const simde__m256i firstWeights = simde_mm256_sub_epi8(simde_mm256_set1_epi8(64), weights);
    const simde__m256i low = blend(simde_mm256_unpacklo_epi8(first, second), simde_mm256_unpacklo_epi8(firstWeights, weights));
    const simde__m256i high = blend(simde_mm256_unpackhi_epi8(first, second), simde_mm256_unpackhi_epi8(firstWeights, weights));
    return simde_mm256_packus_epi16(low, high);
}

simde__m256i selectEndpoints(const std::array<std::uint32_t, 4>& endpoints, simde__m256i subsets) {
    const simde__m256i all = simde_mm256_broadcastsi128_si256(simde_mm_loadu_si128(endpoints.data()));
    return simde_mm256_castps_si256(simde_mm256_permutevar_ps(simde_mm256_castsi256_ps(all), subsets));
}

//! The rotation swaps alpha with red, green or blue.
simde__m256i swapAlpha(simde__m256i pixels, std::uint64_t rotation) {
    constexpr std::array<std::uint32_t, 4> orders{0x03020100u, 0x00020103u, 0x01020300u, 0x02030100u};
    const simde__m256i pixelOffsets = simde_mm256_setr_epi32(0, 0x04040404, 0x08080808, 0x0c0c0c0c, 0, 0x04040404, 0x08080808, 0x0c0c0c0c);
    return simde_mm256_shuffle_epi8(pixels, simde_mm256_add_epi8(simde_mm256_set1_epi32(static_cast<int>(orders[rotation])), pixelOffsets));
}

template <int ModeIndex>
Rgba8Block decodeMode(const std::byte* source) {
    constexpr ModeInfo mode = modes[ModeIndex];
    BitReader reader(source, ModeIndex + 1);
    Partition partition;
    if constexpr (mode.subsets > 1)
        partition = (mode.subsets == 2 ? twoSubsets : threeSubsets)[reader.read(mode.partitionBits)];
    const std::uint64_t rotation = reader.read(mode.rotationBits);
    const bool swapsIndices = reader.read(mode.selectionBits) != 0;
    const Endpoints endpoints = readEndpoints<mode>(reader);
    const std::uint64_t indices = readIndices<mode.indexBits, mode.subsets>(reader, partition);
    std::uint64_t secondIndices = 0;
    if constexpr (mode.secondIndexBits > 0)
        secondIndices = readIndices<mode.secondIndexBits, 1>(reader, partition);
    const simde__m256i subsetShifts = simde_mm256_setr_epi32(0, 2, 4, 6, 8, 10, 12, 14);
    const auto decodeHalf = [&](int half) {
        const simde__m256i subsets = simde_mm256_srlv_epi32(simde_mm256_set1_epi32(static_cast<int>(partition.subsets >> (half * 16))), subsetShifts);
        const simde__m256i first = selectEndpoints(endpoints.first, subsets);
        const simde__m256i second = selectEndpoints(endpoints.second, subsets);
        const simde__m256i weights = getWeights<mode.indexBits>(indices, half);
        if constexpr (mode.secondIndexBits == 0) {
            return interpolate(first, second, spreadToAll(weights));
        } else {
            const simde__m256i secondWeights = getWeights<mode.secondIndexBits>(secondIndices, half);
            const simde__m256i colorWeights = spreadToColor(swapsIndices ? secondWeights : weights);
            const simde__m256i alphaWeights = simde_mm256_slli_epi32(swapsIndices ? weights : secondWeights, 24);
            return swapAlpha(interpolate(first, second, simde_mm256_or_si256(colorWeights, alphaWeights)), rotation);
        }
    };
    return {decodeHalf(0), decodeHalf(1)};
}

//! A block without a mode bit is reserved and decodes to transparent black.
Rgba8Block decodeBlock(const std::byte* source) {
    switch (std::countr_zero(std::to_integer<std::uint8_t>(source[0]))) {
    case 0:
        return decodeMode<0>(source);
    case 1:
        return decodeMode<1>(source);
    case 2:
        return decodeMode<2>(source);
    case 3:
        return decodeMode<3>(source);
    case 4:
        return decodeMode<4>(source);
    case 5:
        return decodeMode<5>(source);
    case 6:
        return decodeMode<6>(source);
    case 7:
        return decodeMode<7>(source);
    default:
        return {simde_mm256_setzero_si256(), simde_mm256_setzero_si256()};
    }
}

}

void decodeBc7(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodeRgba8Blocks<16, decodeBlock>(source, sizeX, sizeY, rgba);
}

}
