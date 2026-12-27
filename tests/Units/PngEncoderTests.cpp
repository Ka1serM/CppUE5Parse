#include <algorithm>
#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <memory>
#include <random>
#include <span>
#include <string_view>
#include <utility>
#include <variant>
#include <vector>

#include <libdeflate.h>

#include "Conversion/Textures/PngEncoder.h"
#include "Test.h"

namespace {

using ue5parse::conversion::DecodedImage;
using ue5parse::conversion::decodePixels;
using ue5parse::conversion::encodePng;
using ue5parse::conversion::PixelBuffer;
using ue5parse::conversion::PixelLayout;
using ue5parse::runtime::EPixelFormat;

std::uint32_t readBigEndian(std::span<const std::uint8_t> bytes, std::size_t at) {
    return std::uint32_t(bytes[at]) << 24 | std::uint32_t(bytes[at + 1]) << 16 | std::uint32_t(bytes[at + 2]) << 8 | bytes[at + 3];
}

int predictPaeth(int left, int up, int corner) {
    const int estimate = left + up - corner;
    const int leftDistance = std::abs(estimate - left);
    const int upDistance = std::abs(estimate - up);
    const int cornerDistance = std::abs(estimate - corner);
    if (leftDistance <= upDistance && leftDistance <= cornerDistance)
        return left;
    return upDistance <= cornerDistance ? up : corner;
}

std::vector<std::uint8_t> removeFilters(std::span<const std::uint8_t> rows, std::size_t rowSize, std::size_t height, std::size_t pixelSize) {
    std::vector<std::uint8_t> pixels(rowSize * height);
    for (std::size_t y = 0; y < height; y++) {
        const std::uint8_t filter = rows[y * (rowSize + 1)];
        for (std::size_t x = 0; x < rowSize; x++) {
            const int left = x >= pixelSize ? pixels[y * rowSize + x - pixelSize] : 0;
            const int up = y > 0 ? pixels[(y - 1) * rowSize + x] : 0;
            const int corner = x >= pixelSize && y > 0 ? pixels[(y - 1) * rowSize + x - pixelSize] : 0;
            const std::array<int, 5> predictions{0, left, up, (left + up) / 2, predictPaeth(left, up, corner)};
            if (filter >= predictions.size())
                return {};
            pixels[y * rowSize + x] = static_cast<std::uint8_t>(rows[y * (rowSize + 1) + 1 + x] + predictions[filter]);
        }
    }
    return pixels;
}

std::vector<std::uint8_t> decodePng(std::span<const std::uint8_t> png, int width, int height, std::size_t channelSize) {
    constexpr std::array<std::uint8_t, 8> signature{0x89, 'P', 'N', 'G', '\r', '\n', 0x1A, '\n'};
    if (png.size() < signature.size() || std::memcmp(png.data(), signature.data(), signature.size()) != 0)
        return {};
    std::vector<std::uint8_t> compressed;
    bool bEnded = false;
    for (std::size_t at = signature.size(); at < png.size();) {
        const std::size_t size = readBigEndian(png, at);
        const std::span<const std::uint8_t> chunk = png.subspan(at + 4, size + 4);
        if (libdeflate_crc32(0, chunk.data(), chunk.size()) != readBigEndian(png, at + 8 + size))
            return {};
        const std::string_view type{reinterpret_cast<const char*>(chunk.data()), 4};
        const std::span<const std::uint8_t> data = chunk.subspan(4);
        const std::array<std::uint8_t, 5> rgba{static_cast<std::uint8_t>(channelSize * 8), 6, 0, 0, 0};
        if (type == "IHDR"
            && (readBigEndian(data, 0) != static_cast<std::uint32_t>(width) || readBigEndian(data, 4) != static_cast<std::uint32_t>(height)
                || std::memcmp(data.data() + 8, rgba.data(), rgba.size()) != 0))
            return {};
        if (type == "IDAT")
            compressed.insert(compressed.end(), data.begin(), data.end());
        bEnded = type == "IEND";
        at += size + 12;
    }
    if (!bEnded)
        return {};
    const std::size_t rowSize = static_cast<std::size_t>(width) * 4 * channelSize;
    std::vector<std::uint8_t> rows((rowSize + 1) * static_cast<std::size_t>(height));
    const std::unique_ptr<libdeflate_decompressor, decltype(&libdeflate_free_decompressor)> decompressor(libdeflate_alloc_decompressor(),
                                                                                                         &libdeflate_free_decompressor);
    if (libdeflate_zlib_decompress(decompressor.get(), compressed.data(), compressed.size(), rows.data(), rows.size(), nullptr) != LIBDEFLATE_SUCCESS)
        return {};
    std::vector<std::uint8_t> pixels = removeFilters(rows, rowSize, static_cast<std::size_t>(height), 4 * channelSize);
    if (channelSize == 2)
        for (std::size_t i = 0; i + 1 < pixels.size(); i += 2)
            std::swap(pixels[i], pixels[i + 1]);
    return pixels;
}

enum class Pattern { Constant, Gradient, Noise };

unsigned makeValue(Pattern pattern, std::size_t index, std::mt19937& random) {
    if (pattern == Pattern::Constant)
        return 0xC812;
    if (pattern == Pattern::Gradient)
        return static_cast<unsigned>(index / 7);
    return static_cast<unsigned>(random());
}

template <class T>
bool holdsPixels(std::span<const std::byte> png, std::span<const T> expected, int width, int height) {
    const std::vector<std::uint8_t> decoded = decodePng({reinterpret_cast<const std::uint8_t*>(png.data()), png.size()}, width, height, sizeof(T));
    return decoded.size() == expected.size_bytes() && std::memcmp(decoded.data(), expected.data(), decoded.size()) == 0;
}

template <class T>
bool keepsPixels(EPixelFormat format, Pattern pattern, int width, int height) {
    constexpr int slices = 2;
    DecodedImage image(format, width, height, slices);
    auto& pixels = std::get<PixelBuffer<T>>(image.rgba);
    std::mt19937 random(static_cast<unsigned>(width * 1000 + height));
    for (std::size_t i = 0; i < pixels.size(); i++)
        pixels.data()[i] = static_cast<T>(makeValue(pattern, i, random));
    const std::size_t sliceSize = pixels.size() / slices;
    for (int slice = 0; slice < slices; slice++) {
        const auto png = encodePng(image, slice);
        if (!png || !holdsPixels<T>(*png, {pixels.data() + sliceSize * static_cast<std::size_t>(slice), sliceSize}, width, height))
            return false;
    }
    return true;
}

template <class T, std::size_t Size>
bool encodesTo(EPixelFormat format, const std::array<std::uint16_t, Size>& source, const std::array<T, 4>& expected) {
    const auto image = decodePixels(PixelLayout{format, 1, 1, 1}, std::as_bytes(std::span(source)));
    if (!image)
        return false;
    const auto png = encodePng(*image, 0);
    return png && holdsPixels<T>(*png, expected, 1, 1);
}

}

TEST(pngKeepsEveryPixel) {
    constexpr std::array<std::pair<int, int>, 8> sizes{{{1, 1}, {1, 64}, {3, 5}, {8, 1}, {17, 9}, {64, 64}, {257, 130}, {1024, 512}}};
    for (const Pattern pattern : {Pattern::Constant, Pattern::Gradient, Pattern::Noise})
        for (const auto& [width, height] : sizes) {
            CHECK(keepsPixels<std::uint8_t>(EPixelFormat::PF_R8G8B8A8, pattern, width, height));
            CHECK(keepsPixels<std::uint16_t>(EPixelFormat::PF_R16G16B16A16_UNORM, pattern, width, height));
        }
}

TEST(pngHasTheDepthOfItsSource) {
    CHECK((encodesTo<std::uint8_t>(EPixelFormat::PF_R8G8, std::array<std::uint16_t, 1>{0x3412}, {0x12, 0x34, 0, 255})));
    CHECK((encodesTo<std::uint16_t>(EPixelFormat::PF_G16, std::array<std::uint16_t, 1>{0x1234}, {0x1234, 0x1234, 0x1234, 65535})));
    CHECK((encodesTo<std::uint16_t>(EPixelFormat::PF_G16R16, std::array<std::uint16_t, 2>{0x1234, 0xFEDC}, {0x1234, 0xFEDC, 0, 65535})));
    CHECK((encodesTo<std::uint16_t>(EPixelFormat::PF_A16B16G16R16, std::array<std::uint16_t, 4>{1, 0x8001, 65534, 0x7FFF}, {1, 0x8001, 65534, 0x7FFF})));
}

TEST(pngOfATenBitImageKeepsEveryValue) {
    for (std::uint32_t value = 0; value < 1024; value++) {
        const std::uint32_t bits = value | (1023 - value) << 10 | value << 20 | 3u << 30;
        const auto image = decodePixels(PixelLayout{EPixelFormat::PF_A2B10G10R10, 1, 1, 1}, std::as_bytes(std::span(&bits, 1)));
        REQUIRE(image.has_value());
        const auto png = encodePng(*image, 0);
        REQUIRE(png.has_value());
        const std::vector<std::uint8_t> decoded = decodePng({reinterpret_cast<const std::uint8_t*>(png->data()), png->size()}, 1, 1, 2);
        REQUIRE(decoded.size() == 8);
        std::array<std::uint16_t, 4> pixel;
        std::memcpy(pixel.data(), decoded.data(), decoded.size());
        const auto restore = [](std::uint32_t channel) { return (channel * 1023 + 32767) / 65535; };
        CHECK(restore(pixel[0]) == value && restore(pixel[1]) == 1023 - value && restore(pixel[2]) == value && pixel[3] == 65535);
    }
}

TEST(pngReportsABlockThatDoesNotDecode) {
    DecodedImage image(EPixelFormat::PF_ASTC_4x4, 4, 4, 1);
    auto& pixels = std::get<PixelBuffer<float>>(image.rgba);
    std::ranges::fill(pixels, 0.5f);
    CHECK(encodePng(image, 0).has_value());
    pixels.data()[5] = std::numeric_limits<float>::quiet_NaN();
    CHECK(!encodePng(image, 0));
}

//! The half floats are 0.5, 2.5, -1, infinity and 0.25.
TEST(pngCutsHdrValuesToItsRange) {
    CHECK((encodesTo<std::uint16_t>(EPixelFormat::PF_FloatRGBA, std::array<std::uint16_t, 4>{0x3800, 0x4100, 0xBC00, 0x7C00}, {32768, 65535, 0, 65535})));
    CHECK((encodesTo<std::uint16_t>(EPixelFormat::PF_R16F, std::array<std::uint16_t, 1>{0x3400}, {16384, 16384, 16384, 65535})));
    constexpr std::array<std::byte, 16> block{};
    const auto image = decodePixels(PixelLayout{EPixelFormat::PF_BC6H, 4, 4, 1}, block);
    REQUIRE(image.has_value());
    CHECK(encodePng(*image, 0).has_value());
}

TEST(pngNeedsAnExistingSlice) {
    CHECK(!encodePng(DecodedImage(EPixelFormat::PF_R8G8B8A8, 4, 4, 1), 1));
    CHECK(!encodePng(DecodedImage(EPixelFormat::PF_R8G8B8A8, 4, 4, 1), -1));
}
