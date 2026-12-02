#include "CppUE5Parse/GameTypes/WutheringWaves/BC7Prep.h"

#include <cstring>

namespace ue5parse {

namespace {

using U64 = std::uint64_t;
using U32 = std::uint32_t;

constexpr U32 flagSplit0 = 1u;
constexpr U32 flagSwitchColorspace = 1u << 16;
constexpr std::array<int, bc7PrepModeCount> modeSizes{16, 16, 16, 16, 16, 16, 16, 16, 16, 4};
//! Byte offset where a split mode stores the second part of its blocks; 0 means the mode never splits.
constexpr std::array<int, bc7PrepModeCount> splitPoints{8, 8, 12, 12, 6, 8, 8, 12, 0, 0};
//! Unsplit modes read 8 bytes from inside the last block, so the payload copy gets this much zero padding.
constexpr std::size_t payloadPadding = 16;

struct ModeInput {
    const std::byte* payload;
    int firstOffset;
    int secondOffset;
    int stride0;
    int stride1;
    bool switchColorspace;
};

U64 get64(const std::byte* data, int offset) {
    U64 value = 0;
    std::memcpy(&value, data + offset, sizeof(value));
    return value;
}

U32 get32(const std::byte* data, int offset) {
    U32 value = 0;
    std::memcpy(&value, data + offset, sizeof(value));
    return value;
}

U64 get16(const std::byte* data, int offset) {
    std::uint16_t value = 0;
    std::memcpy(&value, data + offset, sizeof(value));
    return value;
}

void writeBlock(std::vector<std::byte>& output, int block, U64 lo, U64 hi) {
    std::memcpy(output.data() + static_cast<std::size_t>(block) * 16, &lo, sizeof(lo));
    std::memcpy(output.data() + static_cast<std::size_t>(block) * 16 + 8, &hi, sizeof(hi));
}

U64 bitExtract(U64 value, int start, int width) {
    if (width == 0)
        return 0;
    return (value >> start) & ((U64{1} << (width & 63)) - 1);
}

U64 packedAdd(U64 a, U64 b, U64 msbMask, U64 nonMsbMask) {
    U64 low = (a & nonMsbMask) + (b & nonMsbMask);
    return low ^ ((a ^ b) & msbMask);
}

void decorrToRgbPacked(U64& r, U64& g, U64& b, U64 msbMask, U64 nonMsbMask) {
    U64 y = r;
    U64 cr = g;
    U64 cb = b;
    r = packedAdd(y, cr, msbMask, nonMsbMask);
    g = y;
    b = packedAdd(y, cb, msbMask, nonMsbMask);
}

void decorrToRgbPacked(U64& r, U64& g, U64& b, U64 msbMask) {
    decorrToRgbPacked(r, g, b, msbMask, ~msbMask);
}

U64 mode4DecorrFast(U64 rgba) {
    U64 yBroadcast = (rgba & 0x3ffu) * (1u + (1u << 10) + (1u << 20));
    U64 crCbA = ((rgba >> 10) & 0x3ff) | (rgba & 0xfffff00000ull);
    return packedAdd(yBroadcast, crCbA, 0x8421084210ull, ~U64{0x8421084210ull});
}

U32 compact32To7x2(U64 x) {
    return (static_cast<U32>(x) & 0x7f) | (static_cast<U32>(x >> 25) & 0x3f80);
}

U32 compact24To7x3(U64 x) {
    return (static_cast<U32>(x) & 0x7f) | (static_cast<U32>(x >> 17) & 0x3f80) | (static_cast<U32>(x >> 34) & 0x1fc000);
}

U32 compact24To7x2(U64 x) {
    return (static_cast<U32>(x) & 0x7f) | (static_cast<U32>(x >> 17) & 0x3f80);
}

U32 compact16To1x4(U64 x) {
    x &= 0x0001000100010001ull;
    x *= 0x0001000200040008ull;
    return static_cast<U32>(x >> 48);
}

U32 compact16To1x2(U32 x) {
    return (x & 1) | ((x >> 15) & 2);
}

U64 compact16To5x4(U64 x) {
    x &= 0x001f001f001f001full;
    x = ((x >> 11) | x) & 0x000003ff000003ffull;
    return ((x >> 22) | x) & 0xfffff;
}

U32 compact16To5x2(U32 x) {
    return (x & 0x1f) | ((x >> 11) & 0x3e0);
}

U64 compact16To6x4(U64 x) {
    x = ((x >> 10) | x) & 0x00000fff00000fffull;
    return ((x >> 20) | x) & 0xffffff;
}

U64 compact8To7x8(U64 x) {
    constexpr U64 stay1 = 0x007f007f007f007full;
    x = ((x & (stay1 << 8)) >> 1) | (x & stay1);
    constexpr U64 stay2 = 0x00003fff00003fffull;
    x = ((x & ~stay2) >> 2) | (x & stay2);
    constexpr U64 stay4 = 0x000000000fffffffull;
    return ((x & ~stay4) >> 4) | (x & stay4);
}

U64 compact8To7x6(U64 x) {
    constexpr U64 stay1 = 0x007f007f007full;
    x = ((x & (stay1 << 8)) >> 1) | (x & stay1);
    return (x & 0x0000000ffffull) | ((x >> 2) & 0x0000fffc000ull) | ((x >> 4) & 0x3fff0000000ull);
}

U32 compact8To1x8(U64 x) {
    x &= 0x0101010101010101ull;
    x *= 0x0102040810204080ull;
    return static_cast<U32>(x >> 56);
}

U64 expand4To5x12(U64 x) {
    x = ((x & 0x0000ffff00000000ull) << 8) | ((x & 0x00000000ffff0000ull) << 4) | (x & 0x000000000000ffffull);
    constexpr U64 stay2 = 0x0000ff000ff000ffull;
    x = ((x & ~stay2) << 2) | (x & stay2);
    return x + (x & 0x03c0f03c0f03c0f0ull);
}

U64 expand4To5x4(U64 x) {
    x = ((x & 0x0ff00) << 2) | (x & 0x000ff);
    return x + (x & 0x3c0f0);
}

U32 expand2To6x4(U32 x) {
    x = ((x << 8) | x) & 0x0f00f;
    return ((x << 4) | x) & 0xc30c3;
}

U64 expand1To5x12(U64 x) {
    x &= 0xfff;
    x = (x * 0x100010001ull) & 0xf0000f0000full;
    return (x * 0x1111) & 0x084210842108421ull;
}

U64 expand1To5x4(U64 x) {
    return (static_cast<U32>(x & 0xf) * 0x1111u) & 0x8421;
}

void unMungeMode0(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++) {
        const int index = static_cast<int>(i);
        U64 inLo = get64(in.payload, in.firstOffset + index * in.stride0);
        U64 inHi = get64(in.payload, in.secondOffset + index * in.stride1);
        U64 r = bitExtract(inLo, 0, 24);
        U64 g = bitExtract(inLo, 24, 24);
        U64 b = bitExtract(inLo, 48, 16) | (bitExtract(inHi, 0, 8) << 16);
        U64 partition = bitExtract(inHi, 8, 4);
        if (in.switchColorspace)
            decorrToRgbPacked(r, g, b, 0x888888);
        U64 lo = 1 | (partition << 1) | (r << 5) | (g << 29) | (b << 53);
        U64 hi = (b >> 11) | (inHi & ~U64{0x1fff});
        writeBlock(output, blocks[i], lo, hi);
    }
}

void unMungeMode1(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++) {
        const int index = static_cast<int>(i);
        U64 rgbs = get64(in.payload, in.firstOffset + index * in.stride0);
        U64 extra = get64(in.payload, in.secondOffset + index * in.stride1);
        U64 r = compact16To6x4(rgbs & 0x003f003f003f003full);
        U64 g = compact16To6x4((rgbs >> 5) & 0x003e003e003e003eull);
        U64 b = compact16To6x4((rgbs >> 10) & 0x003e003e003e003eull);
        U32 expandedGb = expand2To6x4(static_cast<U32>(extra & 0xff));
        g |= expandedGb & 0x41041;
        b |= (expandedGb >> 1) & 0x41041;
        if (in.switchColorspace)
            decorrToRgbPacked(r, g, b, 0x820820);
        U64 lo = 0x2 | ((extra >> 6) & 0xfc) | (r << 8) | (g << 32) | (b << 56);
        U64 hi = (b >> 8) | (extra & ~U64{0xffff});
        writeBlock(output, blocks[i], lo, hi);
    }
}

void unMungeMode2(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++) {
        const int index = static_cast<int>(i);
        U64 endpoint0 = get64(in.payload, in.firstOffset + index * in.stride0);
        U32 endpoint1 = get32(in.payload, in.firstOffset + index * in.stride0 + 8);
        U32 indexBits = get32(in.payload, in.secondOffset + index * in.stride1);
        U64 r = compact16To5x4(endpoint0 >> 1) | (U64{compact16To5x2(endpoint1 >> 1)} << 20);
        U64 g = compact16To5x4(endpoint0 >> 6) | (U64{compact16To5x2(endpoint1 >> 6)} << 20);
        U64 b = compact16To5x4(endpoint0 >> 11) | (U64{compact16To5x2(endpoint1 >> 11)} << 20);
        U64 partition = compact16To1x4(endpoint0) | (U64{compact16To1x2(endpoint1)} << 4);
        if (in.switchColorspace)
            decorrToRgbPacked(r, g, b, 0x21084210);
        U64 lo = 0x4 | (partition << 3) | (r << 9) | (g << 39);
        U64 hi = (g >> 25) | (b << 5) | (U64{indexBits & ~7u} << 32);
        writeBlock(output, blocks[i], lo, hi);
    }
}

void unMungeMode3(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++) {
        const int index = static_cast<int>(i);
        U64 endpoint0 = get64(in.payload, in.firstOffset + index * in.stride0);
        U32 endpoint1 = get32(in.payload, in.firstOffset + index * in.stride0 + 8);
        U32 indexBits = get32(in.payload, in.secondOffset + index * in.stride1);
        U64 r = compact24To7x3(endpoint0) | ((U64{endpoint1} & 0x007f00) << (21 - 8));
        U64 g = compact24To7x3(endpoint0 >> 8) | ((U64{endpoint1} & 0x7f0000) << (21 - 16));
        U64 b = compact24To7x2(endpoint0 >> 16) | (U64{compact24To7x2(endpoint1)} << 14);
        U64 partition = compact8To1x8(endpoint0 >> 7);
        if (in.switchColorspace)
            decorrToRgbPacked(r, g, b, 0x8102040);
        U64 lo = 0x8 | ((partition & 0x3f) << 4) | (r << 10) | (g << 38);
        U64 hi = (g >> 26) | (b << 2) | ((partition & 0xc0) << 24) | (U64{indexBits} << 32);
        writeBlock(output, blocks[i], lo, hi);
    }
}

void unMungeMode4(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++) {
        const int index = static_cast<int>(i);
        const int loOffset = in.firstOffset + index * in.stride0;
        U64 inLo = get32(in.payload, loOffset) + (get16(in.payload, loOffset + 4) << 32);
        const int hiOffset = in.secondOffset + index * in.stride1;
        U64 inHi0 = get16(in.payload, hiOffset);
        U64 inHi1 = get64(in.payload, hiOffset + 2);
        U64 rgba = bitExtract(inLo, 2, 40);
        if (in.switchColorspace)
            rgba = mode4DecorrFast(rgba);
        U64 rotation = bitExtract(inHi0, 0, 2);
        const int shift = static_cast<int>(((0 - rotation) & 3) * 10);
        U64 xorMask = (rgba ^ (rgba << shift)) & 0xffc0000000ull;
        rgba ^= xorMask;
        rgba ^= xorMask >> shift;
        rgba += rgba & 0x0ffc0000000ull;
        rgba += rgba & 0x1f000000000ull;
        rgba |= U64{(static_cast<U32>(inLo & 3) * 0x21u) & 0x41u} << 30;
        U64 lo = 0x10 | (rotation << 5) | (bitExtract(inLo, 42, 1) << 7) | (rgba << 8) | (bitExtract(inHi0, 2, 14) << 50);
        writeBlock(output, blocks[i], lo, inHi1);
    }
}

void unMungeMode5(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++) {
        const int index = static_cast<int>(i);
        U64 endpoints = get64(in.payload, in.firstOffset + index * in.stride0);
        U64 indexBits = get64(in.payload, in.secondOffset + index * in.stride1);
        U64 lo = 0x20;
        const U32 rotation = static_cast<U32>(indexBits) & 3;
        if (in.switchColorspace) {
            U64 r = endpoints & 0x000000fe000000feull;
            U64 g = (endpoints >> 8) & 0x000000fe000000feull;
            U64 b = (endpoints >> 16) & 0x000000fe000000feull;
            decorrToRgbPacked(r, g, b, 0x8000000080ull, 0x7e0000007eull);
            endpoints = r | (g << 8) | (b << 16) | (endpoints & 0xff010101ff010101ull);
            const int shift = static_cast<int>(((0u - rotation) & 3) << 3);
            U64 xorMask = (endpoints ^ (endpoints << shift)) & 0xff000000ff000000ull;
            endpoints ^= xorMask;
            endpoints ^= xorMask >> shift;
            lo |= U64{rotation} << 6;
            lo |= U64{compact32To7x2(endpoints >> 1)} << 8;
            lo |= U64{compact32To7x2(endpoints >> 9)} << 22;
            lo |= U64{compact32To7x2(endpoints >> 17)} << 36;
            lo |= ((endpoints >> 24) & 0xff) << 50;
            lo |= ((endpoints >> 56) & 0x3f) << 58;
        } else {
            const int shift = static_cast<int>(((0u - rotation) & 3) << 4);
            U64 xorMask = (endpoints ^ (endpoints << shift)) & 0xffff000000000000ull;
            endpoints ^= xorMask;
            endpoints ^= xorMask >> shift;
            lo |= U64{rotation} << 6;
            lo |= compact8To7x6(endpoints >> 1) << 8;
            lo |= ((endpoints >> 48) & 0xff) << 50;
            lo |= ((endpoints >> 56) & 0x3f) << 58;
        }
        U64 hi = ((endpoints >> 62) & 3) | (indexBits & ~U64{3});
        writeBlock(output, blocks[i], lo, hi);
    }
}

void unMungeMode6(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++) {
        const int index = static_cast<int>(i);
        U64 endpoints = get64(in.payload, in.firstOffset + index * in.stride0);
        U64 indexBits = get64(in.payload, in.secondOffset + index * in.stride1);
        U64 lo = 0x40;
        if (in.switchColorspace) {
            U64 r = compact32To7x2(endpoints);
            U64 g = compact32To7x2(endpoints >> 8);
            U64 b = compact32To7x2(endpoints >> 16);
            U64 a = compact32To7x2(endpoints >> 24);
            decorrToRgbPacked(r, g, b, 0x2040);
            lo |= (r << 7) | (g << 21) | (b << 35) | (a << 49);
        } else {
            lo |= compact8To7x8(endpoints) << 7;
        }
        lo |= endpoints & (U64{1} << 63);
        writeBlock(output, blocks[i], lo, indexBits);
    }
}

void unMungeMode7(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++) {
        const int index = static_cast<int>(i);
        U64 prgbs = get64(in.payload, in.firstOffset + index * in.stride0);
        U64 rest = U64{get32(in.payload, in.firstOffset + index * in.stride0 + 8)} | (U64{get32(in.payload, in.secondOffset + index * in.stride1)} << 32);
        U64 lo = 0x80 | (bitExtract(rest, 28, 6) << 8);
        U64 hi = 0;
        if (in.switchColorspace) {
            U64 r = compact16To5x4(prgbs >> 1);
            U64 g = compact16To5x4(prgbs >> 6);
            U64 b = compact16To5x4(prgbs >> 11);
            U64 p = compact16To1x4(prgbs);
            U64 a = bitExtract(rest, 8, 20);
            decorrToRgbPacked(r, g, b, 0x84210);
            lo |= (r << 14) | (g << 34) | (b << 54);
            hi = (b >> 10) | (a << 10) | (p << 30);
        } else {
            U64 p = bitExtract(rest, 8, 4);
            U64 rgb = (expand4To5x12(prgbs) << 1) | expand1To5x12(rest >> 12);
            U64 a = (expand4To5x4(prgbs >> 48) << 1) | expand1To5x4(rest >> 24);
            lo |= rgb << 14;
            hi = (rgb >> 50) | (a << 10) | (p << 30);
        }
        hi |= rest & ~U64{0x3ffffffffull};
        writeBlock(output, blocks[i], lo, hi);
    }
}

void unMungeMode8(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    for (std::size_t i = 0; i < blocks.size(); i++)
        std::memcpy(output.data() + static_cast<std::size_t>(blocks[i]) * 16, in.payload + in.firstOffset + static_cast<int>(i) * 16, 16);
}

//! Mode 9 stores one solid color per run of identical 4-byte codes and expands each to a mode 5 block.
void unMungeMode9(std::vector<std::byte>& output, const ModeInput& in, std::span<const int> blocks) {
    constexpr U64 bit6Mask = (U64{0x40} << 8) | (U64{0x40} << 22) | (U64{0x40} << 36);
    constexpr U64 low7Mask = (U64{0x7f} << 8) | (U64{0x7f} << 22) | (U64{0x7f} << 36);
    std::size_t block = 0;
    int coded = in.firstOffset;
    while (block < blocks.size()) {
        U32 r = std::to_integer<U32>(in.payload[coded]);
        U32 g = std::to_integer<U32>(in.payload[coded + 1]);
        U32 b = std::to_integer<U32>(in.payload[coded + 2]);
        if (in.switchColorspace) {
            const U32 y = r;
            r = (y + g) & 255;
            b = (y + b) & 255;
            g = y;
        }
        U64 color = (U64{r} << 8) | (U64{g} << 22) | (U64{b} << 36);
        U64 shifted = color << 6;
        color = ((color >> 1) & low7Mask) - (color & ~low7Mask);
        color += shifted + (shifted & bit6Mask);
        color |= U64{std::to_integer<U32>(in.payload[coded + 3])} << 50;
        color |= 0x20;
        const U32 code = get32(in.payload, coded);
        do {
            writeBlock(output, blocks[block], color, 0xaaaaaaacull);
            block++;
            coded += 4;
        } while (block < blocks.size() && get32(in.payload, coded) == code);
    }
}

using ModeDecoder = void (*)(std::vector<std::byte>&, const ModeInput&, std::span<const int>);
constexpr std::array<ModeDecoder, bc7PrepModeCount> modeDecoders{unMungeMode0, unMungeMode1, unMungeMode2, unMungeMode3, unMungeMode4,
                                                                 unMungeMode5, unMungeMode6, unMungeMode7, unMungeMode8, unMungeMode9};

}

Result<std::vector<std::byte>> decodeBC7Prep(std::span<const std::byte> payload, const std::array<std::int32_t, bc7PrepModeCount>& modeCounts, std::uint32_t flags) {
    std::array<int, bc7PrepModeCount + 1> modeOffsets{};
    int numBlocks = 0;
    for (std::size_t mode = 0; mode < bc7PrepModeCount; mode++) {
        if (modeCounts[mode] < 0 || modeCounts[mode] > (1 << 24))
            return fail(ErrorCode::InvalidData, "decodeBC7Prep.ModeCount");
        numBlocks += modeCounts[mode];
        modeOffsets[mode + 1] = modeOffsets[mode] + modeCounts[mode] * modeSizes[mode];
    }
    if (numBlocks == 0)
        return std::vector<std::byte>{};
    const int nibbleOffset = modeOffsets[bc7PrepModeCount];
    if (payload.size() < static_cast<std::size_t>(nibbleOffset) + static_cast<std::size_t>(numBlocks + 1) / 2)
        return fail(ErrorCode::InvalidData, "decodeBC7Prep.PayloadSize");
    std::vector<std::byte> padded(payload.size() + payloadPadding);
    std::memcpy(padded.data(), payload.data(), payload.size());

    std::array<std::vector<int>, bc7PrepModeCount> modeBlocks;
    for (std::size_t mode = 0; mode < bc7PrepModeCount; mode++)
        modeBlocks[mode].reserve(static_cast<std::size_t>(modeCounts[mode]));
    for (int block = 0; block < numBlocks; block++) {
        const U32 packed = std::to_integer<U32>(padded[static_cast<std::size_t>(nibbleOffset + block / 2)]);
        const U32 mode = block % 2 == 0 ? packed & 0xf : packed >> 4;
        if (mode < bc7PrepModeCount)
            modeBlocks[mode].push_back(block);
    }

    std::vector<std::byte> decoded(static_cast<std::size_t>(numBlocks) * 16);
    for (std::size_t mode = 0; mode < bc7PrepModeCount; mode++) {
        const std::vector<int>& blocks = modeBlocks[mode];
        if (blocks.empty())
            continue;
        if (static_cast<std::int32_t>(blocks.size()) != modeCounts[mode])
            return fail(ErrorCode::InvalidData, "decodeBC7Prep.ModeBlocks");
        const bool split = (flags & (flagSplit0 << mode)) != 0;
        ModeInput input{.payload = padded.data(),
                        .firstOffset = modeOffsets[mode],
                        .secondOffset = modeOffsets[mode] + splitPoints[mode],
                        .stride0 = modeSizes[mode],
                        .stride1 = modeSizes[mode],
                        .switchColorspace = (flags & flagSwitchColorspace) != 0};
        if (split) {
            input.stride0 = splitPoints[mode];
            input.stride1 = modeSizes[mode] - splitPoints[mode];
            input.secondOffset = modeOffsets[mode] + splitPoints[mode] * modeCounts[mode];
        }
        modeDecoders[mode](decoded, input, blocks);
    }
    return decoded;
}

}
