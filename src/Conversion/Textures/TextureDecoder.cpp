#include "Conversion/Textures/TextureDecoder.h"

#include <algorithm>
#include <array>
#include <bit>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <format>
#include <memory>
#include <optional>

#define BCDEC_IMPLEMENTATION
#define BCDEC_STATIC
#include <astcenc.h>
#include <bcdec.h>

#include "Conversion/Textures/Bc7Decoder.h"
#include "Conversion/Textures/BcDecoder.h"
#include "Conversion/Textures/EtcDecoder.h"
#include "Conversion/Textures/PvrtcDecoder.h"

namespace ue5parse::conversion {

namespace {

using runtime::EPixelFormat;

constexpr int blockPixels = 16;

template <class T>
using DecodeSlice = void (*)(const std::byte* source, int sizeX, int sizeY, T* rgba);

struct AstcMode {
    astcenc_profile profile = ASTCENC_PRF_LDR;
    astcenc_swizzle swizzle{ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_A};
};

struct FormatInfo {
    int blockSizeX = 1;
    int blockSizeY = 1;
    int blockBytes = 0;
    std::variant<DecodeSlice<float>, DecodeSlice<std::uint8_t>, DecodeSlice<std::uint16_t>> decode{};
};

template <class T>
T load(const std::byte* source) {
    T value;
    std::memcpy(&value, source, sizeof(T));
    return value;
}

float unormBits(std::uint32_t value, int bits) {
    return static_cast<float>(value) / static_cast<float>((1u << bits) - 1u);
}

float smallFloat(std::uint32_t bits, int mantissaBits) {
    const std::uint32_t mantissa = bits & ((1u << mantissaBits) - 1u);
    const int exponent = static_cast<int>(bits >> mantissaBits) & 0x1f;
    if (exponent == 0)
        return std::ldexp(static_cast<float>(mantissa), -14 - mantissaBits);
    if (exponent == 31)
        return mantissa == 0 ? INFINITY : NAN;
    return std::ldexp(1.0f + static_cast<float>(mantissa) / static_cast<float>(1u << mantissaBits), exponent - 15);
}

float half(std::uint16_t bits) {
    const float magnitude = smallFloat(bits & 0x7fffu, 10);
    return (bits & 0x8000u) != 0 ? -magnitude : magnitude;
}

template <class T>
void setPixel(T* rgba, T r, T g, T b, T a) {
    rgba[0] = r;
    rgba[1] = g;
    rgba[2] = b;
    rgba[3] = a;
}

void setGray(float* rgba, float value) {
    setPixel(rgba, value, value, value, 1.0f);
}

template <bool Signed>
void decodeBc6h(const std::byte* source, float* rgba) {
    std::array<float, blockPixels * 3> rgb;
    bcdec_bc6h_float(source, rgb.data(), 4 * 3, Signed ? 1 : 0);
    for (int i = 0; i < blockPixels; i++)
        setPixel(rgba + i * 4, rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2], 1.0f);
}

void decodeB8G8R8A8(const std::byte* source, std::uint8_t* rgba) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(source);
    setPixel(rgba, bytes[2], bytes[1], bytes[0], bytes[3]);
}

void decodeR8G8B8A8(const std::byte* source, std::uint8_t* rgba) {
    std::memcpy(rgba, source, 4);
}

void decodeR8(const std::byte* source, std::uint8_t* rgba) {
    const auto value = load<std::uint8_t>(source);
    setPixel<std::uint8_t>(rgba, value, value, value, 255);
}

void decodeA8(const std::byte* source, std::uint8_t* rgba) {
    setPixel<std::uint8_t>(rgba, 0, 0, 0, load<std::uint8_t>(source));
}

void decodeR8G8(const std::byte* source, std::uint8_t* rgba) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(source);
    setPixel<std::uint8_t>(rgba, bytes[0], bytes[1], 0, 255);
}

//! UE cooks PF_V8U8 as the red and green bytes minus 128.
void decodeV8U8(const std::byte* source, std::uint8_t* rgba) {
    const auto* bytes = reinterpret_cast<const std::uint8_t*>(source);
    setPixel<std::uint8_t>(rgba, bytes[0] ^ 0x80, bytes[1] ^ 0x80, 0, 255);
}

void decodeR16(const std::byte* source, std::uint16_t* rgba) {
    const auto value = load<std::uint16_t>(source);
    setPixel<std::uint16_t>(rgba, value, value, value, 65535);
}

void decodeR16G16(const std::byte* source, std::uint16_t* rgba) {
    setPixel<std::uint16_t>(rgba, load<std::uint16_t>(source), load<std::uint16_t>(source + 2), 0, 65535);
}

void decodeR16G16B16A16(const std::byte* source, std::uint16_t* rgba) {
    std::memcpy(rgba, source, 8);
}

void decodeR16F(const std::byte* source, float* rgba) {
    setGray(rgba, half(load<std::uint16_t>(source)));
}

void decodeR16G16F(const std::byte* source, float* rgba) {
    setPixel(rgba, half(load<std::uint16_t>(source)), half(load<std::uint16_t>(source + 2)), 0.0f, 1.0f);
}

void decodeR16G16B16A16F(const std::byte* source, float* rgba) {
    setPixel(rgba, half(load<std::uint16_t>(source)), half(load<std::uint16_t>(source + 2)), half(load<std::uint16_t>(source + 4)),
             half(load<std::uint16_t>(source + 6)));
}

void decodeR32F(const std::byte* source, float* rgba) {
    setGray(rgba, load<float>(source));
}

void decodeR32G32F(const std::byte* source, float* rgba) {
    setPixel(rgba, load<float>(source), load<float>(source + 4), 0.0f, 1.0f);
}

void decodeR32G32B32F(const std::byte* source, float* rgba) {
    setPixel(rgba, load<float>(source), load<float>(source + 4), load<float>(source + 8), 1.0f);
}

void decodeR32G32B32A32F(const std::byte* source, float* rgba) {
    setPixel(rgba, load<float>(source), load<float>(source + 4), load<float>(source + 8), load<float>(source + 12));
}

void decodeR11G11B10F(const std::byte* source, float* rgba) {
    const auto bits = load<std::uint32_t>(source);
    setPixel(rgba, smallFloat(bits & 0x7ffu, 6), smallFloat((bits >> 11) & 0x7ffu, 6), smallFloat(bits >> 22, 5), 1.0f);
}

void decodeR10G10B10A2(const std::byte* source, float* rgba) {
    const auto bits = load<std::uint32_t>(source);
    setPixel(rgba, unormBits(bits & 0x3ffu, 10), unormBits((bits >> 10) & 0x3ffu, 10), unormBits((bits >> 20) & 0x3ffu, 10), unormBits(bits >> 30, 2));
}

void decodeB5G6R5(const std::byte* source, float* rgba) {
    const auto bits = load<std::uint16_t>(source);
    setPixel(rgba, unormBits(bits >> 11, 5), unormBits((bits >> 5) & 0x3fu, 6), unormBits(bits & 0x1fu, 5), 1.0f);
}

void decodeB4G4R4A4(const std::byte* source, float* rgba) {
    const auto bits = load<std::uint16_t>(source);
    setPixel(rgba, unormBits((bits >> 8) & 0xfu, 4), unormBits((bits >> 4) & 0xfu, 4), unormBits(bits & 0xfu, 4), unormBits(bits >> 12, 4));
}

void decodeB5G5R5A1(const std::byte* source, float* rgba) {
    const auto bits = load<std::uint16_t>(source);
    setPixel(rgba, unormBits((bits >> 10) & 0x1fu, 5), unormBits((bits >> 5) & 0x1fu, 5), unormBits(bits & 0x1fu, 5), static_cast<float>(bits >> 15));
}

void decodeR9G9B9E5(const std::byte* source, float* rgba) {
    const auto bits = load<std::uint32_t>(source);
    const float scale = std::ldexp(1.0f, static_cast<int>(bits >> 27) - 15 - 9);
    setPixel(rgba, static_cast<float>(bits & 0x1ffu) * scale, static_cast<float>((bits >> 9) & 0x1ffu) * scale,
             static_cast<float>((bits >> 18) & 0x1ffu) * scale, 1.0f);
}

//! UE decodes HDR ASTC with opaque alpha, as BC6H has none.
constexpr AstcMode astcHdr{ASTCENC_PRF_HDR_RGB_LDR_A, {ASTCENC_SWZ_R, ASTCENC_SWZ_G, ASTCENC_SWZ_B, ASTCENC_SWZ_1}};
//! UE encodes the NORM_RG normal maps as luminance and alpha and samples them as red and green.
constexpr AstcMode astcNormalRg{ASTCENC_PRF_LDR, {ASTCENC_SWZ_R, ASTCENC_SWZ_A, ASTCENC_SWZ_0, ASTCENC_SWZ_1}};

std::optional<AstcMode> findAstcMode(EPixelFormat format) {
    switch (format) {
    case EPixelFormat::PF_ASTC_4x4:
    case EPixelFormat::PF_ASTC_6x6:
    case EPixelFormat::PF_ASTC_8x8:
    case EPixelFormat::PF_ASTC_10x10:
    case EPixelFormat::PF_ASTC_12x12:
    case EPixelFormat::PF_ASTC_8x5:
    case EPixelFormat::PF_ASTC_8x6:
    case EPixelFormat::PF_ASTC_10x8:
        return AstcMode{};
    case EPixelFormat::PF_ASTC_4x4_HDR:
    case EPixelFormat::PF_ASTC_6x6_HDR:
    case EPixelFormat::PF_ASTC_8x8_HDR:
    case EPixelFormat::PF_ASTC_10x10_HDR:
    case EPixelFormat::PF_ASTC_12x12_HDR:
        return astcHdr;
    case EPixelFormat::PF_ASTC_4x4_NORM_RG:
    case EPixelFormat::PF_ASTC_6x6_NORM_RG:
    case EPixelFormat::PF_ASTC_8x8_NORM_RG:
    case EPixelFormat::PF_ASTC_10x10_NORM_RG:
    case EPixelFormat::PF_ASTC_12x12_NORM_RG:
        return astcNormalRg;
    default:
        return std::nullopt;
    }
}

template <class T, int TexelBytes, void (*Decode)(const std::byte* source, T* rgba)>
void decodeTexels(const std::byte* __restrict source, int sizeX, int sizeY, T* __restrict rgba) {
    const std::size_t count = static_cast<std::size_t>(sizeX) * sizeY;
    for (std::size_t i = 0; i < count; i++)
        Decode(source + i * TexelBytes, rgba + i * 4);
}

template <int BlockBytes, void (*Decode)(const std::byte* source, float* rgba)>
void decodeBlocks(const std::byte* source, int sizeX, int sizeY, float* rgba) {
    std::array<float, blockPixels * 4> block;
    for (int y = 0; y < sizeY; y += 4)
        for (int x = 0; x < sizeX; x += 4, source += BlockBytes) {
            Decode(source, block.data());
            const int rows = std::min(4, sizeY - y);
            const int columns = std::min(4, sizeX - x);
            for (int row = 0; row < rows; row++)
                std::copy_n(block.data() + row * 16, columns * 4, rgba + (static_cast<std::size_t>(y + row) * sizeX + x) * 4);
        }
}

//! UE stores at least 2x2 blocks per PVRTC mip.
int countPvrtcBlocks(int size, int blockSize) {
    return std::max((size + blockSize - 1) / blockSize, 2);
}

template <int BlockSizeX>
void decodePvrtcSlice(const std::byte* source, int sizeX, int sizeY, std::uint8_t* rgba) {
    decodePvrtc(source, countPvrtcBlocks(sizeX, BlockSizeX), countPvrtcBlocks(sizeY, 4), BlockSizeX == 8, sizeX, sizeY, rgba);
}

std::optional<FormatInfo> findFormat(EPixelFormat format) {
    switch (format) {
    case EPixelFormat::PF_DXT1:
        return FormatInfo{4, 4, 8, decodeBc1};
    case EPixelFormat::PF_DXT3:
        return FormatInfo{4, 4, 16, decodeBc2};
    case EPixelFormat::PF_DXT5:
        return FormatInfo{4, 4, 16, decodeBc3};
    case EPixelFormat::PF_BC4:
        return FormatInfo{4, 4, 8, decodeBc4};
    case EPixelFormat::PF_BC5:
        return FormatInfo{4, 4, 16, decodeBc5};
    case EPixelFormat::PF_BC6H:
        return FormatInfo{4, 4, 16, decodeBlocks<16, decodeBc6h<false>>};
    case EPixelFormat::PF_BC6H_Signed:
        return FormatInfo{4, 4, 16, decodeBlocks<16, decodeBc6h<true>>};
    case EPixelFormat::PF_BC7:
        return FormatInfo{4, 4, 16, decodeBc7};
    case EPixelFormat::PF_PVRTC2:
        return FormatInfo{8, 4, 8, decodePvrtcSlice<8>};
    case EPixelFormat::PF_PVRTC4:
        return FormatInfo{4, 4, 8, decodePvrtcSlice<4>};
    case EPixelFormat::PF_ATC_RGB:
        return FormatInfo{4, 4, 8, decodeAtcRgb};
    case EPixelFormat::PF_ATC_RGBA_E:
        return FormatInfo{4, 4, 16, decodeAtcRgbaExplicit};
    case EPixelFormat::PF_ATC_RGBA_I:
        return FormatInfo{4, 4, 16, decodeAtcRgbaInterpolated};
    case EPixelFormat::PF_ETC1:
    case EPixelFormat::PF_ETC2_RGB:
        return FormatInfo{4, 4, 8, decodeEtc2Rgb};
    case EPixelFormat::PF_ETC2_RGBA:
        return FormatInfo{4, 4, 16, decodeEtc2Rgba};
    case EPixelFormat::PF_ETC2_R11_EAC:
    case EPixelFormat::PF_ETC2_R11:
        return FormatInfo{4, 4, 8, decodeBlocks<8, decodeEacR11>};
    case EPixelFormat::PF_ETC2_RG11_EAC:
        return FormatInfo{4, 4, 16, decodeBlocks<16, decodeEacRg11>};
    case EPixelFormat::PF_ASTC_4x4:
    case EPixelFormat::PF_ASTC_4x4_HDR:
    case EPixelFormat::PF_ASTC_4x4_NORM_RG:
        return FormatInfo{4, 4, 16};
    case EPixelFormat::PF_ASTC_6x6:
    case EPixelFormat::PF_ASTC_6x6_HDR:
    case EPixelFormat::PF_ASTC_6x6_NORM_RG:
        return FormatInfo{6, 6, 16};
    case EPixelFormat::PF_ASTC_8x8:
    case EPixelFormat::PF_ASTC_8x8_HDR:
    case EPixelFormat::PF_ASTC_8x8_NORM_RG:
        return FormatInfo{8, 8, 16};
    case EPixelFormat::PF_ASTC_10x10:
    case EPixelFormat::PF_ASTC_10x10_HDR:
    case EPixelFormat::PF_ASTC_10x10_NORM_RG:
        return FormatInfo{10, 10, 16};
    case EPixelFormat::PF_ASTC_12x12:
    case EPixelFormat::PF_ASTC_12x12_HDR:
    case EPixelFormat::PF_ASTC_12x12_NORM_RG:
        return FormatInfo{12, 12, 16};
    case EPixelFormat::PF_ASTC_8x5:
        return FormatInfo{8, 5, 16};
    case EPixelFormat::PF_ASTC_8x6:
        return FormatInfo{8, 6, 16};
    case EPixelFormat::PF_ASTC_10x8:
        return FormatInfo{10, 8, 16};
    case EPixelFormat::PF_B8G8R8A8:
        return FormatInfo{1, 1, 4, decodeTexels<std::uint8_t, 4, decodeB8G8R8A8>};
    case EPixelFormat::PF_R8G8B8A8:
        return FormatInfo{1, 1, 4, decodeTexels<std::uint8_t, 4, decodeR8G8B8A8>};
    case EPixelFormat::PF_G8:
    case EPixelFormat::PF_L8:
    case EPixelFormat::PF_R8:
        return FormatInfo{1, 1, 1, decodeTexels<std::uint8_t, 1, decodeR8>};
    case EPixelFormat::PF_A8:
        return FormatInfo{1, 1, 1, decodeTexels<std::uint8_t, 1, decodeA8>};
    case EPixelFormat::PF_R8G8:
        return FormatInfo{1, 1, 2, decodeTexels<std::uint8_t, 2, decodeR8G8>};
    case EPixelFormat::PF_V8U8:
        return FormatInfo{1, 1, 2, decodeTexels<std::uint8_t, 2, decodeV8U8>};
    case EPixelFormat::PF_G16:
        return FormatInfo{1, 1, 2, decodeTexels<std::uint16_t, 2, decodeR16>};
    case EPixelFormat::PF_G16R16:
        return FormatInfo{1, 1, 4, decodeTexels<std::uint16_t, 4, decodeR16G16>};
    case EPixelFormat::PF_A16B16G16R16:
    case EPixelFormat::PF_R16G16B16A16_UNORM:
        return FormatInfo{1, 1, 8, decodeTexels<std::uint16_t, 8, decodeR16G16B16A16>};
    case EPixelFormat::PF_R16F:
    case EPixelFormat::PF_R16F_FILTER:
        return FormatInfo{1, 1, 2, decodeTexels<float, 2, decodeR16F>};
    case EPixelFormat::PF_G16R16F:
    case EPixelFormat::PF_G16R16F_FILTER:
        return FormatInfo{1, 1, 4, decodeTexels<float, 4, decodeR16G16F>};
    case EPixelFormat::PF_FloatRGBA:
        return FormatInfo{1, 1, 8, decodeTexels<float, 8, decodeR16G16B16A16F>};
    case EPixelFormat::PF_R32_FLOAT:
        return FormatInfo{1, 1, 4, decodeTexels<float, 4, decodeR32F>};
    case EPixelFormat::PF_G32R32F:
        return FormatInfo{1, 1, 8, decodeTexels<float, 8, decodeR32G32F>};
    case EPixelFormat::PF_R32G32B32F:
        return FormatInfo{1, 1, 12, decodeTexels<float, 12, decodeR32G32B32F>};
    case EPixelFormat::PF_A32B32G32R32F:
        return FormatInfo{1, 1, 16, decodeTexels<float, 16, decodeR32G32B32A32F>};
    case EPixelFormat::PF_FloatRGB:
    case EPixelFormat::PF_FloatR11G11B10:
        return FormatInfo{1, 1, 4, decodeTexels<float, 4, decodeR11G11B10F>};
    case EPixelFormat::PF_A2B10G10R10:
        return FormatInfo{1, 1, 4, decodeTexels<float, 4, decodeR10G10B10A2>};
    case EPixelFormat::PF_R5G6B5_UNORM:
        return FormatInfo{1, 1, 2, decodeTexels<float, 2, decodeB5G6R5>};
    case EPixelFormat::PF_B5G5R5A1_UNORM:
        return FormatInfo{1, 1, 2, decodeTexels<float, 2, decodeB5G5R5A1>};
    case EPixelFormat::PF_B4G4R4A4:
        return FormatInfo{1, 1, 2, decodeTexels<float, 2, decodeB4G4R4A4>};
    case EPixelFormat::PF_R9G9B9EXP5:
        return FormatInfo{1, 1, 4, decodeTexels<float, 4, decodeR9G9B9E5>};
    default:
        return std::nullopt;
    }
}

bool isPvrtc(EPixelFormat format) {
    return format == EPixelFormat::PF_PVRTC2 || format == EPixelFormat::PF_PVRTC4;
}

int countBlocks(EPixelFormat format, int size, int blockSize) {
    return isPvrtc(format) ? countPvrtcBlocks(size, blockSize) : (size + blockSize - 1) / blockSize;
}

RgbaPixels allocatePixels(EPixelFormat format, std::size_t size) {
    const std::optional<FormatInfo> info = findFormat(format);
    if (!info)
        return PixelBuffer<float>(size);
    return std::visit([size]<class T>(DecodeSlice<T>) -> RgbaPixels { return PixelBuffer<T>(size); }, info->decode);
}

float toFloat(std::uint8_t value) {
    return static_cast<float>(value) / 255.0f;
}

float toFloat(std::uint16_t value) {
    return static_cast<float>(value) / 65535.0f;
}

float toFloat(float value) {
    return value;
}

std::optional<std::string> decodeAstc(const PixelLayout& layout, const FormatInfo& info, const AstcMode& mode, std::span<const std::byte> data, float* rgba) {
    astcenc_config config;
    astcenc_error status = astcenc_config_init(mode.profile, info.blockSizeX, info.blockSizeY, 1, ASTCENC_PRE_FASTEST, ASTCENC_FLG_DECOMPRESS_ONLY, &config);
    if (status != ASTCENC_SUCCESS)
        return astcenc_get_error_string(status);
    astcenc_context* allocated = nullptr;
    status = astcenc_context_alloc(&config, 1, &allocated, nullptr);
    if (status != ASTCENC_SUCCESS)
        return astcenc_get_error_string(status);
    const std::unique_ptr<astcenc_context, decltype(&astcenc_context_free)> context(allocated, astcenc_context_free);
    const std::size_t sliceSize = layout.getSliceSize();
    const std::size_t slicePixels = static_cast<std::size_t>(layout.sizeX) * layout.sizeY;
    for (int slice = 0; slice < layout.slices; slice++) {
        void* pixels = rgba + slice * slicePixels * 4;
        astcenc_image target{static_cast<unsigned>(layout.sizeX), static_cast<unsigned>(layout.sizeY), 1, ASTCENC_TYPE_F32, &pixels};
        const auto* source = reinterpret_cast<const std::uint8_t*>(data.data()) + slice * sliceSize;
        status = astcenc_decompress_image(context.get(), source, sliceSize, &target, &mode.swizzle, 0);
        if (status != ASTCENC_SUCCESS)
            return astcenc_get_error_string(status);
        astcenc_decompress_reset(context.get());
    }
    return std::nullopt;
}

}

std::size_t PixelLayout::getSliceSize() const {
    const std::optional<FormatInfo> info = findFormat(format);
    if (!info)
        return 0;
    return static_cast<std::size_t>(countBlocks(format, sizeX, info->blockSizeX)) * countBlocks(format, sizeY, info->blockSizeY) * info->blockBytes;
}

DecodedImage::DecodedImage(EPixelFormat format, int sizeX, int sizeY, int slices)
    : sizeX(sizeX), sizeY(sizeY), slices(slices), rgba(allocatePixels(format, static_cast<std::size_t>(sizeX) * sizeY * slices * 4)) {}

std::array<float, 4> DecodedImage::getPixel(int x, int y, int slice) const {
    return std::visit(
        [offset = getOffset(x, y, slice)](const auto& pixels) {
            const auto* pixel = pixels.data() + offset;
            return std::array<float, 4>{toFloat(pixel[0]), toFloat(pixel[1]), toFloat(pixel[2]), toFloat(pixel[3])};
        },
        rgba);
}

bool isDecodable(EPixelFormat format) {
    return findFormat(format).has_value();
}

ConversionResult<DecodedImage> decodePixels(const PixelLayout& layout, std::span<const std::byte> data) {
    const std::optional<FormatInfo> info = findFormat(layout.format);
    if (!info)
        return conversionFailure(std::format("the pixel format {} has no decoder", static_cast<int>(layout.format)));
    if (layout.sizeX <= 0 || layout.sizeY <= 0 || layout.slices <= 0)
        return conversionFailure(std::format("the image is {}x{}x{}", layout.sizeX, layout.sizeY, layout.slices));
    if (data.size() < layout.getSize())
        return conversionFailure(std::format("the image needs {} bytes but has {}", layout.getSize(), data.size()));
    DecodedImage image(layout.format, layout.sizeX, layout.sizeY, layout.slices);
    if (const std::optional<AstcMode> mode = findAstcMode(layout.format)) {
        const std::optional<std::string> error = decodeAstc(layout, *info, *mode, data, std::get<PixelBuffer<float>>(image.rgba).data());
        if (error)
            return conversionFailure(*error);
        return image;
    }
    const auto blocksX = static_cast<unsigned>(countBlocks(layout.format, layout.sizeX, info->blockSizeX));
    const auto blocksY = static_cast<unsigned>(countBlocks(layout.format, layout.sizeY, info->blockSizeY));
    if (isPvrtc(layout.format) && (!std::has_single_bit(blocksX) || !std::has_single_bit(blocksY)))
        return conversionFailure(std::format("a PVRTC image of {}x{} blocks is not a power of two", blocksX, blocksY));
    const std::size_t sliceSize = layout.getSliceSize();
    std::visit(
        [&]<class T>(DecodeSlice<T> decode) {
            T* rgba = std::get<PixelBuffer<T>>(image.rgba).data();
            for (int slice = 0; slice < layout.slices; slice++)
                decode(data.data() + slice * sliceSize, layout.sizeX, layout.sizeY, rgba + image.getOffset(0, 0, slice));
        },
        info->decode);
    return image;
}

}
