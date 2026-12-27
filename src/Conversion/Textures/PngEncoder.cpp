#include "Conversion/Textures/PngEncoder.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <memory>
#include <variant>

#include <fpnge.h>

namespace ue5parse::conversion {

namespace {

constexpr std::size_t channels = 4;

template <class T>
ConversionResult<std::vector<std::byte>> encodeRgba(const T* rgba, std::size_t width, std::size_t height) {
    FPNGEOptions options;
    FPNGEFillOptions(&options, FPNGE_COMPRESS_LEVEL_BEST, FPNGE_CICP_NONE);
    options.byte_order = FPNGE_ENDIAN_NATIVE;
    const std::size_t capacity = FPNGEOutputAllocSize(sizeof(T), channels, width, height, &options);
    const auto png = std::make_unique_for_overwrite<std::byte[]>(capacity);
    const std::size_t size = FPNGEEncode(sizeof(T), channels, rgba, width, width * channels * sizeof(T), height, png.get(), capacity, &options);
    if (size == 0)
        return conversionFailure("the image has a size that a PNG cannot have");
    return std::vector<std::byte>(png.get(), png.get() + size);
}

//! A PNG holds only 0 to 1, so HDR values outside that range are cut, as CUE4Parse does.
ConversionResult<std::vector<std::byte>> encodeRgba(const float* rgba, std::size_t width, std::size_t height) {
    PixelBuffer<std::uint16_t> pixels(width * height * channels);
    if (std::any_of(rgba, rgba + pixels.size(), [](float value) { return std::isnan(value); }))
        return conversionFailure("the image has a value that is not a number");
    for (std::size_t i = 0; i < pixels.size(); i++)
        pixels.data()[i] = static_cast<std::uint16_t>(std::lround(std::clamp(rgba[i], 0.0f, 1.0f) * 65535.0f));
    return encodeRgba(pixels.data(), width, height);
}

}

ConversionResult<std::vector<std::byte>> encodePng(const DecodedImage& image, int slice) {
    if (slice < 0 || slice >= image.slices)
        return conversionFailure("the image does not have this slice");
    return std::visit(
        [&](const auto& pixels) {
            return encodeRgba(pixels.data() + image.getOffset(0, 0, slice), static_cast<std::size_t>(image.sizeX), static_cast<std::size_t>(image.sizeY));
        },
        image.rgba);
}

}
