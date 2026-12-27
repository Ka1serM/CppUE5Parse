#pragma once

#include <array>
#include <cstddef>
#include <cstdint>
#include <memory>
#include <span>
#include <variant>

#include "Conversion/Error.h"
#include "Engine/Source/Runtime/Core/PixelFormat.h"

namespace ue5parse::conversion {

struct PixelLayout {
    runtime::EPixelFormat format = runtime::EPixelFormat::PF_Unknown;
    int sizeX = 0;
    int sizeY = 0;
    int slices = 1;

    std::size_t getSliceSize() const;
    std::size_t getSize() const { return getSliceSize() * static_cast<std::size_t>(slices); }
};

template <class T>
class PixelBuffer {
public:
    explicit PixelBuffer(std::size_t size) : values(std::make_unique_for_overwrite<T[]>(size)), count(size) {}

    T* data() { return values.get(); }
    const T* data() const { return values.get(); }
    std::size_t size() const { return count; }
    T* begin() { return values.get(); }
    T* end() { return values.get() + count; }
    const T* begin() const { return values.get(); }
    const T* end() const { return values.get() + count; }

private:
    std::unique_ptr<T[]> values;
    std::size_t count;
};

using RgbaPixels = std::variant<PixelBuffer<std::uint8_t>, PixelBuffer<std::uint16_t>, PixelBuffer<float>>;

struct DecodedImage {
    DecodedImage(runtime::EPixelFormat format, int sizeX, int sizeY, int slices);

    int sizeX;
    int sizeY;
    int slices;
    RgbaPixels rgba;

    std::size_t getOffset(int x, int y, int slice) const { return ((static_cast<std::size_t>(slice) * sizeY + y) * sizeX + x) * 4; }
    std::array<float, 4> getPixel(int x, int y, int slice) const;
};

bool isDecodable(runtime::EPixelFormat format);
ConversionResult<DecodedImage> decodePixels(const PixelLayout& layout, std::span<const std::byte> data);

}
